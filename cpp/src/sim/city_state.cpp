#include "sim/city_state.h"

#include <array>
#include <cstdio>

namespace cityscape {
namespace {

constexpr std::array<const char*, 12> kMonths = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

} // namespace

std::string CityState::dateText() const {
    const int m = (month >= 1 && month <= 12) ? month : 1;
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%02d %s YEAR %d", day, kMonths[size_t(m - 1)], year);
    return buffer;
}

std::string CityState::fundsText() const {
    // Grouped in thousands. The font has no comma at a readable weight, so a
    // space does the separating.
    const bool negative = funds < 0;
    uint64_t value = uint64_t(negative ? -funds : funds);

    std::string digits = std::to_string(value);
    std::string grouped;
    int count = 0;
    for (int i = int(digits.size()) - 1; i >= 0; --i) {
        grouped.push_back(digits[size_t(i)]);
        if (++count % 3 == 0 && i > 0) grouped.push_back(' ');
    }
    for (size_t i = 0, j = grouped.size(); i < j / 2; ++i)
        std::swap(grouped[i], grouped[j - 1 - i]);

    return (negative ? "-$" : "$") + grouped;
}

} // namespace cityscape
