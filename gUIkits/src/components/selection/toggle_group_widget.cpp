#include <gUIkits/components/toggle_group_widget.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>
#include "components/common/part_style.h"

namespace gUIkits {
namespace {

// Read the current gap on both paths, even if the host bounds did not change.
struct ToggleRow {
    float width, step;
    ToggleRow(const Element& elem, int count) {
        const auto& style = elem.computed_style();
        const auto& column = style.layout.column_gap;
        const float gap = std::max(0.f, column.kind == CssSizeKind::Length ? column.value : style.gap);
        width = count ? std::max(0.f, (elem.width() - gap * (count - 1)) / count) : 0.f;
        step = width + gap;
    }
};

} // namespace

ToggleGroupWidget::ToggleGroupWidget(const std::vector<Option>& options)
    : options_(options) {
    selected_index_ = focused_index_ = next_enabled(-1, 1);
}

int ToggleGroupWidget::next_enabled(int from, int step) const {
    const int count = static_cast<int>(options_.size());
    for (int i = 0; i < count; ++i) {
        from = (from + step + count) % count;
        if (!options_[from].disabled) return from;
    }
    return -1;
}

void ToggleGroupWidget::build_semantic_tree() {
    for (const char* name : {"item", "selection", "highlight", "disabled"})
        detail::virtual_part(create_part("toggle-part", name));
}

void ToggleGroupWidget::sync_host_semantics() {
    const bool single = !multi_select_ && selected_index_ >= 0;
    const auto count = multi_select_ ? selected_indices_.size() : std::size_t(single);
    set_host_attribute("role", multi_select_ ? "group" : "radiogroup");
    set_host_attribute("data-orientation", "horizontal");
    set_host_attribute("aria-orientation", "horizontal");
    set_host_attribute("data-state", options_.empty() ? "empty" : count ? "selected" : "unselected");
    set_host_state("selected", count != 0);
    set_host_attribute("data-selected-count", std::to_string(count));
    if (single) {
        set_host_attribute("data-value", options_[selected_index_].id);
        set_host_attribute("data-selected-index", std::to_string(selected_index_));
    } else {
        clear_host_attribute("data-value");
        clear_host_attribute("data-selected-index");
    }
}

void ToggleGroupWidget::selection_changed() {
    sync_host_semantics();
    if (auto* host = host_element()) host->mark_paint_dirty();
}

void ToggleGroupWidget::set_options(const std::vector<Option>& options) {
    options_ = options;
    selected_index_ = focused_index_ = next_enabled(-1, 1);
    selected_indices_.clear();
    hovered_index_ = -1;
    selection_changed();
}

void ToggleGroupWidget::set_multi_select(bool multi) {
    multi_select_ = multi;
    selection_changed();
}

void ToggleGroupWidget::set_selected_index(int index) {
    if (index < -1 || index >= static_cast<int>(options_.size())) return;
    selected_index_ = index;
    if (index >= 0 && !options_[index].disabled) focused_index_ = index;
    selection_changed();
    if (change_callback_ && index >= 0) change_callback_(index, options_[index].id);
}

std::string ToggleGroupWidget::selected_id() const {
    return selected_index_ >= 0 ? options_[selected_index_].id : "";
}

void ToggleGroupWidget::set_selected_indices(const std::vector<int>& indices) {
    std::vector<int> valid;
    std::vector<bool> seen(options_.size());
    for (int index : indices) {
        if (index < 0 || index >= static_cast<int>(options_.size()) || seen[index]) continue;
        seen[index] = true;
        valid.push_back(index);
    }
    selected_indices_ = std::move(valid);
    selection_changed();
}

bool ToggleGroupWidget::is_selected(int index) const {
    if (index < 0 || index >= static_cast<int>(options_.size())) return false;
    if (!multi_select_) return index == selected_index_;
    return std::find(selected_indices_.begin(), selected_indices_.end(), index) != selected_indices_.end();
}

void ToggleGroupWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
    const int count = static_cast<int>(options_.size());
    const ToggleRow row(elem, count);
    if (row.width <= 0 || elem.height() <= 0) return;
    const auto* item = part("item");
    const auto& style = item ? item->computed_style() : elem.computed_style();
    const auto ink = detail::part_ink(item, detail::control_ink(elem.computed_style(),
                                                               color_from_u8(100,100,100,255)));
    const auto fill = detail::part_fill(item, Color::White);
    const auto border = detail::part_border(item, color_from_u8(200,200,200,255));
    const float radius = detail::part_radius(item, 4), stroke = detail::part_stroke(item, 1);
    for (int i = 0; i < count; ++i) {
        const bool selected = is_selected(i);
        const auto* state = selected ? part("selection") : nullptr;
        const bool disabled = elem.has_state("disabled") || options_[i].disabled;
        const bool focused = elem.has_state("focus-visible") && i == focused_index_;
        const auto* overlay = disabled ? part("disabled") :
                              (focused || i == hovered_index_) ? part("highlight") : nullptr;
        const float x = i * row.step;
        const auto bg = detail::part_fill(state, selected ? color_from_u8(59,130,246,255) : fill);
        const auto color = disabled ? color_from_u8(156, 163, 175, 255) :
                           detail::part_ink(state, selected ? Color::White : ink);
        const float line = detail::part_stroke(overlay, detail::part_stroke(state, stroke));
        const auto edge = detail::part_border(overlay, detail::part_border(state, border));
        out.draw_rect(x, 0, row.width, elem.height(),
                      detail::part_radius(overlay, detail::part_radius(state, radius)),
                      Paint::solid(detail::part_fill(overlay, bg)),
                      line > 0 ? Paint::solid(edge) : Paint::none(), line);
        const auto& label = options_[i].label;
        const float width = approximate_segmented_text_width(&style, label);
        out.save();
        out.clip_rect(x, 0, row.width, elem.height());
        emit_segmented_text_line(out, &style, label, x + (row.width - width) / 2,
                                 (elem.height() - style.font_size) / 2,
                                 detail::part_ink(overlay, color), style.font_weight >= FontWeight::Bold);
        out.restore();
    }
}

