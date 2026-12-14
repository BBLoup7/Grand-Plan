// The city plan: lots with zoning, the commercial units built on them, buying land and
// buildings, construction, and moving a business with a moving company.
#include "GrandPlanSim/World.h"
#include "SimInternal.h"

#include <algorithm>
#include <cmath>

namespace gp {

const char* zoneName(Zone zone) {
    switch (zone) {
        case Zone::Residential: return "Residential";
        case Zone::Commercial: return "Commercial";
        case Zone::MixedUse: return "Mixed-use";
        case Zone::Industrial: return "Industrial";
        case Zone::Park: return "Park";
    }
    return "?";
}

char zoneCode(Zone zone) {
    switch (zone) {
        case Zone::Residential: return 'R';
        case Zone::Commercial: return 'C';
        case Zone::MixedUse: return 'M';
        case Zone::Industrial: return 'I';
        case Zone::Park: return 'P';
    }
    return '?';
}

int World::mapWidth() const {
    int w = 1;
    for (const DistrictDef& d : data.districts) w = std::max(w, static_cast<int>(d.x) + 1);
    return w * kLotsPerSide;
}

int World::mapHeight() const {
    int h = 1;
    for (const DistrictDef& d : data.districts) h = std::max(h, static_cast<int>(d.y) + 1);
    return h * kLotsPerSide;
}

Id World::addSpace(Lot& lot, const std::string& kind, double sqft, Id landlord, Rng& rng) {
    const DistrictDef& dd = data.districts[static_cast<size_t>(lot.district)];
    Space s;
    s.id = static_cast<Id>(spaces.size());
    s.district = lot.district;
    s.kind = kind;
    s.sqft = sqft;
    const double base = kind == "restaurant" ? 22.0 : (kind == "industrial" ? 11.0 : 18.0);
    const double zoneMult = lot.zone == Zone::MixedUse ? 0.95 : 1.0;
    s.rentPerSqftYear = std::round(base * dd.rentMult * zoneMult * rng.range(0.9, 1.1) * 4.0) / 4.0;
    s.landlord = landlord;
    s.lot = lot.id;
    spaces.push_back(s);
    lot.units.push_back(s.id);
    return s.id;
}

void World::generateSpaces(Rng& rng) {
    const int L = kLotsPerSide;
    for (size_t d = 0; d < data.districts.size(); ++d) {
        const DistrictDef& dd = data.districts[d];
        const size_t first = lots.size();
        std::vector<std::pair<double, size_t>> order;
        for (int j = 0; j < L; ++j) {
            for (int i = 0; i < L; ++i) {
                Lot lot;
                lot.id = static_cast<Id>(lots.size());
                lot.district = static_cast<int>(d);
                lot.gx = static_cast<int>(dd.x) * L + i;
                lot.gy = static_cast<int>(dd.y) * L + j;
                const double ci = i - (L - 1) / 2.0;
                const double cj = j - (L - 1) / 2.0;
                order.push_back({std::sqrt(ci * ci + cj * cj) + rng.range(0.0, 0.8), lots.size()});
                lots.push_back(lot);
            }
        }
        std::sort(order.begin(), order.end());
        // Busy, cheap districts have more industry; pricey ones almost none.
        const double indShare = dd.rentMult <= 0.8 ? 0.28 : (dd.rentMult <= 1.0 ? 0.16 : 0.06);
        const int units = dd.spaces;
        const int indUnits = std::max(1, static_cast<int>(std::lround(units * indShare)));
        const int mixUnits = static_cast<int>(std::lround(units * 0.3));
        const int comUnits = std::max(1, units - indUnits - mixUnits);
        const int nC = (comUnits + 2) / 3 + 1;   // plus one empty commercial lot
        const int nM = (mixUnits + 1) / 2;
        const int nI = (indUnits + 1) / 2 + 1;   // plus one empty industrial lot
        std::vector<size_t> cLots, mLots, iLots;
        size_t k = 0;
        for (; k < order.size() && static_cast<int>(cLots.size()) < nC; ++k) cLots.push_back(order[k].second);
        for (; k < order.size() && static_cast<int>(mLots.size()) < nM; ++k) mLots.push_back(order[k].second);
        for (size_t e = order.size(); e > k && static_cast<int>(iLots.size()) < nI; --e) iLots.push_back(order[e - 1].second);
        for (size_t c : cLots) lots[c].zone = Zone::Commercial;
        for (size_t c : mLots) lots[c].zone = Zone::MixedUse;
        for (size_t c : iLots) lots[c].zone = Zone::Industrial;
        // Two parks among what is left; the rest is homes.
        std::vector<size_t> rest;
        for (size_t c = first; c < lots.size(); ++c) {
            if (lots[c].zone == Zone::Residential) rest.push_back(c);
        }
        for (int p = 0; p < 2 && !rest.empty(); ++p) {
            const size_t pick = static_cast<size_t>(rng.rangeInt(0, static_cast<int>(rest.size()) - 1));
            lots[rest[pick]].zone = Zone::Park;
            rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(pick));
        }
        // Households: about 2.5 people each, denser toward the middle.
        double weightSum = 0;
        std::vector<double> weights;
        for (size_t r = 0; r < rest.size(); ++r) {
            const double w = rng.range(0.6, 1.4);
            weights.push_back(w);
            weightSum += w;
        }
        for (size_t r = 0; r < rest.size(); ++r) lots[rest[r]].households = std::round(dd.residents / 2.5 * weights[r] / std::max(weightSum, 1e-9));
        for (size_t c = first; c < lots.size(); ++c) {
            Lot& lot = lots[c];
            switch (lot.zone) {
                case Zone::Commercial: lot.landSqft = std::round(rng.range(9000, 22000) / 500.0) * 500.0; break;
                case Zone::MixedUse: lot.landSqft = std::round(rng.range(6000, 12000) / 500.0) * 500.0; break;
                case Zone::Industrial: lot.landSqft = std::round(rng.range(20000, 45000) / 500.0) * 500.0; break;
                case Zone::Park: lot.landSqft = 40000; break;
                default: lot.landSqft = std::round(rng.range(8000, 30000) / 500.0) * 500.0; break;
            }
            if (lot.zone != Zone::Residential && lot.zone != Zone::Park) {
                lot.owner = static_cast<Id>(rng.rangeInt(0, static_cast<int>(landlords.size()) - 1));
            }
        }
        // Units: spread over the built lots; the last commercial and industrial lots stay empty land.
        auto spread = [&](std::vector<size_t>& zoneLots, int count, bool leaveEmpty, auto kindOf, auto sizeOf) {
            const size_t usable = zoneLots.size() - (leaveEmpty && zoneLots.size() > 1 ? 1 : 0);
            if (usable == 0) return;
            for (int u = 0; u < count; ++u) {
                Lot& lot = lots[zoneLots[static_cast<size_t>(u) % usable]];
                const std::string kind = kindOf();
                addSpace(lot, kind, sizeOf(kind), lot.owner, rng);
            }
            if (leaveEmpty && zoneLots.size() > 1) lots[zoneLots.back()].forSale = true;
        };
        auto shopSize = [&](const std::string& kind) {
            return std::round(rng.range(0.8, 1.4) * (kind == "restaurant" ? 1500.0 : 1700.0) / 50.0) * 50.0;
        };
        spread(cLots, comUnits, true, [&]() { return std::string(rng.chance(0.42) ? "restaurant" : "retail"); }, shopSize);
        spread(mLots, mixUnits, false, [&]() { return std::string(rng.chance(0.3) ? "restaurant" : "retail"); }, shopSize);
        spread(iLots, indUnits, true, []() { return std::string("industrial"); },
               [&](const std::string&) { return std::round(rng.range(3000, 7000) / 100.0) * 100.0; });
        for (size_t c = first; c < lots.size(); ++c) {
            if (!lots[c].units.empty() && rng.chance(0.08)) lots[c].forSale = true;
        }
    }
}

