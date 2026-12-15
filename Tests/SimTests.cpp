// Headless tests for the Grand Plan simulation core. No framework: each test is a function,
// CHECK records failures, and main returns non-zero if anything failed.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace gp;

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++g_checks;                                                                 \
        if (!(cond)) {                                                              \
            ++g_failures;                                                           \
            std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                           \
    } while (0)

const GameData& gameData() {
    static GameData data;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        if (!data.loadFromDirectory(GP_DATA_DIR, error)) {
            std::printf("Cannot load data: %s\n", error.c_str());
            std::exit(2);
        }
        loaded = true;
    }
    return data;
}

const Day kStart = makeDay(2026, 12, 14); // a Monday

World newWorld(std::uint64_t seed = 7) {
    World w;
    std::string error;
    if (!w.create(gameData(), seed, kStart, error)) {
        std::printf("Cannot create world: %s\n", error.c_str());
        std::exit(2);
    }
    return w;
}

Id firstVacant(const World& w, int type) {
    const std::vector<Id> free = w.vacantSpacesFor(type);
    return free.empty() ? kNoId : free.front();
}

// Applies for every permit a launched business still needs.
void applyPermits(World& w, Id business) {
    const int before = w.player.minutesLeft;
    for (int slot = 0; slot < static_cast<int>(w.businesses[static_cast<size_t>(business)].permits.size()); ++slot) w.renewPermit(business, slot, false);
    w.player.minutesLeft = before;
}

// Gives a planned player business enough cash to launch without going through a bank.
void fund(World& w, Id business, Money amount) {
    Business& b = w.businesses[static_cast<size_t>(business)];
    b.ledger.post(w.today(), "Test funding", {{Account::Cash, amount}, {Account::OwnerEquity, -amount}});
}

bool allBooksBalance(const World& w) {
    if (w.player.ledger.trialBalance() != 0) return false;
    for (const Business& b : w.businesses) {
        if (b.ledger.trialBalance() != 0) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------

void testCalendar() {
    CHECK(weekdayOf(makeDay(2026, 12, 14)) == 0); // Monday
    CHECK(weekdayOf(makeDay(1970, 1, 1)) == 3);   // Thursday
    int y, m, d;
    splitDay(makeDay(2028, 2, 29), y, m, d);
    CHECK(y == 2028 && m == 2 && d == 29);
    CHECK(isLastDayOfMonth(makeDay(2027, 2, 28)));
    CHECK(isQuarterEnd(makeDay(2027, 3, 31)));
    CHECK(!isQuarterEnd(makeDay(2027, 4, 30)));
    Day parsed = 0;
    CHECK(parseIsoDay("2026-12-14", parsed) && parsed == kStart);
    CHECK(formatMoney(123456789) == "$1,234,567.89");
    CHECK(formatMoney(-5) == "-$0.05");
}

void testLedger() {
    Ledger l;
    CHECK(l.post(kStart, "ok", {{Account::Cash, 1000}, {Account::OwnerEquity, -1000}}));
    CHECK(!l.post(kStart, "unbalanced", {{Account::Cash, 1000}, {Account::Revenue, -999}}));
    CHECK(l.cash() == 1000);
    CHECK(l.post(kStart, "sale", {{Account::Cash, 500}, {Account::Revenue, -500}}));
    CHECK(l.balance(Account::Revenue) == 500);
    CHECK(l.lifetimeProfit() == 500);
    CHECK(l.trialBalance() == 0);
}

void testWorldCreation() {
    World w = newWorld();
    size_t expected = 0;
    for (const BusinessTypeDef& t : w.data.types) expected += static_cast<size_t>(t.aiCount);
    CHECK(w.businesses.size() >= expected);  // the warm-up can add new entrants
    CHECK(w.data.types.size() >= 10);
    CHECK(w.agents.size() == static_cast<size_t>(gameData().economy.agentCount));
    CHECK(w.minutesLeft() == 960);
    CHECK(w.personalCash() == 0);
    CHECK(w.creditAvailable(w.player.creditLine) == toCents(75000));
    bool everyoneStaffed = true;
    bool everyoneHoused = true;
    for (const Business& b : w.businesses) {
        if (b.state != BizState::Open) continue;  // the warm-up can close a few
        everyoneStaffed = everyoneStaffed && b.staff.size() >= 2;
        everyoneHoused = everyoneHoused && b.space != kNoId && w.spaces[static_cast<size_t>(b.space)].tenant == b.id;
    }
    CHECK(everyoneStaffed);
    CHECK(everyoneHoused);
    CHECK(allBooksBalance(w));
    CHECK(!w.vacantSpaces("retail").empty());
    CHECK(!w.vacantSpaces("restaurant").empty());
}

void testCalibrationGivesTypicalRevenue() {
    // Over four weeks the average AI business should land near the typical revenue from the
    // economy tables, adjusted for the season (winter).
    World w = newWorld(11);
    for (int i = 0; i < 28; ++i) w.runMidnight();
    for (size_t t = 0; t < w.data.types.size(); ++t) {
        double revenue = 0;
        int days = 0;
        for (const Business& b : w.businesses) {
            if (b.type != static_cast<int>(t)) continue;
            for (const DayStats& st : b.history) {
                revenue += toDollars(st.revenue);
                ++days;
            }
        }
        const BusinessTypeDef& type = w.data.types[t];
        const double season = (w.data.seasonMult(type.seasonCurve, 12) + w.data.seasonMult(type.seasonCurve, 1)) / 2.0;
        const double expected = type.typicalRevenue / 365.0 * season;
        const double actual = days > 0 ? revenue / days : 0;
        std::printf("    %s: $%.0f a day (expected about $%.0f)\n", type.id.c_str(), actual, expected);
        bool lumpy = false;
        for (const ProductDef& p : type.products) lumpy = lumpy || p.billing == 2;
        // Deal businesses ramp up as their first deals close weeks later.
        CHECK(lumpy ? (actual > expected * 0.3 && actual < expected * 1.8) : (actual > expected * 0.6 && actual < expected * 1.4));
    }
}

void testDeterminism() {
    World a = newWorld(99);
    World b = newWorld(99);
    for (int i = 0; i < 20; ++i) {
        a.runMidnight();
        b.runMidnight();
    }
    CHECK(a.saveToBytes() == b.saveToBytes());
    World c = newWorld(100);
    for (int i = 0; i < 20; ++i) c.runMidnight();
    CHECK(a.saveToBytes() != c.saveToBytes());
}

void testSaveLoadRoundTrip() {
    World a = newWorld(5);
    const int salon = a.data.typeIndex("salon");
    CommandResult r = a.startBusiness(salon, firstVacant(a, salon), 2, "Test Salon");
    if (!r.ok) std::printf("    %s\n", r.message.c_str());
    CHECK(r.ok);
    for (int i = 0; i < 10; ++i) a.runMidnight();
    const std::vector<std::uint8_t> bytes = a.saveToBytes();
    World b;
    std::string error;
    CHECK(b.loadFromBytes(gameData(), bytes, error));
    CHECK(b.saveToBytes() == bytes);
    for (int i = 0; i < 10; ++i) {
        a.runMidnight();
        b.runMidnight();
    }
    CHECK(a.saveToBytes() == b.saveToBytes());

    std::vector<std::uint8_t> broken = bytes;
    broken.resize(broken.size() / 2);
    World c;
    CHECK(!c.loadFromBytes(gameData(), broken, error));
}

void testActionBudget() {
    World w = newWorld();
    const int cafe = w.data.typeIndex("cafe");
    CommandResult r = w.startBusiness(cafe, firstVacant(w, cafe), 2, "Budget Cafe");
    CHECK(r.ok);
    CHECK(r.minutesSpent == 0); // the first business is free
    CHECK(w.minutesLeft() == 960);
    const Id id = r.createdId;
    r = w.setPrice(id, 0, 3.50);
    CHECK(r.ok && r.minutesSpent == 5);
    CHECK(w.minutesLeft() == 955);
    // Spend the rest of the day on price changes, then the next one must fail.
    while (w.minutesLeft() >= 5) w.setPrice(id, 0, 3.40);
    r = w.setPrice(id, 0, 3.30);
    CHECK(!r.ok);
    CHECK(w.businesses[static_cast<size_t>(id)].products[0].price == 3.40);
    // A second business costs time.
    const int salon = w.data.typeIndex("salon");
    r = w.startBusiness(salon, firstVacant(w, salon), 1, "");
    CHECK(!r.ok);
    w.runMidnight();
    CHECK(w.minutesLeft() == 960); // refilled at midnight, unused minutes lost
    // Assistants are needed to delegate.
    r = w.orderStock(id, 3, 10, true);
    CHECK(!r.ok);
}

void testLaunchStaffAndTrade() {
    World w = newWorld(3);
    const int cafe = w.data.typeIndex("cafe");
    CommandResult r = w.startBusiness(cafe, firstVacant(w, cafe), 2, "My Cafe");
    const Id id = r.createdId;
    CHECK(!w.launchBusiness(id).ok); // no money yet
    const LaunchCost cost = w.launchCost(cafe, w.businesses[static_cast<size_t>(id)].space, 2);
    fund(w, id, cost.total() + toCents(40000));
    r = w.launchBusiness(id);
    applyPermits(w, id);
    CHECK(r.ok);
    CHECK(w.businesses[static_cast<size_t>(id)].state == BizState::Setup);

    // Run until the business opens; nobody is on shift, so it sells nothing.
    for (int i = 0; i < 30 && w.businesses[static_cast<size_t>(id)].state != BizState::Open; ++i) w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(id)].state == BizState::Open);
    w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(id)].history.back().served < 0.01);

    // Work a shift yourself: the business trades and the hours come out of the budget.
    r = w.workShift(id, 7, 15);
    CHECK(r.ok && r.minutesSpent == 480);
    CHECK(w.minutesLeft() == 480);
    w.runMidnight();
    const DayStats& owner = w.businesses[static_cast<size_t>(id)].history.back();
    CHECK(owner.served > 1);
    CHECK(owner.revenue > 0);

    // Post a job, hire everyone who applies, build a schedule.
    CHECK(w.postJob(id).ok);
    w.runMidnight();
    std::vector<Id> applicants = w.businesses[static_cast<size_t>(id)].candidates;
    CHECK(applicants.size() >= 2);
    for (Id pid : applicants) {
        CHECK(w.interview(pid).ok);
        CHECK(w.hire(id, pid, w.people[static_cast<size_t>(pid)].expectedWage).ok);
    }
    CHECK(!w.hire(id, applicants[0], 20).ok); // already hired
    CHECK(w.autoSchedule(id).ok);
    for (int i = 0; i < 7; ++i) w.runMidnight();
    const Business& b = w.businesses[static_cast<size_t>(id)];
    double served = 0;
    for (size_t i = b.history.size() - 7; i < b.history.size(); ++i) served += b.history[i].served;
    std::printf("    a new cafe served %.0f customers in its first staffed week\n", served);
    CHECK(served > 100);
    CHECK(b.ledger.balance(Account::Wages) > 0);
    CHECK(allBooksBalance(w));
}

