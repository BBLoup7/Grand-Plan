// Grand Plan simulation core: basic types shared by every part of the sim.
// This code is plain C++17 with no Unreal dependencies, so it builds both inside
// the Unreal module and in the headless CMake build used for tests.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// Exports the sim from the GrandPlanSim DLL in Unreal's modular builds; empty in the CMake build.
#if defined(GRANDPLANSIM_API)
#include "HAL/Platform.h" // defines DLLEXPORT / DLLIMPORT used by GRANDPLANSIM_API
#define GP_API GRANDPLANSIM_API
#else
#define GP_API
#endif

namespace gp {

// Money is stored as whole cents so that ledgers balance exactly.
using Money = std::int64_t;

inline Money toCents(double dollarsValue) { return static_cast<Money>(std::llround(dollarsValue * 100.0)); }
inline double toDollars(Money cents) { return static_cast<double>(cents) / 100.0; }
GP_API std::string formatMoney(Money cents);            // "$1,234.56" or "-$12.00"
GP_API std::string formatMoneyShort(Money cents);       // "$1,235" (no cents)

using Id = std::int32_t;
constexpr Id kNoId = -1;

constexpr int kHoursPerDay = 24;
constexpr int kDaysPerWeek = 7;
constexpr int kMaxSegments = 8;

// ---------------------------------------------------------------------------
// Calendar. A Day is the number of days since 1970-01-01 (civil, proleptic Gregorian).
// ---------------------------------------------------------------------------
using Day = std::int32_t;

GP_API Day makeDay(int year, int month, int dayOfMonth);
GP_API void splitDay(Day day, int& year, int& month, int& dayOfMonth);
GP_API int weekdayOf(Day day);              // 0 = Monday ... 6 = Sunday
GP_API int monthOf(Day day);                // 1..12
GP_API int dayOfMonthOf(Day day);           // 1..31
GP_API int daysInMonth(int year, int month);
GP_API bool isLastDayOfMonth(Day day);
GP_API bool isQuarterEnd(Day day);          // last day of Mar, Jun, Sep, Dec
GP_API std::string formatDay(Day day);      // "Mon 14 Dec 2026"
GP_API std::string isoDay(Day day);         // "2026-12-14"
GP_API bool parseIsoDay(const std::string& text, Day& out);
GP_API const char* weekdayName(int weekday); // "Mon"

// ---------------------------------------------------------------------------
// Deterministic random numbers (PCG32). The standard library distributions are
// implementation-defined, so we only use our own helpers on top of raw bits.
// ---------------------------------------------------------------------------
class Rng {
public:
    Rng() = default;
    explicit Rng(std::uint64_t seed, std::uint64_t stream = 54u) { reseed(seed, stream); }

    void reseed(std::uint64_t seed, std::uint64_t stream = 54u) {
        state_ = 0u;
        inc_ = (stream << 1u) | 1u;
        nextU32();
        state_ += seed;
        nextU32();
    }

    std::uint32_t nextU32() {
        const std::uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const std::uint32_t xorshifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
        const std::uint32_t rot = static_cast<std::uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }

    // Uniform in [0, 1).
    double uniform() { return static_cast<double>(nextU32()) / 4294967296.0; }
    double range(double lo, double hi) { return lo + (hi - lo) * uniform(); }
    // Uniform integer in [lo, hi] inclusive.
    int rangeInt(int lo, int hi) {
        if (hi <= lo) return lo;
        const std::uint32_t span = static_cast<std::uint32_t>(hi - lo + 1);
        return lo + static_cast<int>(nextU32() % span);
    }
    bool chance(double probability) { return uniform() < probability; }
    // Approximately normal(0,1) using the sum of uniforms (fast, portable).
    double gaussian() {
        double sum = 0.0;
        for (int i = 0; i < 12; ++i) sum += uniform();
        return sum - 6.0;
    }

    std::uint64_t state() const { return state_; }
    std::uint64_t inc() const { return inc_; }
    void restore(std::uint64_t state, std::uint64_t inc) { state_ = state; inc_ = inc; }

private:
    std::uint64_t state_ = 0x853c49e6748fea9bULL;
    std::uint64_t inc_ = 0xda3e39cb94b95bdbULL;
};

// Mixes several numbers into one seed, so each (world seed, day, purpose) gets its own stream.
GP_API std::uint64_t mixSeed(std::uint64_t a, std::uint64_t b, std::uint64_t c = 0);

template <typename T>
inline T clampValue(T value, T lo, T hi) { return value < lo ? lo : (value > hi ? hi : value); }

} // namespace gp
