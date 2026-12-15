// Open books: owner-defined groups, quick broad sorting, and an accounting firm that sorts in detail.
#include "GrandPlanSim/World.h"
#include "SimInternal.h"

#include <algorithm>
#include <cstdlib>

namespace gp {

const char* bookCategoryName(int category) {
    switch (category) {
        case BookSales: return "Sales";
        case BookSupplies: return "Stock and supplies";
        case BookWages: return "Wages and payroll";
        case BookRent: return "Rent";
        case BookUtilities: return "Utilities";
        case BookMarketing: return "Marketing";
        case BookInsurance: return "Insurance";
        case BookFees: return "Fees, permits and taxes";
        case BookLoan: return "Loans and interest";
        case BookOwner: return "Owner money in or out";
        case BookEquipment: return "Equipment and fit-out";
        default: return "?";
    }
}

namespace {
int bookCategoryFor(Account a) {
    switch (a) {
        case Account::Revenue: case Account::Receivables: case Account::SalesTaxPayable: case Account::CashOnHand: return BookSales;
        case Account::Inventory: case Account::CostOfGoods: case Account::Spoilage: return BookSupplies;
        case Account::Wages: case Account::WagesPayable: return BookWages;
        case Account::Rent: case Account::Deposits: return BookRent;
        case Account::Utilities: return BookUtilities;
        case Account::Marketing: return BookMarketing;
        case Account::Insurance: return BookInsurance;
        case Account::LoansPayable: case Account::Interest: return BookLoan;
        case Account::OwnerEquity: case Account::Investments: return BookOwner;
        case Account::Equipment: case Account::AccumulatedDepreciation: return BookEquipment;
        default: return BookFees;
    }
}

int findGroup(const Business& b, const std::string& name, int parent) {
    for (size_t i = 0; i < b.bookGroups.size(); ++i)
        if (b.bookGroups[i].parent == parent && b.bookGroups[i].name == name) return static_cast<int>(i);
    return -1;
}

int ensureGroup(Business& b, const std::string& name, int parent, bool income) {
    const int g = findGroup(b, name, parent);
    if (g >= 0) return g;
    b.bookGroups.push_back({name, parent, income});
    return static_cast<int>(b.bookGroups.size()) - 1;
}

// The starting chart: two levels, broad enough for quick books.
void defaultGroups(Business& b) {
    if (!b.bookGroups.empty()) return;
    const int rev = ensureGroup(b, "Revenue", -1, true);
    ensureGroup(b, "Service", rev, true);
    ensureGroup(b, "Product", rev, true);
    const int exp = ensureGroup(b, "Expenses", -1, false);
    for (int c = BookSupplies; c <= BookEquipment; ++c) {
        if (c == BookLoan || c == BookOwner) continue;
        ensureGroup(b, bookCategoryName(c), exp, false);
    }
    const int fin = ensureGroup(b, "Financing", -1, false);
    ensureGroup(b, bookCategoryName(BookLoan), fin, false);
    ensureGroup(b, bookCategoryName(BookOwner), fin, false);
}

int broadGroup(Business& b, const BookItem& it, bool productSale) {
    defaultGroups(b);
    if (it.answer == BookSales) return ensureGroup(b, productSale ? "Product" : "Service", findGroup(b, "Revenue", -1), true);
    if (it.answer == BookLoan || it.answer == BookOwner) return ensureGroup(b, bookCategoryName(it.answer), ensureGroup(b, "Financing", -1, false), false);
    return ensureGroup(b, bookCategoryName(it.answer), ensureGroup(b, "Expenses", -1, false), false);
}

void keepBooked(Business& b, const BookItem& it) {
    b.booked.push_back(it);
    if (b.booked.size() > 700) b.booked.erase(b.booked.begin(), b.booked.begin() + 100);
}
} // namespace

std::vector<BookItem> World::bankLines(const Business& b, Day from, Day to) const {
    std::vector<BookItem> items;
    for (const JournalEntry& e : b.ledger.journal()) {
        if (e.day < from || e.day > to) continue;
        Money cash = 0;
        Account other = Account::OtherExpense;
        Money otherSize = -1;
        for (const JournalLine& l : e.lines) {
            if (l.account == Account::Cash || l.account == Account::CashOnHand) cash += l.account == Account::Cash ? l.amount : 0;
            if (l.account == Account::Cash) continue;
            if (std::llabs(l.amount) > otherSize) {
                otherSize = std::llabs(l.amount);
                other = l.account;
            }
        }
        if (cash == 0) continue;
        BookItem item;
        item.day = e.day;
        item.memo = e.memo;
        item.amount = cash;
        item.answer = bookCategoryFor(other);
        if (!items.empty() && items.back().day == item.day && items.back().memo == item.memo) items.back().amount += cash;
        else items.push_back(item);
    }
    return items;
}

CommandResult World::setAccountingService(Id id, bool enabled) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    CommandResult r;
    if (!spendTime("accounting_service", false, r)) return r;
    b->accountingService = enabled;
    if (enabled) b->booksByHand = false;
    char buf[200];
    std::snprintf(buf, sizeof buf, "An accounting firm now keeps detailed books: $%.2f per bank line plus %.1f%% of sales, billed weekly.",
                  data.economy.accountingPerLine, data.economy.accountingRevenueShare * 100.0);
    r.message = enabled ? std::string(buf) : "Accounting firm let go. Do the books yourself each week.";
    return r;
}