void testPriceElasticity() {
    // Same world twice; one copy doubles every price at one AI cafe for a week.
    World cheap = newWorld(21);
    World pricey = newWorld(21);
    const int cafe = cheap.data.typeIndex("cafe");
    Id target = kNoId;
    for (const Business& b : cheap.businesses) {
        if (b.type == cafe && b.state == BizState::Open) {
            target = b.id;
            break;
        }
    }
    for (ProductState& p : pricey.businesses[static_cast<size_t>(target)].products) p.price *= 2.0;
    pricey.businesses[static_cast<size_t>(target)].lastAiMove = pricey.today() + 1000; // freeze the AI owner
    cheap.businesses[static_cast<size_t>(target)].lastAiMove = cheap.today() + 1000;
    double servedCheap = 0, servedPricey = 0;
    for (int i = 0; i < 7; ++i) {
        cheap.runMidnight();
        pricey.runMidnight();
        servedCheap += cheap.businesses[static_cast<size_t>(target)].history.back().demand; // demand: queues can cap service
        servedPricey += pricey.businesses[static_cast<size_t>(target)].history.back().demand;
    }
    std::printf("    customers wanting to buy at normal prices %.0f, at double prices %.0f\n", servedCheap, servedPricey);
    CHECK(servedPricey < servedCheap * 0.6);
}

void testStockoutsAreTracked() {
    World w = newWorld(8);
    const int cafe = w.data.typeIndex("cafe");
    Id target = kNoId;
    for (const Business& b : w.businesses) {
        if (b.type == cafe && b.state == BizState::Open) {
            target = b.id;
            break;
        }
    }
    Business& b = w.businesses[static_cast<size_t>(target)];
    for (size_t p = 0; p < b.products.size(); ++p) {
        b.products[p].lots.clear();
        b.products[p].reorderPoint = 0;
        b.products[p].orderUpTo = 0;
        b.products[p].onOrder = 0;
    }
    w.orders.erase(std::remove_if(w.orders.begin(), w.orders.end(), [target](const Order& o) { return o.business == target; }), w.orders.end());
    w.runMidnight();
    const DayStats& st = w.businesses[static_cast<size_t>(target)].history.back();
    CHECK(st.lostStockUnits > 1);
    CHECK(st.lostStockRevenue > 0);
}

void testOrdering() {
    World w = newWorld(21);
    const int store = w.data.typeIndex("store");
    const Id id = w.startBusiness(store, firstVacant(w, store), 2, "Order Store").createdId;
    Business& b = w.businesses[static_cast<size_t>(id)];
    const int snacks = 0;
    // Bulk: a bigger order earns a better unit price; a small one pays the delivery fee.
    const OrderQuote small = w.quoteOrder(id, snacks, 10);
    const OrderQuote big = w.quoteOrder(id, snacks, 3000);
    CHECK(small.deliveryFee > 0);
    CHECK(big.deliveryFee == 0);
    CHECK(big.unitCost < small.unitCost);
    // Another supplier for one product.
    int other = -1;
    for (const int s : w.suppliersFor(b.type, snacks)) {
        if (s != b.supplier) other = s;
    }
    CHECK(other >= 0);
    CHECK(!w.data.suppliers[static_cast<size_t>(other)].generalist());  // a per-product specialist
    for (size_t s = 0; s < w.data.suppliers.size(); ++s) {
        if (!w.supplies(static_cast<int>(s), b.type, snacks) && w.data.suppliers[s].typeId == "store") {
            CHECK(!w.setProductSupplier(id, snacks, static_cast<int>(s)).ok);  // it does not carry snacks
            break;
        }
    }
    CHECK(w.setProductSupplier(id, snacks, other).ok);
    CHECK(w.supplierFor(b, snacks) == other);
    // Lines ordered the same day from one supplier share the tier.
    const size_t before = w.orders.size();
    CHECK(w.orderStock(id, snacks, 200).ok);
    CHECK(w.orderStock(id, snacks, 800).ok);
    CHECK(w.orders.size() == before + 2);
    CHECK(std::abs(w.orders[before].unitCost - w.orders[before + 1].unitCost) < 1e-9);
    // Schedule rule: orders go out every N days.
    CHECK(w.setOrderRule(id, 1, 2, 4).ok);
    CHECK(!w.setOrderRule(id, 1, 2, 0).ok);
    // Food expires: a lot past its date is thrown out at midnight (an open store).
    const int dairy = 2;
    Id open = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.type == store && ob.state == BizState::Open && !ob.playerOwned) open = ob.id;
    }
    Business& ob = w.businesses[static_cast<size_t>(open)];
    StockLot lot;
    lot.qty = 5000;
    lot.expires = w.today() + 1;
    lot.unitCost = 2.9;
    ob.products[static_cast<size_t>(dairy)].lots.push_back(lot);
    CHECK(ob.products[static_cast<size_t>(dairy)].expiringWithin(w.today(), 1) >= 50);
    w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(open)].products[static_cast<size_t>(dairy)].spoiledToday > 0);
}

