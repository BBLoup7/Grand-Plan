// Builds a new city: districts, consumer agents, commercial spaces, AI businesses and staff.
#include "SimInternal.h"

#include <algorithm>
#include <cmath>

namespace gp {

const char* bizStateName(BizState state) {
    switch (state) {
    case BizState::Planning: return "Planning";
    case BizState::Setup: return "Setting up";
    case BizState::Open: return "Open";
    case BizState::Closed: return "Closed";
    case BizState::Bankrupt: return "Bankrupt";
    }
    return "?";
}

const char* aiStyleName(AiStyle style) {
    switch (style) {
    case AiStyle::Cautious: return "Cautious";
    case AiStyle::Aggressive: return "Aggressive";
    case AiStyle::QualityFocused: return "Quality-focused";
    case AiStyle::CostCutter: return "Cost-cutter";
    }
    return "?";
}

double ProductState::stock() const {
    double total = 0;
    for (const StockLot& lot : lots) total += lot.qty;
    return total;
}

double ProductState::expiringWithin(Day today, int days) const {
    double total = 0;
    for (const StockLot& lot : lots) {
        if (lot.expires <= today + days) total += lot.qty;
    }
    return total;
}

namespace {

int pickWeighted(Rng& rng, const std::vector<double>& weights) {
    double total = 0;
    for (double w : weights) total += std::max(w, 0.0);
    if (total <= 0) return 0;
    double roll = rng.uniform() * total;
    for (size_t i = 0; i < weights.size(); ++i) {
        roll -= std::max(weights[i], 0.0);
        if (roll < 0) return static_cast<int>(i);
    }
    return static_cast<int>(weights.size()) - 1;
}

} // namespace

bool World::create(const GameData& gameData, std::uint64_t worldSeed, Day firstDay, std::string& error) {
    *this = World();
    data = gameData;
    seed = worldSeed;
    // The city starts two months before the player arrives and runs on its own until then,
    // so every business has a track record, reviews and news on the player's first day.
    const Day warmup = 60;
    day = firstDay - warmup;
    startDay = day;
    if (data.types.empty() || data.districts.empty() || data.segments.empty()) {
        error = "Game data is empty";
        return false;
    }

    Rng rng(mixSeed(seed, 0xC1A7, 1));

    player = Player();
    player.creditScore = data.economy.startCreditScore;
    player.minutesLeft = data.economy.budgetMinutes;

    for (size_t i = 0; i < data.landlordNames.size(); ++i) {
        Landlord l;
        l.id = static_cast<Id>(landlords.size());
        l.name = data.landlordNames[i];
        landlords.push_back(l);
    }
    if (landlords.empty()) landlords.push_back(Landlord{0, "City Property Co"});

    initEconomy(rng);
    generateAgents(rng);
    buildDerived();
    generateSpaces(rng);

    // AI businesses, spread over districts by population and jobs.
    for (size_t t = 0; t < data.types.size(); ++t) {
        for (int n = 0; n < data.types[t].aiCount; ++n) {
            std::vector<Id> free = vacantSpaces(data.types[t].spaceType);
            if (free.empty()) free = vacantSpaces("");
            if (free.empty()) break;
            std::vector<double> weights;
            for (Id sid : free) {
                const DistrictDef& dd = data.districts[static_cast<size_t>(spaces[static_cast<size_t>(sid)].district)];
                weights.push_back(dd.residents + dd.jobs * 0.6 + 1.0);
            }
            const Id spaceId = free[static_cast<size_t>(pickWeighted(rng, weights))];
            generateAiBusiness(rng, static_cast<int>(t), spaceId);
        }
    }

    // Many vacant spaces were left by an earlier tenant, so a business of the same kind can
    // move in after a short refresh instead of a full build-out.
    for (Space& s : spaces) {
        if (s.tenant != kNoId || !rng.chance(0.55)) continue;
        std::vector<int> fits;
        for (size_t t = 0; t < data.types.size(); ++t) {
            if (data.types[t].spaceType == s.kind) fits.push_back(static_cast<int>(t));
        }
        if (!fits.empty()) s.lastType = fits[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(fits.size()) - 1))];
    }

    calibrateDemand();

    // Staff every AI business for the demand it should expect, then stock it.
    for (Business& b : businesses) setupAiOperations(b, rng);

    // Unemployed people looking for work in each role.
    for (size_t r = 0; r < data.roles.size(); ++r) {
        const int count = data.roles[r].id == "manager" ? 6 : 25;
        for (int n = 0; n < count; ++n) generatePerson(rng, static_cast<int>(r), 0.0);
    }

    // A few AI owners are ready to sell.
    for (Business& b : businesses) {
        if (rng.chance(0.06)) {
            const double annualProfit = std::max(0.08 * data.types[static_cast<size_t>(b.type)].typicalRevenue, 10000.0);
            b.askingPrice = toCents(annualProfit * rng.range(2.2, 3.2) + toDollars(b.ledger.balance(Account::Inventory)));
            b.listedDay = day;
        }
    }

    // The player's personal credit line from the first bank.
    Loan line;
    line.id = static_cast<Id>(loans.size());
    line.bank = 0;
    line.borrowerBusiness = kNoId;
    line.creditLine = true;
    line.limit = toCents(data.economy.startCreditLine);
    line.termMonths = data.economy.startCreditLineMonths;  // repaid over ten years: no requirements to get it
    line.rate = macro.primeRate + data.economy.creditLinePremium;
    line.purpose = "Starter line of credit";
    loans.push_back(line);
    player.creditLine = line.id;

    initAchievements();
    const int startScore = player.creditScore;
    while (day < firstDay) runMidnight();
    player = Player();
    player.creditScore = startScore;
    player.minutesLeft = data.economy.budgetMinutes;
    player.creditLine = line.id;
    player.bankTrust.assign(data.banks.size(), 0.0);
    if (!player.bankTrust.empty()) player.bankTrust[0] = 20.0;  // the bank that gave you the starter line knows you a little
    for (Business& b : businesses) b.ownerShiftStart = b.ownerShiftEnd = -1;
    inbox.clear();
    briefing.clear();
    addNews("City", "Welcome to Calder. " + std::to_string(businesses.size()) + " businesses are trading across " +
                        std::to_string(data.districts.size()) + " districts.");
    briefing.push_back("Your first day. You have no money yet, a fair credit score and a " +
                       formatMoneyShort(line.limit) + " personal credit line.");
    briefing.push_back("Pick a business type and a vacant space to plan your first business (free), then apply for a loan.");
    return true;
}

