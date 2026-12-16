#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <optional>
#include <string>
#include <string_view>

namespace gChart::util {

// Parse CSS color string (#rgb, #rgba, #rrggbb, #rrggbbaa, rgb(), rgba(), hsl(), named colors)
std::optional<zr::Color> parseColor(std::string_view text);

// Parse ECharts color/gradient option (string or {type: "linear"|"radial", colorStops: [...]})
zr::Paint parsePaint(const Option& opt, zr::Color fallback = zr::Color::Transparent);

// Convert color to #rrggbb hex string
std::string colorToHex(const zr::Color& c);

// HSL manipulation (mirrors zrender/src/tool/color.ts#modifyHSL & lift)
zr::Color modifyHSL(const zr::Color& c,
                    std::optional<float> hOverride,
                    std::optional<float> sScale,
                    std::optional<float> lOverrideOrDelta,
                    bool lIsAbsolute = false);

zr::Color liftColor(const zr::Color& c, float level); // level > 0 lightens, < 0 darkens
zr::Color lerpColor(const zr::Color& a, const zr::Color& b, float t);
zr::Color withAlpha(zr::Color c, float a);

} // namespace gChart::util