void testBooksByHand() {
    World w = newWorld(23);
    const int cafe = w.data.typeIndex("cafe");
    Id id = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.type == cafe && ob.state == BizState::Open) id = ob.id;
    }
    w.businesses[static_cast<size_t>(id)].playerOwned = true;  // take over a trading cafe
    for (int i = 0; i < 3; ++i) w.runMidnight();
    CHECK(w.setBooksByHand(id, true).ok);
    CHECK(!w.doBooks(id).ok);
    CHECK(w.openBooks(id).ok);
    Business& b = w.businesses[static_cast<size_t>(id)];
    CHECK(b.books.open);
    CHECK(!b.books.items.empty());
    // The owner's own groups: a sub-group under Service.
    const CommandResult g = w.addBookGroup(id, "Espresso drinks", 1);
    CHECK(g.ok);
    for (size_t i = 0; i < b.books.items.size(); ++i) CHECK(w.sortBookItem(id, static_cast<int>(i), static_cast<int>(g.createdId)).ok);
    const double trust = w.player.bankTrust[0];
    const Money fees = b.ledger.balance(Account::Fees);
    CHECK(w.fileBooks(id).ok);
    CHECK(b.booksDone);
    CHECK(w.player.bankTrust[0] > trust);
    CHECK(b.ledger.balance(Account::Fees) == fees);       // sorting "wrong" costs nothing, it just reads wrong
    const std::vector<Money> tot = w.bookTotals(b, 0, w.day);
    CHECK(tot[static_cast<size_t>(g.createdId)] != 0);
    CHECK(tot[0] == tot[static_cast<size_t>(g.createdId)]); // rolls up into Revenue
    // Next week, a firm sorts in detail and bills per line plus a share of sales.
    CHECK(w.setBooksByHand(id, false).ok);
    w.player.minutesLeft = 960;
    CHECK(w.setAccountingService(id, true).ok);
    const size_t groupsBefore = b.bookGroups.size();
    CHECK(w.accountingFirmFee(b) > 0);
    for (int i = 0; i < 7; ++i) w.runMidnight();
    Business& b2 = w.businesses[static_cast<size_t>(id)];
    CHECK(b2.bookGroups.size() > groupsBefore);
}

void testMarketingAndWear() {
    World w = newWorld(25);
    const int nails = w.data.typeIndex("nails");
    const Id id = w.startBusiness(nails, firstVacant(w, nails), 2, "Ad Nails").createdId;
    const Business& b = w.businesses[static_cast<size_t>(id)];
    int social = -1, sports = -1, paper = -1;
    for (size_t c = 0; c < w.data.adChannels.size(); ++c) {
        if (w.data.adChannels[c].id == "social") social = static_cast<int>(c);
        if (w.data.adChannels[c].id == "tv_sports") sports = static_cast<int>(c);
        if (w.data.adChannels[c].id == "newspaper") paper = static_cast<int>(c);
    }
    CHECK(social >= 0 && sports >= 0 && paper >= 0);
    // A nail salon reaching women does better than one reaching men.
    const AdReach women = w.adReach(b, social, 0xFF, 7, 2);
    const AdReach men = w.adReach(b, social, 0xFF, 7, 1);
    CHECK(women.fit > men.fit * 3);
    CHECK(women.concentration > 1.0);
    // Sports TV is mostly men: a poor fit for nails; a newspaper ignores any focus you pick.
    CHECK(w.adReach(b, sports).fit < 0.8);
    CHECK(std::abs(w.adReach(b, paper, 1, 1, 1).fit - w.adReach(b, paper).fit) < 1e-9);
    CHECK(!w.startAdCampaign(id, social, 50, 7, false, 0, 7, 3).ok);
    CHECK(w.startAdCampaign(id, social, 50, 7, false, 0x1F, 3, 2).ok);
    // Signs and accessibility.
    int ramp = -1;
    for (size_t f = 0; f < w.data.fixtures.size(); ++f) if (w.data.fixtures[f].id == "access2") ramp = static_cast<int>(f);
    CHECK(w.fixtureDemandBoost(b) == 0);
    w.businesses[static_cast<size_t>(id)].ledger.post(w.today(), "test cash", {{Account::Cash, toCents(40000)}, {Account::OwnerEquity, -toCents(40000)}});
    CHECK(w.buildFixture(id, ramp).ok);
    CHECK(w.fixtureDemandBoost(w.businesses[static_cast<size_t>(id)]) > 0.04);
    CHECK(!w.buildFixture(id, ramp).ok);
    // Wear lowers quality; a renovation restores it.
    Business& mb = w.businesses[static_cast<size_t>(id)];
    const double fresh = w.storeQuality(mb);
    mb.kitCondition = 0.3;
    CHECK(w.storeQuality(mb) < fresh);
    CHECK(w.renovate(id, true).ok);
    CHECK(w.businesses[static_cast<size_t>(id)].kitCondition == 1.0);
}

void testBudgets() {
    World w = newWorld(31);
    const int cafe = w.data.typeIndex("cafe");
    Id id = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.type == cafe && ob.state == BizState::Open) id = ob.id;
    }
    Business& b = w.businesses[static_cast<size_t>(id)];
    b.playerOwned = true; // take over a trading cafe
    b.ads.clear();
    b.budgetSpent[BudgetMarketing] = 0;
    b.ledger.post(w.today(), "test cash", {{Account::Cash, toCents(40000)}, {Account::OwnerEquity, -toCents(40000)}});
    int social = -1;
    for (size_t c = 0; c < w.data.adChannels.size(); ++c) if (w.data.adChannels[c].id == "social") social = static_cast<int>(c);
    // Spending is tracked by line even with no budget set.
    CHECK(w.setBudget(id, BudgetMarketing, toCents(70)).ok);
    CHECK(w.startAdCampaign(id, social, 60, 5).ok);
    w.runMidnight();
    const Business& after = w.businesses[static_cast<size_t>(id)];
    CHECK(after.budgetSpent[BudgetMarketing] == toCents(60));
    bool warned = false;
    for (const InboxItem& it : w.inbox) if (it.title.find("80% of the Marketing budget") != std::string::npos) warned = true;
    CHECK(warned);
    // Enforced: a second day of ads would break the cap, so it sits out; new campaigns are refused.
    CHECK(w.setBudgetEnforced(id, true).ok);
    CHECK(!w.startAdCampaign(id, social, 60, 5).ok);
    w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(id)].budgetSpent[BudgetMarketing] == toCents(60));
    CHECK(w.businesses[static_cast<size_t>(id)].ads.size() == 1);
    // Suggestion fills every line.
    CHECK(w.suggestBudget(id).ok);
    CHECK(w.businesses[static_cast<size_t>(id)].budget[BudgetMarketing] >= toCents(60));
    CHECK(!w.setBudget(id, 9, 100).ok);
    CHECK(allBooksBalance(w));
}

