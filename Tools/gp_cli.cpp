// Headless runner for the Grand Plan simulation.
//   gp_cli [--days N] [--seed S] [--play salon|cafe|store] [--data DIR] [--quiet]
// Without --play it runs the AI city alone. With --play a scripted owner opens one business
// the way a new player would (plan, borrow, launch, hire, keep the books) so balance can be
// checked without the Unreal UI.
#include "GrandPlanSim/World.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace gp;

namespace {

struct ScriptedOwner {
    int type = -1;
    Id business = kNoId;
    int bankTry = 0;
    bool adsDone = false;

    void act(World& w) {
        if (type < 0) return;
        if (business == kNoId) {
            // Pick the vacant space in the busiest district.
            const std::string kind = w.data.types[static_cast<size_t>(type)].spaceType;
            Id best = kNoId;
            double bestScore = -1;
            for (Id sid : w.vacantSpaces(kind)) {
                const DistrictDef& d = w.data.districts[static_cast<size_t>(w.spaces[static_cast<size_t>(sid)].district)];
                const double score = d.residents + d.jobs * 0.6;
                if (score > bestScore) { bestScore = score; best = sid; }
            }
            CommandResult r = w.startBusiness(type, best, 2, "");
            std::printf("  [owner] %s\n", r.message.c_str());
            business = r.createdId;
        }
        Business* b = w.findBusiness(business);
        if (!b) return;
        if (b->state == BizState::Planning) {
            const LaunchCost c = w.launchCost(b->type, b->space, b->kitTier);
            if (b->ledger.cash() >= c.total()) {
                CommandResult r = w.launchBusiness(business);
                std::printf("  [owner] %s\n", r.message.c_str());
            } else if (w.applications.empty()) {
                const Money ask = c.total() + std::min(toCents(30000), toCents(w.data.types[static_cast<size_t>(b->type)].startupCost * 0.3));
                CommandResult r = w.applyForLoan(bankTry % static_cast<int>(w.data.banks.size()), business, ask, 84, false);
                std::printf("  [owner] %s\n", r.message.c_str());
                ++bankTry;
            }
            return;
        }
        const int coreRole = w.data.roleIndex(w.data.types[static_cast<size_t>(b->type)].staffRole);
        int crew = 0;
        for (Id pid : b->staff) if (w.people[static_cast<size_t>(pid)].role == coreRole) ++crew;
        // A sensible owner: enough people to cover the hours, not a crowd; a self-serve place needs one.
        const BusinessTypeDef& tdef = w.data.types[static_cast<size_t>(b->type)];
        const int want = tdef.selfServe ? 1 : std::max(2, tdef.minStaff + 1);
        if (b->state == BizState::Open && !adsDone) {
            // A month of flyers to announce the opening.
            const CommandResult r = w.startAdCampaign(business, 0, 40.0, 30);
            std::printf("  [owner] %s\n", r.message.c_str());
            adsDone = true;
        }
        if (crew < want && b->candidates.empty()) {
            w.postJob(business);
        } else if (crew < want) {
            // Hire the candidate with the best visible skill.
            Id pick = kNoId;
            for (Id pid : b->candidates) {
                const Employee& e = w.people[static_cast<size_t>(pid)];
                if (pick == kNoId || e.shownHi + e.shownLo > w.people[static_cast<size_t>(pick)].shownHi + w.people[static_cast<size_t>(pick)].shownLo) pick = pid;
            }
            if (pick != kNoId) {
                CommandResult r = w.hire(business, pick, w.people[static_cast<size_t>(pick)].expectedWage);
                std::printf("  [owner] %s\n", r.message.c_str());
                if (r.ok) w.autoSchedule(business);
            }
        }
        if (b->state == BizState::Open && !b->booksDone && weekdayOf(w.today()) == 6) w.doBooks(business);
        for (size_t slot = 0; slot < b->permits.size(); ++slot) {
            if (!b->permits[slot].pending && b->permits[slot].expires - w.today() < 20) w.renewPermit(business, static_cast<int>(slot));
        }
        for (InboxItem& item : w.inbox) {
            if (!item.resolved && item.kind == "raise") w.answerInbox(item.id, 0);
            if (!item.resolved && item.kind == "poach") w.answerInbox(item.id, 0);
        }
    }
};

} // namespace