CommandResult World::setBooksByHand(Id id, bool byHand) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    b->booksByHand = byHand;
    if (byHand) b->accountingService = false;
    defaultGroups(*b);
    CommandResult r;
    r.ok = true;
    r.message = byHand ? "You sort the books yourself, into your own groups. Open the worksheet before Sunday night."
                       : "Quick books: one button, broad groups only.";
    return r;
}

Money World::accountingFirmFee(const Business& b) const {
    const std::vector<BookItem> lines = bankLines(b, day - 6, day);
    Money sales = 0;
    for (const BookItem& it : lines) if (it.answer == BookSales && it.amount > 0) sales += it.amount;
    return toCents(data.economy.accountingPerLine * static_cast<double>(lines.size()) + toDollars(sales) * data.economy.accountingRevenueShare);
}

void World::autoBook(Business& b, bool detailed) {
    defaultGroups(b);
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    // How sales split between services and products, and between items, by list price and usual basket.
    double svc = 0, prod = 0;
    std::vector<double> weight(t.products.size(), 0.0);
    for (size_t p = 0; p < t.products.size() && p < b.products.size(); ++p) {
        weight[p] = std::max(0.0, b.products[p].price * t.products[p].basketShare);
        (t.products[p].stocked ? prod : svc) += weight[p];
    }
    const double total = std::max(1e-9, svc + prod);
    for (BookItem it : bankLines(b, day - 6, day)) {
        if (it.answer == BookSales && it.amount > 0) {
            if (!detailed) {
                // Broad: one line to Service, the rest to Product.
                const Money toProd = toCents(toDollars(it.amount) * prod / total);
                BookItem s = it;
                s.amount = it.amount - toProd;
                s.chosen = broadGroup(b, s, false);
                if (s.amount != 0) keepBooked(b, s);
                BookItem pr = it;
                pr.amount = toProd;
                pr.chosen = broadGroup(b, pr, true);
                if (pr.amount != 0) keepBooked(b, pr);
                continue;
            }
            Money left = it.amount;
            for (size_t p = 0; p < t.products.size(); ++p) {
                if (weight[p] <= 0) continue;
                BookItem one = it;
                one.amount = toCents(toDollars(it.amount) * weight[p] / total);
                left -= one.amount;
                one.memo = "Sales: " + t.products[p].name;
                const int parent = broadGroup(b, it, t.products[p].stocked);
                one.chosen = ensureGroup(b, t.products[p].name, parent, true);
                keepBooked(b, one);
            }
            if (left != 0 && !b.booked.empty()) b.booked.back().amount += left;
            continue;
        }
        const int parent = broadGroup(b, it, false);
        if (detailed) {
            // The firm files each payee under its own line ("Rent: Harbor Properties").
            std::string payee = it.memo;
            const size_t colon = payee.find(": ");
            if (colon != std::string::npos) payee = payee.substr(colon + 2);
            it.chosen = ensureGroup(b, payee.substr(0, 40), parent, false);
        } else {
            it.chosen = parent;
        }
        keepBooked(b, it);
    }
}