void testCityEvents() {
    World w = newWorld(33);
    for (int i = 0; i < 40; ++i) w.runMidnight();
    // Warm-up plus 40 days: some events have been announced in the news.
    int cityNews = 0;
    for (const NewsItem& n : w.news) cityNews += (n.category == "City" && !n.social) ? 1 : 0;
    CHECK(cityNews >= 1);
    CHECK(!w.data.events.empty());
    // A snowstorm in progress: hardware sells more, cafes less, everywhere.
    int storm = -1;
    for (size_t e = 0; e < w.data.events.size(); ++e) if (w.data.events[e].id == "snowstorm") storm = static_cast<int>(e);
    CHECK(storm >= 0);
    w.events.clear();
    w.events.push_back(CityEvent{storm, -1, w.today(), w.today(), w.today() + 1});
    CHECK(w.eventCustomerMult(0, w.data.typeIndex("hardware"), w.today()) > 1.2);
    CHECK(w.eventCustomerMult(3, w.data.typeIndex("cafe"), w.today()) < 0.7);
    CHECK(w.eventCustomerMult(3, w.data.typeIndex("cafe"), w.today() + 5) == 1.0);
    CHECK(w.eventBusinessMult(3, w.data.typeIndex("cafe"), w.today()) == 1.0);
}

void testManagementDepth() {
    World w = newWorld(47);
    const int cafe = w.data.typeIndex("cafe");
    Id id = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.type == cafe && ob.state == BizState::Open && ob.staff.size() >= 2) id = ob.id;
    }
    CHECK(id != kNoId);
    w.businesses[static_cast<size_t>(id)].playerOwned = true;
    w.businesses[static_cast<size_t>(id)].ledger.post(w.today(), "test cash", {{Account::Cash, toCents(200000)}, {Account::OwnerEquity, -toCents(200000)}});
    w.player.ledger.post(w.today(), "test cash", {{Account::Cash, toCents(900000)}, {Account::OwnerEquity, -toCents(900000)}});
    // Staff: stats, a review, a course, a temp.
    const Id pid = w.businesses[static_cast<size_t>(id)].staff.front();
    const StaffStats st = w.staffStats(w.people[static_cast<size_t>(pid)]);
    CHECK(st.cost30 > 0);
    CHECK(st.leaveRisk >= 0 && st.leaveRisk <= 1);
    CHECK(w.reviewEmployee(pid, ReviewRaise).ok);
    CHECK(!w.reviewEmployee(pid, ReviewPraise).ok); // too soon
    const std::vector<int> courses = w.coursesFor(w.people[static_cast<size_t>(pid)]);
    CHECK(!courses.empty());
    CHECK(w.startTraining(pid, courses.front()).ok);
    CHECK(w.people[static_cast<size_t>(pid)].trainingUntil > w.today());
    const size_t before = w.businesses[static_cast<size_t>(id)].staff.size();
    CHECK(w.hireTemp(id, -1, 3, false).ok);
    CHECK(w.businesses[static_cast<size_t>(id)].staff.size() == before + 1);
    CHECK(!w.postJob(id, w.data.roleIndex("hr"), false).ok); // too small for HR
    // Growth: software, storage, a product line.
    const std::vector<int> soft = w.upgradesFor(cafe, "software");
    const std::vector<int> lines = w.upgradesFor(cafe, "line");
    const std::vector<int> store = w.upgradesFor(cafe, "storage");
    CHECK(!soft.empty() && !lines.empty() && !store.empty());
    const Money capBefore = w.stockCapacity(w.businesses[static_cast<size_t>(id)]);
    CHECK(w.addUpgrade(id, store.front()).ok);
    CHECK(w.addUpgrade(id, lines.front()).ok);
    CHECK(!w.addUpgrade(id, lines.front()).ok);
    for (int i = 0; i < 8; ++i) w.runMidnight();
    CHECK(w.stockCapacity(w.businesses[static_cast<size_t>(id)]) > capBefore);
    const Business& b = w.businesses[static_cast<size_t>(id)];
    for (Id p : b.staff) {
        const Employee& e = w.people[static_cast<size_t>(p)];
        CHECK(e.temp || e.tempUntil < 0);
    }
    CHECK(b.staff.size() == before || b.staff.size() == before - 1 || b.staff.size() == before + 1);
    // Deals: valuation, demographics, an offer for a rival.
    const Valuation v = w.valuation(b);
    CHECK(v.low <= v.mid && v.mid <= v.high);
    const std::vector<SegmentInsight> demo = w.demographics(b);
    CHECK(demo.size() == w.data.segments.size());
    Id rival = kNoId;
    for (const Business& ob : w.businesses) {
        if (!ob.playerOwned && ob.type == cafe && ob.state == BizState::Open) rival = ob.id;
    }
    CHECK(rival != kNoId);
    CHECK(w.offerForBusiness(rival, toCents(1000)).ok); // a lowball is refused, but the call goes through
    CHECK(!w.businesses[static_cast<size_t>(rival)].playerOwned);
    CHECK(w.offerForBusiness(rival, toCents(800000)).ok == false || w.businesses[static_cast<size_t>(rival)].offerRefusedUntil > w.today());
    Id second = kNoId;
    for (const Business& ob : w.businesses) {
        if (!ob.playerOwned && ob.type == cafe && ob.state == BizState::Open && ob.id != rival) second = ob.id;
    }
    CHECK(second != kNoId);
    w.player.minutesLeft = 960;
    CHECK(w.offerForBusiness(second, toCents(850000)).ok);
    CHECK(w.businesses[static_cast<size_t>(second)].playerOwned);
    const size_t staffInto = w.businesses[static_cast<size_t>(id)].staff.size() + w.businesses[static_cast<size_t>(second)].staff.size();
    CHECK(w.mergeBusinesses(second, id).ok);
    CHECK(w.businesses[static_cast<size_t>(second)].state == BizState::Closed);
    CHECK(w.businesses[static_cast<size_t>(id)].staff.size() == staffInto);
    CHECK(allBooksBalance(w));
    CHECK(w.listBusiness(id, toCents(10000)).ok);
    for (int i = 0; i < 400 && w.businesses[static_cast<size_t>(id)].saleOffer <= 0; ++i) w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(id)].saleOffer > 0);
    w.player.minutesLeft = 960;
    CHECK(w.acceptSaleOffer(id).ok);
    CHECK(!w.businesses[static_cast<size_t>(id)].playerOwned);
    CHECK(allBooksBalance(w));
}

void testNichesAndLinks() {
    World w = newWorld(53);
    const int bakery = w.data.typeIndex("bakery");
    const int cafe = w.data.typeIndex("cafe");
    Id bk = kNoId, cf = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.state != BizState::Open) continue;
        if (ob.type == bakery && bk == kNoId) bk = ob.id;
        if (ob.type == cafe && cf == kNoId) cf = ob.id;
    }
    CHECK(bk != kNoId && cf != kNoId);
    w.businesses[static_cast<size_t>(bk)].playerOwned = true;
    w.businesses[static_cast<size_t>(cf)].playerOwned = true;
    w.businesses[static_cast<size_t>(cf)].kitTier = 3;
    const std::vector<int> niches = w.nichesFor(cafe);
    CHECK(niches.size() >= 2);
    CHECK(w.setNiche(cf, niches.front()).ok);
    CHECK(w.businesses[static_cast<size_t>(cf)].niche == niches.front());
    int link = -1;
    for (int l : w.linksFrom(bakery)) if (w.data.links[static_cast<size_t>(l)].buyer == cafe) link = l;
    CHECK(link >= 0);
    w.player.minutesLeft = 960;
    CHECK(w.supplyInHouse(bk, cf, link).ok);
    CHECK(w.inHouseSaving(w.businesses[static_cast<size_t>(cf)]) > 0);
    const Money before = w.businesses[static_cast<size_t>(bk)].ledger.balance(Account::Revenue);
    for (int i = 0; i < 35; ++i) w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(bk)].ledger.balance(Account::Revenue) != before);
    CHECK(allBooksBalance(w));
}

