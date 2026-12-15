// The midnight run: simulate the day that just ended, hour by hour, for every business,
// then settle the books and let banks, staff and AI owners react.
#include "SimInternal.h"

#include <algorithm>
#include <cmath>

namespace gp {

class DayRunner {
public:
    explicit DayRunner(World& w) : world(w), d(w.data), today(w.day), rng(mixSeed(w.seed, static_cast<std::uint64_t>(w.day), 0xDA7)) {}

    void run() {
        world.stepEconomy(today, rng);
        world.stepEvents(today, rng);
        resolveInboxDeadlines();
        receiveDeliveries();
        openReadyBusinesses();
        world.morningPeople(today, rng);
        snapshots.clear();
        for (const Business& b : world.businesses) snapshots.push_back(IncomeSnapshot::take(b.ledger));
        stats.assign(world.businesses.size(), DayStats());
        servedBySegment.assign(world.businesses.size(), std::array<double, kMaxSegments>{});
        for (size_t t = 0; t < d.types.size(); ++t) simulateTrading(static_cast<int>(t));
        for (Business& b : world.businesses) settleBusiness(b);
        world.stepDeals(rng);
        world.stepContracts(rng);
        settleLoans();
        decideApplications();
        updateStaff();
        for (Business& b : world.businesses) {
            if (!b.playerOwned && b.state == BizState::Open) aiDecide(b);
        }
        maybeNewEntrants();
        settleProperty();
        changeOwners();
        checkSolvency();
        generateCandidates();
        refreshLabourMarket();
        recordStats();
        world.publishMonthlyReports(today);
        updatePlayer();
        buildBriefing();
        world.eveningPeople(today, rng);
        advance();
    }

private:
    // Property: buildings finish, owners pay property tax, and listings come and go.
    void settleProperty() {
        for (Lot& lot : world.lots) {
            if (lot.owner == kPlayerLandlord && lot.buildingReady == today && !lot.units.empty()) {
                world.addInbox("note", "Your new building is finished",
                               "The units on your lot in " + d.districts[static_cast<size_t>(lot.district)].name +
                                   " are ready to lease. Open a business there or wait for a tenant.",
                               {}, 0, today);
            }
        }
        if (dayOfMonthOf(today) != 1) return;
        Money tax = 0;
        for (Lot& lot : world.lots) {
            if (lot.owner == kPlayerLandlord) {
                tax += world.lotPrice(lot) * 12 / 10000; // 1.2% a year, paid monthly
            } else if (lot.zone == Zone::Commercial || lot.zone == Zone::MixedUse || lot.zone == Zone::Industrial) {
                if (lot.units.empty()) lot.forSale = true;          // empty land is always on the market
                else if (lot.forSale) lot.forSale = !rng.chance(0.3);
                else lot.forSale = rng.chance(0.04);
            }
        }
        if (tax > 0) {
            if (world.personalCash() < tax) world.drawPersonalCredit(tax - world.personalCash());
            world.player.ledger.post(today, "Property tax", {{Account::OtherExpense, tax}, {Account::Cash, -tax}});
        }
        // Vacant player-owned units find tenants over time (handled by new entrants) and
        // tenants' rent arrives with their rent payments on the 1st.
    }

    World& world;
    const GameData& d;
    Day today;
    Rng rng;
    std::vector<IncomeSnapshot> snapshots;
    std::vector<DayStats> stats;
    std::vector<std::array<double, kMaxSegments>> servedBySegment;
    std::vector<std::string> alerts;

    bool isOpenState(const Business& b) const { return b.state == BizState::Open; }
    bool isActive(const Business& b) const { return b.state == BizState::Open || b.state == BizState::Setup; }

    // ---- Morning: inbox deadlines, deliveries, openings ---------------------------------

    void resolveInboxDeadlines() {
        for (InboxItem& item : world.inbox) {
            if (!item.resolved && !item.options.empty() && item.deadline <= today) world.applyInboxChoice(item);
        }
    }

    void receiveDeliveries() {
        // A delivery is every line ordered from one supplier on one day; it pays one delivery
        // fee unless its value reaches the supplier's free-delivery amount.
        struct Drop { Id business; int supplier; Day placed; double value; };
        std::vector<Drop> drops;
        std::vector<Order> remaining;
        for (const Order& o : world.orders) {
            if (o.arrives > today) {
                remaining.push_back(o);
                continue;
            }
            Business* b = world.findBusiness(o.business);
            if (!b || b->state == BizState::Bankrupt) continue;
            const ProductDef& def = d.types[static_cast<size_t>(b->type)].products[static_cast<size_t>(o.product)];
            ProductState& ps = b->products[static_cast<size_t>(o.product)];
            ps.onOrder = std::max(0.0, ps.onOrder - o.qty);
            StockLot lot;
            lot.qty = o.qty;
            lot.expires = today + def.shelfLifeDays;
            lot.unitCost = o.unitCost;
            ps.lots.push_back(lot);
            const Money cost = toCents(o.qty * o.unitCost);
            world.payFromBusiness(*b, cost, Account::Inventory, "Delivery: " + def.name);
            bool found = false;
            for (Drop& dr : drops) {
                if (dr.business == o.business && dr.supplier == o.supplier && dr.placed == o.placed) {
                    dr.value += o.qty * o.listCost;
                    found = true;
                }
            }
            if (!found) drops.push_back(Drop{o.business, o.supplier, o.placed, o.qty * o.listCost});
        }
        world.orders = remaining;
        for (const Drop& dr : drops) {
            const SupplierDef& sup = d.suppliers[static_cast<size_t>(dr.supplier)];
            if (dr.value >= sup.freeOver || sup.deliveryFee <= 0) continue;
            Business* b = world.findBusiness(dr.business);
            if (b) world.payFromBusiness(*b, toCents(sup.deliveryFee), Account::Fees, "Delivery fee: " + sup.name, BudgetStock);
        }
    }

    void openReadyBusinesses() {
        for (Business& b : world.businesses) {
            for (PermitState& p : b.permits) {
                if (p.pending && p.readyDay <= today) {
                    p.pending = false;
                    p.expires = p.readyDay + d.permits[static_cast<size_t>(p.permit)].validDays;
                }
            }
            if (b.state == BizState::Setup && today >= b.readyDay && world.permitValid(b, today)) {
                b.state = BizState::Open;
                b.openedDay = today;
                if (b.playerOwned) {
                    world.unlock("first_launch");
                    world.addNews("Openings", b.name + " opens its doors in " + d.districts[static_cast<size_t>(b.district)].name + ".");
                }
            }
        }
    }

    // ---- Trading: the business day, hour by hour --------------------------------------

    double staffMinutesAt(const Business& b, int weekday, int hour) const {
        const BusinessTypeDef& t = d.types[static_cast<size_t>(b.type)];
        const int role = d.roleIndex(t.staffRole);
        double minutes = 0;
        const bool strike = b.strikeUntil >= today;
        double leadBoost = 0;
        for (Id pid : b.staff) {
            if (strike) break;
            const Employee& e = world.people[static_cast<size_t>(pid)];
            if (e.role != role || !e.shifts[static_cast<size_t>(weekday)].covers(hour) || e.absentDay == today || e.trainingUntil >= today) continue;
            // Friendly people keep customers moving; morale shows in the pace too.
            const double pace = 0.92 + 0.12 * e.trait[TraitFriendliness] + 0.1 * (e.morale - 0.5);
            minutes += 60.0 * clampValue((0.7 + 0.5 * e.skill - 0.3 * e.fatigue) * pace, 0.3, 1.4);
            // A shift lead or manager on the floor keeps the whole crew organised.
            if (e.rank >= 1) {
                bool trainedLead = false;
                for (int c : e.courses) trainedLead = trainedLead || d.training[static_cast<size_t>(c)].effect == "lead";
                leadBoost = std::max(leadBoost, 0.03 + 0.05 * e.skill + (trainedLead ? 0.04 : 0.0));
            }
        }
        if (b.playerOwned && world.hasSupport(b, "manager")) leadBoost += 0.04;
        minutes *= 1.0 + leadBoost;
        if (b.playerOwned) minutes *= 1.0 + world.upgradeEffect(b, "speed") + world.upgradeEffect(b, "pos") + world.certEffect(b, "speed");
        if (b.ownerShiftStart >= 0 && hour >= b.ownerShiftStart && hour < b.ownerShiftEnd) {
            const double share = b.ownerRole == RoleServe ? 1.0 : (b.ownerRole == RoleCoach ? 0.5 : 0.0);
            minutes += 60.0 * (0.7 + 0.5 * world.player.ownerSkill) * share;
        }
        return minutes;
    }

