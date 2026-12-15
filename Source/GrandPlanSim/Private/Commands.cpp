// Player commands. Every command validates first, then spends time from the daily budget,
// then changes the world. Nothing here simulates customers; that happens at midnight.
#include "SimInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {

const char* kAssistantRole = "assistant";

Money amortizedPayment(Money principal, double annualRate, int months) {
    if (months <= 0) return principal;
    const double r = annualRate / 12.0;
    const double p = toDollars(principal);
    if (r <= 0) return toCents(p / months);
    return toCents(p * r / (1.0 - std::pow(1.0 + r, -months)));
}

} // namespace

// ---------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------

int World::actionMinutes(const std::string& actionId, bool viaAssistant) const {
    const ActionDef* a = data.action(actionId);
    if (!a) return 0;
    if (viaAssistant && a->assistantCanDo) {
        const ActionDef* brief = data.action("assistant_brief");
        return brief ? brief->minutes : 5;
    }
    return a->minutes;
}

Id World::assistantId() const {
    const int role = data.roleIndex(kAssistantRole);
    for (const Business& b : businesses) {
        if (!b.playerOwned) continue;
        for (Id pid : b.staff) {
            const Employee& e = people[static_cast<size_t>(pid)];
            if (e.role == role && e.employer == b.id) return pid;
        }
    }
    return kNoId;
}

int World::assistantMinutesFree() const {
    const Id a = assistantId();
    if (a == kNoId) return 0;
    return std::max(0, 480 - people[static_cast<size_t>(a)].assistantMinutesUsed);
}

bool World::spendTime(const std::string& actionId, bool viaAssistant, CommandResult& result) {
    const ActionDef* a = data.action(actionId);
    const int fullMinutes = a ? a->minutes : 0;
    int cost = fullMinutes;
    Id assistant = kNoId;
    if (viaAssistant) {
        if (!a || !a->assistantCanDo) {
            result = CommandResult::fail("An assistant cannot do this task.");
            return false;
        }
        assistant = assistantId();
        if (assistant == kNoId) {
            result = CommandResult::fail("You have no assistant. Post a job for an assistant first.");
            return false;
        }
        if (assistantMinutesFree() < fullMinutes) {
            result = CommandResult::fail("Your assistant has no time left today.");
            return false;
        }
        cost = actionMinutes(actionId, true);
    }
    if (player.minutesLeft < cost) {
        result = CommandResult::fail("Not enough time left today: this takes " + std::to_string(cost) + " minutes and you have " +
                                     std::to_string(player.minutesLeft) + ".");
        return false;
    }
    player.minutesLeft -= cost;
    if (assistant != kNoId) people[static_cast<size_t>(assistant)].assistantMinutesUsed += fullMinutes;
    result.ok = true;
    result.minutesSpent = cost;
    return true;
}

Business* World::findBusiness(Id id) {
    return (id >= 0 && id < static_cast<Id>(businesses.size())) ? &businesses[static_cast<size_t>(id)] : nullptr;
}

const Business* World::findBusiness(Id id) const {
    return (id >= 0 && id < static_cast<Id>(businesses.size())) ? &businesses[static_cast<size_t>(id)] : nullptr;
}

Employee* World::findEmployee(Id id) {
    return (id >= 0 && id < static_cast<Id>(people.size())) ? &people[static_cast<size_t>(id)] : nullptr;
}

const Employee* World::findEmployee(Id id) const {
    return (id >= 0 && id < static_cast<Id>(people.size())) ? &people[static_cast<size_t>(id)] : nullptr;
}

std::vector<Id> World::playerBusinesses() const {
    std::vector<Id> out;
    for (const Business& b : businesses) {
        if (b.playerOwned && b.state != BizState::Bankrupt && b.state != BizState::Closed) out.push_back(b.id);
    }
    return out;
}

std::vector<Id> World::vacantSpaces(const std::string& kind) const {
    std::vector<Id> out;
    for (const Space& s : spaces) {
        if (s.tenant == kNoId && (kind.empty() || s.kind == kind)) out.push_back(s.id);
    }
    return out;
}

std::vector<Id> World::businessesForSale() const {
    std::vector<Id> out;
    for (const Business& b : businesses) {
        if (!b.playerOwned && b.askingPrice > 0 && b.state == BizState::Open) out.push_back(b.id);
    }
    return out;
}

double World::distanceKm(int districtA, int districtB) const {
    const size_t n = data.districts.size();
    if (districtA < 0 || districtB < 0 || distanceTable.empty()) return 0;
    return distanceTable[static_cast<size_t>(districtA) * n + static_cast<size_t>(districtB)];
}

double World::storeQuality(const Business& b) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const double kit = kitQuality(b);
    // Supply quality: the main supplier, blended with whoever supplies each stocked product, by sales weight.
    double supQ = data.suppliers[static_cast<size_t>(b.supplier)].quality;
    {
        double w = 0, q = 0;
        for (size_t p = 0; p < t.products.size() && p < b.products.size(); ++p) {
            if (!t.products[p].stocked) continue;
            const double share = std::max(0.01, t.products[p].basketShare);
            q += share * data.suppliers[static_cast<size_t>(supplierFor(b, static_cast<int>(p)))].quality;
            w += share;
        }
        if (w > 0) supQ = 0.5 * supQ + 0.5 * q / w;
    }
    const int role = data.roleIndex(t.staffRole);
    double skillSum = 0;
    int count = 0;
    for (Id pid : b.staff) {
        const Employee& e = people[static_cast<size_t>(pid)];
        if (e.role != role) continue;
        skillSum += e.skill;
        ++count;
    }
    const double staffSkill = count > 0 ? skillSum / count : player.ownerSkill;
    const double variety = b.exclusive ? -0.04 : 0.0; // an exclusive supplier means fewer choices
    // Worn equipment and tired decor drag the kit's quality down, up to 40%.
    const double kitNow = kit * (0.6 + 0.4 * clampValue(b.kitCondition, 0.0, 1.0));
    return clampValue(0.5 * kitNow + 0.3 * staffSkill + 0.2 * supQ + variety, 0.0, 1.0);
}

double World::marketPrice(int type, int product) const {
    double sum = 0;
    int count = 0;
    for (const Business& b : businesses) {
        if (b.type != type || b.state != BizState::Open) continue;
        sum += b.products[static_cast<size_t>(product)].price;
        ++count;
    }
    if (count == 0) return data.types[static_cast<size_t>(type)].products[static_cast<size_t>(product)].basePrice;
    return sum / count;
}

Money World::creditAvailable(Id loanId) const {
    if (loanId < 0 || loanId >= static_cast<Id>(loans.size())) return 0;
    const Loan& l = loans[static_cast<size_t>(loanId)];
    if (!l.creditLine || l.closed || l.frozen) return 0;
    return std::max<Money>(0, l.limit - l.balance);
}

bool World::permitValid(const Business& b, Day onDay) const {
    for (const PermitState& p : b.permits) {
        if (p.pending || onDay >= p.expires) return false;
    }
    return true;
}

int World::unreadInbox() const {
    int n = 0;
    for (const InboxItem& i : inbox) if (!i.resolved && !i.options.empty()) ++n;
    return n;
}

double World::expectedDailyVisits(const Business& b) const {
    double total = 0;
    for (double v : b.expectedDemand) total += v;
    return total;
}

void World::initProducts(Business& b) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    b.products.assign(t.products.size(), ProductState());
    for (size_t p = 0; p < t.products.size(); ++p) b.products[p].price = t.products[p].basePrice;
}

void World::defaultHours(Business& b) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    for (int wd = 0; wd < kDaysPerWeek; ++wd) {
        b.openHour[static_cast<size_t>(wd)] = static_cast<std::int8_t>(t.defaultOpen);
        b.closeHour[static_cast<size_t>(wd)] = static_cast<std::int8_t>(t.defaultClose);
    }
}

void World::scheduleStaff(Business& b) {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const int role = data.roleIndex(t.staffRole);
    std::vector<Id> crew;
    for (Id pid : b.staff) {
        Employee& e = people[static_cast<size_t>(pid)];
        if (e.role != role) continue;
        e.shifts.fill(Shift());
        crew.push_back(pid);
    }
    if (crew.empty()) return;
    const double mpv = sim::minutesPerVisit(*this, b);
    // Work out the shift blocks and headcount each day needs, then fill them in two passes:
    // first one person per block on every day, then the extra people for busy blocks.
    struct Slot { int weekday; int start; int end; int need; };
    std::vector<Slot> slots;
    for (int wd = 0; wd < kDaysPerWeek; ++wd) {
        const int open = b.openHour[static_cast<size_t>(wd)];
        const int close = b.closeHour[static_cast<size_t>(wd)];
        if (close <= open) continue;
        const int span = close - open;
        const double dayMult = data.weekdayMult(t.weekdayCurve, wd);
        const int blocks = span <= 9 ? 1 : 2;
        const int half = (span + 1) / 2;
        for (int k = 0; k < blocks; ++k) {
            const int from = (blocks == 1 || k == 0) ? open : open + half;
            const int to = (blocks == 1 || k == 1) ? close : open + half;
            slots.push_back(Slot{wd, from, to, staffForBlock(b, from, to, dayMult, mpv)});
        }
    }
    std::vector<int> daysAssigned(crew.size(), 0);
    std::vector<std::array<bool, kDaysPerWeek>> busy(crew.size());
    for (auto& row : busy) row.fill(false);
    for (int pass = 0; pass < 2; ++pass) {
        for (const Slot& slot : slots) {
            const int want = pass == 0 ? 1 : slot.need - 1;
            for (int n = 0; n < want; ++n) {
                int best = -1;
                for (int limit = 5; limit <= 6 && best < 0; ++limit) {
                    for (size_t c = 0; c < crew.size(); ++c) {
                        if (busy[c][static_cast<size_t>(slot.weekday)] || daysAssigned[c] >= limit) continue;
                        if (best < 0 || daysAssigned[c] < daysAssigned[static_cast<size_t>(best)]) best = static_cast<int>(c);
                    }
                }
                if (best < 0) break;
                Employee& e = people[static_cast<size_t>(crew[static_cast<size_t>(best)])];
                e.shifts[static_cast<size_t>(slot.weekday)] = Shift{static_cast<std::int8_t>(slot.start), static_cast<std::int8_t>(slot.end)};
                busy[static_cast<size_t>(best)][static_cast<size_t>(slot.weekday)] = true;
                ++daysAssigned[static_cast<size_t>(best)];
            }
        }
    }
}

int World::staffForBlock(const Business& b, int from, int to, double dayMult, double mpv) const {
    // Staff for the average hour of the block plus some headroom; the busiest hour may queue.
    double sum = 0;
    for (int h = from; h < to; ++h) sum += b.expectedDemand[static_cast<size_t>(h)] * dayMult;
    const double avg = to > from ? sum / (to - from) : 0.0;
    const int minStaff = data.types[static_cast<size_t>(b.type)].minStaff;
    return std::max(minStaff, static_cast<int>(std::lround(avg * mpv / 60.0 * 1.1)));
}

int World::shiftsNeeded(const Business& b) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const double mpv = sim::minutesPerVisit(*this, b);
    int total = 0;
    for (int wd = 0; wd < kDaysPerWeek; ++wd) {
        const int open = b.openHour[static_cast<size_t>(wd)];
        const int close = b.closeHour[static_cast<size_t>(wd)];
        if (close <= open) continue;
        const int span = close - open;
        const int blocks = span <= 9 ? 1 : 2;
        const int half = (span + 1) / 2;
        const double dayMult = data.weekdayMult(t.weekdayCurve, wd);
        for (int k = 0; k < blocks; ++k) {
            const int from = (blocks == 1 || k == 0) ? open : open + half;
            const int to = (blocks == 1 || k == 1) ? close : open + half;
            total += staffForBlock(b, from, to, dayMult, mpv);
        }
    }
    return total;
}

int World::supplierFor(const Business& b, int product) const {
    if (product >= 0 && product < static_cast<int>(b.products.size())) {
        const int s = b.products[static_cast<size_t>(product)].supplier;
        if (s >= 0 && s < static_cast<int>(data.suppliers.size())) return s;
    }
    return b.supplier;
}