void testCashHandling() {
    World w = newWorld(43);
    const int cafe = w.data.typeIndex("cafe");
    Id id = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.type == cafe && ob.state == BizState::Open) id = ob.id;
    }
    CHECK(id != kNoId);
    Business& b = w.businesses[static_cast<size_t>(id)];
    b.playerOwned = true;
    b.acceptsCards = false;
    b.cashMode = CashByOwner;
    b.ledger.post(w.today(), "test cash", {{Account::Cash, toCents(50000)}, {Account::OwnerEquity, -toCents(50000)}});
    for (int i = 0; i < 3; ++i) w.runMidnight();
    const Money till = w.businesses[static_cast<size_t>(id)].ledger.raw(Account::CashOnHand);
    CHECK(till > 0 || w.businesses[static_cast<size_t>(id)].tillLostTotal > 0);
    if (till > 0) {
        const Money bank = w.businesses[static_cast<size_t>(id)].ledger.cash();
        CHECK(w.bankRun(id).ok);
        CHECK(w.businesses[static_cast<size_t>(id)].ledger.raw(Account::CashOnHand) == 0);
        CHECK(w.businesses[static_cast<size_t>(id)].ledger.cash() == bank + till);
    }
    CHECK(!w.bankRun(id).ok); // empty now
    const Money beforeTerminal = w.businesses[static_cast<size_t>(id)].ledger.cash();
    CHECK(w.setCardTerminal(id, true).ok);
    CHECK(w.businesses[static_cast<size_t>(id)].ledger.cash() < beforeTerminal);
    CHECK(!w.setCardTerminal(id, true).ok);
    CHECK(w.setCashMode(id, CashByGuards).ok);
    for (int i = 0; i < 10; ++i) w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(id)].lastDeposit > 0);
    const std::vector<UpcomingBill> bills = w.upcomingBills(w.businesses[static_cast<size_t>(id)], 40);
    CHECK(!bills.empty());
    bool hasRent = false;
    for (const UpcomingBill& ub : bills) hasRent = hasRent || ub.kind == "rent";
    CHECK(hasRent);
    CHECK(allBooksBalance(w));
}

void testAssetsAndSpots() {
    World w = newWorld(41);
    const int moving = w.data.typeIndex("moving");
    Id id = kNoId;
    for (const Business& ob : w.businesses) {
        if (ob.type == moving && ob.state == BizState::Open) id = ob.id;
    }
    CHECK(id != kNoId);
    Business& b = w.businesses[static_cast<size_t>(id)];
    b.playerOwned = true;
    b.ledger.post(w.today(), "test cash", {{Account::Cash, toCents(300000)}, {Account::OwnerEquity, -toCents(300000)}});
    int box = -1, semi = -1, espresso = -1;
    for (size_t a = 0; a < w.data.assets.size(); ++a) {
        if (w.data.assets[a].id == "box26") box = static_cast<int>(a);
        if (w.data.assets[a].id == "semi") semi = static_cast<int>(a);
        if (w.data.assets[a].id == "espresso") espresso = static_cast<int>(a);
    }
    CHECK(box >= 0 && semi >= 0 && espresso >= 0);
    const std::vector<int> fits = w.assetsFor(moving);
    CHECK(std::find(fits.begin(), fits.end(), box) != fits.end());
    CHECK(!w.buyAsset(id, espresso, false, AssetPay::Cash).ok); // useless for movers
    const int before = w.assetCapacity(w.businesses[static_cast<size_t>(id)]);
    CHECK(w.buyAsset(id, box, false, AssetPay::Cash).ok);
    const AssetQuote q = w.quoteAsset(id, semi, false, AssetPay::Loan);
    CHECK(q.allowed && q.payment > 0 && q.down < q.price);
    CHECK(w.buyAsset(id, semi, false, AssetPay::Loan).ok);
    CHECK(!w.buyAsset(id, semi, true, AssetPay::Lease).ok); // used units cannot be leased
    const Business& nb = w.businesses[static_cast<size_t>(id)];
    CHECK(nb.assets.size() == 2);
    CHECK(w.assetCapacity(nb) == before + 5);
    CHECK(nb.assets[1].loan != kNoId);
    for (int i = 0; i < 35; ++i) w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(id)].assets[0].condition < 1.0);
    const Id semiLoan = w.businesses[static_cast<size_t>(id)].assets[1].loan;
    CHECK(w.sellAsset(id, 1).ok); // sells the semi and pays off its loan
    CHECK(w.loans[static_cast<size_t>(semiLoan)].closed);
    CHECK(allBooksBalance(w));

    // Spot reports are ranges; research narrows them.
    const int cafe = w.data.typeIndex("cafe");
    const std::vector<Id> spots = w.vacantSpacesFor(cafe);
    CHECK(!spots.empty());
    const SpotReport r0 = w.spotReport(cafe, spots[0]);
    CHECK(r0.salesLow > 0 && r0.salesLow < r0.salesMid && r0.salesMid < r0.salesHigh);
    CHECK(r0.studyLevel == 0 && !r0.unknowns.empty());
    CHECK(w.studySpot(cafe, spots[0], 1).ok);
    const SpotReport r1 = w.spotReport(cafe, spots[0]);
    CHECK(r1.studyLevel == 1 && !r1.siteNote.empty());
    CHECK(r1.salesHigh - r1.salesLow < r0.salesHigh - r0.salesLow + 1.0);
    w.player.ledger.post(w.today(), "test cash", {{Account::Cash, toCents(5000)}, {Account::OwnerEquity, -toCents(5000)}});
    CHECK(w.studySpot(cafe, spots[0], 2).ok);
    CHECK(w.spotReport(cafe, spots[0]).confidence == "Researched");
    CHECK(!w.studySpot(cafe, spots[0], 1).ok);
}

void testCityPlan() {
    World w = newWorld(27);
    CHECK(w.lots.size() == w.data.districts.size() * static_cast<size_t>(kLotsPerSide * kLotsPerSide));
    CHECK(w.mapWidth() >= kLotsPerSide && w.mapHeight() >= kLotsPerSide);
    // Zoning: a bar may not open in a mixed-use building; a moving company only in industry.
    const int pub = w.data.typeIndex("pub");
    const int moving = w.data.typeIndex("moving");
    CHECK(!w.typeAllowedIn(pub, Zone::MixedUse));
    CHECK(w.typeAllowedIn(moving, Zone::Industrial) && !w.typeAllowedIn(moving, Zone::Commercial));
    for (Id sid : w.vacantSpacesFor(pub)) CHECK(w.spaceZone(sid) == Zone::Commercial);
    // Homes: residential lots hold the households.
    double homes = 0;
    for (const Lot& l : w.lots) if (l.zone == Zone::Residential) homes += l.households;
    CHECK(homes > 100000);
    // Buy empty land and build on it.
    Id land = kNoId;
    for (const Lot& l : w.lots) {
        if (l.zone == Zone::Commercial && l.units.empty() && l.forSale) {
            land = l.id;
            break;
        }
    }
    CHECK(land != kNoId);
    const Money price = w.lotPrice(w.lots[static_cast<size_t>(land)]);
    w.player.ledger.post(w.today(), "test cash", {{Account::Cash, price + toCents(800000)}, {Account::OwnerEquity, -(price + toCents(800000))}});
    CHECK(w.buyLot(land).ok);
    CHECK(w.lots[static_cast<size_t>(land)].owner == kPlayerLandlord);
    CHECK(!w.buildOnLot(land, 2, "industrial").ok);
    CHECK(w.buildOnLot(land, 2, "retail").ok);
    const Id unit = w.lots[static_cast<size_t>(land)].units.front();
    const int salon = w.data.typeIndex("salon");
    CHECK(!w.spaceFits(salon, unit));   // still under construction
    // Equipment left behind: a salon taking over a salon's kit pays less.
    Id fitted = kNoId;
    for (const Space& sp : w.spaces) {
        if (sp.tenant == kNoId && sp.fittedType == salon && w.spaceFits(salon, sp.id)) fitted = sp.id;
    }
    if (fitted != kNoId) {
        const int tier = w.spaces[static_cast<size_t>(fitted)].fittedTier;
        const LaunchCost used = w.launchCost(salon, fitted, tier);
        const LaunchCost fresh = w.launchCost(salon, kNoId, tier);
        CHECK(used.kit < fresh.kit);
        CHECK(!used.kitNote.empty());
    }
    // Moving: quotes from the city's moving companies plus doing it yourself.
    Id open = kNoId;
    for (const Business& b : w.businesses) if (b.type == salon && b.state == BizState::Open) open = b.id;
    w.businesses[static_cast<size_t>(open)].playerOwned = true;
    const std::vector<Id> free = w.vacantSpacesFor(salon);
    CHECK(!free.empty());
    const std::vector<MoveQuote> quotes = w.quoteMoves(open, free.front());
    CHECK(quotes.size() >= 2);
    CHECK(quotes.back().mover == kNoId);
    const Id mover = quotes.front().mover;
    const Money moverRev = mover != kNoId ? w.businesses[static_cast<size_t>(mover)].ledger.balance(Account::Revenue) : 0;
    CHECK(w.relocate(open, free.front(), 0).ok);
    CHECK(w.businesses[static_cast<size_t>(open)].space == free.front());
    CHECK(w.businesses[static_cast<size_t>(open)].state == BizState::Setup);
    if (mover != kNoId) CHECK(w.businesses[static_cast<size_t>(mover)].ledger.balance(Account::Revenue) > moverRev);
    for (int i = 0; i < 80; ++i) w.runMidnight();
    CHECK(w.spaceFits(salon, unit));
    CHECK(allBooksBalance(w));
}