    void simulateTrading(int type) {
        const BusinessTypeDef& t = d.types[static_cast<size_t>(type)];
        const int weekday = weekdayOf(today);
        const int dayKind = weekday >= 5 ? 1 : 0;
        Rng typeRng(mixSeed(world.seed, static_cast<std::uint64_t>(today), 0x7700u + static_cast<std::uint64_t>(type)));
        const double noise = 1.0 + d.economy.dailyNoise * (2.0 * typeRng.uniform() - 1.0);
        const double mult = d.seasonMult(t.seasonCurve, monthOf(today)) * d.weekdayMult(t.weekdayCurve, weekday) * noise * world.typeDemandMult(type);

        std::vector<int> members;
        for (const Business& b : world.businesses) {
            if (b.type == type && isOpenState(b) && world.permitValid(b, today)) members.push_back(b.id);
        }
        if (members.empty()) return;

        std::vector<std::array<double, kMaxSegments>> base(members.size());
        std::vector<double> basket(members.size());
        std::vector<double> bizNoise(members.size());
        std::vector<double> mpv(members.size());
        std::vector<double> stationCap(members.size());
        std::vector<double> ticket(members.size(), 1.0);   // product lines change what each visit buys
        for (size_t i = 0; i < members.size(); ++i) {
            const Business& b = world.businesses[static_cast<size_t>(members[i])];
            basket[i] = sim::basketIndex(world, b);
            for (size_t s = 0; s < d.segments.size(); ++s) {
                base[i][s] = sim::baseScore(world, b, static_cast<int>(s), basket[i]);
                // A niche pulls its crowd closer and pushes others away.
                const double nm = world.nicheSegmentMult(b, static_cast<int>(s));
                if (nm != 1.0) base[i][s] += std::log(std::max(0.05, nm)) / d.economy.logitK;
            }
            bizNoise[i] = 1.0 + 0.5 * d.economy.dailyNoise * (2.0 * typeRng.uniform() - 1.0);
            mpv[i] = sim::minutesPerVisit(world, b);
            ticket[i] = (b.playerOwned ? std::max(0.5, 1.0 + world.upgradeEffect(b, "line", true)) : 1.0) * world.nicheTicket(b);
            stationCap[i] = sim::stationCapacity(world, b);
        }

        std::vector<double> revenue(members.size(), 0.0);
        std::vector<double> tax(members.size(), 0.0);
        std::vector<double> stockCogs(members.size(), 0.0);
        std::vector<double> serviceCogs(members.size(), 0.0);
        std::vector<double> dues(members.size(), 0.0);       // membership value earned today
        std::vector<double> duesTax(members.size(), 0.0);

        for (int h = 0; h < kHoursPerDay; ++h) {
            std::vector<int> open;
            std::vector<std::array<double, kMaxSegments>> openBase;
            std::vector<size_t> map;
            for (size_t i = 0; i < members.size(); ++i) {
                const Business& b = world.businesses[static_cast<size_t>(members[i])];
                if (!b.openToday(weekday, h)) continue;
                // Open with nobody on shift: customers still come to the door, and leave (unless self-serve).
                open.push_back(members[i]);
                openBase.push_back(base[i]);
                map.push_back(i);
            }
            if (open.empty()) continue;
            std::vector<double> visits;
            std::vector<std::array<double, kMaxSegments>> bySeg;
            sim::allocateHour(world, type, dayKind, h, mult, open, openBase, visits, &bySeg);
            for (size_t j = 0; j < open.size(); ++j) {
                const size_t i = map[j];
                Business& b = world.businesses[static_cast<size_t>(open[j])];
                DayStats& st = stats[static_cast<size_t>(b.id)];
                const double demand = visits[j] * bizNoise[i];
                const double staffMin = staffMinutesAt(b, weekday, h);
                const double staffCap = staffMin / mpv[i];
                const double served = t.selfServe ? std::min(demand, stationCap[i]) : std::min(demand, std::min(staffCap, stationCap[i]));
                const double lost = demand - served;
                if (staffMin <= 0 && !t.selfServe) st.lostUnstaffed += lost;
                st.demand += demand;
                st.served += served;
                st.lostCapacity += lost;
                st.servedByHour[static_cast<size_t>(h)] = static_cast<float>(served);
                st.lostByHour[static_cast<size_t>(h)] = static_cast<float>(lost);
                const double servedRatio = demand > 0 ? served / demand : 0.0;
                for (size_t s = 0; s < d.segments.size(); ++s) servedBySegment[static_cast<size_t>(b.id)][s] += bySeg[j][s] * bizNoise[i] * servedRatio;
                b.expectedDemand[static_cast<size_t>(h)] = 0.95 * b.expectedDemand[static_cast<size_t>(h)] + 0.05 * demand / std::max(0.2, d.weekdayMult(t.weekdayCurve, weekday));

                for (size_t p = 0; p < b.products.size(); ++p) {
                    const ProductDef& def = t.products[p];
                    ProductState& ps = b.products[p];
                    const double want = served * sim::unitsPerVisit(world, b, static_cast<int>(p), basket[i]) * ticket[i];
                    double sold = want;
                    if (def.stocked) {
                        sold = 0;
                        double need = want;
                        std::sort(ps.lots.begin(), ps.lots.end(), [](const StockLot& a, const StockLot& c) { return a.expires < c.expires; });
                        for (StockLot& lot : ps.lots) {
                            if (need <= 0) break;
                            const double take = std::min(lot.qty, need);
                            lot.qty -= take;
                            need -= take;
                            sold += take;
                            stockCogs[i] += take * lot.unitCost;
                        }
                        ps.lots.erase(std::remove_if(ps.lots.begin(), ps.lots.end(), [](const StockLot& l) { return l.qty <= 1e-9; }), ps.lots.end());
                        const double missing = want - sold;
                        ps.lostToday += missing;
                        st.lostStockUnits += missing;
                        st.lostStockRevenue += toCents(missing * ps.price);
                    } else {
                        serviceCogs[i] += sold * world.supplierUnitCost(b, static_cast<int>(p), world.supplierFor(b, static_cast<int>(p)));
                    }
                    ps.soldToday += sold;
                    if (def.billing == 1) {
                        // Member visits: each is a slice of the monthly fee, collected on the 1st.
                        const double value = sold * ps.price / kVisitsPerMember;
                        dues[i] += value;
                        if (def.taxable) duesTax[i] += value * d.economy.salesTax;
                    } else if (def.billing == 2) {
                        // Deals: interest today becomes a signed deal that closes (or not) weeks later.
                        b.dealCarry += sold;
                        while (b.dealCarry >= 1.0) {
                            b.dealCarry -= 1.0;
                            PendingDeal deal;
                            deal.product = static_cast<int>(p);
                            deal.closes = today + 25 + static_cast<int>(typeRng.uniform() * 50.0);
                            deal.amount = toCents(ps.price);
                            deal.succeeds = typeRng.chance(kDealSuccess);
                            b.deals.push_back(deal);
                        }
                    } else {
                        revenue[i] += sold * ps.price;
                        if (def.taxable) tax[i] += sold * ps.price * d.economy.salesTax;
                    }
                }
            }
        }

        for (size_t i = 0; i < members.size(); ++i) {
            Business& b = world.businesses[static_cast<size_t>(members[i])];
            const Money rev = toCents(revenue[i]);
            const Money tx = toCents(tax[i]);
            const Money duesRev = toCents(dues[i]);
            const Money duesTx = toCents(duesTax[i]);
            if (duesRev > 0) {
                // Membership revenue is earned every day; the cash arrives on the 1st.
                b.ledger.post(today, "Dues earned", {{Account::Receivables, duesRev + duesTx}, {Account::Revenue, -duesRev}, {Account::SalesTaxPayable, -duesTx}});
                if (b.playerOwned) world.unlock("first_sale");
            }
            if (rev > 0) {
                // Card payments land in the bank; notes and coins stay in the till until someone deposits them.
                const Money card = b.acceptsCards ? toCents(toDollars(rev + tx) * d.economy.cardShare) : 0;
                const Money notes = rev + tx - card;
                b.ledger.post(today, "Sales", {{Account::Cash, card}, {Account::CashOnHand, notes}, {Account::Revenue, -rev}, {Account::SalesTaxPayable, -tx}});
                const Money fees = toCents(toDollars(card) * d.economy.cardFee);
                b.ledger.post(today, "Card fees", {{Account::Fees, fees}, {Account::Cash, -fees}});
                world.noteBudgetSpend(b, BudgetOverhead, fees);
                if (b.playerOwned) world.unlock("first_sale");
            }
            const Money sc = toCents(stockCogs[i]);
            b.ledger.post(today, "Cost of goods sold", {{Account::CostOfGoods, sc}, {Account::Inventory, -sc}});
            const Money vc = toCents(serviceCogs[i]);
            b.ledger.post(today, "Service supplies", {{Account::CostOfGoods, vc}, {Account::Cash, -vc}});
            world.noteBudgetSpend(b, BudgetStock, vc);
        }
    }

    // ---- End of day: costs, stock, reputation ----------------------------------------

