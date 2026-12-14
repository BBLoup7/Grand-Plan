// What a vacant space might be worth for a kind of business. Every site has a hidden quirk
// (visibility, parking, the walk-in crowd) that nobody knows until they look; estimates are
// ranges, and research narrows them but never removes the risk.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

double World::spaceQuirk(Id space) const {
    if (space < 0) return 1.0;
    Rng r(mixSeed(seed, static_cast<std::uint64_t>(space), 0x5107u));
    return r.range(0.82, 1.18);
}

SpotReport World::spotReport(int type, Id space) const {
    SpotReport rep;
    if (type < 0 || type >= static_cast<int>(data.types.size()) || space < 0 || space >= static_cast<Id>(spaces.size())) return rep;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    const Space& sp = spaces[static_cast<size_t>(space)];
    const int home = sp.district;
    const size_t segCount = data.segments.size();
    const size_t districtCount = data.districts.size();
    const std::vector<double>& noon = presence[0][12];

    // People around at midday, weighted by how much each crowd likes this kind of business.
    std::vector<double> want(districtCount, 0.0);
    std::vector<double> crowdCity(segCount, 0.0);
    double travel = 0, travelWeight = 0;
    for (size_t d = 0; d < districtCount; ++d) {
        for (size_t s = 0; s < segCount; ++s) {
            const SegmentDef& seg = data.segments[s];
            auto it = seg.demandMult.find(t.id);
            const double mult = it != seg.demandMult.end() ? it->second : 1.0;
            const double folks = noon.empty() ? 0.0 : noon[d * segCount + s];
            want[d] += folks * mult;
            crowdCity[s] += folks;
            travel += folks * mult * seg.travelKm;
            travelWeight += folks * mult;
        }
    }
    travel = travelWeight > 0 ? travel / travelWeight : 2.0;
    auto pull = [&](int district) {
        double w = 0;
        for (size_t d = 0; d < districtCount; ++d) w += want[d] * std::exp(-distanceKm(static_cast<int>(d), district) / std::max(0.3, travel));
        return w;
    };

    // Today's market for this kind of business, and how much of it a newcomer here could win.
    double market = 0;
    double rivalsPull = 0;
    for (const Business& b : businesses) {
        if (b.type != type || b.state != BizState::Open) continue;
        const size_t n = b.history.size();
        const size_t span = std::min<size_t>(30, n);
        double rev = 0;
        for (size_t i = n - span; i < n; ++i) rev += toDollars(b.history[i].revenue);
        market += span > 0 ? rev / static_cast<double>(span) : t.typicalRevenue / 365.0;
        rivalsPull += pull(b.district);
        if (b.district == home) ++rep.rivalsSameDistrict;
        if (distanceKm(b.district, home) <= 3.0) ++rep.rivalsNearby;
    }
    if (market <= 0) market = t.typicalRevenue / 365.0 * 0.8;
    market += t.typicalRevenue / 365.0 * 0.25; // a new option draws some new spending
    const double mine = pull(home) * 0.9;     // an unknown name starts a little behind
    const double share = mine / std::max(1e-9, mine + rivalsPull);
    const double mid = market * share;

    // What the player knows decides how wide the range is.
    int level = 0;
    for (const SpotStudy& st : spotStudies) {
        if (st.space == space && st.type == type) level = std::max(level, st.level);
    }
    rep.studyLevel = level;
    const double quirk = spaceQuirk(space);
    double centre = mid;
    double width = 0.45;
    if (level == 1) {
        centre = mid * (1.0 + (quirk - 1.0) * 0.6);
        width = 0.28;
    } else if (level >= 2) {
        Rng r(mixSeed(seed, static_cast<std::uint64_t>(space) * 31u + static_cast<std::uint64_t>(type), 0x57D1u));
        centre = mid * quirk * r.range(0.95, 1.05);
        width = 0.15;
    }
    rep.salesMid = centre;
    rep.salesLow = centre * (1.0 - width);
    rep.salesHigh = centre * (1.0 + width);
    rep.confidence = level == 0 ? "Rough guess" : (level == 1 ? "Informed" : "Researched");
    if (level >= 1) {
        rep.siteNote = quirk > 1.08 ? "A corner frontage that people notice from the street."
                       : quirk < 0.92 ? "Set back from the street and easy to walk past."
                                      : "An ordinary frontage: nothing special either way.";
    }

    rep.rentMonthly = toCents((sp.rentPerSqftYear + data.economy.camPerSqftYear) * sp.sqft / 12.0);
    const double rent = toDollars(rep.rentMonthly);
    rep.rentShareLow = rep.salesHigh > 0 ? rent / (rep.salesHigh * 30.4) : 1.0;
    rep.rentShareHigh = rep.salesLow > 0 ? rent / (rep.salesLow * 30.4) : 1.0;

    // Foot traffic and the local crowd.
    double here = 0;
    std::vector<double> traffic(districtCount, 0.0);
    for (size_t d = 0; d < districtCount; ++d) {
        for (size_t s = 0; s < segCount; ++s) traffic[d] += noon.empty() ? 0.0 : noon[d * segCount + s];
    }
    here = traffic[static_cast<size_t>(home)];
    std::vector<double> sorted = traffic;
    std::sort(sorted.begin(), sorted.end());
    const double low = sorted.empty() ? 0 : sorted[sorted.size() / 3];
    const double high = sorted.empty() ? 0 : sorted[sorted.size() * 2 / 3];
    rep.footTraffic = here;
    rep.trafficLevel = here >= high ? 2 : (here <= low ? 0 : 1);
    double localFit = 0, cityFit = 0, localPeople = 0, cityPeople = 0, best = -1;
    for (size_t s = 0; s < segCount; ++s) {
        const SegmentDef& seg = data.segments[s];
        auto it = seg.demandMult.find(t.id);
        const double mult = it != seg.demandMult.end() ? it->second : 1.0;
        const double folks = noon.empty() ? 0.0 : noon[static_cast<size_t>(home) * segCount + s];
        localFit += folks * mult;
        localPeople += folks;
        cityFit += crowdCity[s] * mult;
        cityPeople += crowdCity[s];
        if (folks * mult > best) {
            best = folks * mult;
            rep.bestCrowd = seg.name;
        }
    }
    rep.fit = (localPeople > 0 && cityFit > 0) ? (localFit / localPeople) / (cityFit / cityPeople) : 1.0;
    rep.equipmentReady = sp.fittedType == type;

    if (level < 1) rep.unknowns.push_back("The site itself: visibility, parking, who walks past");
    if (level < 2) rep.unknowns.push_back("How much the local crowd really spends on this");
    rep.unknowns.push_back("How rivals react when you open: price cuts, ads, poaching staff");
    rep.unknowns.push_back("City events and the economy can swing any month");
    return rep;
}

