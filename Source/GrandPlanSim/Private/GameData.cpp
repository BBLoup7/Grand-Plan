#include "GrandPlanSim/GameData.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace gp {

namespace {

std::string trimText(const std::string& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) ++begin;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n')) --end;
    return text.substr(begin, end - begin);
}

std::vector<std::string> splitText(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::string current;
    for (char c : text) {
        if (c == separator) {
            parts.push_back(trimText(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    parts.push_back(trimText(current));
    return parts;
}

double toNumber(const std::string& text) { return std::strtod(text.c_str(), nullptr); }
int toInt(const std::string& text) { return static_cast<int>(std::strtol(text.c_str(), nullptr, 10)); }
bool toBool(const std::string& text) { return text == "1" || text == "true" || text == "yes"; }

// Accessor for one row of a CSV table, with column lookup by name.
struct RowView {
    const CsvTable& table;
    const std::vector<std::string>& row;
    std::string text(const char* name) const {
        const int c = table.column(name);
        return (c >= 0 && c < static_cast<int>(row.size())) ? row[static_cast<size_t>(c)] : std::string();
    }
    double number(const char* name) const { return toNumber(text(name)); }
    int integer(const char* name) const { return toInt(text(name)); }
    bool flag(const char* name) const { return toBool(text(name)); }
};

bool loadTable(const std::string& directory, const char* file, CsvTable& table, std::string& error) {
    return table.load(directory + "/" + file, error);
}

} // namespace

bool CsvTable::load(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "Cannot open data file: " + path;
        return false;
    }
    header.clear();
    rows.clear();
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
        // Strip a UTF-8 byte order mark if a spreadsheet tool added one.
        if (first && line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF) line = line.substr(3);
        const std::string trimmed = trimText(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        if (first) {
            header = splitText(trimmed, ',');
            first = false;
        } else {
            rows.push_back(splitText(trimmed, ','));
        }
    }
    if (header.empty()) {
        error = "Data file has no header: " + path;
        return false;
    }
    return true;
}

int CsvTable::column(const std::string& name) const {
    for (size_t i = 0; i < header.size(); ++i) {
        if (header[i] == name) return static_cast<int>(i);
    }
    return -1;
}

bool GameData::loadFromDirectory(const std::string& directory, std::string& error) {
    *this = GameData();
    CsvTable t;

    // Economy: key,value pairs.
    if (!loadTable(directory, "economy.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        if (row.size() < 2) continue;
        const std::string& k = row[0];
        const double v = toNumber(row[1]);
        Economy& e = economy;
        if (k == "population") e.population = v;
        else if (k == "agent_count") e.agentCount = static_cast<int>(v);
        else if (k == "prime_rate") e.primeRate = v;
        else if (k == "min_wage") e.minWage = v;
        else if (k == "sales_tax") e.salesTax = v;
        else if (k == "corporate_tax") e.corporateTax = v;
        else if (k == "payroll_load") e.payrollLoad = v;
        else if (k == "card_share") e.cardShare = v;
        else if (k == "card_fee") e.cardFee = v;
        else if (k == "card_terminal_setup") e.cardTerminalSetup = v;
        else if (k == "card_terminal_monthly") e.cardTerminalMonthly = v;
        else if (k == "cash_only_loss") e.cashOnlyLoss = v;
        else if (k == "armored_monthly") e.armoredMonthly = v;
        else if (k == "temp_markup") e.tempMarkup = v;
        else if (k == "seasonal_markup") e.seasonalMarkup = v;
        else if (k == "agency_buyout") e.agencyBuyout = v;
        else if (k == "stock_per_sqft") e.stockPerSqft = v;
        else if (k == "franchise_setup") e.franchiseSetup = v;
        else if (k == "franchise_fee") e.franchiseFee = v;
        else if (k == "budget_minutes") e.budgetMinutes = static_cast<int>(v);
        else if (k == "logit_k") e.logitK = v;
        else if (k == "outside_score") e.outsideScore = v;
        else if (k == "start_credit_score") e.startCreditScore = static_cast<int>(v);
        else if (k == "start_credit_line") e.startCreditLine = v;
        else if (k == "start_credit_line_months") e.startCreditLineMonths = static_cast<int>(v);
        else if (k == "credit_line_premium") e.creditLinePremium = v;
        else if (k == "km_per_grid") e.kmPerGrid = v;
        else if (k == "review_rate") e.reviewRate = v;
        else if (k == "awareness_decay") e.awarenessDecay = v;
        else if (k == "word_of_mouth") e.wordOfMouth = v;
        else if (k == "reputation_speed") e.reputationSpeed = v;
        else if (k == "cam_per_sqft_year") e.camPerSqftYear = v;
        else if (k == "accounting_service_weekly") e.accountingServiceWeekly = v;
        else if (k == "late_books_fee") e.lateBooksFee = v;
        else if (k == "accounting_per_line") e.accountingPerLine = v;
        else if (k == "accounting_revenue_share") e.accountingRevenueShare = v;
        else if (k == "candidates_per_posting") e.candidatesPerPosting = static_cast<int>(v);
        else if (k == "daily_noise") e.dailyNoise = v;
    }

    if (!loadTable(directory, "business_types.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        BusinessTypeDef b;
        b.id = r.text("id");
        b.name = r.text("name");
        b.sector = r.text("sector");
        const std::string tier = r.text("risk_tier");
        b.riskTier = tier.empty() ? 'C' : tier[0];
        b.seasonCurve = r.text("season");
        b.weekdayCurve = r.text("weekday_curve");
        b.hourCurve = r.text("hour_curve");
        b.typicalRevenue = r.number("typical_revenue");
        b.startupCost = r.number("startup_cost");
        b.spendPerCapita = r.number("spend_per_capita");
        b.sqft = r.number("sqft");
        b.spaceType = r.text("space_type");
        b.zones = r.text("zones");
        b.staffRole = r.text("staff_role");
        for (const std::string& p : splitText(r.text("permits"), ';')) {
            if (!p.empty()) b.permits.push_back(p);
        }
        b.utilitiesPerSqftYear = r.number("utilities_per_sqft_year");
        b.insurancePerMonth = r.number("insurance_per_month");
        b.fitoutDays = r.integer("fitout_days");
        b.cyclicality = r.number("cyclicality");
        b.billingDays = std::max(1, r.integer("billing_days"));
        b.selfServe = r.flag("self_serve");
        b.aiCount = r.integer("ai_count");
        b.visitMinutes = r.number("visit_minutes");
        b.defaultOpen = r.integer("default_open");
        b.defaultClose = r.integer("default_close");
        b.minStaff = std::max(1, r.integer("min_staff"));
        types.push_back(b);
    }

    if (!loadTable(directory, "products.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        const int ti = typeIndex(r.text("type"));
        if (ti < 0) {
            error = "products.csv: unknown type " + r.text("type");
            return false;
        }
        ProductDef p;
        p.id = r.text("id");
        p.name = r.text("name");
        p.unitCost = r.number("unit_cost");
        p.basePrice = r.number("base_price");
        p.stocked = r.flag("stocked");
        p.taxable = r.flag("taxable");
        p.shelfLifeDays = r.integer("shelf_life_days");
        p.serviceMinutes = r.number("service_minutes");
        p.basketShare = r.number("basket_share");
        p.elasticity = r.number("elasticity");
        const std::string billing = r.text("billing");
        p.billing = billing == "membership" ? 1 : (billing == "deal" ? 2 : 0);
        types[static_cast<size_t>(ti)].products.push_back(p);
    }

    if (!loadTable(directory, "kits.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        const int ti = typeIndex(r.text("type"));
        if (ti < 0) {
            error = "kits.csv: unknown type " + r.text("type");
            return false;
        }
        KitTierDef k;
        k.tier = r.integer("tier");
        k.name = r.text("name");
        k.cost = r.number("cost");
        k.quality = r.number("quality");
        k.points = r.integer("points");
        types[static_cast<size_t>(ti)].kits.push_back(k);
    }

    if (!loadTable(directory, "equipment.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        const int ti = typeIndex(r.text("type"));
        if (ti < 0) {
            error = "equipment.csv: unknown type " + r.text("type");
            return false;
        }
        GearItemDef g;
        g.name = r.text("name");
        g.note = r.text("note");
        g.share = r.number("share");
        g.station = r.text("role") == "station";
        types[static_cast<size_t>(ti)].gear.push_back(g);
    }

    if (!loadTable(directory, "segments.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        SegmentDef s;
        s.id = r.text("id");
        s.name = r.text("name");
        s.share = r.number("share");
        s.incomeIndex = r.number("income_index");
        s.wPrice = r.number("w_price");
        s.wQuality = r.number("w_quality");
        s.wService = r.number("w_service");
        s.wLocation = r.number("w_location");
        s.wReputation = r.number("w_reputation");
        s.priceSensitivity = r.number("price_sensitivity");
        s.travelKm = r.number("travel_km");
        s.commuteShare = r.number("commute_share");
        segments.push_back(s);
    }
    if (segments.empty() || segments.size() > static_cast<size_t>(kMaxSegments)) {
        error = "segments.csv must define between 1 and 8 segments";
        return false;
    }

    if (!loadTable(directory, "segment_demand.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        const int si = segmentIndex(r.text("segment"));
        if (si < 0) continue;
        segments[static_cast<size_t>(si)].demandMult[r.text("type")] = r.number("mult");
    }

    if (!loadTable(directory, "districts.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        DistrictDef d;
        d.id = r.text("id");
        d.name = r.text("name");
        d.x = r.number("x");
        d.y = r.number("y");
        d.residents = r.number("residents");
        d.jobs = r.number("jobs");
        d.rentMult = r.number("rent_mult");
        d.wealth = r.number("wealth");
        d.students = r.number("students");
        d.tourism = r.number("tourism");
        d.spaces = r.integer("spaces");
        districts.push_back(d);
    }

    if (!loadTable(directory, "roles.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        roles.push_back(RoleDef{r.text("id"), r.text("name"), r.number("median_wage")});
    }

    if (!loadTable(directory, "suppliers.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        SupplierDef s;
        s.id = r.text("id");
        s.name = r.text("name");
        s.typeId = r.text("type");
        s.priceMult = r.number("price_mult");
        s.quality = r.number("quality");
        s.leadDays = r.integer("lead_days");
        s.reliability = r.number("reliability");
        s.exclusiveDiscount = r.number("exclusive_discount");
        s.deliveryFee = r.number("delivery_fee");
        s.freeOver = r.number("free_over");
        s.bulk1Over = r.number("bulk1_over");
        s.bulk1Disc = r.number("bulk1_disc");
        s.bulk2Over = r.number("bulk2_over");
        s.bulk2Disc = r.number("bulk2_disc");
        {
            const std::string items = r.text("items");
            size_t start = 0;
            while (start < items.size()) {
                const size_t end = items.find(';', start);
                const std::string one = items.substr(start, end == std::string::npos ? std::string::npos : end - start);
                if (!one.empty()) s.items.push_back(one);
                if (end == std::string::npos) break;
                start = end + 1;
            }
        }
        suppliers.push_back(s);
    }

    if (!loadTable(directory, "banks.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        BankDef bd{r.text("id"), r.text("name"), r.number("approval_bonus"), r.number("rate_offset"), r.number("max_loan"), r.number("quick_limit")};
        bd.minScore = r.integer("min_score");
        bd.minDown = r.number("min_down");
        bd.minTrust = r.number("min_trust");
        const std::string tier = r.text("max_tier");
        bd.maxTier = tier.empty() ? 'C' : tier[0];
        banks.push_back(bd);
    }

    if (!loadTable(directory, "permits.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        permits.push_back(PermitDef{r.text("id"), r.text("name"), r.number("cost"), r.integer("valid_days"), r.integer("wait_days")});
    }

    if (!loadTable(directory, "ad_channels.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        AdChannelDef a;
        a.id = r.text("id");
        a.name = r.text("name");
        a.minPerDay = r.number("min_per_day");
        a.efficiency = r.number("efficiency");
        for (const SegmentDef& s : segments) a.segmentAffinity.push_back(r.number(s.id.c_str()));
        a.kind = r.text("kind");
        a.age = {r.number("young"), r.number("middle"), r.number("older")};
        a.gender = {r.number("men"), r.number("women")};
        a.targetable = r.flag("targetable");
        adChannels.push_back(a);
    }

    if (!loadTable(directory, "audiences.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        const int ti = typeIndex(r.text("type"));
        if (ti < 0) continue;
        BusinessTypeDef& bt = types[static_cast<size_t>(ti)];
        bt.audAge = {r.number("young"), r.number("middle"), r.number("older")};
        bt.audGender = {r.number("men"), r.number("women")};
    }

    if (!loadTable(directory, "fixtures.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        FixtureDef f;
        f.id = r.text("id");
        f.kind = r.text("kind");
        f.tier = r.integer("tier");
        f.name = r.text("name");
        f.cost = r.number("cost");
        f.awareness = r.number("awareness");
        f.demand = r.number("demand");
        f.wear = r.number("wear");
        f.note = r.text("note");
        fixtures.push_back(f);
    }

    if (!loadTable(directory, "assets.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        AssetDef a;
        a.id = r.text("id");
        a.name = r.text("name");
        a.kind = r.text("kind");
        a.newPrice = r.number("new_price");
        a.usedPrice = r.number("used_price");
        a.lifeYears = std::max(1, r.integer("life_years"));
        a.runPerDay = r.number("run_per_day");
        a.insuranceMonth = r.number("insurance_month");
        a.maintYear = r.number("maint_year");
        a.capacity = r.integer("capacity");
        for (const std::string& x : splitText(r.text("capacity_types"), ';')) if (!x.empty()) a.capacityTypes.push_back(x);
        for (const std::string& x : splitText(r.text("demand_types"), ';')) if (!x.empty()) a.demandTypes.push_back(x);
        a.demandBoost = r.number("demand_boost");
        assets.push_back(a);
    }

    if (!loadTable(directory, "training.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        TrainingDef c;
        c.id = r.text("id");
        c.name = r.text("name");
        c.cost = r.number("cost");
        c.days = std::max(1, r.integer("days"));
        c.skillGain = r.number("skill_gain");
        c.cert = r.integer("cert") != 0;
        c.passRate = r.number("pass_rate");
        c.effect = r.text("effect");
        c.value = r.number("value");
        for (const std::string& x : splitText(r.text("roles"), ';')) if (!x.empty() && x != "any") c.roles.push_back(x);
        training.push_back(c);
    }

    if (!loadTable(directory, "upgrades.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        UpgradeDef u;
        u.id = r.text("id");
        u.name = r.text("name");
        u.kind = r.text("kind");
        for (const std::string& x : splitText(r.text("types"), ';')) if (!x.empty() && x != "any") u.types.push_back(x);
        u.setup = r.number("setup");
        u.monthly = r.number("monthly");
        u.effect = r.text("effect");
        u.value = r.number("value");
        u.value2 = r.number("value2");
        u.days = r.integer("days");
        u.minStaff = r.integer("min_staff");
        u.blurb = r.text("blurb");
        upgrades.push_back(u);
    }

    if (!loadTable(directory, "niches.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        NicheDef n;
        n.type = typeIndex(r.text("type"));
        if (n.type < 0) continue;
        n.id = r.text("id");
        n.name = r.text("name");
        n.minTier = std::max(1, r.integer("min_tier"));
        for (const std::string& part : splitText(r.text("segments"), ';')) {
            const size_t colon = part.find(':');
            if (colon == std::string::npos) continue;
            n.segments.emplace_back(part.substr(0, colon), std::atof(part.substr(colon + 1).c_str()));
        }
        n.ticket = r.number("ticket");
        if (n.ticket <= 0) n.ticket = 1.0;
        n.blurb = r.text("blurb");
        niches.push_back(n);
    }

    if (!loadTable(directory, "links.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        LinkDef l;
        l.supplier = typeIndex(r.text("supplier"));
        l.buyer = typeIndex(r.text("buyer"));
        if (l.supplier < 0 || l.buyer < 0) continue;
        l.what = r.text("what");
        l.monthlyLo = r.number("monthly_lo");
        l.monthlyHi = r.number("monthly_hi");
        l.costShare = r.number("cost_share");
        l.saving = r.number("saving");
        links.push_back(l);
    }

    if (!loadTable(directory, "events.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        EventDef e;
        e.id = r.text("id");
        e.name = r.text("name");
        e.scope = r.text("scope");
        const std::string months = r.text("months");
        if (months == "all") {
            for (int m = 1; m <= 12; ++m) e.months[static_cast<size_t>(m)] = true;
        } else {
            for (const std::string& m : splitText(months, ';')) {
                const int mi = std::atoi(m.c_str());
                if (mi >= 1 && mi <= 12) e.months[static_cast<size_t>(mi)] = true;
            }
        }
        e.weight = r.number("weight");
        e.leadDays = r.integer("lead_days");
        e.days = std::max(1, r.integer("days"));
        e.onBusinesses = r.text("on") == "businesses";
        const std::string typeList = r.text("types");
        if (typeList != "all") e.types = splitText(typeList, ';');
        e.mult = r.number("mult");
        e.othersMult = r.number("others_mult");
        e.headline = r.text("headline");
        e.reaction = r.text("reaction");
        events.push_back(e);
    }

    if (!loadTable(directory, "actions.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        actions.push_back(ActionDef{r.text("id"), r.text("name"), r.integer("minutes"), r.flag("assistant")});
    }

    if (!loadTable(directory, "names.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        const std::string kind = r.text("kind");
        const std::string value = r.text("value");
        if (kind == "first") firstNames.push_back(value);
        else if (kind == "last") lastNames.push_back(value);
        else if (kind == "landlord") landlordNames.push_back(value);
        else businessNameSuffixes[kind].push_back(value);
    }

    if (!loadTable(directory, "interview_questions.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        RowView r{t, row};
        interviewQuestions.push_back(InterviewQuestion{r.text("id"), r.text("topic"), std::max(1, r.integer("minutes")), r.text("text"), r.text("low"), r.text("mid"), r.text("high")});
    }

    if (!loadTable(directory, "season.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        if (row.size() < 13) continue;
        std::array<double, 12> curve{};
        for (int m = 0; m < 12; ++m) curve[static_cast<size_t>(m)] = toNumber(row[static_cast<size_t>(m + 1)]);
        seasonCurves[row[0]] = curve;
    }

    if (!loadTable(directory, "weekday.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        if (row.size() < 8) continue;
        std::array<double, 7> curve{};
        double sum = 0;
        for (int d = 0; d < 7; ++d) {
            curve[static_cast<size_t>(d)] = toNumber(row[static_cast<size_t>(d + 1)]);
            sum += curve[static_cast<size_t>(d)];
        }
        if (sum > 0) {
            for (double& v : curve) v *= 7.0 / sum;
        }
        weekdayCurves[row[0]] = curve;
    }

    if (!loadTable(directory, "hours.csv", t, error)) return false;
    for (const auto& row : t.rows) {
        if (row.size() < 25) continue;
        std::array<double, 24> curve{};
        double sum = 0;
        for (int h = 0; h < 24; ++h) {
            curve[static_cast<size_t>(h)] = toNumber(row[static_cast<size_t>(h + 1)]);
            sum += curve[static_cast<size_t>(h)];
        }
        if (sum > 0) {
            for (double& v : curve) v /= sum;
        }
        hourCurves[row[0]] = curve;
    }

    // Validate cross references so that the simulation can index without checks.
    for (const BusinessTypeDef& b : types) {
        if (b.products.empty() || b.kits.empty()) {
            error = "Business type " + b.id + " needs products and kits";
            return false;
        }
        if (roleIndex(b.staffRole) < 0) {
            error = "Business type " + b.id + " uses unknown role " + b.staffRole;
            return false;
        }
        for (const std::string& p : b.permits) {
            if (permitIndex(p) < 0) {
                error = "Business type " + b.id + " uses unknown permit " + p;
                return false;
            }
        }
    }
    if (roleIndex("assistant") < 0) {
        error = "roles.csv must define the assistant role";
        return false;
    }
    if (districts.empty() || banks.empty() || firstNames.empty() || lastNames.empty()) {
        error = "Data is missing districts, banks or names";
        return false;
    }
    return true;
}

bool TrainingDef::forRole(const std::string& role) const {
    return roles.empty() || std::find(roles.begin(), roles.end(), role) != roles.end();
}

bool UpgradeDef::forType(const std::string& type) const {
    return types.empty() || std::find(types.begin(), types.end(), type) != types.end();
}

bool AssetDef::addsCapacityFor(const std::string& type) const {
    return capacity > 0 && std::find(capacityTypes.begin(), capacityTypes.end(), type) != capacityTypes.end();
}

bool AssetDef::boostsDemandFor(const std::string& type) const {
    return demandBoost > 0 && std::find(demandTypes.begin(), demandTypes.end(), type) != demandTypes.end();
}

int GameData::typeIndex(const std::string& id) const {
    for (size_t i = 0; i < types.size(); ++i) if (types[i].id == id) return static_cast<int>(i);
    return -1;
}

int GameData::segmentIndex(const std::string& id) const {
    for (size_t i = 0; i < segments.size(); ++i) if (segments[i].id == id) return static_cast<int>(i);
    return -1;
}

int GameData::roleIndex(const std::string& id) const {
    for (size_t i = 0; i < roles.size(); ++i) if (roles[i].id == id) return static_cast<int>(i);
    return -1;
}

int GameData::permitIndex(const std::string& id) const {
    for (size_t i = 0; i < permits.size(); ++i) if (permits[i].id == id) return static_cast<int>(i);
    return -1;
}

int GameData::districtIndex(const std::string& id) const {
    for (size_t i = 0; i < districts.size(); ++i) if (districts[i].id == id) return static_cast<int>(i);
    return -1;
}

const ActionDef* GameData::action(const std::string& id) const {
    for (const ActionDef& a : actions) if (a.id == id) return &a;
    return nullptr;
}

double GameData::seasonMult(const std::string& code, int month) const {
    auto it = seasonCurves.find(code);
    if (it == seasonCurves.end() || month < 1 || month > 12) return 1.0;
    return it->second[static_cast<size_t>(month - 1)];
}

double GameData::weekdayMult(const std::string& code, int weekday) const {
    auto it = weekdayCurves.find(code);
    if (it == weekdayCurves.end() || weekday < 0 || weekday > 6) return 1.0;
    return it->second[static_cast<size_t>(weekday)];
}

double GameData::hourShare(const std::string& code, int hour) const {
    auto it = hourCurves.find(code);
    if (it == hourCurves.end() || hour < 0 || hour > 23) return 1.0 / 24.0;
    return it->second[static_cast<size_t>(hour)];
}

} // namespace gp