double World::supplierUnitCost(const Business& b, int product, int supplier) const {
    const ProductDef& def = data.types[static_cast<size_t>(b.type)].products[static_cast<size_t>(product)];
    const SupplierDef& s = data.suppliers[static_cast<size_t>(supplier)];
    // The exclusive deal only discounts the main supplier.
    const bool excl = b.exclusive && supplier == b.supplier;
    // Inputs bought from a sister business are paid there instead (see stepContracts).
    return def.unitCost * s.priceMult * (excl ? 1.0 - s.exclusiveDiscount : 1.0) * (1.0 - inHouseSaving(b));
}

OrderQuote World::quoteOrder(Id id, int product, double qty, int supplier) const {
    OrderQuote q;
    const Business* b = findBusiness(id);
    if (!b || product < 0 || product >= static_cast<int>(b->products.size())) return q;
    const int sup = supplier >= 0 ? supplier : supplierFor(*b, product);
    const SupplierDef& s = data.suppliers[static_cast<size_t>(sup)];
    const ProductDef& def = data.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(product)];
    q.supplier = sup;
    q.qty = std::ceil(std::max(0.0, qty));
    q.listCost = supplierUnitCost(*b, product, sup);
    // Everything already ordered from this supplier today counts toward the bulk tier and the free delivery.
    double already = 0;
    bool feeAlreadyDue = false;
    for (const Order& o : orders) {
        if (o.business == id && o.supplier == sup && o.placed == day) {
            already += o.qty * o.listCost;
            feeAlreadyDue = true;
        }
    }
    q.orderValue = already + q.qty * q.listCost;
    q.discount = s.bulkDiscount(q.orderValue);
    q.unitCost = q.listCost * (1.0 - q.discount);
    q.deliveryFee = (q.orderValue >= s.freeOver || feeAlreadyDue) ? 0.0 : s.deliveryFee;
    q.total = q.qty * q.unitCost + q.deliveryFee;
    q.arrives = day + std::max(1, s.leadDays);
    if (q.orderValue < s.bulk1Over) {
        q.nextTierAt = s.bulk1Over;
        q.nextTierDisc = s.bulk1Disc;
    } else if (q.orderValue < s.bulk2Over) {
        q.nextTierAt = s.bulk2Over;
        q.nextTierDisc = s.bulk2Disc;
    }
    q.shelfLifeDays = def.shelfLifeDays;
    return q;
}

void World::placeOrder(Business& b, int product, double qty, int supplier) {
    if (qty <= 0) return;
    const int sup = supplier >= 0 ? supplier : supplierFor(b, product);
    const SupplierDef& s = data.suppliers[static_cast<size_t>(sup)];
    // One truck per supplier per day: every line ordered today is late or on time together.
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day) * 131u + static_cast<std::uint64_t>(sup), static_cast<std::uint64_t>(b.id) + 977u));
    Order o;
    o.business = b.id;
    o.product = product;
    o.qty = std::ceil(qty);
    o.supplier = sup;
    o.placed = day;
    o.listCost = supplierUnitCost(b, product, sup);
    o.arrives = day + std::max(1, s.leadDays) + (rng.chance(s.reliability) ? 0 : 1);
    b.products[static_cast<size_t>(product)].onOrder += o.qty;
    b.products[static_cast<size_t>(product)].lastOrder = day;
    orders.push_back(o);
    // Reprice today's lines with this supplier: the bulk tier is set by the day's total.
    double value = 0;
    for (const Order& x : orders) {
        if (x.business == b.id && x.supplier == sup && x.placed == day) value += x.qty * x.listCost;
    }
    const double disc = s.bulkDiscount(value);
    for (Order& x : orders) {
        if (x.business == b.id && x.supplier == sup && x.placed == day) x.unitCost = x.listCost * (1.0 - disc);
    }
}

void World::drawCredit(Business& b, Money needed) {
    // The business line first, then the business card.
    for (Id src : {b.creditLine, b.creditCard}) {
        if (needed <= 0 || src == kNoId) continue;
        Loan& line = loans[static_cast<size_t>(src)];
        const Money draw = std::min(needed, creditAvailable(src));
        if (draw <= 0) continue;
        line.balance += draw;
        b.ledger.post(day, line.card ? "Paid by card" : "Credit line draw", {{Account::Cash, draw}, {Account::LoansPayable, -draw}});
        if (line.card) {
            // 1% cash back on card spending.
            const Money back = draw / 100;
            if (back > 0) b.ledger.post(day, "Card cash back", {{Account::Cash, back}, {Account::Revenue, -back}});
        }
        needed -= draw;
    }
}

void World::drawPersonalCredit(Money needed) {
    for (Id src : {player.creditLine, player.creditCard}) {
        if (needed <= 0 || src == kNoId) continue;
        Loan& line = loans[static_cast<size_t>(src)];
        const Money draw = std::min(needed, creditAvailable(src));
        if (draw <= 0) continue;
        line.balance += draw;
        player.ledger.post(day, line.card ? "Paid by card" : "Personal credit line draw", {{Account::Cash, draw}, {Account::LoansPayable, -draw}});
        needed -= draw;
    }
}

Money World::payFromBusiness(Business& b, Money amount, Account expense, const std::string& memo, int budgetCategory) {
    if (amount <= 0) return 0;
    if (b.ledger.cash() < amount) drawCredit(b, amount - b.ledger.cash());
    b.ledger.post(day, memo, {{expense, amount}, {Account::Cash, -amount}});
    noteBudgetSpend(b, budgetCategory == -2 ? budgetCategoryOf(expense) : budgetCategory, amount);
    return amount;
}

Id World::addInbox(const std::string& kind, const std::string& title, const std::string& body,
                   const std::vector<std::string>& options, int defaultOption, Day deadline,
                   Id refA, Id refB, double value) {
    InboxItem item;
    item.id = nextId++;
    item.day = day;
    item.kind = kind;
    item.title = title;
    item.body = body;
    item.options = options;
    item.defaultOption = defaultOption;
    item.deadline = deadline;
    item.refA = refA;
    item.refB = refB;
    item.value = value;
    item.resolved = options.empty();
    inbox.push_back(item);
    if (inbox.size() > 300) inbox.erase(inbox.begin(), inbox.begin() + 100);
    return item.id;
}

void World::unlock(const std::string& achievementId) {
    for (Achievement& a : achievements) {
        if (a.id == achievementId && a.unlocked < 0) {
            a.unlocked = day;
            addNews("Milestone", "Achievement: " + a.name + ".");
        }
    }
}

LaunchCost World::launchCost(int type, Id spaceId, int kitTier, const Business* plan) const {
    LaunchCost c;
    if (type < 0 || type >= static_cast<int>(data.types.size())) return c;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    if (spaceId >= 0 && spaceId < static_cast<Id>(spaces.size())) {
        const Space& s = spaces[static_cast<size_t>(spaceId)];
        c.deposit = toCents((s.rentPerSqftYear + data.economy.camPerSqftYear) * s.sqft / 12.0) * 2;
    }
    for (const KitTierDef& k : t.kits) if (k.tier == kitTier) c.kit = toCents(k.cost);
    if (plan && !plan->gear.empty()) c.kit = gearCost(type, plan->gear, plan->stations);
    // Equipment left in the space by the last tenant: take it over, or sell it off.
    if (spaceId >= 0 && spaceId < static_cast<Id>(spaces.size())) {
        const Space& s = spaces[static_cast<size_t>(spaceId)];
        if (s.fittedType >= 0 && s.fittedTier > 0 && s.fittedType < static_cast<int>(data.types.size())) {
            const BusinessTypeDef& ft = data.types[static_cast<size_t>(s.fittedType)];
            double oldCost = 0;
            for (const KitTierDef& k : ft.kits) if (k.tier == s.fittedTier) oldCost = k.cost;
            const int pct = static_cast<int>(s.fittedCondition * 100);
            if (s.fittedType == type && s.fittedTier == kitTier) {
                c.kit = toCents(oldCost * (0.35 + 0.35 * s.fittedCondition));
                c.kitNote = "Takes over the " + ft.name + " equipment left here (" + std::to_string(pct) + "% condition) instead of buying new.";
            } else {
                c.usedKitCredit = toCents(oldCost * (s.fittedType == type ? 0.2 : 0.15) * s.fittedCondition);
                c.kitNote = "Sells the old " + ft.name + " equipment left here (" + std::to_string(pct) + "% condition) to a used dealer.";
            }
        }
    }
    for (const std::string& p : t.permits) {
        const int pi = data.permitIndex(p);
        if (pi >= 0) c.permits += toCents(data.permits[static_cast<size_t>(pi)].cost);
    }
    // Starting stock: about a week of goods at typical volume.
    double ticket = 0;
    for (const ProductDef& p : t.products) ticket += p.basketShare * p.basePrice * p.revenueFactor();
    const double visits = ticket > 0 ? t.typicalRevenue / 365.0 / ticket * 0.6 : 0;
    double stock = 0;
    for (const ProductDef& p : t.products) {
        if (p.stocked) stock += visits * p.basketShare * std::min(7.0, static_cast<double>(p.shelfLifeDays)) * p.unitCost;
    }
    c.firstStock = toCents(stock);
    c.insurance = toCents(t.insurancePerMonth);
    return c;
}

LoanQuote World::quoteLoan(int bank, Id borrowerBusiness, Money amount, int termMonths, bool creditLine, int riskType) const {
    LoanQuote q;
    if (bank < 0 || bank >= static_cast<int>(data.banks.size())) return q;
    const BankDef& bd = data.banks[static_cast<size_t>(bank)];
    const Business* b = findBusiness(borrowerBusiness);
    if (riskType < 0) riskType = b ? b->type : 0;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(clampValue(riskType, 0, static_cast<int>(data.types.size()) - 1))];
    char buf[160];
    auto check = [&q](const std::string& name, bool pass, const std::string& detail) { q.checks.push_back(LoanCheck{name, pass, detail}); };

    // Pricing: prime plus a margin for the product, the industry's risk and the borrower's score.
    double tierPremium = 1.5;
    switch (t.riskTier) {
    case 'A': tierPremium = 0.0; break;
    case 'B': tierPremium = 0.5; break;
    case 'C': tierPremium = 1.5; break;
    case 'D': tierPremium = 3.0; break;
    default: tierPremium = 5.0; break;
    }
    const int score = player.creditScore;
    const double scoreAdj = score >= 760 ? -0.5 : (score >= 700 ? 0.0 : (score >= 660 ? 0.75 : 1.5));
    q.rate = macro.primeRate + (creditLine ? 0.04 : 0.0275) + (tierPremium + scoreAdj) / 100.0 + bd.rateOffset;
    q.monthlyPayment = creditLine ? 0 : amortizedPayment(amount, q.rate, termMonths);

    // 1. Credit score.
    std::snprintf(buf, sizeof(buf), "you have %d, they need %d", score, bd.minScore);
    check("Credit score", score >= bd.minScore, buf);
    // 2. Payment history.
    check("No missed payments lately", player.latePayments == 0,
          player.latePayments == 0 ? "clean record" : std::to_string(player.latePayments) + " missed recently");
    // 3. Industry.
    std::snprintf(buf, sizeof(buf), "%s is tier %c; they lend up to tier %c", t.name.c_str(), t.riskTier, bd.maxTier);
    check("Industry risk", t.riskTier <= bd.maxTier, buf);
    // 4. Size.
    std::snprintf(buf, sizeof(buf), "%s asked, their limit is %s", formatMoneyShort(amount).c_str(), formatMoneyShort(toCents(bd.maxLoan)).c_str());
    check("Amount", toDollars(amount) <= bd.maxLoan + 0.5, buf);
    // 5. Your own stake: cash you hold plus what is left on your starter line counts.
    Money cash = player.ledger.cash() + creditAvailable(player.creditLine);
    if (b) cash += b->ledger.cash();
    const Money down = toCents(toDollars(amount) * bd.minDown);
    std::snprintf(buf, sizeof(buf), "%s you can put in (cash plus starter line), they want %s (%.0f%%)", formatMoneyShort(std::max<Money>(0, cash)).c_str(),
                  formatMoneyShort(down).c_str(), bd.minDown * 100.0);
    check("Your own stake", cash >= down, buf);
    // 6. Relationship.
    const double trust = bank < static_cast<int>(player.bankTrust.size()) ? player.bankTrust[static_cast<size_t>(bank)] : 0.0;
    std::snprintf(buf, sizeof(buf), "trust %.0f, they need %.0f", trust, bd.minTrust);
    check("Relationship", trust + 1e-9 >= bd.minTrust, buf);
    // 7. Ability to repay: trading businesses show profit; new ones need a plan of normal size.
    const Money payment = creditLine ? amount * 3 / 100 : q.monthlyPayment;
    if (b && b->state == BizState::Open && b->history.size() >= 30) {
        Money profit30 = 0;
        for (size_t i = b->history.size() - 30; i < b->history.size(); ++i) profit30 += b->history[i].profit;
        std::snprintf(buf, sizeof(buf), "profit %s a month covers %.1fx the %s payment (need 1.25x)", formatMoneyShort(profit30).c_str(),
                      payment > 0 ? toDollars(profit30) / toDollars(payment) : 99.0, formatMoneyShort(payment).c_str());
        check("Cash flow", toDollars(profit30) >= 1.25 * toDollars(payment), buf);
    } else {
        std::snprintf(buf, sizeof(buf), "%s for a %s; a typical one costs %s to start", formatMoneyShort(amount).c_str(), t.name.c_str(),
                      formatMoneyShort(toCents(t.startupCost)).c_str());
        check("Business plan", toDollars(amount) <= t.startupCost * 1.3, buf);
    }
    q.approved = true;
    for (const LoanCheck& c : q.checks) q.approved = q.approved && c.pass;
    q.approvalChance = q.approved ? 1.0 : 0.0;
    return q;
}

