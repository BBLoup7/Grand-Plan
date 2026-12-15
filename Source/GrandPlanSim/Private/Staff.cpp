// Staff as people to manage: how well they work, how happy they are, whether they will stay,
// reviews, training and certificates, agency temps and seasonal hires, and the support jobs
// (bookkeeping, HR, operations) a bigger business needs.
#include "GrandPlanSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gp {

namespace {
std::string dollarsPerHour(double wage) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "$%.2f/h", wage);
    return buf;
}

const char* kSupportRoles[] = {"bookkeeper", "hr", "manager"};
const int kSupportMinStaff[] = {6, 8, 10};

double dailyLeaveChance(const World& w, const Business& b, const Employee& e, double& quit, double& poach) {
    quit = std::max(0.0, 0.35 - e.morale) * 0.06;
    poach = 0;
    if (!e.temp && e.skill > 0.62 && e.wage < e.expectedWage * 1.05) {
        poach = 0.0016 * (e.skill - 0.6) * 10.0 * (1.0 - e.loyalty);
        if (w.hasSupport(b, "hr")) poach *= 0.6;
    }
    return quit + poach;
}
} // namespace

bool World::isSupportRole(int role) const {
    if (role < 0 || role >= static_cast<int>(data.roles.size())) return false;
    for (const char* id : kSupportRoles) if (data.roles[static_cast<size_t>(role)].id == id) return true;
    return false;
}

int World::supportRoleMinStaff(int role) const {
    if (role < 0 || role >= static_cast<int>(data.roles.size())) return 0;
    for (size_t i = 0; i < 3; ++i) if (data.roles[static_cast<size_t>(role)].id == kSupportRoles[i]) return kSupportMinStaff[i];
    return 0;
}

bool World::hasSupport(const Business& b, const std::string& roleId) const {
    const int role = data.roleIndex(roleId);
    if (role < 0) return false;
    for (Id pid : b.staff) {
        const Employee& e = people[static_cast<size_t>(pid)];
        if (e.role == role && e.trainingUntil < day) return true;
    }
    return false;
}

double World::certEffect(const Business& b, const std::string& effect) const {
    if (b.staff.empty()) return 0;
    double total = 0;
    for (Id pid : b.staff) {
        const Employee& e = people[static_cast<size_t>(pid)];
        for (int c : e.courses) {
            const TrainingDef& def = data.training[static_cast<size_t>(c)];
            if (def.effect != effect) continue;
            // A certificate course counts only once it was passed.
            if (def.cert && std::find(e.certs.begin(), e.certs.end(), c) == e.certs.end()) continue;
            total += def.value;
        }
    }
    return std::min(0.25, total / static_cast<double>(b.staff.size()));
}

StaffStats World::staffStats(const Employee& e) const {
    StaffStats s;
    s.performance = e.performance;
    s.satisfaction = e.morale;
    const Business* b = findBusiness(e.employer);
    if (!b) return s;
    double quit = 0, poach = 0;
    const double daily = dailyLeaveChance(*this, *b, e, quit, poach);
    s.leaveRisk = e.temp ? 0.0 : 1.0 - std::pow(1.0 - std::min(0.5, daily), 90.0);
    if (e.temp) s.leaveWhy = e.seasonal ? "seasonal contract" : "agency temp";
    else if (poach > quit) s.leaveWhy = "rivals could pay more";
    else if (e.fatigue > 0.5) s.leaveWhy = "worn out";
    else if (e.wage < e.expectedWage * 0.98) s.leaveWhy = "pay below what they could get";
    else if (e.morale < 0.45) s.leaveWhy = "unhappy with the job";
    else if (e.ambition == 3 && day - e.hiredDay > 365) s.leaveWhy = "dreams of their own business";
    else s.leaveWhy = "settled";
    const double hours = weeklyHours(e);
    s.cost30 = toCents((hours * e.wage * (1.0 + data.economy.payrollLoad) + e.terms.benefitsPerDay(hours) * 7.0) * 30.0 / 7.0);
    const Day since = e.lastReview >= 0 ? e.lastReview : e.hiredDay;
    s.daysSinceReview = day - since;
    s.reviewDue = s.daysSinceReview >= 90 && !e.temp;
    // Value: the share of gross profit their hours and skill produce, or what a support job saves.
    const Statement st = statement(*b, day - 29, day);
    const int core = data.roleIndex(data.types[static_cast<size_t>(b->type)].staffRole);
    if (e.role == core) {
        double mine = 0, all = 0;
        for (Id pid : b->staff) {
            const Employee& o = people[static_cast<size_t>(pid)];
            if (o.role != core) continue;
            const double w = weeklyHours(o) * (0.6 + 0.6 * o.performance);
            all += w;
            if (o.id == e.id) mine = w;
        }
        s.valueAdded = (all > 0 ? toCents(toDollars(st.gross) * mine / all) : 0) - s.cost30;
    } else if (data.roles[static_cast<size_t>(e.role)].id == "bookkeeper") {
        s.valueAdded = toCents(data.economy.accountingServiceWeekly * 30.0 / 7.0) - s.cost30;
    } else if (data.roles[static_cast<size_t>(e.role)].id == "manager") {
        s.valueAdded = toCents(toDollars(st.gross) * 0.05 + toDollars(st.spoilage) * 0.2) - s.cost30;
    } else {
        s.valueAdded = -s.cost30;
    }
    return s;
}

