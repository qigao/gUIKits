#include "openui_group_view.h"
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/event.h>

#include <algorithm>
#include <numeric>

namespace openui::detail {
namespace {
using namespace gUIkits;
using Type = OpenUIGroup::Kind;
using Value = JsonValue;

class AgentRadio : public RadioWidget {
public:
  explicit AgentRadio(Box& box) : box_(box) {}

  bool handle_event(const Event& event, Element& elem) override {
    if (is_disabled() || elem.has_state("disabled") || !elem.is_effectively_visible()) return false;
    auto* parent = elem.parent_elem();
    if (parent && ((event.type == EventType::MouseDown && event.button == MouseButton::Left) ||
        (event.type == EventType::KeyDown && (event.key == KeyCode::Space || event.key == KeyCode::Enter ||
                                             event.key == KeyCode::KeypadEnter)))) {
      if (event.repeat) return true;
      // A Chip or OptionCard can be cleared by activating it again.
      // A RadioItem always keeps its checked state on repeat activation.
      if (is_checked() && elem.has_class("agent-choice")) reset_checked(false);
      else set_checked(true);
      parent->for_each_child([&](Element* sibling) { sibling->tab_index = sibling == &elem ? 0 : -1; });
      return true;
    }
    constexpr auto locks = static_cast<int>(KeyMod::CapsLock) | static_cast<int>(KeyMod::NumLock);
    if (!parent || event.type != EventType::KeyDown || (event.mods & ~locks) != 0)
      return RadioWidget::handle_event(event, elem);
    const auto key = event.key;
    const bool forward = key == KeyCode::Right || key == KeyCode::Down || key == KeyCode::Home;
    const bool backward = key == KeyCode::Left || key == KeyCode::Up || key == KeyCode::End;
    if (!forward && !backward) return RadioWidget::handle_event(event, elem);
    const size_t count = parent->child_count();
    size_t index = 0;
    while (index < count && parent->child_at(index) != &elem) ++index;
    if (index == count) return false;
    if (key == KeyCode::Home) index = count - 1;
    if (key == KeyCode::End) index = 0;
    for (size_t n = 0; n < count; ++n) {
      index = (index + (forward ? 1 : count - 1)) % count;
      auto* target = parent->child_at(index);
      auto* radio = target->widget_as<AgentRadio>();
      if (!radio || radio->is_disabled() || !target->is_effectively_visible() || !target->focusable) continue;
      elem.tab_index = -1;
      target->tab_index = 0;
      radio->set_checked(true);
      box_.set_focus(target);
      return true;
    }
    return false;
  }

private:
  Box& box_;
};

class OrderedCheck : public CheckboxWidget {
public:
  // Several toggles can arrive before the host projects the next frame.
  // Keep the order of activation independently of the visual item order.
  size_t order = 0;
  bool handle_event(const Event& event, Element& elem) override {
    if (!elem.is_effectively_visible()) return false;
    const bool before = is_checked();
    const bool handled = CheckboxWidget::handle_event(event, elem);
    if (!before && is_checked() && elem.parent_elem()) {
      size_t last = 0;
      elem.parent_elem()->for_each_child([&](const Element* other) {
        if (const auto* item = other->widget_as<OrderedCheck>()) last = std::max(last, item->order);
      });
      order = last + 1;
    }
    return handled;
  }
};

// Both types use the toolkit's checked state, semantics and indicator parts.
// Add the card subtitle and spacing without nesting a second focus target.
template<class Base>
class ChoiceTile final : public Base {
public:
  using Base::Base;
  void init() { subtitle_ = this->create_part("label","subtitle"); }
  bool paints_host_box() const override { return false; }

  bool measure_intrinsic_size(const Element& elem, float width, float height,
                              float& out_width, float& out_height) const override {
    Base::measure_intrinsic_size(elem,width,height,out_width,out_height);
    out_width += 28;
    return true;
  }