Zone World::spaceZone(Id space) const {
    if (space < 0 || space >= static_cast<Id>(spaces.size())) return Zone::Commercial;
    const Id lot = spaces[static_cast<size_t>(space)].lot;
    if (lot < 0 || lot >= static_cast<Id>(lots.size())) return Zone::Commercial;
    return lots[static_cast<size_t>(lot)].zone;
}

bool World::typeAllowedIn(int type, Zone zone) const {
    if (type < 0 || type >= static_cast<int>(data.types.size())) return false;
    return data.types[static_cast<size_t>(type)].zones.find(zoneCode(zone)) != std::string::npos;
}

bool World::spaceFits(int type, Id space) const {
    if (type < 0 || type >= static_cast<int>(data.types.size())) return false;
    if (space < 0 || space >= static_cast<Id>(spaces.size())) return false;
    const Space& s = spaces[static_cast<size_t>(space)];
    if (s.readyDay > day) return false;
    const Zone z = spaceZone(space);
    if (!typeAllowedIn(type, z)) return false;
    return s.kind == data.types[static_cast<size_t>(type)].spaceType || (s.kind == "industrial" && z == Zone::Industrial);
}

std::vector<Id> World::vacantSpacesFor(int type) const {
    std::vector<Id> out;
    for (const Space& s : spaces) {
        if (s.tenant == kNoId && spaceFits(type, s.id)) out.push_back(s.id);
    }
    return out;
}

