// Deals: what a business is worth, outside investors, selling a business, buying one that is
// not for sale, merging two of your own, and franchising a brand that works.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {
double avgOf(const std::array<double, kMaxSegments>& a, size_t n) {
    if (n == 0) return 0;
    double s = 0;
    for (size_t i = 0; i < n; ++i) s += a[i];
    return s / static_cast<double>(n);
}

Money roundTo(Money v, double step) { return toCents(std::round(toDollars(v) / step) * step); }
} // namespace

Valuation World::valuation(const Business& b) const {
    Valuation v;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const int age = std::max(1, day - b.openedDay);
    const int span = std::min(180, age);
    const Statement st = statement(b, day - span + 1, day);
    const double yearScale = 365.0 / static_cast<double>(span);
    v.revenue = toCents(toDollars(st.revenue) * yearScale);
    // Earnings an owner-operator could take out: operating profit before depreciation and interest.
    v.earnings = toCents(toDollars(st.ebitda) * yearScale);
    const Ledger& l = b.ledger;
    v.assets = l.balance(Account::Cash) + l.balance(Account::CashOnHand) + l.balance(Account::Inventory) + l.balance(Account::Receivables) +
               l.balance(Account::Equipment) - l.balance(Account::AccumulatedDepreciation) + l.balance(Account::Deposits);
    v.debt = l.balance(Account::LoansPayable) + l.balance(Account::WagesPayable) + l.balance(Account::SalesTaxPayable) + l.balance(Account::IncomeTaxPayable);
    const double tier = t.riskTier == 'A' ? 3.2 : (t.riskTier == 'B' ? 2.8 : (t.riskTier == 'C' ? 2.4 : 2.0));
    const double rep = avgOf(b.reputation, data.segments.size());
    double growth = 0;
    {
        const Statement now = statement(b, day - 29, day);
        const Statement before = statement(b, day - 59, day - 30);
        if (before.revenue > 0) growth = clampValue(static_cast<double>(now.revenue - before.revenue) / static_cast<double>(before.revenue), -0.3, 0.3);
    }
    v.multiple = std::max(1.0, tier + 1.5 * (rep - 0.55) + 2.0 * growth + (b.franchising ? 0.6 : 0.0) + 0.15 * static_cast<double>(franchisees(b.id).size()));
    const Money cash = l.balance(Account::Cash) + l.balance(Account::CashOnHand);
    const Money cashFree = cash - v.debt;
    const Money onEarnings = v.earnings > 0 ? toCents(toDollars(v.earnings) * v.multiple) + cashFree : 0;
    // Break-up value: what a buyer could get if they sold the pieces. Used kit fetches far less than it cost.
    const Money equipBook = l.balance(Account::Equipment) - l.balance(Account::AccumulatedDepreciation);
    const Money equipResale = toCents(toDollars(equipBook) * 0.4);
    const Money stockResale = toCents(toDollars(l.balance(Account::Inventory)) * 0.6);
    const Money other = l.balance(Account::Receivables) + l.balance(Account::Deposits);
    const Money onAssets = cash + equipResale + stockResale + other - v.debt;
    char buf[160];
    if (onEarnings >= onAssets) {
        v.mid = onEarnings;
        std::snprintf(buf, sizeof buf, "about %.1fx yearly earnings, plus cash, less debt", v.multiple);
        v.basis = buf;
        std::snprintf(buf, sizeof buf, "%.1fx: risk tier %c, reputation, recent growth", v.multiple, t.riskTier);
        v.lines.push_back({"Earnings x multiple", toCents(toDollars(v.earnings) * v.multiple), buf});
        v.lines.push_back({"Cash in bank and till", cash, ""});
        v.lines.push_back({"Less debt owed", -v.debt, "loans, wages, taxes"});
    } else {
        v.mid = onAssets;
        v.basis = "what the pieces would fetch, less debt (earnings are too thin to price it on)";
        std::snprintf(buf, sizeof buf, "40%% of %s book value", formatMoneyShort(equipBook).c_str());
        v.lines.push_back({"Used equipment, resold", equipResale, buf});
        v.lines.push_back({"Stock, sold off", stockResale, "60% of cost"});
        v.lines.push_back({"Cash in bank and till", cash, ""});
        if (other != 0) v.lines.push_back({"Deposits and money owed to you", other, ""});
        v.lines.push_back({"Less debt owed", -v.debt, "loans, wages, taxes"});
    }
    // How keen buyers are: proven profit sells, a fresh or loss-making shop mostly does not.
    double odds = 0.05;
    if (v.earnings > 0) odds = clampValue(0.15 + 0.6 * std::min(1.0, static_cast<double>(age) / 365.0) + 0.5 * (rep - 0.5), 0.1, 0.85);
    v.buyerOdds = odds;
    v.appetite = v.earnings <= 0 ? (age < 120 ? "Too new to sell: no track record, so buyers would only pay for the pieces, and few would bother."
                                             : "Losing money: buyers would only pay for the pieces.")
               : (odds < 0.35 ? "Some interest, but buyers will haggle hard until the profits have a longer history."
                              : "A proven earner: real buyers would look at this.");
    v.mid = std::max<Money>(0, v.mid);
    // Young businesses are hard to price; buyers disagree more.
    const double spread = age < 180 ? 0.3 : (age < 365 ? 0.2 : 0.14);
    v.low = roundTo(toCents(toDollars(v.mid) * (1.0 - spread)), 1000.0);
    v.high = roundTo(toCents(toDollars(v.mid) * (1.0 + spread)), 1000.0);
    v.mid = roundTo(v.mid, 1000.0);
    return v;
}

