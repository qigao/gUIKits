#include "openui_react.h"
#include <core/vstr.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;
using Group = OpenUIGroup;
using Type = Group::Kind;

void check(bool ok, const char* message) {
  if (!ok) throw std::invalid_argument(message);
}

bool key_known(const Group& group, const Value& v) {
  return v.is_string() && std::any_of(group.items.begin(), group.items.end(),
      [&](const auto& item) { return v == item.key; });
}

bool selected(const Value& value, const std::string& key) {
  if (value.is_string()) return value == key;
  return value.is_array() && std::any_of(value.as_array().begin(), value.as_array().end(),
      [&](const auto& v) { return v == key; });
}

bool valid_slider(const Group& group, const Value& values) {
  if (!values.is_array() || values.empty() || values.size() > 2) return false;
  double lower = group.min;
  for (const auto& n : values.as_array()) {
    if (!n.is_number()) return false;
    const auto x = n.get<double>();
    if (!std::isfinite(x) || x < lower || x > group.max) return false;
    if (group.step > 0) {
      const double k = (x - group.min) / group.step;
      if (std::abs(k - std::round(k)) > 1e-6) return false;
    }
    lower = x;
  }
  return true;
}

void slider(Group& group, const Value& props, Value initial) {
  group.kind = Type::Slider;
  group.min = props.at("min").get<double>();
  group.max = props.at("max").get<double>();
  group.step = props.value("step", props.at("variant") == "discrete" ? 1. : 0.);
  check(group.min < group.max && std::abs(group.min) <= 1e9 && std::abs(group.max) <= 1e9 &&
        static_cast<float>(group.min) < static_cast<float>(group.max), "Invalid slider bounds");
  if (props.contains("step") || group.step != 0) {
    check(group.step > 0, "Expected positive step");
    const double count = (group.max - group.min) / group.step;
    check(count >= 1 && count <= 100000 && std::abs(count - std::round(count)) < 1e-6,
          "Step must divide slider range");
  }
  if (initial.is_null()) initial = Value::array({group.min});
  check(valid_slider(group, initial), "Expected one value or ordered slider range");
  group.value = std::move(initial);
  for (size_t i = 0; i < group.value.size(); ++i) {
    const auto prefix = group.value.size() == 1 ? "" : i == 0 ? "Lower " : "Upper ";
    group.items.push_back({std::to_string(i), prefix + props.value("label", props.value("name",""))});
  }
}

void radios(Group& group, const Value& props, Value initial) {
  group.kind = Type::Radios;
  const auto& items = props.at("items").as_array();
  check(!items.empty() && items.size() <= 32, "Expected 1 to 32 radio options");
  std::set<std::string> keys;
  auto valid = [](const std::string& s, size_t limit) {
    const auto bytes = vstr_from_buf(s.data(), s.size());
    return s.find('\0') == s.npos && vstr_utf8_valid(bytes) && vstr_utf8_len(bytes) <= limit;
  };
  for (const auto& item : items) {
    auto key = item.value("value", "");
    auto label = item.value("label", "");
    auto desc = item.value("description", "");
    check(!key.empty() && valid(key, 128) && keys.insert(key).second, "Invalid or duplicate radio value");
    check(!label.empty() && valid(label, 1024) && valid(desc, 1024), "Invalid radio caption");
    group.items.push_back({std::move(key), std::move(label), std::move(desc)});
  }
  group.value = initial.is_null() ? Value("") : std::move(initial);
  check(valid_group_edit(group, group.value), "Invalid radio selection");
}

void choices(Group& group, const Value& props, Value initial, const std::string& component) {
  const bool flags = component == "CheckBoxGroup" || component == "SwitchGroup";
  group.kind = flags ? (component == "SwitchGroup" ? Type::Switches : Type::Checks)
                     : (props.at("type") == "single" ? Type::Single : Type::Multiple);
  const auto& items = props.at("items").as_array();
  check(items.size() <= 16, "Too many group items");
  if (flags) {
    if (initial.is_null()) initial = Value::object();
    check(initial.is_object(), "Expected an object of flags");
  }
  std::set<std::string> keys;
  for (const auto& item : items) {
    auto key = item.value(flags ? "name" : "value", "");
    check(!key.empty() && key.size() <= 128 && key.find('\0') == key.npos && keys.insert(key).second,
          "Invalid or duplicate selection key");
    if (flags) {
      check(openui_identifier(key) && key != "constructor" && key != "prototype", "Invalid checkbox name");
      if (!initial.contains(key)) initial[key] = item.value("defaultChecked", false);
    }
    auto label = item.value(component == "OptionCards" ? "title" : "label", key);
    auto desc = item.value(component == "OptionCards" ? "subtitle" : "description", "");
    check(label.size() <= 512 && desc.size() <= 1024 && label.find('\0') == label.npos && desc.find('\0') == desc.npos,
          "Invalid option caption");
    group.items.push_back({std::move(key), std::move(label), std::move(desc), item.value("disabled", false)});
  }
  if (group.kind == Type::Single) {
    if (initial.is_array()) initial = initial.empty() ? Value("") : Value(initial[0]);
    if (initial.is_null()) initial = "";
  } else if (group.kind == Type::Multiple) {
    if (initial.is_string()) initial = initial == "" ? Value::array() : Value::array({initial});
    if (initial.is_null()) initial = Value::array();
  }
  group.value = std::move(initial);
  check(valid_group_edit(group, group.value), "Invalid selection");
}
} // namespace

