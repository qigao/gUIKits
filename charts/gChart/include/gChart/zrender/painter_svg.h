#pragma once

#include "gChart/zrender/storage.h"

#include <optional>
#include <string>

namespace gChart::zr {

// Compiles a ZRender Storage display list into a standalone SVG document.
std::string paintToSvg(const Storage& storage,
                       float width,
                       float height,
                       std::optional<Color> backgroundColor = std::nullopt);

} // namespace gChart::zr
