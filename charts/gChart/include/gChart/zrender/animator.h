#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

namespace gChart::zr {

// ECharts / ZRender easing functions (mirrors zrender/src/animation/easing.ts)
inline float evaluateEasing(std::string_view name, float k) {
    k = std::clamp(k, 0.0f, 1.0f);
    if (name == "linear") return k;
    if (name == "quadraticIn") return k * k;
    if (name == "quadraticOut") return k * (2.0f - k);
    if (name == "quadraticInOut") {
        float t = k * 2.0f;
        if (t < 1.0f) return 0.5f * t * t;
        t -= 1.0f;
        return -0.5f * (t * (t - 2.0f) - 1.0f);
    }
    if (name == "cubicIn") return k * k * k;
    if (name == "cubicOut" || name == "ease-out") {
        const float t = k - 1.0f;
        return t * t * t + 1.0f;
    }
    if (name == "cubicInOut" || name == "ease-in-out") {
        float t = k * 2.0f;
        if (t < 1.0f) return 0.5f * t * t * t;
        t -= 2.0f;
        return 0.5f * (t * t * t + 2.0f);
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
    if (name == "bounceOut") {
        if (k < (1.0f / 2.75f)) return 7.5625f * k * k;
        if (k < (2.0f / 2.75f)) { const float t = k - (1.5f / 2.75f); return 7.5625f * t * t + 0.75f; }
        if (k < (2.5f / 2.75f)) { const float t = k - (2.25f / 2.75f); return 7.5625f * t * t + 0.9375f; }
        const float t = k - (2.625f / 2.75f);
        return 7.5625f * t * t + 0.984375f;
    }
    // Default: ECharts default cubicOut
    const float t = k - 1.0f;
    return t * t * t + 1.0f;
}

} // namespace gChart::zr