CommandResult World::reviewEmployee(Id employee, int outcome) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (outcome < ReviewPraise || outcome > ReviewWarning) return CommandResult::fail("Unknown outcome.");
    if (e->temp) return CommandResult::fail("Temps are reviewed by their agency.");
    if (e->lastReview >= 0 && day - e->lastReview < 30) return CommandResult::fail(e->name + " had a review less than a month ago.");
    CommandResult r;
    const bool hr = hasSupport(*b, "hr");
    if (hr) r.ok = true;
    else if (!spendTime("review_employee", false, r)) return r;
    const double perf = e->performance;
    const bool good = perf >= 0.6;
    const bool weak = perf < 0.42;
    std::string reaction;
    switch (outcome) {
    case ReviewPraise:
        e->morale = std::min(1.0, e->morale + (good ? 0.08 : 0.03));
        if (weak) {
            e->performance = std::max(0.0, e->performance - 0.02);
            reaction = "They took it as a sign that the current pace is fine.";
        } else {
            reaction = good ? "They walked out a few inches taller." : "They seemed pleased.";
        }
        break;
    case ReviewRaise: {
        const double old = e->wage;
        e->wage = std::round(e->wage * 1.05 * 4.0) / 4.0;
        e->terms.wage = e->wage;
        e->expectedWage = std::max(e->expectedWage, e->wage);
        e->morale = std::min(1.0, e->morale + (good ? 0.14 : 0.08));
        e->loyalty = std::min(1.0, e->loyalty + 0.06);
        reaction = "Raise from " + dollarsPerHour(old) + " to " + dollarsPerHour(e->wage) + ".";
        if (weak) reaction += " The rest of the team noticed who got it.";
        if (weak) for (Id pid : b->staff) if (pid != employee) people[static_cast<size_t>(pid)].morale = std::max(0.0, people[static_cast<size_t>(pid)].morale - 0.03);
        break;
    }
    case ReviewBonus: {
        const Money bonus = toCents(e->wage * std::max(20.0, weeklyHours(*e)) * (1.0 + data.economy.payrollLoad));
        payFromBusiness(*b, bonus, Account::Wages, "Bonus: " + e->name, BudgetWages);
        e->morale = std::min(1.0, e->morale + (good ? 0.10 : 0.04));
        e->loyalty = std::min(1.0, e->loyalty + 0.03);
        reaction = "A one-week bonus of " + formatMoney(bonus) + ".";
        break;
    }
    default: {
        // A warning works on people who know they slipped, and stings people who did not.
        if (weak || perf < 0.5) {
            const double resolve = e->trait[TraitReliability];
            e->performance = std::min(1.0, e->performance + 0.04 + 0.08 * resolve);
            e->morale = std::max(0.0, e->morale - 0.1);
            reaction = resolve > 0.55 ? "They promised to pick it up, and seemed to mean it." : "They nodded. Hard to say if it landed.";
        } else {
            e->morale = std::max(0.0, e->morale - 0.25);
            e->loyalty = std::max(0.0, e->loyalty - 0.1);
            reaction = "They think it was unfair. Their numbers were fine.";
        }
        break;
    }
    }
    // A proper conversation tells you more about someone.
    e->shownLo = e->shownLo + 0.5 * (e->skill - 0.04 - e->shownLo);
    e->shownHi = e->shownHi + 0.5 * (e->skill + 0.04 - e->shownHi);
    e->lastReview = day;
    ++e->reviewsHad;
    r.message = (hr ? "HR ran " + e->name + "'s review. " : "Review done with " + e->name + ". ") + reaction;
    return r;
}