    // The till: deposits by whoever is in charge of them, and the risk of keeping cash around.
    void handleTill(Business& b) {
        const int weekday = weekdayOf(today);
        auto deposit = [&](const std::string& memo) {
            const Money till = b.ledger.raw(Account::CashOnHand);
            if (till <= 0) return;
            b.ledger.post(today, memo, {{Account::Cash, till}, {Account::CashOnHand, -till}});
            b.lastDeposit = today;
        };
        if (!b.playerOwned) {
            deposit("Bank deposit");
            return;
        }
        if (dayOfMonthOf(today) == 1) {
            if (b.acceptsCards) world.payFromBusiness(b, toCents(d.economy.cardTerminalMonthly), Account::Fees, "Card terminal service");
            if (b.cashMode == CashByGuards) world.payFromBusiness(b, toCents(d.economy.armoredMonthly), Account::Fees, "Armored cash pickup");
        }
        if (b.cashMode == CashByGuards && (weekday == 0 || weekday == 3)) {
            deposit("Armored pickup to the bank");
        } else if (b.cashMode == CashByStaff && b.state == BizState::Open && !b.staff.empty()) {
            const Money till = b.ledger.raw(Account::CashOnHand);
            bool shady = false;
            for (Id pid : b.staff) shady = shady || world.people[static_cast<size_t>(pid)].redFlag;
            // Most nights the deposit arrives. Sometimes an envelope does not.
            const double careful = (world.upgradeEffect(b, "pos") > 0 ? 0.5 : 1.0) * (world.hasSupport(b, "bookkeeper") ? 0.5 : 1.0);
            if (till > 0 && rng.chance((shady ? 0.02 : 0.003) * careful)) {
                const Money lost = toCents(toDollars(till) * rng.range(0.3, 1.0));
                b.ledger.post(today, "Deposit went missing", {{Account::OtherExpense, lost}, {Account::CashOnHand, -lost}});
                b.tillLostTotal += lost;
                world.addInbox("note", b.name + ": a deposit went missing",
                               formatMoney(lost) + " never reached the bank. Staff deposits are convenient, but someone always has the envelope." +
                                   (shady ? " One of your staff has a past a background check would have shown." : ""),
                               {}, 0, today);
            }
            deposit("Staff deposit");
        }
        // A full till invites trouble, more so in rough, cheap districts.
        const Money till = b.ledger.raw(Account::CashOnHand);
        if (till > toCents(300.0)) {
            const double rough = 2.0 - std::min(1.5, d.districts[static_cast<size_t>(b.district)].rentMult);
            if (rng.chance(0.0008 * std::sqrt(toDollars(till) / 300.0) * rough)) {
                const Money lost = toCents(toDollars(till) * rng.range(0.4, 1.0));
                b.ledger.post(today, "Break-in: cash stolen", {{Account::OtherExpense, lost}, {Account::CashOnHand, -lost}});
                b.tillLostTotal += lost;
                world.addInbox("note", b.name + ": break-in overnight",
                               "Someone broke in and took " + formatMoney(lost) + " from the till. Cash that sits in the shop is at risk; deposits or an armored pickup keep it small.",
                               {}, 0, today);
                world.addNews("City", "Police are investigating an overnight break-in at " + b.name + " in " + d.districts[static_cast<size_t>(b.district)].name + ".");
            }
        }
    }

    void settleBusiness(Business& b) {
        if (!isActive(b)) return;
        world.rollBudgetMonth(b);
        if (b.playerOwned) {
            world.settleAssets(b, rng);
            world.settleUpgrades(b);
        }
        handleTill(b);
        const BusinessTypeDef& t = d.types[static_cast<size_t>(b.type)];
        const int weekday = weekdayOf(today);
        const int dom = dayOfMonthOf(today);
        const int assistantRole = d.roleIndex("assistant");

        // Membership dues earned last month are collected on the 1st.
        const Money due = b.ledger.raw(Account::Receivables);
        if (dom == 1 && due > 0) {
            b.ledger.post(today, "Monthly dues collected", {{Account::Cash, due}, {Account::Receivables, -due}});
            const Money fees = toCents(toDollars(due) * d.economy.cardShare * d.economy.cardFee);
            b.ledger.post(today, "Card fees", {{Account::Fees, fees}, {Account::Cash, -fees}});
        }
        // Deals that reach closing day pay their commission, or fall through.
        if (!b.deals.empty()) {
            std::vector<PendingDeal> open;
            for (const PendingDeal& deal : b.deals) {
                if (deal.closes > today) {
                    open.push_back(deal);
                    continue;
                }
                const std::string& what = t.products[static_cast<size_t>(deal.product)].name;
                if (deal.succeeds) {
                    b.ledger.post(today, "Deal closed: " + what, {{Account::Cash, deal.amount}, {Account::Revenue, -deal.amount}});
                    if (b.playerOwned) {
                        world.unlock("first_sale");
                        alerts.push_back(b.name + " closed a deal: " + formatMoney(deal.amount) + " (" + what + ").");
                    }
                } else if (b.playerOwned) {
                    alerts.push_back("A deal at " + b.name + " fell through at closing (" + what + ").");
                }
            }
            b.deals = open;
        }

        // Wages accrue for scheduled hours; cash goes out every other Friday.
        Money wages = 0;
        const bool strike = b.strikeUntil >= today;
        for (Id pid : b.staff) {
            const Employee& e = world.people[static_cast<size_t>(pid)];
            int hours = e.shifts[static_cast<size_t>(weekday)].hours();
            if (e.role == assistantRole) hours = weekday < 5 ? 8 : 0;
            if (strike || e.absentDay == today) hours = 0;
            // Night hours (22:00 to 06:00) pay 15% more.
            const Shift& sh = e.shifts[static_cast<size_t>(weekday)];
            const int night = hours > 0 ? std::max(0, std::min<int>(sh.end, 6) - sh.start) + std::max(0, sh.end - std::max<int>(sh.start, 22)) : 0;
            wages += toCents((hours + 0.15 * night) * e.wage * (1.0 + d.economy.payrollLoad));
            if (!strike) wages += toCents(e.terms.benefitsPerDay(world.weeklyHours(e)));
        }
        b.ledger.post(today, "Wages earned", {{Account::Wages, wages}, {Account::WagesPayable, -wages}});
        world.noteBudgetSpend(b, BudgetWages, wages);
        if (weekday == 4 && ((today - world.startDay) / 7) % 2 == 0) {
            const Money owed = b.ledger.balance(Account::WagesPayable);
            if (owed > 0) {
                if (b.ledger.cash() < owed) world.drawCredit(b, owed - b.ledger.cash());
                b.ledger.post(today, "Payroll", {{Account::WagesPayable, owed}, {Account::Cash, -owed}});
            }
        }

        world.payFromBusiness(b, toCents(t.utilitiesPerSqftYear * world.spaces[static_cast<size_t>(b.space)].sqft / 365.0), Account::Utilities, "Utilities");

        const Money netEquipment = b.ledger.balance(Account::Equipment) - b.ledger.balance(Account::AccumulatedDepreciation);
        const Money dep = std::min<Money>(netEquipment, b.kitCost / (8 * 365));
        b.ledger.post(today, "Depreciation", {{Account::Depreciation, dep}, {Account::AccumulatedDepreciation, -dep}});

        // Advertising builds awareness, which decays without it.
        std::vector<AdCampaign> stillRunning;
        for (const AdCampaign& ad : b.ads) {
            if (ad.endDay < today) continue;
            const AdChannelDef& c = d.adChannels[static_cast<size_t>(ad.channel)];
            if (world.budgetBlocks(b, BudgetMarketing, ad.perDay)) {
                // Over the marketing budget: the ad sits out today, and stays booked.
                if (ad.endDay > today) stillRunning.push_back(ad);
                continue;
            }
            world.payFromBusiness(b, ad.perDay, Account::Marketing, "Advertising: " + c.name);
            const AdReach reach = world.adReach(b, ad.channel, ad.segMask, ad.ageMask, ad.genderMask);
            for (size_t s = 0; s < d.segments.size(); ++s) {
                const double gain = reach.perHundred[s] * toDollars(ad.perDay) / 100.0;
                b.awareness[s] = std::min(0.95, b.awareness[s] + gain * (1.0 - b.awareness[s]));
            }
            if (ad.endDay > today) stillRunning.push_back(ad);
        }
        b.ads = stillRunning;

        if (dom == 1) {
            world.payFromBusiness(b, b.monthlyRent, Account::Rent, "Rent");
            if (b.space >= 0 && world.spaces[static_cast<size_t>(b.space)].landlord == kPlayerLandlord) {
                world.player.ledger.post(today, "Rent from " + b.name, {{Account::Cash, b.monthlyRent}, {Account::Revenue, -b.monthlyRent}});
            }
            // Certified staff (first aid, safe lifting, responsible serving) lower the premium.
            world.payFromBusiness(b, toCents(t.insurancePerMonth * (1.0 - world.certEffect(b, "insurance"))), Account::Insurance, "Insurance");
        }
        if (dom == 20) {
            const Money salesTax = b.ledger.balance(Account::SalesTaxPayable);
            if (salesTax > 0) {
                if (b.ledger.cash() < salesTax) world.drawCredit(b, salesTax - b.ledger.cash());
                b.ledger.post(today, "Sales tax remitted", {{Account::SalesTaxPayable, salesTax}, {Account::Cash, -salesTax}});
            }
        }

        // Stock: spoilage, then reorder by the standing rules.
        for (size_t p = 0; p < b.products.size(); ++p) {
            const ProductDef& def = t.products[p];
            ProductState& ps = b.products[p];
            if (!def.stocked) continue;
            double spoiled = 0;
            double spoiledUnits = 0;
            for (StockLot& lot : ps.lots) {
                if (lot.expires <= today + 1) {
                    spoiled += lot.qty * lot.unitCost;
                    spoiledUnits += lot.qty;
                    lot.qty = 0;
                }
            }
            ps.spoiledToday = spoiledUnits;
            if (b.state == BizState::Open) {
                const double wanted = ps.soldToday + ps.lostToday;
                ps.avgDaily = ps.avgDaily <= 0 ? wanted : 0.85 * ps.avgDaily + 0.15 * wanted;
            }
            ps.lots.erase(std::remove_if(ps.lots.begin(), ps.lots.end(), [](const StockLot& l) { return l.qty <= 1e-9; }), ps.lots.end());
            if (b.playerOwned) {
                // Food safety training, inventory software, cold storage and an operations manager all cut waste.
                const double cut = world.certEffect(b, "spoilage") + world.upgradeEffect(b, "inventory") + world.upgradeEffect(b, "storage", true) +
                                   (world.hasSupport(b, "manager") ? 0.15 : 0.0);
                spoiled *= 1.0 - std::min(0.6, cut);
            }
            const Money waste = toCents(spoiled);
            b.ledger.post(today, "Spoilage: " + def.name, {{Account::Spoilage, waste}, {Account::Inventory, -waste}});
            if (ps.ruleMode == 1) {
                if (ps.stock() + ps.onOrder <= ps.reorderPoint && ps.orderUpTo > 0) {
                    const double qty = ps.orderUpTo - ps.stock() - ps.onOrder;
                    const Money cost = toCents(qty * world.supplierUnitCost(b, static_cast<int>(p), world.supplierFor(b, static_cast<int>(p))));
                    if (!world.budgetBlocks(b, BudgetStock, cost) && world.stockFits(b, cost))
                        world.placeOrder(b, static_cast<int>(p), qty);
                }
            } else if (ps.ruleMode == 2 && today - ps.lastOrder >= ps.everyDays) {
                // Enough to last until the delivery after next, with a 15% cushion.
                const int lead = std::max(1, d.suppliers[static_cast<size_t>(world.supplierFor(b, static_cast<int>(p)))].leadDays);
                const double need = ps.avgDaily * (ps.everyDays + lead) * 1.15 - ps.stock() - ps.onOrder;
                const Money needCost = toCents(need * world.supplierUnitCost(b, static_cast<int>(p), world.supplierFor(b, static_cast<int>(p))));
                if (need >= 1.0 && !world.budgetBlocks(b, BudgetStock, needCost) && world.stockFits(b, needCost))
                    world.placeOrder(b, static_cast<int>(p), need);
                else ps.lastOrder = today;
            }
        }

        if (b.state == BizState::Open) {
            updateCustomersView(b);
            wearAndFixtures(b);
        }

        // Weekly books, owed every Sunday night.
        if (weekday == 6 && b.playerOwned && b.state == BizState::Open) {
            const bool inHouse = world.hasSupport(b, "bookkeeper");
            bool software = false;
            for (const UpgradeState& u : b.upgrades) software = software || (d.upgrades[static_cast<size_t>(u.def)].effect == "books" && u.readyDay <= today);
            if (b.accountingService) {
                const Money fee = toCents(d.economy.accountingServiceWeekly);
                world.payFromBusiness(b, fee, Account::Fees, "Accounting service");
                // If you own a bookkeeping practice, it does the work and keeps the fee.
                for (Business& firm : world.businesses) {
                    if (firm.playerOwned && firm.state == BizState::Open && d.types[static_cast<size_t>(firm.type)].id == "accounting" && firm.id != b.id) {
                        firm.ledger.post(today, "Bookkeeping for " + b.name, {{Account::Cash, fee}, {Account::Revenue, -fee}});
                        break;
                    }
                }
            } else if (inHouse) {
                // The bookkeeper files them.
            } else if (software && !b.booksDone) {
                // Bank feeds sort most of it; now and then a miscoded item costs a small penalty.
                if (rng.chance(0.08)) world.payFromBusiness(b, toCents(d.economy.lateBooksFee * 0.5), Account::Fees, "Books: a miscoded item corrected");
            } else if (!b.booksDone) {
                world.payFromBusiness(b, toCents(d.economy.lateBooksFee), Account::Fees, "Late filing and payroll penalties");
                for (Id pid : b.staff) {
                    Employee& e = world.people[static_cast<size_t>(pid)];
                    e.morale = std::max(0.0, e.morale - 0.08);
                }
                world.addInbox("note", b.name + ": the books were not done",
                               "Nobody did this week's books and payroll, so you paid a late fee and staff were paid late. "
                               "Do them yourself, give them to an assistant, or sign up for an accounting service.",
                               {}, 0, today);
            }
            b.booksDone = false;
            b.books.open = false;
        }

        // Income tax at each quarter end on profit since the last settlement, with losses carried forward.
        if (isQuarterEnd(today)) {
            const Money lifetime = b.ledger.lifetimeProfit();
            b.taxCarry += lifetime - b.profitAtLastTax;
            b.profitAtLastTax = lifetime;
            if (b.taxCarry > 0) {
                const Money taxDue = toCents(toDollars(b.taxCarry) * d.economy.corporateTax);
                world.payFromBusiness(b, taxDue, Account::IncomeTax, "Quarterly income tax");
                b.profitAtLastTax -= taxDue; // the tax itself is not taxable profit
                b.taxCarry = 0;
            }
            if (b.playerOwned) world.settleInvestors(b);
        }

        // AI owners renew permits a week before they lapse.
        if (!b.playerOwned) {
            for (PermitState& ps : b.permits) {
                if (!ps.pending && ps.expires - today <= 7) {
                    const PermitDef& pd = d.permits[static_cast<size_t>(ps.permit)];
                    world.payFromBusiness(b, toCents(pd.cost), Account::Permits, "Permit renewal: " + pd.name);
                    ps.expires = std::max(ps.expires, today + 1) + pd.validDays;
                }
            }
        }

        // Permit reminders for the player.
        if (b.playerOwned) {
            for (size_t slot = 0; slot < b.permits.size(); ++slot) {
                PermitState& ps = b.permits[slot];
                if (ps.pending) continue;
                const int left = ps.expires - today;
                if (left <= 14 && left > 0 && (ps.remindedOn < 0 || today - ps.remindedOn > 14)) {
                    ps.remindedOn = today;
                    world.addInbox("note", b.name + ": permit expiring",
                                   d.permits[static_cast<size_t>(ps.permit)].name + " expires on " + formatDay(ps.expires) +
                                       ". Renew it or the business must close.",
                                   {}, 0, today);
                }
                if (left == 0) {
                    world.addNews("Inspections", b.name + " was closed by an inspector: " + d.permits[static_cast<size_t>(ps.permit)].name + " lapsed.");
                }
            }
        }
    }

