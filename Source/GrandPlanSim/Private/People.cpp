// People: personalities, interviews, checks, offers and negotiation, morale, renegotiation,
// unions, and the owner's own shifts.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {

constexpr double kInsurancePerMonth = 520.0;  // employer share of a health plan, per person
constexpr int kUnionThreshold = 8;            // staff at one business before a union drive can start

std::string dollarsPerHour(double wage) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "$%.2f/h", wage);
    return buf;
}

std::string pctText(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0f%%", v * 100.0);
    return buf;
}

int levelOf(double v) { return v < 0.4 ? 0 : (v < 0.7 ? 1 : 2); }

void narrow(double& lo, double& hi, double centre, double width) {
    lo = clampValue(centre - width, 0.0, 1.0);
    hi = clampValue(centre + width, 0.0, 1.0);
}

} // namespace

const char* traitName(int trait) {
    switch (trait) {
    case TraitReliability: return "Reliability";
    case TraitFriendliness: return "Friendliness";
    case TraitTeamwork: return "Teamwork";
    case TraitFlexibility: return "Flexibility";
    case TraitHonesty: return "Honesty";
    default: return "?";
    }
}

const char* wantName(int want) {
    switch (want) {
    case WantPay: return "higher pay";
    case WantRetirement: return "a retirement plan";
    case WantInsurance: return "health insurance";
    case WantBonus: return "a bonus";
    case WantProfitShare: return "a share of profits";
    case WantOvertime: return "good overtime pay";
    case WantTimeOff: return "paid time off";
    case WantSchedule: return "a predictable schedule";
    default: return "?";
    }
}

const char* rankName(int rank) {
    switch (rank) {
    case 1: return "Shift lead";
    case 2: return "Manager";
    default: return "Staff";
    }
}

const char* ownerRoleName(int role) {
    switch (role) {
    case RoleServe: return "Serve customers";
    case RoleCoach: return "Coach the team";
    case RoleBackOffice: return "Back office";
    case RoleObserve: return "Watch the floor";
    default: return "?";
    }
}

double JobTerms::benefitsPerDay(double weeklyHours) const {
    const double weeklyPay = wage * weeklyHours;
    double perWeek = weeklyPay * (retirementMatch + bonusPct);
    perWeek += std::max(0.0, weeklyHours - 40.0) * wage * std::max(0.0, overtimeMult - 1.0);
    double perDay = perWeek / 7.0;
    if (healthInsurance) perDay += kInsurancePerMonth * 12.0 / 365.0;
    perDay += wage * 8.0 * paidDaysOff / 365.0;
    return perDay;
}

// ---- Personality ---------------------------------------------------------------------------

void World::initPersonality(Employee& e, Rng& rng) const {
    for (int t = 0; t < kTraitCount; ++t) {
        e.trait[static_cast<size_t>(t)] = clampValue(0.6 + 0.2 * rng.gaussian(), 0.05, 0.98);
        e.traitLo[static_cast<size_t>(t)] = 0.0;
        e.traitHi[static_cast<size_t>(t)] = 1.0;
    }
    // About one in twelve has something in their past a background check would turn up.
    e.redFlag = rng.chance(0.08);
    if (e.redFlag) e.trait[TraitHonesty] = rng.range(0.05, 0.3);
    double sum = 0;
    for (int w = 0; w < kWantCount; ++w) {
        double v = rng.range(0.05, 1.0);
        if (w == WantPay) v += 0.8;                  // pay always matters
        if (w == WantProfitShare && e.ambition >= 2) v += 0.6;
        if (w == WantSchedule && e.trait[TraitFlexibility] < 0.45) v += 0.6;
        e.wants[static_cast<size_t>(w)] = v;
        sum += v;
    }
    for (double& v : e.wants) v /= sum;
    e.patience = 2 + static_cast<int>(std::round(e.trait[TraitFlexibility] * 2.0));
    e.terms = JobTerms();
    e.terms.wage = e.wage;
}

double World::weeklyHours(const Employee& e) const {
    double h = 0;
    for (const Shift& s : e.shifts) h += s.hours();
    return h;
}

// How the person values an offer. Zero is "just acceptable"; positive is better than they need.
double World::offerScore(const Employee& e, const JobTerms& o) const {
    const double payRatio = e.expectedWage > 0 ? o.wage / e.expectedWage : 1.0;
    double score = (payRatio - 1.0) * 4.0;
    // Each benefit adds on top of the wage they asked for; wants weight how much it moves them.
    // A plain offer at their ask scores zero (less a little for ambition), so "Asks about $X" means it.
    const double gain[kWantCount] = {
        0.0,
        o.retirementMatch / 0.04,
        o.healthInsurance ? 1.0 : 0.0,
        o.bonusPct / 0.06,
        o.profitShare / 0.04,
        (o.overtimeMult - 1.5) / 0.5,
        o.paidDaysOff / 10.0,
        (o.fixedSchedule ? 0.6 : 0.0) + (o.weekendsOff ? 0.6 : 0.0),
    };
    for (int w = 1; w < kWantCount; ++w) score += 1.6 * e.wants[static_cast<size_t>(w)] * gain[w] * (1.0 + static_cast<double>(kWantCount) * 0.1);
    // Ambitious people want a bit more than they say.
    score -= 0.05 * e.ambition;
    // Too few hours on offer hurts people who need full-time pay.
    if (o.maxHoursWeek < 30) score -= e.wants[WantPay] * 0.8;
    return score;
}