// ---------------------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------------------

CommandResult World::startBusiness(int type, Id spaceId, int kitTier, const std::string& name) {
    if (type < 0 || type >= static_cast<int>(data.types.size())) return CommandResult::fail("Unknown business type.");
    if (spaceId < 0 || spaceId >= static_cast<Id>(spaces.size())) return CommandResult::fail("Unknown space.");
    Space& s = spaces[static_cast<size_t>(spaceId)];
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    if (s.tenant != kNoId) return CommandResult::fail("That space is already taken.");
    if (!spaceFits(type, spaceId)) {
        if (s.readyDay > day) return CommandResult::fail("That building is still under construction.");
        return CommandResult::fail("A " + t.name + " needs a " + t.spaceType + " space in a zone that allows it (" + t.zones + "); this one is " +
                                   zoneName(spaceZone(spaceId)) + ".");
    }
    bool tierOk = false;
    for (const KitTierDef& k : t.kits) tierOk = tierOk || k.tier == kitTier;
    if (!tierOk) return CommandResult::fail("Unknown equipment tier.");

    CommandResult r;
    if (!spendTime(player.firstBusinessUsed ? "start_business" : "start_first_business", false, r)) return r;
    player.firstBusinessUsed = true;

    Business b;
    b.id = static_cast<Id>(businesses.size());
    b.type = type;
    b.playerOwned = true;
    b.acceptsCards = false;      // a card terminal is a choice, and it costs money
    b.cashMode = CashByOwner;
    b.state = BizState::Planning;
    b.space = spaceId;
    b.district = s.district;
    b.kitTier = kitTier;
    b.name = name.empty() ? "My " + t.name : name;
    for (size_t i = 0; i < data.suppliers.size(); ++i) {
        if (data.suppliers[i].typeId == t.id && data.suppliers[i].generalist()) {
            b.supplier = static_cast<int>(i);
            break;
        }
    }
    initProducts(b);
    defaultHours(b);
    for (size_t seg = 0; seg < data.segments.size(); ++seg) {
        b.reputation[seg] = 0.5;
        b.awareness[seg] = 0.2; // signage and foot traffic from day one
    }
    b.service = 0.6;
    s.tenant = b.id;

    // Expect about 60% of a typical business at first, spread like the type's rivals.
    std::array<double, kHoursPerDay> shape{};
    int rivals = 0;
    for (const Business& other : businesses) {
        if (other.type != type || other.playerOwned) continue;
        for (int h = 0; h < kHoursPerDay; ++h) shape[static_cast<size_t>(h)] += other.expectedDemand[static_cast<size_t>(h)];
        ++rivals;
    }
    for (int h = 0; h < kHoursPerDay; ++h) {
        b.expectedDemand[static_cast<size_t>(h)] = rivals > 0 ? shape[static_cast<size_t>(h)] / rivals * 0.6 : 0.0;
    }
    const double visits = expectedDailyVisits(b);
    const double idx = sim::basketIndex(*this, b);
    const SupplierDef& sup = data.suppliers[static_cast<size_t>(b.supplier)];
    for (size_t p = 0; p < b.products.size(); ++p) {
        const ProductDef& def = t.products[p];
        if (!def.stocked) continue;
        const double daily = visits * sim::unitsPerVisit(*this, b, static_cast<int>(p), idx);
        b.products[p].reorderPoint = std::ceil(daily * (sup.leadDays + 1.0) * (def.shelfLifeDays >= 30 ? 1.4 : 1.0)); // weekend peaks
        b.products[p].orderUpTo = std::ceil(daily * std::max(sup.leadDays + 1.2, std::min(static_cast<double>(def.shelfLifeDays), sup.leadDays + 6.0)));
    }

    businesses.push_back(b);
    r.createdId = b.id;
    r.message = b.name + " is planned. Get financing, then sign the lease to start the fit-out.";
    return r;
}

CommandResult World::launchBusiness(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Planning) return CommandResult::fail("This business is already launched.");
    const LaunchCost cost = launchCost(b->type, b->space, b->kitTier, b);
    if (b->ledger.cash() < cost.total()) {
        return CommandResult::fail("The business needs " + formatMoneyShort(cost.total()) + " in cash to launch and has " +
                                   formatMoneyShort(b->ledger.cash()) + ". Get a loan or invest personal money first.");
    }
    CommandResult r;
    if (!spendTime("launch_business", false, r)) return r;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b->type)];
    const Space& s = spaces[static_cast<size_t>(b->space)];
    b->monthlyRent = toCents((s.rentPerSqftYear + data.economy.camPerSqftYear) * s.sqft / 12.0);
    b->ledger.post(day, "Lease deposit", {{Account::Deposits, cost.deposit}, {Account::Cash, -cost.deposit}});
    b->ledger.post(day, "Equipment kit", {{Account::Equipment, cost.kit}, {Account::Cash, -cost.kit}});
    b->kitCost = cost.kit;
    {
        Space& sp = spaces[static_cast<size_t>(b->space)];
        if (cost.usedKitCredit > 0) {
            b->ledger.post(day, "Sold equipment left in the space", {{Account::Cash, cost.usedKitCredit}, {Account::Equipment, -cost.usedKitCredit}});
            b->kitCost -= cost.usedKitCredit;
        } else if (sp.fittedType == b->type && sp.fittedTier == b->kitTier) {
            b->kitCondition = sp.fittedCondition;
        }
        sp.fittedType = -1;
        sp.fittedTier = 0;
    }
    b->ledger.post(day, "Insurance (first month)", {{Account::Insurance, cost.insurance}, {Account::Cash, -cost.insurance}});
    // Permits are listed, not bought: the owner applies for each one (Business overview).
    for (const std::string& pid : t.permits) {
        PermitState ps;
        ps.permit = data.permitIndex(pid);
        ps.expires = 0;
        b->permits.push_back(ps);
    }
    for (size_t p = 0; p < b->products.size(); ++p) {
        if (t.products[p].stocked) placeOrder(*b, static_cast<int>(p), b->products[p].orderUpTo);
    }
    b->state = BizState::Setup;
    b->readyDay = day + fitoutDays(b->type, b->space);
    Day openDay = b->readyDay;
    for (const PermitState& ps : b->permits) openDay = std::max(openDay, ps.readyDay);
    r.message = "Lease signed and kit ordered; it is ready on " + formatDay(openDay) +
                ". Apply for the " + std::to_string(b->permits.size()) + " required permits on the overview: it cannot open without them.";
    return r;
}

CommandResult World::applyForLoan(int bank, Id borrowerBusiness, Money amount, int termMonths, bool creditLine, int riskType) {
    if (bank < 0 || bank >= static_cast<int>(data.banks.size())) return CommandResult::fail("Unknown bank.");
    if (amount <= 0) return CommandResult::fail("Enter an amount.");
    if (toDollars(amount) > data.banks[static_cast<size_t>(bank)].maxLoan) {
        return CommandResult::fail(data.banks[static_cast<size_t>(bank)].name + " lends at most " +
                                   formatMoneyShort(toCents(data.banks[static_cast<size_t>(bank)].maxLoan)) + ".");
    }
    if (borrowerBusiness != kNoId) {
        const Business* b = findBusiness(borrowerBusiness);
        if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    }
    for (const LoanApplication& a : applications) {
        if (a.bank == bank && a.borrowerBusiness == borrowerBusiness) return CommandResult::fail("You already have an application pending at this bank.");
    }
    const Day cooldown = bankCooldownUntil(bank, borrowerBusiness);
    if (cooldown >= 0) {
        return CommandResult::fail(data.banks[static_cast<size_t>(bank)].name + " declined this borrower recently and will look again from " +
                                   formatDay(cooldown) + ". Try another bank.");
    }
    if (!creditLine && (termMonths < 6 || termMonths > 120)) return CommandResult::fail("Terms run from 6 to 120 months.");
    CommandResult r;
    if (!spendTime("apply_loan", false, r)) return r;
    LoanApplication a;
    a.id = nextId++;
    a.bank = bank;
    a.borrowerBusiness = borrowerBusiness;
    a.amount = amount;
    a.termMonths = termMonths;
    a.creditLine = creditLine;
    if (riskType < 0) {
        const Business* b = findBusiness(borrowerBusiness);
        riskType = b ? b->type : 0;
    }
    a.riskType = riskType;
    a.submitted = day;
    r.createdId = a.id;
    if (quickDecision(bank, amount, creditLine)) {
        std::string outcome;
        decideApplication(a, outcome);
        r.message = outcome;
        return r;
    }
    applications.push_back(a);
    r.message = "Application sent to the credit committee at " + data.banks[static_cast<size_t>(bank)].name + ". It decides tonight.";
    return r;
}

bool World::quickDecision(int bank, Money amount, bool creditLine) const {
    if (bank < 0 || bank >= static_cast<int>(data.banks.size())) return false;
    const BankDef& b = data.banks[static_cast<size_t>(bank)];
    return !creditLine && b.quickLimit > 0 && toDollars(amount) <= b.quickLimit + 0.5;
}

Day World::bankCooldownUntil(int bank, Id borrowerBusiness) const {
    for (const BankCooldown& c : bankCooldowns) {
        if (c.bank == bank && c.borrowerBusiness == borrowerBusiness && c.until > day) return c.until;
    }
    return -1;
}

int World::fitoutDays(int type, Id spaceId) const {
    if (type < 0 || type >= static_cast<int>(data.types.size())) return 0;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    if (spaceId >= 0 && spaceId < static_cast<Id>(spaces.size()) && spaces[static_cast<size_t>(spaceId)].lastType == type) {
        return std::min(t.fitoutDays, 3); // second-generation space: the build-out is already there
    }
    return t.fitoutDays;
}

