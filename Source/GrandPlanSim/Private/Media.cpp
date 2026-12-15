// The news feed as media: every event becomes a story from a local outlet, and residents
// react on social media. Everything is deterministic from the world seed.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {

struct Outlet {
    const char* name;
    const char* categories; // ';'-separated news categories it covers
};

const Outlet kOutlets[] = {
    {"Calder Business Journal", "Economy;Market;Deals;Business;Milestone"},
    {"The Calder Courier", "Openings;Closures;City;Inspections;People;Business"},
    {"CKLD 680 News", "Economy;Closures;Inspections;People;City"},
    {"Calder 6 News", "Openings;Closures;City;Economy"},
    {"Calder Eats (blog)", "Openings;Closures;Rivals"},
};

const char* kFirst[] = {"maya", "jon", "priya", "dev", "sam", "leah", "omar", "kate", "luis", "ana", "ben", "zoe", "raj", "emma", "theo", "nina"};
const char* kTopic[] = {"calder_eats", "midtown_mom", "riverside_runner", "yxc_deals", "harbour_life", "brickworks_dad", "uhill_student",
                        "maple_park_mama", "eastfield_local", "calder_foodie", "shoplocal_calder", "lakeshore_living"};

std::string handleFor(Rng& rng) {
    if (rng.chance(0.5)) return kTopic[rng.rangeInt(0, static_cast<int>(sizeof kTopic / sizeof kTopic[0]) - 1)];
    return std::string(kFirst[rng.rangeInt(0, static_cast<int>(sizeof kFirst / sizeof kFirst[0]) - 1)]) + "_" + std::to_string(rng.rangeInt(10, 99));
}

std::string displayFor(const std::string& handle) {
    std::string out;
    bool up = true;
    for (char c : handle) {
        if (c == '_') {
            out += ' ';
            up = true;
        } else if (c >= '0' && c <= '9') {
            continue;
        } else {
            out += up ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
            up = false;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

bool covers(const Outlet& o, const std::string& category) {
    const std::string list = std::string(";") + o.categories + ";";
    return list.find(";" + category + ";") != std::string::npos;
}

// A headline: the first sentence, tightened.
std::string headlineOf(const std::string& text) {
    std::string h = text;
    const size_t stop = h.find(". ");
    if (stop != std::string::npos && stop > 20) h = h.substr(0, stop);
    if (!h.empty() && h.back() == '.') h.pop_back();
    if (h.size() > 90) h = h.substr(0, 87) + "...";
    return h;
}

const char* reaction(const std::string& category, Rng& rng) {
    static const char* openings[] = {"Finally! Can't wait to try it this weekend.", "Another one? The street is getting crowded.",
                                     "Walked past today, looks great inside.", "Hope they last longer than the last place there."};
    static const char* closures[] = {"Sad to see it go, I was a regular.", "Not surprised, prices were wild lately.",
                                     "Rent in this city is killing small businesses.", "End of an era for the neighbourhood."};
    static const char* economy[] = {"Groceries already feel more expensive than this says.", "Time to cut back on eating out, I guess.",
                                    "Good news for once?", "My mortgage renewal is going to hurt."};
    static const char* rivals[] = {"Price war incoming, love it.", "Deals everywhere this week.", "Cheaper is nice but quality matters."};
    static const char* people[] = {"Good for the staff.", "Everyone is hiring and nobody is applying.", "Pay people properly and they stay."};
    static const char* deals[] = {"Hope the new owner keeps the old menu.", "Who's buying all these places?", "Big money moving in."};
    static const char* other[] = {"Interesting.", "Didn't see that coming.", "Calder is changing fast."};
    auto pick = [&](const char* const* list, int n) { return list[rng.rangeInt(0, n - 1)]; };
    if (category == "Openings") return pick(openings, 4);
    if (category == "Closures") return pick(closures, 4);
    if (category == "Economy" || category == "Market") return pick(economy, 4);
    if (category == "Rivals") return pick(rivals, 3);
    if (category == "People") return pick(people, 3);
    if (category == "Deals") return pick(deals, 3);
    return pick(other, 3);
}

} // namespace

void World::addPost(const std::string& category, const std::string& text, int buzz, const std::string& handle) {
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day) * 977u + news.size(), 0x50u));
    NewsItem n;
    n.day = day;
    n.category = category;
    n.text = text;
    n.social = true;
    n.handle = handle.empty() ? handleFor(rng) : handle;
    n.outlet = displayFor(n.handle);
    const double scale = std::max(1, buzz) * rng.range(0.5, 2.5);
    n.likes = static_cast<int>(std::lround(12.0 * scale * scale));
    n.shares = static_cast<int>(std::lround(n.likes * rng.range(0.03, 0.2)));
    n.replies = static_cast<int>(std::lround(n.likes * rng.range(0.02, 0.12)));
    news.push_back(n);
    if (news.size() > 600) news.erase(news.begin(), news.begin() + 150);
}

void World::addNews(const std::string& category, const std::string& text) {
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day) * 131u + news.size(), 0x4E5Bu));
    NewsItem n;
    n.day = day;
    n.category = category;
    n.text = text;
    std::vector<const Outlet*> fit;
    for (const Outlet& o : kOutlets) {
        if (covers(o, category)) fit.push_back(&o);
    }
    n.outlet = fit.empty() ? "The Calder Courier" : fit[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(fit.size()) - 1))]->name;
    n.headline = headlineOf(text);
    const int buzz = category == "Closures" || category == "Openings" ? 3 : (category == "Economy" ? 2 : 1);
    n.likes = static_cast<int>(std::lround(40.0 * buzz * rng.range(0.5, 2.0)));
    n.shares = static_cast<int>(std::lround(n.likes * rng.range(0.1, 0.4)));
    n.replies = static_cast<int>(std::lround(n.likes * rng.range(0.05, 0.25)));
    news.push_back(n);
    // People talk about it.
    const double chatter = category == "Milestone" ? 0.0 : (buzz >= 3 ? 0.7 : (buzz == 2 ? 0.5 : 0.3));
    if (rng.chance(chatter)) {
        addPost(category, std::string(reaction(category, rng)) + " (re: " + n.headline + ")", buzz);
    }
    if (news.size() > 600) news.erase(news.begin(), news.begin() + 150);
}