JobTerms World::minimumTerms(Id business) const {
    JobTerms t;
    t.wage = data.economy.minWage;
    const Business* b = findBusiness(business);
    if (b && b->unionized) t = b->unionTerms;
    return t;
}

JobTerms World::suggestedOffer(const Employee& e, Id business) const {
    JobTerms o = minimumTerms(business);
    o.wage = std::max(o.wage, std::round(e.expectedWage * 4.0) / 4.0);
    return o;
}

// ---- Interviews and checks -----------------------------------------------------------------

CommandResult World::askQuestion(Id candidate, int qi) {
    Employee* e = findEmployee(candidate);
    if (!e || e->candidateFor == kNoId || e->employer != kNoId) return CommandResult::fail("That person is not a candidate.");
    if (qi < 0 || qi >= static_cast<int>(data.interviewQuestions.size()) || qi >= 64) return CommandResult::fail("Unknown question.");
    const std::uint64_t bit = std::uint64_t{1} << qi;
    if (e->asked & bit) return CommandResult::fail("You already asked that.");
    const InterviewQuestion& q = data.interviewQuestions[static_cast<size_t>(qi)];
    if (player.minutesLeft < q.minutes) return CommandResult::fail("Not enough time left today.");
    if (e->interviewDay != day) {
        // A fresh slot each day they come in, a bit shorter each time.
        e->interviewLeft = e->interviewDay < 0 ? e->interviewLeft : std::max(15, e->interviewLeft - 10);
        e->interviewDay = day;
    }
    if (e->interviewLeft < q.minutes) return CommandResult::fail(e->name + " has to go. Ask more another day, if they are still looking.");
    e->interviewLeft -= q.minutes;
    player.minutesLeft -= q.minutes;
    e->asked |= bit;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(candidate) * 104729u, static_cast<std::uint64_t>(qi) + 17u));
    // Dishonest people polish their answers, so what you hear can be better than the truth.
    const double honesty = e->trait[TraitHonesty];
    const double bluff = rng.chance((1.0 - honesty) * 0.6) ? rng.range(0.1, 0.3) : 0.0;
    std::string answer;
    auto traitAnswer = [&](int t) {
        const double heard = clampValue(e->trait[static_cast<size_t>(t)] + bluff + rng.range(-0.05, 0.05), 0.0, 1.0);
        const int lvl = levelOf(heard);
        answer = lvl == 0 ? q.low : (lvl == 1 ? q.mid : q.high);
        double& lo = e->traitLo[static_cast<size_t>(t)];
        double& hi = e->traitHi[static_cast<size_t>(t)];
        const double width = std::max(0.07, (hi - lo) * 0.3);
        narrow(lo, hi, heard, width);
    };
    if (q.topic == "skill") {
        const double heard = clampValue(e->skill + bluff * 0.6 + rng.range(-0.04, 0.04), 0.0, 1.0);
        const int lvl = levelOf(heard);
        answer = lvl == 0 ? q.low : (lvl == 1 ? q.mid : q.high);
        // The practical test cannot be bluffed.
        const double centre = q.id == "craft_trial" ? e->skill : heard;
        const double width = std::max(q.id == "craft_trial" ? 0.04 : 0.06, (e->shownHi - e->shownLo) * 0.35);
        narrow(e->shownLo, e->shownHi, centre, width);
    } else if (q.topic == "reliability") {
        traitAnswer(TraitReliability);
    } else if (q.topic == "friendliness") {
        traitAnswer(TraitFriendliness);
    } else if (q.topic == "teamwork") {
        traitAnswer(TraitTeamwork);
    } else if (q.topic == "flexibility") {
        traitAnswer(TraitFlexibility);
    } else if (q.topic == "honesty") {
        // Honesty questions are judged on how they answer, so no bluff here.
        const double heard = clampValue(e->trait[TraitHonesty] + rng.range(-0.08, 0.08), 0.0, 1.0);
        const int lvl = levelOf(heard);
        answer = lvl == 0 ? q.low : (lvl == 1 ? q.mid : q.high);
        narrow(e->traitLo[TraitHonesty], e->traitHi[TraitHonesty], heard, std::max(0.1, (e->traitHi[TraitHonesty] - e->traitLo[TraitHonesty]) * 0.35));
    } else if (q.topic == "ambition") {
        answer = e->ambition == 0 ? q.low : (e->ambition <= 1 ? q.mid : q.high);
        e->ambitionKnown = true;
    } else if (q.topic == "wage") {
        if (q.id == "wage_need") {
            e->wageKnown = true;
            answer = "Needs at least " + dollarsPerHour(e->expectedWage) + ".";
        } else {
            answer = e->trait[TraitFlexibility] < 0.5 || e->skill > 0.7 ? q.high : (e->skill > 0.5 ? q.mid : q.low);
        }
    } else if (q.topic == "wants") {
        // Each question surfaces the strongest want not yet known.
        int best = -1;
        for (int w = 1; w < kWantCount; ++w) {
            if (e->wantsKnown & (1u << w)) continue;
            if (best < 0 || e->wants[static_cast<size_t>(w)] > e->wants[static_cast<size_t>(best)]) best = w;
        }
        if (best < 0) {
            answer = "Nothing new: you already know what matters to them.";
        } else {
            e->wantsKnown |= (1u << best);
            const double weight = e->wants[static_cast<size_t>(best)];
            answer = std::string(weight > 0.16 ? "Really cares about " : (weight > 0.1 ? "Would like " : "Mildly interested in ")) + wantName(best) + ".";
        }
    }
    e->notes.push_back(q.text + " -> " + answer);
    CommandResult r;
    r.ok = true;
    r.minutesSpent = q.minutes;
    r.message = e->name + ": " + answer;
    return r;
}

