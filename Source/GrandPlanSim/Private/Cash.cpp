// Payments and cash: whether a business takes cards, who carries the till to the bank, and the
// calendar of bills coming up.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cstdio>

namespace gp {

namespace {
std::string pct(double v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.1f%%", v * 100.0);
    return buf;
}
} // namespace

CommandResult World::setCardTerminal(Id id, bool on) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->acceptsCards == on) return CommandResult::fail(on ? "Cards are already accepted." : "Cards are already off.");
    CommandResult r;
    r.ok = true;
    if (on) {
        const Money setup = toCents(data.economy.cardTerminalSetup);
        payFromBusiness(*b, setup, Account::Fees, "Card terminal setup", BudgetOverhead);
        r.message = "Card terminal installed for " + formatMoney(setup) + ". Card sales go straight to the bank, minus about " +
                    pct(data.economy.cardFee) + " in fees, plus " + formatMoney(toCents(data.economy.cardTerminalMonthly)) + " a month.";
    } else {
        r.message = "Cash only from tomorrow. No card fees, but some customers will walk out.";
    }
    b->acceptsCards = on;
    return r;
}

CommandResult World::setCashMode(Id id, int mode) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (mode < CashByOwner || mode > CashByGuards) return CommandResult::fail("Unknown option.");
    if (mode == CashByStaff && b->staff.empty()) return CommandResult::fail("You have no staff to make the deposits.");
    CommandResult r;
    r.ok = true;
    b->cashMode = static_cast<std::int8_t>(mode);
    switch (mode) {
    case CashByOwner: r.message = "You will take the cash to the bank yourself."; break;
    case CashByStaff: r.message = "Staff will drop the cash at the bank each night."; break;
    default:
        r.message = "Armored pickup booked: Mondays and Thursdays, " + formatMoney(toCents(data.economy.armoredMonthly)) + " a month.";
        break;
    }
    return r;
}

CommandResult World::bankRun(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    const Money till = b->ledger.raw(Account::CashOnHand);
    if (till <= 0) return CommandResult::fail("The till is empty.");
    CommandResult r;
    if (!spendTime("bank_run", false, r)) return r;
    b->ledger.post(day, "Bank deposit", {{Account::Cash, till}, {Account::CashOnHand, -till}});
    b->lastDeposit = day;
    r.message = formatMoney(till) + " deposited.";
    return r;
}

std::vector<UpcomingBill> World::upcomingBills(const Business& b, int days) const {
    std::vector<UpcomingBill> out;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    Money accruedWages = b.ledger.balance(Account::WagesPayable);
    Money dailyWages = 0;
    for (Id pid : b.staff) {
        const Employee& e = people[static_cast<size_t>(pid)];
        dailyWages += toCents(weeklyHours(e) * e.wage * (1.0 + data.economy.payrollLoad) / 7.0);
    }
    for (Day d = day + 1; d <= day + days; ++d) {
        const int dom = dayOfMonthOf(d);
        accruedWages += dailyWages;
        if (dom == 1) {
            if (b.monthlyRent > 0) out.push_back({d, "Rent", b.monthlyRent, "rent"});
            out.push_back({d, "Insurance", toCents(t.insurancePerMonth), "insurance"});
            if (b.acceptsCards) out.push_back({d, "Card terminal", toCents(data.economy.cardTerminalMonthly), "service"});
            if (b.cashMode == CashByGuards) out.push_back({d, "Armored pickup", toCents(data.economy.armoredMonthly), "service"});
            Money assetIns = 0;
            for (const AssetState& a : b.assets) {
                const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
                assetIns += toCents(def.insuranceMonth);
                if (a.leased && d < a.leaseEnd) out.push_back({d, "Lease: " + def.name, a.leasePayment, "loan"});
            }
            if (assetIns > 0) out.push_back({d, "Fleet and equipment insurance", assetIns, "insurance"});
        }
        if (dom == 20) {
            const Money tax = b.ledger.balance(Account::SalesTaxPayable);
            if (tax > 0) out.push_back({d, "Sales tax", tax, "tax"});
        }
        if (weekdayOf(d) == 4 && ((d - startDay) / 7) % 2 == 0 && accruedWages > 0) {
            out.push_back({d, "Payroll", accruedWages, "payroll"});
            accruedWages = 0;
        }
        if (isQuarterEnd(d)) {
            const Money profit = b.taxCarry + b.ledger.lifetimeProfit() - b.profitAtLastTax;
            if (profit > 0) out.push_back({d, "Income tax (estimate)", toCents(toDollars(profit) * data.economy.corporateTax), "tax"});
        }
        for (const Loan& l : loans) {
            if (l.closed || l.borrowerBusiness != b.id) continue;
            if (!l.creditLine && l.payment > 0 && l.nextDue == d) out.push_back({d, "Loan payment: " + l.purpose, l.payment, "loan"});
            if (l.creditLine && l.minimumDue > 0 && l.dueDay == d) out.push_back({d, (l.card ? "Card minimum: " : "Credit line minimum: ") + l.purpose, l.minimumDue, "loan"});
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const UpcomingBill& a, const UpcomingBill& c) { return a.day < c.day; });
    return out;
}

} // namespace gp