bool group_component(std::string_view name) {
  return name == "RadioGroup" || name == "CheckBoxGroup" || name == "SwitchGroup" || name == "Chips" ||
         name == "OptionCards" || name == "Slider" || name == "DatePicker" || name == "EditableTable";
}

size_t group_binding(std::string_view name) {
  if (name == "RadioGroup") return 4;
  if (name == "Slider") return 8;
  if (name == "CheckBoxGroup" || name == "SwitchGroup" || name == "DatePicker") return 3;
  return std::string::npos;
}

bool valid_group_edit(const Group& group, const Value& next) {
  if (group.kind == Type::Date || group.kind == Type::DateRange || group.kind == Type::Table)
    return valid_date_or_table(group, next);
  if (group.kind == Type::Slider)
    return valid_slider(group, next) && next.size() == group.value.size();
  if (group.kind == Type::Checks || group.kind == Type::Switches) {
    if (!next.is_object() || next.size() != group.items.size()) return false;
    for (const auto& item : group.items)
      if (!next.contains(item.key) || !next.at(item.key).is_boolean()) return false;
    return true;
  }
  if (group.kind == Type::Single || group.kind == Type::Radios) {
    if (!(next == "") && !key_known(group, next)) return false;
  } else {
    if (!next.is_array() || next.size() > group.items.size()) return false;
    std::set<std::string> keys;
    for (const auto& v : next.as_array())
      if (!key_known(group, v) || !keys.insert(v.get<std::string>()).second) return false;
  }
  for (const auto& item : group.items) {
    if (!item.disabled) continue;
    // A disabled single default can be replaced or cleared. Restoring
    // either edit must never make the disabled option an activation target.
    if (group.kind == Type::Single && !(next == item.key)) continue;
    if (selected(next, item.key) != selected(group.value, item.key)) return false;
  }
  return true;
}

void make_group(OpenUIControlInfo& info, const Value& props, const std::optional<std::string>& local) {
  auto group = std::make_shared<Group>();
  Value value;
  if (props.contains("value")) value = props.at("value");
  else if (props.contains("defaultValue")) value = props.at("defaultValue");
  auto apply_local = [&] {
    if (!local) return;
    auto stored = Value::parse(*local);
    check(valid_group_edit(*group, stored), "Invalid stored selection");
    group->value = std::move(stored);
  };
  if (info.component == "DatePicker" || info.component == "EditableTable") {
    if (local) value = Value::parse(*local);
    make_date_or_table(*group, info, props, std::move(value));
  } else if (info.component == "RadioGroup") {
    radios(*group, props, std::move(value));
    apply_local();
    info.validation_error = react_validation_error(info, group->value.get<std::string>());
  } else if (info.component == "Slider") {
    slider(*group, props, std::move(value));
    apply_local();
    for (const auto& n : group->value.as_array()) {
      info.validation_error = react_validation_error(info, n.dump());
      if (!info.validation_error.empty()) break;
    }
  } else {
    choices(*group, props, std::move(value), info.component);
    apply_local();
    size_t count = 0;
    if (group->value.is_object()) {
      for (const auto& flag : group->value.as_object()) if (flag.second.get<bool>()) ++count;
    } else count = group->value.is_array() ? group->value.size() : size_t(!(group->value == ""));
    for (const auto& rule : info.rules)
      check(rule.first == "required" || rule.first == "minLength" || rule.first == "maxLength",
            "Unsupported choice rule");
    info.validation_error = react_validation_error(info, {}, count);
  }
  info.group = std::move(group);
}

} // namespace openui::detail