    // Equipment wears with use; signs and displays fade and keep drawing attention while they last.
    void wearAndFixtures(Business& b) {
        const DayStats& st = stats[static_cast<size_t>(b.id)];
        const BusinessTypeDef& t = d.types[static_cast<size_t>(b.type)];
        const double ticket = std::max(1.0, sim::revenuePerVisit(world, b));
        const double typicalVisits = std::max(1.0, t.typicalRevenue / 365.0 / ticket);
        const double use = std::min(2.0, st.served / typicalVisits);
        b.kitCondition = std::max(0.0, b.kitCondition - (0.08 + 0.08 * use) / 365.0);
        for (FixtureState& f : b.fixtures) {
            const FixtureDef& fd = d.fixtures[static_cast<size_t>(f.fixture)];
            f.condition = std::max(0.0, f.condition - fd.wear / 365.0);
            if (fd.awareness > 0) {
                for (size_t s = 0; s < d.segments.size(); ++s) {
                    b.awareness[s] = std::min(0.95, b.awareness[s] + fd.awareness * f.condition * (1.0 - b.awareness[s]));
                }
            }
        }
        if (b.playerOwned && !b.wearWarned && b.kitCondition < 0.5) {
            b.wearWarned = true;
            world.addInbox("note", b.name + ": the place is looking worn",
                           "Equipment and decor are at " + std::to_string(static_cast<int>(b.kitCondition * 100)) +
                               "% condition and customers notice. Repairs or a renovation on the business page bring it back.",
                           {}, 0, today);
        }
        // AI owners repair when it gets bad and they can afford it.
        if (!b.playerOwned && b.kitCondition < 0.45) {
            const Money cost = world.repairCost(b, b.kitCondition < 0.3);
            if (b.ledger.cash() > cost * 3) {
                world.payFromBusiness(b, cost, Account::OtherExpense, "Repairs and maintenance", BudgetUpkeep);
                b.kitCondition = b.kitCondition < 0.3 ? 1.0 : std::min(1.0, b.kitCondition + 0.35);
            }
        }
    }

