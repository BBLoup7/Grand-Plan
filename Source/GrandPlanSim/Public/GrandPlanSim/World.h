// Grand Plan simulation core: the whole simulated city and the player's commands.
//
// Time model (working assumption, see the design doc):
//  - One game day is one real day. During the day the player spends a 16-hour action
//    budget (960 minutes) on commands. Unused minutes are lost at midnight.
//  - Commands change settings at once (prices, hours, shifts...) or queue requests that are
//    resolved at midnight (loan applications, job postings, deliveries).
//  - runMidnight() simulates the business day that just ended hour by hour, for every
//    business, using the settings the player left. Then every AI business, bank and
//    employee reacts, and the clock moves to the next day with a fresh budget.
//  - catchUpTo() runs every missed midnight in order when the game starts again.
#pragma once

#include "GrandPlanSim/Core.h"
#include "GrandPlanSim/GameData.h"
#include "GrandPlanSim/Ledger.h"

#include <array>
#include <string>
#include <vector>

namespace gp {

enum class BizState : std::int8_t { Planning = 0, Setup = 1, Open = 2, Closed = 3, Bankrupt = 4 };
GP_API const char* bizStateName(BizState state);

enum class AiStyle : std::int8_t { Cautious = 0, Aggressive = 1, QualityFocused = 2, CostCutter = 3 };
GP_API const char* aiStyleName(AiStyle style);

struct Shift {
    std::int8_t start = 0; // hour, inclusive
    std::int8_t end = 0;   // hour, exclusive; start == end means a day off
    bool works() const { return end > start; }
    bool covers(int hour) const { return hour >= start && hour < end; }
    int hours() const { return works() ? end - start : 0; }
};

struct StockLot {
    double qty = 0;
    Day expires = 0;
    double unitCost = 0;
};

struct GP_API ProductState {
    double price = 0;
    double reorderPoint = 0; // reorder when stock + on order falls to this
    double orderUpTo = 0;    // ...up to this level
    double onOrder = 0;
    std::vector<StockLot> lots;
    double soldToday = 0;
    double lostToday = 0;    // units customers wanted but could not get (stockouts)
    // Ordering
    int supplier = -1;       // index into GameData::suppliers; -1 = the business's main supplier
    int ruleMode = 1;        // 0 manual only, 1 reorder when low, 2 order every N days
    int everyDays = 3;       // mode 2: order this often, enough to cover until the next delivery
    Day lastOrder = -1000;
    double avgDaily = 0;     // smoothed units sold per open day
    double spoiledToday = 0; // units thrown out last night
    double stock() const;
    double expiringWithin(Day today, int days) const; // units whose shelf life ends within `days`
};

// Open books: the owner builds their own groups (Revenue > Service > Men's cut ...) and sorts
// each week's bank lines into them. There is no "right" answer; badly sorted books just give
// misleading reports. Quick books sort into broad groups; an accounting firm sorts in detail.
enum BookCategory : int {
    BookSales = 0, BookSupplies, BookWages, BookRent, BookUtilities, BookMarketing, BookInsurance, BookFees, BookLoan, BookOwner, BookEquipment,
    kBookCategoryCount
};
GP_API const char* bookCategoryName(int category);

struct BookGroup {
    std::string name;
    int parent = -1;       // -1 = top level
    bool income = false;
};

struct BookItem {
    Day day = 0;
    std::string memo;
    Money amount = 0;  // cash in (+) or out (-)
    int answer = 0;    // what kind of money move it really is (BookCategory), used by quick books and the firm
    int chosen = -1;   // the group it was sorted into (-1 unsorted)
};

struct BookWorksheet {
    bool open = false;
    Day from = 0;              // first day covered
    Day to = 0;                // last day covered
    std::vector<BookItem> items;
    Money cashStart = 0;
    Money cashEnd = 0;
    Money taxableSales = 0;
    Money salesTax = 0;
    int lastErrors = -1;       // unused (kept for layout)
};

struct DayStats {
    Day day = 0;
    Money revenue = 0;       // net of sales tax
    Money cogs = 0;
    Money wages = 0;
    Money rent = 0;
    Money otherCosts = 0;
    Money profit = 0;
    Money cashEnd = 0;
    double demand = 0;       // visits that chose this business
    double served = 0;
    double lostCapacity = 0; // visits turned away by queues (staff or stations)
    double lostUnstaffed = 0; // visits that found nobody on shift (part of lostCapacity)
    double lostStockUnits = 0;
    Money lostStockRevenue = 0;
    std::array<float, kHoursPerDay> servedByHour{};
    std::array<float, kHoursPerDay> lostByHour{};
};

struct Review {
    Day day = 0;
    int stars = 3;
    int segment = 0;
    std::string text;
};

struct PermitState {
    int permit = 0;        // index into GameData::permits
    Day expires = 0;       // valid while day < expires
    Day readyDay = 0;      // pending applications become valid on this day
    bool pending = false;
    Day remindedOn = -1;
};

struct AdCampaign {
    int channel = 0;
    Money perDay = 0;
    Day endDay = 0;        // last day the campaign runs (inclusive)
    // Audience focus for channels you can target (bit masks): segments, age bands (young, middle, older), gender (men, women).
    std::uint8_t segMask = 0xFF;
    std::uint8_t ageMask = 7;
    std::uint8_t genderMask = 3;
};

// How well an ad reaches this business's customers.
struct AdReach {
    double fit = 1.0;                              // age and gender match with the business's customers
    double concentration = 1.0;                    // a narrow targeted audience gets more for the money
    std::array<double, kMaxSegments> perHundred{}; // awareness gained per $100, by segment
};

struct FixtureState {
    int fixture = 0;         // index into GameData::fixtures
    double condition = 1.0;  // 0..1; effects scale with it
    Day built = 0;
};
struct Business;
GP_API double fixtureLuck(const Business& b, const FixtureState& f);

// A vehicle or big piece of equipment a business owns or leases.
struct AssetState {
    int def = 0;             // index into GameData::assets
    bool used = false;       // bought second-hand
    bool leased = false;     // leased: no resale, monthly payment, returned at the end
    Day bought = 0;
    double condition = 1.0;  // 1 new .. 0 worn out; lower means more breakdowns
    Money cost = 0;          // purchase price (0 when leased)
    Money depreciated = 0;   // depreciation booked so far
    Id loan = kNoId;         // financing, if any
    Money leasePayment = 0;
    Day leaseEnd = -1;
    Day outUntil = -1;       // broken down: out of service until this day
    int breakdowns = 0;
};

// Who takes the till's cash to the bank.
enum CashMode : int { CashByOwner = 0, CashByStaff = 1, CashByGuards = 2 };

// A bill coming up, for the bills calendar.
struct UpcomingBill {
    Day day = 0;
    std::string what;
    Money amount = 0;
    std::string kind;   // rent, insurance, loan, tax, payroll, service
};

// An upgrade a business has added (upgrades.csv).
struct UpgradeState {
    int def = 0;
    Day since = 0;
    Day readyDay = 0;            // works from this day
};

// A monthly trade contract between two businesses: one supplies, the other buys.
struct TradeContract {
    Id id = kNoId;
    Id supplier = kNoId;
    Id buyer = kNoId;
    int link = 0;                // GameData::links
    Money monthly = 0;
    Day start = 0;
    Day end = 0;
    std::int8_t state = 0;       // 0 offered, 1 active, 2 ended
    Day offerUntil = 0;
    bool internal = false;       // both businesses are the player's
};

// What a business might be worth: a range, since every buyer sees it differently.
struct Valuation {
    Money low = 0, mid = 0, high = 0;
    Money earnings = 0;          // seller's discretionary earnings, last 12 months (annualised)
    double multiple = 0;         // applied to earnings
    Money assets = 0;            // equipment, stock and cash
    Money debt = 0;
    Money revenue = 0;           // annualised
    std::string basis;           // how the number was reached
    struct Line { std::string label; Money amount = 0; std::string note; };
    std::vector<Line> lines;     // breakdown that adds up to mid (before rounding)
    std::string appetite;        // how keen real buyers would be
    double buyerOdds = 0;        // 0..1, rough chance a buyer bites near mid in a month
};

// Who buys from a business, against who lives in the city and who its ads reach.
struct SegmentInsight {
    int segment = 0;
    double cityShare = 0;        // share of residents
    double nearShare = 0;        // share of people around the business at midday
    double customerShare = 0;    // share of recent customers
    double awareness = 0;
    double reputation = 0;
    double adReach = 0;          // reach per $100 of current campaigns
    double index = 0;            // customerShare / cityShare: 1 = buys like the city
    Money spendPerYear = 0;      // what this group spends on this kind of business, city-wide
};

// How a big purchase is paid for.
enum class AssetPay : std::int8_t { Cash = 0, Loan = 1, Lease = 2 };

struct AssetQuote {
    double price = 0;
    double down = 0;         // paid now
    double financed = 0;
    double rate = 0;
    int months = 0;
    double payment = 0;      // monthly loan or lease payment
    double runningMonthly = 0; // fuel or power, insurance and upkeep, a typical month
    double totalCost = 0;    // everything paid over the term (loans and leases)
    bool allowed = true;
    std::string why;         // when not allowed
};

// What the player can learn about a vacant space for a kind of business. Ranges, never certainties.
struct SpotReport {
    double salesLow = 0, salesMid = 0, salesHigh = 0; // dollars a day once people know you
    double month1Share = 0.45;   // early months: share of that while awareness builds
    Money rentMonthly = 0;
    double rentShareLow = 0, rentShareHigh = 0;       // rent as a share of sales
    int rivalsSameDistrict = 0;
    int rivalsNearby = 0;        // within about 3 km
    double footTraffic = 0;      // people around at midday
    int trafficLevel = 1;        // 0 quiet, 1 average, 2 busy
    double fit = 1.0;            // how well the local crowd matches this kind of business (1 = city average)
    std::string bestCrowd;       // the segment that likes it most here
    bool equipmentReady = false;
    int studyLevel = 0;          // 0 rough guess, 1 walked the block, 2 market study
    std::string confidence;      // "Rough guess", "Informed", "Researched"
    std::string siteNote;        // what a visit revealed about the site itself
    std::vector<std::string> unknowns;
};

struct SpotStudy {
    Id space = kNoId;
    int type = 0;
    int level = 0;
    Day day = 0;
};

// Personality traits, 0..1. Hidden; interviews, checks and working together reveal them.
enum Trait : int { TraitReliability = 0, TraitFriendliness, TraitTeamwork, TraitFlexibility, TraitHonesty, kTraitCount };
GP_API const char* traitName(int trait);

// What a person cares about in a job, beyond the hourly rate.
enum Want : int { WantPay = 0, WantRetirement, WantInsurance, WantBonus, WantProfitShare, WantOvertime, WantTimeOff, WantSchedule, kWantCount };
GP_API const char* wantName(int want);

// The terms of employment: an offer to a candidate, a current contract, or a union agreement.
struct GP_API JobTerms {
    double wage = 15;            // $ per hour
    double retirementMatch = 0;  // employer match, share of wages (0..0.06)
    bool healthInsurance = false;
    double bonusPct = 0;         // yearly bonus as a share of wages, accrued daily (0..0.15)
    double profitShare = 0;      // share of the business's monthly profit (0..0.10)
    double overtimeMult = 1.5;   // pay multiplier for hours past 40 a week (1.5..2.5)
    int paidDaysOff = 0;         // per year (0..30)
    int maxHoursWeek = 40;       // most hours they will be scheduled (20..50)
    bool fixedSchedule = false;  // the same shifts every week
    bool weekendsOff = false;
    // Extra cost per day on top of wages, in dollars, for someone working this many hours a week.
    double benefitsPerDay(double weeklyHours) const;
};

struct Employee {
    Id id = kNoId;
    std::string name;
    int role = 0;              // index into GameData::roles
    double skill = 0.5;        // core craft, 0..1 (hidden true value)
    double finance = 0.3;      // bookkeeping skill, used by assistants for the weekly books
    double shownLo = 0.2;      // the range the player sees until they know the person
    double shownHi = 0.8;
    bool specialist = false;
    double wage = 15;          // $ per hour
    double expectedWage = 15;  // what they ask for
    double morale = 0.7;
    double fatigue = 0.0;
    double loyalty = 0.3;
    int ambition = 0;          // 0 content, 1 team lead, 2 manager, 3 own business
    Id employer = kNoId;       // business id, kNoId when looking for work
    Id candidateFor = kNoId;   // business whose job posting they answered
    std::array<Shift, kDaysPerWeek> shifts{};
    Day hiredDay = 0;
    int streak = 0;            // consecutive days worked
    int assistantMinutesUsed = 0;
    bool active = true;        // false once they leave the city's labour market
    // ---- Personality and what they want --------------------------------------------------
    std::array<double, kTraitCount> trait{};      // true values
    std::array<double, kTraitCount> traitLo{};    // what the player knows (range)
    std::array<double, kTraitCount> traitHi{};
    std::array<double, kWantCount> wants{};       // weights, sum to 1
    std::uint32_t wantsKnown = 0;                 // bit per want the player has learned
    bool ambitionKnown = false;
    bool wageKnown = false;                       // their real minimum is known (else only the asking rate)
    std::uint64_t asked = 0;                      // interview questions already asked (bit per question)
    std::vector<std::string> notes;               // what the player learned, in plain words
    bool referencesChecked = false;
    bool backgroundChecked = false;
    Day backgroundReady = -1;                     // the check comes back on this day
    bool redFlag = false;                         // a past problem a background check would find
    int patience = 3;                             // unused since the haggle (goodwill replaced it)
    // ---- Haggling (round 5) ----------------------------------------------------------------
    double floorWage = 15;                        // below this no package will do: rent has to be paid
    double stubborn = 0.5;                        // 1: stuck on their numbers; 0: will trade pay for perks
    double goodwill = 0.7;                        // how much haggling they will put up with; 0 = they walk
    double lastScore = -9;                        // how close the previous offer came
    int interviewLeft = 45;                       // minutes they can give you today for questions
    Day interviewDay = -1;
    Day candidateUntil = -1;                      // they take another job after this day
    bool wantsAsked = false;                      // you asked what they are after
    std::int8_t pendingRank = -1;                 // a promotion waiting on a new contract
    std::string lastAnswer;                       // their reply to the latest offer
    JobTerms terms;                               // current contract (wage mirrors terms.wage)
    Day lastAsk = -100;                           // last time they asked for better terms
    int absences = 0;                             // no-shows while employed
    Day absentDay = -1;                           // day they did not show up
    std::int8_t rank = 0;                         // 0 staff, 1 shift lead, 2 manager
    // ---- Performance, growth and contract type -------------------------------------------
    double performance = 0.5;                     // smoothed day-to-day output, 0..1
    Day lastReview = -1;                          // -1: never reviewed (counts from hiredDay)
    int reviewsHad = 0;
    std::vector<int> certs;                       // training.csv courses passed with a certificate
    std::vector<int> courses;                     // every course taken
    int training = -1;                            // course in progress
    Day trainingUntil = -1;                       // away at training through this day
    bool temp = false;                            // agency temp or seasonal hire
    bool seasonal = false;
    Day tempUntil = -1;                           // the contract ends after this day
};

// What a player sees about one of their people.
struct StaffStats {
    double performance = 0.5;    // 0..1
    double satisfaction = 0.5;   // 0..1
    double leaveRisk = 0;        // chance they leave within 90 days
    std::string leaveWhy;        // the biggest reason
    Money valueAdded = 0;        // their share of gross profit over 30 days, minus what they cost
    Money cost30 = 0;            // wages, payroll tax and benefits over 30 days
    int daysSinceReview = 0;
    bool reviewDue = false;
};

enum ReviewOutcome : int { ReviewPraise = 0, ReviewRaise = 1, ReviewBonus = 2, ReviewWarning = 3 };

GP_API const char* rankName(int rank);

// A stretch of open hours on one weekday with nobody on shift.
struct ShiftGap {
    int weekday = 0;
    int from = 0;
    int to = 0;
};

struct Order {
    Id business = kNoId;
    int product = 0;
    double qty = 0;
    double unitCost = 0;     // after the bulk discount
    Day arrives = 0;
    int supplier = 0;
    double listCost = 0;     // supplier's unit price before the bulk discount
    Day placed = 0;
};

// What an order would cost, before it is placed.
// Monthly budget lines for a business. Every dollar a business spends lands in one.
enum BudgetCategory : int { BudgetStock = 0, BudgetWages, BudgetMarketing, BudgetUpkeep, BudgetOverhead, kBudgetCount };
GP_API const char* budgetCategoryName(int category);
GP_API int budgetCategoryOf(Account account); // -1 = not a budget line (tax, interest, loan payments)

struct OrderQuote {
    int supplier = 0;
    double qty = 0;
    double listCost = 0;      // per unit, before the bulk discount
    double unitCost = 0;      // per unit, after it
    double discount = 0;      // bulk discount for everything ordered from this supplier today
    double orderValue = 0;    // today's total with this supplier, list prices
    double deliveryFee = 0;
    double total = 0;         // this line plus the delivery fee
    Day arrives = 0;
    double nextTierAt = 0;    // order value that earns the next discount (0 = top tier)
    double nextTierDisc = 0;
    double shelfLifeDays = 0;
};

struct Loan {
    Id id = kNoId;
    int bank = 0;
    Id borrowerBusiness = kNoId; // kNoId: the player personally
    bool guaranteed = false;     // personal guarantee by the player
    bool creditLine = false;
    Money limit = 0;             // credit lines only
    Money balance = 0;           // outstanding principal
    Money original = 0;
    double rate = 0;             // annual
    int termMonths = 0;
    Money payment = 0;           // monthly, term loans only
    Day nextDue = 0;
    int missed = 0;
    bool closed = false;
    std::string purpose;
    bool card = false;           // a credit card (a credit line with statements and a high rate)
    bool frozen = false;         // in default: no more draws
    Money minimumDue = 0;        // lines and cards: this month's statement minimum
    Day dueDay = -1;             // ...due on this day
    int notices = 0;             // missed payments in a row (reminder, final notice, collections)
};

struct LoanApplication {
    Id id = kNoId;
    int bank = 0;
    Id borrowerBusiness = kNoId;
    Money amount = 0;
    int termMonths = 60;
    bool creditLine = false;
    int riskType = 0;            // business type used for the risk tier
    Day submitted = 0;
};

// A bank that declined a borrower will not look at a new application until this day.
struct BankCooldown {
    int bank = 0;
    Id borrowerBusiness = kNoId;
    Day until = 0;
};

struct JobPosting {
    Id business = kNoId;
    int role = 0;
};

// City plan: every district is a block of lots. Each lot has a zone that says what may go there.
enum class Zone : std::int8_t { Residential = 0, Commercial = 1, MixedUse = 2, Industrial = 3, Park = 4 };
GP_API const char* zoneName(Zone zone);
GP_API char zoneCode(Zone zone);   // R, C, M, I, P
constexpr Id kPlayerLandlord = -2; // a space or lot the player owns
constexpr int kLotsPerSide = 7;    // each district is a 7 x 7 block of lots

struct Lot {
    Id id = kNoId;
    int district = 0;
    int gx = 0, gy = 0;          // position on the city grid (lots)
    Zone zone = Zone::Residential;
    double landSqft = 10000;
    Id owner = kNoId;            // landlord id, or kPlayerLandlord
    std::vector<Id> units;       // commercial spaces built on it
    double households = 0;       // residential lots: homes here (not interactive)
    bool forSale = false;
    Day buildingReady = 0;       // construction finishes on this day
};

struct Space {
    Id id = kNoId;
    int district = 0;
    std::string kind;            // retail, restaurant, industrial
    double sqft = 1500;
    Id landlord = kNoId;         // landlord id, or kPlayerLandlord
    Id tenant = kNoId;           // business id
    double rentPerSqftYear = 20; // asking base rent, triple net
    int lastType = -1;           // business type of the last tenant; a matching fit-out is quick
    Id lot = kNoId;
    int fittedType = -1;         // equipment left behind by the last tenant
    int fittedTier = 0;
    double fittedCondition = 0;
    Day readyDay = 0;            // still under construction before this day
};

// One end of a money move.
enum class MoneyKind : std::int8_t { Personal = 0, Business = 1, Debt = 2 };
struct MoneyEnd {
    MoneyKind kind = MoneyKind::Personal;
    Id id = kNoId;           // business id or loan id
};

// A line on the money panel.
struct MoneyAccount {
    MoneyEnd end;
    std::string name;
    std::string kind;        // "cash", "line", "card", "loan"
    Money balance = 0;       // cash held, or amount owed
    Money available = 0;     // lines and cards: what can still be drawn
    Money limit = 0;
    double rate = 0;
    Money minimumDue = 0;
    Day dueDay = 0;
    bool frozen = false;
};

// A profit and loss statement for a span of days, with the usual subtotals.
struct Statement {
    Day from = 0, to = 0;
    Money revenue = 0, cogs = 0, gross = 0;
    Money wages = 0, rent = 0, utilities = 0, marketing = 0, insurance = 0, feesPermits = 0, spoilage = 0, other = 0, opex = 0;
    Money ebitda = 0, depreciation = 0, operating = 0, interest = 0, pretax = 0, tax = 0, net = 0;
    Money fees = 0, permits = 0;
    // The same costs grouped the way an accountant presents them.
    Money costOfSales = 0;   // goods sold and spoiled
    Money selling = 0;       // marketing and card fees
    Money admin = 0;         // rent, utilities, insurance, permits, services, other overhead
    Money people = 0;        // wages, payroll taxes and benefits
    // ...and by how they behave when sales move.
    Money variable = 0;      // rise and fall with sales: goods, spoilage, card fees
    Money semiVariable = 0;  // wages and utilities: follow the hours you open
    Money fixed = 0;         // rent, insurance, permits, depreciation, interest, services
    Money discretionary = 0; // marketing and other spending you choose month to month
    Money contribution = 0;  // sales minus variable costs
};

// Where cash is heading: sales follow the season and the week, costs follow recent habits,
// and rent, insurance and loan payments land on their dates.
struct CashForecast {
    std::vector<Money> cash;      // projected cash at the end of each future day
    std::vector<Money> revenue;   // projected sales each day
    Money revenue30 = 0;
    Money profit30 = 0;
    Money low = 0;
    Day lowDay = 0;
    int runwayDays = -1;          // days until cash runs out; -1 = not within the forecast
    Money breakEvenDaily = 0;     // daily sales that cover every cost
};

// A moving company's offer to move a business and its equipment.
struct MoveQuote {
    Id mover = kNoId;            // kNoId: move it yourself with a rented truck
    std::string name;
    Money price = 0;
    int days = 3;                // closed while moving
    double reliability = 0.9;
};

struct Landlord {
    Id id = kNoId;
    std::string name;
};

// The news feed reads like real media: press stories from local outlets and social posts
// from residents reacting to them.
struct NewsItem {
    Day day = 0;
    std::string category;
    std::string text;
    bool social = false;     // a post rather than a press story
    std::string outlet;      // press: the outlet's name; social: the poster's display name
    std::string handle;      // social: @handle
    std::string headline;    // press: the headline
    int likes = 0;
    int shares = 0;
    int replies = 0;
};

struct InboxItem {
    Id id = kNoId;
    Day day = 0;
    std::string kind;
    std::string title;
    std::string body;
    std::vector<std::string> options;
    int defaultOption = 0;
    int choice = -1;
    Day deadline = 0;            // resolved with the default at this day's midnight run
    Id refA = kNoId;
    Id refB = kNoId;
    double value = 0;
    bool resolved = false;
};

// The city's economy. It follows a slow, predictable cycle with some noise; consumer
// confidence leads spending by about three months, so a careful player can see turns coming.
struct MacroState {
    double period = 1800;        // days for one full cycle
    double phase = 0;            // radians at the world's start day
    double shock = 0;            // slow random drift added to the cycle
    double primeRate = 0.0675;
    double confidence = 100;     // consumer confidence index
    double unemployment = 0.042;
    double spending = 1.0;       // consumer spending, 1 = normal
    Day lastRateDecision = 0;
};

// A city event under way or announced (see events.csv).
struct CityEvent {
    int def = 0;
    int district = -1;   // -1 = the whole city
    Day announced = 0;
    Day start = 0;
    Day end = 0;         // last day it runs
};

struct MacroPoint {
    Day day = 0;
    double confidence = 100;
    double unemployment = 0.042;
    double primeRate = 0.0675;
    double spending = 1.0;
};

// What the player saw on a visit to another business: only what a customer could notice.
struct ScoutReport {
    Id business = kNoId;
    Day day = 0;
    int visitHour = 12;
    std::vector<double> prices;  // shelf or menu prices, per product
    int staffSeen = 0;           // working during the visit
    double customersPerHour = 0; // counted at the door
    double gaveUp = 0;           // share of customers seen leaving a queue
    double serviceSeen = 0;      // 0..1, impression of the service
    double qualitySeen = 0;      // 0..1, impression of the place and products
    int kitTier = 0;             // how the equipment looks (1 basic .. 3 premium)
    std::array<std::int8_t, kDaysPerWeek> openHour{};
    std::array<std::int8_t, kDaysPerWeek> closeHour{};
    bool hiring = false;         // a help-wanted sign in the window
};

// Public market figures for one industry.
struct IndustryStats {
    int type = 0;
    int open = 0;
    int setup = 0;
    int forSale = 0;
    int opened90 = 0;
    int closed90 = 0;
    int employees = 0;
    Money revenue30 = 0;          // all businesses, last 30 days
    Money revenuePrev30 = 0;      // the 30 days before
    double avgDailyRevenue = 0;   // per open business, dollars
    double priceIndex = 1.0;      // average basket price vs the reference price
    double rating = 0;            // average review stars
    double playerShare = 0;       // the player's share of the industry's sales
};

// What anyone in the city can see about a business without scouting it.
struct PublicCard {
    Money estRevenue30 = 0;       // rough estimate, within about 25%
    double rating = 0;
    int reviews = 0;
    int staff = 0;
    double priceIndex = 1.0;
    int ageDays = 0;
};

// The headline numbers of the player's whole empire, for the top bar.
struct EmpireSummary {
    Money personalCash = 0;
    Money businessCash = 0;      // all owned businesses
    Money debt = 0;              // personal and business loans
    Money netWorth = 0;          // what everything is worth minus what is owed
    Money profitYesterday = 0;   // all owned businesses
    Money profit30 = 0;
    Money revenue30 = 0;
    int businesses = 0;
    int employees = 0;
    std::vector<Money> dailyProfit; // last 30 days, oldest first, for the sparkline
};

struct Achievement {
    std::string id;
    std::string name;
    Day unlocked = -1;
};

struct Agent {
    std::int16_t home = 0;
    std::int16_t work = -1;      // district where they spend weekday daytime, -1 if none
    std::int16_t segment = 0;
};

// A deal in progress (a home sale): the commission is paid only if and when it closes.
struct PendingDeal {
    int product = 0;
    Day closes = 0;
    Money amount = 0;
    bool succeeds = true;
};

struct Business {
    Id id = kNoId;
    std::string name;
    int type = 0;
    bool playerOwned = false;
    AiStyle style = AiStyle::Cautious;
    BizState state = BizState::Planning;
    Id space = kNoId;
    int district = 0;
    int kitTier = 2;
    std::vector<int> gear;       // player-chosen grade per equipment item (0 none .. 3); empty = all at kitTier
    int stations = 0;            // how many station items; 0 = the kit's default
    int supplier = 0;            // index into GameData::suppliers
    bool exclusive = false;
    std::array<std::int8_t, kDaysPerWeek> openHour{};
    std::array<std::int8_t, kDaysPerWeek> closeHour{};
    std::vector<ProductState> products;
    std::vector<Id> staff;
    std::array<double, kMaxSegments> reputation{};
    std::array<double, kMaxSegments> awareness{};
    double service = 0.6;        // 0..1, how well customers are served (queues hurt it)
    Ledger ledger;
    Money monthlyRent = 0;
    Money kitCost = 0;           // book value at purchase, depreciated over 8 years
    std::vector<PermitState> permits;
    std::vector<AdCampaign> ads;
    std::vector<FixtureState> fixtures;  // signs, displays, accessibility
    std::vector<AssetState> assets;      // vehicles and big equipment
    bool acceptsCards = true;    // a card terminal; without one, card-only customers walk away
    std::int8_t cashMode = 1;    // CashMode: who takes the till to the bank
    Day lastDeposit = 0;
    Money tillLostTotal = 0;     // stolen or missing, all time
    std::vector<UpgradeState> upgrades;   // software, storage, expansions, product lines
    std::array<double, kMaxSegments> customerMix{}; // smoothed share of customers by segment
    double investorShare = 0;    // owned by outside investors
    Money investorPaidIn = 0;
    Money dividendsPaid = 0;
    Money saleOffer = 0;         // a buyer's standing offer for the player's business
    Day saleOfferUntil = -1;
    std::string saleBuyer;
    bool franchising = false;    // the player's brand is offered to franchisees
    double royaltyRate = 0.06;
    Id franchiseOf = kNoId;      // a franchisee: the franchisor's business id
    Money royaltiesTotal = 0;
    Day offerRefusedUntil = -1;  // an owner who said no will not hear another offer before this
    int niche = -1;              // GameData::niches, -1 = broad market
    double kitCondition = 1.0;   // equipment and decor wear: 1 new, 0 worn out
    Day renovatedDay = -1000;
    bool wearWarned = false;
    std::vector<DayStats> history;
    std::vector<Review> reviews;
    std::vector<Id> candidates;
    std::array<double, kHoursPerDay> expectedDemand{}; // smoothed visits per hour, for scheduling
    Day openedDay = 0;
    Day readyDay = 0;            // Setup state: the kit is installed on this day
    bool booksDone = false;
    bool accountingService = false;
    bool booksByHand = false;    // the owner sorts and reconciles the books on a worksheet
    BookWorksheet books;
    std::vector<Id> tempOffers;          // temp profiles sent over, valid today only
    Day tempOffersDay = -1;
    std::vector<BookGroup> bookGroups;   // the owner's chart of groups
    std::vector<BookItem> booked;        // sorted lines, newest last (last ~600 kept)
    int cleanBooksWeeks = 0;     // filings in a row with no errors
    std::array<Money, kBudgetCount> budget{};          // monthly caps by BudgetCategory; 0 = no cap
    std::array<Money, kBudgetCount> budgetSpent{};     // spent so far this month
    std::array<Money, kBudgetCount> budgetLastMonth{}; // what last month came to
    int budgetMonth = -1;        // year * 12 + month the spent figures belong to
    bool budgetEnforce = false;  // refuse orders, ads and repairs that would break a cap
    std::uint16_t budgetAlerted = 0; // bit 2c = warned at 80%, bit 2c+1 = warned at 100%
    Day lastAiMove = -100;
    Money askingPrice = 0;       // > 0 when listed for sale
    int overdrawnDays = 0;
    std::int8_t ownerShiftStart = -1; // the player works a shift today
    std::int8_t ownerShiftEnd = -1;
    double reviewCarry = 0;
    Money taxCarry = 0;          // profit not yet taxed (negative = losses carried forward)
    Money profitAtLastTax = 0;   // lifetime profit when tax was last settled
    Id creditLine = kNoId;
    Id creditCard = kNoId;
    Day closedDay = -1;          // when it went bankrupt or closed
    int reviewCount = 0;         // all reviews ever, including ones older than the kept list
    Day listedDay = -1;          // when it was put up for sale
    std::int8_t ownerRole = 0;   // what the player does on their shift (OwnerRole)
    bool unionized = false;
    JobTerms unionTerms;         // the collective agreement, a floor for every member
    Day unionRenewal = -1;       // when the agreement comes up for renewal
    Day strikeUntil = -1;        // staff stay out through this day
    double dealCarry = 0;        // fractional deals started, until a whole one is signed
    std::vector<PendingDeal> deals; // signed deals waiting to close
    bool openToday(int weekday, int hour) const {
        return hour >= openHour[static_cast<size_t>(weekday)] && hour < closeHour[static_cast<size_t>(weekday)];
    }
};

// What the owner does on a shift they work.
enum OwnerRole : int { RoleServe = 0, RoleCoach = 1, RoleBackOffice = 2, RoleObserve = 3, kOwnerRoleCount };
GP_API const char* ownerRoleName(int role);

// A preview of a shift the owner might work, so the choice is informed.
struct ShiftPreview {
    double customers = 0;        // expected visits in the window
    double lostWithout = 0;      // expected visits turned away without the owner
    double lostWith = 0;         // ...with the owner serving
    int staffOnShift = 0;        // staff scheduled in the window (most at once)
    int minutes = 0;             // owner time it costs
    std::string note;            // what the chosen role achieves
};


struct Player {
    std::string name = "You";
    Ledger ledger;
    int creditScore = 650;
    double reputation = 0.5;
    int minutesLeft = 960;
    Id creditLine = kNoId;
    bool firstBusinessUsed = false;
    double ownerSkill = 0.5;
    int latePayments = 0;
    std::vector<double> bankTrust;   // relationship with each bank, 0..100
    Id creditCard = kNoId;           // personal credit card
};

struct CommandResult {
    bool ok = false;
    std::string message;
    int minutesSpent = 0;
    Id createdId = kNoId;
    static CommandResult fail(const std::string& why) { CommandResult r; r.message = why; return r; }
};

// What a planned business needs in cash before the lease can be signed.
struct LaunchCost {
    Money deposit = 0;       // two months of rent
    Money kit = 0;
    Money permits = 0;
    Money firstStock = 0;
    Money insurance = 0;     // first month
    Money usedKitCredit = 0; // selling equipment a different business left behind
    std::string kitNote;     // what happens to equipment already in the space
    Money total() const { return deposit + kit + permits + firstStock + insurance - usedKitCredit; }
};

// One published requirement of a bank, checked against the borrower.
struct LoanCheck {
    std::string name;
    bool pass = false;
    std::string detail;          // "you have 642, they need 660"
};

struct LoanQuote {
    double approvalChance = 0;   // 1 when every requirement is met, else 0 (kept for older screens)
    bool approved = false;
    std::vector<LoanCheck> checks;
    double rate = 0;
    Money monthlyPayment = 0;
};

class GP_API World {
public:
    // ---- Setup -------------------------------------------------------------------------
    // Builds a new city from the data tables. startDay is the player's first day.
    bool create(const GameData& gameData, std::uint64_t worldSeed, Day startDay, std::string& error);

