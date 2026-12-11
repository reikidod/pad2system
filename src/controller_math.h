#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pad2::input {

inline float normalizeAxis(std::int16_t value) {
    return value < 0 ? static_cast<float>(value) / 32768.0f
                     : static_cast<float>(value) / 32767.0f;
}

inline void applyRadialDeadzone(float& x, float& y, float deadzone) {
    const float magnitude = std::sqrt(x * x + y * y);
    if (magnitude < deadzone || magnitude < 0.0001f) {
        x = 0.0f;
        y = 0.0f;
        return;
    }
    const float scale = std::min(1.0f, (magnitude - deadzone) / (1.0f - deadzone)) / magnitude;
    x *= scale;
    y *= scale;
}

} // namespace pad2::input
