// Big purchases: vehicles and major equipment. Bought new or used, for cash, on a loan or on a
// lease; they add crews or customers, cost fuel, insurance and upkeep, wear out and break down.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {
Money loanPayment(double principal, double annualRate, int months) {
    const double r = annualRate / 12.0;
    if (months <= 0) return toCents(principal);
    if (r <= 0) return toCents(principal / months);
    return toCents(principal * r / (1.0 - std::pow(1.0 + r, -months)));
}

bool inService(const AssetState& a, Day today) { return a.outUntil < today; }
} // namespace

std::vector<int> World::assetsFor(int type) const {
    std::vector<int> out;
    const std::string& id = data.types[static_cast<size_t>(type)].id;
    for (size_t i = 0; i < data.assets.size(); ++i) {
        if (data.assets[i].addsCapacityFor(id) || data.assets[i].boostsDemandFor(id)) out.push_back(static_cast<int>(i));
    }
    return out;
}

AssetQuote World::quoteAsset(Id id, int asset, bool used, AssetPay pay) const {
    AssetQuote q;
    const Business* b = findBusiness(id);
    if (!b || asset < 0 || asset >= static_cast<int>(data.assets.size())) {
        q.allowed = false;
        q.why = "Unknown purchase.";
        return q;
    }
    const AssetDef& def = data.assets[static_cast<size_t>(asset)];
    q.price = used ? def.usedPrice : def.newPrice;
    const double wear = used ? 1.3 : 1.0;
    q.runningMonthly = def.runPerDay * 26.0 + def.insuranceMonth + def.maintYear / 12.0 * wear;
    switch (pay) {
        case AssetPay::Cash:
            q.down = q.price;
            q.totalCost = q.price;
            break;
        case AssetPay::Loan: {
            q.down = q.price * (used ? 0.15 : 0.10);
            q.financed = q.price - q.down;
            q.months = used ? 48 : 60;
            q.rate = macro.primeRate + (used ? 0.035 : 0.02) + (player.creditScore < 680 ? 0.02 : 0.0);
            q.payment = toDollars(loanPayment(q.financed, q.rate, q.months));
            q.totalCost = q.down + q.payment * q.months;
            if (player.creditScore < 600) {
                q.allowed = false;
                q.why = "Lenders want a credit score of at least 600.";
            }
            break;
        }
        case AssetPay::Lease:
            if (used) {
                q.allowed = false;
                q.why = "Only new units can be leased.";
            }
            q.months = 36;
            q.payment = q.price * 0.0215;
            q.down = q.payment;
            q.totalCost = q.payment * q.months;
            if (player.creditScore < 620) {
                q.allowed = false;
                q.why = "Leasing companies want a credit score of at least 620.";
            }
            break;
    }
    if (q.allowed && b->ledger.cash() + creditAvailable(b->creditLine) + creditAvailable(b->creditCard) < toCents(q.down)) {
        q.allowed = false;
        q.why = "Not enough cash or credit in the business for the " + formatMoney(toCents(q.down)) + " due now.";
    }
    return q;
}