bool World::decideApplication(const LoanApplication& a, std::string& outcome) {
    const BankDef& bank = data.banks[static_cast<size_t>(a.bank)];
    const LoanQuote q = quoteLoan(a.bank, a.borrowerBusiness, a.amount, a.termMonths, a.creditLine, a.riskType);
    player.creditScore = std::max(300, player.creditScore - 2); // hard inquiry
    if (!q.approved) {
        std::string missing;
        for (const LoanCheck& c : q.checks) {
            if (!c.pass) missing += (missing.empty() ? "" : "; ") + c.name + " (" + c.detail + ")";
        }
        outcome = bank.name + " declined " + formatMoneyShort(a.amount) + ". Not met: " + missing + ".";
        addInbox("note", bank.name + " declined your application", outcome, {}, 0, day);
        return false;
    }
    Loan l;
    l.id = static_cast<Id>(loans.size());
    l.bank = a.bank;
    l.borrowerBusiness = a.borrowerBusiness;
    l.creditLine = a.creditLine;
    l.rate = q.rate;
    l.purpose = a.creditLine ? "Credit line" : "Term loan";
    l.guaranteed = a.borrowerBusiness != kNoId;
    char rateText[16];
    std::snprintf(rateText, sizeof(rateText), "%.2f%%", q.rate * 100.0);
    if (a.creditLine) {
        l.limit = a.amount;
    } else {
        l.balance = a.amount;
        l.original = a.amount;
        l.termMonths = a.termMonths;
        l.payment = q.monthlyPayment;
        l.nextDue = day + 30;
        Ledger& ledger = a.borrowerBusiness == kNoId ? player.ledger : businesses[static_cast<size_t>(a.borrowerBusiness)].ledger;
        ledger.post(day, "Loan from " + bank.name, {{Account::Cash, a.amount}, {Account::LoansPayable, -a.amount}});
    }
    loans.push_back(l);
    if (a.creditLine && a.borrowerBusiness != kNoId) businesses[static_cast<size_t>(a.borrowerBusiness)].creditLine = l.id;
    if (a.bank < static_cast<int>(player.bankTrust.size())) player.bankTrust[static_cast<size_t>(a.bank)] += 3.0;
    outcome = a.creditLine ? bank.name + " approved a credit line of " + formatMoneyShort(a.amount) + " at " + rateText + "."
                           : bank.name + " approved: " + formatMoneyShort(a.amount) + " is in the account. " + std::to_string(a.termMonths) +
                                 " monthly payments of " + formatMoney(q.monthlyPayment) + " at " + rateText +
                                 (l.guaranteed ? ", personally guaranteed." : ".");
    addInbox("note", bank.name + " approved your application", outcome, {}, 0, day);
    unlock("first_loan");
    return true;
}

CommandResult World::applyForCard(int bank, Id borrowerBusiness) {
    if (bank < 0 || bank >= static_cast<int>(data.banks.size())) return CommandResult::fail("Unknown bank.");
    Business* b = nullptr;
    if (borrowerBusiness != kNoId) {
        b = findBusiness(borrowerBusiness);
        if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
        if (b->creditCard != kNoId) return CommandResult::fail(b->name + " already has a card.");
    } else if (player.creditCard != kNoId) {
        return CommandResult::fail("You already have a personal card.");
    }
    const int score = player.creditScore;
    if (score < 600) return CommandResult::fail("Card issuers want a credit score of at least 600 (you have " + std::to_string(score) + ").");
    CommandResult r;
    if (!spendTime("apply_loan", false, r)) return r;
    player.creditScore = std::max(300, player.creditScore - 2);
    double limit = score >= 760 ? 20000 : (score >= 700 ? 10000 : (score >= 650 ? 5000 : 2000));
    if (b) limit *= 2.0;
    Loan l;
    l.id = static_cast<Id>(loans.size());
    l.bank = bank;
    l.borrowerBusiness = borrowerBusiness;
    l.creditLine = true;
    l.card = true;
    l.limit = toCents(limit);
    l.rate = 0.2299;
    l.guaranteed = b != nullptr;
    l.purpose = b ? "Business credit card" : "Personal credit card";
    loans.push_back(l);
    if (b) b->creditCard = l.id;
    else player.creditCard = l.id;
    r.message = data.banks[static_cast<size_t>(bank)].name + " issued a " + (b ? "business" : "personal") + " card with a " + formatMoneyShort(l.limit) +
                " limit at 22.99%. It pays bills when cash runs short, earns 1% back, and wants at least the minimum by each due date.";
    return r;
}

CommandResult World::drawFromLine(Id loanId, Money amount) {
    if (loanId < 0 || loanId >= static_cast<Id>(loans.size())) return CommandResult::fail("Unknown credit line.");
    Loan& l = loans[static_cast<size_t>(loanId)];
    if (!l.creditLine || l.card) return CommandResult::fail("Draw cash from a credit line, not a card.");
    if (l.frozen) return CommandResult::fail("This line is frozen after missed payments.");
    if (amount <= 0) return CommandResult::fail("Enter an amount.");
    if (amount > creditAvailable(loanId)) return CommandResult::fail("That is more than the line has available (" + formatMoneyShort(creditAvailable(loanId)) + ").");
    Ledger* ledger = &player.ledger;
    if (l.borrowerBusiness != kNoId) {
        Business* b = findBusiness(l.borrowerBusiness);
        if (!b || !b->playerOwned) return CommandResult::fail("Not your line.");
        ledger = &b->ledger;
    }
    l.balance += amount;
    ledger->post(day, "Credit line draw", {{Account::Cash, amount}, {Account::LoansPayable, -amount}});
    CommandResult r;
    r.ok = true;
    r.message = formatMoneyShort(amount) + " drawn from the line into the account.";
    return r;
}

CommandResult World::repayLoan(Id loanId, Money amount) {
    if (loanId < 0 || loanId >= static_cast<Id>(loans.size())) return CommandResult::fail("Unknown loan.");
    Loan& l = loans[static_cast<size_t>(loanId)];
    if (l.closed || l.balance <= 0) return CommandResult::fail("Nothing to repay.");
    Ledger* ledger = &player.ledger;
    if (l.borrowerBusiness != kNoId) {
        Business* b = findBusiness(l.borrowerBusiness);
        if (!b || !b->playerOwned) return CommandResult::fail("Not your loan.");
        ledger = &b->ledger;
    }
    amount = std::min(amount, l.balance);
    if (amount <= 0) return CommandResult::fail("Enter an amount.");
    if (ledger->cash() < amount) return CommandResult::fail("Not enough cash to repay that much.");
    CommandResult r;
    if (!spendTime("repay_loan", false, r)) return r;
    ledger->post(day, "Loan repayment", {{Account::LoansPayable, amount}, {Account::Cash, -amount}});
    l.balance -= amount;
    if (l.balance == 0 && !l.creditLine) {
        l.closed = true;
        unlock("loan_repaid");
    }
    r.message = "Repaid " + formatMoney(amount) + ".";
    return r;
}

CommandResult World::investInBusiness(Id id, Money amount) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (amount <= 0) return CommandResult::fail("Enter an amount.");
    const Money available = player.ledger.cash() + creditAvailable(player.creditLine);
    if (available < amount) return CommandResult::fail("You have " + formatMoneyShort(available) + " including your credit line.");
    CommandResult r;
    if (!spendTime("transfer_cash", false, r)) return r;
    if (player.ledger.cash() < amount) drawPersonalCredit(amount - player.ledger.cash());
    player.ledger.post(day, "Invest in " + b->name, {{Account::Investments, amount}, {Account::Cash, -amount}});
    b->ledger.post(day, "Owner investment", {{Account::Cash, amount}, {Account::OwnerEquity, -amount}});
    r.message = "Moved " + formatMoney(amount) + " into " + b->name + ".";
    return r;
}

std::vector<MoneyAccount> World::moneyAccounts() const {
    std::vector<MoneyAccount> out;
    MoneyAccount me;
    me.end = MoneyEnd{MoneyKind::Personal, kNoId};
    me.name = "Your personal account";
    me.kind = "cash";
    me.balance = player.ledger.cash();
    out.push_back(me);
    for (Id bid : playerBusinesses()) {
        const Business& b = businesses[static_cast<size_t>(bid)];
        MoneyAccount a;
        a.end = MoneyEnd{MoneyKind::Business, bid};
        a.name = b.name + " account";
        a.kind = "cash";
        a.balance = b.ledger.cash();
        out.push_back(a);
    }
    for (const Loan& l : loans) {
        if (l.closed) continue;
        const Business* b = l.borrowerBusiness != kNoId ? findBusiness(l.borrowerBusiness) : nullptr;
        if (b && !b->playerOwned) continue;
        if (!b && l.borrowerBusiness != kNoId) continue;
        MoneyAccount a;
        a.end = MoneyEnd{MoneyKind::Debt, l.id};
        const std::string who = b ? b->name : std::string("You");
        a.kind = l.card ? "card" : (l.creditLine ? "line" : "loan");
        a.name = who + ": " + (l.card ? "credit card" : (l.creditLine ? (l.purpose.empty() ? std::string("credit line") : l.purpose) : "term loan")) + ", " +
                 data.banks[static_cast<size_t>(l.bank)].name;
        a.balance = l.balance;
        a.limit = l.limit;
        a.available = l.creditLine ? creditAvailable(l.id) : 0;
        a.rate = l.rate;
        a.minimumDue = l.creditLine ? l.minimumDue : l.payment;
        a.dueDay = l.creditLine ? l.dueDay : l.nextDue;
        a.frozen = l.frozen;
        out.push_back(a);
    }
    return out;
}

CommandResult World::moveMoney(const MoneyEnd& from, const MoneyEnd& to, Money amount) {
    if (amount <= 0) return CommandResult::fail("Enter an amount.");
    auto bizOf = [&](const MoneyEnd& e) -> Business* {
        Business* b = findBusiness(e.id);
        return b && b->playerOwned ? b : nullptr;
    };
    // Where the money comes from.
    Business* fromBiz = nullptr;
    Loan* fromLine = nullptr;
    if (from.kind == MoneyKind::Business) {
        fromBiz = bizOf(from);
        if (!fromBiz) return CommandResult::fail("Not your business.");
        if (fromBiz->ledger.cash() < amount) return CommandResult::fail(fromBiz->name + " has only " + formatMoney(fromBiz->ledger.cash()) + ".");
    } else if (from.kind == MoneyKind::Debt) {
        if (from.id < 0 || from.id >= static_cast<Id>(loans.size())) return CommandResult::fail("Unknown account.");
        fromLine = &loans[static_cast<size_t>(from.id)];
        if (!fromLine->creditLine || fromLine->card) return CommandResult::fail("You can only draw cash from a line of credit, not a card or a loan.");
        if (fromLine->frozen) return CommandResult::fail("That line is frozen after missed payments.");
        if (creditAvailable(from.id) < amount) return CommandResult::fail("The line has only " + formatMoney(creditAvailable(from.id)) + " left.");
        if (fromLine->borrowerBusiness != kNoId && !(to.kind == MoneyKind::Business && to.id == fromLine->borrowerBusiness)) {
            return CommandResult::fail("A business line can only pay into that business.");
        }
    } else if (player.ledger.cash() < amount) {
        return CommandResult::fail("Your personal account has only " + formatMoney(player.ledger.cash()) + ".");
    }
    // Where it goes.
    Business* toBiz = nullptr;
    Loan* toDebt = nullptr;
    if (to.kind == MoneyKind::Business) {
        toBiz = bizOf(to);
        if (!toBiz) return CommandResult::fail("Not your business.");
    } else if (to.kind == MoneyKind::Debt) {
        if (to.id < 0 || to.id >= static_cast<Id>(loans.size())) return CommandResult::fail("Unknown account.");
        toDebt = &loans[static_cast<size_t>(to.id)];
        if (toDebt->closed || toDebt->balance <= 0) return CommandResult::fail("Nothing is owed there.");
        if (toDebt == fromLine) return CommandResult::fail("Pick two different accounts.");
        amount = std::min(amount, toDebt->balance);
    }
    if (from.kind == to.kind && from.id == to.id) return CommandResult::fail("Pick two different accounts.");
    CommandResult r;
    if (!spendTime("transfer_cash", false, r)) return r;
    // Take it out.
    std::string source;
    if (fromBiz) {
        source = fromBiz->name;
    } else if (fromLine) {
        fromLine->balance += amount;
        source = fromLine->purpose.empty() ? "your credit line" : fromLine->purpose;
    } else {
        source = "your personal account";
    }
    // Put it in. Ledger postings keep every book balanced.
    const Money amt = amount;
    if (to.kind == MoneyKind::Personal) {
        if (fromBiz) {
            fromBiz->ledger.post(day, "Owner draw", {{Account::OwnerEquity, amt}, {Account::Cash, -amt}});
            player.ledger.post(day, "Draw from " + fromBiz->name, {{Account::Cash, amt}, {Account::Revenue, -amt}});
        } else if (fromLine) {
            player.ledger.post(day, "Credit line draw", {{Account::Cash, amt}, {Account::LoansPayable, -amt}});
        }
        r.message = "Moved " + formatMoney(amt) + " from " + source + " to your personal account.";
    } else if (toBiz) {
        if (fromBiz) {
            fromBiz->ledger.post(day, "Transfer to " + toBiz->name, {{Account::OwnerEquity, amt}, {Account::Cash, -amt}});
            toBiz->ledger.post(day, "Transfer from " + fromBiz->name, {{Account::Cash, amt}, {Account::OwnerEquity, -amt}});
        } else if (fromLine && fromLine->borrowerBusiness == toBiz->id) {
            toBiz->ledger.post(day, "Credit line draw", {{Account::Cash, amt}, {Account::LoansPayable, -amt}});
        } else {
            // Personal money (or the personal line) invested in the business.
            if (fromLine) player.ledger.post(day, "Credit line draw", {{Account::Cash, amt}, {Account::LoansPayable, -amt}});
            player.ledger.post(day, "Invest in " + toBiz->name, {{Account::Investments, amt}, {Account::Cash, -amt}});
            toBiz->ledger.post(day, "Owner investment", {{Account::Cash, amt}, {Account::OwnerEquity, -amt}});
        }
        r.message = "Moved " + formatMoney(amt) + " from " + source + " to " + toBiz->name + ".";
    } else if (toDebt) {
        Business* debtor = toDebt->borrowerBusiness != kNoId ? bizOf(MoneyEnd{MoneyKind::Business, toDebt->borrowerBusiness}) : nullptr;
        Ledger& debtLedger = debtor ? debtor->ledger : player.ledger;
        // First bring the money onto the debtor's books, then pay.
        if (fromBiz && fromBiz != debtor) {
            fromBiz->ledger.post(day, "Owner draw", {{Account::OwnerEquity, amt}, {Account::Cash, -amt}});
            if (debtor) debtor->ledger.post(day, "Transfer from " + fromBiz->name, {{Account::Cash, amt}, {Account::OwnerEquity, -amt}});
            else player.ledger.post(day, "Draw from " + fromBiz->name, {{Account::Cash, amt}, {Account::Revenue, -amt}});
        } else if (fromLine) {
            player.ledger.post(day, "Credit line draw", {{Account::Cash, amt}, {Account::LoansPayable, -amt}});
            if (debtor) {
                player.ledger.post(day, "Invest in " + debtor->name, {{Account::Investments, amt}, {Account::Cash, -amt}});
                debtor->ledger.post(day, "Owner investment", {{Account::Cash, amt}, {Account::OwnerEquity, -amt}});
            }
        } else if (!fromBiz && debtor) {
            player.ledger.post(day, "Invest in " + debtor->name, {{Account::Investments, amt}, {Account::Cash, -amt}});
            debtor->ledger.post(day, "Owner investment", {{Account::Cash, amt}, {Account::OwnerEquity, -amt}});
        }
        debtLedger.post(day, toDebt->card ? "Card payment" : "Loan repayment", {{Account::LoansPayable, amt}, {Account::Cash, -amt}});
        toDebt->balance -= amt;
        if (toDebt->minimumDue > 0) toDebt->minimumDue = std::max<Money>(0, toDebt->minimumDue - amt);
        if (toDebt->balance == 0 && !toDebt->creditLine) {
            toDebt->closed = true;
            unlock("loan_repaid");
        }
        r.message = "Paid " + formatMoney(amt) + " off " + (toDebt->card ? "the card" : "the debt") + " from " + source + ".";
    }
    return r;
}

