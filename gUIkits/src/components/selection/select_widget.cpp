#include <gUIkits/components/select_widget.h>
#include "components/common/combobox_parts.h"

namespace gUIkits {

SelectWidget::SelectWidget(const std::vector<std::string>& options, int selected_index)
    : options_(options), selected_index_(selected_index) {
  if (selected_index_ < -1 || selected_index_ >= static_cast<int>(options_.size())) {
    selected_index_ = -1;
  }
}

bool SelectWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                          float available_height, float& out_width,
                                          float& out_height) const {
  (void)available_width;
  (void)available_height;
  const auto* label = part("label");
  const auto& measure_style = label ? label->computed_style() : elem.computed_style();
  float widest = 0.0f;
  for (const auto& option : options_) {
    widest = std::max(widest,
                      approximate_segmented_text_width(&measure_style, option));
  }
  if (widest <= 0.0f) {
    widest = approximate_segmented_text_width(&measure_style, "Select");
  }

  const auto& style = elem.computed_style();
  const float padding = style.declares(ComputedStyle::Padding) ? style.padding[1] + style.padding[3] : 24;
  const float arrow = detail::part_width(part("arrow"), 12);
  out_width = std::max(120.0f, widest + padding + (arrow > 0 ? arrow + 14 : 0));
  out_height = 32.0f;
  return true;
}

void SelectWidget::sync_host_semantics() {
  set_host_attribute("role", "combobox");
  if (auto* label = part("label"))
    label->set_text(selected_index_ >= 0 ? options_[selected_index_] : "");
  if (auto* host = host_element()) host->mark_paint_dirty();
  set_host_data_state("open", "closed", expanded_);
  set_host_boolean_attribute("aria-expanded", expanded_);
  set_host_boolean_attribute("aria-disabled", disabled_);
  set_host_presence_attribute("disabled", disabled_);
  if (selected_index_ >= 0 && selected_index_ < static_cast<int>(options_.size())) {
    set_host_attribute("data-value", option_value(selected_index_));
  } else {
    clear_host_attribute("data-value");
  }
}

// ============================================================================
// 状态访问
// ============================================================================

void SelectWidget::set_options(const std::vector<std::string>& options) {
  options_ = options;
  metadata_.clear();
  options_changed();
}

void SelectWidget::set_items(std::vector<Option> items) {
  std::vector<std::string> labels;
  std::vector<OptionMetadata> metadata;
  labels.reserve(items.size());
  metadata.reserve(items.size());
  for (auto& item : items) {
    labels.push_back(std::move(item.label));
    metadata.push_back({std::move(item.value), item.disabled});
  }
  options_.swap(labels);
  metadata_.swap(metadata);
  options_changed();
}

const std::string& SelectWidget::option_value(int index) const {
  return metadata_.empty() ? options_[index] : metadata_[index].value;
}

int SelectWidget::find_option_index(std::string_view value) const {
  for (int i = 0; i < static_cast<int>(options_.size()); ++i) {
    if (option_value(i) == value)
      return i;
  }
  return -1;
}

bool SelectWidget::option_enabled(int index) const {
  return index >= 0 && index < static_cast<int>(options_.size()) &&
         (metadata_.empty() || !metadata_[index].disabled);
}

void SelectWidget::options_changed() {
  drag_.cancel();
  if (selected_index_ >= static_cast<int>(options_.size())) {
    selected_index_ = -1;
  }
  hovered_index_ = -1;
  scroll_offset_ = 0;

  sync_host_semantics();
}

void SelectWidget::set_selected_index(int index) {
  if (index < -1 || index >= static_cast<int>(options_.size())) {
    return;
  }

  if (selected_index_ != index) {
    selected_index_ = index;
    sync_host_semantics();

    if (change_callback_) {
      change_callback_(index, selected_value());
    }
    emit_host_change(selected_value());
  }
}

void SelectWidget::reset_selection(int index) {
  selected_index_ = option_enabled(index) ? index : -1;
  expanded_ = false;
  options_changed();
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void SelectWidget::set_expanded(bool expanded) {
  if (expanded_ != expanded) {
    expanded_ = expanded;
    drag_.cancel();

    if (expanded_) {
      scroll_offset_ = 0;
      if (auto* host = host_element()) scroll_offset_ = popup(*host).view(0).reveal(selected_index_);
    } else {
      hovered_index_ = -1;
    }

    sync_host_semantics();
  }
}

void SelectWidget::set_disabled(bool disabled) {
  if (disabled_ == disabled) {
    return;
  }
  disabled_ = disabled;
  if (disabled) drag_.cancel();
  sync_host_semantics();
}

// ============================================================================
// Widget 接口实现
// ============================================================================

void SelectWidget::build_semantic_tree() {
  detail::build_combo_parts([this](const char* name) { return create_part(name, name); });
}

detail::ComboPopup SelectWidget::popup(const Element& elem) const {
  return {elem, part("popup"), part("option"), part("selection"), part("highlight"),
          part("disabled-option"), detail::ComboKind::Select, static_cast<int>(options_.size())};
}

void SelectWidget::sync_host_semantics_for_layout(Element& elem) {
  auto* arrow = part("arrow");
  detail::ComboTrigger(elem, arrow, detail::ComboKind::Select).layout(elem, part("label"), arrow);
  scroll_offset_ = popup(elem).view(scroll_offset_).scroll;
}

bool SelectWidget::emit_part_render_commands(const Element&, const Element& child,
                                      std::string_view name, RenderCommandList& commands) {
  if (name != "arrow") return false;
  detail::combo_arrow(commands, child.computed_style(), 0, 0, child.width(), child.height(),
                      expanded_, detail::ComboKind::Select);
  return true;
}

void SelectWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  detail::draw_combo_trigger(commands, elem, part("label"), part("arrow"),
      selected_index_ >= 0 ? options_[selected_index_] : "", selected_index_ < 0,
      expanded_, detail::ComboKind::Select, is_semantic_tree_rendering());
}