Money World::stakeOffer(const Business& b, double share) const {
    const Valuation v = valuation(b);
    // Minority stakes sell at a discount: investors cannot run the place.
    return roundTo(toCents(toDollars(v.mid) * share * 0.85), 500.0);
}

CommandResult World::sellStake(Id id, double share) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Open || day - b->openedDay < 90) return CommandResult::fail("Investors want at least three months of trading to look at.");
    if (share <= 0 || b->investorShare + share > 0.49 + 1e-9) return CommandResult::fail("You can sell up to 49% in all; you keep control.");
    const Money price = stakeOffer(*b, share);
    if (price <= 0) return CommandResult::fail("Nobody pays for a share of a business that loses money.");
    CommandResult r;
    if (!spendTime("pitch_investors", false, r)) return r;
    const Statement st = statement(*b, day - 89, day);
    const double margin = st.revenue > 0 ? static_cast<double>(st.operating) / static_cast<double>(st.revenue) : -1.0;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), 0x5A1E00u + static_cast<std::uint64_t>(id)));
    const double yes = clampValue(0.35 + 3.0 * margin + 0.6 * (avgOf(b->reputation, data.segments.size()) - 0.5), 0.1, 0.92);
    if (!rng.chance(yes)) {
        r.message = "The investors you met passed. They liked the story, not the margins. You can try again another day.";
        return r;
    }
    b->ledger.post(day, "Investors bought " + std::to_string(static_cast<int>(std::round(share * 100))) + "%", {{Account::Cash, price}, {Account::OwnerEquity, -price}});
    b->investorShare += share;
    b->investorPaidIn += price;
    addNews("Deals", b->name + " has taken on outside investors.");
    r.message = "Investors put " + formatMoney(price) + " into " + b->name + " for " + std::to_string(static_cast<int>(std::round(share * 100))) +
                "%. They expect half of each quarter's profit, in proportion, and they will ask questions when it falls.";
    return r;
}

CommandResult World::buyBackStake(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->investorShare <= 0) return CommandResult::fail("No outside investors.");
    const Money price = roundTo(toCents(toDollars(valuation(*b).mid) * b->investorShare * 1.1), 500.0);
    if (b->ledger.cash() < price) return CommandResult::fail("Buying them out costs about " + formatMoney(price) + "; the business has " + formatMoney(b->ledger.cash()) + ".");
    CommandResult r;
    if (!spendTime("pitch_investors", false, r)) return r;
    b->ledger.post(day, "Bought out the investors", {{Account::OwnerEquity, price}, {Account::Cash, -price}});
    b->investorShare = 0;
    b->investorPaidIn = 0;
    r.message = "The investors are out for " + formatMoney(price) + ". The profits are all yours again.";
    return r;
}

void World::settleInvestors(Business& b) {
    if (b.investorShare <= 0 || !isQuarterEnd(day)) return;
    const Statement st = statement(b, day - 90, day);
    if (st.net > 0) {
        const Money div = std::min(std::max<Money>(0, b.ledger.cash()), toCents(toDollars(st.net) * 0.5 * b.investorShare));
        if (div > 0) {
            b.ledger.post(day, "Dividend to investors", {{Account::OwnerEquity, div}, {Account::Cash, -div}});
            b.dividendsPaid += div;
        }
    } else {
        addInbox("note", b.name + ": investors want answers",
                 "The quarter lost " + formatMoney(-st.net) + ". Your investors expect a plan. Another bad quarter and word gets around.", {}, 0, day);
        player.reputation = std::max(0.0, player.reputation - 0.02);
    }
}

