/*
 * gUIkits - RadioWidget Implementation
 */

#include "components/common/choice_parts.h"
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>

namespace gUIkits {

RadioWidget::RadioWidget(const std::string& label, const std::string& value,
                         const std::string& group, bool checked)
    : checked_(checked), label_(label), value_(value), group_(group) {}

bool RadioWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                         float available_height, float& out_width,
                                         float& out_height) const {
    (void)available_width;
    (void)available_height;
    detail::measure_choice(elem, circle_, label_element_, label_, out_width, out_height);
    return true;
}

void RadioWidget::sync_host_semantics() {
    set_host_attribute("role", "radio");
    set_host_data_state("checked", "unchecked", checked_);
    set_host_boolean_attribute("aria-checked", checked_);
    set_host_boolean_attribute("aria-disabled", disabled_);
    set_host_presence_attribute("disabled", disabled_);
    if (group_.empty()) {
        clear_host_attribute("data-group");
    } else {
        set_host_attribute("data-group", group_);
    }
    if (value_.empty()) {
        clear_host_attribute("data-value");
    } else {
        set_host_attribute("data-value", value_);
    }
    set_host_state("checked", checked_);
}

void RadioWidget::set_checked(bool checked) {
    if (checked_ == checked) return;
    reset_checked(checked);
    if (checked && change_callback_) change_callback_(value_, group_);
}

void RadioWidget::reset_checked(bool checked) {
    if (checked_ != checked) {
        checked_ = checked;
        dirty_ = true;
        sync_host_semantics();

        if (checked) {
            auto* host = host_element();
            auto* parent = host ? host->parent_elem() : nullptr;
            const auto* role = parent ? parent->attribute("role") : nullptr;
            if (role && *role == "radiogroup") {
                parent->for_each_child([this](Element* sibling) {
                    auto* radio = sibling->widget_as<RadioWidget>();
                    if (radio && radio != this) radio->reset_checked(false);
                });
            }
        }
    }
}

void RadioWidget::set_label(const std::string& label) {
    label_ = label;
    if (label_element_) label_element_->set_text(label);
    if (auto* host = host_element()) host->mark_layout_dirty();
    dirty_ = true;
}

void RadioWidget::set_disabled(bool disabled) {
    if (disabled_ == disabled) {
        return;
    }
    disabled_ = disabled;
    dirty_ = true;
    sync_host_semantics();
}

void RadioWidget::build_semantic_tree() {
    circle_ = create_part("circle", "circle");
    dot_ = create_part("dot", "dot");
    label_element_ = create_part("label", "label");
}

void RadioWidget::sync_host_semantics_for_layout(Element& elem) {
    sync_host_semantics();
    detail::layout_choice(elem, circle_, dot_, label_element_, label_, 0.5f);
}

bool RadioWidget::paints_part_box(std::string_view name) const {
    return name == "circle" || name == "dot";
}

bool RadioWidget::emit_part_render_commands(const Element&, const Element& part,
                                            std::string_view name, RenderCommandList& commands) {
    if (!paints_part_box(name)) return false;
    const float radius = std::min(part.width(), part.height()) * 0.5f;
    if (radius > 0.0f) {
        const auto& style = part.computed_style();
        const float stroke = style.border_width[0];
        commands.draw_circle(part.width() * 0.5f, part.height() * 0.5f, radius,
                             Paint::solid(style.background_color),
                             stroke > 0.0f ? Paint::solid(style.border_color) : Paint::none(),
                             stroke);
    }
    return true;
}

void RadioWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
    if (!host_element()) {
        const auto& style = elem.computed_style();
        const Color white = color_from_u8(255, 255, 255, 255);
        const Color fill = checked_ || elem.has_state("checked")
                               ? style.accent_color.value_or(color_from_u8(59, 130, 246, 255))
                               : white;
        commands.draw_circle(10, 10, 10, Paint::solid(fill),
                             Paint::solid(color_from_u8(200, 200, 200, 255)), 2);
        if (checked_ || elem.has_state("checked"))
            commands.draw_circle(10, 10, 5, Paint::solid(white), Paint::none(), 0);
        if (!label_.empty()) {
            commands.draw_text(label_, 20 + std::max(0.f, style.gap),
                               10 - style.font_size * 0.5f, style.font_family, style.font_size,
                               style.font_weight >= FontWeight::Bold, style.text_color);
        }
    }
    dirty_ = false;
}

bool RadioWidget::handle_event(const Event& event, Element& elem) {
    if (disabled_ || elem.has_state("disabled")) {
        return false;
    }

    switch (event.type) {
        case EventType::MouseDown:
            if (event.button == MouseButton::Left) {
                if (!checked_) {
                    set_checked(true);
                    elem.mark_paint_dirty();
                }
                return true;
            }
            break;

        case EventType::KeyDown:
            if (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter ||
                event.key == KeyCode::Space) {
                if (event.repeat) return true;
                if (!checked_) {
                    set_checked(true);
                    elem.mark_paint_dirty();
                }
                return true;
            }
            break;

        default:
            break;
    }

    return false;
}

} // namespace gUIkits