CommandResult World::checkReferences(Id candidate) {
    Employee* e = findEmployee(candidate);
    if (!e || e->candidateFor == kNoId || e->employer != kNoId) return CommandResult::fail("That person is not a candidate.");
    if (e->referencesChecked) return CommandResult::fail("You already called their references.");
    CommandResult r;
    if (!spendTime("check_references", false, r)) return r;
    e->referencesChecked = true;
    narrow(e->traitLo[TraitReliability], e->traitHi[TraitReliability], e->trait[TraitReliability], 0.05);
    narrow(e->traitLo[TraitTeamwork], e->traitHi[TraitTeamwork], e->trait[TraitTeamwork], 0.05);
    narrow(e->shownLo, e->shownHi, e->skill, std::min(0.08, (e->shownHi - e->shownLo) * 0.5));
    const double rel = e->trait[TraitReliability];
    const std::string said = rel >= 0.7 ? "Their former manager would hire them again in a heartbeat."
                             : (rel >= 0.4 ? "Their former manager says they were fine; nothing special."
                                           : "Their former manager was careful: attendance was a problem.");
    e->notes.push_back("References: " + said);
    r.message = e->name + ": " + said;
    return r;
}

CommandResult World::backgroundCheck(Id candidate) {
    Employee* e = findEmployee(candidate);
    if (!e || e->candidateFor == kNoId || e->employer != kNoId) return CommandResult::fail("That person is not a candidate.");
    if (e->backgroundChecked || e->backgroundReady >= 0) return CommandResult::fail("A background check is already done or under way.");
    Business* b = findBusiness(e->candidateFor);
    if (!b) return CommandResult::fail("Unknown business.");
    CommandResult r;
    if (!spendTime("background_check", false, r)) return r;
    payFromBusiness(*b, toCents(60.0), Account::OtherExpense, "Background check: " + e->name);
    e->backgroundReady = day + 1;
    r.message = "Background check on " + e->name + " ordered ($60). The result comes back tomorrow.";
    return r;
}

// ---- Offers --------------------------------------------------------------------------------

void World::employ(Business& b, Employee& e, const JobTerms& terms) {
    e.employer = b.id;
    e.candidateFor = kNoId;
    e.terms = terms;
    e.wage = std::round(terms.wage * 100.0) / 100.0;
    e.terms.wage = e.wage;
    e.hiredDay = day;
    e.morale = clampValue(0.62 + 0.25 * offerScore(e, terms), 0.4, 0.95);
    e.loyalty = 0.25;
    e.shifts.fill(Shift());
    e.lastAsk = day;
    b.staff.push_back(e.id);
    b.candidates.erase(std::remove(b.candidates.begin(), b.candidates.end(), e.id), b.candidates.end());
    const int coreRole = data.roleIndex(data.types[static_cast<size_t>(b.type)].staffRole);
    if (e.role == coreRole) {
        // A default schedule from opening, within the hours and days the contract allows.
        int assigned = 0;
        int hours = 0;
        for (int wd = 0; wd < kDaysPerWeek && assigned < 5; ++wd) {
            if (terms.weekendsOff && wd >= 5) continue;
            const int open = b.openHour[static_cast<size_t>(wd)];
            const int close = b.closeHour[static_cast<size_t>(wd)];
            if (close <= open) continue;
            const int len = std::min({close - open, 8, terms.maxHoursWeek - hours});
            if (len <= 0) break;
            e.shifts[static_cast<size_t>(wd)] = Shift{static_cast<std::int8_t>(open), static_cast<std::int8_t>(open + len)};
            hours += len;
            ++assigned;
        }
    } else if (isSupportRole(e.role)) {
        // Office jobs: weekdays, nine to five.
        for (int wd = 0; wd < 5; ++wd) e.shifts[static_cast<size_t>(wd)] = Shift{9, 17};
    }
    unlock("first_hire");
}