void ToggleGroupWidget::activate(int index) {
    focused_index_ = index;
    const auto id = options_[index].id;
    if (!multi_select_) {
        if (index == selected_index_) return;
        set_selected_index(index);
    } else {
        auto it = std::find(selected_indices_.begin(), selected_indices_.end(), index);
        if (it != selected_indices_.end()) selected_indices_.erase(it);
        else selected_indices_.push_back(index);
        selection_changed();
        if (change_callback_) change_callback_(index, id);
    }
    emit_host_change(id);
}

bool ToggleGroupWidget::handle_event(const Event& event, Element& elem) {
    if (event.type == EventType::KeyDown && elem.has_state("focus") &&
        !elem.has_state("disabled") && focused_index_ >= 0) {
        int index = focused_index_;
        switch (event.key) {
            case KeyCode::Left: index = next_enabled(index, -1); break;
            case KeyCode::Right: index = next_enabled(index, 1); break;
            case KeyCode::Home: index = next_enabled(-1, 1); break;
            case KeyCode::End: index = next_enabled(0, -1); break;
            case KeyCode::Enter:
            case KeyCode::KeypadEnter:
            case KeyCode::Space:
                if (!event.repeat) activate(index);
                return true;
            default: return false;
        }
        if (multi_select_) {
            focused_index_ = index;
            elem.mark_paint_dirty();
        } else {
            activate(index);
        }
        return true;
    }
    const bool press = event.type == EventType::MouseDown && event.button == MouseButton::Left;
    if (!press && event.type != EventType::MouseMove && event.type != EventType::MouseLeave)
        return false;
    const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
    const int count = static_cast<int>(options_.size());
    const ToggleRow row(elem, count);
    int index = -1;
    if (event.type != EventType::MouseLeave && !elem.has_state("disabled") &&
        row.width > 0 && p.x >= 0 && p.x < elem.width() && p.y >= 0 && p.y < elem.height()) {
        const int slot = static_cast<int>(p.x / row.step);
        if (slot < count && !options_[slot].disabled && p.x < slot * row.step + row.width) index = slot;
    }
    if (!press) {
        if (index != hovered_index_) {
            hovered_index_ = index;
            elem.mark_paint_dirty();
        }
        return false;
    }
    if (index < 0) return false;
    activate(index);
    return true;
}

} // namespace gUIkits
