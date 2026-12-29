/*
 * gUIkits - CheckboxWidget Implementation
 */

#include "components/common/choice_parts.h"
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>

namespace gUIkits {

CheckboxWidget::CheckboxWidget(const std::string& label, bool checked)
    : label_(label), checked_(checked) {}

void CheckboxWidget::build_semantic_tree() {
    box_ = create_part("box", "box");
    indicator_ = create_part("indicator", "indicator");
    label_element_ = create_part("label", "label");
}

bool CheckboxWidget::paints_part_box(std::string_view part_name) const {
    return part_name == "indicator";
}

bool CheckboxWidget::emit_part_render_commands(
    const Element& host, const Element& part, std::string_view part_name,
    RenderCommandList& commands) {
    (void)host;
    if (part_name != "indicator" || part.width() <= 0.0f || part.height() <= 0.0f) {
        return part_name == "indicator";
    }

    const Color color = part.computed_style().text_color;
    const float stroke_width = std::max(std::min(part.width(), part.height()) * 0.12f, 1.5f);
    commands.draw_line(part.width() * 0.20f, part.height() * 0.52f,
                       part.width() * 0.42f, part.height() * 0.73f,
                       Paint::solid(color), stroke_width);
    commands.draw_line(part.width() * 0.42f, part.height() * 0.73f,
                       part.width() * 0.82f, part.height() * 0.27f,
                       Paint::solid(color), stroke_width);
    return true;
}

bool CheckboxWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                            float available_height, float& out_width,
                                            float& out_height) const {
    (void)available_width;
    (void)available_height;
    detail::measure_choice(elem, box_, label_element_, label_, out_width, out_height);
    return true;
}

void CheckboxWidget::sync_host_semantics() {
    set_host_attribute("role", "checkbox");
    set_host_data_state("checked", "unchecked", checked_);
    set_host_boolean_attribute("aria-checked", checked_);
    set_host_boolean_attribute("aria-disabled", disabled_);
    set_host_presence_attribute("disabled", disabled_);
    set_host_state("checked", checked_);
}

void CheckboxWidget::reset_checked(bool checked) {
    checked_ = checked;
    invalidate_render_cache();
    sync_host_semantics();
}

void CheckboxWidget::set_checked(bool checked) {
    if (checked_ != checked) {
        reset_checked(checked);

        if (change_callback_) {
            change_callback_(checked_);
        }
        emit_host_change(checked_ ? "true" : "false");
    }
}

void CheckboxWidget::set_label(const std::string& label) {
    label_ = label;
    if (label_element_) {
        label_element_->set_text(label);
    }
    invalidate_render_cache();
}

void CheckboxWidget::set_disabled(bool disabled) {
    if (disabled_ == disabled) {
        return;
    }
    disabled_ = disabled;
    invalidate_render_cache();
    sync_host_semantics();
}

void CheckboxWidget::update_part_geometry(const Element& elem) {
    detail::layout_choice(elem, box_, indicator_, label_element_, label_, 1.0f);
}

void CheckboxWidget::sync_host_semantics_for_layout(Element& elem) {
    sync_host_semantics();
    update_part_geometry(elem);
}

void CheckboxWidget::invalidate_render_cache() {
    dirty_ = true;
    if (auto* host = host_element()) {
        host->mark_paint_dirty();
    }
}

void CheckboxWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
    if (!host_element()) {
        const auto* style = &elem.computed_style();
        constexpr float size = 20.0f;
        const float spacing = std::max(0.f, style->gap);
        const bool rtl = style->direction == Direction::Rtl;
        const float box_x = rtl ? std::max(0.0f, elem.width() - size) : 0.0f;
        const Color background = checked_ || elem.has_state("checked")
                                     ? style->accent_color.value_or(color_from_u8(59, 130, 246, 255))
                                     : color_from_u8(255, 255, 255, 255);
        const Color border = color_from_u8(200, 200, 200, 255);
        commands.draw_rect(box_x, 0.0f, size, size, size * 0.15f,
                           Paint::solid(background), Paint::solid(border), 2.0f);

        if (checked_ || elem.has_state("checked")) {
            const float center = size * 0.5f;
            const float mark_size = size * 0.4f;
            const Color mark = color_from_u8(255, 255, 255, 255);
            commands.draw_line(box_x + center - mark_size * 0.5f, center,
                               box_x + center - mark_size * 0.2f,
                               center + mark_size * 0.4f, Paint::solid(mark), 2.0f);
            commands.draw_line(box_x + center - mark_size * 0.2f,
                               center + mark_size * 0.4f,
                               box_x + center + mark_size * 0.5f,
                               center - mark_size * 0.4f, Paint::solid(mark), 2.0f);
        }
        if (!label_.empty()) {
            const float label_x = rtl ? std::max(0.0f, box_x - spacing - approximate_segmented_text_width(style, label_))
                                      : size + spacing;
            commands.draw_text(label_, label_x,
                               size * 0.5f - style->font_size * 0.5f,
                               style->font_family, style->font_size,
                               style->font_weight >= FontWeight::Bold,
                               style->text_color);
        }
    }
    dirty_ = false;
}

bool CheckboxWidget::handle_event(const Event& event, Element& elem) {
    if (disabled_ || elem.has_state("disabled")) {
        return false;
    }

    switch (event.type) {
        case EventType::MouseDown:
            if (event.button == MouseButton::Left) {
                set_checked(!checked_);

                elem.mark_paint_dirty();
                return true;
            }
            break;

        case EventType::KeyDown:
            if (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter ||
                event.key == KeyCode::Space) {
                if (event.repeat) return true;
                set_checked(!checked_);

                elem.mark_paint_dirty();
                return true;
            }
            break;

        default:
            break;
    }

    return false;
}

} // namespace gUIkits
