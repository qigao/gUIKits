#pragma once

#include <gUIkits/style_program.h>

#include <memory>

namespace gUIkits::tailwind {
class UtilityCatalog;
}

namespace gUIkits::detail {

std::shared_ptr<const tailwind::UtilityCatalog> builtin_utility_catalog();
const StyleLayerSpec& default_theme_layer();

}  // namespace gUIkits::detail