Money World::lotPrice(const Lot& lot) const {
    const DistrictDef& dd = data.districts[static_cast<size_t>(lot.district)];
    const double perSqft = (lot.zone == Zone::Industrial ? 8.0 : 16.0) * dd.rentMult;
    double value = lot.landSqft * perSqft;
    for (Id sid : lot.units) {
        const Space& s = spaces[static_cast<size_t>(sid)];
        value += s.rentPerSqftYear * s.sqft / 0.075;
    }
    return toCents(std::round(value / 1000.0) * 1000.0);
}

Money World::constructionCost(const std::string& kind, double sqft) const {
    const double perSqft = kind == "restaurant" ? 260.0 : (kind == "industrial" ? 140.0 : 210.0);
    return toCents(perSqft * sqft);
}

CommandResult World::buyLot(Id lotId) {
    if (lotId < 0 || lotId >= static_cast<Id>(lots.size())) return CommandResult::fail("Unknown lot.");
    Lot& lot = lots[static_cast<size_t>(lotId)];
    if (lot.owner == kPlayerLandlord) return CommandResult::fail("You already own it.");
    if (lot.zone == Zone::Residential || lot.zone == Zone::Park) return CommandResult::fail("Homes and parks are not for sale to you.");
    if (!lot.forSale) return CommandResult::fail("The owner is not selling.");
    const Money price = lotPrice(lot);
    if (personalCash() < price) return CommandResult::fail("You need " + formatMoney(price) + " in your personal account.");
    CommandResult r;
    if (!spendTime("buy_lot", false, r)) return r;
    player.ledger.post(day, "Bought property", {{Account::Investments, price}, {Account::Cash, -price}});
    lot.owner = kPlayerLandlord;
    lot.forSale = false;
    for (Id sid : lot.units) spaces[static_cast<size_t>(sid)].landlord = kPlayerLandlord;
    r.message = "You own it now (" + formatMoney(price) + "). Tenants pay you rent on the 1st; property tax is about 1.2% a year.";
    return r;
}

CommandResult World::buildOnLot(Id lotId, int count, const std::string& kind) {
    if (lotId < 0 || lotId >= static_cast<Id>(lots.size())) return CommandResult::fail("Unknown lot.");
    Lot& lot = lots[static_cast<size_t>(lotId)];
    if (lot.owner != kPlayerLandlord) return CommandResult::fail("Buy the lot first.");
    if (lot.buildingReady > day) return CommandResult::fail("A building is already going up.");
    const bool shop = kind == "retail" || kind == "restaurant";
    if (lot.zone == Zone::Industrial ? kind != "industrial" : !shop) return CommandResult::fail("The zoning here does not allow that kind of building.");
    if (count < 1 || count > 4) return CommandResult::fail("Build 1 to 4 units at a time.");
    const double unitSqft = kind == "industrial" ? 4000.0 : (kind == "restaurant" ? 1600.0 : 1500.0);
    double used = 0;
    for (Id sid : lot.units) used += spaces[static_cast<size_t>(sid)].sqft;
    if (used + unitSqft * count > lot.landSqft * 0.6) return CommandResult::fail("Not enough land: buildings may cover 60% of the lot.");
    const Money cost = constructionCost(kind, unitSqft) * count;
    if (personalCash() < cost) return CommandResult::fail("Construction costs " + formatMoney(cost) + "; you need it in your personal account.");
    CommandResult r;
    if (!spendTime("build_lot", false, r)) return r;
    player.ledger.post(day, "Construction", {{Account::Investments, cost}, {Account::Cash, -cost}});
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), static_cast<std::uint64_t>(lotId) + 5011u));
    const Day ready = day + 75;
    for (int u = 0; u < count; ++u) {
        const Id sid = addSpace(lot, kind, unitSqft, kPlayerLandlord, rng);
        spaces[static_cast<size_t>(sid)].readyDay = ready;
    }
    lot.buildingReady = ready;
    r.message = "Construction started: " + std::to_string(count) + " " + kind + " unit" + (count == 1 ? "" : "s") + ", ready " + formatDay(ready) + ".";
    return r;
}