CommandResult World::payOwner(Id id, Money amount) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (amount <= 0 || b->ledger.cash() < amount) return CommandResult::fail("The business does not have that much cash.");
    CommandResult r;
    if (!spendTime("transfer_cash", false, r)) return r;
    b->ledger.post(day, "Owner draw", {{Account::OwnerEquity, amount}, {Account::Cash, -amount}});
    player.ledger.post(day, "Draw from " + b->name, {{Account::Cash, amount}, {Account::Revenue, -amount}});
    r.message = "Paid yourself " + formatMoney(amount) + " from " + b->name + ".";
    return r;
}

CommandResult World::setPrice(Id id, int product, double price) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (product < 0 || product >= static_cast<int>(b->products.size())) return CommandResult::fail("Unknown product.");
    const double base = data.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(product)].basePrice;
    if (price <= 0 || price > base * 5.0) return CommandResult::fail("That price is out of range.");
    CommandResult r;
    if (!spendTime("set_price", false, r)) return r;
    b->products[static_cast<size_t>(product)].price = std::round(price * 100.0) / 100.0;
    r.message = "Price set. Customers see it from today.";
    return r;
}

CommandResult World::setHours(Id id, int weekday, int openH, int closeH) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (weekday < -1 || weekday > 6) return CommandResult::fail("Unknown day.");
    if (openH < 0 || closeH > 24 || closeH < openH) return CommandResult::fail("Opening hours must run from 0 to 24 with closing after opening.");
    CommandResult r;
    if (!spendTime("set_hours", false, r)) return r;
    for (int wd = 0; wd < kDaysPerWeek; ++wd) {
        if (weekday != -1 && wd != weekday) continue;
        b->openHour[static_cast<size_t>(wd)] = static_cast<std::int8_t>(openH);
        b->closeHour[static_cast<size_t>(wd)] = static_cast<std::int8_t>(std::min(closeH, 24));
    }
    r.message = openH == closeH ? "Closed on that day." : "Opening hours updated.";
    return r;
}

CommandResult World::setReorderRule(Id id, int product, double reorderPoint, double orderUpTo) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (product < 0 || product >= static_cast<int>(b->products.size())) return CommandResult::fail("Unknown product.");
    if (!data.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(product)].stocked) return CommandResult::fail("Services have no stock.");
    if (reorderPoint < 0 || orderUpTo < reorderPoint) return CommandResult::fail("Order-up-to must be at least the reorder point.");
    CommandResult r;
    if (!spendTime("set_reorder", false, r)) return r;
    b->products[static_cast<size_t>(product)].reorderPoint = reorderPoint;
    b->products[static_cast<size_t>(product)].orderUpTo = orderUpTo;
    r.message = "Reorder rule saved. Orders go out automatically at midnight.";
    return r;
}

CommandResult World::orderStock(Id id, int product, double qty, bool viaAssistant, int supplier) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (product < 0 || product >= static_cast<int>(b->products.size())) return CommandResult::fail("Unknown product.");
    if (!data.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(product)].stocked) return CommandResult::fail("Services have no stock.");
    if (qty <= 0) return CommandResult::fail("Enter a quantity.");
    CommandResult r;
    if (supplier >= 0 && !supplies(supplier, b->type, product)) {
        return CommandResult::fail("That supplier does not carry this.");
    }
    const OrderQuote q = quoteOrder(id, product, qty, supplier);
    if (budgetBlocks(*b, BudgetStock, toCents(q.total)))
        return CommandResult::fail("Over the stock budget: " + formatMoney(budgetRoom(*b, BudgetStock)) + " left this month. Raise it on the Finance page or order less.");
    if (!stockFits(*b, toCents(q.total)))
        return CommandResult::fail("No room for it: the back room holds about " + formatMoneyShort(stockCapacity(*b)) + " of stock and " + formatMoneyShort(stockValue(*b)) +
                                   " is there or on the way. Rent storage on the Growth screen, or order less.");
    if (!spendTime("order_stock", viaAssistant, r)) return r;
    placeOrder(*b, product, qty, supplier);
    char buf[256];
    std::snprintf(buf, sizeof buf, "Ordered %.0f from %s at $%.2f each%s. Arrives %s, paid on delivery%s.", q.qty,
                  data.suppliers[static_cast<size_t>(q.supplier)].name.c_str(), q.unitCost,
                  q.discount > 0 ? (" (" + std::to_string(static_cast<int>(std::lround(q.discount * 100))) + "% bulk discount)").c_str() : "",
                  formatDay(q.arrives).c_str(), q.deliveryFee > 0 ? (" plus a $" + std::to_string(static_cast<int>(q.deliveryFee)) + " delivery fee").c_str() : "");
    r.message = buf;
    return r;
}

CommandResult World::setOrderRule(Id id, int product, int mode, int everyDays) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (product < 0 || product >= static_cast<int>(b->products.size())) return CommandResult::fail("Unknown product.");
    if (!data.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(product)].stocked) return CommandResult::fail("Services have no stock.");
    if (mode < 0 || mode > 2) return CommandResult::fail("Unknown rule.");
    if (mode == 2 && (everyDays < 1 || everyDays > 60)) return CommandResult::fail("Order every 1 to 60 days.");
    CommandResult r;
    if (!spendTime("set_reorder", false, r)) return r;
    ProductState& ps = b->products[static_cast<size_t>(product)];
    ps.ruleMode = mode;
    if (mode == 2) ps.everyDays = everyDays;
    r.message = mode == 0 ? "Manual only: nothing is ordered unless you order it."
              : (mode == 1 ? "Reorders go out at midnight when stock runs low."
                           : "Orders go out every " + std::to_string(everyDays) + " days, sized to last until the next delivery.");
    return r;
}

CommandResult World::setProductSupplier(Id id, int product, int supplier) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (product < 0 || product >= static_cast<int>(b->products.size())) return CommandResult::fail("Unknown product.");
    if (supplier >= static_cast<int>(data.suppliers.size()) || (supplier >= 0 && !supplies(supplier, b->type, product))) {
        return CommandResult::fail("That supplier does not carry this.");
    }
    CommandResult r;
    if (!spendTime("set_reorder", false, r)) return r;
    b->products[static_cast<size_t>(product)].supplier = supplier == b->supplier ? -1 : supplier;
    r.message = "Now buying " + data.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(product)].name + " from " +
                data.suppliers[static_cast<size_t>(supplierFor(*b, product))].name + ".";
    return r;
}

CommandResult World::chooseSupplier(Id id, int supplier, bool exclusive, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (supplier < 0 || supplier >= static_cast<int>(data.suppliers.size()) ||
        data.suppliers[static_cast<size_t>(supplier)].typeId != data.types[static_cast<size_t>(b->type)].id ||
        !data.suppliers[static_cast<size_t>(supplier)].generalist()) {
        return CommandResult::fail("That supplier does not serve this business (specialists are chosen per product).");
    }
    CommandResult r;
    if (!spendTime("choose_supplier", viaAssistant, r)) return r;
    b->supplier = supplier;
    b->exclusive = exclusive;
    r.message = "Now buying from " + data.suppliers[static_cast<size_t>(supplier)].name + (exclusive ? " on an exclusive deal." : ".");
    return r;
}

CommandResult World::postJob(Id id, int role, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (role < 0) role = data.roleIndex(data.types[static_cast<size_t>(b->type)].staffRole);
    if (role < 0 || role >= static_cast<int>(data.roles.size())) return CommandResult::fail("Unknown role.");
    for (const JobPosting& p : postings) {
        if (p.business == id && p.role == role) return CommandResult::fail("That job is already posted. Candidates arrive tomorrow.");
    }
    if (isSupportRole(role) && static_cast<int>(b->staff.size()) < supportRoleMinStaff(role))
        return CommandResult::fail("A " + data.roles[static_cast<size_t>(role)].name + " pays off from about " + std::to_string(supportRoleMinStaff(role)) + " staff.");
    CommandResult r;
    if (!spendTime("post_job", viaAssistant, r)) return r;
    postings.push_back(JobPosting{id, role});
    r.message = "Job posted for a " + data.roles[static_cast<size_t>(role)].name + ". Candidates will apply overnight.";
    return r;
}

CommandResult World::interview(Id candidate, bool viaAssistant) {
    Employee* e = findEmployee(candidate);
    if (!e || e->candidateFor == kNoId || e->employer != kNoId) return CommandResult::fail("That person is not a candidate.");
    CommandResult r;
    double width = 0.06;
    if (viaAssistant) {
        const Id a = assistantId();
        if (a != kNoId) width = 0.06 + 0.12 * (1.0 - people[static_cast<size_t>(a)].skill);
    }
    if (!spendTime("interview", viaAssistant, r)) return r;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), static_cast<std::uint64_t>(candidate) * 7919u));
    const double centre = clampValue(e->skill + rng.range(-width / 2, width / 2), 0.0, 1.0);
    e->shownLo = std::max(0.0, centre - width);
    e->shownHi = std::min(1.0, centre + width);
    r.message = e->name + ": skill " + std::to_string(static_cast<int>(e->shownLo * 100)) + " to " +
                std::to_string(static_cast<int>(e->shownHi * 100)) + ", asks $" +
                std::to_string(static_cast<int>(e->expectedWage)) + "/h" + (e->specialist ? ", a specialist." : ".");
    return r;
}