void testMediaFeed() {
    World w = newWorld(29);
    for (int i = 0; i < 20; ++i) w.runMidnight();
    int press = 0, posts = 0;
    for (const NewsItem& n : w.news) {
        if (n.social) {
            ++posts;
            CHECK(!n.handle.empty());
        } else {
            ++press;
            CHECK(!n.outlet.empty() && !n.headline.empty());
        }
    }
    CHECK(press > 5);
    CHECK(posts > 2);
}

void testFinanceViews() {
    World w = newWorld(31);
    for (int i = 0; i < 10; ++i) w.runMidnight();
    const int cafe = w.data.typeIndex("cafe");
    const Business* b = nullptr;
    for (const Business& x : w.businesses) if (x.type == cafe && x.state == BizState::Open) b = &x;
    CHECK(b != nullptr);
    const Statement st = w.statement(*b, w.today() - 7, w.today());
    CHECK(st.revenue > 0);
    CHECK(st.gross == st.revenue - st.cogs);
    CHECK(st.net == st.revenue - st.cogs - st.opex - st.depreciation - st.interest - st.tax);
    const CashForecast f = w.forecast(*b, 60);
    CHECK(f.cash.size() == 60);
    CHECK(f.revenue30 > 0);
    CHECK(f.breakEvenDaily > 0);
}

void testLoansAndCatchUp() {
    World w = newWorld(12);
    const int salon = w.data.typeIndex("salon");
    const Id id = w.startBusiness(salon, firstVacant(w, salon), 2, "Loan Salon").createdId;
    // No dice: the bank lists what it needs. Your starter line counts toward your own stake,
    // so a normal first loan works from $0, but a loan too big for your stake does not.
    LoanQuote big = w.quoteLoan(1, id, toCents(400000), 84, false, salon);
    CHECK(!big.approved);
    bool sawStake = false;
    for (const LoanCheck& c : big.checks) sawStake = sawStake || (c.name == "Your own stake" && !c.pass);
    CHECK(sawStake);
    LoanQuote q = w.quoteLoan(1, id, toCents(90000), 84, false, salon);
    CHECK(q.monthlyPayment > 0);
    CHECK(q.approved);
    CHECK(w.applyForLoan(1, id, toCents(90000), 84, false).ok);
    CHECK(w.businesses[static_cast<size_t>(id)].ledger.cash() == toCents(90000));
    CHECK(w.businesses[static_cast<size_t>(id)].ledger.balance(Account::LoansPayable) == toCents(90000));
    // Money moves: starter line to the business, then the business pays part of its loan.
    CHECK(w.creditAvailable(w.player.creditLine) == toCents(75000));
    CHECK(w.moveMoney(MoneyEnd{MoneyKind::Debt, w.player.creditLine}, MoneyEnd{MoneyKind::Business, id}, toCents(20000)).ok);
    CHECK(w.creditAvailable(w.player.creditLine) == toCents(55000));
    CHECK(w.businesses[static_cast<size_t>(id)].ledger.cash() == toCents(110000));
    CHECK(w.moveMoney(MoneyEnd{MoneyKind::Debt, w.player.creditLine}, MoneyEnd{MoneyKind::Personal, kNoId}, toCents(20000)).ok);
    CHECK(!w.moveMoney(MoneyEnd{MoneyKind::Personal, kNoId}, MoneyEnd{MoneyKind::Business, id}, toCents(999999)).ok);
    CHECK(!w.moneyAccounts().empty());
    CHECK(allBooksBalance(w));

    // A card, then statements: the starter line wants its minimum each month.
    CHECK(w.applyForCard(0, kNoId).ok);
    CHECK(w.player.creditCard != kNoId);
    const Day before = w.today();
    const int ran = w.catchUpTo(before + 35);
    CHECK(ran == 35);
    CHECK(w.today() == before + 35);
    // Still a plan, so the bank takes interest only: the principal is untouched.
    CHECK(w.businesses[static_cast<size_t>(id)].ledger.balance(Account::LoansPayable) == toCents(90000));
    CHECK(w.businesses[static_cast<size_t>(id)].ledger.balance(Account::Interest) > 0);
    CHECK(w.catchUpTo(before) == 0);
    // Spend the personal cash: the next line minimum is missed and notices start.
    w.player.ledger.post(w.today(), "test spend", {{Account::OtherExpense, w.player.ledger.cash()}, {Account::Cash, -w.player.ledger.cash()}});
    const int scoreBefore = w.player.creditScore;
    for (int i = 0; i < 40; ++i) w.runMidnight();
    CHECK(w.loans[static_cast<size_t>(w.player.creditLine)].notices >= 1);
    CHECK(w.player.creditScore < scoreBefore);
    CHECK(allBooksBalance(w));
}

void testFastStart() {
    // A small loan is decided while the player waits, and a space left by a business of the
    // same kind opens within days instead of weeks.
    World w = newWorld(21);
    const int salon = w.data.typeIndex("salon");
    Id turnkey = kNoId;
    for (std::uint64_t seed = 21; seed < 40 && turnkey == kNoId; ++seed) {
        w = newWorld(seed);
        for (Id sid : w.vacantSpaces("retail")) {
            if (w.spaces[static_cast<size_t>(sid)].lastType == salon) {
                turnkey = sid;
                break;
            }
        }
    }
    CHECK(turnkey != kNoId);
    CHECK(w.fitoutDays(salon, turnkey) <= 3);
    CHECK(w.fitoutDays(salon, kNoId) > 3);
    const Id id = w.startBusiness(salon, turnkey, 2, "Quick Salon").createdId;
    CHECK(w.quickDecision(0, toCents(90000), false));
    CHECK(!w.quickDecision(2, toCents(90000), false));
    const Money before = w.businesses[static_cast<size_t>(id)].ledger.cash();
    const CommandResult r = w.applyForLoan(0, id, toCents(90000), 84, false);
    CHECK(r.ok);
    CHECK(w.applications.empty()); // decided on the spot, approved or not
    std::printf("    %s\n", r.message.c_str());
    if (w.businesses[static_cast<size_t>(id)].ledger.cash() > before) {
        CHECK(w.launchBusiness(id).ok);
    applyPermits(w, id);
        applyPermits(w, id);
        int days = 0;
        while (w.businesses[static_cast<size_t>(id)].state != BizState::Open && days < 10) {
            w.runMidnight();
            ++days;
        }
        std::printf("    the salon opened after %d nights\n", days);
        CHECK(days <= 4);
    }
    CHECK(allBooksBalance(w));
}

