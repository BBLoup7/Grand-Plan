// Finance views: statements with subtotals and a cash forecast, for the finance screen.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gp {

const char* budgetCategoryName(int category) {
    switch (category) {
        case BudgetStock: return "Stock and supplies";
        case BudgetWages: return "Wages";
        case BudgetMarketing: return "Marketing";
        case BudgetUpkeep: return "Repairs and equipment";
        case BudgetOverhead: return "Rent, utilities and fees";
        default: return "Other";
    }
}

int budgetCategoryOf(Account account) {
    switch (account) {
        case Account::Inventory: case Account::CostOfGoods: case Account::Spoilage: return BudgetStock;
        case Account::Wages: case Account::WagesPayable: return BudgetWages;
        case Account::Marketing: return BudgetMarketing;
        case Account::Equipment: return BudgetUpkeep;
        case Account::Rent: case Account::Utilities: case Account::Insurance: case Account::Fees: case Account::Permits:
        case Account::OtherExpense: return BudgetOverhead;
        default: return -1;
    }
}

namespace {
int monthKey(Day d) {
    int y = 0, m = 0, dd = 0;
    splitDay(d, y, m, dd);
    return y * 12 + m;
}
} // namespace

void World::rollBudgetMonth(Business& b) {
    const int key = monthKey(day);
    if (b.budgetMonth == key) return;
    if (b.budgetMonth >= 0) b.budgetLastMonth = b.budgetSpent;
    b.budgetSpent.fill(0);
    b.budgetAlerted = 0;
    b.budgetMonth = key;
}

void World::noteBudgetSpend(Business& b, int category, Money amount) {
    if (category < 0 || category >= kBudgetCount || amount <= 0) return;
    rollBudgetMonth(b);
    const size_t c = static_cast<size_t>(category);
    b.budgetSpent[c] += amount;
    const Money cap = b.budget[c];
    if (!b.playerOwned || cap <= 0) return;
    const std::uint16_t warn80 = static_cast<std::uint16_t>(1u << (2 * c));
    const std::uint16_t warn100 = static_cast<std::uint16_t>(1u << (2 * c + 1));
    const std::string line = budgetCategoryName(category);
    if (b.budgetSpent[c] > cap && !(b.budgetAlerted & warn100)) {
        b.budgetAlerted = static_cast<std::uint16_t>(b.budgetAlerted | warn100 | warn80);
        addInbox("note", b.name + ": over the " + line + " budget",
                 "This month's " + line + " spending is " + formatMoney(b.budgetSpent[c]) + " against a budget of " + formatMoney(cap) + "." +
                     (b.budgetEnforce ? " Budgets are enforced, so new orders, ads and repairs on this line wait until next month or a higher budget."
                                      : " Budgets are not enforced, so spending carries on. Raise the budget or turn on enforcement on the Finance page."),
                 {}, 0, day);
    } else if (b.budgetSpent[c] * 5 >= cap * 4 && !(b.budgetAlerted & warn80)) {
        b.budgetAlerted = static_cast<std::uint16_t>(b.budgetAlerted | warn80);
        int y = 0, m = 0, dd = 0;
        splitDay(day, y, m, dd);
        const int left = daysInMonth(y, m) - dd;
        addInbox("note", b.name + ": 80% of the " + line + " budget used",
                 formatMoney(b.budgetSpent[c]) + " of " + formatMoney(cap) + " spent on " + line + " this month, with " + std::to_string(left) +
                     (left == 1 ? " day" : " days") + " still to go.",
                 {}, 0, day);
    }
}

Money World::budgetRoom(const Business& b, int category) const {
    if (category < 0 || category >= kBudgetCount) return std::numeric_limits<Money>::max() / 4;
    const size_t c = static_cast<size_t>(category);
    if (b.budget[c] <= 0) return std::numeric_limits<Money>::max() / 4;
    const Money spent = b.budgetMonth == monthKey(day) ? b.budgetSpent[c] : 0;
    return b.budget[c] - spent;
}

bool World::budgetBlocks(const Business& b, int category, Money amount) const {
    return b.playerOwned && b.budgetEnforce && amount > budgetRoom(b, category);
}

