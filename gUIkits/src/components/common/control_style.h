#pragma once

#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <algorithm>
#include <iterator>

namespace gUIkits::detail {

// These controls use a single outline for all four sides.
inline float control_border_width(const ComputedStyle& style) {
    return *std::max_element(std::begin(style.border_width), std::end(style.border_width));
}

inline bool control_has_fill(const ComputedStyle& style) {
    return style.declares(ComputedStyle::Background) ||
           !(style.background_color == Color{1, 1, 1, 0});
}

inline bool control_has_border_color(const ComputedStyle& style) {
    return style.declares(ComputedStyle::BorderColor) ||
           !(style.border_color == Color{0, 0, 0, 1});
}

inline float control_radius(const ComputedStyle& style, float fallback) {
    return style.declares(ComputedStyle::BorderRadius) || style.border_radius[0] > 0
               ? style.border_radius[0] : fallback;
}

inline float control_font_size(const ComputedStyle& style, float fallback) {
    return style.declares(ComputedStyle::FontSize) || style.font_size != 16.0f
               ? style.font_size : fallback;
}

inline Color selected_text_color(const Element* selection, const ComputedStyle& host, Color normal) {
    if (selection && selection->computed_style().declares(ComputedStyle::Foreground))
        return selection->computed_style().text_color;
    return host.selection_color.value_or(normal);
}

}  // namespace gUIkits::detail
