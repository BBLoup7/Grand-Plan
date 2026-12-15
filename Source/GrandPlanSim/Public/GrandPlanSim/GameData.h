// Grand Plan simulation core: static game data loaded from CSV tables in Content/Data.
// Everything here is read-only during play; balancing happens by editing the CSV files.
#pragma once

#include "GrandPlanSim/Core.h"

#include <map>
#include <array>
#include <string>
#include <vector>

namespace gp {

struct ProductDef {
    std::string id;
    std::string name;
    double unitCost = 0;        // what the business pays per unit (or supplies per service)
    double basePrice = 0;       // market reference price, set by the background market
    bool stocked = false;       // true: physical stock with lots and shelf life; false: a service
    bool taxable = false;       // sales tax applies
    int shelfLifeDays = 365;
    double serviceMinutes = 0;  // staff minutes per unit sold
    double basketShare = 0;     // expected units per visit at the reference price
    double elasticity = 1.0;    // how strongly volume reacts to this product's own price
    // How it is paid for: 0 at the till; 1 monthly membership (price is per month, collected
    // on the 1st, each unit is one member visit); 2 a deal (commission paid when it closes weeks later).
    int billing = 0;
    // Revenue a unit brings in on average, as a share of its price.
    double revenueFactor() const { return billing == 1 ? 1.0 / 10.0 : (billing == 2 ? 0.7 : 1.0); }
};
constexpr int kVisitsPerMember = 10;   // member visits per month
constexpr double kDealSuccess = 0.7;  // share of deals that close

// One item behind a kit (equipment.csv): chosen by grade, the station item also by count.
struct GearItemDef {
    std::string name;
    std::string note;    // what it is for
    double share = 0;    // part of the kit price
    bool station = false;
};

struct KitTierDef {
    int tier = 1;
    std::string name;
    double cost = 0;      // equipment kit purchase price
    double quality = 0.5; // 0..1, the main part of store quality
    int points = 1;       // service points (stations, registers): caps customers per hour
};

// One interview question, loaded from interview_questions.csv.
struct InterviewQuestion {
    std::string id;
    std::string topic;           // skill, reliability, friendliness, teamwork, flexibility, honesty, ambition, wage, wants
    int minutes = 3;
    std::string text;
    std::string low, mid, high;  // answers by trait level
};

struct BusinessTypeDef {
    std::string id;
    std::string name;
    std::string sector;
    char riskTier = 'C';
    std::string seasonCurve;
    std::string weekdayCurve;
    std::string hourCurve;
    double typicalRevenue = 0;   // per year, median operator
    double startupCost = 0;      // typical first unit, leasing premises
    double spendPerCapita = 0;   // city-wide annual spend per resident on this kind of business
    double sqft = 1500;
    std::string spaceType;       // which commercial spaces fit (retail, restaurant, industrial)
    std::string zones = "C;M";   // zones it may operate in: C commercial, M mixed-use, I industrial
    std::array<double, 3> audAge{{1.0 / 3, 1.0 / 3, 1.0 / 3}};  // customers by age band
    std::array<double, 2> audGender{{0.5, 0.5}};                // customers by gender
    std::string staffRole;       // core role that serves customers
    std::vector<std::string> permits;
    double utilitiesPerSqftYear = 3.0;
    double insurancePerMonth = 200;
    int fitoutDays = 3;
    int aiCount = 10;            // simulated AI businesses of this type in a new world
    double visitMinutes = 1.0;   // base staff minutes per visit (greeting, checkout)
    int defaultOpen = 9;
    int defaultClose = 18;
    int minStaff = 1;            // people on shift whenever the business is open
    std::vector<ProductDef> products;
    std::vector<KitTierDef> kits;
    std::vector<GearItemDef> gear;
    double cyclicality = 1.0;    // how strongly sales follow the economic cycle
    bool selfServe = false;      // customers can use it with nobody on shift (gym floor)
    int billingDays = 1;         // 1 = paid at the till; 7 = weekly invoices; 30 = monthly dues on the 1st
};

struct SegmentDef {
    std::string id;
    std::string name;
    double share = 0.2;          // share of residents
    double incomeIndex = 1.0;
    // Choice weights (sum to about 1). Awareness is not a weight: customers can only pick
    // businesses they know, so awareness multiplies attractiveness instead.
    double wPrice = 0.2, wQuality = 0.2, wService = 0.2, wLocation = 0.2, wReputation = 0.2;
    double priceSensitivity = 1.0;
    double travelKm = 2.0;
    double commuteShare = 0.5;   // share who spend weekday working hours in a job district
    std::map<std::string, double> demandMult; // per business type id
};

struct DistrictDef {
    std::string id;
    std::string name;
    double x = 0, y = 0;        // grid position; distance = grid units * kmPerGrid
    double residents = 0;
    double jobs = 0;
    double rentMult = 1.0;
    double wealth = 0.3;        // shifts families toward wealthy locals
    double students = 0.1;      // share of residents who are students
    double tourism = 0.0;       // share of the city's tourists present here
    int spaces = 10;            // commercial units generated here
};

struct RoleDef {
    std::string id;
    std::string name;
    double medianWage = 15.0;   // $ per hour
};

struct SupplierDef {
    std::string id;
    std::string name;
    std::string typeId;
    std::vector<std::string> items; // product ids it carries; empty = a full-line supplier for the type
    bool generalist() const { return items.empty(); }
    bool carries(const std::string& productId) const {
        if (items.empty()) return true;
        for (const std::string& i : items) if (i == productId) return true;
        return false;
    }
    double priceMult = 1.0;
    double quality = 0.5;
    int leadDays = 2;
    double reliability = 0.95;     // chance a delivery arrives on time
    double exclusiveDiscount = 0.08;
    double deliveryFee = 25;       // charged per delivery unless the delivery is worth free_over or more
    double freeOver = 750;
    double bulk1Over = 750;        // order value (one supplier, one day) that earns bulk1Disc
    double bulk1Disc = 0.03;
    double bulk2Over = 2000;
    double bulk2Disc = 0.06;
    // Volume discount for an order of this value (list prices, one supplier, one day).
    double bulkDiscount(double orderValue) const {
        if (orderValue >= bulk2Over && bulk2Over > 0) return bulk2Disc;
        if (orderValue >= bulk1Over && bulk1Over > 0) return bulk1Disc;
        return 0.0;
    }
};

struct BankDef {
    std::string id;
    std::string name;
    double approvalBonus = 0;   // percentage points added to approval odds
    double rateOffset = 0;      // added to the product rate
    double maxLoan = 500000;
    double quickLimit = 0;      // applications up to this amount are decided on the spot
    int minScore = 650;         // published requirements
    double minDown = 0.1;
    double minTrust = 0;
    char maxTier = 'C';
};

struct PermitDef {
    std::string id;
    std::string name;
    double cost = 0;
    int validDays = 365;
    int waitDays = 1;
};

struct AdChannelDef {
    std::string id;
    std::string name;
    double minPerDay = 20;
    double efficiency = 0.01;              // awareness gained per $100 at full affinity
    std::vector<double> segmentAffinity;   // indexed like segments
    std::string kind;                      // local, print, radio, social, search, outdoor, tv
    std::array<double, 3> age{{1.0 / 3, 1.0 / 3, 1.0 / 3}}; // young, middle, older
    std::array<double, 2> gender{{0.5, 0.5}};             // men, women
    bool targetable = false;               // the buyer picks the audience
};

// Something built at the shop: signs, displays, accessibility.
struct FixtureDef {
    std::string id;
    std::string kind;
    int tier = 1;
    std::string name;
    double cost = 0;
    double awareness = 0;   // daily awareness gain at full condition
    double demand = 0;      // extra share of customers at full condition
    double wear = 0.2;      // condition lost per year
    std::string note;
};

// Something that happens in the city for a few days and moves demand: festivals, storms, road works.
struct EventDef {
    std::string id;
    std::string name;
    std::string scope;          // district, downtown, city
    std::array<bool, 13> months{}; // index 1..12
    double weight = 1;
    int leadDays = 0;           // announced this many days ahead
    int days = 1;
    bool onBusinesses = false;  // false: people in the district spend differently; true: businesses there get fewer or more visits
    std::vector<std::string> types; // empty = all types
    double mult = 1;
    double othersMult = 1;
    std::string headline;       // {district}, {start}, {days}
    std::string reaction;
};

// A big purchase: a vehicle or a major piece of equipment (assets.csv).
struct GP_API AssetDef {
    std::string id;
    std::string name;
    std::string kind;            // vehicle, equipment
    double newPrice = 0;
    double usedPrice = 0;
    int lifeYears = 10;
    double runPerDay = 0;        // fuel or power on open days
    double insuranceMonth = 0;
    double maintYear = 0;
    int capacity = 0;            // service points added for capacityTypes
    std::vector<std::string> capacityTypes;
    std::vector<std::string> demandTypes;
    double demandBoost = 0;      // extra customers per unit for demandTypes
    bool addsCapacityFor(const std::string& type) const;
    bool boostsDemandFor(const std::string& type) const;
};

// A course staff can take (training.csv). Certificates can fail; skills always grow a little.
struct GP_API TrainingDef {
    std::string id;
    std::string name;
    double cost = 0;
    int days = 1;                // away from work while training
    double skillGain = 0;
    bool cert = false;           // ends in an exam and a certificate
    double passRate = 1.0;
    std::string effect;          // skill, sales, spoilage, insurance, lead, finance, speed
    double value = 0;
    std::vector<std::string> roles; // empty = any role
    bool forRole(const std::string& role) const;
};

// Something a business can add: software, storage, more room or a new product line (upgrades.csv).
struct GP_API UpgradeDef {
    std::string id;
    std::string name;
    std::string kind;            // software, storage, expansion, line
    std::vector<std::string> types; // empty = any type
    double setup = 0;            // one-off
    double monthly = 0;          // subscription, rent or running cost
    std::string effect;          // speed, books, inventory, crm, hr, booking, pos, storage, capacity, line
    double value = 0;
    double value2 = 0;
    int days = 0;                // setup time, closed or not
    int minStaff = 0;            // only worth it past this many staff
    std::string blurb;
    bool forType(const std::string& type) const;
};

// A niche a business can position itself in (niches.csv).
struct NicheDef {
    int type = 0;
    std::string id;
    std::string name;
    int minTier = 1;             // kit quality needed to pull it off
    std::vector<std::pair<std::string, double>> segments; // attractiveness by segment id
    double ticket = 1.0;         // spend per visit
    std::string blurb;
};

// Trade between kinds of business (links.csv).
struct LinkDef {
    int supplier = 0;            // business type index
    int buyer = 0;
    std::string what;
    double monthlyLo = 0, monthlyHi = 0;
    double costShare = 0.5;      // the supplier's cost of supplying
    double saving = 0;           // in-house supply: share of the buyer's outside purchases replaced
};

struct ActionDef {
    std::string id;
    std::string name;
    int minutes = 0;
    bool assistantCanDo = false;
};

struct Economy {
    double population = 1000000;
    int agentCount = 5000;
    double primeRate = 0.0675;
    double minWage = 12.0;
    double salesTax = 0.075;
    double corporateTax = 0.255;
    double payrollLoad = 0.12;
    double cardShare = 0.8;
    double cardFee = 0.027;
    int budgetMinutes = 960;
    double logitK = 6.0;
    double outsideScore = 0.45;
    int startCreditScore = 650;
    double startCreditLine = 75000;
    int startCreditLineMonths = 120;
    double creditLinePremium = 0.06;
    double kmPerGrid = 3.0;
    double reviewRate = 0.02;
    double awarenessDecay = 0.004;
    double wordOfMouth = 0.006;
    double reputationSpeed = 0.03;
    double camPerSqftYear = 6.0;
    double cardTerminalSetup = 399;   // buying a card terminal
    double cardTerminalMonthly = 39;  // its monthly service
    double cashOnlyLoss = 0.25;       // share of card-paying customers who leave a cash-only business
    double armoredMonthly = 220;      // twice-weekly armored cash pickup
    double tempMarkup = 0.35;         // a staffing agency's cut on top of the wage
    double seasonalMarkup = 0.10;     // seasonal hires: recruiting and paperwork
    double agencyBuyout = 750;        // fee to keep an agency temp on your own payroll
    double stockPerSqft = 20;         // stock (at cost) a store can hold per square foot
    double franchiseSetup = 35000;    // disclosure document, legal and the operations manual
    double franchiseFee = 30000;      // paid by each new franchisee
    double accountingServiceWeekly = 125;   // rough guide only; the firm bills per line plus a share of sales
    double accountingPerLine = 2.25;
    double accountingRevenueShare = 0.006;
    double lateBooksFee = 75;
    int candidatesPerPosting = 4;
    double dailyNoise = 0.10;
};

class GP_API GameData {
public:
    // Loads every table from a directory (Content/Data). Returns false and fills error on failure.
    bool loadFromDirectory(const std::string& directory, std::string& error);