    // ---- Clock -------------------------------------------------------------------------
    Day today() const { return day; }
    int minutesLeft() const { return player.minutesLeft; }
    void runMidnight();                 // simulate today, then start tomorrow
    int catchUpTo(Day realToday);       // run every missed midnight up to realToday

    // ---- Player commands (each spends minutes from the daily budget) --------------------
    CommandResult startBusiness(int type, Id space, int kitTier, const std::string& name);
    CommandResult launchBusiness(Id business);
    CommandResult applyForLoan(int bank, Id borrowerBusiness, Money amount, int termMonths, bool creditLine, int riskType = -1);
    CommandResult repayLoan(Id loan, Money amount);
    CommandResult applyForCard(int bank, Id borrowerBusiness);   // kNoId: a personal card
    CommandResult drawFromLine(Id loan, Money amount);           // move credit into the account
    CommandResult investInBusiness(Id business, Money amount);  // personal cash -> business
    CommandResult payOwner(Id business, Money amount);          // business cash -> personal
    // One way to move any money: from your personal account, a business account or a credit
    // line, to your personal account, a business account, or a debt to pay down.
    CommandResult moveMoney(const MoneyEnd& from, const MoneyEnd& to, Money amount);
    std::vector<MoneyAccount> moneyAccounts() const;    // every account you have, for the money panel
    CommandResult setPrice(Id business, int product, double price);
    CommandResult setHours(Id business, int weekday, int openHour, int closeHour);
    CommandResult setReorderRule(Id business, int product, double reorderPoint, double orderUpTo);
    CommandResult orderStock(Id business, int product, double qty, bool viaAssistant = false, int supplier = -1);
    // Ordering rule for one product: 0 manual, 1 reorder when low, 2 every N days.
    CommandResult setOrderRule(Id business, int product, int mode, int everyDays);
    // Buy one product from another supplier than the business's main one (-1 = back to the main one).
    CommandResult setProductSupplier(Id business, int product, int supplier);
    OrderQuote quoteOrder(Id business, int product, double qty, int supplier = -1) const;
    int supplierFor(const Business& b, int product) const;
    std::vector<int> suppliersFor(int type, int product) const;  // every supplier that carries it, full-line first
    bool supplies(int supplier, int type, int product) const;
    double supplierUnitCost(const Business& b, int product, int supplier) const; // list price, exclusive deal included
    CommandResult chooseSupplier(Id business, int supplier, bool exclusive, bool viaAssistant = false);
    CommandResult postJob(Id business, int role = -1, bool viaAssistant = false);
    CommandResult interview(Id candidate, bool viaAssistant = false);
    CommandResult hire(Id business, Id candidate, double wage);
    CommandResult fire(Id employee);
    CommandResult setShift(Id employee, int weekday, int startHour, int endHour);
    CommandResult autoSchedule(Id business, bool viaAssistant = false);
    CommandResult setWage(Id employee, double wage);
    CommandResult workShift(Id business, int startHour, int endHour);
    CommandResult startAdCampaign(Id business, int channel, double perDay, int days, bool viaAssistant = false,
                                  std::uint8_t segMask = 0xFF, std::uint8_t ageMask = 7, std::uint8_t genderMask = 3);
    AdReach adReach(const Business& b, int channel, std::uint8_t segMask = 0xFF, std::uint8_t ageMask = 7, std::uint8_t genderMask = 3) const;
    CommandResult buildFixture(Id business, int fixture, bool viaAssistant = false);
    // City plan
    Zone spaceZone(Id space) const;
    bool typeAllowedIn(int type, Zone zone) const;
    bool spaceFits(int type, Id space) const;          // zoning and kind of space
    std::vector<Id> vacantSpacesFor(int type) const;
    Money lotPrice(const Lot& lot) const;              // land, plus buildings at a 7.5% cap rate
    CommandResult buyLot(Id lot);
    CommandResult buildOnLot(Id lot, int units, const std::string& kind);
    Money constructionCost(const std::string& kind, double sqft) const;
    std::vector<MoveQuote> quoteMoves(Id business, Id space) const;
    // Finance views (Finance.cpp)
    Statement statement(const Business& b, Day from, Day to) const;
    CashForecast forecast(const Business& b, int days) const;
    CommandResult relocate(Id business, Id space, int quote);
    int mapWidth() const;   // lots
    int mapHeight() const;
    CommandResult repairFixture(Id business, int slot);
    // full = false: repairs (+35% condition, 6% of the kit's cost); true: full renovation (like new, 30%, and a buzz).
    CommandResult renovate(Id business, bool full, bool viaAssistant = false);
    Money repairCost(const Business& b, bool full) const;
    double fixtureDemandBoost(const Business& b) const;
    CommandResult renewPermit(Id business, int permitSlot, bool viaAssistant = false);
    CommandResult doBooks(Id business, bool viaAssistant = false);
    CommandResult setAccountingService(Id business, bool enabled);
    CommandResult setBooksByHand(Id business, bool byHand);
    // Budgets: monthly caps per line, an optional hard stop, and a suggestion from recent spending.
    CommandResult setBudget(Id business, int category, Money monthly);
    CommandResult setBudgetEnforced(Id business, bool enforce);
    CommandResult suggestBudget(Id business);
    std::array<Money, kBudgetCount> suggestedBudget(const Business& b) const;
    // Room left on a budget line this month (a very large number when there is no cap).
    Money budgetRoom(const Business& b, int category) const;
    // True when the business enforces budgets and this spend would break the cap.
    bool budgetBlocks(const Business& b, int category, Money amount) const;
    void noteBudgetSpend(Business& b, int category, Money amount);
    void rollBudgetMonth(Business& b);
    // Payments and cash: card terminals, deposits and the risk of a full till.
    CommandResult setCardTerminal(Id business, bool on);
    CommandResult setCashMode(Id business, int mode);
    CommandResult bankRun(Id business);                 // the owner takes the till to the bank
    std::vector<UpcomingBill> upcomingBills(const Business& b, int days) const;
    // Staff: performance, reviews, training, temps and support roles.
    StaffStats staffStats(const Employee& e) const;
    CommandResult reviewEmployee(Id employee, int outcome);
    std::vector<int> coursesFor(const Employee& e) const;
    CommandResult startTraining(Id employee, int course, bool viaAssistant = false);
    CommandResult hireTemp(Id business, int role, int days, bool seasonal, bool viaAssistant = false);
    CommandResult keepTemp(Id employee);
    // The agency (or the seasonal pool) sends profiles to choose from: rate, hours, experience, what the agency says.
    CommandResult requestTemps(Id business, int role, bool seasonal, bool viaAssistant = false);
    CommandResult hireTempProfile(Id business, Id person, int days);
    bool isSupportRole(int role) const;              // bookkeeper, HR, operations manager
    int supportRoleMinStaff(int role) const;         // staff needed before the job makes sense
    bool hasSupport(const Business& b, const std::string& roleId) const;
    double certEffect(const Business& b, const std::string& effect) const;
    bool staffDay(Business& b, Employee& e, bool worked, Rng& rng); // true: they left today
    // Growth: software, storage, expansions and product lines.
    std::vector<int> upgradesFor(int type, const std::string& kind) const;
    bool hasUpgrade(const Business& b, int def) const;
    double upgradeEffect(const Business& b, const std::string& effect, bool second = false) const;
    CommandResult addUpgrade(Id business, int def, bool viaAssistant = false);
    CommandResult removeUpgrade(Id business, int def);
    Money upgradeMonthly(const Business& b, const UpgradeDef& u) const;
    Money stockCapacity(const Business& b) const;    // stock at cost it can hold
    Money stockValue(const Business& b) const;       // on hand and on order, at cost
    bool stockFits(const Business& b, Money more) const;
    void settleUpgrades(Business& b);
    // Deals: what a business is worth, investors, selling, buying and franchising.
    Valuation valuation(const Business& b) const;
    Money stakeOffer(const Business& b, double share) const;
    CommandResult sellStake(Id business, double share);
    CommandResult buyBackStake(Id business);
    CommandResult listBusiness(Id business, Money asking);
    CommandResult unlistBusiness(Id business);
    CommandResult acceptSaleOffer(Id business);
    CommandResult offerForBusiness(Id target, Money price);
    CommandResult mergeBusinesses(Id from, Id into);
    CommandResult startFranchising(Id business, double royalty);
    CommandResult stopFranchising(Id business);
    std::vector<Id> franchisees(Id franchisor) const;
    void stepDeals(Rng& rng);                        // buyers, franchisees and royalties, once a day
    void settleInvestors(Business& b);               // quarterly dividends
    // Niches and trade links between businesses.
    std::vector<int> nichesFor(int type) const;
    CommandResult setNiche(Id business, int niche);
    double nicheSegmentMult(const Business& b, int segment) const;
    double nicheTicket(const Business& b) const;
    std::vector<int> linksFrom(int supplierType) const;
    std::vector<int> linksTo(int buyerType) const;
    CommandResult acceptContract(Id contract);
    CommandResult declineContract(Id contract);
    CommandResult endContract(Id contract);
    CommandResult supplyInHouse(Id supplier, Id buyer, int link);
    double inHouseSaving(const Business& buyer) const;
    void stepContracts(Rng& rng);
    // Customers: who buys, against the city.
    std::vector<SegmentInsight> demographics(const Business& b) const;
    // Big purchases: vehicles and major equipment.
    std::vector<int> assetsFor(int type) const;
    AssetQuote quoteAsset(Id business, int asset, bool used, AssetPay pay) const;
    CommandResult buyAsset(Id business, int asset, bool used, AssetPay pay, bool viaAssistant = false);
    CommandResult sellAsset(Id business, int slot);
    CommandResult serviceAsset(Id business, int slot);
    Money assetResale(const Business& b, const AssetState& a) const;
    Money assetServiceCost(const Business& b, const AssetState& a) const;
    int assetCapacity(const Business& b) const;
    double assetDemandBoost(const Business& b) const;
    void settleAssets(Business& b, Rng& rng);
    // Spots: hidden site quirks, and what research reveals about them.
    double spaceQuirk(Id space) const; // 0.8 .. 1.2, unknown to the player
    SpotReport spotReport(int type, Id space) const;
    CommandResult studySpot(int type, Id space, int level, bool viaAssistant = false);
    // City events: demand multipliers for people in a district, and for businesses located in one.
    double eventCustomerMult(int district, int type, Day when) const;
    double eventBusinessMult(int district, int type, Day when) const;
    std::string eventDistrictName(const CityEvent& e) const;
    void stepEvents(Day today, Rng& rng);