  void sync_host_semantics_for_layout(Element& elem) override {
    Base::sync_host_semantics_for_layout(elem);
    if (!subtitle_) return;
    const bool rtl = elem.computed_style().direction == Direction::Rtl;
    for (auto* name : {"circle", "dot", "box", "indicator"}) {
      if (auto* mark = this->part(name)) mark->set_x(mark->x() + (rtl ? -12.f : 12.f));
    }
    auto* label = this->part("label");
    const auto* description = elem.attribute("aria-description");
    const float width = std::max(0.f, elem.width() - 52.f);
    const float x = rtl ? 12.f : 40.f;
    const float y = description ? (elem.height() - 42.f) * .5f : 0.f;
    label->set_layout_bounds(x, y, width, description ? 22.f : elem.height());
    subtitle_->set_visible(description != nullptr);
    subtitle_->set_text(description ? *description : "");
    if (description) subtitle_->set_layout_bounds(x, y + 22.f, width, 20.f);
  }

private:
  Element* subtitle_ = nullptr;
};

Element* make_item(Box& box, Type kind) {
  Element* item;
  if (kind == Type::Multiple) {
    item = box.create_widget<ChoiceTile<OrderedCheck>>("checkbox","");
    item->widget_as<ChoiceTile<OrderedCheck>>()->init();
  } else if (kind == Type::Single) {
    item = box.create_widget<ChoiceTile<AgentRadio>>("radio","",box);
    item->widget_as<ChoiceTile<AgentRadio>>()->init();
  } else {
    item = box.create_widget<AgentRadio>("radio","",box);
  }
  item->add_class("agent-check");
  if (kind != Type::Multiple) item->add_class("agent-radio");
  if (kind != Type::Radios) item->add_class("agent-choice");
  return item;
}

size_t order_of(const Value& values, const std::string& key) {
  size_t pos = 0;
  for (const auto& value : values.as_array()) {
    ++pos;
    if (value == key) return pos;
  }
  return 0;
}
} // namespace

void display_choices(UiKeyedRepeater& cells, Element& host, const AgentControl& control, bool enabled) {
  const auto& info = *control.openui_info;
  const auto& group = *info.group;
  const auto kind = group.kind;
  const bool chip = info.component == "Chips";
  if (kind != Type::Multiple) host.set_attribute("role", "radiogroup");
  if (kind != Type::Radios) host.set_attribute("data-choice", chip ? "chips" : "cards");
  if (kind != Type::Multiple && info.rules.count("required") && info.rules.at("required").get<bool>())
    host.set_attribute("aria-required", "true");
  // A group contributes only one Tab stop in single selection mode.
  size_t stop = group.items.size();
  if (kind != Type::Multiple) {
    for (size_t i = 0; i < group.items.size(); ++i) {
      const auto& item = group.items[i];
      if (!item.disabled && (stop == group.items.size() || group.value == item.key)) stop = i;
    }
  }
  std::vector<size_t> indices(group.items.size());
  std::iota(indices.begin(), indices.end(), size_t(0));
  cells.reconcile(indices, [kind](size_t i) {
    return std::to_string(static_cast<int>(kind)) + "-" + std::to_string(i);
  }, [kind](Box& box, size_t) { return make_item(box,kind); },
  [&](Element& elem, size_t i) {
    const auto& item = group.items[i];
    const bool active = enabled && !item.disabled;
    elem.widget->project_disabled(!active);
    elem.focusable = active;
    elem.tab_index = active && (kind == Type::Multiple || i == stop) ? 0 : -1;
    if (kind != Type::Radios) {
      elem.toggle_class("agent-chip",chip);
      elem.toggle_class("agent-option",!chip);
    }
    if (auto* radio = elem.widget_as<AgentRadio>()) {
      const auto caption = kind == Type::Radios && !item.description.empty() ?
          item.label + " · " + item.description : item.label;
      if (radio->label() != caption) radio->set_label(caption);
      if (radio->value() != item.key) radio->set_value(item.key);
      if (radio->group() != control.id) radio->set_group(control.id);
      radio->reset_checked(group.value == item.key);
    } else {
      auto* check = elem.widget_as<OrderedCheck>();
      if (check->label() != item.label) check->set_label(item.label);
      check->order = order_of(group.value,item.key);
      check->reset_checked(check->order != 0);
    }
    elem.set_attribute("aria-label",item.label);
    if (item.description.empty()) elem.remove_attribute("aria-description");
    else elem.set_attribute("aria-description",item.description);
    elem.set_attribute("title",item.description.empty() ? item.label : item.label + " · " + item.description);
  });
}

std::optional<OpenUIField> choice_edit(const Element& host, const AgentControl& field) {
  const auto& group = *field.openui_info->group;
  if (!host.is_effectively_visible() || host.child_count() != group.items.size()) return {};
  if (group.kind != Type::Multiple) {
    bool cleared = false;
    for (size_t i = 0; i < group.items.size(); ++i) {
      const auto& item = group.items[i];
      const auto* elem = host.child_at(i);
      const auto* radio = elem->widget_as<AgentRadio>();
      if (item.disabled || radio->is_disabled() || !elem->is_effectively_visible()) continue;
      if (radio->is_checked() && group.value != item.key) {
        if (group.kind == Type::Radios) return OpenUIField{field.id, item.key};
        return OpenUIField{field.id, Value(item.key)};
      }
      if (group.value == item.key && !radio->is_checked()) cleared = true;
    }
    if (cleared && group.kind == Type::Single) return OpenUIField{field.id, Value("")};
    return {};
  }
  std::vector<std::pair<size_t,size_t>> order;
  for (size_t i = 0; i < group.items.size(); ++i) {
    const auto& item = group.items[i];
    auto* elem = host.child_at(i);
    auto* check = elem->widget_as<OrderedCheck>();
    if (item.disabled || check->is_disabled() || !elem->is_effectively_visible()) {
      const auto old = order_of(group.value,item.key);
      if (old) order.emplace_back(old,i);
    } else if (check->is_checked()) {
      order.emplace_back(check->order ? check->order : size_t(-1),i);
    }
  }
  std::sort(order.begin(),order.end());
  auto value = Value::array();
  for (const auto& entry : order) value.push_back(group.items[entry.second].key);
  if (value == group.value) return {};
  return OpenUIField{field.id, std::move(value)};
}

} // namespace openui::detail