    int typeIndex(const std::string& id) const;
    int segmentIndex(const std::string& id) const;
    int roleIndex(const std::string& id) const;
    int permitIndex(const std::string& id) const;
    int districtIndex(const std::string& id) const;
    const ActionDef* action(const std::string& id) const;

    // Curves. Month is 1..12, weekday 0..6 (Mon..Sun), hour 0..23. Unknown codes return 1 / flat.
    double seasonMult(const std::string& code, int month) const;
    double weekdayMult(const std::string& code, int weekday) const;
    double hourShare(const std::string& code, int hour) const; // shares sum to 1 over the day

    Economy economy;
    std::vector<BusinessTypeDef> types;
    std::vector<SegmentDef> segments;
    std::vector<DistrictDef> districts;
    std::vector<RoleDef> roles;
    std::vector<SupplierDef> suppliers;
    std::vector<BankDef> banks;
    std::vector<PermitDef> permits;
    std::vector<AdChannelDef> adChannels;
    std::vector<FixtureDef> fixtures;
    std::vector<ActionDef> actions;
    std::vector<EventDef> events;
    std::vector<AssetDef> assets;
    std::vector<TrainingDef> training;
    std::vector<UpgradeDef> upgrades;
    std::vector<NicheDef> niches;
    std::vector<LinkDef> links;
    std::vector<std::string> firstNames;
    std::vector<std::string> lastNames;
    std::map<std::string, std::vector<std::string>> businessNameSuffixes; // per type id
    std::vector<InterviewQuestion> interviewQuestions;
    std::vector<std::string> landlordNames;

    std::map<std::string, std::array<double, 12>> seasonCurves;
    std::map<std::string, std::array<double, 7>> weekdayCurves;
    std::map<std::string, std::array<double, 24>> hourCurves;
};

// Minimal CSV reader: comma separated, first non-comment line is the header,
// lines starting with '#' are comments. Fields may not contain commas.
struct GP_API CsvTable {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;

    bool load(const std::string& path, std::string& error);
    int column(const std::string& name) const;
};

} // namespace gp
