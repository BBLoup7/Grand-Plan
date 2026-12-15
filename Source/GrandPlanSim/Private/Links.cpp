// Niches and links: a business can aim at a narrower crowd, and businesses trade with each other.
// Suppliers win monthly contracts from other kinds of business; two of the player's own can supply
// each other and keep the margin in the group (vertical integration).
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>

namespace gp {

std::vector<int> World::nichesFor(int type) const {
    std::vector<int> out;
    for (size_t i = 0; i < data.niches.size(); ++i) if (data.niches[i].type == type) out.push_back(static_cast<int>(i));
    return out;
}

CommandResult World::setNiche(Id id, int niche) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (niche == b->niche) return CommandResult::fail("Already positioned there.");
    if (niche >= 0) {
        if (niche >= static_cast<int>(data.niches.size()) || data.niches[static_cast<size_t>(niche)].type != b->type) return CommandResult::fail("That niche does not fit.");
        const NicheDef& n = data.niches[static_cast<size_t>(niche)];
        if (b->kitTier < n.minTier) return CommandResult::fail(n.name + " needs better equipment (tier " + std::to_string(n.minTier) + "). Renovate first.");
    }
    CommandResult r;
    if (!spendTime("set_niche", false, r)) return r;
    const Money cost = b->state == BizState::Planning ? 0 : toCents(2500.0);
    if (cost > 0) payFromBusiness(*b, cost, Account::Marketing, "Repositioning: signs, menu and website", BudgetMarketing);
    // A new direction confuses some regulars for a while.
    if (b->state != BizState::Planning) {
        for (size_t s = 0; s < data.segments.size(); ++s) b->awareness[s] = std::max(0.02, b->awareness[s] * 0.92);
    }
    b->niche = niche;
    r.message = niche < 0 ? b->name + " now aims at everyone." : b->name + " is now a " + data.niches[static_cast<size_t>(niche)].name + ".";
    if (cost > 0) r.message += " New signs and menus cost " + formatMoney(cost) + "; some regulars need time to notice.";
    return r;
}

double World::nicheSegmentMult(const Business& b, int segment) const {
    if (b.niche < 0 || b.niche >= static_cast<int>(data.niches.size())) return 1.0;
    const NicheDef& n = data.niches[static_cast<size_t>(b.niche)];
    const std::string& seg = data.segments[static_cast<size_t>(segment)].id;
    double m = 1.0;
    for (const auto& p : n.segments) if (p.first == seg) m = p.second;
    // Without the equipment the niche promises, customers notice.
    if (b.kitTier < n.minTier) m = 1.0 + 0.4 * (m - 1.0);
    return m;
}

double World::nicheTicket(const Business& b) const {
    if (b.niche < 0 || b.niche >= static_cast<int>(data.niches.size())) return 1.0;
    return data.niches[static_cast<size_t>(b.niche)].ticket;
}

std::vector<int> World::linksFrom(int supplierType) const {
    std::vector<int> out;
    for (size_t i = 0; i < data.links.size(); ++i) if (data.links[i].supplier == supplierType) out.push_back(static_cast<int>(i));
    return out;
}

std::vector<int> World::linksTo(int buyerType) const {
    std::vector<int> out;
    for (size_t i = 0; i < data.links.size(); ++i) if (data.links[i].buyer == buyerType) out.push_back(static_cast<int>(i));
    return out;
}

CommandResult World::acceptContract(Id cid) {
    if (cid < 0 || cid >= static_cast<Id>(contracts.size())) return CommandResult::fail("Unknown contract.");
    TradeContract& c = contracts[static_cast<size_t>(cid)];
    if (c.state != 0 || day > c.offerUntil) return CommandResult::fail("That offer is no longer open.");
    const Business* sup = findBusiness(c.supplier);
    if (!sup || !sup->playerOwned) return CommandResult::fail("Not your business.");
    c.state = 1;
    c.start = day;
    CommandResult r;
    r.ok = true;
    r.message = "Signed: " + data.links[static_cast<size_t>(c.link)].what + " for " + businesses[static_cast<size_t>(c.buyer)].name + ", " + formatMoney(c.monthly) +
                " a month until " + isoDay(c.end) + ". Keep quality up or they walk.";
    return r;
}

