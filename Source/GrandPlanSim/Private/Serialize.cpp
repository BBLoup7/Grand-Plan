// Save and load: one binary archive per world. The same function walks every field in both
// directions, so a new field only needs one line here (and a version bump if old saves matter).
#include "GrandPlanSim/World.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <type_traits>

namespace gp {

namespace {
constexpr std::uint32_t kMagic = 0x47504C4Eu; // "GPLN"
constexpr std::uint32_t kVersion = 11;
} // namespace

class Archive {
public:
    explicit Archive(std::vector<std::uint8_t>& out) : loading(false), out_(&out) {}
    Archive(const std::uint8_t* data, size_t size) : loading(true), in_(data), size_(size) {}

    const bool loading;
    bool ok = true;

    void bytes(void* p, size_t n) {
        if (!ok) return;
        if (loading) {
            if (pos_ + n > size_) {
                ok = false;
                return;
            }
            std::memcpy(p, in_ + pos_, n);
            pos_ += n;
        } else {
            const std::uint8_t* src = static_cast<const std::uint8_t*>(p);
            out_->insert(out_->end(), src, src + n);
        }
    }

    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value>::type io(T& v) { bytes(&v, sizeof(T)); }

    template <typename T>
    typename std::enable_if<std::is_enum<T>::value>::type io(T& v) {
        auto raw = static_cast<std::int32_t>(v);
        io(raw);
        v = static_cast<T>(raw);
    }

    void io(bool& v) {
        std::uint8_t b = v ? 1 : 0;
        io(b);
        v = b != 0;
    }

    void io(std::string& s) {
        std::uint32_t n = static_cast<std::uint32_t>(s.size());
        io(n);
        if (loading) {
            if (!ok || n > size_ - pos_) {
                ok = false;
                return;
            }
            s.assign(reinterpret_cast<const char*>(in_ + pos_), n);
            pos_ += n;
        } else {
            bytes(&s[0], n);
        }
    }

    template <typename T>
    void io(std::vector<T>& v) {
        std::uint32_t n = static_cast<std::uint32_t>(v.size());
        io(n);
        if (loading) {
            if (!ok || n > 50000000u) {
                ok = false;
                return;
            }
            v.clear();
            v.resize(n);
        }
        for (auto& item : v) {
            io(item);
            if (!ok) return;
        }
    }

    void io(std::vector<bool>& v) {
        std::uint32_t n = static_cast<std::uint32_t>(v.size());
        io(n);
        if (loading) v.assign(n, false);
        for (std::uint32_t i = 0; i < n; ++i) {
            bool b = v[i];
            io(b);
            v[i] = b;
        }
    }

    template <typename T, size_t N>
    void io(std::array<T, N>& a) {
        for (auto& item : a) io(item);
    }

