// Customer choice: every hour, each (district, segment) cell splits its demand for a business
// type between the businesses it knows and the outside option, using the design-doc score:
//   score = w_p * price fit + w_q * quality + w_s * service + w_l * location + w_r * reputation
// Attractiveness = awareness * exp(k * score), so customers only pick businesses they know.
#include "SimInternal.h"

#include <algorithm>
#include <cmath>

namespace gp {
namespace sim {

double basketIndex(const World& world, const Business& b) {
    const BusinessTypeDef& t = world.data.types[static_cast<size_t>(b.type)];
    double priced = 0;
    double reference = 0;
    for (size_t p = 0; p < t.products.size(); ++p) {
        priced += t.products[p].basketShare * b.products[p].price * t.products[p].revenueFactor();
        reference += t.products[p].basketShare * t.products[p].basePrice * t.products[p].revenueFactor();
    }
    return reference > 0 ? priced / reference : 1.0;
}

double priceFit(double basketIdx, const SegmentDef& segment) {
    // Above about +35% the fit goes negative, so very high prices keep losing customers.
    return clampValue(0.5 - segment.priceSensitivity * (basketIdx - 1.0), -1.5, 1.0);
}

double baseScore(const World& world, const Business& b, int segment, double basketIdx) {
    const SegmentDef& s = world.data.segments[static_cast<size_t>(segment)];
    return s.wPrice * priceFit(basketIdx, s) + s.wQuality * world.storeQuality(b) + s.wService * b.service +
           s.wReputation * b.reputation[static_cast<size_t>(segment)];
}

double unitsPerVisit(const World& world, const Business& b, int product, double basketIdx) {
    const ProductDef& def = world.data.types[static_cast<size_t>(b.type)].products[static_cast<size_t>(product)];
    if (def.basePrice <= 0 || basketIdx <= 0) return def.basketShare;
    // Only the mix shifts here; the overall price level already moved the visit count.
    const double relative = (b.products[static_cast<size_t>(product)].price / def.basePrice) / basketIdx;
    const double mult = clampValue(std::pow(std::max(relative, 0.05), -def.elasticity), 0.1, 2.5);
    return def.basketShare * mult;
}

double revenuePerVisit(const World& world, const Business& b) {
    const double idx = basketIndex(world, b);
    double revenue = 0;
    for (size_t p = 0; p < b.products.size(); ++p) {
        revenue += unitsPerVisit(world, b, static_cast<int>(p), idx) * b.products[p].price *
                   world.data.types[static_cast<size_t>(b.type)].products[p].revenueFactor();
    }
    return revenue;
}

double minutesPerVisit(const World& world, const Business& b) {
    const BusinessTypeDef& t = world.data.types[static_cast<size_t>(b.type)];
    double minutes = t.visitMinutes;
    for (const ProductDef& p : t.products) minutes += p.basketShare * p.serviceMinutes;
    return std::max(minutes, 0.1);
}

double segmentRate(const World& world, int segment, int type) {
    const BusinessTypeDef& t = world.data.types[static_cast<size_t>(type)];
    const SegmentDef& s = world.data.segments[static_cast<size_t>(segment)];
    double ticket = 0;
    for (const ProductDef& p : t.products) ticket += p.basketShare * p.basePrice * p.revenueFactor();
    if (ticket <= 0) return 0;
    double mult = 1.0;
    auto it = s.demandMult.find(t.id);
    if (it != s.demandMult.end()) mult = it->second;
    return t.spendPerCapita / ticket / 365.0 * mult;
}

double stationCapacity(const World& world, const Business& b) {
    const BusinessTypeDef& t = world.data.types[static_cast<size_t>(b.type)];
    int points = 1;
    for (const KitTierDef& k : t.kits) {
        if (k.tier == b.kitTier) points = k.points;
    }
    points += world.assetCapacity(b); // extra crews, bays, ovens bought as big purchases
    if (b.playerOwned) points += static_cast<int>(world.upgradeEffect(b, "capacity")); // chairs, bays, the unit next door
    return points * 60.0 / minutesPerVisit(world, b);
}

void allocateHour(const World& world, int type, int dayKind, int hour, double mult,
                  const std::vector<int>& openIdx,
                  const std::vector<std::array<double, kMaxSegments>>& base,
                  std::vector<double>& visits,
                  std::vector<std::array<double, kMaxSegments>>* bySegment) {
    visits.assign(openIdx.size(), 0.0);
    if (bySegment) {
        std::array<double, kMaxSegments> zero{};
        bySegment->assign(openIdx.size(), zero);
    }
    if (openIdx.empty()) return;
    const GameData& d = world.data;
    const BusinessTypeDef& t = d.types[static_cast<size_t>(type)];
    const double hourShare = d.hourShare(t.hourCurve, hour);
    if (hourShare <= 0) return;
    const size_t segCount = d.segments.size();
    const size_t districtCount = d.districts.size();
    const double k = d.economy.logitK;
    const double outside = std::exp(k * d.economy.outsideScore);
    const double scale = world.demandScale.empty() ? 1.0 : world.demandScale[static_cast<size_t>(type)];
    const std::vector<double>& present = world.presence[static_cast<size_t>(dayKind)][static_cast<size_t>(hour)];

    std::vector<double> attract(openIdx.size(), 0.0);
    // Signs, displays and accessibility bring in people who would otherwise pass by.
    std::vector<double> boost(openIdx.size(), 1.0);
    const Day when = world.today();
    for (size_t i = 0; i < openIdx.size(); ++i) {
        const Business& ob = world.businesses[static_cast<size_t>(openIdx[i])];
        boost[i] = (1.0 + world.fixtureDemandBoost(ob) + world.assetDemandBoost(ob)) * world.eventBusinessMult(ob.district, type, when) *
                   (ob.space >= 0 ? world.spaceQuirk(ob.space) : 1.0) *
                   (ob.acceptsCards ? 1.0 : 1.0 - world.data.economy.cardShare * world.data.economy.cashOnlyLoss) *
                   (ob.playerOwned ? 1.0 + world.upgradeEffect(ob, "crm") + world.upgradeEffect(ob, "booking") + world.upgradeEffect(ob, "line") +
                                         world.certEffect(ob, "sales")
                                   : 1.0);
    }
    // City events: festivals, storms and the like change how much people in a district spend.
    std::vector<double> eventMult(districtCount, 1.0);
    for (size_t dist = 0; dist < districtCount; ++dist) eventMult[dist] = world.eventCustomerMult(static_cast<int>(dist), type, when);
    for (size_t s = 0; s < segCount; ++s) {
        const SegmentDef& seg = d.segments[s];
        const double rate = segmentRate(world, static_cast<int>(s), type) * hourShare * mult * scale;
        if (rate <= 0) continue;
        for (size_t dist = 0; dist < districtCount; ++dist) {
            const double cell = present[dist * segCount + s] * rate * eventMult[dist];
            if (cell <= 0) continue;
            double sum = outside;
            for (size_t i = 0; i < openIdx.size(); ++i) {
                const Business& b = world.businesses[static_cast<size_t>(openIdx[i])];
                const double km = world.distanceKm(static_cast<int>(dist), b.district);
                const double location = std::exp(-km / std::max(seg.travelKm, 0.1));
                const double score = base[i][s] + seg.wLocation * location;
                attract[i] = b.awareness[s] * boost[i] * std::exp(k * score);
                sum += attract[i];
            }
            for (size_t i = 0; i < openIdx.size(); ++i) {
                const double v = cell * attract[i] / sum;
                visits[i] += v;
                if (bySegment) (*bySegment)[i][s] += v;
            }
        }
    }
}

} // namespace sim
} // namespace gp