void SelectWidget::emit_overlay_commands(const Element& elem, RenderCommandList& commands) {
  if (!expanded_) return;
  popup(elem).draw(commands, scroll_offset_, selected_index_, hovered_index_,
      [this](int i) -> const std::string& { return options_[i]; },
      [this](int i) { return option_enabled(i); });
}

bool SelectWidget::handle_event(const Event& event, Element& elem) {
  if (disabled_ || elem.has_state("disabled")) {
    return false;
  }

  switch (event.type) {
    case EventType::MouseDown: {
      drag_.cancel();
      if (detail::combo_trigger_hit(elem, event)) {
        toggle_dropdown(elem);
        return true;
      }
      if (!expanded_) return false;
      const auto view = popup(elem).view(scroll_offset_);
      const int index = view.hit(event);
      if (index >= 0 && view.max_scroll > 0) {
        drag_.begin(index, event.y, view.scroll);
        return true;
      }
      if (index >= 0 && !option_enabled(index)) return true;
      if (index >= 0) set_selected_index(index);
      set_expanded(false);
      return index >= 0;
    }
    case EventType::MouseUp: {
      if (!drag_.active()) return false;
      const auto view = popup(elem).view(scroll_offset_);
      const int index = view.hit(event);
      const bool tap = drag_.release(index, event.y, view.max_scroll, scroll_offset_);
      if (tap && option_enabled(index)) {
        set_selected_index(index);
        set_expanded(false);
      }
      elem.mark_paint_dirty();
      return true;
    }
    case EventType::MouseMove: {
      if (!expanded_) return false;
      const auto view = popup(elem).view(scroll_offset_);
      const int index = view.hit(event);
      if (drag_.move(event.y, view.max_scroll, scroll_offset_)) {
        hovered_index_ = -1;
        elem.mark_paint_dirty();
        return true;
      }
      const int next = option_enabled(index) ? index : -1;
      if (hovered_index_ != next) {
        hovered_index_ = next;
        elem.mark_paint_dirty();
      }
      return index >= 0;
    }
    case EventType::MouseWheel:
      if (!expanded_) return false;
      drag_.cancel();
      scroll_offset_ = popup(elem).view(scroll_offset_).wheel(event);
      hovered_index_ = -1;
      elem.mark_paint_dirty();
      return true;
    case EventType::KeyDown:
      drag_.cancel();
      return handle_key_down(event, elem);
    case EventType::FocusOut:
      set_expanded(false);
      return false;
    default:
      return false;
  }
}

bool SelectWidget::handle_key_down(const Event& event, Element& elem) {
  if (!elem.has_state("focus")) {
    return false;
  }

  switch (event.key) {
    case KeyCode::Enter:
    case KeyCode::KeypadEnter:
    case KeyCode::Space:
      if (!event.repeat) {
        if (expanded_ && option_enabled(hovered_index_)) {
          set_selected_index(hovered_index_);
          set_expanded(false);
        } else {
          toggle_dropdown(elem);
        }
      }
      return true;

    case KeyCode::Up:
    case KeyCode::Down: {
      const int step = event.key == KeyCode::Up ? -1 : 1;
      int start = expanded_ ? hovered_index_ : selected_index_;
      if (start < 0 && step < 0)
        start = static_cast<int>(options_.size());
      for (int i = start + step; i >= 0 && i < static_cast<int>(options_.size()); i += step) {
        if (!option_enabled(i)) continue;
        if (expanded_) {
          hovered_index_ = i;
          scroll_offset_ = popup(elem).view(scroll_offset_).reveal(i);
          elem.mark_paint_dirty();
        } else {
          set_selected_index(i);
        }
        break;
      }
      return true;
    }

    case KeyCode::Escape:
      if (expanded_) {
        set_expanded(false);
        return true;
      }
      break;

    default:
      break;
  }

  return false;
}

void SelectWidget::toggle_dropdown(Element& elem) {
  set_expanded(!expanded_);

  if (expanded_) {
    hovered_index_ = selected_index_;
    scroll_offset_ = popup(elem).view(0).reveal(selected_index_);
  }
}

} // namespace gUIkits
