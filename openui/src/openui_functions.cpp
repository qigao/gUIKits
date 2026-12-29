#include "openui_native.h"

#include <json_parser.h>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace openui {
namespace {
using Value = gUIkits::JsonValue;
using Type = OpenUIType;

const char* type_name(Type type) {
  switch (type) {
    case Type::Any: return "any";
    case Type::Number: return "number";
    case Type::String: return "string";
    case Type::Boolean: return "boolean";
    case Type::Array: return "array";
    case Type::Object: return "object";
  }
  return nullptr;
}

bool matches(Type type, const Value& value) {
  switch (type) {
    case Type::Any: return true;
    case Type::Number: return value.is_number() && std::isfinite(value.get<double>());
    case Type::String: return value.is_string();
    case Type::Boolean: return value.is_boolean();
    case Type::Array: return value.is_array();
    case Type::Object: return value.is_object();
  }
  return false;
}

bool valid_text(std::string_view text) {
  return text.find('\0') == text.npos && vstr_utf8_valid(vstr_from_buf(text.data(), text.size()));
}

// Bound the host DOM before recursively serializing it. Check the encoded
// size again since quoting and number formatting can expand the result.
bool bounded(const Value& value, size_t& remaining, size_t depth = 0) {
  if (depth > 24 || !remaining) return false;
  --remaining;
  auto take = [&](const std::string& text) {
    if (text.size() > remaining || !valid_text(text)) return false;
    remaining -= text.size();
    return true;
  };
  if (value.is_number()) return std::isfinite(value.get<double>());
  if (value.is_string()) return take(value.get_ref<const std::string&>());
  if (value.is_array()) {
    for (const auto& child : value.as_array())
      if (!bounded(child, remaining, depth + 1)) return false;
  } else if (value.is_object()) {
    for (const auto& [key, child] : value.as_object())
      if (!take(key) || !bounded(child, remaining, depth + 1)) return false;
  }
  return true;
}

bool required(const OpenUIParameter& p) { return !p.optional && !p.default_value; }

bool matches(const OpenUIParameter& p, const Value& value) {
  if (!matches(p.type, value)) return false;
  return p.choices.empty() || std::find(p.choices.begin(), p.choices.end(),
      value.get_ref<const std::string&>()) != p.choices.end();
}

bool valid_key(std::string_view key) {
  return detail::openui_identifier(key) && key != "constructor" && key != "prototype";
}

bool valid_signature(const std::string& description, const std::vector<OpenUIParameter>& params) {
  if (description.size() > 256 || !valid_text(description) ||
      description.find_first_of("\r\n") != std::string::npos || params.size() > 16) return false;
  std::set<std::string> keys;
  size_t budget = 2048;
  for (const auto& p : params) {
    if (!valid_key(p.name) || !keys.insert(p.name).second || !type_name(p.type)) return false;
    if (!p.choices.empty()) {
      if (p.type != Type::String || p.choices.size() > 64) return false;
      std::set<std::string> distinct;
      for (const auto& choice : p.choices) {
        if (choice.size() > budget || !valid_text(choice) || !distinct.insert(choice).second) return false;
        const auto size = Value(choice).dump().size();
        if (size > budget) return false;
        budget -= size;
      }
    }
    if (p.default_value) {
      size_t remaining = budget;
      if (!matches(p, *p.default_value) || !bounded(*p.default_value, remaining)) return false;
      const auto size = p.default_value->dump().size();
      if (size > budget) return false;
      budget -= size;
    }
  }
  return true;
}

Value type_schema(Type type) {
  auto schema = Value::object();
  if (type != Type::Any) schema["type"] = type_name(type);
  if (type == Type::Array) schema["items"] = Value::object();
  if (type == Type::Object) {
    schema["propertyNames"]["type"] = "string";
    schema["additionalProperties"] = Value::object();
  }
  return schema;
}

// Positional calls depend on the declaration order of properties. Only
// serialize the individual field schemas with the sorted JSON DOM.
std::string signature_schema(const std::string& name, const std::string& description,
                             const std::vector<OpenUIParameter>& params, Type returns = Type::Any) {
  auto schema = Value(name).dump() + R"(:{"description":)" + Value(description).dump() +
                R"(,"params":{"type":"object","properties":{)";
  Value::Array mandatory;
  for (const auto& p : params) {
    if (&p != &params.front()) schema += ',';
    auto field = type_schema(p.type);
    if (p.default_value) field["default"] = *p.default_value;
    if (!p.choices.empty()) field["enum"] = p.choices;
    schema += Value(p.name).dump() + ":" + field.dump();
    // Like the reference library, describe the object after defaults.
    if (required(p) || p.default_value) mandatory.emplace_back(p.name);
  }
  schema += R"(},"additionalProperties":false)";
  if (!mandatory.empty()) schema += R"(,"required":)" + Value(std::move(mandatory)).dump();
  schema += "}";
  if (returns != Type::Any) schema += R"(,"returns":)" + type_schema(returns).dump();
  return schema + "}";
}

std::string signature_prompt(const std::string& name, const std::vector<OpenUIParameter>& params) {
  auto prompt = "\n@" + name + "(";
  for (const auto& p : params) {
    if (&p != &params.front()) prompt += ", ";
    prompt += p.name + (required(p) ? ": " : "?: ") + type_name(p.type);
    if (!p.choices.empty()) prompt += " in " + Value(p.choices).dump();
    if (p.default_value) prompt += " = " + p.default_value->dump();
  }
  return prompt + ")";
}

void report(AgentSnapshot& model, const std::string& name, const char* code, std::string_view field = {}) {
  detail::report_openui(model, {code, "@" + name, field.empty() ? "" : "/" + std::string(field)});
}

std::optional<Value::Object> bind_params(const std::string& name,
    const std::vector<OpenUIParameter>& params, const std::vector<detail::OpenUIArgument>& args,
    AgentSnapshot& model, bool action) {
  Value::Object named;
  for (size_t i = 0; i < params.size(); ++i) {
    const auto& p = params[i];
    if (i < args.size() && args[i].json != "null") {
      auto arg = Value::parse(args[i].json);
      if (matches(p, arg)) {
        named.emplace(p.name, std::move(arg));
        continue;
      }
      report(model, name, args[i].literal ? "type-mismatch" : "runtime-error", p.name);
      if (action || required(p)) return {};
    } else if (required(p)) {
      // A reference to a query or field may have no value yet.
      if (i >= args.size()) report(model, name, "missing-required", p.name);
      else if (args[i].literal) report(model, name, "null-required", p.name);
      return {};
    }
    if (p.default_value) named.emplace(p.name, *p.default_value);
  }
  return named;
}

std::optional<std::string> encode_event(const OpenUIEffect& effect, Value form, std::string_view name) {
  if (effect.request || effect.event_type.empty()) return {};
  auto event = Value::object();
  event["type"] = effect.event_type;
  event["params"] = effect.params;
  event["humanFriendlyMessage"] = effect.message;
  if (!name.empty()) {
    event["formName"] = name;
    if (!form.empty() || effect.state_variables.empty())
      event["formState"][std::string(name)] = std::move(form);
  } else event["formState"] = std::move(form);
  for (const auto& [key, data] : effect.state_variables) event["formState"][key] = data;
  size_t remaining = 64 * 1024;
  if (!bounded(event, remaining)) return {};
  auto encoded = event.dump();
  if (encoded.size() > 64 * 1024) return {};
  return encoded;
}
} // namespace