std::vector<int> World::coursesFor(const Employee& e) const {
    std::vector<int> out;
    const std::string& role = data.roles[static_cast<size_t>(e.role)].id;
    for (size_t c = 0; c < data.training.size(); ++c) {
        const TrainingDef& def = data.training[c];
        if (!def.forRole(role)) continue;
        const int ci = static_cast<int>(c);
        if (std::find(e.certs.begin(), e.certs.end(), ci) != e.certs.end()) continue;
        if (!def.cert && std::find(e.courses.begin(), e.courses.end(), ci) != e.courses.end()) continue;
        out.push_back(ci);
    }
    return out;
}

CommandResult World::startTraining(Id employee, int course, bool viaAssistant) {
    Employee* e = findEmployee(employee);
    if (!e) return CommandResult::fail("Unknown person.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    if (course < 0 || course >= static_cast<int>(data.training.size())) return CommandResult::fail("Unknown course.");
    if (e->temp) return CommandResult::fail("Temps are not trained on your money.");
    if (e->trainingUntil >= day) return CommandResult::fail(e->name + " is already away at training.");
    const std::vector<int> open = coursesFor(*e);
    if (std::find(open.begin(), open.end(), course) == open.end()) return CommandResult::fail("That course does not fit " + e->name + ".");
    const TrainingDef& def = data.training[static_cast<size_t>(course)];
    const Money cost = toCents(def.cost);
    if (budgetBlocks(*b, BudgetWages, cost)) return CommandResult::fail("Over the wages and staff budget this month.");
    CommandResult r;
    if (!spendTime("send_training", viaAssistant, r)) return r;
    payFromBusiness(*b, cost, Account::OtherExpense, "Training: " + def.name + " (" + e->name + ")", BudgetWages);
    e->training = course;
    e->trainingUntil = day + def.days;
    r.message = e->name + " is away for " + std::to_string(def.days) + (def.days == 1 ? " day" : " days") + " on " + def.name + " (" + formatMoney(cost) +
                "). Their shifts go uncovered unless you move someone." + (def.cert ? " There is an exam at the end; not everyone passes." : "");
    return r;
}

CommandResult World::hireTemp(Id business, int role, int days, bool seasonal, bool viaAssistant) {
    Business* b = findBusiness(business);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (role < 0) role = data.roleIndex(data.types[static_cast<size_t>(b->type)].staffRole);
    if (role < 0 || role >= static_cast<int>(data.roles.size())) return CommandResult::fail("Unknown role.");
    if (seasonal && (days < 30 || days > 120)) return CommandResult::fail("Seasonal contracts run 30 to 120 days.");
    if (!seasonal && (days < 1 || days > 30)) return CommandResult::fail("Agency temps are booked for 1 to 30 days.");
    CommandResult r;
    if (!spendTime("hire_temp", viaAssistant, r)) return r;
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), 0x7E3000u + people.size()));
    const Id pid = generatePerson(rng, role, seasonal ? -0.05 : -0.1);
    Employee& e = people[static_cast<size_t>(pid)];
    e.temp = true;
    e.seasonal = seasonal;
    e.tempUntil = day + days;
    if (!seasonal) {
        // The agency screens its people; seasonal hires come as they are.
        e.backgroundChecked = true;
        e.redFlag = false;
    }
    JobTerms terms = minimumTerms(business);
    terms.wage = std::max(terms.wage, std::round(e.expectedWage * (1.0 + (seasonal ? data.economy.seasonalMarkup : data.economy.tempMarkup)) * 4.0) / 4.0);
    employ(*b, e, terms);
    e.loyalty = 0.05;
    r.message = e.name + (seasonal ? " (seasonal)" : " (agency temp)") + " starts tomorrow, through " + isoDay(e.tempUntil) + ", at " + dollarsPerHour(e.wage) +
                ". You only learn how good they are by watching them work.";
    return r;
}

