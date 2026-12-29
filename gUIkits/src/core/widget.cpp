#include <gUIkits/core/widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <algorithm>

namespace gUIkits {

void Widget::position_absolute(Element& element, float left, float top) {
  auto& style = element.style_;
  style.position = Position::Absolute;
  style.left = left;
  style.top = top;
}

void Widget::set_fixed_width(Element& element, float width) {
  auto& style = element.style_;
  style.width_is_percent = false;
  style.width = width;
  style.width_size = {CssSizeKind::Length, width, {}};
}

void Widget::set_fixed_height(Element& element, float height) {
  auto& style = element.style_;
  style.height_is_percent = false;
  style.height = height;
  style.height_size = {CssSizeKind::Length, height, {}};
}

Element Widget::make_overlay_element(ComputedStyle style) {
  return Element(std::move(style));
}

void Widget::bind_host_element(Element* elem) {
  host_element_ = elem;
  build_semantic_tree();
  sync_host_semantics();
}

Element* Widget::host_element() {
  return host_element_;
}

const Element* Widget::host_element() const {
  return host_element_;
}

Element* Widget::create_part(const char* tag, const char* name) {
  if (!host_element_ || !host_element_->owner_box_ || !tag || !name || !*name) {
    return nullptr;
  }
  const Symbol key(name);
  if (const auto it = parts_.find(key); it != parts_.end()) {
    return it->second;
  }
  Element* elem = host_element_->owner_box_->create_widget_part(
      *host_element_, tag, name);
  parts_.emplace(key, elem);
  return elem;
}

Element* Widget::part(const char* name) {
  const auto it = parts_.find(Symbol(name));
  return it != parts_.end() ? it->second : nullptr;
}

const Element* Widget::part(const char* name) const {
  const auto it = parts_.find(Symbol(name));
  return it != parts_.end() ? it->second : nullptr;
}

void Widget::set_host_attribute(const char* name, const std::string& value) {
  if (!host_element_) {
    return;
  }
  host_element_->set_attribute(name, value);
}

void Widget::clear_host_attribute(const char* name) {
  if (!host_element_) {
    return;
  }
  host_element_->remove_attribute(name);
}

void Widget::set_host_presence_attribute(const char* name, bool enabled) {
  if (!host_element_) {
    return;
  }
  if (enabled) {
    host_element_->set_attribute(name);
  } else {
    host_element_->remove_attribute(name);
  }
}

void Widget::set_host_boolean_attribute(const char* name, bool enabled) {
  if (!host_element_) {
    return;
  }
  host_element_->set_attribute(name, enabled ? "true" : "false");
}

void Widget::set_host_state(const char* state, bool active) {
  if (!host_element_) {
    return;
  }
  host_element_->set_state(state, active);
}

void Widget::set_host_data_state(const char* active_value,
                                 const char* inactive_value, bool active) {
  set_host_attribute("data-state", active ? active_value : inactive_value);
}

Widget::ChangeObserverId Widget::add_change_observer(ChangeObserver observer) {
  if (!observer) {
    return 0;
  }
  const ChangeObserverId id = next_change_observer_id_++;
  change_observers_.emplace_back(id, std::move(observer));
  return id;
}

bool Widget::remove_change_observer(ChangeObserverId id) {
  auto it = std::find_if(
      change_observers_.begin(), change_observers_.end(),
      [id](const auto& entry) { return entry.first == id; });
  if (it == change_observers_.end()) {
    return false;
  }
  change_observers_.erase(it);
  return true;
}

void Widget::emit_host_change(const std::string& value) {
  if (!change_observers_.empty()) {
    const auto snapshot = change_observers_;
    for (const auto& [_, observer] : snapshot) {
      if (observer) {
        observer(value);
      }
    }
  }
  if (!host_element_ || !host_element_->owner_box_) {
    return;
  }
  host_element_->owner_box_->emit_semantic_event(*host_element_, Event::change(value));
}

void Widget::emit_host_submit(const std::string& value) {
  if (!host_element_ || !host_element_->owner_box_) {
    return;
  }
  host_element_->owner_box_->emit_semantic_event(*host_element_, Event::submit(value));
}

} // namespace gUIkits