    void updateCustomersView(Business& b) {
        DayStats& st = stats[static_cast<size_t>(b.id)];
        const double served = st.served;
        const double ratio = st.demand > 0 ? served / st.demand : 1.0;
        if (st.demand > 0) b.service = 0.85 * b.service + 0.15 * ratio;
        const double quality = world.storeQuality(b);
        const double basket = sim::basketIndex(world, b);
        const double volume = std::min(1.0, served / 30.0);
        for (size_t s = 0; s < d.segments.size(); ++s) {
            const double experience = 0.4 * quality + 0.35 * ratio + 0.25 * sim::priceFit(basket, d.segments[s]);
            const double share = served > 0 ? servedBySegment[static_cast<size_t>(b.id)][s] / served : 0.0;
            if (served > 0) b.customerMix[s] = 0.93 * b.customerMix[s] + 0.07 * share;
            const double speed = d.economy.reputationSpeed * std::min(1.0, servedBySegment[static_cast<size_t>(b.id)][s] / 10.0);
            b.reputation[s] += speed * (experience - b.reputation[s]);
            const double gain = d.economy.wordOfMouth * b.reputation[s] * volume * (0.5 + share) * (1.0 - b.awareness[s]);
            b.awareness[s] = clampValue(b.awareness[s] + gain - d.economy.awarenessDecay * 0.5 * b.awareness[s], 0.02, 0.95);
        }

        // Reviews come from real experiences: queues and stockouts show up the next day.
        b.reviewCarry += served * d.economy.reviewRate;
        const double lostStockShare = st.served > 0 ? st.lostStockUnits / (st.served + 1.0) : 0.0;
        while (b.reviewCarry >= 1.0) {
            b.reviewCarry -= 1.0;
            std::vector<double> weights;
            for (size_t s = 0; s < d.segments.size(); ++s) weights.push_back(servedBySegment[static_cast<size_t>(b.id)][s]);
            double total = 0;
            for (double w : weights) total += w;
            int seg = 0;
            if (total > 0) {
                double roll = rng.uniform() * total;
                for (size_t s = 0; s < weights.size(); ++s) {
                    roll -= weights[s];
                    if (roll < 0) {
                        seg = static_cast<int>(s);
                        break;
                    }
                }
            }
            const double fit = sim::priceFit(basket, d.segments[static_cast<size_t>(seg)]);
            const double experience = 0.4 * quality + 0.35 * ratio + 0.25 * fit - 0.3 * lostStockShare + 0.12 * rng.gaussian();
            Review r;
            r.day = today;
            r.segment = seg;
            r.stars = clampValue(static_cast<int>(std::lround(1.0 + 4.0 * clampValue((experience - 0.2) / 0.6, 0.0, 1.0))), 1, 5);
            r.text = reviewText(r.stars, ratio, fit, quality, lostStockShare);
            b.reviews.push_back(r);
            ++b.reviewCount;
            // Strong opinions end up on social media, especially about your places.
            if (r.stars == 1 || r.stars == 5) {
                Rng pr(mixSeed(world.seed, static_cast<std::uint64_t>(today), static_cast<std::uint64_t>(b.id) * 31u + static_cast<std::uint64_t>(b.reviewCount)));
                if (pr.chance(b.playerOwned ? 0.4 : 0.03)) {
                    // Vary the opener so the feed does not read like one post repeated.
                    const std::string place = b.name + " in " + d.districts[static_cast<size_t>(b.district)].name;
                    static const char* const kLove[] = {"Shout-out to ", "New favourite spot: ", "Can't say enough about ", "If you're nearby, go to ", "Five stars for "};
                    static const char* const kHate[] = {"Avoid ", "Not going back to ", "Save your money and skip ", "One star for "};
                    const bool love = r.stars == 5;
                    const int n = love ? 5 : 4;
                    const int pick = clampValue(static_cast<int>(pr.range(0.0, static_cast<double>(n))), 0, n - 1);
                    world.addPost(b.playerOwned ? "Your business" : "Reviews", std::string(love ? kLove[pick] : kHate[pick]) + place + ". " + r.text,
                                  r.stars == 1 ? 3 : 2);
                }
            }
            if (b.playerOwned && r.stars == 5) world.unlock("five_star");
        }
        if (b.reviews.size() > 60) b.reviews.erase(b.reviews.begin(), b.reviews.begin() + static_cast<std::ptrdiff_t>(b.reviews.size() - 60));
    }

    std::string reviewText(int stars, double servedRatio, double fit, double quality, double stockout) {
        if (servedRatio < 0.8) return stars <= 2 ? "Waited forever and gave up. Not enough staff." : "Good once you get served, but the queue was long.";
        if (stockout > 0.15) return stars <= 2 ? "Half the things I wanted were sold out." : "Nice place, but they keep running out of things.";
        if (fit < 0.3) return stars <= 3 ? "Way too expensive for what you get." : "Pricey, but worth it.";
        if (quality > 0.7) return stars >= 4 ? "Top quality, you can tell they care." : "Nice setup, but the experience was uneven.";
        if (stars >= 5) return "Great value and friendly staff. Will be back.";
        if (stars == 4) return "Solid, no complaints.";
        if (stars == 3) return "It was fine. Nothing special.";
        return "Disappointing visit.";
    }

    // ---- Loans and banks ---------------------------------------------------------------

    Ledger& ledgerFor(const Loan& l) {
        if (l.borrowerBusiness == kNoId) return world.player.ledger;
        return world.businesses[static_cast<size_t>(l.borrowerBusiness)].ledger;
    }

    // A payment the player owes was missed: escalating notices and consequences.
    void missedPayment(Loan& l, Money due) {
        ++l.notices;
        const Money fee = std::max<Money>(toCents(35.0), toCents(toDollars(due) * 0.05));
        ledgerFor(l).post(today, "Late payment fee", {{Account::Fees, fee}, {Account::LoansPayable, -fee}});
        l.balance += fee;
        const std::string& bank = d.banks[static_cast<size_t>(l.bank)].name;
        ++world.player.latePayments;
        if (static_cast<size_t>(l.bank) < world.player.bankTrust.size()) {
            world.player.bankTrust[static_cast<size_t>(l.bank)] = std::max(0.0, world.player.bankTrust[static_cast<size_t>(l.bank)] - 15.0);
        }
        if (l.notices == 1) {
            world.player.creditScore = std::max(300, world.player.creditScore - 30);
            world.addInbox("note", "Payment reminder from " + bank,
                           "A payment of " + formatMoney(due) + " on your " + l.purpose + " was missed. A " + formatMoney(fee) +
                               " late fee was added and your credit score dropped. Put money in the account before next month.",
                           {}, 0, today);
        } else if (l.notices == 2) {
            world.player.creditScore = std::max(300, world.player.creditScore - 50);
            world.addInbox("note", "FINAL NOTICE from " + bank,
                           "Second missed payment on your " + l.purpose + ". One more and the account goes to collections and is frozen.",
                           {}, 0, today);
        } else {
            world.player.creditScore = std::max(300, world.player.creditScore - 100);
            l.frozen = true;
            world.addInbox("note", "Sent to collections: " + l.purpose,
                           bank + " froze the account and passed it to a collection agency. Your credit score fell sharply; "
                                  "other banks will see it. Paying it off restores the account over time.",
                           {}, 0, today);
            if (l.notices == 3) world.addNews("Business", "Collection agencies are chasing a local entrepreneur over a " + l.purpose + ".");
        }
    }

    void settleLoans() {
        const int dom = dayOfMonthOf(today);
        for (Loan& l : world.loans) {
            if (l.closed) continue;
            Business* owner = l.borrowerBusiness == kNoId ? nullptr : world.findBusiness(l.borrowerBusiness);
            if (owner && owner->state == BizState::Bankrupt) continue;
            Ledger& ledger = ledgerFor(l);
            const bool playerOwes = l.borrowerBusiness == kNoId || l.guaranteed || (owner && owner->playerOwned);
            if (l.creditLine) {
                if (dom == 1 && l.balance > 0) {
                    const Money interest = toCents(toDollars(l.balance) * l.rate / 12.0);
                    ledger.post(today, l.card ? "Card interest" : "Credit line interest", {{Account::Interest, interest}, {Account::LoansPayable, -interest}});
                    l.balance += interest;
                    if (playerOwes) {
                        // Monthly statement: cards want 3% (at least $25); the starter line repays over its term.
                        Money minimum = interest;
                        if (l.card) minimum = std::max<Money>(toCents(25.0), l.balance * 3 / 100);
                        else if (l.termMonths > 0) minimum = interest + l.balance / l.termMonths;
                        l.minimumDue = std::min(minimum, l.balance);
                        l.dueDay = today + 21;
                    }
                }
                if (playerOwes && l.dueDay == today && l.minimumDue > 0) {
                    if (ledger.cash() >= l.minimumDue) {
                        ledger.post(today, l.card ? "Card payment" : "Credit line payment", {{Account::LoansPayable, l.minimumDue}, {Account::Cash, -l.minimumDue}});
                        l.balance -= l.minimumDue;
                        l.notices = 0;
                    } else {
                        missedPayment(l, l.minimumDue);
                    }
                    l.minimumDue = 0;
                }
                // AI owners pay down their line when cash is comfortable.
                if (owner && !owner->playerOwned && l.balance > 0) {
                    const Money spare = ledger.cash() - owner->monthlyRent * 2;
                    const Money pay = std::min(spare, l.balance);
                    if (pay > 0) {
                        ledger.post(today, "Credit line repayment", {{Account::LoansPayable, pay}, {Account::Cash, -pay}});
                        l.balance -= pay;
                    }
                }
                continue;
            }
            if (today < l.nextDue) continue;
            const Money interest = toCents(toDollars(l.balance) * l.rate / 12.0);
            const Money principal = std::min(l.balance, std::max<Money>(0, l.payment - interest));
            const Money due = interest + principal;
            if (ledger.cash() < due) {
                if (owner) world.drawCredit(*owner, due - ledger.cash());
                else world.drawPersonalCredit(due - ledger.cash());
            }
            if (ledger.cash() >= due) {
                ledger.post(today, "Loan payment", {{Account::Interest, interest}, {Account::LoansPayable, principal}, {Account::Cash, -due}});
                l.balance -= principal;
                l.notices = 0;
                if (l.balance <= 0) {
                    l.closed = true;
                    if (playerOwes) {
                        world.unlock("loan_repaid");
                        if (static_cast<size_t>(l.bank) < world.player.bankTrust.size()) world.player.bankTrust[static_cast<size_t>(l.bank)] += 10.0;
                    }
                }
            } else if (playerOwes) {
                missedPayment(l, due);
            } else {
                const Money fee = toCents(toDollars(due) * 0.05);
                ledger.post(today, "Late payment fee", {{Account::Fees, fee}, {Account::LoansPayable, -fee}});
                l.balance += fee;
                ++l.missed;
            }
            l.nextDue = today + 30;
        }
        // Banks warm to customers who keep money with them and pay on time.
        if (dom == 1) {
            const double deposits = toDollars(world.player.ledger.cash());
            for (size_t bk = 0; bk < world.player.bankTrust.size(); ++bk) {
                bool customer = false;
                bool troubled = false;
                for (const Loan& l : world.loans) {
                    if (l.closed || static_cast<size_t>(l.bank) != bk) continue;
                    const Business* lo = l.borrowerBusiness == kNoId ? nullptr : world.findBusiness(l.borrowerBusiness);
                    if (l.borrowerBusiness != kNoId && !(lo && lo->playerOwned)) continue;
                    customer = true;
                    troubled = troubled || l.notices > 0;
                }
                double& tr = world.player.bankTrust[bk];
                if (customer && !troubled) tr += 2.0 + std::min(3.0, deposits / 20000.0);
                tr = clampValue(tr, 0.0, 100.0);
            }
        }
    }