void detail::report_openui(AgentSnapshot& model, OpenUIDiagnostic issue) {
  if (model.diagnostics.size() >= 32) return;
  if (issue.message.empty()) {
    issue.message = issue.code;
    if (!issue.component.empty() && issue.code != "no-root") issue.message += ": " + issue.component + issue.path;
  }
  model.diagnostics.push_back(issue.message);
  model.openui_diagnostics.push_back(std::move(issue));
}

bool AgentStreamSession::can_configure_openui() const {
  return (protocol_ == AgentProtocol::OpenUI || protocol_ == AgentProtocol::OpenUIMessage) &&
         !evaluating_ && !closed_ && !visible_ && source_.empty();
}

bool AgentStreamSession::set_openui_library(OpenUILibrary library) {
  if ((protocol_ != AgentProtocol::OpenUIMarkdown && !can_configure_openui()) ||
      closed_ || visible_ || !source_.empty() || !components_.empty() || !functions_.empty() || !actions_.empty() ||
      (library != OpenUILibrary::Native && library != OpenUILibrary::ReactUI)) return false;
  library_ = library;
  return true;
}

bool AgentStreamSession::register_openui_native_component(std::string_view component, std::string_view alias) {
  if (library_ != OpenUILibrary::ReactUI || closed_ || visible_ || evaluating_ || !source_.empty() ||
      components_.size() >= 32) return false;
  const auto* spec = detail::native_signature(component);
  const auto name = alias.empty() ? component : alias;
  if (!spec || name == "ActionExpression" || name == "TableHeader" || name == "TableRow" ||
      !available_openui_name(name)) return false;
  if (protocol_ == AgentProtocol::OpenUIMarkdown && spec->raw && spec->native != "chart") return false;
  return components_.emplace(std::string(name), spec).second;
}

bool AgentStreamSession::available_openui_name(std::string_view name) const {
  auto exists = [&](const auto& item) { return item.name == name; };
  return detail::openui_function_name(name, library_) && valid_key(name) && !components_.count(name) &&
         name != "continue_conversation" && name != "open_url" && name != "custom_action" &&
         std::none_of(functions_.begin(), functions_.end(), exists) &&
         std::none_of(actions_.begin(), actions_.end(), exists);
}

bool AgentStreamSession::register_openui_function(OpenUIFunction fn) {
  if (!can_configure_openui() || functions_.size() >= 32 || !fn.invoke || !type_name(fn.returns) ||
      !available_openui_name(fn.name) || !valid_signature(fn.description, fn.params)) return false;
  functions_.push_back(std::move(fn));
  return true;
}

