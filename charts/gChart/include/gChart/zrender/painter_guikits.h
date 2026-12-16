#pragma once

#include "gChart/zrender/storage.h"
#include <gUIkits/render_command.h>

namespace gChart::zr {

// Compiles a ZRender Storage display list directly into gUIkits::RenderCommandList.
void paintToGuiKits(const Storage& storage,
                    gUIkits::RenderCommandList& commands,
                    float width,
                    float height,
                    std::optional<Color> backgroundColor = std::nullopt);

} // namespace gChart::zr
