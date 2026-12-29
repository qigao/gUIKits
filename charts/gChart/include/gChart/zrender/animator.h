#pragma once

#include <gUIkits/motion/easing.h>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace gChart::zr {

// ECharts / ZRender easing functions backed by gUIkits::easing for shared curves.
inline float evaluateEasing(std::string_view name, float k) {
    k = std::clamp(k, 0.0f, 1.0f);
    if (name == "linear") return gUIkits::easing::linear(k);
    if (name == "quadraticIn" || name == "ease-in") return gUIkits::easing::ease_in(k);
    if (name == "quadraticOut") return gUIkits::easing::ease_out(k);
    if (name == "quadraticInOut" || name == "ease") return gUIkits::easing::ease_in_out(k);
    if (name == "cubicIn" || name == "ease-in-cubic") return gUIkits::easing::ease_in_cubic(k);
    if (name == "cubicOut" || name == "ease-out" || name == "ease-out-cubic") {
        return gUIkits::easing::ease_out_cubic(k);
    }
    if (name == "cubicInOut" || name == "ease-in-out" || name == "ease-in-out-cubic") {
        return gUIkits::easing::ease_in_out_cubic(k);
    }
    if (name == "quarticOut") {
        const float t = k - 1.0f;
        return 1.0f - t * t * t * t;
    }
    if (name == "sinusoidalOut") {
        return std::sin(k * 1.57079632679f);
    }
    if (name == "exponentialOut") {
        return k >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * k);
    }
    if (name == "backOut" || name == "ease-out-back") {
        constexpr float s = 1.70158f;
        const float t = k - 1.0f;
        return t * t * ((s + 1.0f) * t + s) + 1.0f;
    }
    if (name == "elasticOut") {
        if (k <= 0.0f) return 0.0f;
        if (k >= 1.0f) return 1.0f;
        return std::pow(2.0f, -10.0f * k) * std::sin((k - 0.1f) * 6.2831853f / 0.4f) + 1.0f;
    }
    if (name == "bounceOut" || name == "ease-out-bounce") {
        return gUIkits::easing::ease_out_bounce(k);
    }
    return gUIkits::easing::ease_out_cubic(k);
}

} // namespace gChart::zr