CommandResult World::hire(Id id, Id candidate, double wage) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    Employee* e = findEmployee(candidate);
    if (!e || e->employer != kNoId || e->candidateFor != id) return CommandResult::fail("That person has not applied here.");
    if (wage < data.economy.minWage) return CommandResult::fail("The minimum wage is $" + std::to_string(data.economy.minWage) + "/h.");
    if (wage < e->expectedWage * 0.95) return CommandResult::fail(e->name + " wants at least $" + std::to_string(static_cast<int>(std::ceil(e->expectedWage * 0.95))) + "/h.");
    CommandResult r;
    if (!spendTime("hire", false, r)) return r;
    JobTerms terms = minimumTerms(id);
    terms.wage = std::max(terms.wage, wage);
    employ(*b, *e, terms);
    r.message = e->name + " joins " + b->name + " at $" + std::to_string(static_cast<int>(std::round(e->wage))) + "/h.";
    return r;
}

CommandResult World::fire(Id employee) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    CommandResult r;
    if (!spendTime("fire", false, r)) return r;
    const Money severance = toCents(e->wage * 40.0 * (1.0 + data.economy.payrollLoad));
    payFromBusiness(*b, severance, Account::Wages, "Severance: " + e->name);
    b->staff.erase(std::remove(b->staff.begin(), b->staff.end(), employee), b->staff.end());
    e->employer = kNoId;
    e->shifts.fill(Shift());
    e->morale = 0.4;
    for (Id pid : b->staff) people[static_cast<size_t>(pid)].morale = std::max(0.0, people[static_cast<size_t>(pid)].morale - 0.08);
    r.message = e->name + " has left with one week of severance (" + formatMoney(severance) + "). The team's morale dropped.";
    return r;
}

CommandResult World::setShift(Id employee, int weekday, int startH, int endH) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    const Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (weekday < 0 || weekday > 6 || startH < 0 || endH > 24 || endH < startH) return CommandResult::fail("Invalid shift.");
    if (endH - startH > 12) return CommandResult::fail("Shifts are limited to 12 hours.");
    CommandResult r;
    if (!spendTime("set_shift", false, r)) return r;
    e->shifts[static_cast<size_t>(weekday)] = Shift{static_cast<std::int8_t>(startH), static_cast<std::int8_t>(endH)};
    r.message = "Shift updated.";
    return r;
}

CommandResult World::autoSchedule(Id id, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    CommandResult r;
    if (!spendTime("auto_schedule", viaAssistant, r)) return r;
    scheduleStaff(*b);
    r.message = "The weekly schedule now covers opening hours with the staff you have.";
    return r;
}

CommandResult World::setWage(Id employee, double wage) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    const Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (wage < data.economy.minWage) return CommandResult::fail("Below the minimum wage.");
    CommandResult r;
    if (!spendTime("set_wage", false, r)) return r;
    if (wage < e->wage) e->morale = std::max(0.0, e->morale - 0.15);
    else e->morale = std::min(1.0, e->morale + 0.4 * (wage / e->wage - 1.0));
    e->wage = std::round(wage * 100.0) / 100.0;
    e->terms.wage = e->wage;
    r.message = e->name + " now earns $" + std::to_string(static_cast<int>(std::round(wage))) + "/h.";
    return r;
}

CommandResult World::workShift(Id id, int startH, int endH) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state == BizState::Setup) return CommandResult::fail(b->name + " is still being fitted out; it opens on " + isoDay(b->readyDay) + " if its permits are in.");
    if (b->state != BizState::Open) return CommandResult::fail("The business is not open yet.");
    if (startH < 0 || endH > 24 || endH <= startH) return CommandResult::fail("Invalid shift.");
    for (const Business& other : businesses) {
        if (other.playerOwned && other.id != id && other.ownerShiftStart >= 0) return CommandResult::fail("You are already working a shift elsewhere today.");
    }
    const int minutes = (endH - startH) * 60;
    if (player.minutesLeft < minutes) return CommandResult::fail("Not enough time left today for that shift.");
    player.minutesLeft -= minutes;
    b->ownerShiftStart = static_cast<std::int8_t>(startH);
    b->ownerShiftEnd = static_cast<std::int8_t>(endH);
    CommandResult r;
    r.ok = true;
    r.minutesSpent = minutes;
    r.message = "You are on tonight's roster from " + std::to_string(startH) + ":00 to " + std::to_string(endH) + ":00.";
    return r;
}

AdReach World::adReach(const Business& b, int channel, std::uint8_t segMask, std::uint8_t ageMask, std::uint8_t genderMask) const {
    AdReach out;
    const AdChannelDef& c = data.adChannels[static_cast<size_t>(channel)];
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    std::array<double, 3> age = c.age;
    std::array<double, 2> gender = c.gender;
    const size_t segCount = data.segments.size();
    if (c.targetable) {
        int ages = 0;
        int genders = 0;
        for (int a = 0; a < 3; ++a) ages += (ageMask >> a) & 1;
        for (int g = 0; g < 2; ++g) genders += (genderMask >> g) & 1;
        for (int a = 0; a < 3; ++a) age[static_cast<size_t>(a)] = ages > 0 && ((ageMask >> a) & 1) ? 1.0 / ages : 0.0;
        for (int g = 0; g < 2; ++g) gender[static_cast<size_t>(g)] = genders > 0 && ((genderMask >> g) & 1) ? 1.0 / genders : 0.0;
        int segs = 0;
        for (size_t s = 0; s < segCount; ++s) segs += (segMask >> s) & 1;
        // Narrow targeting puts every dollar in front of fewer, better-matched people.
        const double narrow = (3.0 - ages) * 0.15 + (2.0 - genders) * 0.15 + (segs > 0 ? (static_cast<double>(segCount) / segs - 1.0) * 0.2 : 0.0);
        out.concentration = 1.0 + narrow;
        if (ages == 0 || genders == 0 || segs == 0) out.concentration = 0.0;
    }
    double ageFit = 0;
    double genderFit = 0;
    for (size_t a = 0; a < 3; ++a) ageFit += age[a] * t.audAge[a];
    for (size_t g = 0; g < 2; ++g) genderFit += gender[g] * t.audGender[g];
    out.fit = clampValue(3.0 * ageFit, 0.15, 2.5) * clampValue(2.0 * genderFit, 0.15, 2.0);
    for (size_t s = 0; s < segCount && s < static_cast<size_t>(kMaxSegments); ++s) {
        const double aff = c.targetable ? (((segMask >> s) & 1) ? 1.0 : 0.05) : c.segmentAffinity[s];
        out.perHundred[s] = c.efficiency * aff * out.concentration * out.fit;
    }
    return out;
}

CommandResult World::startAdCampaign(Id id, int channel, double perDay, int days, bool viaAssistant, std::uint8_t segMask, std::uint8_t ageMask,
                                     std::uint8_t genderMask) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (channel < 0 || channel >= static_cast<int>(data.adChannels.size())) return CommandResult::fail("Unknown channel.");
    const AdChannelDef& c = data.adChannels[static_cast<size_t>(channel)];
    if (perDay < c.minPerDay) return CommandResult::fail(c.name + " needs at least $" + std::to_string(static_cast<int>(c.minPerDay)) + " a day.");
    if (days < 1 || days > 90) return CommandResult::fail("Campaigns run 1 to 90 days.");
    if (c.targetable && (segMask == 0 || (ageMask & 7) == 0 || (genderMask & 3) == 0)) return CommandResult::fail("Pick at least one group, one age band and one gender.");
    if (budgetBlocks(*b, BudgetMarketing, toCents(perDay)))
        return CommandResult::fail("Over the marketing budget: " + formatMoney(budgetRoom(*b, BudgetMarketing)) + " left this month.");
    CommandResult r;
    if (!spendTime("ad_campaign", viaAssistant, r)) return r;
    AdCampaign ad{channel, toCents(perDay), day + days - 1};
    if (c.targetable) {
        ad.segMask = segMask;
        ad.ageMask = ageMask;
        ad.genderMask = genderMask;
    }
    b->ads.push_back(ad);
    unlock("first_ad");
    const AdReach reach = adReach(*b, channel, ad.segMask, ad.ageMask, ad.genderMask);
    char buf[96];
    std::snprintf(buf, sizeof buf, " Audience match %.0f%%.", reach.fit * 100.0);
    r.message = c.name + " campaign booked for " + std::to_string(days) + " days at " + formatMoneyShort(toCents(perDay)) + " a day." + buf;
    return r;
}

// Hidden per-install factor: the same sign works better in one spot than another,
// and the player is never told by how much (0.4x .. 1.4x).
double fixtureLuck(const Business& b, const FixtureState& f) {
    const std::uint64_t h = mixSeed(static_cast<std::uint64_t>(b.id), static_cast<std::uint64_t>(f.fixture) + 977, static_cast<std::uint64_t>(f.built));
    return 0.4 + static_cast<double>(h % 1001) / 1000.0;
}

double World::fixtureDemandBoost(const Business& b) const {
    double boost = 0;
    for (const FixtureState& f : b.fixtures) boost += data.fixtures[static_cast<size_t>(f.fixture)].demand * f.condition * fixtureLuck(b, f);
    return boost;
}

CommandResult World::buildFixture(Id id, int fixture, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (fixture < 0 || fixture >= static_cast<int>(data.fixtures.size())) return CommandResult::fail("Unknown item.");
    const FixtureDef& f = data.fixtures[static_cast<size_t>(fixture)];
    for (const FixtureState& have : b->fixtures) {
        const FixtureDef& h = data.fixtures[static_cast<size_t>(have.fixture)];
        if (h.kind == f.kind && h.tier >= f.tier && have.condition > 0.5) return CommandResult::fail("You already have " + h.name + ".");
    }
    const Money cost = toCents(f.cost);
    if (b->ledger.cash() + creditAvailable(b->creditLine) + creditAvailable(b->creditCard) < cost) return CommandResult::fail("Not enough cash or credit for " + formatMoney(cost) + ".");
    if (budgetBlocks(*b, BudgetUpkeep, cost))
        return CommandResult::fail("Over the repairs and equipment budget: " + formatMoney(budgetRoom(*b, BudgetUpkeep)) + " left this month.");
    CommandResult r;
    if (!spendTime("build_fixture", viaAssistant, r)) return r;
    b->fixtures.erase(std::remove_if(b->fixtures.begin(), b->fixtures.end(),
                                     [&](const FixtureState& have) { return data.fixtures[static_cast<size_t>(have.fixture)].kind == f.kind; }),
                      b->fixtures.end());
    b->fixtures.push_back(FixtureState{fixture, 1.0, day});
    payFromBusiness(*b, cost, Account::Equipment, "Built: " + f.name);
    b->kitCost += cost;
    r.message = f.name + " is up. Cost " + formatMoney(cost) + ".";
    return r;
}

CommandResult World::repairFixture(Id id, int slot) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (slot < 0 || slot >= static_cast<int>(b->fixtures.size())) return CommandResult::fail("Unknown item.");
    FixtureState& fs = b->fixtures[static_cast<size_t>(slot)];
    const FixtureDef& f = data.fixtures[static_cast<size_t>(fs.fixture)];
    if (fs.condition > 0.9) return CommandResult::fail(f.name + " is still in good shape.");
    const Money cost = toCents(f.cost * 0.4 * (1.0 - fs.condition));
    if (budgetBlocks(*b, BudgetUpkeep, cost))
        return CommandResult::fail("Over the repairs and equipment budget: " + formatMoney(budgetRoom(*b, BudgetUpkeep)) + " left this month.");
    CommandResult r;
    if (!spendTime("build_fixture", true, r)) return r;
    payFromBusiness(*b, cost, Account::OtherExpense, "Repair: " + f.name, BudgetUpkeep);
    fs.condition = 1.0;
    r.message = f.name + " repaired for " + formatMoney(cost) + ".";
    return r;
}

Money World::repairCost(const Business& b, bool full) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    double kit = 0;
    for (const KitTierDef& k : t.kits) if (k.tier == b.kitTier) kit = k.cost;
    return toCents(kit * (full ? 0.30 : 0.06));
}

