/*
 * gUIkits - SwitchWidget Implementation
 */

#include "components/common/part_size.h"
#include <gUIkits/core/presentation.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>

namespace gUIkits {

SwitchWidget::SwitchWidget(const std::string& label, bool checked)
    : label_(label), checked_(checked) {}

void SwitchWidget::build_semantic_tree() {
    track_ = create_part("track", "track");
    thumb_ = create_part("thumb", "thumb");
    label_element_ = create_part("label", "label");
}

bool SwitchWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                          float available_height, float& out_width,
                                          float& out_height) const {
    (void)available_width;
    (void)available_height;
    const float switch_width = detail::part_width(track_, 50.0f);
    const float switch_height = detail::part_height(track_, 28.0f);
    const auto& style = label_element_ ? label_element_->computed_style() : elem.computed_style();
    const float label_spacing = std::max(0.f, elem.computed_style().gap);
    const float font_size = style.font_size > 0.0f ? style.font_size : 14.0f;
    ComputedStyle measure_style = style;
    measure_style.font_size = font_size;
    const float label_width = label_.empty()
                                  ? 0.0f
                                  : approximate_segmented_text_width(
                                        &measure_style, label_);
    out_width = switch_width + (label_.empty() ? 0.0f : label_spacing + label_width);
    out_height = std::max(switch_height, font_size);
    return true;
}

void SwitchWidget::sync_host_semantics() {
    set_host_attribute("role", "switch");
    set_host_data_state("checked", "unchecked", checked_);
    set_host_boolean_attribute("aria-checked", checked_);
    set_host_boolean_attribute("aria-disabled", disabled_);
    set_host_presence_attribute("disabled", disabled_);
    set_host_state("checked", checked_);
}

void SwitchWidget::set_checked(bool checked) {
    if (checked_ != checked) {
        reset_checked(checked);
        if (change_callback_) {
            change_callback_(checked_);
        }
        emit_host_change(checked_ ? "true" : "false");
    }
}

void SwitchWidget::reset_checked(bool checked) {
    if (checked_ == checked) return;
    checked_ = checked;
    invalidate_render_cache();
    sync_host_semantics();
}

void SwitchWidget::set_label(const std::string& label) {
    label_ = label;
    if (label_element_) {
        label_element_->set_text(label);
    }
    invalidate_render_cache();
}

void SwitchWidget::set_disabled(bool disabled) {
    if (disabled_ == disabled) {
        return;
    }
    disabled_ = disabled;
    invalidate_render_cache();
    sync_host_semantics();
}

void SwitchWidget::update_part_geometry(const Element& elem) {
    if (!track_ || !thumb_ || !label_element_) {
        return;
    }

    const float track_width = detail::part_width(track_, 50.0f);
    const float track_height = detail::part_height(track_, 28.0f);
    const float track_y = (elem.height() - track_height) * 0.5f;
    const bool rtl = elem.computed_style().direction == Direction::Rtl;
    const float track_x = rtl ? std::max(0.f, elem.width() - track_width) : 0.f;
    track_->set_layout_bounds(track_x, track_y, track_width, track_height);

    const float fallback_thumb_size = std::max(track_height - 4.0f, 0.0f);
    const float thumb_width = detail::part_width(thumb_, fallback_thumb_size);
    const float thumb_height = detail::part_height(thumb_, fallback_thumb_size);
    const float margin = std::max((track_height - thumb_height) * 0.5f, 0.0f);
    const float travel = std::max(track_width - thumb_width - margin * 2.0f, 0.0f);
    const float position = motion::progress(*thumb_);
    thumb_->set_layout_bounds(track_x + margin + travel * (rtl ? 1.f - position : position),
                              track_y + (track_height - thumb_height) * 0.5f,
                              thumb_width, thumb_height);

    const float spacing =
        std::max(0.f, elem.computed_style().gap);
    label_element_->set_text(label_);
    label_element_->set_visible(!label_.empty());
    const float label_width = label_.empty()
                                  ? 0.0f
                                  : approximate_segmented_text_width(
                                        &label_element_->computed_style(), label_);
    label_element_->set_layout_bounds(
        rtl ? std::max(0.f, track_x - spacing - label_width) : track_width + spacing,
        0.0f, label_width, elem.height());
}

void SwitchWidget::sync_host_semantics_for_layout(Element& elem) {
    sync_host_semantics();
    update_part_geometry(elem);
}

void SwitchWidget::invalidate_render_cache() {
    dirty_ = true;
    if (auto* host = host_element()) {
        host->mark_paint_dirty();
    }
}

void SwitchWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
    if (!host_element()) {
        const auto& style = elem.computed_style();
        constexpr float width = 50.0f;
        constexpr float height = 28.0f;
        const float thumb_size = std::max(height - 4.0f, 0.0f);
        const float margin = 2.0f;
        const float travel = std::max(width - thumb_size - margin * 2.0f, 0.0f);
        const Color track = checked_ || elem.has_state("checked")
                                ? style.accent_color.value_or(color_from_u8(34, 197, 94, 255))
                                : color_from_u8(200, 200, 200, 255);
        const Color thumb = color_from_u8(255, 255, 255, 255);
        commands.draw_rect(0.0f, 0.0f, width, height, height * 0.5f,
                           Paint::solid(track), Paint::none(), 0.0f);
        commands.draw_circle(margin + thumb_size * 0.5f + travel * (checked_ || elem.has_state("checked") ? 1.f : 0.f),
                             height * 0.5f, thumb_size * 0.5f,
                             Paint::solid(thumb), Paint::none(), 0.0f);
        if (!label_.empty()) {
            const float spacing =
                std::max(0.f, style.gap);
            commands.draw_text(label_, width + spacing,
                               height * 0.5f - style.font_size * 0.5f,
                               style.font_family, style.font_size,
                               style.font_weight >= FontWeight::Bold,
                               style.text_color);
        }
    }
    dirty_ = false;
}

bool SwitchWidget::handle_event(const Event& event, Element& elem) {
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
