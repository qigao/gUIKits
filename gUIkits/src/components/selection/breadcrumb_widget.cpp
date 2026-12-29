/*
 * gUIkits - BreadcrumbWidget Implementation
 */

#include <gUIkits/components/breadcrumb_widget.h>
#include "components/common/part_style.h"
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>

namespace gUIkits {

BreadcrumbWidget::BreadcrumbWidget() {}

void BreadcrumbWidget::sync_host_semantics() {
    set_host_attribute("role", "navigation");
    set_host_attribute("aria-label", "Breadcrumb");
    set_host_attribute("data-count", std::to_string(items_.size()));
    if (items_.empty()) {
        set_host_attribute("data-state", "empty");
        clear_host_attribute("data-current-id");
    } else {
        set_host_attribute("data-state", "ready");
        set_host_attribute("data-current-id", items_.back().id);
    }
    if (hovered_index_ >= 0 && hovered_index_ < static_cast<int>(items_.size())) {
        set_host_attribute("data-hovered-id", items_[hovered_index_].id);
    } else {
        clear_host_attribute("data-hovered-id");
    }
}

void BreadcrumbWidget::set_items(const std::vector<Item>& items) {
    items_ = items;
    changed();
}

void BreadcrumbWidget::build_semantic_tree() {
    for (const char* name : {"current", "highlight", "separator"})
        detail::virtual_part(create_part("breadcrumb-part", name));
}

void BreadcrumbWidget::set_separator(const std::string& sep) {
    separator_ = sep;
    changed();
}

void BreadcrumbWidget::changed() {
    hovered_index_ = -1;
    sync_host_semantics();
    if (auto* host = host_element()) host->mark_paint_dirty();
}

// Content, separator and gap may all change between paint and a touch.
int BreadcrumbWidget::walk(const Element& elem, RenderCommandList* out, float hit_x) const {
    const auto& style = elem.computed_style();
    const auto& column = style.layout.column_gap;
    const float gap = std::max(0.f, column.kind == CssSizeKind::Length ? column.value :
                                    part("separator") ? style.gap : 8.f);
    const auto normal = detail::control_ink(style, color_from_u8(107,114,128,255));
    const auto current = detail::part_ink(part("current"), color_from_u8(17,24,39,255));
    const auto hover = detail::part_ink(part("highlight"), color_from_u8(59,130,246,255));
    const auto separator = detail::part_ink(part("separator"), color_from_u8(156,163,175,255));
    const float sep_width = approximate_segmented_text_width(&style, separator_);
    const float y = (elem.height() - style.font_size) / 2;
    const bool bold = style.font_weight >= FontWeight::Bold;
    float x = 0;
    for (int i = 0; i < static_cast<int>(items_.size()) && x < elem.width(); ++i) {
        const auto& label = items_[i].label;
        const float width = approximate_segmented_text_width(&style, label);
        const bool last = i + 1 == static_cast<int>(items_.size());
        if (!last && hit_x >= x && hit_x < x + width) return i;
        if (out) emit_segmented_text_line(*out, &style, label, x, y,
                                           last ? current : i == hovered_index_ ? hover : normal, bold);
        if (last) break;
        x += width + gap;
        if (out) emit_segmented_text_line(*out, &style, separator_, x, y, separator, bold);
        x += sep_width + gap;
    }
    return -1;
}

void BreadcrumbWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
    out.save();
    out.clip_rect(0, 0, elem.width(), elem.height());
    walk(elem, &out, -1);
    out.restore();
}

bool BreadcrumbWidget::handle_event(const Event& event, Element& elem) {
    const bool press = event.type == EventType::MouseDown && event.button == MouseButton::Left;
    if (!press && event.type != EventType::MouseMove && event.type != EventType::MouseLeave)
        return false;
    const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
    const bool inside = !elem.has_state("disabled") && event.type != EventType::MouseLeave &&
                        p.x >= 0 && p.x < elem.width() && p.y >= 0 && p.y < elem.height();
    const int index = inside ? walk(elem, nullptr, p.x) : -1;
    if (press) {
        if (index < 0) return false;
        const auto id = items_[index].id;
        if (click_callback_) click_callback_(index, id);
        emit_host_submit(id);
        return true;
    }
    if (hovered_index_ != index) {
        hovered_index_ = index;
        sync_host_semantics();
        elem.mark_paint_dirty();
    }
    return false;
}

} // namespace gUIkits