CommandResult World::listBusiness(Id id, Money asking) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Open) return CommandResult::fail("Only an open business can be sold.");
    if (asking <= 0) return CommandResult::fail("Set an asking price.");
    CommandResult r;
    if (!spendTime("list_business", false, r)) return r;
    b->askingPrice = asking;
    b->listedDay = day;
    b->saleOffer = 0;
    r.message = b->name + " is listed at " + formatMoney(asking) + ". Buyers who are interested will make offers; a high asking price keeps them away.";
    return r;
}

CommandResult World::unlistBusiness(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned || b->askingPrice <= 0) return CommandResult::fail("Not listed.");
    b->askingPrice = 0;
    b->listedDay = -1;
    b->saleOffer = 0;
    CommandResult r;
    r.ok = true;
    r.message = b->name + " is off the market.";
    return r;
}

CommandResult World::acceptSaleOffer(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->saleOffer <= 0 || day > b->saleOfferUntil) return CommandResult::fail("There is no standing offer.");
    CommandResult r;
    if (!spendTime("list_business", false, r)) return r;
    const Money price = b->saleOffer;
    const Money yours = toCents(toDollars(price) * (1.0 - b->investorShare));
    const Money carrying = std::clamp<Money>(b->ledger.balance(Account::OwnerEquity) - b->investorPaidIn, 0, player.ledger.balance(Account::Investments));
    player.ledger.post(day, "Sold " + b->name, {{Account::Cash, yours}, {Account::Investments, -carrying}, {Account::Revenue, carrying - yours}});
    b->playerOwned = false;
    b->askingPrice = 0;
    b->listedDay = -1;
    b->saleOffer = 0;
    b->franchising = false;
    b->investorShare = 0;
    b->style = AiStyle::Cautious;
    addNews("Deals", b->name + " has been sold to " + b->saleBuyer + ".");
    r.message = "Sold " + b->name + " to " + b->saleBuyer + " for " + formatMoney(price) + (yours != price ? " (your share " + formatMoney(yours) + ")" : "") +
                ". The staff, lease and debts go with it.";
    return r;
}

CommandResult World::offerForBusiness(Id target, Money price) {
    Business* b = findBusiness(target);
    if (!b || b->playerOwned || b->state != BizState::Open) return CommandResult::fail("That business cannot be bought.");
    if (b->franchiseOf != kNoId) return CommandResult::fail("Franchisees are tied to their franchise agreement.");
    if (b->offerRefusedUntil > day) return CommandResult::fail("The owner said no recently. Try again after " + isoDay(b->offerRefusedUntil) + ".");
    if (price <= 0) return CommandResult::fail("Name a price.");
    if (player.ledger.cash() < price) return CommandResult::fail("You have " + formatMoneyShort(player.ledger.cash()) + " in personal cash.");
    CommandResult r;
    if (!spendTime("make_offer", false, r)) return r;
    // Every owner has a number in mind. You never see it; you only learn whether you reached it.
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(target), 0x0FFE5u));
    Money want = toCents(toDollars(valuation(*b).mid) * (1.05 + 0.4 * rng.uniform()));
    if (b->askingPrice > 0) want = std::min(want, b->askingPrice);
    want = std::max(want, toCents(20000.0));
    if (price < want) {
        if (price >= toCents(toDollars(want) * 0.85)) {
            const Money counter = roundTo(toCents(toDollars(want) * (1.0 + 0.05 * rng.uniform())), 5000.0);
            r.message = "The owner of " + b->name + " will not take " + formatMoneyShort(price) + ", but hinted that " + formatMoneyShort(counter) + " might do it.";
        } else {
            b->offerRefusedUntil = day + 30;
            r.message = "The owner of " + b->name + " turned you down flat. They will not talk again for a month.";
        }
        return r;
    }
    player.ledger.post(day, "Bought " + b->name, {{Account::Investments, price}, {Account::Cash, -price}});
    b->playerOwned = true;
    b->askingPrice = 0;
    b->listedDay = -1;
    b->cashMode = b->staff.empty() ? CashByOwner : CashByStaff;
    player.firstBusinessUsed = true;
    addNews("Deals", b->name + " has been acquired by a new owner.");
    if (playerBusinesses().size() >= 2) unlock("second_business");
    r.message = "Deal. You now own " + b->name + " for " + formatMoney(price) + ", with its staff, stock, lease and debts.";
    return r;
}

