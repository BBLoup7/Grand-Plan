// Internal helpers shared by world generation, the midnight run and the commands.
#pragma once

#include "GrandPlanSim/World.h"

#include <array>
#include <vector>

namespace gp {
namespace sim {

// Price of the business's basket relative to the market reference (1.0 = reference).
double basketIndex(const World& world, const Business& b);
// How well a price level fits a segment, 0..1 (0.5 at the reference price).
double priceFit(double basketIdx, const SegmentDef& segment);
// Choice score without the location term, 0..1.
double baseScore(const World& world, const Business& b, int segment, double basketIdx);
// Expected units of a product per served visit at the current price.
double unitsPerVisit(const World& world, const Business& b, int product, double basketIdx);
// Expected pre-tax revenue per served visit.
double revenuePerVisit(const World& world, const Business& b);
// Staff minutes needed per served visit.
double minutesPerVisit(const World& world, const Business& b);
// Visits per resident per day for a segment and a business type, before seasonality.
double segmentRate(const World& world, int segment, int type);
// Hourly customer capacity of the business's stations or registers.
double stationCapacity(const World& world, const Business& b);

// Splits one hour of demand for a business type between the open businesses of that type
// and the outside option (the background market and staying home).
// openIdx holds indices into world.businesses; base[i] holds baseScore per segment for openIdx[i].
// visits receives the expected visits for each entry of openIdx.
void allocateHour(const World& world, int type, int dayKind, int hour, double mult,
                  const std::vector<int>& openIdx,
                  const std::vector<std::array<double, kMaxSegments>>& base,
                  std::vector<double>& visits,
                  std::vector<std::array<double, kMaxSegments>>* bySegment = nullptr);

} // namespace sim
} // namespace gp
