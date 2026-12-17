#pragma once

#include <memory>
#include <string_view>

namespace gUIkits::tailwind {
class UtilityCatalog;
}

namespace gUIkits::detail {

std::shared_ptr<const tailwind::UtilityCatalog> builtin_utility_catalog();
std::string_view default_theme_styles();

}  // namespace gUIkits::detail