    void io(Shift& s) { io(s.start); io(s.end); }
    void io(StockLot& l) { io(l.qty); io(l.expires); io(l.unitCost); }
    void io(ProductState& p) {
        io(p.price); io(p.reorderPoint); io(p.orderUpTo); io(p.onOrder); io(p.lots); io(p.soldToday); io(p.lostToday);
        io(p.supplier); io(p.ruleMode); io(p.everyDays); io(p.lastOrder); io(p.avgDaily); io(p.spoiledToday);
    }
    void io(DayStats& s) {
        io(s.day); io(s.revenue); io(s.cogs); io(s.wages); io(s.rent); io(s.otherCosts); io(s.profit); io(s.cashEnd);
        io(s.demand); io(s.served); io(s.lostCapacity); io(s.lostUnstaffed); io(s.lostStockUnits); io(s.lostStockRevenue);
        io(s.servedByHour); io(s.lostByHour);
    }
    void io(Review& r) { io(r.day); io(r.stars); io(r.segment); io(r.text); }
    void io(PermitState& p) { io(p.permit); io(p.expires); io(p.readyDay); io(p.pending); io(p.remindedOn); }
    void io(AdCampaign& a) { io(a.channel); io(a.perDay); io(a.endDay); io(a.segMask); io(a.ageMask); io(a.genderMask); }
    void io(AssetState& a) {
        io(a.def); io(a.used); io(a.leased); io(a.bought); io(a.condition); io(a.cost); io(a.depreciated); io(a.loan); io(a.leasePayment); io(a.leaseEnd);
        io(a.outUntil); io(a.breakdowns);
    }
    void io(TradeContract& c) {
        io(c.id); io(c.supplier); io(c.buyer); io(c.link); io(c.monthly); io(c.start); io(c.end); io(c.state); io(c.offerUntil); io(c.internal);
    }
    void io(UpgradeState& u) { io(u.def); io(u.since); io(u.readyDay); }
    void io(SpotStudy& s) { io(s.space); io(s.type); io(s.level); io(s.day); }
    void io(CityEvent& e) { io(e.def); io(e.district); io(e.announced); io(e.start); io(e.end); }
    void io(FixtureState& f) { io(f.fixture); io(f.condition); io(f.built); }
    void io(JournalLine& l) { io(l.account); io(l.amount); }
    void io(JournalEntry& e) { io(e.day); io(e.memo); io(e.lines); }
    void io(Ledger& l) { io(l.balancesMutable()); io(l.journalMutable()); }
    void io(Employee& e) {
        io(e.id); io(e.name); io(e.role); io(e.skill); io(e.finance); io(e.shownLo); io(e.shownHi); io(e.specialist);
        io(e.wage); io(e.expectedWage); io(e.morale); io(e.fatigue); io(e.loyalty); io(e.ambition); io(e.employer);
        io(e.candidateFor); io(e.shifts); io(e.hiredDay); io(e.streak); io(e.assistantMinutesUsed); io(e.active);
        io(e.trait); io(e.traitLo); io(e.traitHi); io(e.wants); io(e.wantsKnown); io(e.ambitionKnown); io(e.wageKnown); io(e.asked);
        io(e.notes); io(e.referencesChecked); io(e.backgroundChecked); io(e.backgroundReady); io(e.redFlag); io(e.patience); io(e.floorWage); io(e.stubborn); io(e.goodwill); io(e.lastScore); io(e.interviewLeft); io(e.interviewDay); io(e.candidateUntil); io(e.wantsAsked); io(e.pendingRank);
        io(e.lastAnswer); io(e.terms); io(e.lastAsk); io(e.absences); io(e.absentDay); io(e.rank);
        io(e.performance); io(e.lastReview); io(e.reviewsHad); io(e.certs); io(e.courses); io(e.training); io(e.trainingUntil); io(e.temp); io(e.seasonal); io(e.tempUntil);
    }
    void io(BookGroup& x) { io(x.name); io(x.parent); io(x.income); }
    void io(BookItem& x) { io(x.day); io(x.memo); io(x.amount); io(x.answer); io(x.chosen); }
    void io(BookWorksheet& x) {
        io(x.open); io(x.from); io(x.to); io(x.items); io(x.cashStart); io(x.cashEnd); io(x.taxableSales); io(x.salesTax); io(x.lastErrors);
    }
    void io(Order& o) { io(o.business); io(o.product); io(o.qty); io(o.unitCost); io(o.arrives); io(o.supplier); io(o.listCost); io(o.placed); }
    void io(Loan& l) {
        io(l.id); io(l.bank); io(l.borrowerBusiness); io(l.guaranteed); io(l.creditLine); io(l.limit); io(l.balance);
        io(l.original); io(l.rate); io(l.termMonths); io(l.payment); io(l.nextDue); io(l.missed); io(l.closed); io(l.purpose); io(l.card); io(l.frozen); io(l.minimumDue); io(l.dueDay); io(l.notices);
    }
    void io(LoanApplication& a) {
        io(a.id); io(a.bank); io(a.borrowerBusiness); io(a.amount); io(a.termMonths); io(a.creditLine); io(a.riskType); io(a.submitted);
    }
    void io(JobPosting& p) { io(p.business); io(p.role); }
    void io(MacroState& m) {
        io(m.period); io(m.phase); io(m.shock); io(m.primeRate); io(m.confidence); io(m.unemployment); io(m.spending); io(m.lastRateDecision);
    }
    void io(MacroPoint& m) { io(m.day); io(m.confidence); io(m.unemployment); io(m.primeRate); io(m.spending); }
    void io(ScoutReport& s) {
        io(s.business); io(s.day); io(s.visitHour); io(s.prices); io(s.staffSeen); io(s.customersPerHour); io(s.gaveUp);
        io(s.serviceSeen); io(s.qualitySeen); io(s.kitTier); io(s.openHour); io(s.closeHour); io(s.hiring);
    }
    void io(JobTerms& t) {
        io(t.wage); io(t.retirementMatch); io(t.healthInsurance); io(t.bonusPct); io(t.profitShare); io(t.overtimeMult);
        io(t.paidDaysOff); io(t.maxHoursWeek); io(t.fixedSchedule); io(t.weekendsOff);
    }
    void io(PendingDeal& d) { io(d.product); io(d.closes); io(d.amount); io(d.succeeds); }
    void io(BankCooldown& c) { io(c.bank); io(c.borrowerBusiness); io(c.until); }
    void io(Space& s) {
        io(s.id); io(s.district); io(s.kind); io(s.sqft); io(s.landlord); io(s.tenant); io(s.rentPerSqftYear); io(s.lastType);
        io(s.lot); io(s.fittedType); io(s.fittedTier); io(s.fittedCondition); io(s.readyDay);
    }
    void io(Lot& l) {
        io(l.id); io(l.district); io(l.gx); io(l.gy); io(l.zone); io(l.landSqft); io(l.owner); io(l.units); io(l.households); io(l.forSale); io(l.buildingReady);
    }
    void io(Landlord& l) { io(l.id); io(l.name); }
    void io(NewsItem& n) {
        io(n.day); io(n.category); io(n.text); io(n.social); io(n.outlet); io(n.handle); io(n.headline); io(n.likes); io(n.shares); io(n.replies);
    }
    void io(InboxItem& i) {
        io(i.id); io(i.day); io(i.kind); io(i.title); io(i.body); io(i.options); io(i.defaultOption); io(i.choice);
        io(i.deadline); io(i.refA); io(i.refB); io(i.value); io(i.resolved);
    }
    void io(Achievement& a) { io(a.id); io(a.name); io(a.unlocked); }
    void io(Agent& a) { io(a.home); io(a.work); io(a.segment); }
    void io(Business& b) {
        io(b.id); io(b.name); io(b.type); io(b.playerOwned); io(b.style); io(b.state); io(b.space); io(b.district);
        io(b.kitTier); io(b.supplier); io(b.exclusive); io(b.openHour); io(b.closeHour); io(b.products); io(b.staff);
        io(b.reputation); io(b.awareness); io(b.service); io(b.ledger); io(b.monthlyRent); io(b.kitCost); io(b.permits);
        io(b.ads); io(b.fixtures); io(b.kitCondition); io(b.renovatedDay); io(b.wearWarned); io(b.history); io(b.reviews); io(b.candidates); io(b.expectedDemand); io(b.openedDay); io(b.readyDay);
        io(b.booksDone); io(b.accountingService); io(b.booksByHand); io(b.books); io(b.cleanBooksWeeks); io(b.budget); io(b.budgetSpent); io(b.budgetLastMonth); io(b.budgetMonth); io(b.budgetEnforce); io(b.budgetAlerted); io(b.assets); io(b.acceptsCards); io(b.cashMode); io(b.lastDeposit); io(b.tillLostTotal); io(b.lastAiMove); io(b.askingPrice); io(b.overdrawnDays);
        io(b.ownerShiftStart); io(b.ownerShiftEnd); io(b.reviewCarry); io(b.taxCarry); io(b.profitAtLastTax); io(b.creditLine); io(b.creditCard); io(b.closedDay); io(b.reviewCount); io(b.listedDay);
        io(b.ownerRole); io(b.unionized); io(b.unionTerms); io(b.unionRenewal); io(b.strikeUntil); io(b.dealCarry); io(b.deals);
        io(b.upgrades); io(b.customerMix); io(b.investorShare); io(b.investorPaidIn); io(b.dividendsPaid); io(b.saleOffer); io(b.saleOfferUntil); io(b.saleBuyer); io(b.gear); io(b.stations); io(b.bookGroups); io(b.booked); io(b.tempOffers); io(b.tempOffersDay);
        io(b.franchising); io(b.royaltyRate); io(b.franchiseOf); io(b.royaltiesTotal); io(b.offerRefusedUntil); io(b.niche);
    }
    void io(Player& p) {
        io(p.name); io(p.ledger); io(p.creditScore); io(p.reputation); io(p.minutesLeft); io(p.creditLine);
        io(p.firstBusinessUsed); io(p.ownerSkill); io(p.latePayments); io(p.bankTrust); io(p.creditCard);
    }