CommandResult World::buyAsset(Id id, int asset, bool used, AssetPay pay, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->state != BizState::Open && b->state != BizState::Setup) return CommandResult::fail("The business is not running.");
    const std::vector<int> fits = assetsFor(b->type);
    if (std::find(fits.begin(), fits.end(), asset) == fits.end()) return CommandResult::fail("That would not help this kind of business.");
    const AssetQuote q = quoteAsset(id, asset, used, pay);
    if (!q.allowed) return CommandResult::fail(q.why);
    if (budgetBlocks(*b, BudgetUpkeep, toCents(q.down)))
        return CommandResult::fail("Over the repairs and equipment budget: " + formatMoney(budgetRoom(*b, BudgetUpkeep)) + " left this month.");
    CommandResult r;
    if (!spendTime("buy_asset", viaAssistant, r)) return r;
    const AssetDef& def = data.assets[static_cast<size_t>(asset)];
    AssetState a;
    a.def = asset;
    a.used = used;
    a.bought = day;
    // A used unit has already done some miles.
    a.condition = used ? 0.6 : 1.0;
    char buf[200];
    if (pay == AssetPay::Lease) {
        a.leased = true;
        a.leasePayment = toCents(q.payment);
        a.leaseEnd = day + q.months * 30;
        payFromBusiness(*b, a.leasePayment, Account::OtherExpense, "Lease: " + def.name, BudgetUpkeep);
        std::snprintf(buf, sizeof buf, " leased for %d months at %s a month.", q.months, formatMoney(a.leasePayment).c_str());
    } else {
        a.cost = toCents(q.price);
        if (pay == AssetPay::Loan) {
            payFromBusiness(*b, toCents(q.down), Account::Equipment, "Down payment: " + def.name, BudgetUpkeep);
            const Money financed = toCents(q.financed);
            b->ledger.post(day, "Financed: " + def.name, {{Account::Equipment, financed}, {Account::LoansPayable, -financed}});
            Loan l;
            l.id = static_cast<Id>(loans.size());
            l.bank = 0;
            l.borrowerBusiness = id;
            l.guaranteed = true;
            l.rate = q.rate;
            l.balance = financed;
            l.original = financed;
            l.termMonths = q.months;
            l.payment = toCents(q.payment);
            l.nextDue = day + 30;
            l.purpose = (def.kind == "vehicle" ? "Vehicle loan: " : "Equipment loan: ") + def.name;
            loans.push_back(l);
            a.loan = l.id;
            std::snprintf(buf, sizeof buf, " bought: %s down, then %d payments of %s at %.2f%%.", formatMoney(toCents(q.down)).c_str(), q.months,
                          formatMoney(l.payment).c_str(), q.rate * 100.0);
        } else {
            payFromBusiness(*b, a.cost, Account::Equipment, "Bought: " + def.name, BudgetUpkeep);
            std::snprintf(buf, sizeof buf, " bought for %s cash.", formatMoney(a.cost).c_str());
        }
    }
    b->assets.push_back(a);
    r.message = std::string(used ? "Used " : "New ") + def.name + buf;
    return r;
}

Money World::assetResale(const Business& b, const AssetState& a) const {
    (void)b;
    if (a.leased) return 0;
    const double book = toDollars(a.cost - a.depreciated);
    // Buyers pay less for a tired unit.
    return toCents(std::max(toDollars(a.cost) * 0.08, book * (0.75 + 0.25 * a.condition)));
}

Money World::assetServiceCost(const Business& b, const AssetState& a) const {
    (void)b;
    const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
    const double gain = std::min(1.0, a.condition + 0.3) - a.condition;
    return toCents(def.newPrice * 0.18 * gain + 150.0);
}

CommandResult World::sellAsset(Id id, int slot) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (slot < 0 || slot >= static_cast<int>(b->assets.size())) return CommandResult::fail("Unknown item.");
    const AssetState a = b->assets[static_cast<size_t>(slot)];
    const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
    CommandResult r;
    r.ok = true;
    if (a.leased) {
        // Ending a lease early costs three payments.
        const Money fee = a.leasePayment * 3;
        payFromBusiness(*b, fee, Account::OtherExpense, "Early lease return: " + def.name, BudgetUpkeep);
        b->assets.erase(b->assets.begin() + slot);
        r.message = def.name + " returned to the leasing company early, for a fee of " + formatMoney(fee) + ".";
        return r;
    }
    const Money price = assetResale(*b, a);
    const Money loss = a.cost - a.depreciated - price; // negative = a gain
    b->ledger.post(day, "Sold: " + def.name,
                   {{Account::Cash, price}, {Account::AccumulatedDepreciation, a.depreciated}, {Account::Equipment, -a.cost}, {Account::OtherExpense, loss}});
    std::string extra;
    if (a.loan != kNoId) {
        Loan& l = loans[static_cast<size_t>(a.loan)];
        if (!l.closed && l.balance > 0) {
            if (b->ledger.cash() < l.balance) drawCredit(*b, l.balance - b->ledger.cash());
            const Money pay = std::min(l.balance, std::max<Money>(0, b->ledger.cash()));
            b->ledger.post(day, "Loan paid off: " + def.name, {{Account::LoansPayable, pay}, {Account::Cash, -pay}});
            l.balance -= pay;
            if (l.balance <= 0) l.closed = true;
            extra = " The loan balance of " + formatMoney(pay) + " was paid off from the sale.";
        }
    }
    b->assets.erase(b->assets.begin() + slot);
    r.message = def.name + " sold for " + formatMoney(price) + "." + extra;
    return r;
}

