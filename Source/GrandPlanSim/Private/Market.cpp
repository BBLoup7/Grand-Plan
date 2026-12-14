// The city's economy (a slow, readable cycle), public market figures for each industry,
// scouting reports on other businesses, and the monthly market news.
#include "SimInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {

constexpr double kTwoPi = 6.283185307179586;

std::string percent(double value, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f%%", decimals, value * 100.0);
    return buf;
}

std::string number(double value, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, value);
    return buf;
}

std::string signedPercent(double value) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%+.1f%%", value * 100.0);
    return buf;
}

// Sum of revenue over history days [from, to) counted back from the newest day.
Money revenueBetween(const Business& b, size_t fromBack, size_t toBack) {
    Money total = 0;
    const size_t n = b.history.size();
    for (size_t k = fromBack; k < toBack && k < n; ++k) total += b.history[n - 1 - k].revenue;
    return total;
}

double averageRating(const Business& b, int& count) {
    count = 0;
    double sum = 0;
    const size_t n = b.reviews.size();
    for (size_t k = 0; k < n && k < 30; ++k) {
        sum += b.reviews[n - 1 - k].stars;
        ++count;
    }
    return count > 0 ? sum / count : 0.0;
}

} // namespace

// ---- Economy ---------------------------------------------------------------------------

double World::cycleAt(Day when) const {
    return std::sin(macro.phase + kTwoPi * static_cast<double>(when - startDay) / macro.period) + macro.shock;
}

void World::initEconomy(Rng& rng) {
    macro = MacroState();
    macro.period = rng.range(1500.0, 2200.0);
    macro.phase = rng.range(0.0, kTwoPi);
    macro.primeRate = data.economy.primeRate;
    macroHistory.clear();
    // Two years of published history, so charts and trends have something to show.
    for (int m = 24; m >= 1; --m) {
        const Day when = startDay - m * 30;
        MacroPoint p;
        p.day = when;
        p.confidence = 100.0 + 14.0 * cycleAt(when + 90) + rng.gaussian() * 1.2;
        p.unemployment = 0.042 - 0.012 * cycleAt(when - 45);
        p.spending = 1.0 + 0.05 * cycleAt(when);
        p.primeRate = std::round((data.economy.primeRate + 0.012 * cycleAt(when + 30)) * 400.0) / 400.0;
        macroHistory.push_back(p);
    }
    macro.confidence = 100.0 + 14.0 * cycleAt(day + 90);
    macro.unemployment = 0.042 - 0.012 * cycleAt(day - 45);
    macro.spending = 1.0 + 0.05 * cycleAt(day);
    macroHistory.push_back(MacroPoint{day, macro.confidence, macro.unemployment, macro.primeRate, macro.spending});
}

double World::typeDemandMult(int type) const {
    if (type < 0 || type >= static_cast<int>(data.types.size())) return 1.0;
    return std::max(0.5, 1.0 + (macro.spending - 1.0) * data.types[static_cast<size_t>(type)].cyclicality);
}

