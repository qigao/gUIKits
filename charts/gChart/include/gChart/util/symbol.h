#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/shapes.h"

#include <memory>
#include <string>
#include <string_view>

namespace gChart::util {

// Parse an SVG path `d` string (M/m/L/l/H/h/V/v/C/c/Q/q/S/s/T/t/A/a/Z/z) and compute its bounding rect
zr::BoundingRect computeSvgPathBounds(std::string_view d);

// Creates a ZRender Displayable for ECharts symbol types:
// "circle", "emptyCircle", "rect", "roundRect", "triangle", "diamond", "pin", "arrow",
// "path://...", "image://...", "none"
std::shared_ptr<zr::Displayable> createSymbol(std::string_view symbolType,
                                              float x,
                                              float y,
                                              float width,
                                              float height,
                                              const zr::Color& color,
                                              const zr::Style* styleOverride = nullptr);

// Emits a clipped decal pattern overlay (diagonal stripes, dots, or crosshatch) inside `rect`
// Used for ECharts aria.decal / itemStyle.decal accessibility patterns.
void emitDecalOverlay(zr::Group& group,
                      const zr::BoundingRect& rect,
                      int patternIndex,
                      const zr::Color& patternColor,
                      int z,
                      const Option* decalOpt = nullptr);

// Emits ECharts rich text (`{styleName|content}`) into `group` if `richOpt` is provided and text
// contains rich tags; otherwise emits a single zr::Text.
void emitRichOrPlainText(zr::Group& group,
                         const std::string& rawText,
                         float x,
                         float y,
                         const zr::Style& baseStyle,
                         int z,
                         const Option* richOpt = nullptr,
                         bool markAsSeriesLabel = false);

} // namespace gChart::util
