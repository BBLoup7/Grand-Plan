// Grand Plan simulation core: double-entry ledger kept by every business and by the player.
#pragma once

#include "GrandPlanSim/Core.h"

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace gp {

enum class Account : int {
    // Assets (debit balances)
    Cash = 0,
    Inventory,
    Equipment,
    AccumulatedDepreciation, // contra-asset, credit balance
    Deposits,
    Investments,             // the player's stakes in their businesses
    Receivables,             // earned but not yet collected (monthly dues, invoices)
    CashOnHand,              // notes and coins in the till, not yet in the bank
    // Liabilities (credit balances)
    LoansPayable,
    WagesPayable,
    SalesTaxPayable,
    IncomeTaxPayable,
    // Equity
    OwnerEquity,
    // Income statement
    Revenue,
    CostOfGoods,
    Wages,
    Rent,
    Utilities,
    Marketing,
    Insurance,
    Interest,
    Depreciation,
    Spoilage,
    Fees,
    Permits,
    IncomeTax,
    OtherExpense,
    Count
};

constexpr int kAccountCount = static_cast<int>(Account::Count);
GP_API const char* accountName(Account account);
GP_API bool isIncomeStatementAccount(Account account);

struct JournalLine {
    Account account = Account::Cash;
    Money amount = 0; // positive = debit, negative = credit
};

struct JournalEntry {
    Day day = 0;
    std::string memo;
    std::vector<JournalLine> lines;
};

// One entity's books. Balances are stored debit-positive; use the helpers to read them
// with their natural sign (liabilities, equity and revenue come back positive).
class GP_API Ledger {
public:
    Ledger();

    // Posts a balanced entry. Returns false (and posts nothing) if debits != credits.
    bool post(Day day, const std::string& memo, std::initializer_list<JournalLine> lines);
    bool post(Day day, const std::string& memo, const std::vector<JournalLine>& lines);

    Money raw(Account account) const { return balances_[static_cast<size_t>(account)]; }
    Money balance(Account account) const;   // natural sign
    Money cash() const { return raw(Account::Cash); }

    // Profit since the books opened (revenue minus every expense).
    Money lifetimeProfit() const;
    // Sum of debit-positive balances; always 0 for a consistent ledger.
    Money trialBalance() const;

    const std::vector<JournalEntry>& journal() const { return journal_; }
    void trimJournal(Day keepFromDay);

    std::vector<Money>& balancesMutable() { return balances_; }
    std::vector<JournalEntry>& journalMutable() { return journal_; }

private:
    std::vector<Money> balances_;
    std::vector<JournalEntry> journal_;
};

// Snapshot of income-statement balances, used to compute the P&L between two days.
struct GP_API IncomeSnapshot {
    std::vector<Money> values;
    static IncomeSnapshot take(const Ledger& ledger);
    Money delta(const IncomeSnapshot& earlier, Account account) const; // natural sign
};

} // namespace gp