CommandResult World::mergeBusinesses(Id fromId, Id intoId) {
    Business* from = findBusiness(fromId);
    Business* into = findBusiness(intoId);
    if (!from || !into || !from->playerOwned || !into->playerOwned || fromId == intoId) return CommandResult::fail("Pick two of your businesses.");
    if (from->type != into->type) return CommandResult::fail("Only businesses of the same kind can be merged.");
    if (into->state != BizState::Open) return CommandResult::fail(into->name + " is not open.");
    CommandResult r;
    if (!spendTime("merge_businesses", false, r)) return r;
    const Money legal = toCents(4500.0);
    payFromBusiness(*into, legal, Account::Fees, "Merger: legal and filings");
    // People, stock, vehicles and money move over; the old premises close.
    for (Id pid : from->staff) {
        Employee& e = people[static_cast<size_t>(pid)];
        e.employer = intoId;
        e.morale = std::max(0.0, e.morale - 0.06);
        into->staff.push_back(pid);
    }
    from->staff.clear();
    for (size_t p = 0; p < from->products.size() && p < into->products.size(); ++p) {
        for (const StockLot& lot : from->products[p].lots) into->products[p].lots.push_back(lot);
        from->products[p].lots.clear();
    }
    for (Order& o : orders) if (o.business == fromId) o.business = intoId;
    for (const AssetState& a : from->assets) into->assets.push_back(a);
    from->assets.clear();
    const Money inv = from->ledger.balance(Account::Inventory);
    const Money cash = from->ledger.balance(Account::Cash) + from->ledger.balance(Account::CashOnHand);
    from->ledger.post(day, "Merged into " + into->name, {{Account::OwnerEquity, inv + cash}, {Account::Inventory, -inv}, {Account::Cash, -from->ledger.balance(Account::Cash)},
                                                          {Account::CashOnHand, -from->ledger.balance(Account::CashOnHand)}});
    into->ledger.post(day, "Merged in " + from->name, {{Account::Inventory, inv}, {Account::Cash, cash}, {Account::OwnerEquity, -(inv + cash)}});
    for (Loan& l : loans) {
        if (l.closed || l.borrowerBusiness != fromId) continue;
        const Money bal = l.balance;
        l.borrowerBusiness = intoId;
        if (bal != 0) {
            from->ledger.post(day, "Loan moved to " + into->name, {{Account::LoansPayable, bal}, {Account::OwnerEquity, -bal}});
            into->ledger.post(day, "Loan moved from " + from->name, {{Account::OwnerEquity, bal}, {Account::LoansPayable, -bal}});
        }
    }
    if (into->creditLine == kNoId) into->creditLine = from->creditLine;
    from->creditLine = kNoId;
    // Customers who knew the old shop hear about the new one; most follow, some do not.
    for (size_t s = 0; s < data.segments.size(); ++s) {
        into->awareness[s] = std::min(0.95, 1.0 - (1.0 - into->awareness[s]) * (1.0 - 0.6 * from->awareness[s]));
        into->reputation[s] = 0.75 * into->reputation[s] + 0.25 * from->reputation[s];
    }
    from->state = BizState::Closed;
    from->closedDay = day;
    if (from->space >= 0) {
        Space& sp = spaces[static_cast<size_t>(from->space)];
        sp.tenant = kNoId;
        sp.lastType = from->type;
        sp.fittedType = from->type;
        sp.fittedTier = from->kitTier;
        sp.fittedCondition = from->kitCondition;
    }
    scheduleStaff(*into);
    addNews("Deals", from->name + " is merging into " + into->name + ".");
    r.message = from->name + " is now part of " + into->name + ": staff, stock, vehicles, cash and loans moved over. The old premises are closed; the lease ends with it.";
    return r;
}

CommandResult World::startFranchising(Id id, double royalty) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->franchising) return CommandResult::fail("Already franchising.");
    if (royalty < 0.03 || royalty > 0.1) return CommandResult::fail("Royalties run between 3% and 10% of sales.");
    if (day - b->openedDay < 365) return CommandResult::fail("Franchisees buy a proven concept: a year of trading at least.");
    const Statement st = statement(*b, day - 179, day);
    if (st.operating <= 0) return CommandResult::fail("The concept has to be profitable before anyone will buy into it.");
    const Money setup = toCents(data.economy.franchiseSetup);
    if (b->ledger.cash() < setup) return CommandResult::fail("Setting up costs " + formatMoney(setup) + " (disclosure document, lawyers, operations manual).");
    CommandResult r;
    if (!spendTime("start_franchising", false, r)) return r;
    payFromBusiness(*b, setup, Account::Fees, "Franchise program setup");
    b->franchising = true;
    b->royaltyRate = royalty;
    addNews("Deals", b->name + " is now offering franchises.");
    r.message = b->name + " is open to franchisees at " + std::to_string(static_cast<int>(std::round(royalty * 100))) +
                "% royalties. Who signs up depends on your reputation and margins. You do not pick them, and their service carries your name.";
    return r;
}