    void decideApplications() {
        std::vector<LoanApplication> pending;
        for (const LoanApplication& a : world.applications) {
            if (a.submitted > today) {
                pending.push_back(a);
                continue;
            }
            std::string outcome;
            world.decideApplication(a, outcome);
        }
        world.applications = pending;
        std::vector<BankCooldown> live;
        for (const BankCooldown& c : world.bankCooldowns) {
            if (c.until > today) live.push_back(c);
        }
        world.bankCooldowns = live;
    }

    // ---- Staff --------------------------------------------------------------------------

    void updateStaff() {
        const int weekday = weekdayOf(today);
        for (Employee& e : world.people) {
            if (!e.active) continue;
            if (e.employer == kNoId) {
                // Out of work: people slowly lower their expectations.
                e.morale = std::min(0.8, e.morale + 0.01);
                continue;
            }
            Business& b = world.businesses[static_cast<size_t>(e.employer)];
            const Shift& sh = e.shifts[static_cast<size_t>(weekday)];
            if (sh.works() && b.state == BizState::Open) {
                e.fatigue += 0.02 + std::max(0, sh.hours() - 8) * 0.04;
                ++e.streak;
                if (e.streak > 5) e.fatigue += 0.04;
                e.skill = std::min(0.99, e.skill + 0.0004 * (1.0 - e.skill));
            } else {
                e.fatigue -= 0.2;
                e.streak = 0;
            }
            e.fatigue = clampValue(e.fatigue, 0.0, 1.0);
            double rep = 0;
            for (size_t s = 0; s < d.segments.size(); ++s) rep += b.reputation[s];
            rep /= static_cast<double>(d.segments.size());
            JobTerms current = e.terms;
            current.wage = e.wage;
            const double deal = world.offerScore(e, current);
            const double weekly = world.weeklyHours(e);
            double target = 0.55 + 0.3 * clampValue(deal, -1.0, 1.0) - 0.35 * e.fatigue + 0.1 * (rep - 0.5);
            if (weekly > current.maxHoursWeek) target -= 0.02 * (weekly - current.maxHoursWeek);
            if (current.weekendsOff && (e.shifts[5].works() || e.shifts[6].works())) target -= 0.15;
            if (b.unionized) target += 0.04;
            if (b.strikeUntil >= today) target -= 0.1;
            target += 0.06 * (e.trait[TraitTeamwork] - 0.5);
            e.morale = clampValue(e.morale + 0.08 * (target - e.morale), 0.0, 1.0);
            if (e.morale > 0.6) e.loyalty = std::min(1.0, e.loyalty + 0.0015);
            else if (e.morale < 0.4) e.loyalty = std::max(0.0, e.loyalty - 0.004);
            // The player learns what their people are really like by working with them.
            e.shownLo = std::min(e.skill, e.shownLo + 0.01);
            e.shownHi = std::max(e.skill, e.shownHi - 0.01);

            if (world.staffDay(b, e, sh.works() && b.state == BizState::Open && e.trainingUntil < today, rng)) {
                if (!b.playerOwned) world.scheduleStaff(b);
                continue;
            }
            if (rng.chance(std::max(0.0, 0.35 - e.morale) * 0.06 * (e.temp ? 0.3 : 1.0))) {
                b.staff.erase(std::remove(b.staff.begin(), b.staff.end(), e.id), b.staff.end());
                if (b.playerOwned) {
                    world.addInbox("note", e.name + " quit", e.name + " left " + b.name + ". Morale was too low (pay, hours or fatigue).", {}, 0, today);
                }
                e.employer = kNoId;
                e.shifts.fill(Shift());
                e.morale = 0.5;
                if (!b.playerOwned) world.scheduleStaff(b);
                continue;
            }
        }
    }

    void refreshLabourMarket() {
        // People move to the city and finish training, so every role keeps a pool of job seekers.
        std::vector<int> seekers(d.roles.size(), 0);
        for (const Employee& e : world.people) {
            if (e.active && e.employer == kNoId && e.candidateFor == kNoId) ++seekers[static_cast<size_t>(e.role)];
        }
        for (size_t r = 0; r < d.roles.size(); ++r) {
            for (int n = seekers[r]; n < 12; ++n) world.generatePerson(rng, static_cast<int>(r), 0.0);
        }
    }

    void generateCandidates() {
        for (Business& b : world.businesses) {
            if (!b.playerOwned) continue;
            for (Id pid : b.candidates) {
                Employee& e = world.people[static_cast<size_t>(pid)];
                if (e.employer == kNoId && e.candidateFor == b.id && rng.chance(0.25)) e.candidateFor = kNoId; // found other work
            }
            b.candidates.erase(std::remove_if(b.candidates.begin(), b.candidates.end(),
                                              [&](Id pid) { return world.people[static_cast<size_t>(pid)].candidateFor != b.id; }),
                               b.candidates.end());
        }
        for (const JobPosting& post : world.postings) {
            Business* b = world.findBusiness(post.business);
            if (!b) continue;
            int found = 0;
            for (Employee& e : world.people) {
                if (found >= d.economy.candidatesPerPosting / 2) break;
                if (e.active && e.employer == kNoId && e.candidateFor == kNoId && e.role == post.role && rng.chance(0.3)) {
                    e.candidateFor = b->id;
                    e.patience = 2 + static_cast<int>(std::round(e.trait[TraitFlexibility] * 2.0));
                    e.lastAnswer.clear();
                    b->candidates.push_back(e.id);
                    ++found;
                }
            }
            while (found < d.economy.candidatesPerPosting) {
                const Id pid = world.generatePerson(rng, post.role, 0.0);
                world.people[static_cast<size_t>(pid)].candidateFor = b->id;
                b->candidates.push_back(pid);
                ++found;
            }
            world.addInbox("note", std::to_string(found) + " people applied to " + b->name,
                           "Candidates for the " + d.roles[static_cast<size_t>(post.role)].name + " job are on the Staff screen. "
                           "Interviews narrow down their real skill.",
                           {}, 0, today);
        }
        world.postings.clear();
    }

    // ---- AI owners ----------------------------------------------------------------------