std::array<Money, kBudgetCount> World::suggestedBudget(const Business& b) const {
    // Last month's spending plus 5%, or the last 28 days scaled to a month when there is no full month yet.
    std::array<Money, kBudgetCount> out{};
    std::array<Money, kBudgetCount> recent{};
    const Day from = day - 28;
    for (const JournalEntry& e : b.ledger.journal()) {
        if (e.day <= from) continue;
        for (const JournalLine& l : e.lines) {
            if (l.amount <= 0) continue;
            if (l.account == Account::Inventory && e.memo.rfind("Delivery", 0) != 0) continue; // only purchases
            if (l.account == Account::CostOfGoods && e.memo != "Service supplies") continue;    // stock sold is already counted at purchase
            if (l.account == Account::Spoilage || l.account == Account::WagesPayable) continue;
            if (e.memo == "Equipment kit" || e.memo.rfind("Permit: ", 0) == 0) continue; // one-off launch costs
            int c = budgetCategoryOf(l.account);
            if (e.memo.rfind("Repair", 0) == 0) c = BudgetUpkeep;
            if (e.memo.rfind("Delivery fee", 0) == 0) c = BudgetStock;
            if (c >= 0) recent[static_cast<size_t>(c)] += l.amount;
        }
    }
    const bool haveLastMonth = b.budgetMonth >= 0 && b.budgetMonth != monthKey(b.openedDay);
    for (size_t c = 0; c < out.size(); ++c) {
        const double base = haveLastMonth && b.budgetLastMonth[c] > 0 ? toDollars(b.budgetLastMonth[c]) : toDollars(recent[c]) * 30.4 / 28.0;
        // Round up to the next $50 so the numbers read cleanly.
        out[c] = toCents(std::ceil(base * 1.05 / 50.0) * 50.0);
    }
    return out;
}

CommandResult World::setBudget(Id id, int category, Money monthly) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (category < 0 || category >= kBudgetCount) return CommandResult::fail("Unknown budget line.");
    if (monthly < 0) return CommandResult::fail("A budget cannot be negative.");
    rollBudgetMonth(*b);
    const size_t c = static_cast<size_t>(category);
    b->budget[c] = monthly;
    // Re-arm the warnings for the new figure.
    b->budgetAlerted = static_cast<std::uint16_t>(b->budgetAlerted & ~(3u << (2 * c)));
    if (monthly > 0) {
        if (b->budgetSpent[c] * 5 >= monthly * 4) b->budgetAlerted = static_cast<std::uint16_t>(b->budgetAlerted | (1u << (2 * c)));
        if (b->budgetSpent[c] > monthly) b->budgetAlerted = static_cast<std::uint16_t>(b->budgetAlerted | (1u << (2 * c + 1)));
    }
    CommandResult r;
    r.ok = true;
    r.message = monthly > 0 ? std::string(budgetCategoryName(category)) + " budget set to " + formatMoney(monthly) + " a month for " + b->name + "."
                            : std::string(budgetCategoryName(category)) + " budget removed for " + b->name + ".";
    return r;
}

CommandResult World::setBudgetEnforced(Id id, bool enforce) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    b->budgetEnforce = enforce;
    CommandResult r;
    r.ok = true;
    r.message = enforce ? b->name + " now sticks to its budgets: orders, ads and repairs over a cap wait for next month. Wages, rent and bills are always paid."
                        : b->name + " budgets are now guides only; you get warnings but nothing is stopped.";
    return r;
}

CommandResult World::suggestBudget(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    const std::array<Money, kBudgetCount> s = suggestedBudget(*b);
    for (int c = 0; c < kBudgetCount; ++c) setBudget(id, c, s[static_cast<size_t>(c)]);
    Money total = 0;
    for (Money m : s) total += m;
    CommandResult r;
    r.ok = true;
    r.message = "Budgets filled in from recent spending plus 5%: " + formatMoney(total) + " a month in all. Adjust any line you like.";
    return r;
}

