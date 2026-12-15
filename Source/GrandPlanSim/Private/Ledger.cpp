#include "GrandPlanSim/Ledger.h"

namespace gp {

const char* accountName(Account account) {
    switch (account) {
    case Account::Cash: return "Cash";
    case Account::Inventory: return "Inventory";
    case Account::Equipment: return "Equipment";
    case Account::AccumulatedDepreciation: return "Accumulated depreciation";
    case Account::Deposits: return "Deposits";
    case Account::Investments: return "Investments";
    case Account::Receivables: return "Receivables";
    case Account::CashOnHand: return "Cash in the till";
    case Account::LoansPayable: return "Loans payable";
    case Account::WagesPayable: return "Wages payable";
    case Account::SalesTaxPayable: return "Sales tax payable";
    case Account::IncomeTaxPayable: return "Income tax payable";
    case Account::OwnerEquity: return "Owner equity";
    case Account::Revenue: return "Revenue";
    case Account::CostOfGoods: return "Cost of goods";
    case Account::Wages: return "Wages";
    case Account::Rent: return "Rent";
    case Account::Utilities: return "Utilities";
    case Account::Marketing: return "Marketing";
    case Account::Insurance: return "Insurance";
    case Account::Interest: return "Interest";
    case Account::Depreciation: return "Depreciation";
    case Account::Spoilage: return "Spoilage";
    case Account::Fees: return "Card and bank fees";
    case Account::Permits: return "Permits";
    case Account::IncomeTax: return "Income tax";
    case Account::OtherExpense: return "Other";
    case Account::Count: break;
    }
    return "?";
}

bool isIncomeStatementAccount(Account account) {
    return static_cast<int>(account) >= static_cast<int>(Account::Revenue) && account != Account::Count;
}

namespace {
bool isCreditNatured(Account account) {
    switch (account) {
    case Account::AccumulatedDepreciation:
    case Account::LoansPayable:
    case Account::WagesPayable:
    case Account::SalesTaxPayable:
    case Account::IncomeTaxPayable:
    case Account::OwnerEquity:
    case Account::Revenue:
        return true;
    default:
        return false;
    }
}
} // namespace

Ledger::Ledger() : balances_(static_cast<size_t>(kAccountCount), 0) {}

bool Ledger::post(Day day, const std::string& memo, std::initializer_list<JournalLine> lines) {
    return post(day, memo, std::vector<JournalLine>(lines));
}

bool Ledger::post(Day day, const std::string& memo, const std::vector<JournalLine>& lines) {
    Money sum = 0;
    bool anyNonZero = false;
    for (const JournalLine& line : lines) {
        sum += line.amount;
        anyNonZero = anyNonZero || line.amount != 0;
    }
    if (sum != 0) return false;
    if (!anyNonZero) return true;
    JournalEntry entry;
    entry.day = day;
    entry.memo = memo;
    for (const JournalLine& line : lines) {
        if (line.amount == 0) continue;
        balances_[static_cast<size_t>(line.account)] += line.amount;
        entry.lines.push_back(line);
    }
    journal_.push_back(std::move(entry));
    return true;
}

Money Ledger::balance(Account account) const {
    const Money value = raw(account);
    return isCreditNatured(account) ? -value : value;
}

Money Ledger::lifetimeProfit() const {
    Money profit = 0;
    for (int a = static_cast<int>(Account::Revenue); a < kAccountCount; ++a) profit -= balances_[static_cast<size_t>(a)];
    return profit;
}

Money Ledger::trialBalance() const {
    Money sum = 0;
    for (Money v : balances_) sum += v;
    return sum;
}

void Ledger::trimJournal(Day keepFromDay) {
    size_t firstKept = 0;
    while (firstKept < journal_.size() && journal_[firstKept].day < keepFromDay) ++firstKept;
    if (firstKept > 0) journal_.erase(journal_.begin(), journal_.begin() + static_cast<std::ptrdiff_t>(firstKept));
}

IncomeSnapshot IncomeSnapshot::take(const Ledger& ledger) {
    IncomeSnapshot s;
    s.values.resize(static_cast<size_t>(kAccountCount));
    for (int a = 0; a < kAccountCount; ++a) s.values[static_cast<size_t>(a)] = ledger.raw(static_cast<Account>(a));
    return s;
}

Money IncomeSnapshot::delta(const IncomeSnapshot& earlier, Account account) const {
    const size_t i = static_cast<size_t>(account);
    const Money d = values[i] - earlier.values[i];
    return account == Account::Revenue ? -d : d;
}

} // namespace gp