void World::stepEconomy(Day today, Rng& rng) {
    // The shock drifts slowly and pulls back to zero, so the cycle stays readable.
    macro.shock = clampValue(macro.shock * 0.995 + rng.gaussian() * 0.012, -0.35, 0.35);
    macro.spending = 1.0 + 0.05 * cycleAt(today);
    macro.confidence = 0.9 * macro.confidence + 0.1 * (100.0 + 14.0 * cycleAt(today + 90) + rng.gaussian() * 2.0);
    macro.unemployment = 0.042 - 0.012 * cycleAt(today - 45);

    // The central bank meets every six weeks and moves a quarter point toward its target.
    if (today - macro.lastRateDecision >= 42) {
        macro.lastRateDecision = today;
        const double target = data.economy.primeRate + 0.012 * cycleAt(today + 30);
        double change = 0;
        if (target - macro.primeRate > 0.0015) change = 0.0025;
        if (macro.primeRate - target > 0.0015) change = -0.0025;
        if (change != 0) {
            macro.primeRate += change;
            for (Loan& l : loans) {
                if (l.creditLine && !l.closed) l.rate += change; // credit lines float with prime
            }
            addNews("Economy", std::string("The central bank ") + (change > 0 ? "raised" : "cut") + " rates. Prime is now " +
                                   percent(macro.primeRate, 2) + ". Credit lines " + (change > 0 ? "cost more" : "get cheaper") +
                                   " from today.");
        } else {
            addNews("Economy", "The central bank held rates. Prime stays at " + percent(macro.primeRate, 2) + ".");
        }
    }

    if (dayOfMonthOf(today) == 1) {
        const MacroPoint prev = macroHistory.empty() ? MacroPoint{} : macroHistory.back();
        MacroPoint p{today, macro.confidence, macro.unemployment, macro.primeRate, macro.spending};
        macroHistory.push_back(p);
        if (macroHistory.size() > 240) macroHistory.erase(macroHistory.begin());
        const double move = p.confidence - prev.confidence;
        const std::string trend = std::fabs(move) < 0.05 ? "held steady at " + number(p.confidence, 1)
                                                          : std::string(move > 0 ? "rose" : "fell") + " to " + number(p.confidence, 1) +
                                                                " (from " + number(prev.confidence, 1) + ")";
        addNews("Economy", "Consumer confidence " + trend + ". Unemployment " +
                               percent(p.unemployment, 1) + ". Consumer spending " + signedPercent(p.spending - 1.0) + " vs normal.");
        if (monthOf(today) % 3 == 1) addNews("Economy", "Calder Business Journal outlook: " + economyOutlook());
    }
}

std::string World::economyOutlook() const {
    // Confidence leads spending by about three months: read where it is heading.
    const double now = cycleAt(day);
    const double ahead = cycleAt(day + 120);
    const double move = ahead - now;
    std::string where;
    if (now > 0.5) where = "The economy is strong";
    else if (now > 0.0) where = "The economy is growing";
    else if (now > -0.5) where = "The economy is soft";
    else where = "The economy is in a downturn";
    std::string next;
    if (move > 0.25) next = "and economists expect spending to pick up over the next few months.";
    else if (move > 0.05) next = "and spending should improve slowly.";
    else if (move > -0.05) next = "and little change is expected soon.";
    else if (move > -0.25) next = "and spending is expected to cool.";
    else next = "and a slowdown looks likely in the coming months.";
    return where + ", " + next;
}

// ---- Market figures ----------------------------------------------------------------------

IndustryStats World::industryStats(int type) const {
    IndustryStats s;
    s.type = type;
    Money playerRevenue = 0;
    double priceSum = 0;
    double ratingSum = 0;
    int rated = 0;
    for (const Business& b : businesses) {
        if (b.type != type) continue;
        if (b.state == BizState::Bankrupt) {
            if (b.closedDay >= 0 && day - b.closedDay <= 90) ++s.closed90;
            continue;
        }
        if (b.state == BizState::Planning) continue;
        if (b.state == BizState::Setup) {
            ++s.setup;
            continue;
        }
        if (b.state != BizState::Open) continue;
        ++s.open;
        if (day - b.openedDay <= 90) ++s.opened90;
        if (b.askingPrice > 0) ++s.forSale;
        s.employees += static_cast<int>(b.staff.size());
        const Money r30 = revenueBetween(b, 0, 30);
        s.revenue30 += r30;
        s.revenuePrev30 += revenueBetween(b, 30, 60);
        if (b.playerOwned) playerRevenue += r30;
        priceSum += sim::basketIndex(*this, b);
        int count = 0;
        const double rating = averageRating(b, count);
        if (count > 0) {
            ratingSum += rating;
            ++rated;
        }
    }
    if (s.open > 0) {
        s.avgDailyRevenue = toDollars(s.revenue30) / 30.0 / s.open;
        s.priceIndex = priceSum / s.open;
    }
    s.rating = rated > 0 ? ratingSum / rated : 0.0;
    s.playerShare = s.revenue30 > 0 ? static_cast<double>(playerRevenue) / static_cast<double>(s.revenue30) : 0.0;
    return s;
}