    CommandResult openBooks(Id business);                       // prepares this week's worksheet
    CommandResult sortBookItem(Id business, int item, int category);
    CommandResult fileBooks(Id business);
    CommandResult addBookGroup(Id business, const std::string& name, int parent);
    CommandResult renameBookGroup(Id business, int group, const std::string& name);
    std::vector<Money> bookTotals(const Business& b, Day from, Day to) const; // per group, children rolled up
    Money accountingFirmFee(const Business& b) const;  // this week's fee: per bank line plus a share of sales
    void autoBook(Business& b, bool detailed);          // quick (broad groups) or firm (detailed groups)
    std::vector<BookItem> bankLines(const Business& b, Day from, Day to) const;
    CommandResult buyBusiness(Id business);
    CommandResult answerInbox(Id item, int option);
    CommandResult scoutBusiness(Id business, bool viaAssistant = false);
    // Hiring and people (People.cpp)
    CommandResult askQuestion(Id candidate, int question);
    CommandResult checkReferences(Id candidate);
    CommandResult backgroundCheck(Id candidate);
    CommandResult makeOffer(Id business, Id candidate, const JobTerms& offer);
    CommandResult askWhatTheyWant(Id candidate);                       // they say what matters and roughly what they need
    void openCandidacy(Employee& e, Id business, Rng& rng);            // sets the hidden haggle values and the deadline
    CommandResult offerPromotion(Id employee, int rank, const JobTerms& terms); // promotion = a whole new contract
    CommandResult changeTerms(Id employee, const JobTerms& terms);
    CommandResult workShiftAs(Id business, int startHour, int endHour, int role);
    CommandResult promote(Id employee, int rank);