CommandResult World::stopFranchising(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned || !b->franchising) return CommandResult::fail("Not franchising.");
    b->franchising = false;
    CommandResult r;
    r.ok = true;
    r.message = "No new franchisees. Existing ones keep their agreements and keep paying royalties.";
    return r;
}

std::vector<Id> World::franchisees(Id franchisor) const {
    std::vector<Id> out;
    for (const Business& b : businesses) {
        if (b.franchiseOf == franchisor && b.state == BizState::Open) out.push_back(b.id);
    }
    return out;
}

void World::stepDeals(Rng& rng) {
    const size_t segs = data.segments.size();
    const size_t count = businesses.size();
    for (size_t i = 0; i < count; ++i) {
        if (!businesses[i].playerOwned || businesses[i].state != BizState::Open) continue;
        // Buyers for a listed business.
        if (businesses[i].askingPrice > 0 && (businesses[i].saleOffer <= 0 || day > businesses[i].saleOfferUntil)) {
            businesses[i].saleOffer = 0;
            const Valuation v = valuation(businesses[i]);
            const double appetite = v.mid > 0 ? std::min(1.5, static_cast<double>(v.mid) / static_cast<double>(businesses[i].askingPrice)) : 0.0;
            if (appetite > 0.5 && rng.chance(0.14 * appetite * v.buyerOdds)) {
                Business& b = businesses[i];
                const Money offer = std::min(b.askingPrice, roundTo(toCents(toDollars(v.mid) * rng.range(0.78, 1.08)), 1000.0));
                static const char* kBuyers[] = {"a local investor group", "a first-time owner", "a regional chain", "a rival owner", "a family office"};
                b.saleBuyer = kBuyers[rng.rangeInt(0, 4)];
                b.saleOffer = offer;
                b.saleOfferUntil = day + 7;
                addInbox("note", "Offer for " + b.name + ": " + formatMoneyShort(offer),
                         "From " + b.saleBuyer + ", open for a week. Accept it on the Deals screen or let it lapse.", {}, 0, day);
            }
        }
        // Franchisees sign up for a brand that works.
        if (businesses[i].franchising) {
            const Business& f = businesses[i];
            const Statement st = statement(f, day - 89, day);
            const double margin = st.revenue > 0 ? static_cast<double>(st.operating) / static_cast<double>(st.revenue) : 0.0;
            const double appeal = clampValue((avgOf(f.reputation, segs) - 0.5) * 4.0 + margin * 5.0 + (0.08 - f.royaltyRate) * 10.0, 0.0, 2.0);
            if (franchisees(f.id).size() < 12 && rng.chance(0.006 * appeal)) {
                const int type = f.type;
                std::vector<Id> spots = vacantSpacesFor(type);
                std::vector<Id> fresh;
                for (Id s : spots) {
                    bool taken = false;
                    for (const Business& o : businesses) taken = taken || (o.state == BizState::Open && o.district == spaces[static_cast<size_t>(s)].district &&
                                                                             (o.franchiseOf == f.id || o.id == f.id));
                    if (!taken) fresh.push_back(s);
                }
                if (!fresh.empty()) {
                    const Id space = fresh[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(fresh.size()) - 1))];
                    const Id nid = generateAiBusiness(rng, type, space);
                    Business& nb = businesses[static_cast<size_t>(nid)];
                    Business& fr = businesses[i];
                    nb.name = fr.name + " " + data.districts[static_cast<size_t>(nb.district)].name;
                    nb.franchiseOf = fr.id;
                    nb.kitTier = fr.kitTier;
                    nb.openedDay = day;
                    nb.reviewCount = 0;
                    for (size_t p = 0; p < nb.products.size() && p < fr.products.size(); ++p) nb.products[p].price = fr.products[p].price;
                    for (size_t s = 0; s < segs; ++s) {
                        nb.awareness[s] = std::max(nb.awareness[s] * 0.5, fr.awareness[s] * 0.7);
                        nb.reputation[s] = clampValue(fr.reputation[s] + 0.12 * rng.gaussian(), 0.15, 0.95);
                    }
                    const Money fee = toCents(data.economy.franchiseFee);
                    nb.ledger.post(day, "Franchise fee", {{Account::Fees, fee}, {Account::Cash, -fee}});
                    fr.ledger.post(day, "Franchise fee: " + nb.name, {{Account::Cash, fee}, {Account::Revenue, -fee}});
                    fr.royaltiesTotal += fee;
                    addNews("Openings", nb.name + " opens as a franchise of " + fr.name + ".");
                    addInbox("note", "New franchisee: " + nb.name, "They paid the " + formatMoney(fee) + " franchise fee and open this week in " +
                                                                       data.districts[static_cast<size_t>(nb.district)].name + ".", {}, 0, day);
                }
            }
        }
    }
    // Royalties and the brand, monthly.
    if (dayOfMonthOf(day) != 1) return;
    for (size_t i = 0; i < businesses.size(); ++i) {
        Business& fe = businesses[i];
        if (fe.franchiseOf == kNoId || fe.state != BizState::Open) continue;
        Business& fr = businesses[static_cast<size_t>(fe.franchiseOf)];
        const Statement st = statement(fe, day - 30, day - 1);
        const Money roy = toCents(toDollars(std::max<Money>(0, st.revenue)) * fr.royaltyRate);
        if (roy > 0) {
            fe.ledger.post(day, "Royalties to " + fr.name, {{Account::Fees, roy}, {Account::Cash, -roy}});
            fr.ledger.post(day, "Royalties: " + fe.name, {{Account::Cash, roy}, {Account::Revenue, -roy}});
            fr.royaltiesTotal += roy;
        }
        // Every unit's service carries the brand, for better or worse.
        for (size_t s = 0; s < segs; ++s) {
            fr.reputation[s] = clampValue(fr.reputation[s] + 0.03 * (fe.reputation[s] - fr.reputation[s]), 0.0, 1.0);
            fr.awareness[s] = std::min(0.95, fr.awareness[s] + 0.004);
        }
        if (fr.playerOwned && avgOf(fe.reputation, segs) < 0.42) {
            addInbox("note", fe.name + " is hurting the brand", "Customers complain about this franchisee, and some blame " + fr.name + ".", {}, 0, day);
        }
    }
}

