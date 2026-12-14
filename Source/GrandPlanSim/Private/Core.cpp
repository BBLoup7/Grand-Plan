#include "GrandPlanSim/Core.h"

#include <cstdio>
#include <cstdlib>

namespace gp {

std::string formatMoney(Money cents) {
    const bool negative = cents < 0;
    std::uint64_t value = static_cast<std::uint64_t>(negative ? -cents : cents);
    const std::uint64_t whole = value / 100u;
    const std::uint64_t frac = value % 100u;
    std::string digits = std::to_string(whole);
    std::string grouped;
    int count = 0;
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        if (count > 0 && count % 3 == 0) grouped.insert(grouped.begin(), ',');
        grouped.insert(grouped.begin(), *it);
        ++count;
    }
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), ".%02u", static_cast<unsigned>(frac));
    return std::string(negative ? "-$" : "$") + grouped + buffer;
}

std::string formatMoneyShort(Money cents) {
    const Money rounded = (cents >= 0 ? cents + 50 : cents - 50) / 100 * 100;
    std::string full = formatMoney(rounded);
    return full.substr(0, full.size() - 3);
}

// Howard Hinnant's civil-date algorithms.
Day makeDay(int year, int month, int dayOfMonth) {
    year -= month <= 2 ? 1 : 0;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = static_cast<unsigned>((153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + dayOfMonth - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<Day>(era * 146097 + static_cast<int>(doe) - 719468);
}

void splitDay(Day day, int& year, int& month, int& dayOfMonth) {
    const int z = day + 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int y = static_cast<int>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    dayOfMonth = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    year = y + (month <= 2 ? 1 : 0);
}

int weekdayOf(Day day) {
    // 1970-01-01 was a Thursday (weekday 3 when Monday = 0).
    const int w = (day + 3) % 7;
    return w < 0 ? w + 7 : w;
}

int monthOf(Day day) {
    int y, m, d;
    splitDay(day, y, m, d);
    return m;
}

int dayOfMonthOf(Day day) {
    int y, m, d;
    splitDay(day, y, m, d);
    return d;
}

int daysInMonth(int year, int month) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2) {
        const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        return leap ? 29 : 28;
    }
    return kDays[(month - 1) % 12];
}

bool isLastDayOfMonth(Day day) { return dayOfMonthOf(day + 1) == 1; }

bool isQuarterEnd(Day day) {
    if (!isLastDayOfMonth(day)) return false;
    const int m = monthOf(day);
    return m == 3 || m == 6 || m == 9 || m == 12;
}

const char* weekdayName(int weekday) {
    static const char* kNames[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    return kNames[((weekday % 7) + 7) % 7];
}

std::string formatDay(Day day) {
    static const char* kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int y, m, d;
    splitDay(day, y, m, d);
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%s %d %s %d", weekdayName(weekdayOf(day)), d, kMonths[m - 1], y);
    return buffer;
}

std::string isoDay(Day day) {
    int y, m, d;
    splitDay(day, y, m, d);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", y, m, d);
    return buffer;
}

bool parseIsoDay(const std::string& text, Day& out) {
    int y = 0, m = 0, d = 0;
    if (std::sscanf(text.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return false;
    if (m < 1 || m > 12 || d < 1 || d > daysInMonth(y, m)) return false;
    out = makeDay(y, m, d);
    return true;
}

std::uint64_t mixSeed(std::uint64_t a, std::uint64_t b, std::uint64_t c) {
    auto splitmix = [](std::uint64_t x) {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    };
    return splitmix(splitmix(splitmix(a) ^ b) ^ c);
}

} // namespace gp
