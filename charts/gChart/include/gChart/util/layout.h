#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <array>

namespace gChart::util {

struct BoxLayoutParams {
    Option left;
    Option right;
    Option top;
    Option bottom;
    Option width;
    Option height;
};

// Mirrors echarts/src/util/layout.ts#getLayoutRect
zr::BoundingRect getLayoutRect(const BoxLayoutParams& params,
                               float containerWidth,
                               float containerHeight,
                               float defaultWidth = 0.0f,
                               float defaultHeight = 0.0f);

// Parse ECharts borderRadius (number or [tl, tr, br, bl] or [top, bottom])
std::array<float, 4> parseBorderRadius(const Option& opt, float fallback = 0.0f);

// Parse ECharts padding ([all], [v, h], [t, r, b, l])
std::array<float, 4> parsePadding(const Option& opt, float fallback = 0.0f);

} // namespace gChart::util