void World::generateAgents(Rng& rng) {
    const size_t segCount = data.segments.size();
    const int touristSeg = data.segmentIndex("tourists");
    const int studentSeg = data.segmentIndex("students");
    const int wealthySeg = data.segmentIndex("wealthy");
    std::vector<double> residentWeights;
    std::vector<double> jobWeights;
    std::vector<double> studentWeights;
    for (const DistrictDef& dd : data.districts) {
        residentWeights.push_back(dd.residents);
        jobWeights.push_back(dd.jobs);
        studentWeights.push_back(dd.students * dd.residents);
    }
    agents.clear();
    agents.reserve(static_cast<size_t>(data.economy.agentCount));
    for (int n = 0; n < data.economy.agentCount; ++n) {
        Agent a;
        a.home = static_cast<std::int16_t>(pickWeighted(rng, residentWeights));
        const DistrictDef& home = data.districts[static_cast<size_t>(a.home)];
        std::vector<double> mix(segCount, 0.0);
        for (size_t s = 0; s < segCount; ++s) mix[s] = data.segments[s].share;
        if (touristSeg >= 0) mix[static_cast<size_t>(touristSeg)] = 0; // tourists are visitors, not residents
        if (studentSeg >= 0) mix[static_cast<size_t>(studentSeg)] = home.students;
        if (wealthySeg >= 0) mix[static_cast<size_t>(wealthySeg)] *= home.wealth / 0.4;
        a.segment = static_cast<std::int16_t>(pickWeighted(rng, mix));
        const SegmentDef& seg = data.segments[static_cast<size_t>(a.segment)];
        a.work = -1;
        if (rng.chance(seg.commuteShare)) {
            a.work = static_cast<std::int16_t>(pickWeighted(rng, a.segment == studentSeg ? studentWeights : jobWeights));
        }
        agents.push_back(a);
    }
}

