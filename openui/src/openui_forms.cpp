#include "openui_react.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;

bool valid_key(std::string_view key) {
  return openui_identifier(key) && key != "constructor" && key != "prototype";
}

// React counts UTF-16 code units. The input bytes have already been checked.
size_t text_length(std::string_view text) {
  size_t n = 0;
  for (char c : text) {
    const auto b = static_cast<unsigned char>(c);
    if ((b & 0xc0) != 0x80) n += b >= 0xf0 ? 2 : 1;
  }
  return n;
}

bool read_entry(LocalFields& out, const std::string& form, const std::string& key, const Value& obj) {
  if (!valid_key(key) || !obj.is_object() || out.size() >= 64 || obj.size() != 2 ||
      !obj.contains("value") || !obj.contains("componentType") ||
      !obj.at("componentType").is_string()) return false;
  auto type = obj.at("componentType").get<std::string>();
  if (obj.at("value").is_null() || (!group_component(type) && !obj.at("value").is_string())) return false;
  return out.emplace(":" + form + ":" + key, LocalField{std::move(type), obj.at("value").dump()}).second;
}

bool number(std::string_view text, double& result) {
  if (!text.empty() && text.front() == '+') {
    text.remove_prefix(1);
    if (!text.empty() && text.front() == '-') return false;
  }
  if (text.empty()) return false;
  const auto* last = text.data() + text.size();
  auto parsed = std::from_chars(text.data(), last, result);
  return parsed.ec == std::errc{} && parsed.ptr == last && std::isfinite(result);
}
} // namespace

std::string react_validation_error(const OpenUIControlInfo& info, const std::string& text,
                                   std::optional<size_t> selections) {
  const auto& rules = info.rules;
  for (const auto& [key, v] : rules) {
    if (key == "min" || key == "max" || key == "minLength" || key == "maxLength") {
      if (!v.is_number() || !std::isfinite(v.get<double>()))
        throw std::invalid_argument("Expected a numeric field rule");
      if ((key == "minLength" || key == "maxLength") &&
          (v.get<double>() < 0 || std::floor(v.get<double>()) != v.get<double>()))
        throw std::invalid_argument("Invalid field length rule");
    } else if ((key != "required" && key != "email" && key != "url" && key != "numeric") ||
               !v.is_boolean()) throw std::invalid_argument("Unsupported field rule");
  }
  auto flag = [&](const char* key) { return rules.count(key) && rules.at(key).get<bool>(); };
  auto outside = [&](double n, const char* lo, const char* hi) {
    return (rules.count(lo) && n < rules.at(lo).get<double>()) ||
           (rules.count(hi) && n > rules.at(hi).get<double>());
  };
  for (const auto& [lo, hi] : {std::pair{"min", "max"}, std::pair{"minLength", "maxLength"}})
    if (rules.count(lo) && rules.count(hi) && rules.at(lo).get<double>() > rules.at(hi).get<double>())
      throw std::invalid_argument("Reversed field limits");
  const auto length = selections ? *selections : text_length(text);
  if (length == 0) return flag("required") ? "Required" : "";
  if (outside(static_cast<double>(length), "minLength", "maxLength"))
    return selections ? "Check the number of selections" : "Check the text length";
  if (flag("numeric") || rules.count("min") || rules.count("max")) {
    double n = 0;
    if (!number(text, n)) return "Enter a number";
    if (outside(n, "min", "max")) return "Value outside the allowed range";
  }
  if (flag("email")) {
    auto at = text.find('@');
    if (at == 0 || at == text.npos || at != text.rfind('@') || text.find_first_of(" \r\n\t") != text.npos ||
        text.find('.', at + 2) == text.npos || text.back() == '.') return "Enter an email address";
  }
  if (flag("url")) {
    const size_t offset = text.rfind("https://", 0) == 0 ? 8 : text.rfind("http://", 0) == 0 ? 7 : 0;
    if (!offset || text.size() <= offset || text.find_first_of("/?#", offset) == offset ||
        text.find_first_of(" \r\n\t") != text.npos) return "Enter an HTTP or HTTPS URL";
  }
  return {};
}

bool react_form_ready(const AgentSnapshot& model, const AgentControl& button) {
  if (!button.openui_info || button.openui_info->form.empty()) return true;
  // Local edits (especially Reset) must remain usable while a field is invalid.
  if (std::all_of(button.actions.begin(), button.actions.end(), [](const OpenUIAction& step) {
        return step.kind == OpenUIAction::Kind::Set || step.kind == OpenUIAction::Kind::Reset;
      })) return true;
  for (const auto& item : model.controls)
    if (item->openui_info && item->openui_info->form == button.openui_info->form &&
        !item->openui_info->validation_error.empty()) return false;
  return true;
}

Value local_form_state(const LocalFields& fields) {
  auto out = Value::object();
  for (const auto& [key, field] : fields) {
    auto split = key.find(':', 1);
    auto& group = split == 1 ? out : out[key.substr(1, split - 1)];
    group[key.substr(split + 1)] = Value::Object{{"componentType", field.component}, {"value", Value::parse(field.json)}};
  }
  return out;
}

bool read_local_field(LocalFields& out, const std::string& key, const Value& entry) {
  if (!valid_key(key) || !entry.is_object() || entry.empty()) return false;
  if (entry.contains("componentType") && entry.at("componentType").is_string())
    return read_entry(out, "", key, entry);
  for (const auto& [field, value] : entry.as_object())
    if (!read_entry(out, key, field, value)) return false;
  return true;
}

// Discard local edits when the corresponding field leaves the tree or changes
// type. A restored archive must match the entire rendered form atomically.
bool sync_local_fields(LocalFields& fields, const AgentSnapshot& model, bool restoring) {
  for (auto it = fields.begin(); it != fields.end();) {
    auto match = std::find_if(model.controls.begin(), model.controls.end(), [&](const auto& item) {
      return item->binding == it->first && item->openui_info && item->openui_info->component == it->second.component;
    });
    if (match == model.controls.end()) {
      if (restoring) return false;
      it = fields.erase(it);
    } else ++it;
  }
  return true;
}
} // namespace openui::detail