    // ---- Queries -----------------------------------------------------------------------
    Business* findBusiness(Id id);
    const Business* findBusiness(Id id) const;
    Employee* findEmployee(Id id);
    const Employee* findEmployee(Id id) const;
    std::vector<Id> playerBusinesses() const;
    std::vector<Id> vacantSpaces(const std::string& kind) const;
    std::vector<Id> businessesForSale() const;
    LaunchCost launchCost(int type, Id space, int kitTier, const Business* plan = nullptr) const;
    // Equipment chosen item by item. Quick kits set every item to one grade.
    double kitQuality(const Business& b) const;
    int kitPoints(const Business& b) const;
    Money gearCost(int type, const std::vector<int>& gear, int stations) const;
    CommandResult setGear(Id id, int item, int grade);
    CommandResult setStations(Id id, int count);
    CommandResult setKitTier(Id id, int tier);   // the quick way: every item at one grade
    LoanQuote quoteLoan(int bank, Id borrowerBusiness, Money amount, int termMonths, bool creditLine, int riskType) const;
    double distanceKm(int districtA, int districtB) const;
    double storeQuality(const Business& b) const;  // 0..1
    double marketPrice(int type, int product) const; // average price among open businesses
    Money personalCash() const { return player.ledger.cash(); }
    Money creditAvailable(Id loanId) const;
    int assistantMinutesFree() const;
    bool permitValid(const Business& b, Day onDay) const;
    int actionMinutes(const std::string& actionId, bool viaAssistant) const;
    int unreadInbox() const;
    int shiftsNeeded(const Business& b) const;
    // What needs the owner's attention, most urgent first: state, permits, staff, money, books.
    struct Attention { int level = 0; std::string text; };  // level 2 blocks trading, 1 costs money soon, 0 a tip
    std::vector<Attention> attentionFor(const Business& b) const; // staff shifts per week to cover expected demand
    int fitoutDays(int type, Id space) const;  // days from signing the lease to the kit being installed
    bool quickDecision(int bank, Money amount, bool creditLine) const; // decided on the spot?
    Day bankCooldownUntil(int bank, Id borrowerBusiness) const;        // -1 when free to apply
    IndustryStats industryStats(int type) const;
    PublicCard publicCard(const Business& b) const;
    const ScoutReport* scoutReport(Id business) const;
    double typeDemandMult(int type) const;     // today's economic effect on this industry
    std::string economyOutlook() const;        // one line, read from the leading indicators
    EmpireSummary empireSummary() const;
    // People (People.cpp)
    double offerScore(const Employee& e, const JobTerms& offer) const; // > 0 means they would accept
    JobTerms suggestedOffer(const Employee& e, Id business) const;    // a fair starting offer
    JobTerms minimumTerms(Id business) const;                        // union floor or legal minimum
    double weeklyHours(const Employee& e) const;
    ShiftPreview previewShift(Id business, int startHour, int endHour, int role) const;
    std::vector<ShiftGap> shiftGaps(const Business& b) const;            // open hours next week with no one scheduled


