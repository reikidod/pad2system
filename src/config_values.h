#pragma once

#include <cmath>
#include <string>
#include <limits>

namespace pad2::config {

inline float parseFiniteFloat(const std::string& value, float fallback) {
    try {
        std::size_t parsed = 0;
        const float result = std::stof(value, &parsed);
        if (parsed != value.size() || !std::isfinite(result)) return fallback;
        return result;
    } catch (...) {
        return fallback;
    }
}


inline int parseInteger(const std::string& value, int fallback) {
    try {
        std::size_t parsed = 0;
        const long long result = std::stoll(value, &parsed, 10);
        if (parsed != value.size() ||
            result < (std::numeric_limits<int>::min)() ||
            result > (std::numeric_limits<int>::max)()) return fallback;
        return static_cast<int>(result);
    } catch (...) {
        return fallback;
    }
}

} // namespace pad2::config
