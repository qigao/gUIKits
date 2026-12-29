#include <gUIkits/components/stepper_widget.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include "components/common/part_size.h"

namespace gUIkits {
namespace {

struct StepperLayout {
    float left, right, middle;

    StepperLayout(const Element& host, const Element* minus, const Element* plus)
        : left(detail::part_width(minus, 32)), right(detail::part_width(plus, 32)) {
        const float width = std::max(0.0f, host.width());
        if (left + right > width) {
            left *= width / (left + right);
            right = width - left;
        }
        middle = std::max(0.0f, width - left - right);
    }

    int hit(const Element& host, const Event& event) const {
        const auto p = detail::css_render_to_local(&host, graphics::Vec2(event.x, event.y));
        if (p.y < 0 || p.y >= host.height() || p.x < 0 || p.x >= host.width()) return -1;
        return p.x < left ? 0 : p.x >= host.width() - right ? 1 : -1;
    }
};

} // namespace

StepperWidget::StepperWidget(int value, int min_value, int max_value, int step)
    : value_(value), min_value_(min_value), max_value_(std::max(min_value, max_value)),
      step_(std::max(step, 1)) {
    value_ = std::clamp(value_, min_value_, max_value_);
}

void StepperWidget::build_semantic_tree() {
    if (auto* minus = create_part("decrement", "decrement")) minus->set_text("-");
    create_part("value", "value");
    if (auto* plus = create_part("increment", "increment")) plus->set_text("+");
}

void StepperWidget::sync_buttons() {
    const bool disabled = host_element() && host_element()->has_state("disabled");
    const auto sync = [&](Element* button, int index, bool at_limit) {
        if (!button) return;
        const bool inactive = disabled || at_limit;
        button->set_state("disabled", inactive);
        button->set_attribute("aria-disabled", inactive ? "true" : "false");
        const bool hovered = !inactive && hovered_button_ == index;
        button->set_hover(hovered);
        button->set_attribute("data-state", inactive ? "disabled" : hovered ? "hover" : "idle");
    };
    sync(part("decrement"), 0, value_ == min_value_);
    sync(part("increment"), 1, value_ == max_value_);
}

void StepperWidget::sync_host_semantics() {
    set_host_attribute("role", "spinbutton");
    set_host_attribute("aria-valuemin", std::to_string(min_value_));
    set_host_attribute("aria-valuemax", std::to_string(max_value_));
    const auto text = std::to_string(value_);
    set_host_attribute("aria-valuenow", text);
    if (auto* value = part("value")) value->set_text(text);
    sync_buttons();
}

void StepperWidget::sync_host_semantics_for_layout(Element& elem) {
    sync_buttons();
    auto* minus = part("decrement");
    auto* plus = part("increment");
    const StepperLayout box(elem, minus, plus);
    const auto place = [&](Element* child, float x, float width) {
        if (!child) return;
        child->set_layout_bounds(x, 0, width, elem.height());
        child->set_visible(width > 0);
    };
    place(minus, 0, box.left);
    place(part("value"), box.left, box.middle);
    place(plus, elem.width() - box.right, box.right);
}

void StepperWidget::set_min_value(int v) {
    min_value_ = v;
    max_value_ = std::max(v, max_value_);
    if (value_ < v) set_value(v);
    else sync_host_semantics();
}

void StepperWidget::set_max_value(int v) {
    max_value_ = v;
    min_value_ = std::min(v, min_value_);
    if (value_ > v) set_value(v);
    else sync_host_semantics();
}

void StepperWidget::set_value(int v) {
    const int next = std::clamp(v, min_value_, max_value_);
    if (value_ == next) return;
    value_ = next;
    sync_host_semantics();
    if (auto* host = host_element()) host->mark_paint_dirty();
    if (callback_) callback_(next);
    emit_host_change(std::to_string(next));
}

bool StepperWidget::handle_event(const Event& event, Element& elem) {
    if (event.type == EventType::MouseLeave || elem.has_state("disabled")) {
        hovered_button_ = -1;
        sync_buttons();
        return false;
    }
    int button = -1;
    if (event.type == EventType::KeyDown && elem.has_state("focus")) {
        if (event.key == KeyCode::Up) button = 1;
        if (event.key == KeyCode::Down) button = 0;
    } else if (event.type == EventType::MouseMove ||
               (event.type == EventType::MouseDown && event.button == MouseButton::Left)) {
        button = StepperLayout(elem, part("decrement"), part("increment")).hit(elem, event);
        if (event.type == EventType::MouseMove) {
            if (hovered_button_ != button) {
                hovered_button_ = button;
                sync_buttons();
                elem.mark_paint_dirty();
            }
            return false;
        }
    }
    if (button < 0) return false;
    const auto next = static_cast<long long>(value_) + (button ? step_ : -step_);
    set_value(static_cast<int>(std::clamp<long long>(next, min_value_, max_value_)));
    return true;
}

void StepperWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
    // Bound widgets are drawn by the normal box/text renderer.
    if (is_semantic_tree_rendering() && part("value")) return;
    const StepperLayout box(elem, part("decrement"), part("increment"));
    const auto draw = [&](const Element* child, float x, float width, const std::string& text) {
        if (width <= 0) return;
        const auto& s = child ? child->computed_style() : elem.computed_style();
        const float offset = (width - approximate_segmented_text_width(&s, text)) * 0.5f;
        commands.draw_text(text, x + offset, (elem.height() - s.font_size) * 0.5f,
                           s.font_family, s.font_size, s.font_weight == FontWeight::Bold, s.text_color);
    };
    draw(part("decrement"), 0, box.left, "-");
    draw(part("value"), box.left, box.middle, std::to_string(value_));
    draw(part("increment"), elem.width() - box.right, box.right, "+");
}

} // namespace gUIkits