CommandResult World::renovate(Id id, bool full, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (!full && b->kitCondition > 0.9) return CommandResult::fail("The equipment is in good shape; nothing to repair yet.");
    const Money cost = repairCost(*b, full);
    if (b->ledger.cash() + creditAvailable(b->creditLine) + creditAvailable(b->creditCard) < cost) return CommandResult::fail("Not enough cash or credit for " + formatMoney(cost) + ".");
    if (budgetBlocks(*b, BudgetUpkeep, cost))
        return CommandResult::fail("Over the repairs and equipment budget: " + formatMoney(budgetRoom(*b, BudgetUpkeep)) + " left this month.");
    CommandResult r;
    if (!spendTime("renovate", viaAssistant, r)) return r;
    if (full) {
        payFromBusiness(*b, cost, Account::Equipment, "Renovation");
        b->kitCost += cost;
        b->kitCondition = 1.0;
        b->renovatedDay = day;
        for (size_t s = 0; s < data.segments.size(); ++s) b->awareness[s] = std::min(0.95, b->awareness[s] + 0.04);
        r.message = "Renovated for " + formatMoney(cost) + ": like new, and people noticed.";
    } else {
        payFromBusiness(*b, cost, Account::OtherExpense, "Repairs and maintenance", BudgetUpkeep);
        b->kitCondition = std::min(1.0, b->kitCondition + 0.35);
        r.message = "Repairs done for " + formatMoney(cost) + ".";
    }
    b->wearWarned = false;
    return r;
}

CommandResult World::renewPermit(Id id, int slot, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (slot < 0 || slot >= static_cast<int>(b->permits.size())) return CommandResult::fail("Unknown permit.");
    PermitState& ps = b->permits[static_cast<size_t>(slot)];
    if (ps.pending) return CommandResult::fail("That permit application is already in progress.");
    const PermitDef& pd = data.permits[static_cast<size_t>(ps.permit)];
    const bool first = ps.expires == 0;
    if (!first && ps.expires - day > 60) return CommandResult::fail("Renewals open 60 days before expiry.");
    CommandResult r;
    if (!spendTime("renew_permit", viaAssistant, r)) return r;
    payFromBusiness(*b, toCents(pd.cost), Account::Permits, (first ? "Permit: " : "Permit renewal: ") + pd.name);
    if (first) {
        ps.pending = true;
        ps.readyDay = day + std::max(1, pd.waitDays);
        r.message = "Applied for the " + pd.name + ". The city takes " + std::to_string(std::max(1, pd.waitDays)) + " days; it is valid from " + formatDay(ps.readyDay) + ".";
    } else if (ps.expires > day) {
        ps.expires += pd.validDays;
        r.message = pd.name + " renewed until " + formatDay(ps.expires) + ".";
    } else {
        ps.pending = true;
        ps.readyDay = day + 1;
        r.message = pd.name + " had lapsed. It is valid again from tomorrow.";
    }
    return r;
}

CommandResult World::doBooks(Id id, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->booksDone) return CommandResult::fail("This week's books are already done.");
    if (b->accountingService) return CommandResult::fail("Your accounting service already does the books.");
    if (b->booksByHand) return CommandResult::fail("You chose to do the books by hand: open the worksheet.");
    CommandResult r;
    if (!spendTime("do_books", viaAssistant, r)) return r;
    b->booksDone = true;
    r.message = "Books and payroll are done for this week.";
    return r;
}

CommandResult World::setAccountingService(Id id, bool enabled) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    CommandResult r;
    if (!spendTime("accounting_service", false, r)) return r;
    b->accountingService = enabled;
    if (enabled) b->booksByHand = false;
    r.message = enabled ? "An accounting firm now does the weekly books for " + formatMoneyShort(toCents(data.economy.accountingServiceWeekly)) + " a week."
                        : "Accounting service cancelled. Do the books yourself each week.";
    return r;
}

const char* bookCategoryName(int category) {
    switch (category) {
        case BookSales: return "Sales";
        case BookSupplies: return "Stock and supplies";
        case BookWages: return "Wages and payroll";
        case BookRent: return "Rent";
        case BookUtilities: return "Utilities";
        case BookMarketing: return "Marketing";
        case BookInsurance: return "Insurance";
        case BookFees: return "Fees, permits and taxes";
        case BookLoan: return "Loans and interest";
        case BookOwner: return "Owner money in or out";
        case BookEquipment: return "Equipment and fit-out";
        default: return "?";
    }
}

namespace {
int bookCategoryFor(Account a) {
    switch (a) {
        case Account::Revenue: case Account::Receivables: case Account::SalesTaxPayable: case Account::CashOnHand: return BookSales;
        case Account::Inventory: case Account::CostOfGoods: case Account::Spoilage: return BookSupplies;
        case Account::Wages: case Account::WagesPayable: return BookWages;
        case Account::Rent: case Account::Deposits: return BookRent;
        case Account::Utilities: return BookUtilities;
        case Account::Marketing: return BookMarketing;
        case Account::Insurance: return BookInsurance;
        case Account::LoansPayable: case Account::Interest: return BookLoan;
        case Account::OwnerEquity: case Account::Investments: return BookOwner;
        case Account::Equipment: case Account::AccumulatedDepreciation: return BookEquipment;
        default: return BookFees;
    }
}
} // namespace

CommandResult World::setBooksByHand(Id id, bool byHand) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    b->booksByHand = byHand;
    if (byHand) b->accountingService = false;
    CommandResult r;
    r.ok = true;
    r.message = byHand ? "You will sort and reconcile the books yourself each week. Open the worksheet before Sunday night."
                       : "Back to quick books: one button, three hours.";
    return r;
}

CommandResult World::openBooks(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->booksDone) return CommandResult::fail("This week's books are already filed.");
    if (b->books.open) return CommandResult::fail("The worksheet is already open.");
    CommandResult r;
    if (!spendTime("do_books_hand", false, r)) return r;
    BookWorksheet& w = b->books;
    const int lastErrors = w.lastErrors;
    w = BookWorksheet();
    w.lastErrors = lastErrors;
    w.open = true;
    w.to = day;
    w.from = day - 6;
    Money flow = 0;
    Money tax = 0;
    for (const JournalEntry& e : b->ledger.journal()) {
        if (e.day < w.from || e.day > w.to) continue;
        Money cash = 0;
        Account other = Account::OtherExpense;
        Money otherSize = -1;
        for (const JournalLine& l : e.lines) {
            if (l.account == Account::Cash) cash += l.amount;
            else if (std::llabs(l.amount) > otherSize) {
                otherSize = std::llabs(l.amount);
                other = l.account;
            }
            if (l.account == Account::SalesTaxPayable && l.amount < 0) tax -= l.amount;
        }
        if (cash == 0) continue;
        flow += cash;
        BookItem item;
        item.day = e.day;
        item.memo = e.memo;
        item.amount = cash;
        item.answer = bookCategoryFor(other);
        // Same memo on the same day reads as one bank line.
        if (!w.items.empty() && w.items.back().day == item.day && w.items.back().memo == item.memo) w.items.back().amount += cash;
        else w.items.push_back(item);
    }
    // A bank statement lists only real money moves; keep the 24 largest so the sheet stays readable.
    if (w.items.size() > 24) {
        std::vector<BookItem> keep = w.items;
        std::sort(keep.begin(), keep.end(), [](const BookItem& x, const BookItem& y) { return std::llabs(x.amount) > std::llabs(y.amount); });
        keep.resize(24);
        std::sort(keep.begin(), keep.end(), [](const BookItem& x, const BookItem& y) { return x.day < y.day; });
        w.items = keep;
    }
    w.cashEnd = b->ledger.cash();
    w.cashStart = w.cashEnd - flow;
    w.salesTax = tax;
    w.taxableSales = data.economy.salesTax > 0 ? toCents(toDollars(tax) / data.economy.salesTax) : 0;
    r.message = "This week's worksheet is open: " + std::to_string(w.items.size()) + " bank lines to sort.";
    return r;
}

CommandResult World::sortBookItem(Id id, int item, int category) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned || !b->books.open) return CommandResult::fail("Open the worksheet first.");
    if (item < 0 || item >= static_cast<int>(b->books.items.size())) return CommandResult::fail("Unknown line.");
    if (category < 0 || category >= kBookCategoryCount) return CommandResult::fail("Unknown category.");
    b->books.items[static_cast<size_t>(item)].chosen = category;
    CommandResult r;
    r.ok = true;
    return r;
}

CommandResult World::fileBooks(Id id, Money salesTax, Money cashEnd) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned || !b->books.open) return CommandResult::fail("Open the worksheet first.");
    BookWorksheet& w = b->books;
    int wrong = 0;
    for (const BookItem& it : w.items) wrong += it.chosen == it.answer ? 0 : 1;
    const bool taxOk = std::llabs(salesTax - w.salesTax) <= 100;   // within a dollar
    const bool cashOk = std::llabs(cashEnd - w.cashEnd) <= 100;
    const int errors = wrong + (taxOk ? 0 : 1) + (cashOk ? 0 : 1);
    w.open = false;
    w.lastErrors = errors;
    b->booksDone = true;
    CommandResult r;
    r.ok = true;
    if (errors == 0) {
        ++b->cleanBooksWeeks;
        for (double& t : player.bankTrust) t += 1.0;
        r.message = "Clean books, filed on time. Banks notice tidy records (trust +1 with each).";
        if (b->cleanBooksWeeks % 4 == 0) {
            player.creditScore = std::min(850, player.creditScore + 2);
            r.message += " Four clean weeks in a row: credit score +2.";
        }
        return r;
    }
    b->cleanBooksWeeks = 0;
    Money fee = toCents(25.0 * wrong);
    std::string why = std::to_string(wrong) + " line" + (wrong == 1 ? "" : "s") + " in the wrong category";
    if (!taxOk) {
        // Under-reported tax: pay the gap plus 10%. Over-reported: the extra is simply lost.
        const Money gap = std::max<Money>(0, w.salesTax - salesTax);
        fee += gap / 10 + toCents(50);
        why += ", sales tax reported as " + formatMoney(salesTax) + " (should be " + formatMoney(w.salesTax) + ")";
        if (salesTax > w.salesTax) fee += salesTax - w.salesTax;
    }
    if (!cashOk) {
        why += ", cash did not reconcile (bank says " + formatMoney(w.cashEnd) + ")";
        fee += toCents(35);
    }
    if (fee > 0) payFromBusiness(*b, fee, Account::Fees, "Bookkeeping corrections and tax penalties");
    if (errors >= 3) {
        addInbox("note", b->name + ": notice from the tax office",
                 "Your filing had errors: " + why + ". Corrections and penalties cost " + formatMoney(fee) + ".", {}, 0, day);
    }
    r.message = "Books filed with errors: " + why + ". Cost " + formatMoney(fee) + ".";
    return r;
}

CommandResult World::buyBusiness(Id id) {
    Business* b = findBusiness(id);
    if (!b || b->playerOwned || b->askingPrice <= 0 || b->state != BizState::Open) return CommandResult::fail("That business is not for sale.");
    if (player.ledger.cash() < b->askingPrice) {
        return CommandResult::fail("The asking price is " + formatMoneyShort(b->askingPrice) + ". You have " + formatMoneyShort(player.ledger.cash()) +
                                   " in personal cash. Apply for a personal loan first.");
    }
    CommandResult r;
    if (!spendTime("buy_business", false, r)) return r;
    const Money price = b->askingPrice;
    player.ledger.post(day, "Bought " + b->name, {{Account::Investments, price}, {Account::Cash, -price}});
    b->playerOwned = true;
    b->askingPrice = 0;
    player.firstBusinessUsed = true;
    addNews("Deals", b->name + " has been sold to a new owner.");
    if (playerBusinesses().size() >= 2) unlock("second_business");
    r.message = "You now own " + b->name + ", with its staff, stock, lease and debts.";
    return r;
}

CommandResult World::answerInbox(Id itemId, int option) {
    for (InboxItem& item : inbox) {
        if (item.id != itemId) continue;
        if (item.resolved) return CommandResult::fail("Already answered.");
        if (option < 0 || option >= static_cast<int>(item.options.size())) return CommandResult::fail("Unknown option.");
        CommandResult r;
        if (!spendTime("answer_inbox", false, r)) return r;
        item.choice = option;
        applyInboxChoice(item);
        r.message = "Done: " + item.options[static_cast<size_t>(option)] + ".";
        return r;
    }
    return CommandResult::fail("Unknown inbox item.");
}

