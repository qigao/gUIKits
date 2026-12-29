#pragma once

#include <gUIkits/motion/types.h>
#include <cmath>
#include <string>

namespace gUIkits {
namespace easing {

inline float linear(float t) { return t; }

inline float ease_in(float t) { return t * t; }

inline float ease_out(float t) { return t * (2.0f - t); }

inline float ease_in_out(float t) {
    return t < 0.5f ? 2.0f * t * t : -1.0f + (4.0f - 2.0f * t) * t;
}

inline float ease_in_cubic(float t) { return t * t * t; }

inline float ease_out_cubic(float t) {
    float t1 = t - 1.0f;
    return t1 * t1 * t1 + 1.0f;
}

inline float ease_in_out_cubic(float t) {
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) / 2.0f;
}

inline float ease_out_bounce(float t) {
    if (t < 1.0f / 2.75f) {
        return 7.5625f * t * t;
    } else if (t < 2.0f / 2.75f) {
        t -= 1.5f / 2.75f;
        return 7.5625f * t * t + 0.75f;
    } else if (t < 2.5f / 2.75f) {
        t -= 2.25f / 2.75f;
        return 7.5625f * t * t + 0.9375f;
    } else {
        t -= 2.625f / 2.75f;
        return 7.5625f * t * t + 0.984375f;
    }
}

using EasingFunction = float (*)(float);

inline EasingFunction get(EasingType type) {
    switch (type) {
        case EasingType::Linear: return linear;
        case EasingType::Ease: return ease_in_out;
        case EasingType::EaseIn: return ease_in;
        case EasingType::EaseOut: return ease_out;
        case EasingType::EaseInOut: return ease_in_out;
        case EasingType::CubicBezier: return ease_in_out;  // Fallback
        default: return ease_in_out;
    }
}

inline EasingFunction get(const std::string& name) {
    if (name == "linear") return linear;
    if (name == "ease") return ease_in_out;
    if (name == "ease-in") return ease_in;
    if (name == "ease-out") return ease_out;
    if (name == "ease-in-out") return ease_in_out;
    if (name == "ease-in-cubic") return ease_in_cubic;
    if (name == "ease-out-cubic") return ease_out_cubic;
    if (name == "ease-in-out-cubic") return ease_in_out_cubic;
    if (name == "ease-out-bounce") return ease_out_bounce;
    return ease_in_out;  // Default
}

inline float sample_bezier_x(float t, float x1, float x2) {
    return 3.0f * (1.0f - t) * (1.0f - t) * t * x1 + 3.0f * (1.0f - t) * t * t * x2 + t * t * t;
}

inline float sample_bezier_y(float t, float y1, float y2) {
    return 3.0f * (1.0f - t) * (1.0f - t) * t * y1 + 3.0f * (1.0f - t) * t * t * y2 + t * t * t;
}

inline float sample_bezier_derivative_x(float t, float x1, float x2) {
    return 3.0f * (1.0f - 3.0f * x2 + 3.0f * x1) * t * t + 6.0f * (x2 - 2.0f * x1) * t + 3.0f * x1;
}

inline float evaluate_cubic_bezier(float x1, float y1, float x2, float y2, float x) {
    float t = x;
    for (int i = 0; i < 8; ++i) {
        float x_est = sample_bezier_x(t, x1, x2) - x;
        if (std::abs(x_est) < 1e-6f) {
            break;
        }
        float dx = sample_bezier_derivative_x(t, x1, x2);
        if (std::abs(dx) < 1e-6f) {
            break;
        }
        t -= x_est / dx;
    }
    if (t < 0.0f || t > 1.0f) {
        float low = 0.0f, high = 1.0f;
        t = x;
        for (int i = 0; i < 12; ++i) {
            float x_est = sample_bezier_x(t, x1, x2);
            if (std::abs(x_est - x) < 1e-5f) {
                break;
            }
            if (x_est < x) {
                low = t;
            } else {
                high = t;
            }
            t = (low + high) * 0.5f;
        }
    }
    return sample_bezier_y(t, y1, y2);
}

} // namespace easing
} // namespace gUIkits
