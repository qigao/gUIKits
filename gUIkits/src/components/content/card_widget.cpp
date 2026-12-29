#include <gUIkits/components/card_widget.h>
#include "components/common/part_style.h"

namespace gUIkits {

void CardWidget::build_semantic_tree() {
    create_part("card-header", "header");
    create_part("card-footer", "footer");
    create_part("card-title", "title");
    create_part("card-subtitle", "subtitle");
}

void CardWidget::sync_host_semantics() {
    if (auto* title = part("title")) title->set_text(title_);
    if (auto* subtitle = part("subtitle")) subtitle->set_text(subtitle_);
    set_host_boolean_attribute("data-header", has_header_);
    set_host_boolean_attribute("data-footer", has_footer_);
    if (auto* host = host_element()) host->mark_paint_dirty();
}

void CardWidget::sync_host_semantics_for_layout(Element& elem) {
    const auto& s = elem.computed_style();
    auto* header = part("header");
    auto* footer = part("footer");
    const float w = elem.width(), h = std::max(0.f, elem.height());
    const float top = has_header_ ? std::clamp(detail::part_height(header, header_height_), 0.f, h) : 0;
    const float bottom = has_footer_ ? std::clamp(detail::part_height(footer, footer_height_), 0.f, h - top) : 0;
    detail::place_part(header, 0, 0, w, top);
    detail::place_part(footer, 0, h - bottom, w, bottom);

    const bool padded = s.declares(ComputedStyle::Padding);
    const float left = padded ? s.padding[3] : 16;
    const float width = w - left - (padded ? s.padding[1] : 16);
    float y = padded ? s.padding[0] : 16;
    for (auto* child : {part("title"), part("subtitle")}) {
        if (!child) continue;
        const float line = child->text().empty() ? 0.f :
            detail::part_height(child, child->computed_style().font_size * 1.2f);
        detail::place_part(child, left, y, width, std::min(line, h - bottom - y));
        y += line;
    }
}

void CardWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
    const auto& s = elem.computed_style();
    const auto stroke = detail::part_stroke(&elem, 1);
    out.draw_rect(0, 0, elem.width(), elem.height(), detail::control_radius(s, 8),
                  Paint::solid(detail::part_fill(&elem, Color::White)),
                  stroke > 0 ? Paint::solid(detail::part_border(&elem, color_from_u8(229,231,235,255)))
                             : Paint::none(), stroke);
}

} // namespace gUIkits