CommandResult World::makeOffer(Id id, Id candidate, const JobTerms& offerIn) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    Employee* e = findEmployee(candidate);
    if (!e || e->employer != kNoId || e->candidateFor != id) return CommandResult::fail("That person has not applied here.");
    JobTerms o = offerIn;
    o.retirementMatch = clampValue(o.retirementMatch, 0.0, 0.06);
    o.bonusPct = clampValue(o.bonusPct, 0.0, 0.15);
    o.profitShare = clampValue(o.profitShare, 0.0, 0.10);
    o.overtimeMult = clampValue(o.overtimeMult, 1.5, 2.5);
    o.paidDaysOff = std::max(0, std::min(30, o.paidDaysOff));
    o.maxHoursWeek = std::max(20, std::min(50, o.maxHoursWeek));
    if (o.wage < data.economy.minWage) return CommandResult::fail("The minimum wage is " + dollarsPerHour(data.economy.minWage) + ".");
    if (b->unionized) {
        const JobTerms& u = b->unionTerms;
        if (o.wage < u.wage || o.retirementMatch < u.retirementMatch || (u.healthInsurance && !o.healthInsurance) || o.paidDaysOff < u.paidDaysOff ||
            o.overtimeMult < u.overtimeMult) {
            return CommandResult::fail("The union agreement sets a floor: at least " + dollarsPerHour(u.wage) + " and its benefits.");
        }
    }
    CommandResult r;
    if (!spendTime("negotiate", false, r)) return r;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(candidate) * 7919u, static_cast<std::uint64_t>(day) * 31u + static_cast<std::uint64_t>(e->goodwill * 1000.0)));
    // Below their floor nothing else matters: perks do not pay rent.
    if (o.wage < e->floorWage) {
        e->goodwill -= o.wage < e->floorWage * 0.8 ? 0.4 : 0.2;
        e->lastScore = -9;
        if (e->goodwill <= 0) {
            e->candidateFor = kNoId;
            b->candidates.erase(std::remove(b->candidates.begin(), b->candidates.end(), e->id), b->candidates.end());
            e->lastAnswer = "Walked away.";
            r.message = e->name + " is insulted by the pay and leaves.";
            return r;
        }
        static const char* kNo[] = {"\"I can't live on that. Not with any perks.\"", "\"That's not a serious number.\"", "\"No. The pay has to come up first.\""};
        e->lastAnswer = kNo[rng.rangeInt(0, 2)];
        r.message = e->name + ": " + e->lastAnswer;
        r.ok = false;
        return r;
    }
    // Stubborn people barely value perks: they want their number.
    JobTerms valued = o;
    const double perkWeight = 1.0 - 0.7 * e->stubborn;
    const double plain = offerScore(*e, [&] { JobTerms t = minimumTerms(id); t.wage = o.wage; t.maxHoursWeek = o.maxHoursWeek; return t; }());
    const double full = offerScore(*e, valued);
    const double score = plain + (full - plain) * perkWeight;
    // People who like to deal will close a little under their ask once you have moved toward them.
    // Meeting their stated ask with real hours always closes; dealers also take a little less.
    const double give = std::max(0.06, (1.0 - e->stubborn) * 0.25 * (e->lastScore > -9 && score > e->lastScore ? 1.0 : 0.4));
    if (score >= -give) {
        employ(*b, *e, o);
        e->lastAnswer = "Accepted.";
        r.message = e->name + " shakes on it and joins " + b->name + " at " + dollarsPerHour(e->wage) + ".";
        return r;
    }
    // Haggling wears on them, less when you keep moving their way.
    const bool better = e->lastScore > -9 && score > e->lastScore + 0.05;
    e->goodwill -= (score < -0.8 ? 0.3 : 0.15) * (0.6 + 0.8 * e->stubborn) - (better ? 0.08 : 0.0);
    e->lastScore = score;
    if (e->goodwill <= 0) {
        e->candidateFor = kNoId;
        b->candidates.erase(std::remove(b->candidates.begin(), b->candidates.end(), e->id), b->candidates.end());
        e->lastAnswer = "Walked away.";
        r.message = e->name + " has had enough haggling and takes another job.";
        return r;
    }
    // A vague counter: you never hear the exact number.
    std::string say;
    if (score > -0.3) say = better ? "\"We're close. A little more and we have a deal.\"" : "\"Close, but not there yet.\"";
    else if (score > -0.8) say = e->stubborn > 0.6 ? "\"I told you what I need. The pay isn't there.\"" : "\"Some way to go. Pay, or something I care about.\"";
    else say = "\"We're far apart.\"";
    if (o.maxHoursWeek < 30 && e->wants[WantPay] > 0.3) say += " \"And I need real hours, not a few a week.\"";
    if (e->goodwill < 0.25) say += " They look at the door.";
    e->lastAnswer = say;
    r.message = e->name + ": " + say;
    r.ok = false;   // still talking: not a done deal
    return r;
}

void World::openCandidacy(Employee& e, Id business, Rng& rng) {
    e.candidateFor = business;
    e.lastAnswer.clear();
    e.stubborn = clampValue(1.0 - e.trait[TraitFlexibility] + rng.range(-0.25, 0.25), 0.05, 0.95);
    e.floorWage = std::max(data.economy.minWage, std::round(e.expectedWage * rng.range(0.86, 0.97) * 4.0) / 4.0);
    e.goodwill = rng.range(0.55, 0.95);
    e.lastScore = -9;
    e.interviewLeft = 30 + 15 * rng.rangeInt(0, 2);
    e.interviewDay = -1;
    e.wantsAsked = false;
    // Good people go fast.
    e.candidateUntil = day + (e.skill > 0.65 ? rng.rangeInt(3, 6) : rng.rangeInt(5, 12));
}