Statement World::statement(const Business& b, Day from, Day to) const {
    Statement s;
    s.from = from;
    s.to = to;
    for (const JournalEntry& e : b.ledger.journal()) {
        if (e.day < from || e.day > to) continue;
        for (const JournalLine& l : e.lines) {
            switch (l.account) {
                case Account::Revenue: s.revenue -= l.amount; break;
                case Account::CostOfGoods: s.cogs += l.amount; break;
                case Account::Wages: s.wages += l.amount; break;
                case Account::Rent: s.rent += l.amount; break;
                case Account::Utilities: s.utilities += l.amount; break;
                case Account::Marketing: s.marketing += l.amount; break;
                case Account::Insurance: s.insurance += l.amount; break;
                case Account::Fees: s.feesPermits += l.amount; s.fees += l.amount; break;
                case Account::Permits: s.feesPermits += l.amount; s.permits += l.amount; break;
                case Account::Spoilage: s.spoilage += l.amount; break;
                case Account::OtherExpense: s.other += l.amount; break;
                case Account::Depreciation: s.depreciation += l.amount; break;
                case Account::Interest: s.interest += l.amount; break;
                case Account::IncomeTax: s.tax += l.amount; break;
                default: break;
            }
        }
    }
    s.gross = s.revenue - s.cogs;
    s.opex = s.wages + s.rent + s.utilities + s.marketing + s.insurance + s.feesPermits + s.spoilage + s.other;
    s.ebitda = s.gross - s.opex;
    s.operating = s.ebitda - s.depreciation;
    s.pretax = s.operating - s.interest;
    s.net = s.pretax - s.tax;
    s.costOfSales = s.cogs + s.spoilage;
    s.selling = s.marketing + s.fees;
    s.people = s.wages;
    s.admin = s.rent + s.utilities + s.insurance + s.permits + s.other;
    s.variable = s.cogs + s.spoilage + s.fees;
    s.semiVariable = s.wages + s.utilities;
    s.fixed = s.rent + s.insurance + s.permits + s.depreciation + s.interest;
    s.discretionary = s.marketing + s.other;
    s.contribution = s.revenue - s.variable;
    return s;
}

CashForecast World::forecast(const Business& b, int days) const {
    CashForecast f;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const size_t n = b.history.size();
    const size_t span = std::min<size_t>(28, n);
    double rev = 0, cogs = 0, wages = 0, other = 0;
    for (size_t i = n - span; i < n; ++i) {
        rev += toDollars(b.history[i].revenue);
        cogs += toDollars(b.history[i].cogs);
        wages += toDollars(b.history[i].wages);
        other += toDollars(b.history[i].otherCosts);
    }
    const double d = static_cast<double>(std::max<size_t>(1, span));
    const double baseRev = rev / d;
    const double cogsRatio = rev > 0 ? cogs / rev : 0.35;
    const double wagesDay = wages / d;
    // Other costs without the non-cash depreciation and the monthly insurance, which is dated below.
    const double otherDay = std::max(0.0, other / d - toDollars(b.kitCost) / (8.0 * 365.0) - t.insurancePerMonth / 30.4);
    const double seasonNow = std::max(0.05, data.seasonMult(t.seasonCurve, monthOf(day)));
    double cash = toDollars(b.ledger.cash());
    f.low = b.ledger.cash();
    f.lowDay = day;
    double fixedDay = wagesDay + otherDay + (toDollars(b.monthlyRent) + t.insurancePerMonth) / 30.4;
    for (const Loan& l : loans) {
        if (!l.closed && l.borrowerBusiness == b.id && !l.creditLine) fixedDay += toDollars(l.payment) / 30.4;
    }
    f.breakEvenDaily = toCents(fixedDay / std::max(0.05, 1.0 - cogsRatio));
    for (int k = 1; k <= days; ++k) {
        const Day when = day + k;
        const double r = b.state == BizState::Open
                             ? baseRev * data.seasonMult(t.seasonCurve, monthOf(when)) / seasonNow * data.weekdayMult(t.weekdayCurve, weekdayOf(when))
                             : 0.0;
        double flow = r - r * cogsRatio - wagesDay - otherDay;
        if (dayOfMonthOf(when) == 1) flow -= toDollars(b.monthlyRent) + t.insurancePerMonth;
        for (const Loan& l : loans) {
            if (l.closed || l.borrowerBusiness != b.id || l.creditLine) continue;
            if (dayOfMonthOf(when) == dayOfMonthOf(l.nextDue)) flow -= toDollars(l.payment);
        }
        cash += flow;
        f.cash.push_back(toCents(cash));
        f.revenue.push_back(toCents(r));
        if (k <= 30) {
            f.revenue30 += toCents(r);
            f.profit30 += toCents(flow);
        }
        if (toCents(cash) < f.low) {
            f.low = toCents(cash);
            f.lowDay = when;
        }
        if (cash < 0 && f.runwayDays < 0) f.runwayDays = k;
    }
    return f;
}

} // namespace gp