    void aiDecide(Business& b) {
        const BusinessTypeDef& t = d.types[static_cast<size_t>(b.type)];
        // Every Monday the owner rebuilds the schedule for the demand they now expect,
        // hiring or letting someone go when the crew no longer fits.
        if (weekdayOf(today) == 0) {
            const int role = d.roleIndex(t.staffRole);
            int crew = 0;
            for (Id pid : b.staff) crew += world.people[static_cast<size_t>(pid)].role == role ? 1 : 0;
            const int need = world.shiftsNeeded(b);
            if (need > crew * 5) {
                if (!hireFor(b, role)) world.scheduleStaff(b);
            } else if (crew > 2 && need <= (crew - 1) * 4) {
                trimStaff(b);
            } else {
                world.scheduleStaff(b);
            }
        }
        if (today - b.lastAiMove < 7 || b.history.size() < 14) return;
        double rev7 = 0, rev28 = 0, demand7 = 0, lost7 = 0, cogs28 = 0;
        const size_t n = b.history.size();
        const size_t span28 = std::min<size_t>(28, n);
        for (size_t i = n - span28; i < n; ++i) {
            rev28 += toDollars(b.history[i].revenue);
            cogs28 += toDollars(b.history[i].cogs);
        }
        for (size_t i = n - std::min<size_t>(7, n); i < n; ++i) {
            rev7 += toDollars(b.history[i].revenue);
            demand7 += b.history[i].demand;
            lost7 += b.history[i].lostCapacity;
        }
        rev7 /= static_cast<double>(std::min<size_t>(7, n));
        rev28 /= static_cast<double>(span28);
        const double lostRatio = demand7 > 0 ? lost7 / demand7 : 0;
        const double gross = rev28 > 0 ? 1.0 - cogs28 / static_cast<double>(span28) / rev28 : 0;
        const std::string& district = d.districts[static_cast<size_t>(b.district)].name;
        bool playerNearby = false;
        for (const Business& p : world.businesses) {
            if (p.playerOwned && p.type == b.type && p.state == BizState::Open && world.distanceKm(p.district, b.district) < 4.0) playerNearby = true;
        }

        // Turning customers away with a crew that cannot cover the schedule: hire.
        const int coreRole = d.roleIndex(t.staffRole);
        int crewCount = 0;
        for (Id pid : b.staff) crewCount += world.people[static_cast<size_t>(pid)].role == coreRole ? 1 : 0;
        if (lostRatio > 0.12 && world.shiftsNeeded(b) > crewCount * 5) {
            if (hireFor(b, coreRole)) {
                b.lastAiMove = today;
                return;
            }
        }
        // Sales falling. Seasonal dips are waited out; otherwise react to the margin.
        if (rev28 > 0 && rev7 < 0.9 * rev28) {
            const int month = monthOf(today);
            const int lastMonth = monthOf(today - 30);
            const bool seasonal = d.seasonMult(t.seasonCurve, month) < d.seasonMult(t.seasonCurve, lastMonth) - 0.04;
            if (seasonal) {
                b.lastAiMove = today;
                return;
            }
            if (gross > 0.5 || b.style == AiStyle::Aggressive) {
                if (b.style == AiStyle::Cautious || b.style == AiStyle::QualityFocused) {
                    b.ads.push_back(AdCampaign{0, toCents(d.adChannels.empty() ? 40.0 : d.adChannels[0].minPerDay), today + 14});
                    if (playerNearby) world.addNews("Rivals", b.name + " in " + district + " is advertising with flyers.");
                    else if (rng.chance(0.2)) world.addNews("Business", b.name + " in " + district + " started a flyer campaign.");
                } else {
                    const double cut = b.style == AiStyle::Aggressive ? 0.05 : 0.03;
                    for (ProductState& ps : b.products) ps.price = std::round(ps.price * (1.0 - cut) * 100.0) / 100.0;
                    if (playerNearby) world.addNews("Rivals", b.name + " in " + district + " cut prices by " + std::to_string(static_cast<int>(cut * 100)) + "%.");
                    else if (rng.chance(0.3)) world.addNews("Business", b.name + " in " + district + " cut prices by " + std::to_string(static_cast<int>(cut * 100)) + "%.");
                }
            } else {
                trimStaff(b);
            }
            b.lastAiMove = today;
            return;
        }
        // Busy and turning people away even after hiring: raise prices a little.
        if (rev28 > 0 && rev7 > 1.08 * rev28 && lostRatio > 0.08) {
            for (ProductState& ps : b.products) ps.price = std::round(ps.price * 1.03 * 100.0) / 100.0;
            if (playerNearby) world.addNews("Rivals", b.name + " in " + district + " raised prices by 3%.");
            else if (rng.chance(0.2)) world.addNews("Business", b.name + " in " + district + " is busy and raised prices by 3%.");
            b.lastAiMove = today;
            return;
        }
        // Prices drifted far below the market: quality-focused owners nudge them up.
        if (b.style == AiStyle::QualityFocused && sim::basketIndex(world, b) < 0.92) {
            for (ProductState& ps : b.products) ps.price = std::round(ps.price * 1.02 * 100.0) / 100.0;
            b.lastAiMove = today;
            return;
        }
        // Doing well with cash to spare and a confident economy: renovate with better equipment.
        if (b.kitTier < 3 && (b.style == AiStyle::QualityFocused || b.style == AiStyle::Aggressive) && world.macro.confidence > 98.0 &&
            rev28 > 0.95 * t.typicalRevenue / 365.0 && rng.chance(0.08)) {
            double next = 0;
            for (const KitTierDef& k : t.kits) if (k.tier == b.kitTier + 1) next = k.cost;
            const Money cost = toCents(next * 0.6); // part of the old kit is reused
            if (next > 0 && b.ledger.cash() > cost * 2) {
                b.ledger.post(today, "Renovation", {{Account::Equipment, cost}, {Account::Cash, -cost}});
                b.kitCost += cost;
                ++b.kitTier;
                for (size_t s = 0; s < d.segments.size(); ++s) b.awareness[s] = std::min(0.95, b.awareness[s] + 0.05);
                world.addNews(playerNearby ? "Rivals" : "Business", b.name + " in " + district + " renovated and upgraded its equipment.");
                b.lastAiMove = today;
            }
        }
    }

    bool hireFor(Business& b, int role) {
        for (Employee& e : world.people) {
            if (e.active && e.employer == kNoId && e.candidateFor == kNoId && e.role == role) {
                e.employer = b.id;
                e.wage = e.expectedWage;
                e.hiredDay = today;
                e.loyalty = 0.3;
                b.staff.push_back(e.id);
                world.scheduleStaff(b);
                return true;
            }
        }
        // Nobody available: aggressive owners try to poach.
        if (b.style != AiStyle::Aggressive) return false;
        for (Employee& e : world.people) {
            if (!e.active || e.employer == kNoId || e.employer == b.id || e.role != role || e.skill < 0.6 || e.loyalty > 0.5) continue;
            Business& from = world.businesses[static_cast<size_t>(e.employer)];
            if (from.type != b.type) continue;
            const double offer = std::round(e.wage * 1.15 * 4.0) / 4.0;
            if (from.playerOwned) {
                bool pending = false;
                for (const InboxItem& item : world.inbox) pending = pending || (!item.resolved && item.kind == "poach" && item.refA == e.id);
                if (pending) continue;
                world.addInbox("poach", b.name + " wants to hire " + e.name,
                               b.name + " offered " + e.name + " $" + std::to_string(static_cast<int>(std::round(offer))) + "/h (now $" +
                                   std::to_string(static_cast<int>(std::round(e.wage))) + "/h). Match it before midnight or they leave.",
                               {"Match the offer", "Let them go"}, 1, today + 1, e.id, b.id, offer);
                return true;
            }
            if (e.loyalty < 0.4) {
                from.staff.erase(std::remove(from.staff.begin(), from.staff.end(), e.id), from.staff.end());
                world.scheduleStaff(from);
                e.employer = b.id;
                e.wage = offer;
                e.loyalty = 0.25;
                b.staff.push_back(e.id);
                world.scheduleStaff(b);
                return true;
            }
        }
        return false;
    }

    void trimStaff(Business& b) {
        const int role = d.roleIndex(d.types[static_cast<size_t>(b.type)].staffRole);
        int count = 0;
        Id weakest = kNoId;
        for (Id pid : b.staff) {
            const Employee& e = world.people[static_cast<size_t>(pid)];
            if (e.role != role) continue;
            ++count;
            if (weakest == kNoId || e.skill < world.people[static_cast<size_t>(weakest)].skill) weakest = pid;
        }
        if (count <= 2 || weakest == kNoId) return;
        Employee& e = world.people[static_cast<size_t>(weakest)];
        b.staff.erase(std::remove(b.staff.begin(), b.staff.end(), weakest), b.staff.end());
        e.employer = kNoId;
        e.shifts.fill(Shift());
        world.scheduleStaff(b);
    }