CommandResult World::askWhatTheyWant(Id candidate) {
    Employee* e = findEmployee(candidate);
    if (!e || e->candidateFor == kNoId || e->employer != kNoId) return CommandResult::fail("That person is not a candidate.");
    if (e->wantsAsked) return CommandResult::fail("You already asked; they told you what they will tell you.");
    if (player.minutesLeft < 10) return CommandResult::fail("Not enough time left today.");
    player.minutesLeft -= 10;
    e->wantsAsked = true;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(candidate) * 337u, 0xA5Au));
    int top = WantRetirement;
    for (int w = WantRetirement; w < kWantCount; ++w) if (e->wants[static_cast<size_t>(w)] > e->wants[static_cast<size_t>(top)]) top = w;
    e->wantsKnown |= (1u << top);
    // Stubborn people name a firm number (a bit above what they would take); dealers give a range.
    std::string money;
    if (e->stubborn > 0.6) {
        money = "\"I need " + dollarsPerHour(std::ceil(e->expectedWage * rng.range(1.02, 1.1) * 4.0) / 4.0) + ". That's not negotiable.\"";
    } else {
        const double lo = std::floor(e->expectedWage * rng.range(0.9, 1.0) * 4.0) / 4.0;
        const double hi = std::ceil(e->expectedWage * rng.range(1.08, 1.2) * 4.0) / 4.0;
        money = "\"Somewhere between " + dollarsPerHour(lo) + " and " + dollarsPerHour(hi) + ", depending on the package.\"";
    }
    const std::string perk = std::string("\"What I'd really like: ") + wantName(top) + ".\"";
    e->notes.push_back("Asked what they want: " + money + " " + perk);
    CommandResult r;
    r.ok = true;
    r.message = e->name + ": " + money + " " + perk;
    return r;
}

CommandResult World::offerPromotion(Id employee, int rank, const JobTerms& termsIn) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (rank <= e->rank || rank > 2) return CommandResult::fail("Pick a higher position.");
    if (rank == 2) {
        for (Id pid : b->staff) {
            if (pid != employee && people[static_cast<size_t>(pid)].rank == 2) return CommandResult::fail(b->name + " already has a manager.");
        }
    }
    if (termsIn.wage < data.economy.minWage) return CommandResult::fail("Below the minimum wage.");
    CommandResult r;
    if (!spendTime("negotiate", false, r)) return r;
    // A bigger job means a bigger ask: they judge the new contract against what the role is worth to them.
    Employee judge = *e;
    judge.expectedWage = std::max(e->wage, e->expectedWage) * (rank == 2 ? 1.22 : 1.1);
    const double score = offerScore(judge, termsIn) * (1.0 - 0.3 * e->stubborn) + 0.1 * (e->ambition >= rank ? 1.0 : 0.0);
    if (score >= -0.1) {
        e->terms = termsIn;
        e->wage = std::round(termsIn.wage * 100.0) / 100.0;
        e->terms.wage = e->wage;
        e->expectedWage = std::max(e->expectedWage, e->wage);
        e->rank = static_cast<std::int8_t>(rank);
        e->pendingRank = -1;
        e->morale = std::min(1.0, e->morale + (e->ambition >= rank ? 0.18 : 0.06));
        e->loyalty = std::min(1.0, e->loyalty + 0.08);
        e->lastAsk = day;
        r.message = e->name + " signs the new contract and is now " + rankName(rank) + " at " + dollarsPerHour(e->wage) + ".";
        return r;
    }
    e->pendingRank = static_cast<std::int8_t>(rank);
    e->morale = std::max(0.0, e->morale - 0.04);
    r.message = e->name + (score > -0.5 ? ": \"I'd love the job, but the package has to match it.\"" : ": \"For that much more work? No.\"");
    return r;
}

CommandResult World::changeTerms(Id employee, const JobTerms& termsIn) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (termsIn.wage < data.economy.minWage) return CommandResult::fail("Below the minimum wage.");
    CommandResult r;
    if (!spendTime("set_wage", false, r)) return r;
    JobTerms current = e->terms;
    current.wage = e->wage;
    const double before = offerScore(*e, current);
    const double after = offerScore(*e, termsIn);
    e->terms = termsIn;
    e->wage = std::round(termsIn.wage * 100.0) / 100.0;
    e->terms.wage = e->wage;
    // Cuts sting more than raises please.
    const double delta = after - before;
    e->morale = clampValue(e->morale + (delta >= 0 ? 0.25 * delta : 0.45 * delta), 0.0, 1.0);
    if (delta > 0.05) e->loyalty = std::min(1.0, e->loyalty + 0.05);
    r.message = e->name + "'s terms are updated" + (delta > 0.05 ? "; they are pleased." : (delta < -0.05 ? "; they are not happy about it." : "."));
    return r;
}

// ---- Owner shifts --------------------------------------------------------------------------

