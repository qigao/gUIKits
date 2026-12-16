#include "gChart/util/layout.h"
#include "gChart/util/number.h"

#include <algorithm>
#include <string>

namespace gChart::util {

namespace {

bool isAutoOrNull(const Option& opt) {
    return opt.is_null() || (opt.is_string() && opt.get_ref<const std::string&>() == "auto");
}

} // namespace

zr::BoundingRect getLayoutRect(const BoxLayoutParams& params,
                               float containerWidth,
                               float containerHeight,
                               float defaultWidth,
                               float defaultHeight) {
    auto resolveAxis = [](const Option& startOpt, const Option& endOpt, const Option& sizeOpt,
                          float containerSize, float fallbackSize,
                          const char* startKw, const char* centerKw, const char* endKw)
        -> std::pair<float, float> {
        const bool hasStart = !isAutoOrNull(startOpt);
        const bool hasEnd = !isAutoOrNull(endOpt);
        const bool hasSize = !isAutoOrNull(sizeOpt);

        float size = hasSize
            ? static_cast<float>(parsePercent(sizeOpt, containerSize, fallbackSize))
            : fallbackSize;

        if (hasStart && startOpt.is_string()) {
            const auto& kw = startOpt.get_ref<const std::string&>();
            if (kw == startKw) return {0.0f, size > 0.0f ? size : containerSize};
            if (kw == centerKw) return {(containerSize - size) * 0.5f, size};
            if (kw == endKw) return {containerSize - size, size};
        }

        const float start = hasStart ? static_cast<float>(parsePercent(startOpt, containerSize, 0.0)) : 0.0f;
        const float end = hasEnd ? static_cast<float>(parsePercent(endOpt, containerSize, 0.0)) : 0.0f;

        if (hasStart && hasEnd && !hasSize) {
            return {start, (std::max)(0.0f, containerSize - start - end)};
        }
        if (hasStart) {
            return {start, size > 0.0f ? size : (std::max)(0.0f, containerSize - start)};
        }
        if (hasEnd) {
            const float w = size > 0.0f ? size : (std::max)(0.0f, containerSize - end);
            return {(std::max)(0.0f, containerSize - end - w), w};
        }
        return {0.0f, size > 0.0f ? size : containerSize};
    };

    const auto [x, w] = resolveAxis(params.left, params.right, params.width,
                                    containerWidth, defaultWidth, "left", "center", "right");
    const auto [y, h] = resolveAxis(params.top, params.bottom, params.height,
                                    containerHeight, defaultHeight, "top", "middle", "bottom");
    return {x, y, w, h};
}

std::array<float, 4> parseBorderRadius(const Option& opt, float fallback) {
    if (opt.is_number()) {
        const float r = (std::max)(0.0f, opt.get<float>());
        return {r, r, r, r};
    }
    if (opt.is_array()) {
        if (opt.size() == 1 && opt[0].is_number()) {
            const float r = (std::max)(0.0f, opt[0].get<float>());
            return {r, r, r, r};
        }
        if (opt.size() == 2) {
            const float a = opt[0].is_number() ? (std::max)(0.0f, opt[0].get<float>()) : fallback;
            const float b = opt[1].is_number() ? (std::max)(0.0f, opt[1].get<float>()) : fallback;
            return {a, a, b, b};
        }
        if (opt.size() >= 4) {
            return {
                opt[0].is_number() ? (std::max)(0.0f, opt[0].get<float>()) : fallback,
                opt[1].is_number() ? (std::max)(0.0f, opt[1].get<float>()) : fallback,
                opt[2].is_number() ? (std::max)(0.0f, opt[2].get<float>()) : fallback,
                opt[3].is_number() ? (std::max)(0.0f, opt[3].get<float>()) : fallback
            };
        }
    }
    return {fallback, fallback, fallback, fallback};
}

std::array<float, 4> parsePadding(const Option& opt, float fallback) {
    if (opt.is_number()) {
        const float p = opt.get<float>();
        return {p, p, p, p};
    }
    if (opt.is_array()) {
        if (opt.size() == 1 && opt[0].is_number()) {
            const float p = opt[0].get<float>();
            return {p, p, p, p};
        }
        if (opt.size() == 2) {
            const float v = opt[0].is_number() ? opt[0].get<float>() : fallback;
            const float h = opt[1].is_number() ? opt[1].get<float>() : fallback;
            return {v, h, v, h};
        }
        if (opt.size() >= 4) {
            return {
                opt[0].is_number() ? opt[0].get<float>() : fallback,
                opt[1].is_number() ? opt[1].get<float>() : fallback,
                opt[2].is_number() ? opt[2].get<float>() : fallback,
                opt[3].is_number() ? opt[3].get<float>() : fallback
            };
        }
    }
    return {fallback, fallback, fallback, fallback};
}

} // namespace gChart::util