    void maybeNewEntrants() {
        // Entrepreneurs watch each market. Good sales and a confident economy bring new
        // businesses; on average a couple open somewhere in the city every month.
        const double conf = clampValue((world.macro.confidence - 85.0) / 15.0, 0.15, 1.4);
        for (size_t t = 0; t < d.types.size(); ++t) {
            double total = 0;
            int days = 0;
            int count = 0;
            for (const Business& b : world.businesses) {
                if (b.type != static_cast<int>(t) || b.state != BizState::Open || b.history.empty()) continue;
                const size_t span = std::min<size_t>(30, b.history.size());
                for (size_t i = b.history.size() - span; i < b.history.size(); ++i) total += toDollars(b.history[i].revenue);
                days += static_cast<int>(span);
                ++count;
            }
            if (count == 0 || days == 0) continue;
            const double ratio = total / days / (d.types[t].typicalRevenue / 365.0);
            const double monthly = clampValue(0.22 * ratio * ratio * ratio * conf, 0.0, 1.0);
            if (!rng.chance(monthly / 30.0)) continue;
            std::vector<Id> free = world.vacantSpacesFor(static_cast<int>(t));
            if (free.empty()) continue;
            const Id spaceId = free[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(free.size()) - 1))];
            const Id id = world.generateAiBusiness(rng, static_cast<int>(t), spaceId);
            Business& nb = world.businesses[static_cast<size_t>(id)];
            nb.openedDay = today;
            nb.reviewCount = 0;
            for (size_t s = 0; s < d.segments.size(); ++s) nb.awareness[s] = 0.2;
            std::array<double, kHoursPerDay> shape{};
            int n = 0;
            for (const Business& other : world.businesses) {
                if (other.type != static_cast<int>(t) || other.id == id || other.playerOwned) continue;
                for (int h = 0; h < kHoursPerDay; ++h) shape[static_cast<size_t>(h)] += other.expectedDemand[static_cast<size_t>(h)];
                ++n;
            }
            for (int h = 0; h < kHoursPerDay; ++h) nb.expectedDemand[static_cast<size_t>(h)] = n > 0 ? shape[static_cast<size_t>(h)] / n * 0.6 : 0;
            world.setupAiOperations(nb, rng);
            world.addNews("Openings", "New " + lower(d.types[t].name) + ": " + nb.name + " opens in " + d.districts[static_cast<size_t>(nb.district)].name + ".");
        }
    }

    static std::string lower(const std::string& text) {
        std::string out = text;
        if (!out.empty() && out[0] >= 'A' && out[0] <= 'Z') out[0] = static_cast<char>(out[0] - 'A' + 'a');
        return out;
    }

    // Owners retire, give up on losing businesses, or sell to someone new.
    void changeOwners() {
        const size_t count = world.businesses.size();
        for (size_t i = 0; i < count; ++i) {
            Business& b = world.businesses[i];
            if (b.playerOwned || b.state != BizState::Open || b.history.size() < 30) continue;
            const std::string& district = d.districts[static_cast<size_t>(b.district)].name;
            Money profit60 = 0;
            const size_t span = std::min<size_t>(60, b.history.size());
            for (size_t k = b.history.size() - span; k < b.history.size(); ++k) profit60 += b.history[k].profit;
            if ((profit60 < 0 && span >= 55 && rng.chance(1.0 / 200.0)) || rng.chance(1.0 / 9000.0)) {
                closeBusiness(b, profit60 < 0 ? b.name + " in " + district + " closed its doors after months of losses."
                                              : b.name + " in " + district + " closed: the owner is retiring.");
                continue;
            }
            if (b.askingPrice <= 0) {
                if (rng.chance(1.0 / 2500.0)) {
                    const double annualProfit = std::max(toDollars(profit60) * 6.0, 0.06 * d.types[static_cast<size_t>(b.type)].typicalRevenue);
                    b.askingPrice = toCents(std::round(annualProfit * rng.range(2.2, 3.2) / 1000.0) * 1000.0);
                    b.listedDay = today;
                    world.addNews("Deals", b.name + " in " + district + " is up for sale, asking " + formatMoneyShort(b.askingPrice) + ".");
                }
            } else if (b.listedDay >= 0 && rng.chance(1.0 / 75.0)) {
                b.askingPrice = 0;
                b.listedDay = -1;
                b.style = static_cast<AiStyle>(rng.rangeInt(0, 3));
                b.lastAiMove = today;
                world.addNews("Deals", b.name + " in " + district + " was bought by a new owner.");
            } else if (b.listedDay >= 0 && today - b.listedDay > 240) {
                b.askingPrice = 0;
                b.listedDay = -1;
                world.addNews("Deals", b.name + " is no longer for sale.");
            }
        }
    }

    void closeBusiness(Business& b, const std::string& headline) {
        endBusiness(b);
        world.addNews("Closures", headline);
    }

    // ---- Solvency and bankruptcy --------------------------------------------------------

    void checkSolvency() {
        for (Business& b : world.businesses) {
            if (!isActive(b) && b.state != BizState::Planning) continue;
            if (b.ledger.cash() < 0) world.drawCredit(b, -b.ledger.cash());
            // Dues already earned but billed on the 1st count as money coming in.
            if (b.ledger.cash() + b.ledger.raw(Account::Receivables) >= 0) {
                b.overdrawnDays = 0;
                if (b.ledger.cash() >= 0) continue;
            } else {
                ++b.overdrawnDays;
            }
            const Money fee = toCents(toDollars(-b.ledger.cash()) * 0.0005);
            b.ledger.post(today, "Overdraft fee", {{Account::Fees, fee}, {Account::Cash, -fee}});
            if (b.playerOwned && b.overdrawnDays == 1 && b.ledger.cash() + b.ledger.raw(Account::Receivables) < 0) {
                world.addInbox("note", b.name + " is overdrawn",
                               "The account is below zero. After 30 days the bank calls in your guarantee and the business goes bankrupt. "
                               "Invest personal money, cut costs or raise sales.",
                               {}, 0, today);
            }
            const int limit = b.playerOwned ? 30 : 21;
            if (b.overdrawnDays >= limit) goBankrupt(b);
        }
    }

    void goBankrupt(Business& b) {
        endBusiness(b);
        world.addNews("Closures", b.name + " in " + d.districts[static_cast<size_t>(b.district)].name + " has gone bankrupt.");
        if (b.playerOwned) {
            world.player.creditScore = std::max(300, world.player.creditScore - 150);
            world.player.reputation = std::max(0.0, world.player.reputation - 0.15);
            world.addInbox("note", b.name + " went bankrupt",
                           "The business closed. Guaranteed loans are now your personal debt and your credit score fell sharply. "
                           "You can start again.",
                           {}, 0, today);
        }
    }

    void endBusiness(Business& b) {
        b.state = BizState::Bankrupt;
        b.closedDay = today;
        b.askingPrice = 0;
        for (Id pid : b.staff) {
            Employee& e = world.people[static_cast<size_t>(pid)];
            e.employer = kNoId;
            e.shifts.fill(Shift());
        }
        b.staff.clear();
        world.spaces[static_cast<size_t>(b.space)].tenant = kNoId;
        world.spaces[static_cast<size_t>(b.space)].lastType = b.type;
        // The equipment stays behind; the next tenant can take it over or sell it.
        world.spaces[static_cast<size_t>(b.space)].fittedType = b.type;
        world.spaces[static_cast<size_t>(b.space)].fittedTier = b.kitTier;
        world.spaces[static_cast<size_t>(b.space)].fittedCondition = b.kitCondition;
        for (Loan& l : world.loans) {
            if (l.closed || l.borrowerBusiness != b.id) continue;
            if (b.playerOwned && l.guaranteed && l.balance > 0) {
                // The bank calls the personal guarantee: the debt becomes the player's.
                world.player.ledger.post(today, "Guarantee called: " + b.name, {{Account::OwnerEquity, l.balance}, {Account::LoansPayable, -l.balance}});
                l.borrowerBusiness = kNoId;
                l.nextDue = today + 30;
            } else {
                l.closed = true;
            }
        }
    }

    // ---- Records ------------------------------------------------------------------------

    void recordStats() {
        for (Business& b : world.businesses) {
            if (b.state == BizState::Bankrupt || b.state == BizState::Planning) continue;
            if (b.id >= static_cast<Id>(snapshots.size())) continue; // opened during tonight's run
            DayStats& st = stats[static_cast<size_t>(b.id)];
            const IncomeSnapshot now = IncomeSnapshot::take(b.ledger);
            const IncomeSnapshot& before = snapshots[static_cast<size_t>(b.id)];
            st.day = today;
            st.revenue = now.delta(before, Account::Revenue);
            st.cogs = now.delta(before, Account::CostOfGoods);
            st.wages = now.delta(before, Account::Wages);
            st.rent = now.delta(before, Account::Rent);
            Money other = 0;
            for (int a = static_cast<int>(Account::Utilities); a < kAccountCount; ++a) other += now.delta(before, static_cast<Account>(a));
            st.otherCosts = other;
            st.profit = st.revenue - st.cogs - st.wages - st.rent - st.otherCosts;
            st.cashEnd = b.ledger.cash();
            b.history.push_back(st);
            if (b.history.size() > 400) b.history.erase(b.history.begin(), b.history.begin() + 100);
            b.ledger.trimJournal(today - 60);
            for (ProductState& ps : b.products) {
                ps.soldToday = 0;
                ps.lostToday = 0;
            }
            if (b.playerOwned && b.state == BizState::Open) {
                if (st.profit > 0) world.unlock("profitable_day");
                if (st.served >= 100) world.unlock("hundred_customers");
                if (isLastDayOfMonth(today) && b.history.size() >= 28) {
                    Money month = 0;
                    const int days = dayOfMonthOf(today);
                    for (size_t i = b.history.size() - std::min<size_t>(static_cast<size_t>(days), b.history.size()); i < b.history.size(); ++i) month += b.history[i].profit;
                    if (month > 0) world.unlock("profitable_month");
                }
            }
        }
    }

    void updatePlayer() {
        if (dayOfMonthOf(today) == 1) {
            if (world.player.latePayments == 0) world.player.creditScore = std::min(850, world.player.creditScore + 3);
            world.player.latePayments = 0;
        }
        if (world.player.ledger.cash() < 0) world.drawPersonalCredit(-world.player.ledger.cash());
        world.player.ledger.trimJournal(today - 60);
    }

    void buildBriefing() {
        std::vector<std::string>& out = world.briefing;
        out.clear();
        out.push_back("Results for " + formatDay(today) + ".");
        for (const Business& b : world.businesses) {
            if (!b.playerOwned || b.state == BizState::Bankrupt) continue;
            if (b.state == BizState::Planning) {
                const LaunchCost c = world.launchCost(b.type, b.space, b.kitTier);
                out.push_back(b.name + " is still a plan. It needs " + formatMoneyShort(c.total()) + " to launch and has " +
                              formatMoneyShort(b.ledger.cash()) + ".");
                continue;
            }
            if (b.state == BizState::Setup) {
                out.push_back(b.name + " is being fitted out. Ready on " + formatDay(b.readyDay) + ".");
                continue;
            }
            const DayStats& st = stats[static_cast<size_t>(b.id)];
            out.push_back(b.name + ": " + formatMoney(st.revenue) + " in sales from " + std::to_string(static_cast<int>(std::lround(st.served))) +
                          " customers. Profit " + formatMoney(st.profit) + ". Cash " + formatMoney(b.ledger.cash()) + ".");
            if (st.lostCapacity >= 1.0) {
                out.push_back("  " + std::to_string(static_cast<int>(std::lround(st.lostCapacity))) +
                              " customers left because of queues. More staff or stations would serve them.");
            }
            if (st.lostStockUnits >= 1.0) {
                out.push_back("  Stockouts cost about " + formatMoney(st.lostStockRevenue) + " in sales. Check reorder rules.");
            }
            if (st.demand < 0.5) out.push_back("  Nobody was served. Is anyone on shift during opening hours?");
            if (!b.booksDone && !b.accountingService) out.push_back("  This week's books are not done yet (due Sunday night).");
        }
        if (world.unreadInbox() > 0) out.push_back(std::to_string(world.unreadInbox()) + " inbox items need a decision.");
    }

    void advance() {
        world.day = today + 1;
        world.player.minutesLeft = d.economy.budgetMinutes;
        for (Business& b : world.businesses) {
            b.ownerShiftStart = -1;
            b.ownerShiftEnd = -1;
        }
        for (Employee& e : world.people) e.assistantMinutesUsed = 0;
    }
};

void World::runMidnight() {
    DayRunner runner(*this);
    runner.run();
}

int World::catchUpTo(Day realToday) {
    int count = 0;
    while (day < realToday && count < 3660) {
        runMidnight();
        ++count;
    }
    return count;
}

} // namespace gp