ShiftPreview World::previewShift(Id id, int startH, int endH, int role) const {
    ShiftPreview p;
    const Business* b = findBusiness(id);
    if (!b || endH <= startH) return p;
    p.minutes = (endH - startH) * 60;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b->type)];
    const int weekday = weekdayOf(day);
    const int coreRole = data.roleIndex(t.staffRole);
    double lostWithout = 0;
    double lostWith = 0;
    for (int h = startH; h < endH; ++h) {
        if (!b->openToday(weekday, h)) continue;
        const double visits = b->expectedDemand[static_cast<size_t>(h)];
        p.customers += visits;
        double minutes = 0;
        int onShift = 0;
        for (Id pid : b->staff) {
            const Employee& e = people[static_cast<size_t>(pid)];
            if (e.role != coreRole || !e.shifts[static_cast<size_t>(weekday)].covers(h)) continue;
            minutes += 60.0 * clampValue(0.7 + 0.5 * e.skill - 0.3 * e.fatigue, 0.3, 1.3);
            ++onShift;
        }
        p.staffOnShift = std::max(p.staffOnShift, onShift);
        const double capacity = minutes / std::max(1.0, t.visitMinutes);
        const double ownerCap = 60.0 * (0.7 + 0.5 * player.ownerSkill) * (role == RoleServe ? 1.0 : (role == RoleCoach ? 0.5 : 0.0)) / std::max(1.0, t.visitMinutes);
        lostWithout += std::max(0.0, visits - capacity);
        lostWith += std::max(0.0, visits - capacity - ownerCap);
    }
    p.lostWithout = lostWithout;
    p.lostWith = lostWith;
    switch (role) {
    case RoleServe: p.note = "You work the floor: more customers served, and the team likes seeing you there."; break;
    case RoleCoach: p.note = "You work beside the team: half the serving, but their skill and morale grow and you learn what they are really like."; break;
    case RoleBackOffice: p.note = "You handle the books, orders and paperwork: the weekly books get done and stock waste drops."; break;
    case RoleObserve: p.note = "You watch how the place runs: tomorrow's briefing gets notes on queues, prices and service."; break;
    default: break;
    }
    return p;
}

CommandResult World::workShiftAs(Id id, int startH, int endH, int role) {
    if (role < 0 || role >= kOwnerRoleCount) return CommandResult::fail("Unknown role.");
    CommandResult r = workShift(id, startH, endH);
    if (!r.ok) return r;
    Business* b = findBusiness(id);
    b->ownerRole = static_cast<std::int8_t>(role);
    r.message = std::string("You are on today's roster (") + ownerRoleName(role) + ") from " + std::to_string(startH) + ":00 to " + std::to_string(endH) + ":00.";
    return r;
}

} // namespace gp