    // ---- Save and load -----------------------------------------------------------------
    std::vector<std::uint8_t> saveToBytes() const;
    bool loadFromBytes(const GameData& gameData, const std::vector<std::uint8_t>& bytes, std::string& error);
    bool saveToFile(const std::string& path, std::string& error) const;
    bool loadFromFile(const GameData& gameData, const std::string& path, std::string& error);

    // ---- State (read freely; change it only through commands) --------------------------
    GameData data;
    std::uint64_t seed = 1;
    Day day = 0;
    Day startDay = 0;
    Player player;
    std::vector<Business> businesses;
    std::vector<Employee> people;
    std::vector<Space> spaces;
    std::vector<Lot> lots;
    std::vector<Landlord> landlords;
    std::vector<Agent> agents;
    std::vector<Order> orders;
    std::vector<TradeContract> contracts;
    std::vector<Loan> loans;
    std::vector<LoanApplication> applications;
    std::vector<BankCooldown> bankCooldowns;
    std::vector<JobPosting> postings;
    std::vector<NewsItem> news;
    std::vector<CityEvent> events;    // announced, running and recently ended
    std::vector<SpotStudy> spotStudies; // what the player has looked into
    std::vector<InboxItem> inbox;
    std::vector<Achievement> achievements;
    std::vector<std::string> briefing;     // the morning briefing from last night's run
    std::vector<double> demandScale;       // per type, calibrated at creation
    MacroState macro;
    std::vector<MacroPoint> macroHistory;  // monthly, oldest first
    std::vector<ScoutReport> scouts;
    Id nextId = 1;

private:
    friend class DayRunner;
    friend class Archive;

