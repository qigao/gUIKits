#pragma once

#include <cstddef>

namespace gUIkits::graphics {

// SVG numbers use a decimal point regardless of the caller's numeric locale.
// If the full path does not fit, leave an empty string.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 3, 4)))
#endif
void format_svg_path(char* buffer, std::size_t capacity, const char* pattern, ...);

} // namespace gUIkits::graphics
