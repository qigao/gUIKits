#include "openui_native.h"
#include "openui_values.h"
#include "openui_react.h"
#include <markdown/renderer.h>
#include <stdexcept>

namespace openui {
namespace detail {
namespace {
using openui_values::quote;

void check(bool ok, const char* reason) {
  if (!ok) throw std::invalid_argument(reason);
}

// value() returns canonical JSON. Check its outer type without parsing every
// streamed chart again. The shared admission path still validates the node.
bool matches(std::string_view type, std::string_view json) {
  if (json.empty()) return false;
  const char c = json.front();
  if (type == "object") return c == '{';
  if (type == "array" || type == "children") return c == '[';
  if (type == "string") return c == '"';
  if (type == "number") return c == '-' || (c >= '0' && c <= '9');
  if (type == "boolean") return json == "true" || json == "false";
  return false;
}

// Parameter order is part of the OpenUI library contract. The prompt,
// reference parser schema and native decoder use exactly the same order.
const NativeSignature library[] = {
  {"Stack", "column", {{"children", "children"}}},
  {"Column", "column", {{"children", "children"}}},
  {"Row", "row", {{"children", "children"}}},
  {"Grid", "grid", {{"columns", "number"}, {"children", "children"}}},
  {"Card", "card", {{"title", "string", true}, {"children", "children"}}},
  {"TextContent", "label", {{"text", "string"}}},
  {"Label", "label", {{"text", "string"}}},
  {"Progress", "progress", {{"value", "number"}, {"label", "string", true}}},
  {"Badge", "badge", {{"text", "string"}, {"color", "string", true}}},
  {"Table", "table", {{"columns", "array"}, {"rows", "array"}}},
  {"List", "list", {{"items", "array"}}},
  {"Tree", "tree", {{"items", "array"}}},
  {"Chart", "chart", {{"option", "object"}}, true},
  {"Mermaid", "mermaid", {{"source", "string"}}},
  {"Graphviz", "dot", {{"source", "string"}}},
  {"Infographic", "infographic", {{"source", "string"}}},
  {"Input", "input", {{"label", "string"}, {"value", "string", false, true},
                       {"placeholder", "string", true}}, true},
  {"Select", "select", {{"label", "string"}, {"value", "string", false, true},
                         {"options", "array"}}, true},
  {"Checkbox", "checkbox", {{"label", "string"}, {"checked", "boolean", false, true}}, true},
  {"Button", "button", {{"text", "string"}, {"action", "action"}}, true}
};

std::string definition(const NativeSignature& spec, const std::string& refs) {
  std::string keys, required;
  for (const auto& p : spec.props) {
    if (!keys.empty()) keys += ",";
    const std::string_view type(p.type);
    keys += quote(p.key) + ":";
    if (type == "children") {
      // ReactUI Stack accepts arbitrary components. A registered native
      // container must also accept both sets of children.
      keys += refs.empty() ? R"({"type":"array","items":{}})" :
          R"({"type":"array","items":{"anyOf":[)" + refs + "]}}";
    } else if (type == "action") keys += R"({"$ref":"#/$defs/ActionExpression"})";
    else keys += "{\"type\":" + quote(type) + "}";
    if (!p.optional) {
      if (!required.empty()) required += ",";
      required += quote(p.key);
    }
  }
  return R"({"type":"object","properties":{)" + keys + "},\"required\":[" + required + "]}";
}

std::string signature(std::string_view name, const NativeSignature& spec) {
  std::string out(name);
  out += "(";
  for (const auto& p : spec.props) {
    if (&p != &spec.props.front()) out += ", ";
    out += std::string(p.key) + (p.optional ? "?: " : ": ");
    out += p.binding ? std::string("$binding<") + p.type + ">" : p.type;
  }
  return out + ")\n";
}
} // namespace

const NativeSignature* native_signature(std::string_view name) {
  for (const auto& spec : library) if (spec.name == name) return &spec;
  return nullptr;
}

const NativeSignature* registered_component(const NativeComponents& components, std::string_view name) {
  const auto it = components.find(name);
  return it == components.end() ? nullptr : it->second;
}

std::string ComponentContext::native_component(const Expr& e, size_t depth, std::string id,
                                                const NativeSignature& spec, bool extension) {
  check(raw || !spec.raw || (extension && spec.native == "chart"), "Unsupported component");
  if (e.args.size() > spec.props.size()) diagnose("excess-args", e.name);
  if (spec.native == "chart" || is_diagram_type(spec.native))
    check(++charts <= markdown::Renderer::kMaxCharts, "Chart limit");
  std::string out = "{\"type\":" + quote(spec.native);
  if (e.diagram_draft) out += ",\"draft\":true";
  if (!id.empty() && ids.insert(id).second) out += ",\"id\":" + quote(id);
  else id.clear();
  for (size_t i = 0; i < spec.props.size(); ++i) {
    const auto& p = spec.props[i];
    if (i >= e.args.size() || (e.args[i].kind == Kind::Literal && e.args[i].name == "null")) {
      if (!p.optional) {
        diagnose(i >= e.args.size() ? "missing-required" : "null-required", e.name, "/" + std::string(p.key));
        return {};
      }
      continue;
    }
    const auto& expr = e.args[i];
    const std::string_view type(p.type);
    if (type == "action") {
      plan_button(id, expr, depth + 1);
      continue;
    }
    if (p.binding) {
      check(expr.kind == Kind::Ref, "Expected binding");
      bind_field(id, expr.name);
    }
    auto arg = type == "children" ? children(expr, depth + 1) : value(expr, depth + 1);
    if (arg == "null" && p.optional) continue;
    if (extension && !matches(type,arg)) {
      diagnose("type-mismatch", e.name, "/" + std::string(p.key));
      if (!p.optional) return {};
      continue;
    }
    if (extension && spec.field() && std::string_view(p.key) == "label" && !field_label.empty())
      arg = quote(field_label);
    out += "," + quote(p.key) + ":" + arg;
    check(out.size() <= openui_values::limit, "Component tree too large");
  }
  if (extension && !id.empty()) describe_extension(id, e.name, spec);
  return out + "}";
}

void ComponentSchema::add(std::string_view name, const std::string& definition) {
  const auto key = quote(name);
  if (!properties.empty()) properties += ',';
  properties += key + R"(:{"$ref":"#/$defs/)" + std::string(name) + R"("})";
  if (!definitions.empty()) definitions += ',';
  definitions += key + ":" + definition;
}

std::string ComponentSchema::dump() const {
  return R"({"type":"object","properties":{)" + properties + R"(},"$defs":{)" + definitions + "}}";
}

std::string library_schema(OpenUILibrary profile, const NativeComponents& components, bool display_only) {
  ComponentSchema result;
  if (profile == OpenUILibrary::ReactUI) {
    add_react_schema(result, components, display_only);
    for (const auto& [name, spec] : components) result.add(name, definition(*spec, {}));
  } else {
    std::string refs;
    for (const auto& s : library) {
      if (display_only && s.raw) continue;
      if (!refs.empty()) refs += ",";
      refs += R"({"$ref":"#/$defs/)" + s.name + R"("})";
    }
    for (const auto& s : library)
      if (!display_only || !s.raw) result.add(s.name, definition(s, refs));
    if (!display_only) result.definitions += R"(,"ActionExpression":{})";
  }
  return result.dump();
}

std::string native_signatures(OpenUILibrary profile, const NativeComponents& components, bool display_only) {
  std::string prompt;
  if (profile == OpenUILibrary::Native) {
    for (const auto& s : library)
      if (!display_only || !s.raw) prompt += signature(s.name,s);
    return prompt;
  }
  if (components.empty()) return {};
  prompt = "\nAdditional native components in this session\n";
  for (const auto& [name, spec] : components) {
    prompt += signature(name,*spec);
    if (spec->native == "chart")
      prompt += "Pass a gCharts option with series. Use geo:{map:\"world\"} and a scatter series "
                "with coordinateSystem:\"geo\" for regional data. Use dataset:{source:rows} or data:rows.\n";
    else if (spec->native == "mermaid") prompt += "Use Mermaid syntax, e.g. flowchart LR.\n";
    else if (spec->native == "dot") prompt += "Use Graphviz DOT syntax.\n";
    else if (spec->native == "infographic") prompt += "Use Infographic syntax starting with infographic and the template name.\n";
    else if (spec->native == "progress") prompt += "Use values from 0 to 100.\n";
    else if (spec->native == "badge") prompt += "Colors: neutral, blue, green, yellow, red.\n";
    else if (spec->native == "table") prompt += "Pass string headers and rows of strings.\n";
    else if (spec->native == "list" || spec->native == "tree") prompt += "Pass {key,text} items.\n";
    else if (spec->native == "select") prompt += "Use {key,text} options. Bind the selected key.\n";
    if (spec->field() || spec->native == "button") prompt += "Give this control a unique statement name.\n";
  }
  return prompt;
}
} // namespace detail

std::string openui_schema(OpenUILibrary profile) { return detail::library_schema(profile, {}); }

} // namespace openui