namespace gp {

// ---- Daily people events -------------------------------------------------------------------

void World::morningPeople(Day today, Rng& rng) {
    for (Employee& e : people) {
        if (!e.active) continue;
        // Background checks ordered yesterday come back.
        if (e.backgroundReady >= 0 && today >= e.backgroundReady && !e.backgroundChecked) {
            e.backgroundChecked = true;
            narrow(e.traitLo[TraitHonesty], e.traitHi[TraitHonesty], e.trait[TraitHonesty], 0.05);
            const std::string result = e.redFlag ? "Red flag: dismissed from a previous job over missing cash."
                                                 : "Clean: no record, and past employment checks out.";
            e.notes.push_back("Background check: " + result);
            if (e.candidateFor != kNoId) addInbox("note", "Background check: " + e.name, result, {}, 0, today);
        }
        if (e.employer == kNoId) continue;
        const Business& b = businesses[static_cast<size_t>(e.employer)];
        if (b.state != BizState::Open) continue;
        const Shift& sh = e.shifts[static_cast<size_t>(weekdayOf(today))];
        if (!sh.works()) continue;
        // Unreliable or unhappy people sometimes do not show up.
        const double chance = (1.0 - e.trait[TraitReliability]) * 0.05 + std::max(0.0, 0.45 - e.morale) * 0.08;
        if (rng.chance(chance)) {
            e.absentDay = today;
            ++e.absences;
        }
    }
}

void World::eveningPeople(Day today, Rng& rng) {
    const int weekday = weekdayOf(today);
    const bool firstOfMonth = dayOfMonthOf(today) == 1;
    for (Business& b : businesses) {
        if (!b.playerOwned || b.state != BizState::Open) continue;
        const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];

        // What the owner's shift achieved.
        if (b.ownerShiftStart >= 0) {
            const int hours = b.ownerShiftEnd - b.ownerShiftStart;
            for (Id pid : b.staff) {
                Employee& e = people[static_cast<size_t>(pid)];
                if (!e.shifts[static_cast<size_t>(weekday)].works()) continue;
                e.morale = std::min(1.0, e.morale + 0.004 * hours);
                if (b.ownerRole == RoleCoach) {
                    e.skill = std::min(0.99, e.skill + 0.0015 * hours * (1.0 - e.skill));
                    e.morale = std::min(1.0, e.morale + 0.006 * hours);
                    narrow(e.shownLo, e.shownHi, e.skill, std::max(0.03, (e.shownHi - e.shownLo) * 0.7));
                    for (int k = 0; k < kTraitCount; ++k) {
                        double& lo = e.traitLo[static_cast<size_t>(k)];
                        double& hi = e.traitHi[static_cast<size_t>(k)];
                        narrow(lo, hi, e.trait[static_cast<size_t>(k)], std::max(0.05, (hi - lo) * 0.35));
                    }
                }
            }
            if (b.ownerRole == RoleBackOffice && hours >= 3) {
                b.booksDone = true;
            }
            if (b.ownerRole == RoleObserve) {
                const DayStats* st = b.history.empty() ? nullptr : &b.history.back();
                std::string obs = "You watched " + b.name + " today: ";
                if (st && st->demand > 0) {
                    const double lostShare = (st->lostCapacity + 0.0) / std::max(1.0, st->demand);
                    obs += lostShare > 0.08 ? "queues sent people away at the busy hours. " : "the floor kept up with customers. ";
                    obs += st->lostStockUnits > 0 ? "Some shelves ran empty. " : "Shelves stayed stocked. ";
                }
                double priceIdx = 0;
                int n = 0;
                for (size_t p = 0; p < b.products.size(); ++p) {
                    const double m = marketPrice(b.type, static_cast<int>(p));
                    if (m > 0) {
                        priceIdx += b.products[p].price / m;
                        ++n;
                    }
                }
                if (n > 0) {
                    priceIdx /= n;
                    obs += priceIdx > 1.08 ? "Several customers balked at prices." : (priceIdx < 0.92 ? "Customers remarked on the low prices." : "Nobody blinked at the prices.");
                }
                briefing.push_back(obs);
            }
        }

        if (b.strikeUntil >= today) continue;

        // Open hours tomorrow with nobody scheduled: warn the owner (self-serve places can run unstaffed).
        if (!t.selfServe) {
            const int tomorrow = (weekday + 1) % kDaysPerWeek;
            std::string gaps;
            for (const ShiftGap& g : shiftGaps(b)) {
                if (g.weekday != tomorrow) continue;
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%s%02d:00-%02d:00", gaps.empty() ? "" : ", ", g.from, g.to);
                gaps += buf;
            }
            if (!gaps.empty()) {
                addInbox("note", "Nobody on shift tomorrow at " + b.name,
                         "These open hours have no one scheduled: " + gaps + ". Customers who come then will leave. Schedule someone, work it yourself or close those hours.",
                         {}, 0, today);
            }
        }

        // Managers rebuild the schedule every Sunday night for the week ahead.
        if (weekday == 6) {
            for (Id pid : b.staff) {
                if (people[static_cast<size_t>(pid)].rank >= 2) {
                    scheduleStaff(b);
                    break;
                }
            }
        }

        // Ambitious people who have proved themselves ask to move up.
        for (Id pid : b.staff) {
            Employee& e = people[static_cast<size_t>(pid)];
            if (e.rank >= 2 || e.ambition <= e.rank || e.morale < 0.55 || today - e.hiredDay < 60 * (e.rank + 1) || today - e.lastAsk < 45) continue;
            if (!rng.chance(0.012)) continue;
            e.lastAsk = today;
            const int next = e.rank + 1;
            addInbox("promotion", e.name + " asks for a promotion",
                     e.name + " would like to become " + std::string(rankName(next)) + ". It comes with a raise; turning them down will sting.",
                     {"Promote", "Not yet"}, 1, today + 3, e.id, b.id, next);
        }

        // People ask for better terms: a raise, or the benefit they care about most.
        for (Id pid : b.staff) {
            Employee& e = people[static_cast<size_t>(pid)];
            if (b.unionized || today - e.lastAsk < 45 || today - e.hiredDay < 30) continue;
            JobTerms current = e.terms;
            current.wage = e.wage;
            const double score = offerScore(e, current);
            const double chance = (score < -0.05 ? 0.04 : 0.0) + (e.ambition >= 1 && e.morale > 0.5 ? 0.008 : 0.0);
            if (!rng.chance(chance)) continue;
            e.lastAsk = today;
            int best = WantPay;
            double bestW = 0;
            for (int w = 1; w < kWantCount; ++w) {
                const double wv = e.wants[static_cast<size_t>(w)];
                const bool has = (w == WantRetirement && current.retirementMatch >= 0.03) || (w == WantInsurance && current.healthInsurance) ||
                                 (w == WantBonus && current.bonusPct >= 0.05) || (w == WantProfitShare && current.profitShare >= 0.02) ||
                                 (w == WantOvertime && current.overtimeMult >= 2.0) || (w == WantTimeOff && current.paidDaysOff >= 10) ||
                                 (w == WantSchedule && current.fixedSchedule);
                if (!has && wv > bestW && wv > e.wants[WantPay] * 0.6) {
                    bestW = wv;
                    best = w;
                }
            }
            if (best == WantPay) {
                const double ask = std::max(e.wage + 0.5, std::round(e.expectedWage * 1.04 * 4.0) / 4.0);
                addInbox("raise", e.name + " asks for a raise",
                         e.name + " would like " + dollarsPerHour(ask) + " instead of " + dollarsPerHour(e.wage) + ". Morale " + pctText(e.morale) + ".",
                         {"Agree", "Meet halfway", "Refuse"}, 2, today + 3, e.id, b.id, ask);
            } else {
                e.wantsKnown |= (1u << best);
                addInbox("benefit", e.name + " asks for " + wantName(best),
                         e.name + " has been thinking about " + wantName(best) + " and would like it added to their contract.",
                         {"Agree", "Refuse"}, 1, today + 3, e.id, static_cast<Id>(best), 0);
            }
        }

        // Profit sharing is paid on the 1st from last month's profit.
        if (firstOfMonth) {
            Money profit = 0;
            const size_t n = b.history.size();
            for (size_t k = 0; k < 30 && k < n; ++k) profit += b.history[n - 1 - k].profit;
            if (profit > 0) {
                for (Id pid : b.staff) {
                    const Employee& e = people[static_cast<size_t>(pid)];
                    if (e.terms.profitShare <= 0) continue;
                    const Money share = toCents(toDollars(profit) * e.terms.profitShare);
                    if (share > 0) payFromBusiness(b, share, Account::Wages, "Profit share: " + e.name);
                }
            }
        }

        // Unions: a larger crew that feels unheard may organise.
        const int headcount = static_cast<int>(b.staff.size());
        if (!b.unionized && headcount >= kUnionThreshold && firstOfMonth) {
            double morale = 0;
            for (Id pid : b.staff) morale += people[static_cast<size_t>(pid)].morale;
            morale /= headcount;
            if (morale < 0.62 && rng.chance(0.15 + (0.62 - morale))) {
                bool pending = false;
                for (const InboxItem& item : inbox) pending = pending || (!item.resolved && item.kind == "union_drive" && item.refA == b.id);
                if (!pending) {
                    addInbox("union_drive", "Staff at " + b.name + " want a union",
                             "Most of the " + std::to_string(headcount) + " staff signed cards for a union. Recognising it means one agreement for everyone "
                             "instead of one-on-one deals. Fighting it costs a consultant and goodwill, and may fail.",
                             {"Recognise the union", "Campaign against it ($2,500)"}, 0, today + 5, b.id);
                }
            }
        }
        if (b.unionized && b.unionRenewal >= 0 && today >= b.unionRenewal) {
            bool pending = false;
            for (const InboxItem& item : inbox) pending = pending || (!item.resolved && item.kind == "union_contract" && item.refA == b.id);
            if (!pending) {
                b.unionRenewal = today + 365;
                const double ask = std::round(b.unionTerms.wage * 1.04 * 4.0) / 4.0;
                addInbox("union_contract", "Union agreement at " + b.name + " is up",
                         "The union asks for a wage floor of " + dollarsPerHour(ask) + " (from " + dollarsPerHour(b.unionTerms.wage) +
                             ") and two more paid days off. Counter-offering may end in a short strike.",
                         {"Accept", "Counter with half", "Refuse"}, 0, today + 5, b.id, kNoId, ask);
            }
        }
        (void)t;
    }
}