CommandResult World::studySpot(int type, Id space, int level, bool viaAssistant) {
    if (type < 0 || type >= static_cast<int>(data.types.size()) || space < 0 || space >= static_cast<Id>(spaces.size()))
        return CommandResult::fail("Unknown place.");
    if (level < 1 || level > 2) return CommandResult::fail("Unknown study.");
    for (const SpotStudy& st : spotStudies) {
        if (st.space == space && st.type == type && st.level >= level) return CommandResult::fail("You already know that much about this place.");
    }
    const Money fee = level == 2 ? toCents(1500.0) : 0;
    if (fee > 0 && personalCash() + creditAvailable(player.creditLine) < fee) return CommandResult::fail("A market study costs $1,500 from your personal account.");
    CommandResult r;
    if (!spendTime(level == 1 ? "walk_spot" : "market_study", viaAssistant, r)) return r;
    if (fee > 0) {
        if (personalCash() < fee) drawPersonalCredit(fee - personalCash());
        player.ledger.post(day, "Market study", {{Account::OtherExpense, fee}, {Account::Cash, -fee}});
    }
    spotStudies.push_back(SpotStudy{space, type, level, day});
    if (spotStudies.size() > 400) spotStudies.erase(spotStudies.begin(), spotStudies.begin() + 100);
    const SpotReport rep = spotReport(type, space);
    char buf[200];
    std::snprintf(buf, sizeof buf, "Expected sales now $%.0f to $%.0f a day (%s).", rep.salesLow, rep.salesHigh, rep.confidence.c_str());
    r.message = (level == 1 ? "You walked the block. " + rep.siteNote + " " : std::string("The market study is in. ")) + buf;
    return r;
}

} // namespace gp