void testMarketAndEconomy() {
    World w = newWorld(33);
    CHECK(w.macroHistory.size() >= 24);
    CHECK(w.macro.primeRate > 0.02 && w.macro.primeRate < 0.12);
    CHECK(!w.economyOutlook().empty());
    for (int i = 0; i < 40; ++i) w.runMidnight();
    const int cafe = w.data.typeIndex("cafe");
    const IndustryStats s = w.industryStats(cafe);
    CHECK(s.open > 10);
    CHECK(s.revenue30 > 0);
    CHECK(s.avgDailyRevenue > 300 && s.avgDailyRevenue < 5000);
    std::printf("    cafes: %d open, $%.0f a day each, rating %.1f\n", s.open, s.avgDailyRevenue, s.rating);
    Id rival = kNoId;
    for (const Business& b : w.businesses) {
        if (b.type == cafe && b.state == BizState::Open) {
            rival = b.id;
            break;
        }
    }
    const PublicCard card = w.publicCard(w.businesses[static_cast<size_t>(rival)]);
    CHECK(card.estRevenue30 > 0);
    CHECK(w.scoutReport(rival) == nullptr);
    const int before = w.minutesLeft();
    CHECK(w.scoutBusiness(rival).ok);
    CHECK(w.minutesLeft() == before - 30);
    const ScoutReport* rep = w.scoutReport(rival);
    CHECK(rep != nullptr && !rep->prices.empty());
    // Economy news appears over a few months.
    for (int i = 0; i < 70; ++i) w.runMidnight();
    int economy = 0;
    int market = 0;
    for (const NewsItem& n : w.news) {
        economy += n.category == "Economy" ? 1 : 0;
        market += n.category == "Market" ? 1 : 0;
    }
    CHECK(economy >= 3);
    CHECK(market >= 2);
    const World copy = w;
    World loaded;
    std::string error;
    CHECK(loaded.loadFromBytes(w.data, copy.saveToBytes(), error));
    CHECK(loaded.scouts.size() == w.scouts.size() && loaded.macroHistory.size() == w.macroHistory.size());
}

void testPermitLapseClosesBusiness() {
    World w = newWorld(4);
    const int salon = w.data.typeIndex("salon");
    Id target = kNoId;
    for (const Business& b : w.businesses) {
        if (b.type == salon && b.state == BizState::Open) {
            target = b.id;
            break;
        }
    }
    Business& b = w.businesses[static_cast<size_t>(target)];
    b.playerOwned = true; // the player owns it now, so nobody renews automatically
    b.permits[0].expires = w.today();
    w.runMidnight();
    CHECK(w.businesses[static_cast<size_t>(target)].history.back().served < 0.01);
    CHECK(w.renewPermit(target, 0).ok);
    w.runMidnight(); // the lapsed permit becomes valid again the day after renewal
    w.runMidnight();
    const DayStats& st = w.businesses[static_cast<size_t>(target)].history.back();
    CHECK(st.served > 0 || weekdayOf(st.day) == 6);
}

void testLongRunStability() {
    World w = newWorld(42);
    for (int i = 0; i < 365; ++i) w.runMidnight();
    int bankrupt = 0;
    for (const Business& b : w.businesses) bankrupt += b.state == BizState::Bankrupt ? 1 : 0;
    std::printf("    after a year: %d of %zu businesses bankrupt, %zu news items\n", bankrupt, w.businesses.size(), w.news.size());
    std::printf("    closed by type:");
    for (size_t t = 0; t < w.data.types.size(); ++t) {
        int n = 0;
        for (const Business& b : w.businesses) n += (b.type == static_cast<int>(t) && b.state == BizState::Bankrupt) ? 1 : 0;
        std::printf(" %s %d", w.data.types[t].id.c_str(), n);
    }
    std::printf("\n");
    CHECK(bankrupt < static_cast<int>(w.businesses.size() / 4));
    CHECK(allBooksBalance(w));
}

} // namespace


// Interviews, checks, negotiation, benefits, morale asks and unions.
void testHiringAndPeople() {
    World w = newWorld(5);
    const int cafe = w.data.typeIndex("cafe");
    CommandResult r = w.startBusiness(cafe, firstVacant(w, cafe), 2, "People Cafe");
    const Id id = r.createdId;
    fund(w, id, w.launchCost(cafe, w.businesses[static_cast<size_t>(id)].space, 2).total() + toCents(60000));
    CHECK(w.launchBusiness(id).ok);
    applyPermits(w, id);
    for (int i = 0; i < 30 && w.businesses[static_cast<size_t>(id)].state != BizState::Open; ++i) w.runMidnight();
    CHECK(w.postJob(id).ok);
    w.runMidnight();
    std::vector<Id> applicants = w.businesses[static_cast<size_t>(id)].candidates;
    CHECK(applicants.size() >= 3);
    CHECK(w.data.interviewQuestions.size() >= 20);
    const Id a = applicants[0];
    Employee& e = w.people[static_cast<size_t>(a)];
    const double widthBefore = e.traitHi[TraitReliability] - e.traitLo[TraitReliability];
    int rel = -1;
    for (size_t q = 0; q < w.data.interviewQuestions.size(); ++q) {
        if (w.data.interviewQuestions[q].topic == "reliability") rel = static_cast<int>(q);
    }
    const int before = w.minutesLeft();
    CHECK(w.askQuestion(a, rel).ok);
    CHECK(w.minutesLeft() < before);
    CHECK(!w.askQuestion(a, rel).ok);  // asked already
    CHECK(e.traitHi[TraitReliability] - e.traitLo[TraitReliability] < widthBefore);
    CHECK(!e.notes.empty());
    CHECK(w.checkReferences(a).ok);
    CHECK(w.backgroundCheck(a).ok);
    CHECK(!e.backgroundChecked);

    // A lowball offer gets a counter; a generous one is accepted.
    Employee& other = w.people[static_cast<size_t>(applicants[1])];
    JobTerms low = w.suggestedOffer(other, id);
    low.wage = std::max(w.data.economy.minWage, other.expectedWage * 0.8);
    r = w.makeOffer(id, applicants[1], low);
    CHECK(!r.ok && !r.message.empty() && other.employer == kNoId);
    // Nobody takes a dollar an hour, whatever the perks.
    {
        JobTerms silly = w.suggestedOffer(other, id);
        silly.wage = w.data.economy.minWage;
        silly.paidDaysOff = 30;
        silly.healthInsurance = true;
        if (other.floorWage > silly.wage && other.employer == kNoId && other.candidateFor == id) {
            w.player.minutesLeft = 960;
            w.makeOffer(id, applicants[1], silly);
            CHECK(other.employer == kNoId);
        }
        CHECK(other.candidateUntil > w.day);
    }
    w.player.minutesLeft = 960;
    CHECK(w.askWhatTheyWant(applicants[2]).ok);
    CHECK(!w.askWhatTheyWant(applicants[2]).ok);
    JobTerms good = w.suggestedOffer(e, id);
    good.wage = e.expectedWage * 1.12;
    good.healthInsurance = true;
    good.retirementMatch = 0.04;
    good.paidDaysOff = 15;
    r = w.makeOffer(id, a, good);
    if (e.employer != id) std::printf("    offer: %s\n", r.message.c_str());
    CHECK(e.employer == id);
    CHECK(e.terms.healthInsurance);
    // Benefits cost money every day.
    CHECK(e.terms.benefitsPerDay(40) > good.benefitsPerDay(40) * 0.99 && good.benefitsPerDay(40) > 20.0);

    // Hire the rest at their asking terms and let time pass.
    for (size_t i = 1; i < applicants.size(); ++i) w.makeOffer(id, applicants[i], w.suggestedOffer(w.people[static_cast<size_t>(applicants[i])], id));
    CHECK(w.autoSchedule(id).ok);
    for (int i = 0; i < 90; ++i) w.runMidnight();
    CHECK(e.backgroundChecked);
    int asks = 0;
    for (const InboxItem& item : w.inbox) asks += (item.kind == "raise" || item.kind == "benefit") ? 1 : 0;
    std::printf("    %d raise or benefit requests in 90 days\n", asks);
    CHECK(allBooksBalance(w));

    // Owner shift preview and roles.
    const ShiftPreview p = w.previewShift(id, 9, 13, RoleServe);
    CHECK(p.minutes == 240);
    CHECK(p.lostWith <= p.lostWithout);
    CHECK(w.workShiftAs(id, 9, 13, RoleCoach).ok);
    CHECK(w.businesses[static_cast<size_t>(id)].ownerRole == RoleCoach);
    w.runMidnight();

    // Save and load keep the new fields.
    World loaded;
    std::string error;
    CHECK(loaded.loadFromBytes(w.data, w.saveToBytes(), error));
    CHECK(loaded.people[static_cast<size_t>(a)].terms.healthInsurance);
    CHECK(loaded.people[static_cast<size_t>(a)].notes.size() == e.notes.size());
}