    // World generation helpers (WorldGen.cpp)
    void buildDerived();                   // distances, presence; not saved
    void generateAgents(Rng& rng);
    void generateSpaces(Rng& rng);
    Id addSpace(Lot& lot, const std::string& kind, double sqft, Id landlord, Rng& rng);
    Id generateAiBusiness(Rng& rng, int type, Id spaceId);
    Id generatePerson(Rng& rng, int role, double skillBias);
    void calibrateDemand();
    void initAchievements();
    std::string randomName(Rng& rng) const;

    // Shared helpers (Commands.cpp)
    bool spendTime(const std::string& actionId, bool viaAssistant, CommandResult& result);
    Id assistantId() const;
    void initProducts(Business& b) const;
    void defaultHours(Business& b) const;
    void scheduleStaff(Business& b);
    int staffForBlock(const Business& b, int from, int to, double dayMult, double mpv) const;
    void placeOrder(Business& b, int product, double qty, int supplier = -1);
    Money payFromBusiness(Business& b, Money amount, Account expense, const std::string& memo, int budgetCategory = -2);
    void addNews(const std::string& category, const std::string& text);
    void addPost(const std::string& category, const std::string& text, int buzz = 1, const std::string& handle = std::string());
    Id addInbox(const std::string& kind, const std::string& title, const std::string& body,
                const std::vector<std::string>& options, int defaultOption, Day deadline,
                Id refA = kNoId, Id refB = kNoId, double value = 0);
    void unlock(const std::string& achievementId);
    double expectedDailyVisits(const Business& b) const;
    void applyInboxChoice(InboxItem& item);
    void setupAiOperations(Business& b, Rng& rng);
    void drawCredit(Business& b, Money needed);
    void drawPersonalCredit(Money needed);
    bool decideApplication(const LoanApplication& a, std::string& outcome); // true when approved
    // Economy and market news (Market.cpp)
    void initEconomy(Rng& rng);
    double cycleAt(Day when) const;
    void stepEconomy(Day today, Rng& rng);
    void publishMonthlyReports(Day today);
    // People (People.cpp)
    void initPersonality(Employee& e, Rng& rng) const;
    void employ(Business& b, Employee& e, const JobTerms& terms);
    void morningPeople(Day today, Rng& rng);   // absences, background results
    void eveningPeople(Day today, Rng& rng);   // owner shifts, asks, unions, strikes, profit share

public:
    // Derived data rebuilt after create/load (not saved).
    std::vector<double> distanceTable;                 // districts x districts, km
    // presence[dayKind][hour][district * segments + segment] = residents present
    std::array<std::array<std::vector<double>, kHoursPerDay>, 2> presence;
};

} // namespace gp
