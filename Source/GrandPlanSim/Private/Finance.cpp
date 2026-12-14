// Finance views: statements with subtotals and a cash forecast, for the finance screen.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>

namespace gp {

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
                case Account::Fees: case Account::Permits: s.feesPermits += l.amount; break;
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