    void world(World& w) {
        std::uint32_t magic = kMagic;
        std::uint32_t version = kVersion;
        io(magic);
        io(version);
        if (magic != kMagic || version != kVersion) {
            ok = false;
            return;
        }
        io(w.seed); io(w.day); io(w.startDay); io(w.player); io(w.businesses); io(w.people); io(w.spaces); io(w.lots);
        io(w.landlords); io(w.agents); io(w.orders); io(w.loans); io(w.applications); io(w.bankCooldowns); io(w.postings); io(w.news); io(w.events); io(w.spotStudies); io(w.contracts);
        io(w.inbox); io(w.achievements); io(w.briefing); io(w.demandScale); io(w.macro); io(w.macroHistory); io(w.scouts); io(w.nextId);
        if (loading && ok) ok = pos_ == size_;
    }

private:
    std::vector<std::uint8_t>* out_ = nullptr;
    const std::uint8_t* in_ = nullptr;
    size_t size_ = 0;
    size_t pos_ = 0;
};

std::vector<std::uint8_t> World::saveToBytes() const {
    std::vector<std::uint8_t> out;
    Archive ar(out);
    ar.world(const_cast<World&>(*this)); // saving only reads
    return out;
}

bool World::loadFromBytes(const GameData& gameData, const std::vector<std::uint8_t>& bytes, std::string& error) {
    World loaded;
    loaded.data = gameData;
    Archive ar(bytes.data(), bytes.size());
    ar.world(loaded);
    if (!ar.ok) {
        error = "The save file is damaged or from another version.";
        return false;
    }
    loaded.buildDerived();
    *this = std::move(loaded);
    return true;
}

bool World::saveToFile(const std::string& path, std::string& error) const {
    const std::vector<std::uint8_t> bytes = saveToBytes();
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "Cannot write " + temp;
            return false;
        }
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            error = "Write failed for " + temp;
            return false;
        }
    }
    std::remove(path.c_str());
    if (std::rename(temp.c_str(), path.c_str()) != 0) {
        error = "Cannot replace " + path;
        return false;
    }
    return true;
}

bool World::loadFromFile(const GameData& gameData, const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "No save file at " + path;
        return false;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return loadFromBytes(gameData, bytes, error);
}

} // namespace gp