PublicCard World::publicCard(const Business& b) const {
    PublicCard c;
    // Word on the street: a rough estimate that changes each month, never the true figure.
    Rng est(mixSeed(seed, static_cast<std::uint64_t>(b.id) * 131u + static_cast<std::uint64_t>(monthOf(day)), 0xE57));
    const double factor = est.range(0.78, 1.22);
    const double rev = toDollars(revenueBetween(b, 0, 30)) * factor;
    c.estRevenue30 = toCents(std::round(rev / 1000.0) * 1000.0);
    int recent = 0;
    c.rating = averageRating(b, recent);
    c.reviews = b.reviewCount;
    c.staff = static_cast<int>(b.staff.size());
    c.priceIndex = b.products.empty() ? 1.0 : sim::basketIndex(*this, b);
    c.ageDays = std::max(0, day - b.openedDay);
    return c;
}

const ScoutReport* World::scoutReport(Id business) const {
    for (const ScoutReport& r : scouts) {
        if (r.business == business) return &r;
    }
    return nullptr;
}

CommandResult World::scoutBusiness(Id id, bool viaAssistant) {
    const Business* b = findBusiness(id);
    if (!b || b->state == BizState::Planning) return CommandResult::fail("No such business.");
    if (b->playerOwned) return CommandResult::fail("You already know your own business.");
    CommandResult r;
    if (!spendTime("scout_business", viaAssistant, r)) return r;
    // A visit shows only what a customer would notice, and a single visit is a noisy sample.
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), static_cast<std::uint64_t>(id) * 2654435761u));
    ScoutReport rep;
    rep.business = id;
    rep.day = day;
    rep.openHour = b->openHour;
    rep.closeHour = b->closeHour;
    rep.kitTier = b->kitTier;
    for (const ProductState& p : b->products) rep.prices.push_back(p.price);
    // Visit at the busiest hour of yesterday, when the place shows how it copes.
    int bestHour = 12;
    float best = -1.f;
    const DayStats* last = b->history.empty() ? nullptr : &b->history.back();
    if (last) {
        for (int h = 0; h < kHoursPerDay; ++h) {
            const float v = last->servedByHour[static_cast<size_t>(h)] + last->lostByHour[static_cast<size_t>(h)];
            if (v > best) {
                best = v;
                bestHour = h;
            }
        }
    }
    rep.visitHour = bestHour;
    if (last) {
        const double seen = last->servedByHour[static_cast<size_t>(bestHour)] + last->lostByHour[static_cast<size_t>(bestHour)];
        rep.customersPerHour = std::max(0.0, seen * rng.range(0.8, 1.2));
        rep.gaveUp = seen > 0 ? clampValue(last->lostByHour[static_cast<size_t>(bestHour)] / seen + rng.range(-0.05, 0.05), 0.0, 1.0) : 0.0;
    }
    const int weekday = weekdayOf(day);
    const int coreRole = data.roleIndex(data.types[static_cast<size_t>(b->type)].staffRole);
    for (Id pid : b->staff) {
        const Employee& e = people[static_cast<size_t>(pid)];
        if (e.role == coreRole && e.shifts[static_cast<size_t>(weekday)].covers(bestHour)) ++rep.staffSeen;
    }
    rep.serviceSeen = clampValue(b->service + rng.range(-0.12, 0.12), 0.0, 1.0);
    rep.qualitySeen = clampValue(storeQuality(*b) + rng.range(-0.1, 0.1), 0.0, 1.0);
    // A help-wanted sign goes up when the crew is short for the demand.
    rep.hiring = static_cast<int>(b->staff.size()) < shiftsNeeded(*b) / 5;
    scouts.erase(std::remove_if(scouts.begin(), scouts.end(), [id](const ScoutReport& s) { return s.business == id; }), scouts.end());
    scouts.push_back(rep);
    r.message = (viaAssistant ? "Your assistant visited " : "You visited ") + b->name + " at " + std::to_string(bestHour) + ":00: about " +
                std::to_string(static_cast<int>(std::round(rep.customersPerHour))) + " customers that hour and " + std::to_string(rep.staffSeen) +
                " staff on the floor.";
    return r;
}

