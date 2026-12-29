#pragma once

#include "control_style.h"
#include "part_size.h"
#include <gUIkits/render_command.h>

namespace gUIkits::detail {

// Virtual items reuse a bounded set of styled elements. A plain visibility
// flag is recomputed during layout and would paint a second copy over the host.
inline void virtual_part(Element* part) {
    if (part) part->set_attribute("hidden");
}

inline Color part_ink(const Element* part, Color fallback) {
    return part && part->computed_style().declares(ComputedStyle::Foreground)
               ? part->computed_style().text_color : fallback;
}

inline Color control_ink(const ComputedStyle& style, Color fallback) {
    return style.declares(ComputedStyle::Foreground) || !(style.text_color == Color{0, 0, 0, 1})
               ? style.text_color : fallback;
}

inline Color part_fill(const Element* part, Color fallback) {
    return part && control_has_fill(part->computed_style())
               ? part->computed_style().background_color : fallback;
}

inline Color part_border(const Element* part, Color fallback) {
    return part && control_has_border_color(part->computed_style())
               ? part->computed_style().border_color : fallback;
}

inline float part_stroke(const Element* part, float fallback) {
    if (!part) return fallback;
    const auto& style = part->computed_style();
    const float width = control_border_width(style);
    return style.declares(ComputedStyle::BorderWidth) || width > 0 ? width : fallback;
}

inline float part_radius(const Element* part, float fallback) {
    return part ? control_radius(part->computed_style(), fallback) : fallback;
}

inline void place_part(Element* part, float x, float y, float width, float height) {
    if (!part) return;
    part->set_layout_bounds(x, y, std::max(0.f, width), std::max(0.f, height));
    part->set_visible(width > 0 && height > 0);
}

} // namespace gUIkits::detail