CommandResult World::requestTemps(Id business, int role, bool seasonal, bool viaAssistant) {
    Business* b = findBusiness(business);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (role < 0) role = data.roleIndex(data.types[static_cast<size_t>(b->type)].staffRole);
    if (role < 0 || role >= static_cast<int>(data.roles.size())) return CommandResult::fail("Unknown role.");
    CommandResult r;
    if (!spendTime("hire_temp", viaAssistant, r)) return r;
    for (const Id old : b->tempOffers) {
        Employee& o = people[static_cast<size_t>(old)];
        if (o.employer == kNoId) o.active = false;   // back to the agency
    }
    b->tempOffers.clear();
    Rng rng(mixSeed(seed, static_cast<std::uint64_t>(day), 0x7E3100u + people.size()));
    for (int i = 0; i < 3; ++i) {
        const Id pid = generatePerson(rng, role, seasonal ? -0.05 : -0.1);
        Employee& e = people[static_cast<size_t>(pid)];
        e.temp = true;
        e.seasonal = seasonal;
        e.candidateFor = kNoId;
        e.terms = minimumTerms(business);
        e.terms.wage = std::max(e.terms.wage, std::round(e.expectedWage * (1.0 + (seasonal ? data.economy.seasonalMarkup : data.economy.tempMarkup)) * 4.0) / 4.0);
        e.terms.maxHoursWeek = 20 + 5 * rng.rangeInt(0, 4);
        if (!seasonal) {
            // The agency screens and rates its people: the skill range you see is narrower, not exact.
            e.backgroundChecked = true;
            e.redFlag = false;
            e.shownLo = clampValue(e.skill - rng.range(0.08, 0.18), 0.0, 1.0);
            e.shownHi = clampValue(e.skill + rng.range(0.08, 0.18), 0.0, 1.0);
            const double rel = e.trait[TraitReliability] + rng.range(-0.1, 0.1);
            e.notes.push_back(rel > 0.7 ? "Agency: \"always on time\"" : (rel > 0.5 ? "Agency: \"solid\"" : "Agency: \"a few late starts\""));
        } else {
            e.notes.push_back("Seasonal pool: no screening, take them as they come.");
        }
        b->tempOffers.push_back(pid);
    }
    b->tempOffersDay = day;
    r.message = std::string(seasonal ? "Three seasonal profiles" : "Three agency profiles") + " to choose from, today only.";
    return r;
}

CommandResult World::hireTempProfile(Id business, Id person, int days) {
    Business* b = findBusiness(business);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->tempOffersDay != day || std::find(b->tempOffers.begin(), b->tempOffers.end(), person) == b->tempOffers.end())
        return CommandResult::fail("That profile is gone. Ask the agency again.");
    Employee& e = people[static_cast<size_t>(person)];
    if (e.seasonal && (days < 30 || days > 120)) return CommandResult::fail("Seasonal contracts run 30 to 120 days.");
    if (!e.seasonal && (days < 1 || days > 30)) return CommandResult::fail("Agency temps are booked for 1 to 30 days.");
    e.tempUntil = day + days;
    const JobTerms terms = e.terms;
    employ(*b, e, terms);
    e.loyalty = 0.05;
    b->tempOffers.erase(std::remove(b->tempOffers.begin(), b->tempOffers.end(), person), b->tempOffers.end());
    CommandResult r;
    r.ok = true;
    r.message = e.name + " starts tomorrow, through " + isoDay(e.tempUntil) + ", at " + dollarsPerHour(e.wage) + ", up to " +
                std::to_string(terms.maxHoursWeek) + " h a week.";
    return r;
}