// ---- Promotions and shift gaps -----------------------------------------------------------

CommandResult World::promote(Id employee, int rank) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (rank < 0 || rank > 2) return CommandResult::fail("Unknown rank.");
    if (rank == e->rank) return CommandResult::fail(e->name + " already holds that position.");
    if (rank == 2) {
        for (Id pid : b->staff) {
            if (pid != employee && people[static_cast<size_t>(pid)].rank == 2) return CommandResult::fail(b->name + " already has a manager.");
        }
    }
    if (rank > e->rank) {
        // A promotion is a whole new contract: see offerPromotion.
        JobTerms t = e->terms;
        t.wage = std::round(e->wage * (rank == 2 ? 1.25 : 1.12) * 4.0) / 4.0;
        return offerPromotion(employee, rank, t);
    }
    CommandResult r;
    if (!spendTime("set_wage", false, r)) return r;
    const bool up = rank > e->rank;
    if (up) {
        const double raise = rank == 2 ? 1.2 : 1.1;
        e->wage = std::round(e->wage * raise * 4.0) / 4.0;
        e->expectedWage = std::max(e->expectedWage, e->wage);
        e->morale = std::min(1.0, e->morale + (e->ambition >= rank ? 0.18 : 0.06));
        e->loyalty = std::min(1.0, e->loyalty + 0.08);
    } else {
        e->morale = std::max(0.0, e->morale - 0.25);
    }
    e->terms.wage = e->wage;
    e->rank = static_cast<std::int8_t>(rank);
    e->lastAsk = day;
    r.message = e->name + (up ? " is now " : " is moved back to ") + rankName(rank) + (up ? " at " + dollarsPerHour(e->wage) + "." : ".");
    return r;
}

std::vector<ShiftGap> World::shiftGaps(const Business& b) const {
    std::vector<ShiftGap> gaps;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    const int role = data.roleIndex(t.staffRole);
    for (int wd = 0; wd < kDaysPerWeek; ++wd) {
        int runStart = -1;
        for (int h = 0; h <= kHoursPerDay; ++h) {
            bool gap = false;
            if (h < kHoursPerDay && b.openToday(wd, h)) {
                gap = true;
                for (Id pid : b.staff) {
                    const Employee& e = people[static_cast<size_t>(pid)];
                    if (e.role == role && e.shifts[static_cast<size_t>(wd)].covers(h)) {
                        gap = false;
                        break;
                    }
                }
            }
            if (gap && runStart < 0) runStart = h;
            if (!gap && runStart >= 0) {
                gaps.push_back(ShiftGap{wd, runStart, h});
                runStart = -1;
            }
        }
    }
    return gaps;
}

} // namespace gp