void World::applyInboxChoice(InboxItem& item) {
    if (item.resolved) return;
    const int choice = item.choice >= 0 ? item.choice : item.defaultOption;
    item.choice = choice;
    item.resolved = true;
    if (item.kind == "poach") {
        Employee* e = findEmployee(item.refA);
        Business* rival = findBusiness(item.refB);
        if (!e || !rival) return;
        Business* current = findBusiness(e->employer);
        if (choice == 0) {
            e->wage = item.value;
            e->terms.wage = e->wage;
            e->loyalty = std::min(1.0, e->loyalty + 0.1);
            e->morale = std::min(1.0, e->morale + 0.1);
        } else if (current) {
            current->staff.erase(std::remove(current->staff.begin(), current->staff.end(), e->id), current->staff.end());
            e->employer = rival->id;
            e->wage = item.value;
            e->terms.wage = e->wage;
            e->loyalty = 0.25;
            rival->staff.push_back(e->id);
            scheduleStaff(*rival);
            addNews("People", e->name + " moved from " + current->name + " to " + rival->name + ".");
        }
    } else if (item.kind == "raise") {
        Employee* e = findEmployee(item.refA);
        if (!e) return;
        if (choice == 0) {
            e->wage = item.value;
            e->morale = std::min(1.0, e->morale + 0.15);
            e->loyalty = std::min(1.0, e->loyalty + 0.05);
        } else if (choice == 1 && item.options.size() > 2) {
            e->wage = std::round((e->wage + item.value) * 0.5 * 4.0) / 4.0;
            e->morale = std::min(1.0, e->morale + 0.04);
        } else {
            e->morale = std::max(0.0, e->morale - 0.2);
        }
        e->terms.wage = e->wage;
    } else if (item.kind == "promotion") {
        Employee* e = findEmployee(item.refA);
        if (!e) return;
        if (choice == 0) {
            const int rank = static_cast<int>(item.value);
            bool managerTaken = false;
            if (rank == 2) {
                const Business* b = findBusiness(e->employer);
                if (b) {
                    for (Id pid : b->staff) managerTaken = managerTaken || (pid != e->id && people[static_cast<size_t>(pid)].rank == 2);
                }
            }
            if (!managerTaken) {
                e->wage = std::round(e->wage * (rank == 2 ? 1.2 : 1.1) * 4.0) / 4.0;
                e->expectedWage = std::max(e->expectedWage, e->wage);
                e->terms.wage = e->wage;
                e->rank = static_cast<std::int8_t>(rank);
                e->morale = std::min(1.0, e->morale + 0.18);
                e->loyalty = std::min(1.0, e->loyalty + 0.08);
            }
        } else {
            e->morale = std::max(0.0, e->morale - 0.1);
        }
    } else if (item.kind == "benefit") {
        Employee* e = findEmployee(item.refA);
        if (!e) return;
        if (choice == 0) {
            switch (static_cast<int>(item.refB)) {
            case WantRetirement: e->terms.retirementMatch = std::max(e->terms.retirementMatch, 0.04); break;
            case WantInsurance: e->terms.healthInsurance = true; break;
            case WantBonus: e->terms.bonusPct = std::max(e->terms.bonusPct, 0.06); break;
            case WantProfitShare: e->terms.profitShare = std::max(e->terms.profitShare, 0.03); break;
            case WantOvertime: e->terms.overtimeMult = std::max(e->terms.overtimeMult, 2.0); break;
            case WantTimeOff: e->terms.paidDaysOff = std::max(e->terms.paidDaysOff, 15); break;
            case WantSchedule: e->terms.fixedSchedule = true; break;
            default: break;
            }
            e->morale = std::min(1.0, e->morale + 0.12);
            e->loyalty = std::min(1.0, e->loyalty + 0.05);
        } else {
            e->morale = std::max(0.0, e->morale - 0.15);
        }
    } else if (item.kind == "union_drive") {
        Business* b = findBusiness(item.refA);
        if (!b) return;
        Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), static_cast<std::uint64_t>(item.id) * 31u));
        bool formed = choice == 0;
        if (choice == 1) {
            payFromBusiness(*b, toCents(2500.0), Account::OtherExpense, "Labour consultant");
            formed = rng.chance(0.5);
            for (Id pid : b->staff) people[static_cast<size_t>(pid)].morale = std::max(0.0, people[static_cast<size_t>(pid)].morale - 0.1);
        }
        if (formed) {
            b->unionized = true;
            JobTerms u;
            double avg = 0;
            for (Id pid : b->staff) avg += people[static_cast<size_t>(pid)].wage;
            avg /= static_cast<double>(std::max<size_t>(1, b->staff.size()));
            u.wage = std::round(avg * 1.03 * 4.0) / 4.0;
            u.retirementMatch = 0.03;
            u.healthInsurance = true;
            u.paidDaysOff = 10;
            u.overtimeMult = 1.5;
            b->unionTerms = u;
            b->unionRenewal = day + 365;
            for (Id pid : b->staff) {
                Employee& e = people[static_cast<size_t>(pid)];
                e.wage = std::max(e.wage, u.wage);
                e.terms.wage = e.wage;
                e.terms.retirementMatch = std::max(e.terms.retirementMatch, u.retirementMatch);
                e.terms.healthInsurance = true;
                e.terms.paidDaysOff = std::max(e.terms.paidDaysOff, u.paidDaysOff);
                e.morale = std::min(1.0, e.morale + (choice == 0 ? 0.12 : 0.03));
            }
            addNews("People", "Staff at " + b->name + " formed a union.");
        } else {
            addInbox("note", "The union vote failed at " + b->name, "The drive fell short this time. Morale took a hit during the campaign.", {}, 0, day);
        }
    } else if (item.kind == "union_contract") {
        Business* b = findBusiness(item.refA);
        if (!b) return;
        Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), static_cast<std::uint64_t>(item.id) * 37u));
        double floor = item.value;
        bool strike = false;
        if (choice == 1) {
            floor = std::round((b->unionTerms.wage + item.value) * 0.5 * 4.0) / 4.0;
            strike = rng.chance(0.4);
        } else if (choice == 2) {
            floor = b->unionTerms.wage;
            strike = true;
        }
        if (strike) {
            const int days = choice == 2 ? 7 : 3;
            b->strikeUntil = day + days;
            addNews("People", "Staff at " + b->name + " are on strike for " + std::to_string(days) + " days.");
            if (choice == 2) floor = item.value; // the strike ends on the union's terms
        }
        b->unionTerms.wage = floor;
        if (choice == 0 || strike) b->unionTerms.paidDaysOff += 2;
        for (Id pid : b->staff) {
            Employee& e = people[static_cast<size_t>(pid)];
            e.wage = std::max(e.wage, floor);
            e.terms.wage = e.wage;
            e.terms.paidDaysOff = std::max(e.terms.paidDaysOff, b->unionTerms.paidDaysOff);
            e.morale = clampValue(e.morale + (strike ? -0.05 : 0.08), 0.0, 1.0);
        }
    } else if (item.kind == "exclusive") {
        Business* b = findBusiness(item.refA);
        if (!b) return;
        if (choice == 0) {
            b->supplier = static_cast<int>(item.refB);
            b->exclusive = true;
        }
    }
}

} // namespace gp

namespace gp {

namespace {
const KitTierDef* kitAt(const BusinessTypeDef& t, int tier) {
    for (const KitTierDef& k : t.kits) if (k.tier == tier) return &k;
    return nullptr;
}
} // namespace

double World::kitQuality(const Business& b) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    if (b.gear.empty() || t.gear.size() != b.gear.size()) {
        const KitTierDef* k = kitAt(t, b.kitTier);
        return k ? k->quality : 0.5;
    }
    double q = 0;
    for (size_t i = 0; i < t.gear.size(); ++i) {
        const KitTierDef* k = kitAt(t, b.gear[i]);
        q += t.gear[i].share * (k ? k->quality : 0.1); // a missing item drags the whole place down
    }
    return q;
}

int World::kitPoints(const Business& b) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    if (b.stations > 0 && !b.gear.empty()) return b.stations;
    const KitTierDef* k = kitAt(t, b.kitTier);
    return k ? k->points : 1;
}

Money World::gearCost(int type, const std::vector<int>& gear, int stations) const {
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    double total = 0;
    for (size_t i = 0; i < t.gear.size() && i < gear.size(); ++i) {
        const KitTierDef* k = kitAt(t, gear[i]);
        if (!k) continue;
        if (t.gear[i].station) total += t.gear[i].share * k->cost / std::max(1, k->points) * std::max(1, stations);
        else total += t.gear[i].share * k->cost;
    }
    return toCents(std::round(total / 100.0) * 100.0);
}

namespace {
void ensureGear(const World& w, Business& b) {
    const BusinessTypeDef& t = w.data.types[static_cast<size_t>(b.type)];
    if (b.gear.size() != t.gear.size()) b.gear.assign(t.gear.size(), b.kitTier);
    if (b.stations <= 0) {
        for (const KitTierDef& k : t.kits) if (k.tier == b.kitTier) b.stations = k.points;
    }
}
} // namespace

CommandResult World::setKitTier(Id id, int tier) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Planning) return CommandResult::fail("The equipment is already ordered. Upgrades are on the Growth screen.");
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b->type)];
    const KitTierDef* k = kitAt(t, tier);
    if (!k) return CommandResult::fail("Unknown grade.");
    b->kitTier = tier;
    b->gear.assign(t.gear.size(), tier);
    b->stations = k->points;
    CommandResult r;
    r.ok = true;
    r.message = "Every item set to " + k->name + ".";
    return r;
}

CommandResult World::setGear(Id id, int item, int grade) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Planning) return CommandResult::fail("The equipment is already ordered.");
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b->type)];
    if (item < 0 || item >= static_cast<int>(t.gear.size())) return CommandResult::fail("Unknown item.");
    if (grade < 0 || grade > 3 || (grade > 0 && !kitAt(t, grade))) return CommandResult::fail("Unknown grade.");
    if (grade == 0 && t.gear[static_cast<size_t>(item)].station) return CommandResult::fail("You need at least the basic version of this one.");
    ensureGear(*this, *b);
    b->gear[static_cast<size_t>(item)] = grade;
    // The look follows the average grade.
    double sum = 0;
    for (const int g : b->gear) sum += g;
    b->kitTier = std::max(1, static_cast<int>(std::lround(sum / static_cast<double>(b->gear.size()))));
    CommandResult r;
    r.ok = true;
    r.message = t.gear[static_cast<size_t>(item)].name + (grade == 0 ? ": skipped." : ": " + kitAt(t, grade)->name + ".");
    return r;
}

CommandResult World::setStations(Id id, int count) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Planning) return CommandResult::fail("The equipment is already ordered.");
    const Space& s = spaces[static_cast<size_t>(b->space)];
    const int maxFit = std::max(2, static_cast<int>(s.sqft / 150.0));
    if (count < 1) return CommandResult::fail("You need at least one.");
    if (count > maxFit) return CommandResult::fail("This space fits about " + std::to_string(maxFit) + " at most.");
    ensureGear(*this, *b);
    b->stations = count;
    CommandResult r;
    r.ok = true;
    r.message = std::to_string(count) + " stations.";
    return r;
}

} // namespace gp

namespace gp {
bool World::supplies(int supplier, int type, int product) const {
    if (supplier < 0 || supplier >= static_cast<int>(data.suppliers.size())) return false;
    const SupplierDef& s = data.suppliers[static_cast<size_t>(supplier)];
    const BusinessTypeDef& t = data.types[static_cast<size_t>(type)];
    if (s.typeId != t.id || product < 0 || product >= static_cast<int>(t.products.size())) return false;
    return s.carries(t.products[static_cast<size_t>(product)].id);
}

std::vector<int> World::suppliersFor(int type, int product) const {
    std::vector<int> out;
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < data.suppliers.size(); ++i) {
            if ((pass == 0) != data.suppliers[i].generalist()) continue;
            if (supplies(static_cast<int>(i), type, product)) out.push_back(static_cast<int>(i));
        }
    }
    return out;
}
} // namespace gp
