#pragma once

#include "gChart/zrender/storage.h"
#include <gcanvas/context.hpp>

#include <optional>
#include <vector>

namespace gChart::zr {

struct GCanvasRasterCache {
    const ::gcanvas::Context* context = nullptr;
    std::vector<::gcanvas::Image*> slots;
};

// Renders a ZRender Storage display list directly onto a native ::gcanvas::Context
// without going through gUIkits or legacy scene/PlotScene.
void paintToGCanvas(const Storage& storage,
                    ::gcanvas::Context& context,
                    float width,
                    float height,
                    std::optional<Color> backgroundColor = std::nullopt,
                    GCanvasRasterCache* rasterCache = nullptr);

} // namespace gChart::zr