void World::buildDerived() {
    const size_t dc = data.districts.size();
    const size_t sc = data.segments.size();
    distanceTable.assign(dc * dc, 0.0);
    for (size_t a = 0; a < dc; ++a) {
        for (size_t b = 0; b < dc; ++b) {
            const double dx = data.districts[a].x - data.districts[b].x;
            const double dy = data.districts[a].y - data.districts[b].y;
            const double km = std::sqrt(dx * dx + dy * dy) * data.economy.kmPerGrid;
            distanceTable[a * dc + b] = a == b ? 0.8 : km;
        }
    }

    const int touristSeg = data.segmentIndex("tourists");
    const int studentSeg = data.segmentIndex("students");
    const double touristShare = touristSeg >= 0 ? data.segments[static_cast<size_t>(touristSeg)].share : 0.0;
    const double agentWeight = agents.empty() ? 0.0 : data.economy.population * (1.0 - touristShare) / static_cast<double>(agents.size());
    double tourismTotal = 0;
    for (const DistrictDef& dd : data.districts) tourismTotal += dd.tourism;

    for (int kind = 0; kind < 2; ++kind) {
        for (int h = 0; h < kHoursPerDay; ++h) {
            std::vector<double>& cell = presence[static_cast<size_t>(kind)][static_cast<size_t>(h)];
            cell.assign(dc * sc, 0.0);
            for (const Agent& a : agents) {
                int where = a.home;
                if (kind == 0 && a.work >= 0) {
                    const bool student = a.segment == studentSeg;
                    const bool atWork = student ? (h >= 8 && h < 15) : (h >= 9 && h < 17);
                    if (atWork) where = a.work;
                }
                cell[static_cast<size_t>(where) * sc + static_cast<size_t>(a.segment)] += agentWeight;
            }
            if (touristSeg >= 0 && tourismTotal > 0 && h >= 8 && h < 23) {
                const double tourists = data.economy.population * touristShare;
                for (size_t d = 0; d < dc; ++d) {
                    cell[d * sc + static_cast<size_t>(touristSeg)] += tourists * data.districts[d].tourism / tourismTotal;
                }
            }
        }
    }
}

void World::generateSpaces(Rng& rng) {
    for (size_t d = 0; d < data.districts.size(); ++d) {
        const DistrictDef& dd = data.districts[d];
        for (int n = 0; n < dd.spaces; ++n) {
            Space s;
            s.id = static_cast<Id>(spaces.size());
            s.district = static_cast<int>(d);
            s.kind = rng.chance(0.42) ? "restaurant" : "retail";
            const bool restaurant = s.kind == "restaurant";
            s.sqft = std::round(rng.range(0.8, 1.4) * (restaurant ? 1500.0 : 1700.0) / 50.0) * 50.0;
            const double base = restaurant ? 22.0 : 18.0;
            s.rentPerSqftYear = std::round(base * dd.rentMult * rng.range(0.9, 1.1) * 4.0) / 4.0;
            s.landlord = static_cast<Id>(rng.rangeInt(0, static_cast<int>(landlords.size()) - 1));
            spaces.push_back(s);
        }
    }
}

std::string World::randomName(Rng& rng) const {
    const std::string& first = data.firstNames[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(data.firstNames.size()) - 1))];
    const std::string& last = data.lastNames[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(data.lastNames.size()) - 1))];
    return first + " " + last;
}

Id World::generatePerson(Rng& rng, int role, double skillBias) {
    Employee e;
    e.id = static_cast<Id>(people.size());
    e.name = randomName(rng);
    e.role = role;
    e.specialist = rng.chance(0.15);
    e.skill = clampValue(0.5 + 0.16 * rng.gaussian() + skillBias + (e.specialist ? 0.15 : 0.0), 0.05, 0.98);
    e.finance = clampValue(0.35 + 0.2 * rng.gaussian() + (data.roles[static_cast<size_t>(role)].id == "assistant" ? 0.2 : 0.0), 0.05, 0.95);
    const double median = data.roles[static_cast<size_t>(role)].medianWage;
    e.expectedWage = std::max(data.economy.minWage, median * (0.75 + 0.5 * e.skill) * (e.specialist ? 1.15 : 1.0));
    e.expectedWage = std::round(e.expectedWage * 4.0) / 4.0;
    e.wage = e.expectedWage;
    e.morale = rng.range(0.6, 0.8);
    e.loyalty = rng.range(0.2, 0.4);
    const double roll = rng.uniform();
    e.ambition = roll < 0.45 ? 0 : (roll < 0.75 ? 1 : (roll < 0.92 ? 2 : 3));
    const double width = 0.25;
    const double centre = clampValue(e.skill + rng.range(-0.1, 0.1), 0.0, 1.0);
    e.shownLo = std::max(0.0, centre - width);
    e.shownHi = std::min(1.0, centre + width);
    initPersonality(e, rng);
    people.push_back(e);
    return e.id;
}