// Gyms bill monthly dues on the 1st instead of taking cash every day.
void testMonthlyBilling() {
    World w = newWorld(6);
    const int gym = w.data.typeIndex("gym");
    CHECK(w.data.types[static_cast<size_t>(gym)].products.front().billing == 1);
    // Revenue is earned daily (accrual) but cash only jumps on the 1st.
    int checked = 0;
    for (const Business& b : w.businesses) {
        if (b.type != gym || b.state != BizState::Open || b.history.size() < 40) continue;
        Money bestJump = 0;
        Day bestDay = 0;
        for (size_t i = b.history.size() - 39; i < b.history.size(); ++i) {
            const Money jump = b.history[i].cashEnd - b.history[i - 1].cashEnd;
            if (jump > bestJump) {
                bestJump = jump;
                bestDay = b.history[i].day;
            }
            CHECK(b.history[i].revenue > 0);
        }
        CHECK(dayOfMonthOf(bestDay) == 1);
        CHECK(b.ledger.raw(Account::Receivables) >= 0);
        ++checked;
        break;
    }
    CHECK(checked == 1);
    // Real estate: big commissions arrive as deals close, on few days.
    const int agency = w.data.typeIndex("realestate");
    CHECK(agency >= 0);
    int closings = 0;
    int deals = 0;
    for (const Business& b : w.businesses) {
        if (b.type != agency) continue;
        deals += static_cast<int>(b.deals.size());
        for (const DayStats& st : b.history) closings += st.revenue > toCents(1000) ? 1 : 0;
    }
    std::printf("    real estate: %d deals pending, %d big closing days so far\n", deals, closings);
    CHECK(deals > 0);
}

// Open hours with nobody on shift lose customers; gaps are reported; promotions work.
void testStaffingTruth() {
    World w = newWorld(8);
    const int cafe = w.data.typeIndex("cafe");
    CommandResult r = w.startBusiness(cafe, firstVacant(w, cafe), 2, "Gap Cafe");
    const Id id = r.createdId;
    fund(w, id, w.launchCost(cafe, w.businesses[static_cast<size_t>(id)].space, 2).total() + toCents(40000));
    CHECK(w.launchBusiness(id).ok);
    applyPermits(w, id);
    for (int i = 0; i < 30 && w.businesses[static_cast<size_t>(id)].state != BizState::Open; ++i) w.runMidnight();
    w.runMidnight();
    const Business& b = w.businesses[static_cast<size_t>(id)];
    CHECK(b.history.back().lostUnstaffed > 0);
    CHECK(b.history.back().served < 0.01);
    CHECK(!w.shiftGaps(b).empty());
    int gapNotes = 0;
    for (const InboxItem& item : w.inbox) gapNotes += item.title.rfind("Nobody on shift", 0) == 0 ? 1 : 0;
    CHECK(gapNotes > 0);
    // Hire and promote.
    CHECK(w.postJob(id).ok);
    w.runMidnight();
    const Id a = w.businesses[static_cast<size_t>(id)].candidates.front();
    JobTerms o = w.suggestedOffer(w.people[static_cast<size_t>(a)], id);
    o.wage *= 1.1;
    CHECK(w.makeOffer(id, a, o).ok);
    CHECK(w.people[static_cast<size_t>(a)].employer == id);
    const double before = w.people[static_cast<size_t>(a)].wage;
    CHECK(w.promote(a, 1).ok);
    CHECK(w.people[static_cast<size_t>(a)].rank == 1 && w.people[static_cast<size_t>(a)].wage > before);
    CHECK(w.setHours(id, -1, 0, 24).ok);  // 24/7
    CHECK(allBooksBalance(w));
}

void testItemisedEquipment() {
    World w = newWorld(31);
    const int salon = w.data.typeIndex("salon");
    CHECK(!w.data.types[static_cast<size_t>(salon)].gear.empty());
    CommandResult r = w.startBusiness(salon, firstVacant(w, salon), 2, "Gear Salon");
    CHECK(r.ok);
    const Id id = r.createdId;
    Business& b = w.businesses[static_cast<size_t>(id)];
    const Money quick = w.launchCost(salon, b.space, 2, &b).kit;
    const double q2 = w.kitQuality(b);
    CHECK(w.setKitTier(id, 2).ok);
    CHECK(w.launchCost(salon, b.space, 2, &b).kit == quick);   // itemised quick kit costs the same
    CHECK(std::fabs(w.kitQuality(b) - q2) < 1e-6);
    CHECK(w.setGear(id, 5, 0).ok);                              // skip the decor
    CHECK(w.launchCost(salon, b.space, 2, &b).kit < quick);
    CHECK(w.kitQuality(b) < q2);
    CHECK(!w.setGear(id, 0, 0).ok);                             // stations can't be skipped
    CHECK(w.setStations(id, 3).ok);
    CHECK(w.kitPoints(b) == 3);
}

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"calendar and money", testCalendar},
        {"itemised equipment", testItemisedEquipment},
        {"ledger", testLedger},
        {"world creation", testWorldCreation},
        {"calibration", testCalibrationGivesTypicalRevenue},
        {"determinism", testDeterminism},
        {"save and load", testSaveLoadRoundTrip},
        {"16-hour action budget", testActionBudget},
        {"launch, staff and trade", testLaunchStaffAndTrade},
        {"price elasticity", testPriceElasticity},
        {"stockouts", testStockoutsAreTracked},
        {"ordering", testOrdering},
        {"books by hand", testBooksByHand},
        {"marketing and wear", testMarketingAndWear},
        {"budgets", testBudgets},
        {"city events", testCityEvents},
        {"assets and spots", testAssetsAndSpots},
        {"cash handling", testCashHandling},
        {"niches and links", testNichesAndLinks},
        {"management depth", testManagementDepth},
        {"city plan", testCityPlan},
        {"media feed", testMediaFeed},
        {"finance views", testFinanceViews},
        {"loans and catch-up", testLoansAndCatchUp},
        {"fast start", testFastStart},
        {"market and economy", testMarketAndEconomy},
        {"permit lapse", testPermitLapseClosesBusiness},
        {"hiring and people", testHiringAndPeople},
        {"monthly billing", testMonthlyBilling},
        {"staffing truth", testStaffingTruth},
        {"one-year stability", testLongRunStability},
    };
    for (const auto& t : tests) {
        const int before = g_failures;
        std::printf("%s\n", t.first);
        t.second();
        std::printf("  %s\n", g_failures == before ? "ok" : "FAILED");
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