CommandResult World::declineContract(Id cid) {
    if (cid < 0 || cid >= static_cast<Id>(contracts.size())) return CommandResult::fail("Unknown contract.");
    TradeContract& c = contracts[static_cast<size_t>(cid)];
    if (c.state != 0) return CommandResult::fail("Not an open offer.");
    c.state = 2;
    CommandResult r;
    r.ok = true;
    r.message = "Declined.";
    return r;
}

CommandResult World::endContract(Id cid) {
    if (cid < 0 || cid >= static_cast<Id>(contracts.size())) return CommandResult::fail("Unknown contract.");
    TradeContract& c = contracts[static_cast<size_t>(cid)];
    if (c.state != 1) return CommandResult::fail("Not active.");
    const Business* sup = findBusiness(c.supplier);
    const Business* buy = findBusiness(c.buyer);
    if (!(sup && sup->playerOwned) && !(buy && buy->playerOwned)) return CommandResult::fail("Not your contract.");
    c.state = 2;
    c.end = day;
    CommandResult r;
    r.ok = true;
    r.message = c.internal ? "In-house supply stopped; the buyer goes back to outside suppliers." : "Contract ended early. Word gets around among buyers.";
    if (!c.internal) player.reputation = std::max(0.0, player.reputation - 0.01);
    return r;
}

CommandResult World::supplyInHouse(Id supplierId, Id buyerId, int link) {
    Business* sup = findBusiness(supplierId);
    Business* buy = findBusiness(buyerId);
    if (!sup || !buy || !sup->playerOwned || !buy->playerOwned) return CommandResult::fail("Both businesses must be yours.");
    if (link < 0 || link >= static_cast<int>(data.links.size())) return CommandResult::fail("Unknown link.");
    const LinkDef& l = data.links[static_cast<size_t>(link)];
    if (l.supplier != sup->type || l.buyer != buy->type) return CommandResult::fail("Those businesses do not trade with each other.");
    if (l.saving <= 0) return CommandResult::fail("Nothing to supply in-house there.");
    for (const TradeContract& c : contracts) {
        if (c.state == 1 && c.internal && c.supplier == supplierId && c.buyer == buyerId) return CommandResult::fail("Already supplying in-house.");
    }
    if (sup->state != BizState::Open || buy->state != BizState::Open) return CommandResult::fail("Both need to be open.");
    CommandResult r;
    if (!spendTime("sign_contract", false, r)) return r;
    TradeContract c;
    c.id = static_cast<Id>(contracts.size());
    c.supplier = supplierId;
    c.buyer = buyerId;
    c.link = link;
    c.internal = true;
    c.state = 1;
    c.start = day;
    c.end = day + 3650;
    const Statement st = statement(*buy, day - 29, day);
    c.monthly = std::max<Money>(toCents(l.monthlyLo), toCents(toDollars(st.cogs) * l.saving));
    contracts.push_back(c);
    r.message = sup->name + " now supplies " + buy->name + " (" + l.what + "), about " + formatMoney(c.monthly) +
                " a month. The buyer pays what it paid outside; the margin stays in your group.";
    return r;
}

double World::inHouseSaving(const Business& buyer) const {
    if (!buyer.playerOwned) return 0;
    double s = 0;
    for (const TradeContract& c : contracts) {
        if (c.state == 1 && c.internal && c.buyer == buyer.id) s += data.links[static_cast<size_t>(c.link)].saving;
    }
    return std::min(0.5, s);
}

