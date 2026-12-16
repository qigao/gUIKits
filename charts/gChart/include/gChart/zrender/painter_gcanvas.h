#pragma once

#include "gChart/zrender/storage.h"
#include <gcanvas/context.hpp>

#include <optional>

namespace gChart::zr {

// Renders a ZRender Storage display list directly onto a native ::gcanvas::Context
// without going through gUIkits or legacy scene/PlotScene.
void paintToGCanvas(const Storage& storage,
                    ::gcanvas::Context& context,
                    float width,
                    float height,
                    std::optional<Color> backgroundColor = std::nullopt);

} // namespace gChart::zr