namespace {
bool eventHits(const EventDef& def, const std::string& typeId, double& mult) {
    if (def.types.empty()) {
        mult = def.mult;
        return true;
    }
    for (const std::string& t : def.types) {
        if (t == typeId) {
            mult = def.mult;
            return true;
        }
    }
    mult = def.othersMult;
    return false;
}

std::string replaceAll(std::string text, const std::string& key, const std::string& value) {
    for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + value.size())) text.replace(at, key.size(), value);
    return text;
}
} // namespace

double World::eventCustomerMult(int district, int type, Day when) const {
    double m = 1.0;
    for (const CityEvent& e : events) {
        if (when < e.start || when > e.end) continue;
        const EventDef& def = data.events[static_cast<size_t>(e.def)];
        if (def.onBusinesses || (e.district >= 0 && e.district != district)) continue;
        double em = 1.0;
        eventHits(def, data.types[static_cast<size_t>(type)].id, em);
        m *= em;
    }
    return m;
}

double World::eventBusinessMult(int district, int type, Day when) const {
    double m = 1.0;
    for (const CityEvent& e : events) {
        if (when < e.start || when > e.end) continue;
        const EventDef& def = data.events[static_cast<size_t>(e.def)];
        if (!def.onBusinesses || (e.district >= 0 && e.district != district)) continue;
        double em = 1.0;
        eventHits(def, data.types[static_cast<size_t>(type)].id, em);
        m *= em;
    }
    return m;
}

std::string World::eventDistrictName(const CityEvent& e) const {
    return e.district >= 0 ? data.districts[static_cast<size_t>(e.district)].name : std::string("Calder");
}

void World::stepEvents(Day today, Rng& rng) {
    // Forget events that ended more than two weeks ago.
    events.erase(std::remove_if(events.begin(), events.end(), [today](const CityEvent& e) { return e.end < today - 14; }), events.end());
    if (data.events.empty() || !rng.chance(0.16)) return;
    const int month = monthOf(today);
    std::vector<double> weights(data.events.size(), 0.0);
    double total = 0;
    for (size_t i = 0; i < data.events.size(); ++i) {
        const EventDef& def = data.events[i];
        if (!def.months[static_cast<size_t>(month)]) continue;
        bool busy = false;
        for (const CityEvent& e : events) busy = busy || (static_cast<size_t>(e.def) == i && e.end >= today);
        if (busy) continue;
        weights[i] = def.weight;
        total += def.weight;
    }
    if (total <= 0) return;
    double pick = rng.range(0.0, total);
    size_t chosen = 0;
    for (size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] <= 0) continue;
        chosen = i;
        if (pick < weights[i]) break;
        pick -= weights[i];
    }
    const EventDef& def = data.events[chosen];
    CityEvent e;
    e.def = static_cast<int>(chosen);
    e.announced = today;
    e.start = today + def.leadDays;
    e.end = e.start + def.days - 1;
    if (def.scope == "district") {
        e.district = rng.rangeInt(0, static_cast<int>(data.districts.size()) - 1);
    } else if (def.scope == "downtown") {
        std::vector<int> core;
        for (size_t dd = 0; dd < data.districts.size(); ++dd) {
            if (data.districts[dd].id == "downtown" || data.districts[dd].id == "harbour") core.push_back(static_cast<int>(dd));
        }
        e.district = core.empty() ? 0 : core[static_cast<size_t>(rng.rangeInt(0, static_cast<int>(core.size()) - 1))];
    }
    events.push_back(e);
    std::string text = replaceAll(def.headline, "{district}", eventDistrictName(e));
    text = replaceAll(text, "{start}", e.start == today ? std::string("today") : formatDay(e.start));
    text = replaceAll(text, "{days}", std::to_string(def.days));
    addNews("City", text);
    if (!def.reaction.empty() && rng.chance(0.7)) addPost("City", def.reaction, 2);
    // A heads-up for the owner when it touches one of their businesses.
    for (const Business& b : businesses) {
        if (!b.playerOwned || (b.state != BizState::Open && b.state != BizState::Setup)) continue;
        double m = 1.0;
        const bool listed = eventHits(def, data.types[static_cast<size_t>(b.type)].id, m);
        const bool here = e.district < 0 || (def.onBusinesses ? b.district == e.district : true);
        if (!here || std::abs(m - 1.0) < 0.1 || (!listed && !def.types.empty() && def.onBusinesses)) continue;
        char pct[32];
        std::snprintf(pct, sizeof pct, "%+.0f%%", (m - 1.0) * 100.0);
        addInbox("note", b.name + ": " + def.name + (e.district >= 0 ? " in " + eventDistrictName(e) : std::string()),
                 text + " Expect about " + pct + " " + (def.onBusinesses ? "visits" : "spending from people there") + " for " + data.types[static_cast<size_t>(b.type)].name +
                     " businesses while it lasts. " + (m > 1.0 ? "Stock and staff up." : "You may want lighter shifts and smaller orders."),
                 {}, 0, today);
    }
}

} // namespace gp