CommandResult World::doBooks(Id id, bool viaAssistant) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->booksDone) return CommandResult::fail("This week's books are already done.");
    if (b->accountingService) return CommandResult::fail("Your accounting firm already does the books.");
    if (b->booksByHand) return CommandResult::fail("You chose to sort the books yourself: open the worksheet.");
    CommandResult r;
    if (!spendTime("do_books", viaAssistant, r)) return r;
    autoBook(*b, false);
    b->booksDone = true;
    r.message = "Books and payroll done, sorted into broad groups (service, product, rent...). For detail, sort them yourself or hire a firm.";
    return r;
}

CommandResult World::openBooks(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (b->booksDone) return CommandResult::fail("This week's books are already filed.");
    if (b->books.open) return CommandResult::fail("The worksheet is already open.");
    CommandResult r;
    if (!spendTime("do_books_hand", false, r)) return r;
    defaultGroups(*b);
    BookWorksheet& w = b->books;
    w = BookWorksheet();
    w.open = true;
    w.to = day;
    w.from = day - 6;
    w.items = bankLines(*b, w.from, w.to);
    w.cashEnd = b->ledger.cash();
    r.message = "This week's worksheet is open: " + std::to_string(w.items.size()) + " bank lines to sort into your groups.";
    return r;
}

CommandResult World::sortBookItem(Id id, int item, int group) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned || !b->books.open) return CommandResult::fail("Open the worksheet first.");
    if (item < 0 || item >= static_cast<int>(b->books.items.size())) return CommandResult::fail("Unknown line.");
    if (group < -1 || group >= static_cast<int>(b->bookGroups.size())) return CommandResult::fail("Unknown group.");
    b->books.items[static_cast<size_t>(item)].chosen = group;
    CommandResult r;
    r.ok = true;
    return r;
}

CommandResult World::fileBooks(Id id) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned || !b->books.open) return CommandResult::fail("Open the worksheet first.");
    int unsorted = 0;
    for (const BookItem& it : b->books.items) {
        unsorted += it.chosen < 0 ? 1 : 0;
        keepBooked(*b, it);
    }
    b->books.open = false;
    b->booksDone = true;
    ++b->cleanBooksWeeks;
    for (double& t : player.bankTrust) t += 0.5;  // banks like books kept on time, however they are sorted
    CommandResult r;
    r.ok = true;
    r.message = "Books filed." + (unsorted > 0 ? " " + std::to_string(unsorted) + " lines left unsorted; they show as Unsorted in your reports." : std::string());
    return r;
}

CommandResult World::addBookGroup(Id id, const std::string& name, int parent) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    defaultGroups(*b);
    if (name.empty()) return CommandResult::fail("Give the group a name.");
    if (parent < -1 || parent >= static_cast<int>(b->bookGroups.size())) return CommandResult::fail("Unknown parent group.");
    if (findGroup(*b, name, parent) >= 0) return CommandResult::fail("That group already exists there.");
    if (b->bookGroups.size() >= 120) return CommandResult::fail("That is a lot of groups; merge some first.");
    const bool income = parent >= 0 ? b->bookGroups[static_cast<size_t>(parent)].income : false;
    b->bookGroups.push_back({name, parent, income});
    CommandResult r;
    r.ok = true;
    r.createdId = static_cast<Id>(b->bookGroups.size()) - 1;
    r.message = "Group added: " + name + ".";
    return r;
}