Id World::generateAiBusiness(Rng& rng, int type, Id spaceId) {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    Space& space = spaces[static_cast<size_t>(spaceId)];
    Business b;
    b.id = static_cast<Id>(businesses.size());
    b.type = type;
    b.playerOwned = false;
    b.style = static_cast<AiStyle>(rng.rangeInt(0, 3));
    b.state = BizState::Open;
    b.space = spaceId;
    b.district = space.district;
    b.kitTier = 1 + pickWeighted(rng, {0.3, 0.5, 0.2});
    if (b.style == AiStyle::QualityFocused && b.kitTier < 3 && rng.chance(0.5)) ++b.kitTier;
    std::vector<int> supplierOptions;
    for (size_t s = 0; s < data.suppliers.size(); ++s) {
        if (data.suppliers[s].typeId == t.id) supplierOptions.push_back(static_cast<int>(s));
    }
    b.supplier = supplierOptions.empty() ? 0 : supplierOptions[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(supplierOptions.size()) - 1))];

    const std::vector<std::string>* suffixes = nullptr;
    auto it = data.businessNameSuffixes.find(t.id);
    if (it != data.businessNameSuffixes.end() && !it->second.empty()) suffixes = &it->second;
    const std::string suffix = suffixes ? (*suffixes)[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(suffixes->size()) - 1))] : t.name;
    // Names stay unique across the city's history so news never reads as the same shop twice.
    auto nameTaken = [this](const std::string& n) {
        for (const Business& o : businesses) {
            if (o.name == n) return true;
        }
        return false;
    };
    for (int attempt = 0; attempt < 12; ++attempt) {
        if (rng.chance(0.5)) {
            b.name = data.lastNames[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(data.lastNames.size()) - 1))] + " " + suffix;
        } else {
            b.name = data.districts[static_cast<size_t>(b.district)].name + " " + suffix;
        }
        if (!nameTaken(b.name)) break;
    }
    if (nameTaken(b.name)) {
        const std::string base = b.name;
        for (int n = 2; nameTaken(b.name); ++n) b.name = base + " " + std::to_string(n);
    }

    initProducts(b);
    const double priceLevel = rng.range(0.92, 1.08) * (b.kitTier == 3 ? 1.08 : (b.kitTier == 1 ? 0.95 : 1.0)) *
                              (b.style == AiStyle::CostCutter ? 0.95 : 1.0);
    for (size_t p = 0; p < b.products.size(); ++p) {
        b.products[p].price = std::round(t.products[p].basePrice * priceLevel * 4.0) / 4.0 - 0.01;
        if (b.products[p].price < 0.5) b.products[p].price = t.products[p].basePrice;
    }
    defaultHours(b);
    if (rng.chance(0.3)) {
        for (int wd = 0; wd < kDaysPerWeek; ++wd) {
            b.closeHour[static_cast<size_t>(wd)] = static_cast<std::int8_t>(std::min(23, b.closeHour[static_cast<size_t>(wd)] + 1));
        }
    }
    if (t.id == "salon" && rng.chance(0.6)) { b.openHour[6] = 0; b.closeHour[6] = 0; } // many salons close Sundays

    for (size_t s = 0; s < data.segments.size(); ++s) {
        b.reputation[s] = clampValue(0.55 + 0.12 * rng.gaussian() + 0.1 * (b.kitTier - 2), 0.15, 0.95);
        b.awareness[s] = clampValue(rng.range(0.35, 0.65), 0.05, 0.95);
    }
    b.service = rng.range(0.6, 0.8);
    // Established shops show their age, and many have built signs and ramps over the years.
    b.kitCondition = rng.range(0.45, 1.0);
    auto addFixture = [&](const char* id) {
        for (size_t f = 0; f < data.fixtures.size(); ++f) {
            if (data.fixtures[f].id == id) b.fixtures.push_back(FixtureState{static_cast<int>(f), rng.range(0.4, 1.0), day - rng.rangeInt(30, 1500)});
        }
    };
    if (rng.chance(0.7)) addFixture(rng.chance(0.6) ? "front1" : "front2");
    if (rng.chance(0.25)) addFixture(rng.chance(0.7) ? "roadsign1" : "roadsign2");
    if (rng.chance(0.4)) addFixture(rng.chance(0.6) ? "access1" : "access2");
    b.openedDay = day - rng.rangeInt(120, 3650);
    b.reviewCount = rng.rangeInt(5, 30) + (day - b.openedDay) / rng.rangeInt(8, 25);

    space.tenant = b.id;
    space.lastType = type;
    b.monthlyRent = toCents((space.rentPerSqftYear + data.economy.camPerSqftYear) * space.sqft / 12.0);

    // Opening balance sheet: a partly depreciated kit, a lease deposit and working cash.
    double kitCost = 0;
    for (const KitTierDef& k : t.kits) if (k.tier == b.kitTier) kitCost = k.cost;
    b.kitCost = toCents(kitCost);
    const Money depreciated = toCents(kitCost * rng.range(0.1, 0.6));
    const Money deposit = b.monthlyRent * 2;
    const Money cash = toCents(t.typicalRevenue / 12.0 * rng.range(0.6, 1.4));
    b.ledger.post(day, "Opening balance", {{Account::Equipment, b.kitCost},
                                           {Account::AccumulatedDepreciation, -depreciated},
                                           {Account::Deposits, deposit},
                                           {Account::Cash, cash},
                                           {Account::OwnerEquity, -(b.kitCost - depreciated + deposit + cash)}});

    for (const std::string& pid : t.permits) {
        PermitState ps;
        ps.permit = data.permitIndex(pid);
        ps.expires = day + rng.rangeInt(30, 365);
        b.permits.push_back(ps);
    }

    // AI businesses carry a bank credit line for bad weeks.
    Loan line;
    line.id = static_cast<Id>(loans.size());
    line.bank = rng.rangeInt(0, static_cast<int>(data.banks.size()) - 1);
    line.borrowerBusiness = b.id;
    line.creditLine = true;
    line.limit = toCents(t.typicalRevenue * 0.08);
    line.rate = macro.primeRate + 0.03;
    line.purpose = "Business credit line";
    loans.push_back(line);
    b.creditLine = line.id;

    businesses.push_back(b);
    return b.id;
}