CommandResult World::serviceAsset(Id id, int slot) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (slot < 0 || slot >= static_cast<int>(b->assets.size())) return CommandResult::fail("Unknown item.");
    AssetState& a = b->assets[static_cast<size_t>(slot)];
    const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
    if (a.condition > 0.9 && inService(a, day)) return CommandResult::fail(def.name + " is in good shape.");
    const Money cost = assetServiceCost(*b, a);
    if (budgetBlocks(*b, BudgetUpkeep, cost))
        return CommandResult::fail("Over the repairs and equipment budget: " + formatMoney(budgetRoom(*b, BudgetUpkeep)) + " left this month.");
    CommandResult r;
    if (!spendTime("service_asset", false, r)) return r;
    payFromBusiness(*b, cost, Account::OtherExpense, "Service: " + def.name, BudgetUpkeep);
    a.condition = std::min(1.0, a.condition + 0.3);
    a.outUntil = std::min(a.outUntil, day);
    r.message = def.name + " serviced for " + formatMoney(cost) + ".";
    return r;
}

int World::assetCapacity(const Business& b) const {
    int points = 0;
    const std::string& type = data.types[static_cast<size_t>(b.type)].id;
    for (const AssetState& a : b.assets) {
        const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
        if (inService(a, day) && def.addsCapacityFor(type)) points += def.capacity;
    }
    return points;
}

double World::assetDemandBoost(const Business& b) const {
    double boost = 0;
    const std::string& type = data.types[static_cast<size_t>(b.type)].id;
    for (const AssetState& a : b.assets) {
        const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
        if (inService(a, day) && def.boostsDemandFor(type)) boost += def.demandBoost * std::min(1.0, 0.5 + a.condition);
    }
    return std::min(boost, 0.15);
}

void World::settleAssets(Business& b, Rng& rng) {
    if (b.assets.empty()) return;
    const bool open = b.state == BizState::Open;
    const bool firstOfMonth = dayOfMonthOf(day) == 1;
    Money run = 0, upkeep = 0, insurance = 0, depreciation = 0;
    std::vector<AssetState> keep;
    for (AssetState a : b.assets) {
        const AssetDef& def = data.assets[static_cast<size_t>(a.def)];
        if (a.leased && day >= a.leaseEnd) {
            addInbox("note", b.name + ": lease ended", "The " + def.name + " went back to the leasing company. Buy or lease another to keep the capacity.", {}, 0, day);
            continue;
        }
        const double wear = a.used ? 1.4 : 1.0;
        if (open && inService(a, day)) run += toCents(def.runPerDay);
        upkeep += toCents(def.maintYear / 365.0 * (a.used ? 1.3 : 1.0));
        a.condition = std::max(0.0, a.condition - wear / (def.lifeYears * 365.0));
        if (firstOfMonth) {
            insurance += toCents(def.insuranceMonth);
            if (a.leased) {
                payFromBusiness(b, a.leasePayment, Account::OtherExpense, "Lease: " + def.name, BudgetUpkeep);
            } else {
                const Money dep = std::min(a.cost - a.depreciated, a.cost / (def.lifeYears * 12));
                a.depreciated += dep;
                depreciation += dep;
            }
        }
        // Breakdowns: rare on a fresh unit, common on a tired one.
        if (open && inService(a, day) && rng.chance((0.0015 + 0.02 * (1.0 - a.condition) * (1.0 - a.condition)) * (a.used ? 1.5 : 1.0))) {
            const int days = rng.rangeInt(1, 4);
            a.outUntil = day + days;
            a.condition = std::max(0.0, a.condition - 0.02);
            ++a.breakdowns;
            const Money repair = toCents(def.newPrice * rng.range(0.005, 0.02) + 120.0);
            payFromBusiness(b, repair, Account::OtherExpense, "Breakdown repair: " + def.name, BudgetUpkeep);
            addInbox("note", b.name + ": " + def.name + " broke down",
                     "Out of service for " + std::to_string(days) + (days == 1 ? " day" : " days") + ", repair " + formatMoney(repair) +
                         ". Older and used units break down more; a service lowers the odds.",
                     {}, 0, day);
        }
        keep.push_back(a);
    }
    b.assets = keep;
    if (run > 0) payFromBusiness(b, run, Account::OtherExpense, "Fuel and power", BudgetOverhead);
    if (upkeep > 0) payFromBusiness(b, upkeep, Account::OtherExpense, "Fleet and equipment upkeep", BudgetUpkeep);
    if (insurance > 0) payFromBusiness(b, insurance, Account::Insurance, "Fleet and equipment insurance");
    if (depreciation > 0) b.ledger.post(day, "Depreciation: vehicles and equipment", {{Account::Depreciation, depreciation}, {Account::AccumulatedDepreciation, -depreciation}});
}

} // namespace gp