void World::stepContracts(Rng& rng) {
    const size_t segs = data.segments.size();
    auto repOf = [segs](const Business& b) {
        double r = 0;
        for (size_t s = 0; s < segs; ++s) r += b.reputation[s];
        return segs > 0 ? r / static_cast<double>(segs) : 0.5;
    };
    // New offers for the player's suppliers.
    for (size_t i = 0; i < businesses.size(); ++i) {
        const Business& sup = businesses[i];
        if (!sup.playerOwned || sup.state != BizState::Open) continue;
        const std::vector<int> ls = linksFrom(sup.type);
        if (ls.empty()) continue;
        int open = 0;
        for (const TradeContract& c : contracts) open += (c.supplier == sup.id && (c.state == 1 || (c.state == 0 && day <= c.offerUntil)) && !c.internal) ? 1 : 0;
        if (open >= 4 || !rng.chance(0.012 * (0.4 + repOf(sup)))) continue;
        const int link = ls[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(ls.size()) - 1))];
        const LinkDef& l = data.links[static_cast<size_t>(link)];
        std::vector<Id> buyers;
        for (const Business& o : businesses) {
            if (!o.playerOwned && o.state == BizState::Open && o.type == l.buyer) buyers.push_back(o.id);
        }
        if (buyers.empty()) continue;
        const Id buyer = buyers[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(buyers.size()) - 1))];
        TradeContract c;
        c.id = static_cast<Id>(contracts.size());
        c.supplier = sup.id;
        c.buyer = buyer;
        c.link = link;
        c.monthly = toCents(std::round(rng.range(l.monthlyLo, l.monthlyHi) * (0.85 + 0.15 * sup.kitTier) / 50.0) * 50.0);
        c.offerUntil = day + 10;
        c.end = day + 30 * rng.rangeInt(6, 12);
        contracts.push_back(c);
        addInbox("note", "Contract offer for " + sup.name, businesses[static_cast<size_t>(buyer)].name + " wants " + l.what + " for " + formatMoney(c.monthly) +
                                                                " a month. Open for 10 days on the Deals screen.", {}, 0, day);
    }
    if (dayOfMonthOf(day) != 1) return;
    // Monthly settlement.
    for (TradeContract& c : contracts) {
        if (c.state != 1) continue;
        Business& sup = businesses[static_cast<size_t>(c.supplier)];
        Business& buy = businesses[static_cast<size_t>(c.buyer)];
        const LinkDef& l = data.links[static_cast<size_t>(c.link)];
        if (sup.state != BizState::Open || buy.state != BizState::Open || day > c.end) {
            c.state = 2;
            if (sup.playerOwned && !c.internal) addInbox("note", "Contract ended: " + buy.name, l.what + " for " + buy.name + " has run its course.", {}, 0, day);
            continue;
        }
        // In-house supply follows what the buyer actually uses.
        if (c.internal) {
            const Statement st = statement(buy, day - 30, day - 1);
            c.monthly = toCents(toDollars(st.cogs) / std::max(0.5, 1.0 - l.saving) * l.saving);
        }
        const Money cost = toCents(toDollars(c.monthly) * l.costShare);
        sup.ledger.post(day, l.what + " for " + buy.name, {{Account::Cash, c.monthly}, {Account::Revenue, -c.monthly}});
        sup.ledger.post(day, "Cost of supplying " + buy.name, {{Account::CostOfGoods, cost}, {Account::Cash, -cost}});
        buy.ledger.post(day, l.what + " from " + sup.name, {{Account::CostOfGoods, c.monthly}, {Account::Cash, -c.monthly}});
        // Outside buyers leave a supplier whose reputation slips.
        if (!c.internal && repOf(sup) < 0.45 && rng.chance(0.3)) {
            c.state = 2;
            if (sup.playerOwned) addInbox("note", buy.name + " cancelled", "They were not happy with " + sup.name + " lately and found another supplier.", {}, 0, day);
        }
    }
}

} // namespace gp