int main(int argc, char** argv) {
    int days = 60;
    std::uint64_t seed = 42;
    std::string play;
    std::string dataDir = GP_DATA_DIR;
    bool quiet = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--days") && i + 1 < argc) days = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (!std::strcmp(argv[i], "--play") && i + 1 < argc) play = argv[++i];
        else if (!std::strcmp(argv[i], "--data") && i + 1 < argc) dataDir = argv[++i];
        else if (!std::strcmp(argv[i], "--quiet")) quiet = true;
    }

    GameData data;
    std::string error;
    if (!data.loadFromDirectory(dataDir, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    World w;
    if (!w.create(data, seed, makeDay(2026, 12, 14), error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::printf("Calder: %zu businesses, %zu people, %zu spaces, %zu agents.\n", w.businesses.size(), w.people.size(), w.spaces.size(), w.agents.size());

    ScriptedOwner owner;
    if (!play.empty()) owner.type = data.typeIndex(play);

    for (int n = 0; n < days; ++n) {
        owner.act(w);
        const Day simulated = w.today();
        w.runMidnight();
        if (quiet && n != days - 1) continue;
        std::printf("%s", formatDay(simulated).c_str());
        for (size_t t = 0; t < data.types.size(); ++t) {
            double revenue = 0, demand = 0, lost = 0, shortRev = 0, profit = 0;
            int count = 0;
            for (const Business& b : w.businesses) {
                if (b.type != static_cast<int>(t) || b.playerOwned || b.state != BizState::Open || b.history.empty()) continue;
                const DayStats& st = b.history.back();
                revenue += toDollars(st.revenue);
                profit += toDollars(st.profit);
                demand += st.demand;
                lost += st.lostCapacity;
                shortRev += toDollars(st.lostStockRevenue);
                ++count;
            }
            std::printf(" | %s $%.0f p$%.0f q%.0f%% s$%.0f (%d)", data.types[t].id.c_str(), count ? revenue / count : 0.0,
                        count ? profit / count : 0.0, demand > 0 ? lost / demand * 100 : 0.0, count ? shortRev / count : 0.0, count);
        }
        std::printf("\n");
        if (owner.business != kNoId) {
            const Business& b = w.businesses[static_cast<size_t>(owner.business)];
            if (!b.history.empty() && b.history.back().day == simulated) {
                const DayStats& st = b.history.back();
                double aw = 0, rep = 0;
                for (size_t s = 0; s < data.segments.size(); ++s) { aw += b.awareness[s]; rep += b.reputation[s]; }
                aw /= static_cast<double>(data.segments.size());
                rep /= static_cast<double>(data.segments.size());
                std::printf("  you: %s sales %s, %.0f served (demand %.1f), %.0f lost, profit %s, cash %s, aware %.2f rep %.2f q %.2f svc %.2f staff %zu\n",
                            bizStateName(b.state), formatMoney(st.revenue).c_str(), st.served, st.demand, st.lostCapacity,
                            formatMoney(st.profit).c_str(), formatMoney(b.ledger.cash()).c_str(), aw, rep, w.storeQuality(b), b.service, b.staff.size());
            } else {
                std::printf("  you: %s, cash %s\n", bizStateName(b.state), formatMoney(b.ledger.cash()).c_str());
            }
        }
    }
    if (owner.business != kNoId) {
        const Business& b = w.businesses[static_cast<size_t>(owner.business)];
        const Statement st = w.statement(b, w.today() - 30, w.today() - 1);
        std::printf("\nYour last 30 days: revenue %s, cost of sales %s, people %s, selling %s, admin %s, depreciation %s, interest %s, operating %s\n",
                    formatMoneyShort(st.revenue).c_str(), formatMoneyShort(st.costOfSales).c_str(), formatMoneyShort(st.people).c_str(),
                    formatMoneyShort(st.selling).c_str(), formatMoneyShort(st.admin).c_str(), formatMoneyShort(st.depreciation).c_str(),
                    formatMoneyShort(st.interest).c_str(), formatMoneyShort(st.operating).c_str());
        for (const JournalEntry& e : b.ledger.journal()) {
            if (e.day < w.today() - 130) continue;
            Money cash = 0;
            for (const JournalLine& l : e.lines) if (l.account == Account::Cash) cash += l.amount;
            if (cash < -30000) std::printf("    %s %s %s\n", isoDay(e.day).c_str(), e.memo.c_str(), formatMoney(cash).c_str());
        }
    }
    if (owner.type >= 0) {
        double aw = 0, rep = 0, q = 0, served = 0;
        int n = 0;
        for (const Business& b : w.businesses) {
            if (b.playerOwned || b.type != owner.type || b.state != BizState::Open || b.history.empty()) continue;
            for (size_t s = 0; s < data.segments.size(); ++s) { aw += b.awareness[s]; rep += b.reputation[s]; }
            q += w.storeQuality(b);
            served += b.history.back().served;
            ++n;
        }
        const double ns = static_cast<double>(data.segments.size());
        if (n > 0) std::printf("AI %s: aware %.2f rep %.2f quality %.2f served %.1f (%d open)\n", data.types[static_cast<size_t>(owner.type)].id.c_str(), aw / n / ns, rep / n / ns, q / n, served / n, n);
    }
    std::printf("\nAI averages over the run (per business):\n");
    for (size_t t = 0; t < data.types.size(); ++t) {
        double revenue = 0, profit = 0, wages = 0, cogs = 0;
        int count = 0;
        size_t dayCount = 0;
        for (const Business& b : w.businesses) {
            if (b.type != static_cast<int>(t) || b.playerOwned || b.history.empty()) continue;
            for (const DayStats& st : b.history) {
                revenue += toDollars(st.revenue);
                profit += toDollars(st.profit);
                wages += toDollars(st.wages);
                cogs += toDollars(st.cogs);
            }
            dayCount += b.history.size();
            ++count;
        }
        if (count == 0 || revenue <= 0) continue;
        std::printf("  %-6s revenue/day $%.0f  materials %.0f%%  labour %.0f%%  net %.1f%%  (bankrupt: %d)\n", data.types[t].id.c_str(),
                    revenue / static_cast<double>(dayCount), cogs / revenue * 100, wages / revenue * 100, profit / revenue * 100,
                    [&] { int n = 0; for (const Business& b : w.businesses) n += (b.type == static_cast<int>(t) && b.state == BizState::Bankrupt); return n; }());
    }
    if (!quiet || owner.business != kNoId) {
        std::printf("\nMorning briefing:\n");
        for (const std::string& line : w.briefing) std::printf("  %s\n", line.c_str());
        std::printf("\nLatest news:\n");
        for (size_t i = w.news.size() > 8 ? w.news.size() - 8 : 0; i < w.news.size(); ++i) {
            std::printf("  %s [%s] %s\n", isoDay(w.news[i].day).c_str(), w.news[i].category.c_str(), w.news[i].text.c_str());
        }
    }
    return 0;
}