void World::setupAiOperations(Business& b, Rng& rng) {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const int role = data.roleIndex(t.staffRole);
    // Owners staff differently: cost-cutters run lean, quality-focused owners keep a spare.
    int headcount = (shiftsNeeded(b) + 4) / 5 + rng.rangeInt(-1, 1);
    if (b.style == AiStyle::CostCutter) --headcount;
    if (b.style == AiStyle::QualityFocused) ++headcount;
    headcount = std::max(2, headcount);
    for (int n = 0; n < headcount; ++n) {
        const Id pid = generatePerson(rng, role, 0.0);
        Employee& e = people[static_cast<size_t>(pid)];
        e.employer = b.id;
        e.wage = e.expectedWage;
        e.hiredDay = day - rng.rangeInt(30, 2000);
        e.loyalty = rng.range(0.3, 0.7);
        e.shownLo = std::max(0.0, e.skill - 0.15);
        e.shownHi = std::min(1.0, e.skill + 0.15);
        b.staff.push_back(pid);
    }
    scheduleStaff(b);

    const double visits = expectedDailyVisits(b);
    const double idx = sim::basketIndex(*this, b);
    const SupplierDef& sup = data.suppliers[static_cast<size_t>(b.supplier)];
    for (size_t p = 0; p < b.products.size(); ++p) {
        const ProductDef& def = t.products[p];
        ProductState& ps = b.products[p];
        if (!def.stocked) continue;
        const double daily = visits * sim::unitsPerVisit(*this, b, static_cast<int>(p), idx);
        const double lead = static_cast<double>(sup.leadDays);
        ps.reorderPoint = std::ceil(daily * (lead + 1.0));
        ps.orderUpTo = std::ceil(daily * std::max(lead + 1.2, std::min(static_cast<double>(def.shelfLifeDays), lead + 6.0)));
        StockLot lot;
        lot.qty = ps.orderUpTo;
        lot.expires = day + def.shelfLifeDays;
        lot.unitCost = def.unitCost * sup.priceMult;
        ps.lots.push_back(lot);
        const Money value = toCents(lot.qty * lot.unitCost);
        b.ledger.post(day, "Opening stock", {{Account::Inventory, value}, {Account::OwnerEquity, -value}});
    }
}