CommandResult World::renameBookGroup(Id id, int group, const std::string& name) {
    Business* b = findBusiness(id);
    if (!b || !b->playerOwned) return CommandResult::fail("Not your business.");
    if (group < 0 || group >= static_cast<int>(b->bookGroups.size()) || name.empty()) return CommandResult::fail("Unknown group.");
    b->bookGroups[static_cast<size_t>(group)].name = name;
    CommandResult r;
    r.ok = true;
    r.message = "Renamed to " + name + ".";
    return r;
}

std::vector<Money> World::bookTotals(const Business& b, Day from, Day to) const {
    std::vector<Money> totals(b.bookGroups.size() + 1, 0);  // last slot: unsorted
    for (const BookItem& it : b.booked) {
        if (it.day < from || it.day > to) continue;
        int g = it.chosen;
        if (g < 0 || g >= static_cast<int>(b.bookGroups.size())) {
            totals.back() += it.amount;
            continue;
        }
        for (int guard = 0; g >= 0 && guard < 16; ++guard) {
            totals[static_cast<size_t>(g)] += it.amount;
            g = b.bookGroups[static_cast<size_t>(g)].parent;
        }
    }
    return totals;
}

std::vector<World::Attention> World::attentionFor(const Business& b) const {
    std::vector<Attention> out;
    const BusinessTypeDef& t = data.types[static_cast<size_t>(b.type)];
    if (b.state == BizState::Planning) {
        const LaunchCost c = launchCost(b.type, b.space, b.kitTier, &b);
        out.push_back({2, b.ledger.cash() < c.total() ? "A plan only: it needs " + formatMoneyShort(c.total()) + " before you can sign the lease."
                                                      : "Funded: sign the lease to start the fit-out."});
        return out;
    }
    if (b.state == BizState::Bankrupt || b.state == BizState::Closed) {
        out.push_back({2, b.state == BizState::Bankrupt ? "Bankrupt: closed for good." : "Closed."});
        return out;
    }
    if (b.state == BizState::Setup) out.push_back({1, "Being fitted out: opens " + formatDay(std::max(b.readyDay, day + 1)) + ". Nobody can work or sell until then."});
    for (const PermitState& p : b.permits) {
        const PermitDef& pd = data.permits[static_cast<size_t>(p.permit)];
        if (p.expires == 0 && !p.pending) out.push_back({2, pd.name + ": required and not applied for. It cannot open without it."});
        else if (p.pending) out.push_back({1, pd.name + ": being processed, ready " + formatDay(p.readyDay) + "."});
        else if (p.expires - day <= 14) out.push_back({2, pd.name + " runs out " + formatDay(p.expires) + ". Renew it or the doors close."});
    }
    const int role = data.roleIndex(t.staffRole);
    int crew = 0;
    for (Id pid : b.staff) crew += people[static_cast<size_t>(pid)].role == role ? 1 : 0;
    if (crew == 0 && !t.selfServe) out.push_back({2, "Nobody is hired to serve customers. Post a job or work shifts yourself."});
    else if (b.state == BizState::Open && !shiftGaps(b).empty() && !t.selfServe) out.push_back({1, "Open hours next week with nobody on shift: customers will find the door locked."});
    if (b.ledger.cash() < 0) out.push_back({2, "The account is overdrawn (" + formatMoneyShort(b.ledger.cash()) + "). After 30 days the bank calls in your guarantee."});
    if (!b.booksDone && !b.accountingService && b.state == BizState::Open) out.push_back({1, "This week's books and payroll are due Sunday night."});
    if (!b.candidates.empty()) out.push_back({0, std::to_string(b.candidates.size()) + " people applied. Good ones take other jobs within days."});
    if (b.kitCondition < 0.5) out.push_back({1, "The equipment is worn: quality is slipping. Repair or renovate."});
    std::sort(out.begin(), out.end(), [](const Attention& x, const Attention& y) { return x.level > y.level; });
    return out;
}

} // namespace gp