// ---- Monthly market news -------------------------------------------------------------------

void World::publishMonthlyReports(Day today) {
    if (dayOfMonthOf(today) != 1) return;
    // Month-on-month needs two full months of trading history behind it.
    if (today - startDay < 60) return;
    struct Move {
        int type;
        double change;
        int opened;
        int closed;
    };
    std::vector<Move> moves;
    for (size_t t = 0; t < data.types.size(); ++t) {
        const IndustryStats s = industryStats(static_cast<int>(t));
        if (s.revenuePrev30 <= 0) continue;
        int opened = 0;
        int closed = 0;
        for (const Business& b : businesses) {
            if (b.type != static_cast<int>(t)) continue;
            if (b.state == BizState::Open && today - b.openedDay <= 31) ++opened;
            if (b.state == BizState::Bankrupt && b.closedDay >= 0 && today - b.closedDay <= 31) ++closed;
        }
        moves.push_back(Move{static_cast<int>(t), static_cast<double>(s.revenue30) / static_cast<double>(s.revenuePrev30) - 1.0, opened, closed});
    }
    if (moves.empty()) return;
    std::sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) { return a.change > b.change; });
    const Move& best = moves.front();
    const Move& worst = moves.back();
    addNews("Market", "Monthly sales report: " + data.types[static_cast<size_t>(best.type)].name + " led with " + signedPercent(best.change) +
                          " month on month; " + data.types[static_cast<size_t>(worst.type)].name + " trailed at " + signedPercent(worst.change) + ".");
    for (const Move& m : moves) {
        if (m.opened + m.closed == 0 && std::fabs(m.change) < 0.06) continue;
        std::string line = data.types[static_cast<size_t>(m.type)].name + ": sales " + signedPercent(m.change) + " this month";
        if (m.opened > 0) line += ", " + std::to_string(m.opened) + " new";
        if (m.closed > 0) line += ", " + std::to_string(m.closed) + " closed";
        addNews("Market", line + ".");
    }
}

// ---- Empire summary ------------------------------------------------------------------------

namespace {
Money bookAssets(const Ledger& l, bool includeInvestments) {
    Money a = l.raw(Account::Cash) + l.raw(Account::Inventory) + l.raw(Account::Equipment) + l.raw(Account::AccumulatedDepreciation) +
              l.raw(Account::Deposits) + l.raw(Account::Receivables);
    if (includeInvestments) a += l.raw(Account::Investments);
    return a;
}
Money bookLiabilities(const Ledger& l) {
    return l.balance(Account::LoansPayable) + l.balance(Account::WagesPayable) + l.balance(Account::SalesTaxPayable) +
           l.balance(Account::IncomeTaxPayable);
}
} // namespace

EmpireSummary World::empireSummary() const {
    EmpireSummary e;
    e.personalCash = player.ledger.cash();
    e.debt = player.ledger.balance(Account::LoansPayable);
    // The player's stakes are replaced by what the businesses are actually worth.
    e.netWorth = bookAssets(player.ledger, false) - bookLiabilities(player.ledger);
    e.dailyProfit.assign(30, 0);
    for (const Business& b : businesses) {
        if (!b.playerOwned || b.state == BizState::Bankrupt || b.state == BizState::Planning) continue;
        ++e.businesses;
        e.employees += static_cast<int>(b.staff.size());
        e.businessCash += b.ledger.cash();
        e.debt += b.ledger.balance(Account::LoansPayable);
        e.netWorth += bookAssets(b.ledger, true) - bookLiabilities(b.ledger);
        const size_t n = b.history.size();
        if (n > 0) e.profitYesterday += b.history[n - 1].profit;
        for (size_t k = 0; k < 30 && k < n; ++k) {
            const DayStats& d = b.history[n - 1 - k];
            e.profit30 += d.profit;
            e.revenue30 += d.revenue;
            e.dailyProfit[29 - k] += d.profit;
        }
    }
    return e;
}

} // namespace gp