void World::calibrateDemand() {
    // Scale each business type's demand so that, on an average day, the AI businesses
    // earn the typical revenue from the economy tables. Player levers then move real
    // businesses up or down from that baseline.
    demandScale.assign(data.types.size(), 1.0);
    for (Business& b : businesses) b.expectedDemand.fill(0.0);
    for (size_t t = 0; t < data.types.size(); ++t) {
        std::vector<int> idx;
        for (const Business& b : businesses) {
            if (b.type == static_cast<int>(t) && b.state == BizState::Open) idx.push_back(b.id);
        }
        if (idx.empty()) continue;
        double revenue = 0;
        std::vector<std::array<double, kMaxSegments>> base(idx.size());
        for (size_t i = 0; i < idx.size(); ++i) {
            const Business& b = businesses[static_cast<size_t>(idx[i])];
            const double bi = sim::basketIndex(*this, b);
            for (size_t s = 0; s < data.segments.size(); ++s) base[i][s] = sim::baseScore(*this, b, static_cast<int>(s), bi);
        }
        std::vector<std::vector<double>> hourly(idx.size(), std::vector<double>(kHoursPerDay, 0.0));
        for (int wd = 0; wd < kDaysPerWeek; ++wd) {
            const int kind = wd >= 5 ? 1 : 0;
            const double mult = data.weekdayMult(data.types[t].weekdayCurve, wd);
            for (int h = 0; h < kHoursPerDay; ++h) {
                std::vector<int> open;
                std::vector<std::array<double, kMaxSegments>> openBase;
                std::vector<size_t> map;
                for (size_t i = 0; i < idx.size(); ++i) {
                    if (businesses[static_cast<size_t>(idx[i])].openToday(wd, h)) {
                        open.push_back(idx[i]);
                        openBase.push_back(base[i]);
                        map.push_back(i);
                    }
                }
                std::vector<double> visits;
                sim::allocateHour(*this, static_cast<int>(t), kind, h, mult, open, openBase, visits);
                for (size_t j = 0; j < open.size(); ++j) {
                    hourly[map[j]][static_cast<size_t>(h)] += visits[j] / kDaysPerWeek;
                    revenue += visits[j] / kDaysPerWeek * sim::revenuePerVisit(*this, businesses[static_cast<size_t>(open[j])]);
                }
            }
        }
        const double target = static_cast<double>(idx.size()) * data.types[t].typicalRevenue / 365.0;
        const double scale = revenue > 0 ? target / revenue : 1.0;
        demandScale[t] = scale;
        for (size_t i = 0; i < idx.size(); ++i) {
            Business& b = businesses[static_cast<size_t>(idx[i])];
            for (int h = 0; h < kHoursPerDay; ++h) b.expectedDemand[static_cast<size_t>(h)] = hourly[i][static_cast<size_t>(h)] * scale;
        }
    }
}

void World::initAchievements() {
    achievements = {
        {"first_loan", "The bank says yes", -1},
        {"first_launch", "Open for business", -1},
        {"first_sale", "First customer served", -1},
        {"first_hire", "First hire", -1},
        {"first_ad", "Getting the word out", -1},
        {"profitable_day", "First profitable day", -1},
        {"profitable_month", "First profitable month", -1},
        {"hundred_customers", "100 customers in one day", -1},
        {"five_star", "A five-star review", -1},
        {"loan_repaid", "Debt free: a loan repaid", -1},
        {"second_business", "Two businesses", -1},
    };
}

} // namespace gp