CommandResult World::keepTemp(Id employee) {
    Employee* e = findEmployee(employee);
    if (!e || !e->temp) return CommandResult::fail("Not a temp.");
    Business* b = findBusiness(e->employer);
    if (!b || !b->playerOwned) return CommandResult::fail("That person does not work for you.");
    CommandResult r;
    if (!spendTime("hire", false, r)) return r;
    if (!e->seasonal) payFromBusiness(*b, toCents(data.economy.agencyBuyout), Account::Fees, "Agency placement fee: " + e->name, BudgetWages);
    e->temp = false;
    e->seasonal = false;
    e->tempUntil = -1;
    e->wage = std::max(data.economy.minWage, std::round(e->expectedWage * 1.02 * 4.0) / 4.0);
    e->terms.wage = e->wage;
    e->morale = std::min(1.0, e->morale + 0.12);
    e->loyalty = 0.25;
    r.message = e->name + " is now on your own payroll at " + dollarsPerHour(e->wage) + ".";
    return r;
}

bool World::staffDay(Business& b, Employee& e, bool worked, Rng& rng) {
    // Training ends: skills grow, exams are passed or not, and the market notices.
    if (e.training >= 0 && day > e.trainingUntil) {
        const TrainingDef& def = data.training[static_cast<size_t>(e.training)];
        e.skill = std::min(0.99, e.skill + def.skillGain * (1.0 - e.skill));
        if (def.effect == "finance") e.finance = std::min(0.98, e.finance + def.value);
        e.courses.push_back(e.training);
        bool passed = true;
        if (def.cert) {
            passed = rng.chance(std::min(0.98, def.passRate * (0.75 + 0.5 * e.skill)));
            if (passed) e.certs.push_back(e.training);
        }
        if (passed) e.expectedWage = std::round(e.expectedWage * (def.cert ? 1.04 : 1.02) * 4.0) / 4.0;
        e.morale = std::min(1.0, e.morale + (passed ? 0.06 : -0.04));
        if (b.playerOwned) {
            addInbox("note", e.name + (def.cert ? (passed ? " passed: " : " failed the exam: ") : " finished: ") + def.name,
                     passed ? (def.cert ? "Certified. Others will notice too: certified people are worth more on the market." : "Back at work with new skills.")
                            : "Back at work. They can sit the course again.",
                     {}, 0, day);
        }
        e.training = -1;
    }
    // Performance: what they actually got done, smoothed.
    if (worked) {
        const double today = clampValue(0.22 + 0.55 * e.skill + 0.25 * (e.morale - 0.5) - 0.25 * e.fatigue + 0.12 * (e.trait[TraitReliability] - 0.5) + rng.range(-0.08, 0.08),
                                        0.0, 1.0);
        e.performance = 0.96 * e.performance + 0.04 * today;
    }
    if (!b.playerOwned) return false;
    const bool hr = hasSupport(b, "hr");
    if (hr) e.morale = std::min(1.0, e.morale + 0.002);
    // Nobody likes being ignored: no review in four months wears on people.
    const Day since = e.lastReview >= 0 ? e.lastReview : e.hiredDay;
    if (!e.temp && !hr && day - since > 120) e.morale = std::max(0.0, e.morale - 0.002);
    auto leave = [&](const std::string& title, const std::string& body) {
        b.staff.erase(std::remove(b.staff.begin(), b.staff.end(), e.id), b.staff.end());
        addInbox("note", title, body, {}, 0, day);
        e.employer = kNoId;
        e.shifts.fill(Shift());
        e.temp = false;
        e.morale = 0.6;
    };
    if (e.temp && day > e.tempUntil) {
        leave(e.name + "'s contract ended", e.name + " finished at " + b.name + ". Book another temp or hire for the job.");
        return true;
    }
    double quit = 0, poach = 0;
    dailyLeaveChance(*this, b, e, quit, poach);
    if (poach > 0 && rng.chance(poach)) {
        leave(e.name + " was hired away", "A rival offered " + e.name + " more than you pay. Skilled, certified people get calls; pay and loyalty keep them.");
        return true;
    }
    return false;
}

} // namespace gp