std::vector<SegmentInsight> World::demographics(const Business& b) const {
    std::vector<SegmentInsight> out;
    const size_t segs = data.segments.size();
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    // Who is around the business at midday on a weekday.
    std::vector<double> near(segs, 0.0);
    double nearTotal = 0;
    const std::vector<double>& present = presence[0][12];
    for (size_t dist = 0; dist < data.districts.size(); ++dist) {
        const double w = std::exp(-distanceKm(static_cast<int>(dist), b.district) / 1.5);
        for (size_t s = 0; s < segs; ++s) {
            const double v = dist * segs + s < present.size() ? present[dist * segs + s] * w : 0.0;
            near[s] += v;
            nearTotal += v;
        }
    }
    std::array<double, kMaxSegments> reach{};
    for (const AdCampaign& ad : b.ads) {
        if (ad.endDay < day) continue;
        const AdReach ar = adReach(b, ad.channel, ad.segMask, ad.ageMask, ad.genderMask);
        for (size_t s = 0; s < segs; ++s) reach[s] += ar.perHundred[s];
    }
    double mixTotal = 0;
    for (size_t s = 0; s < segs; ++s) mixTotal += b.customerMix[s];
    for (size_t s = 0; s < segs; ++s) {
        const SegmentDef& seg = data.segments[s];
        SegmentInsight x;
        x.segment = static_cast<int>(s);
        x.cityShare = seg.share;
        x.nearShare = nearTotal > 0 ? near[s] / nearTotal : 0.0;
        x.customerShare = mixTotal > 0 ? b.customerMix[s] / mixTotal : 0.0;
        x.awareness = b.awareness[s];
        x.reputation = b.reputation[s];
        x.adReach = reach[s];
        x.index = x.cityShare > 0 ? x.customerShare / x.cityShare : 0.0;
        double mult = 1.0;
        auto it = seg.demandMult.find(t.id);
        if (it != seg.demandMult.end()) mult = it->second;
        x.spendPerYear = toCents(t.spendPerCapita * data.economy.population * seg.share * mult);
        out.push_back(x);
    }
    return out;
}

} // namespace gp
