#pragma once

#include <cmath>
#include <string>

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

} // namespace pad2::config
