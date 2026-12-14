// The news feed as media: every event becomes a story from a local outlet, and residents
// react on social media. Everything is deterministic from the world seed.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cctype>
#include <cmath>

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

} // namespace gp