bool AgentStreamSession::register_openui_action(OpenUIActionDefinition action) {
  if (!can_configure_openui() || actions_.size() >= 32 || !available_openui_name(action.name) ||
      !valid_signature(action.description, action.params)) return false;
  actions_.push_back(std::move(action));
  return true;
}

bool AgentStreamSession::enable_openui_url_events(bool enable) {
  if (!can_configure_openui()) return false;
  url_events_ = enable;
  return true;
}

std::string AgentStreamSession::openui_library_schema() const {
  auto schema = detail::library_schema(library_, components_, protocol_ == AgentProtocol::OpenUIMarkdown);
  schema.pop_back();
  if (!functions_.empty()) {
    schema += R"(,"functions":{)";
    for (const auto& fn : functions_) {
      if (&fn != &functions_.front()) schema += ',';
      schema += signature_schema(fn.name, fn.description, fn.params, fn.returns);
    }
    schema += "}";
  }
  if (!actions_.empty()) {
    schema += R"(,"actions":{)";
    for (const auto& action : actions_) {
      if (&action != &actions_.front()) schema += ',';
      schema += signature_schema(action.name, action.description, action.params);
    }
    schema += "}";
  }
  return schema + "}";
}

std::string AgentStreamSession::openui_system_prompt(bool edit) const {
  auto prompt = detail::program_prompt(edit, url_events_, library_, components_, protocol_);
  for (const auto& fn : functions_)
    prompt += signature_prompt(fn.name, fn.params) + " -> " + type_name(fn.returns) + "  " + fn.description;
  if (!actions_.empty()) prompt += "\nAdditional button actions for host review only";
  for (const auto& action : actions_)
    prompt += signature_prompt(action.name, action.params) + "  " + action.description;
  return prompt;
}

std::string detail::invoke_openui_function(const OpenUIFunction& fn,
                                           const std::vector<OpenUIArgument>& args,
                                           AgentSnapshot& model) {
  try {
    auto named = bind_params(fn.name, fn.params, args, model, false);
    if (!named) return "null";
    auto result = fn.invoke(*named);
    size_t remaining = 64 * 1024;
    if (matches(fn.returns, result) && bounded(result, remaining)) {
      auto encoded = result.dump();
      if (encoded.size() <= 64 * 1024) return encoded;
    }
    report(model, fn.name, "runtime-error", "returns");
  } catch (...) {
    // Host exception messages can contain private data.
    report(model, fn.name, "runtime-error");
  }
  return "null";
}

std::optional<Value::Object> detail::bind_openui_action(const OpenUIActionDefinition& action,
    const std::vector<OpenUIArgument>& args, AgentSnapshot& model) {
  // Bound the combined input before materializing the same large array
  // multiple times as a DOM. The final event is checked again after defaults.
  size_t remaining = 64 * 1024;
  for (const auto& arg : args) {
    if (arg.json.size() > remaining) throw std::invalid_argument("Action arguments exceed 64 KiB");
    remaining -= arg.json.size();
  }
  return bind_params(action.name, action.params, args, model, true);
}

bool detail::valid_openui_event(const OpenUIEffect& effect) {
  return encode_event(effect, Value::object(), effect.form_name).has_value();
}

std::optional<std::string> AgentStreamSession::openui_event_json(const AgentSnapshot& basis,
    const std::vector<std::string>& fields, std::string_view form_name) const {
  if (evaluating_ || visible_.get() != &basis || !basis.pending_effect || fields.size() > 16 ||
      (!form_name.empty() && (fields.empty() || !valid_key(form_name)))) return {};
  const bool scoped = library_ == OpenUILibrary::ReactUI;
  if (scoped) {
    const auto& origin = basis.pending_effect->form_name;
    if (!form_name.empty() && form_name != origin) return {};
    form_name = origin;
  }
  auto form = Value::object();
  for (const auto& id : fields) {
    const auto* field = basis.find(id);
    if (!field || field->binding.empty()) return {};
    if (scoped && (!field->openui_info || field->openui_info->form != form_name ||
                   !field->openui_info->validation_error.empty())) return {};
    const auto& key = scoped ? field->openui_info->field : id;
    if (!valid_key(key) || form.contains(key)) return {};
    auto entry = Value::object();
    switch (field->kind) {
      case AgentKind::FieldGroup:
        if (!scoped || !field->openui_info->group) return {};
        entry["componentType"] = field->openui_info->component;
        entry["value"] = field->openui_info->group->value;
        break;
      case AgentKind::Checkbox:
        entry["componentType"] = scoped ? field->openui_info->component : "Checkbox";
        entry["value"] = field->checked;
        break;
      case AgentKind::Input:
      case AgentKind::TextArea:
      case AgentKind::Select:
        entry["componentType"] = scoped ? field->openui_info->component :
            (field->kind == AgentKind::Input ? "Input" : "Select");
        entry["value"] = field->initial_value;
        break;
      default: return {};
    }
    form[key] = std::move(entry);
  }
  return encode_event(*basis.pending_effect, std::move(form), form_name);
}
} // namespace openui
