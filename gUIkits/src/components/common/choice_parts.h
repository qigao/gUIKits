#pragma once

#include "part_size.h"
#include <gUIkits/core/presentation.h>
#include <gUIkits/text_layout.h>

namespace gUIkits::detail {

inline void measure_choice(const Element& elem, const Element* surface, const Element* text,
                           const std::string& label, float& width, float& height) {
    const auto& style = text ? text->computed_style() : elem.computed_style();
    const float font_size = style.font_size > 0.0f ? style.font_size : 14.0f;
    width = part_width(surface, 20.0f);
    height = std::max(part_height(surface, 20.0f), font_size);
    if (!label.empty()) {
        width += std::max(0.f, elem.computed_style().gap) +
                 approximate_segmented_text_width(&style, label);
    }
}

// A checkbox mark fills its box. A radio dot occupies half the diameter.
// An explicit indicator size is always the unscaled size.
inline void layout_choice(const Element& elem, Element* box, Element* indicator, Element* text,
                          const std::string& label, float fraction) {
    if (!box || !indicator || !text) return;
    const float box_width = part_width(box, 20.0f);
    const float box_height = part_height(box, 20.0f);
    const bool rtl = elem.computed_style().direction == Direction::Rtl;
    const float box_x = rtl ? std::max(0.0f, elem.width() - box_width) : 0.0f;
    const float box_y = (elem.height() - box_height) * 0.5f;
    box->set_layout_bounds(box_x, box_y, box_width, box_height);

    const float indicator_width = part_width(indicator, box_width * fraction);
    const float indicator_height = part_height(indicator, box_height * fraction);
    const float scale = motion::progress(*indicator);
    const float scaled_width = indicator_width * scale;
    const float scaled_height = indicator_height * scale;
    indicator->set_layout_bounds(box_x + (box_width - scaled_width) * 0.5f,
                                  box_y + (box_height - scaled_height) * 0.5f,
                                  scaled_width, scaled_height);
    // Keep a newly selected zero-size mark in the paint traversal so that
    // the first nonzero sample can invalidate it on the next frame.
    indicator->set_visible(scale > 0.f || indicator->computed_style().motion_progress > 0.f);

    const float spacing =
        std::max(0.f, elem.computed_style().gap);
    text->set_text(label);
    text->set_visible(!label.empty());
    const float label_width = label.empty()
                                  ? 0.0f
                                  : approximate_segmented_text_width(
                                        &text->computed_style(), label);
    const float label_x = rtl ? std::max(0.0f, box_x - spacing - label_width) : box_width + spacing;
    text->set_layout_bounds(label_x, 0.0f, label_width, elem.height());
}

}  // namespace gUIkits::detail
