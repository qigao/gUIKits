#include <gUIkits/components/dropdown_widget.h>
#include "components/common/combobox_parts.h"

namespace gUIkits {

DropdownWidget::DropdownWidget(const std::string& placeholder)
    : placeholder_(placeholder) {}

void DropdownWidget::sync_host_semantics() {
  set_host_attribute("role", "combobox");
  if (auto* label = part("label"))
    label->set_text(selected_index_ >= 0 ? options_[selected_index_].label : placeholder_);
  if (auto* host = host_element()) host->mark_paint_dirty();
  set_host_boolean_attribute("data-placeholder", selected_index_ < 0);
  set_host_data_state("open", "closed", open_);
  set_host_boolean_attribute("aria-expanded", open_);
  if (selected_value_.empty()) {
    clear_host_attribute("data-value");
  } else {
    set_host_attribute("data-value", selected_value_);
  }
}

void DropdownWidget::set_placeholder(const std::string& p) {
  placeholder_ = p;
  sync_host_semantics();
}

void DropdownWidget::add_option(const std::string& label, const std::string& value, bool disabled) {
  options_.push_back({label, value, disabled});
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void DropdownWidget::clear_options() {
  drag_.cancel();
  options_.clear();
  scroll_offset_ = 0;
  hover_index_ = -1;
  selected_index_ = -1;
  selected_value_.clear();
  sync_host_semantics();
}

void DropdownWidget::set_selected_value(const std::string& value) {
  for (size_t i = 0; i < options_.size(); i++) {
    if (options_[i].value == value) {
      selected_index_ = static_cast<int>(i);
      selected_value_ = value;
      sync_host_semantics();
      return;
    }
  }
  selected_index_ = -1;
  selected_value_.clear();
  sync_host_semantics();
}

void DropdownWidget::set_selected_index(int index) {
  if (index >= 0 && index < static_cast<int>(options_.size())) {
    selected_index_ = index;
    selected_value_ = options_[index].value;
    sync_host_semantics();
  }
}

void DropdownWidget::open() {
  if (open_) {
    return;
  }
  open_ = true;
  scroll_offset_ = 0;
  if (auto* host = host_element()) scroll_offset_ = popup(*host).view(0).reveal(selected_index_);
  hover_index_ = -1;
  sync_host_semantics();
}

void DropdownWidget::close() {
  if (!open_) {
    return;
  }
  open_ = false;
  drag_.cancel();
  sync_host_semantics();
}

void DropdownWidget::toggle() {
  if (open_) close();
  else open();
}

void DropdownWidget::build_semantic_tree() {
  detail::build_combo_parts([this](const char* name) { return create_part(name, name); });
}

detail::ComboPopup DropdownWidget::popup(const Element& elem) const {
  return {elem, part("popup"), part("option"), part("selection"), part("highlight"),
          part("disabled-option"), detail::ComboKind::Dropdown, static_cast<int>(options_.size())};
}

void DropdownWidget::sync_host_semantics_for_layout(Element& elem) {
  auto* arrow = part("arrow");
  detail::ComboTrigger(elem, arrow, detail::ComboKind::Dropdown).layout(elem, part("label"), arrow);
  scroll_offset_ = popup(elem).view(scroll_offset_).scroll;
}

bool DropdownWidget::emit_part_render_commands(const Element&, const Element& child,
                                      std::string_view name, RenderCommandList& commands) {
  if (name != "arrow") return false;
  detail::combo_arrow(commands, child.computed_style(), 0, 0, child.width(), child.height(),
                      open_, detail::ComboKind::Dropdown);
  return true;
}

void DropdownWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  detail::draw_combo_trigger(commands, elem, part("label"), part("arrow"),
      selected_index_ >= 0 ? options_[selected_index_].label : placeholder_, selected_index_ < 0,
      open_, detail::ComboKind::Dropdown, is_semantic_tree_rendering());
}

void DropdownWidget::emit_overlay_commands(const Element& elem, RenderCommandList& commands) {
  if (!open_) return;
  popup(elem).draw(commands, scroll_offset_, selected_index_, hover_index_,
      [this](int i) -> const std::string& { return options_[i].label; },
      [this](int i) { return !options_[i].disabled; });
}

bool DropdownWidget::handle_event(const Event& event, Element& elem) {
  if (elem.has_state("disabled")) return false;
  const auto view = popup(elem).view(scroll_offset_);
  const auto choose = [&](int index) {
    if (index < 0 || index >= static_cast<int>(options_.size()) || options_[index].disabled)
      return;
    set_selected_index(index);
    close();
    elem.mark_paint_dirty();
    if (on_change_) {
      const auto value = selected_value_;
      on_change_(value);
    }
    emit_host_change(selected_value_);
  };
  const auto highlight = [&](int start, int step) {
    for (int index = start; index >= 0 && index < static_cast<int>(options_.size()); index += step) {
      if (options_[index].disabled) continue;
      hover_index_ = index;
      scroll_offset_ = view.reveal(index);
      elem.mark_paint_dirty();
      return;
    }
  };

  switch (event.type) {
    case EventType::KeyDown: {
      drag_.cancel();
      if (!elem.has_state("focus")) return false;
      using Key = KeyCode;
      switch (event.key) {
        case Key::Enter:
        case Key::KeypadEnter:
        case Key::Space:
          if (event.repeat) return true;
          if (open_) choose(hover_index_);
          else {
            open();
            highlight(std::max(0, selected_index_), 1);
            elem.mark_paint_dirty();
          }
          return true;
        case Key::Up:
        case Key::Down: {
          const int step = event.key == Key::Up ? -1 : 1;
          const int edge = step > 0 ? 0 : static_cast<int>(options_.size()) - 1;
          if (!open_) {
            open();
            elem.mark_paint_dirty();
          }
          highlight(hover_index_ < 0 ? edge : hover_index_ + step, step);
          return true;
        }
        case Key::Escape:
          if (!open_) return false;
          close();
          elem.mark_paint_dirty();
          return true;
        default:
          return false;
      }
    }

    case EventType::FocusOut:
      if (open_) {
        close();
        elem.mark_paint_dirty();
      }
      return false;

    case EventType::MouseDown: {
      drag_.cancel();
      if (detail::combo_trigger_hit(elem, event)) {
        toggle();
        if (open_ && !host_element()) scroll_offset_ = view.reveal(selected_index_);
        return true;
      }
      if (!open_) return false;
      const int index = view.hit(event);
      if (index >= 0 && view.max_scroll > 0) {
        drag_.begin(index, event.y, view.scroll);
        return true;
      }
      if (index >= 0) choose(index);
      else close();
      return index >= 0;
    }
    case EventType::MouseUp: {
      if (!drag_.active()) return false;
      const int index = view.hit(event);
      const bool tap = drag_.release(index, event.y, view.max_scroll, scroll_offset_);
      if (tap) choose(index);
      elem.mark_paint_dirty();
      return true;
    }
    case EventType::MouseMove: {
      if (!open_) return false;
      const int index = view.hit(event);
      if (drag_.move(event.y, view.max_scroll, scroll_offset_)) {
        hover_index_ = -1;
        elem.mark_paint_dirty();
        return true;
      }
      const int next = index >= 0 && index < static_cast<int>(options_.size()) &&
                       !options_[index].disabled ? index : -1;
      if (hover_index_ != next) {
        hover_index_ = next;
        elem.mark_paint_dirty();
      }
      return index >= 0;
    }
    case EventType::MouseWheel:
      if (!open_) return false;
      drag_.cancel();
      scroll_offset_ = view.wheel(event);
      hover_index_ = -1;
      elem.mark_paint_dirty();
      return true;
    default:
      return false;
  }
}

} // namespace gUIkits
