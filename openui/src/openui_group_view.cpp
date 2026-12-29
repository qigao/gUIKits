#include "openui_group_view.h"
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/core/box.h>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace openui::detail {
namespace {
using namespace gUIkits;
using Type = OpenUIGroup::Kind;

bool choices(Type kind) {
  return kind == Type::Single || kind == Type::Multiple || kind == Type::Radios;
}

Element* editor(Box& box, Type kind) {
  if (kind == Type::Slider) {
    auto* control = box.create_widget<SliderWidget>("slider", "");
    control->add_class("agent-slider");
    return control;
  }
  auto* control = kind == Type::Switches ? box.create_widget<SwitchWidget>("switch","") :
                                         box.create_widget<CheckboxWidget>("checkbox","");
  control->add_class("agent-check");
  return control;
}
} // namespace

void display_group(UiKeyedRepeater& cells, Element& host, const AgentControl& control, bool enabled, const AgentControl* old) {
  const auto& group = *control.openui_info->group;
  host.set_attribute("role", "group");
  host.remove_attribute("data-choice");
  host.remove_attribute("aria-required");
  if (date_or_table(group)) return display_editor(cells, host, control, enabled, old);
  host.remove_attribute("data-columns");
  const auto kind = group.kind;
  if (choices(kind)) return display_choices(cells, host, control, enabled);
  std::vector<size_t> indices(group.items.size());
  std::iota(indices.begin(), indices.end(), size_t(0));
  cells.reconcile(indices, [kind](size_t i) {
    return std::to_string(static_cast<int>(kind)) + "-" + std::to_string(i);
  }, [kind](Box& box, size_t) { return editor(box, kind); },
  [&](Element& elem, size_t i) {
    const auto& item = group.items.at(i);
    const bool disabled = !enabled || item.disabled;
    if (auto* slider = elem.widget_as<SliderWidget>()) {
      slider->set_min(static_cast<float>(group.min));
      slider->set_max(static_cast<float>(group.max));
      slider->set_step(static_cast<float>(group.step));
      slider->reset_value(static_cast<float>(group.value[i].get<double>()));
    } else if (auto* toggle = elem.widget_as<SwitchWidget>()) {
      toggle->set_label(item.label);
      toggle->reset_checked(group.value.at(item.key).get<bool>());
    } else {
      auto* check = elem.widget_as<CheckboxWidget>();
      check->set_label(item.label);
      check->reset_checked(group.value.at(item.key).get<bool>());
    }
    elem.set_attribute("aria-label", item.label);
    if (!item.description.empty()) {
      elem.set_attribute("aria-description", item.description);
      elem.set_attribute("title", item.description);
    } else {
      elem.remove_attribute("aria-description");
      elem.remove_attribute("title");
    }
    elem.widget->project_disabled(disabled);
    elem.focusable = !disabled;
  });
}

void reset_group(UiKeyedRepeater& cells, Element& host) {
  host.remove_attribute("data-choice");
  host.set_attribute("role", "group");
  host.remove_attribute("aria-required");
  host.remove_attribute("data-columns");
  host.for_each_child([](Element* element) {
    if (element->widget) element->widget->project_disabled(true);
    if (auto* s = element->widget_as<SelectWidget>()) {
      s->set_change_callback({});
      s->set_items({});
      s->reset_selection(-1);
    } else if (auto* radio = element->widget_as<RadioWidget>()) {
      radio->set_change_callback({});
      radio->reset_checked(false);
      element->tab_index = -1;
    } else if (auto* toggle = element->widget_as<SwitchWidget>()) toggle->set_change_callback({});
    else if (auto* slider = element->widget_as<SliderWidget>()) slider->set_change_callback({});
    else if (auto* box = element->widget_as<CheckboxWidget>()) box->set_change_callback({});
    else reset_editor(*element);
  });
  cells.clear();
}

std::optional<OpenUIField> group_edit(const Element& host, const AgentControl& field) {
  const auto& group = *field.openui_info->group;
  if (date_or_table(group)) return editor_edit(host, field);
  const auto kind = group.kind;
  if (choices(kind)) return choice_edit(host,field);
  bool changed = false;
  auto value = group.value;
  for (size_t i = 0; i < group.items.size(); ++i) {
    const auto& item = group.items[i];
    auto* element = host.child_at(i);
    if (kind == Type::Slider) {
      auto* slider = element->widget_as<SliderWidget>();
      if (slider->is_disabled()) continue;
      double n = slider->value();
      if (group.step > 0) n = group.min + std::round((n - group.min) / group.step) * group.step;
      n = std::clamp(n, group.min, group.max);
      if (static_cast<float>(n) == static_cast<float>(group.value[i].get<double>())) continue;
      changed = true;
      value[i] = n;
    } else {
      const bool before = group.value.at(item.key).get<bool>();
      bool checked = before;
      if (!item.disabled && !element->has_state("disabled") && element->is_effectively_visible()) {
        checked = kind == Type::Switches ? element->widget_as<SwitchWidget>()->is_checked() :
                                           element->widget_as<CheckboxWidget>()->is_checked();
      }
      changed |= checked != before;
      value[item.key] = checked;
    }
  }
  if (!changed) return {};
  if (kind == Type::Slider && value.size() == 2 && value[0].get<double>() > value[1].get<double>())
    std::swap(value[0], value[1]);
  return OpenUIField{field.id, std::move(value)};
}
} // namespace openui::detail
