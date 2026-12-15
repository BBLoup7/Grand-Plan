// Growing a business without running it by hand: software that makes people faster, storage
// for more stock, more room and stations, and new product lines.
#include "GrandPlanSim/World.h"

#include <algorithm>

namespace gp {

std::vector<int> World::upgradesFor(int type, const std::string& kind) const {
    std::vector<int> out;
    const std::string& id = data.types[static_cast<size_t>(type)].id;
    for (size_t i = 0; i < data.upgrades.size(); ++i) {
        const UpgradeDef& u = data.upgrades[i];
        if ((kind.empty() || u.kind == kind) && u.forType(id)) out.push_back(static_cast<int>(i));
    }
    return out;
}

bool World::hasUpgrade(const Business& b, int def) const {
    for (const UpgradeState& u : b.upgrades) if (u.def == def) return true;
    return false;
}

double World::upgradeEffect(const Business& b, const std::string& effect, bool second) const {
    double total = 0;
    for (const UpgradeState& u : b.upgrades) {
        if (u.readyDay > day) continue;
        const UpgradeDef& def = data.upgrades[static_cast<size_t>(u.def)];
        if (def.effect == effect) total += second ? def.value2 : def.value;
    }
    return total;
}

Money World::upgradeMonthly(const Business& b, const UpgradeDef& u) const {
    double units = 1;
    if (u.blurb.find("per employee") != std::string::npos) units = static_cast<double>(std::max<size_t>(1, b.staff.size()));
    if (u.blurb.find("per vehicle") != std::string::npos) {
        int vehicles = 0;
        for (const AssetState& a : b.assets) vehicles += data.assets[static_cast<size_t>(a.def)].kind == "vehicle" ? 1 : 0;
        units = std::max(1, vehicles);
    }
    return toCents(u.monthly * units);
}

CommandResult World::addUpgrade(Id id, int def, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (def < 0 || def >= static_cast<int>(data.upgrades.size())) return CommandResult::fail("Unknown option.");
    const UpgradeDef& u = data.upgrades[static_cast<size_t>(def)];
    if (!u.forType(data.types[static_cast<size_t>(b->type)].id)) return CommandResult::fail(u.name + " does not fit this business.");
    if (hasUpgrade(*b, def)) return CommandResult::fail(b->name + " already has " + u.name + ".");
    if (static_cast<int>(b->staff.size()) < u.minStaff) return CommandResult::fail(u.name + " makes sense from " + std::to_string(u.minStaff) + " staff.");
    const Money setup = toCents(u.setup);
    const int category = u.kind == "software" ? BudgetOverhead : BudgetUpkeep;
    if (setup > 0 && budgetBlocks(*b, category, setup)) return CommandResult::fail("Over this month's budget for it.");
    CommandResult r;
    if (!spendTime("add_upgrade", viaAssistant, r)) return r;
    if (setup > 0) {
        if (u.kind == "expansion" || u.kind == "storage") {
            payFromBusiness(*b, setup, Account::Equipment, "Built: " + u.name, category);
            b->kitCost += setup; // depreciates with the rest of the fit-out
        } else {
            payFromBusiness(*b, setup, u.kind == "software" ? Account::Fees : Account::OtherExpense, "Set up: " + u.name, category);
        }
    }
    UpgradeState st;
    st.def = def;
    st.since = day;
    st.readyDay = day + std::max(1, u.days);
    b->upgrades.push_back(st);
    if (u.effect == "capacity" && u.value2 > 0 && b->space >= 0) {
        const Space& sp = spaces[static_cast<size_t>(b->space)];
        b->monthlyRent += toCents(sp.rentPerSqftYear * u.value2 / 12.0);
    }
    const Money monthly = upgradeMonthly(*b, u);
    r.message = u.name + (u.days > 1 ? " ready on " + isoDay(st.readyDay) : " ready tomorrow") + (setup > 0 ? ", " + formatMoney(setup) + " up front" : "") +
                (monthly > 0 ? ", " + formatMoney(monthly) + " a month" : "") + ".";
    if (u.effect == "capacity" && u.value2 > 0) r.message += " Rent rises with the extra space.";
    if (u.kind == "line") r.message += " Results vary; give it a month before judging.";
    return r;
}

CommandResult World::removeUpgrade(Id id, int def) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    auto it = std::find_if(b->upgrades.begin(), b->upgrades.end(), [def](const UpgradeState& u) { return u.def == def; });
    if (it == b->upgrades.end()) return CommandResult::fail("Not in use.");
    const UpgradeDef& u = data.upgrades[static_cast<size_t>(def)];
    if (u.kind == "storage" && stockValue(*b) > stockCapacity(*b) - toCents(u.value)) return CommandResult::fail("Move stock out first: there is no room for it without " + u.name + ".");
    if (u.effect == "capacity" && u.value2 > 0 && b->space >= 0) {
        b->monthlyRent = std::max<Money>(0, b->monthlyRent - toCents(spaces[static_cast<size_t>(b->space)].rentPerSqftYear * u.value2 / 12.0));
    }
    b->upgrades.erase(it);
    CommandResult r;
    r.ok = true;
    r.message = u.name + " stopped. Nothing paid up front comes back.";
    return r;
}

Money World::stockCapacity(const Business& b) const {
    double sqft = b.space >= 0 ? spaces[static_cast<size_t>(b.space)].sqft : 1000.0;
    sqft += upgradeEffect(b, "capacity", true);
    return toCents(sqft * data.economy.stockPerSqft + upgradeEffect(b, "storage"));
}

Money World::stockValue(const Business& b) const {
    double onOrder = 0;
    for (const Order& o : orders) if (o.business == b.id) onOrder += o.qty * o.unitCost;
    return b.ledger.balance(Account::Inventory) + toCents(onOrder);
}

bool World::stockFits(const Business& b, Money more) const {
    if (!b.playerOwned) return true;
    return stockValue(b) + more <= stockCapacity(b);
}

void World::settleUpgrades(Business& b) {
    if (dayOfMonthOf(day) != 1) return;
    for (const UpgradeState& st : b.upgrades) {
        const UpgradeDef& u = data.upgrades[static_cast<size_t>(st.def)];
        const Money m = upgradeMonthly(b, u);
        if (m <= 0) continue;
        if (u.kind == "software") payFromBusiness(b, m, Account::Fees, "Software: " + u.name, BudgetOverhead);
        else if (u.kind == "storage") payFromBusiness(b, m, Account::Rent, "Storage: " + u.name);
        else payFromBusiness(b, m, Account::OtherExpense, u.name, BudgetUpkeep);
    }
}

} // namespace gp