std::vector<MoveQuote> World::quoteMoves(Id id, Id space) const {
    std::vector<MoveQuote> out;
    const Business* b = findBusiness(id);
    if (!b || space < 0 || space >= static_cast<Id>(spaces.size())) return out;
    const double km = distanceKm(b->district, spaces[static_cast<size_t>(space)].district);
    const double load = toDollars(b->kitCost);
    const int moving = data.typeIndex("moving");
    for (const Business& m : businesses) {
        if (m.type != moving || m.state != BizState::Open || m.id == id) continue;
        // Their price list sets the quote: dearer movers charge more but tend to be better.
        const ProductDef& house = data.types[static_cast<size_t>(moving)].products[1];
        const double priceIdx = m.products.size() > 1 && house.basePrice > 0 ? m.products[1].price / house.basePrice : 1.0;
        const double q = storeQuality(m);
        MoveQuote mq;
        mq.mover = m.id;
        mq.name = m.name;
        mq.price = toCents(std::round((1500.0 + load * 0.05 + km * 75.0) * priceIdx / 10.0) * 10.0);
        mq.days = 2 + (b->kitTier >= 2 ? 1 : 0) + (q < 0.5 ? 1 : 0);
        mq.reliability = clampValue(0.75 + 0.25 * q, 0.5, 0.99);
        out.push_back(mq);
    }
    std::sort(out.begin(), out.end(), [](const MoveQuote& x, const MoveQuote& y) { return x.price < y.price; });
    MoveQuote self;
    self.name = "Do it yourself with a rented truck (8 hours of your time)";
    self.price = toCents(std::round(450.0 + km * 20.0));
    self.days = 5;
    self.reliability = 0.7;
    out.push_back(self);
    return out;
}

CommandResult World::relocate(Id id, Id space, int quote) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Open && b->state != BizState::Setup) return CommandResult::fail("Only a launched business can move.");
    if (space < 0 || space >= static_cast<Id>(spaces.size()) || space == b->space) return CommandResult::fail("Pick another space.");
    if (spaces[static_cast<size_t>(space)].tenant != kNoId) return CommandResult::fail("That space is taken.");
    if (!spaceFits(b->type, space)) return CommandResult::fail("Zoning or the kind of space does not allow a " + data.types[static_cast<size_t>(b->type)].name + " there.");
    const std::vector<MoveQuote> quotes = quoteMoves(id, space);
    if (quote < 0 || quote >= static_cast<int>(quotes.size())) return CommandResult::fail("Pick a quote.");
    const MoveQuote q = quotes[static_cast<size_t>(quote)];
    Space& to = spaces[static_cast<size_t>(space)];
    const Money newDeposit = toCents((to.rentPerSqftYear + data.economy.camPerSqftYear) * to.sqft / 12.0) * 2;
    const Money oldDeposit = b->ledger.balance(Account::Deposits);
    const Money need = q.price + std::max<Money>(0, newDeposit - oldDeposit);
    if (b->ledger.cash() + creditAvailable(b->creditLine) + creditAvailable(b->creditCard) < need) {
        return CommandResult::fail("The move needs " + formatMoney(need) + " (movers and the new deposit).");
    }
    CommandResult r;
    if (!spendTime(q.mover == kNoId ? "self_move" : "arrange_move", false, r)) return r;
    payFromBusiness(*b, q.price, Account::OtherExpense, "Moving: " + q.name);
    if (q.mover != kNoId) {
        Business& m = businesses[static_cast<size_t>(q.mover)];
        m.ledger.post(day, "Commercial move for " + b->name, {{Account::Cash, q.price}, {Account::Revenue, -q.price}});
    }
    // Swap deposits: the old landlord refunds, the new one is paid.
    b->ledger.post(day, "Deposit refunded", {{Account::Cash, oldDeposit}, {Account::Deposits, -oldDeposit}});
    if (b->ledger.cash() < newDeposit) drawCredit(*b, newDeposit - b->ledger.cash());
    b->ledger.post(day, "Lease deposit", {{Account::Deposits, newDeposit}, {Account::Cash, -newDeposit}});
    Space& from = spaces[static_cast<size_t>(b->space)];
    from.tenant = kNoId;
    from.lastType = b->type;
    const bool builtOut = to.lastType == b->type;
    to.tenant = b->id;
    to.fittedType = -1;
    b->space = space;
    b->district = to.district;
    b->monthlyRent = toCents((to.rentPerSqftYear + data.economy.camPerSqftYear) * to.sqft / 12.0);
    const int days = q.days + (builtOut ? 0 : data.types[static_cast<size_t>(b->type)].fitoutDays / 2);
    b->state = BizState::Setup;
    b->readyDay = day + days;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), static_cast<std::uint64_t>(id) + 7019u));
    std::string damage;
    if (!rng.chance(q.reliability)) {
        b->kitCondition = std::max(0.0, b->kitCondition - 0.12);
        damage = " Some equipment was damaged on the way.";
    }
    r.message = b->name + " is moving with " + q.name + " for " + formatMoney(q.price) + ". Closed until " + formatDay(b->readyDay) + "." + damage;
    return r;
}

} // namespace gp
