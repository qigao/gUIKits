#include "openui_react.h"
#include "openui_native.h"
#include "openui_values.h"
#include <markdown/renderer.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;
constexpr size_t max_bytes = 64 * 1024;

void check(bool ok, const char* reason) {
  if (!ok) throw std::invalid_argument(reason);
}

bool omitted(const Expr& expr, size_t i) {
  return i >= expr.args.size() || (expr.args[i].kind == Kind::Literal && expr.args[i].name == "null");
}

// Component slots and actions must stay as expressions. Only evaluate data
// props here, so objects returned by a query can never introduce controls.
bool structural(std::string_view type) {
  if (type == "children[]" || type == "ListItem[]" || type == "MetricIndicatorInline" || type == "footer" ||
      type == "Tag" || type == "BoldText" || type.find('|') != type.npos || type.find("CardItem[]") != type.npos)
    return true;
  return type == "children" || type == "Button[]" || type == "Buttons" || type == "Col[]" ||
         type == "FormControl[]" || type == "field" || type == "action" ||
         type == "TabItem[]" || type == "AccordionItem[]";
}

bool matches(std::string_view type, const Value& value) {
  if (type == "stringOrTag") return value.is_string();
  if (type == "spacing") return value.is_string() || matches("number",value);
  if (type == "selection") return value.is_string() || matches("string[]", value);
  if (type == "string" || type == "binding") return value.is_string();
  if (type == "boolean") return value.is_boolean();
  if (type == "number") return value.is_number() && std::isfinite(value.get<double>());
  if (type == "number?") return value.is_null() || matches("number", value);
  if (type.size() > 2 && type.substr(type.size() - 2) == "[]") {
    if (!value.is_array()) return false;
    auto item_type = type.substr(0, type.size() - 2);
    for (const auto& item : value.as_array()) {
      if (item_type == "Series" && item.is_array()) continue;
      if (!matches(item_type, item)) return false;
    }
    return true;
  }
  return type == "any" || value.is_object();
}

// Only schema mismatches may discard one child. Limits and admission
// failures still invalidate the entire block.
struct InvalidProps : std::invalid_argument {
  InvalidProps() : std::invalid_argument("Invalid component properties") {}
};

Value properties(ComponentContext& ctx, const Expr& e, size_t depth, bool component_column = false) {
  auto* spec = react_signature(e.name);
  if (!spec || e.kind != Kind::Call) {
    ctx.diagnose("unknown-component", e.name);
    throw InvalidProps{};
  }
  if (e.args.size() > spec->props.size()) ctx.diagnose("excess-args", e.name);
  auto out = Value::object();
  size_t budget = max_bytes;
  for (size_t i = 0; i < spec->props.size(); ++i) {
    const auto& p = spec->props[i];
    auto bad = [&](const char* code) {
      ctx.diagnose(code, e.name, "/" + std::string(p.name));
      if (!p.optional) throw InvalidProps{};
    };
    if (omitted(e,i)) {
      if (p.default_json) out[p.name] = Value::parse(p.default_json);
      if (!p.optional) bad(i >= e.args.size() ? "missing-required" : "null-required");
      continue;
    }
    if (structural(p.type) || (component_column && i == 1)) continue;
    auto json = ctx.value(e.args[i], depth);
    if (json == "null") {
      if (p.default_json) out[p.name] = Value::parse(p.default_json);
      if (!p.optional) throw InvalidProps{};
      continue;
    }
    check(json.size() <= budget, "Component data too large");
    budget -= json.size();
    auto v = Value::parse(json);
    if (!matches(p.type, v) ||
        (!p.choices.empty() && !react_choice(p.choices, v.get_ref<const std::string&>()))) {
      bad("type-mismatch");
      if (p.default_json) out[p.name] = Value::parse(p.default_json);
      continue;
    }
    out[p.name] = std::move(v);
  }
  return out;
}

std::string encode(const Value& node) {
  auto result = node.dump();
  check(result.size() <= max_bytes, "Component tree too large");
  return result;
}

std::string container(Value node, const std::string& children) {
  auto out = node.dump();
  out.pop_back();
  out += R"(,"children":)" + children + "}";
  check(out.size() <= max_bytes, "Component tree too large");
  return out;
}

Value label(std::string text) {
  return Value::Object{{"type", "label"}, {"text", std::move(text)}};
}

std::string fenced_code(const std::string& language, const std::string& body) {
  check(language.size() <= 64 && language.find_first_of("\r\n~") == language.npos, "Invalid code language");
  size_t longest = 2, run = 0;
  for (char c : body) {
    run = c == '~' ? run + 1 : 0;
    longest = std::max(longest, run);
  }
  std::string fence(longest + 1, '~');
  return fence + language + "\n" + body + (body.empty() || body.back() != '\n' ? "\n" : "") + fence;
}

std::string cell(const Value& value) {
  if (value.is_null()) return "";
  if (value.is_string()) return value.get<std::string>();
  if (value.is_number_float()) {
    char buf[64];
    const auto end = std::to_chars(buf, buf + sizeof(buf), value.get<double>());
    check(end.ec == std::errc{}, "Invalid table number");
    return {buf, end.ptr};
  }
  check(value.is_boolean() || value.is_number_integer(), "Expected a plain table cell");
  return value.dump();
}

std::string color(const std::string& variant) {
  if (variant == "success") return "green";
  if (variant == "warning") return "yellow";
  if (variant == "danger" || variant == "error") return "red";
  if (variant == "info") return "blue";
  return "neutral";
}

bool field_component(std::string_view name) {
  return name == "Select" || name == "Input" || name == "TextArea" || group_component(name);
}

bool key_valid(std::string_view key) {
  return openui_identifier(key) && key != "constructor" && key != "prototype";
}

} // namespace

bool interactive_react_component(std::string_view name) {
  return field_component(name) || name == "Button" || name == "IconButton" || name == "Buttons" ||
         name == "Form" || name == "FormControl";
}

const Expr& ComponentContext::resolve(const Expr& e, size_t depth) {
  visit(depth);
  if (e.kind == Kind::Ref) {
    check(e.name.front() != '$', "Expected a component reference");
    return resolve(lookup(e.name), depth + 1);
  }
  if (e.kind == Kind::Conditional) {
    auto test = value(e.args[0], depth + 1);
    const bool yes = openui_values::truth(test);
    return resolve(e.args[yes ? 1 : 2], depth + 1);
  }
  return e;
}

std::optional<std::string> ComponentContext::react_data(const Expr& e, size_t depth) try {
  const auto& name = e.name;
  if (name == "Col" || name == "Series" || name == "Slice" || name == "SelectItem" || name == "Point" ||
      name == "SwitchItem" || name == "CheckBoxItem" || name == "ChipItem" || name == "OptionCard" || name == "Image" ||
      name == "ScatterSeries" || name == "StepsItem" || name == "RadioItem" || name == "Icon")
    return encode(properties(*this, e, depth));
  // A styled text cell has the same plain-text representation in the
  // native table. Never coerce a button, field or other action to a cell.
  if (name == "Tag" || name == "TextContent" || name == "Label")
    return encode(properties(*this, e, depth).at("text"));
  if (name == "Text" || name == "BoldText") return encode(properties(*this, e, depth).at("value"));
  return {};
} catch (const std::runtime_error&) {
  throw std::invalid_argument("Invalid component data");
}

void ComponentContext::react_table(const Expr& source, size_t depth, const std::string& id, Value& node) {
  // Only inline button expressions can introduce actions. Even an object
  // with type="button" received from a Query remains ordinary column data.
  auto dereference = [&](const Expr& arg) -> const Expr& {
    auto* current = &arg;
    for (size_t d = depth; current->kind == Kind::Ref && current->name.front() != '$'; ++d) {
      visit(d);
      current = &lookup(current->name);
    }
    return *current;
  };
  enum class Cell { Text, Button, Tag };
  auto cell_type = [&](const Expr& values) {
    const auto& data = dereference(values);
    const Expr* first = nullptr;
    if (data.kind == Kind::Call && data.name == "@Each" && data.args.size() == 3) first = &data.args[2];
    if (data.kind == Kind::Array && !data.args.empty()) first = &dereference(data.args.front());
    if (!first || first->kind != Kind::Call) return Cell::Text;
    if (first->name == "Button" || first->name == "IconButton") return Cell::Button;
    return first->name == "Tag" ? Cell::Tag : Cell::Text;
  };
  auto columns = Value::array();
  bool interactive = false;
  std::vector<Cell> types;
  const auto& list = dereference(source);
  if (list.kind == Kind::Array) {
    check(list.args.size() <= 16, "Table column limit");
    for (const auto& entry : list.args) {
      const auto& col = dereference(entry);
      auto type = col.kind == Kind::Call && col.name == "Col" && col.args.size() >= 2 ?
          cell_type(col.args[1]) : Cell::Text;
      types.push_back(type);
      interactive |= type == Cell::Button;
    }
    // A read-only table keeps its compact, scrollable string model. In a
    // table with actions each cell is a widget, including per-row tags.
    for (const auto& entry : list.args) {
      const auto type = types[columns.size()];
      if (interactive && type != Cell::Text) {
        check(raw, "Table buttons require an interactive session");
        const auto& col = dereference(entry);
        auto props = properties(*this, col, depth + 1, true);
        Scope<std::string> prefix(button_prefix, id + "-c" + std::to_string(columns.size() + 1));
        Scope<size_t> index(button_index, 0);
        props["data"] = Value::parse(children(col.args[1], depth + 1));
        for (const auto& item : props.at("data").as_array())
          check(item.value("type","") == (type == Cell::Button ? "button" : "badge"), "Inconsistent table cells");
        columns.push_back(std::move(props));
      } else columns.push_back(Value::parse(value(entry, depth + 1)));
    }
  } else columns = Value::parse(value(source, depth + 1));
  if (!matches("Col[]",columns)) {
    diagnose("type-mismatch", "Table", "/columns");
    throw InvalidProps{};
  }
  check(!columns.empty() && columns.size() <= 16, "Expected 1 to 16 columns");
  auto headers = Value::array();
  size_t count = 0;
  for (const auto& col : columns.as_array()) {
    check(col.contains("label") && col.at("label").is_string() && col.contains("data") &&
          col.at("data").is_array(), "Expected Col(label, values)");
    check((interactive && types[headers.size()] == Cell::Button) ||
          col.value("type","") != "action" || col.at("data").empty(),
          "Expected declared buttons in an action column");
    headers.push_back(col.at("label"));
    count = std::max(count, col.at("data").size());
  }
  check(count <= 512, "Table row limit");
  if (interactive) {
    check(count <= 15 && (columns.size() + 1) * (count + 1) < 64, "Interactive table limit");
    for (size_t index = 0; index < types.size(); ++index)
      if (types[index] != Cell::Text)
        check(columns[index].at("data").size() == count, "Each row needs its own component cell");
  }
  auto rows = Value::array();
  auto add_row = [&](Value cells, bool header) {
    const auto key = "ui--" + std::to_string(anonymous.size());
    anonymous.insert(key);
    control_info[key] = {header ? "TableHeader" : "TableRow"};
    rows.push_back(Value::Object{{"id",key}, {"type","row"}, {"children",std::move(cells)}});
  };
  if (interactive) {
    auto titles = Value::array();
    for (const auto& header : headers.as_array()) titles.push_back(label(cell(header)));
    add_row(std::move(titles), true);
  }
  for (size_t i = 0; i < count; ++i) {
    Value row = Value::array();
    for (const auto& col : columns.as_array()) {
      const auto& data = col.at("data");
      if (interactive && types[row.size()] != Cell::Text) row.push_back(data[i]);
      else {
        const auto text = i < data.size() ? cell(data[i]) : "";
        row.push_back(interactive ? label(text) : Value(text));
      }
    }
    if (!interactive) rows.push_back(std::move(row));
    else add_row(std::move(row), false);
  }
  if (!interactive) {
    node["type"] = "table";
    node["columns"] = std::move(headers);
    node["rows"] = std::move(rows);
  } else {
    node["type"] = "column";
    node["children"] = std::move(rows);
  }
}

void ComponentContext::describe_extension(const std::string& id, const std::string& name, const NativeSignature& spec) {
  // Native fields have a label and a $binding but no separate field-name
  // argument. Their statement ID is the public field key in this form.
  if (spec.field()) {
    check(key_valid(id) && (!form.empty() || !form_names.count(id)) &&
          field_keys.insert(":" + form + ":" + id).second, "Invalid or duplicate field name");
  }
  control_info[id] = {name, form, spec.field() ? id : std::string{}};
}

// Panel descriptors are structural. Resolve each one independently so a
// forward reference cannot hide a complete sibling or its mounted controls.
std::string ComponentContext::panel_item(const Expr& item, size_t depth, EachKind kind) try {
  const auto& panel = resolve(item, depth);
  if (panel.kind == Kind::Literal && panel.name == "null") return {};
  check(panel.kind == Kind::Call && panel.name == (kind == EachKind::Tabs ? "TabItem" : "AccordionItem"),
        "Invalid panel");
  const auto fields = properties(*this, panel, depth + 1);
  const auto before = deferred;
  auto content = children(panel.args[2], depth + 1);
  if (&panel == preview_expr) previewed_panel = true;
  const bool waiting = content == "[]" && deferred != before;
  return R"({"key":)" + fields.at("value").dump() + R"(,"title":)" + fields.at("trigger").dump() +
         R"(,"content":{"type":"column",)" + (waiting ? R"("pending":true,)" : "") +
         R"("children":)" + content + "}}";
} catch (const Missing& ref) {
  missing(ref);
  return {};
} catch (const InvalidProps&) {
  return {};
}

std::string ComponentContext::react_component(const Expr& e, size_t depth, std::string id) try {
  const auto& name = e.name;
  const auto p = properties(*this, e, depth + 1);
  const auto attr = [&](const char* key, const char* fallback = "") { return p.value(key, fallback); };
  const bool input = field_component(name);
  const bool button = name == "Button" || name == "IconButton";
  check(raw || !interactive_react_component(name), "Interactive components require a raw OpenUI session");
  if (id.empty()) {
    if (input) {
      id = form.empty() ? attr("name") : form + "-" + attr("name");
      if (name == "EditableTable" && id.empty()) id = "table" + std::to_string(form_names.size() + 1);
    } else if (name == "Form") id = attr("name");
    else if (button) id = (button_prefix.empty() ? "ui" : button_prefix) + "-b" + std::to_string(++button_index);
  }
  // In search = FormControl("Search", Input("search")), the interactive
  // field must own the shared ID. Only name the wrapper if it is distinct.
  std::string field_node;
  if (name == "FormControl") {
    const auto& field = resolve(e.args[1], depth + 1);
    const auto* native = registered_component(extensions,field.name);
    check(field.kind == Kind::Call && (field_component(field.name) || (native && native->field())), "Expected input");
    Scope<std::string> scope(field_label, attr("label"));
    field_node = component(e.args[1], depth + 1, native ? id : std::string{});
    if (field_node.empty()) return {};
    if ((id.empty() || ids.count(id)) && attr("hint").empty()) return field_node;
  }
  if (!id.empty() && !ids.insert(id).second) {
    check(!input && !button && name != "Form", "Duplicate interactive ID");
    id.clear();
  }
  auto node = Value::object();
  if (!input && !button) {
    // A private ID carries presentation metadata through the common tree
    // validator. It is removed before publishing, including in mixed Markdown.
    if (id.empty()) {
      id = "ui--" + std::to_string(anonymous.size());
      anonymous.insert(id);
    }
    auto& info = control_info[id];
    info = {name, form, {}, attr("size")};
    if (name == "CardHeader" || name == "InlineHeader" || name == "Modal") info.style = "heading";
    if (name == "Separator") {
      info.style = attr("orientation","horizontal");
      if (p.contains("decorative") && p.at("decorative").get<bool>()) info.style += "-decorative";
    }
    if (name == "MarkDownRenderer") info.style = attr("variant", "clear");
    if (name == "Stack" || name == "Card") {
      if (name == "Card") info.style = attr("variant");
      info.gap = attr("gap");
      info.align = attr("align");
      info.justify = attr("justify");
      info.wrap = p.contains("wrap") && p.at("wrap").get<bool>();
    }
    if (p.contains("height")) {
      const double height = p.at("height").get<double>();
      check(height >= 96 && height <= 640, "Chart height outside 96 to 640");
      info.height = static_cast<int>(height);
    }
  }
  if (!id.empty()) node["id"] = id;
  if (name.find("CardBlock") != name.npos || name.find("CardItem") != name.npos ||
      name == "ListBlock" || name == "ListItem" || name == "EntityList" || name == "Carousel" ||
      name == "Modal" || name == "ImageText" || name == "ImageTextLarge" || name == "IconText" ||
      name == "Text" || name == "BoldText" || name == "MetricIndicatorWithStrikethrough" || name == "Slice")
    return react_collection(e, depth, id, p, std::move(node));
  if (name == "Stack" || name == "Card" || name == "Buttons") {
    const bool group = name == "Buttons";
    const bool row = attr("direction", group ? "row" : "column") == "row";
    const bool card = name == "Card" && attr("variant") != "clear";
    node["type"] = card ? "card" : row ? "row" : "column";
    Scope<std::string> prefix(button_prefix, group && !anonymous.count(id) ? id : button_prefix);
    auto data = children(e.args[0], depth + 1);
    if (card && row) data = R"([{"type":"row","children":)" + data + "}]";
    return container(std::move(node), data);
  }
  if (name == "Tabs" || name == "Accordion") {
    const auto kind = name == "Tabs" ? EachKind::Tabs : EachKind::Accordion;
    node["type"] = name == "Tabs" ? "tabs" : "accordion";
    const auto before = deferred;
    std::string panels;
    try {
      const auto& items = resolve(e.args[0], depth + 1);
      if (items.kind == Kind::Call && items.name == "@Each") {
        panels = each(items, depth + 1, kind);
      } else {
        check(items.kind == Kind::Array && items.args.size() <= 8, "Expected up to 8 panels");
        panels = "[";
        for (const auto& item : items.args) {
          auto entry = panel_item(item, depth + 1, kind);
          if (!entry.empty()) openui_values::append_item(panels, entry);
        }
        panels += "]";
      }
    } catch (const Missing& ref) {
      missing(ref);
      panels = "[]";
    }
    if (panels == "[]" && deferred != before) node["pending"] = true;
    return container(std::move(node), panels);
  }
  if (name == "Table") react_table(e.args[0], depth + 1, id, node);
  else if (name == "MarkDownRenderer" || name == "CodeBlock") {
    node["type"] = "richtext";
    node["text"] = name == "MarkDownRenderer" ? attr("textMarkdown") :
        fenced_code(attr("language"), attr("codeString"));
  } else if (name == "Image" || name == "ImageBlock") {
    node["type"] = "image";
    node["key"] = attr("src");
    node["text"] = attr("alt");
  } else if (name == "ImageGallery") {
    const auto& items = p.at("images").as_array();
    check(!items.empty() && items.size() <= 16, "Expected 1 to 16 gallery images");
    auto images = Value::array();
    for (const auto& image : items) {
      check(image.contains("src") && image.at("src").is_string(), "Image source required");
      images.push_back(Value::Object{{"type","image"}, {"key",image.at("src")}, {"text",image.value("alt","")}});
    }
    node["type"] = "grid";
    node["columns"] = static_cast<int>(std::min<size_t>(3, items.size()));
    node["children"] = std::move(images);
  } else if (name == "Separator") node["type"] = "separator";
  else if (name.size() >= 5 && name.compare(name.size() - 5, 5, "Chart") == 0) {
    check(++charts <= markdown::Renderer::kMaxCharts, "Chart limit");
    auto option = react_chart(name, p, preview_expr != nullptr);
    if (option.at("series").empty()) return {};
    node["type"] = "chart";
    node["option"] = std::move(option);
  } else if (name == "CardHeader" || name == "InlineHeader" || name == "MetricIndicatorInline") {
    const auto title = name == "CardHeader" ? attr("title") :
                       name == "InlineHeader" ? attr("heading") : attr("value");
    const auto subtitle = name == "CardHeader" ? attr("subtitle") :
                          name == "InlineHeader" ? attr("description") : attr("subtext");
    if (name != "MetricIndicatorInline") control_info.at(id).title_bytes = title.size();
    node["type"] = "label";
    node["text"] = title + (title.empty() || subtitle.empty() ? "" : "\n") + subtitle;
  } else if (name == "TextContent" || name == "Label" || name == "Icon") {
    node["type"] = name == "TextContent" ? "prose" : "label";
    node["text"] = attr(name == "Icon" ? "name" : "text");
  } else if (name == "Tag") {
    node["type"] = "badge";
    node["text"] = attr("text");
    node["color"] = color(attr("variant"));
  } else if (name == "Callout" || name == "TextCallout") {
    if (p.contains("visible") && !p.at("visible").get<bool>()) return {};
    node["type"] = "column";
    auto list = Value::array();
    if (!attr("title").empty())
      list.push_back(Value::Object{{"type","badge"}, {"text",attr("title")}, {"color",color(attr("variant"))}});
    if (!attr("description").empty()) list.push_back(label(attr("description")));
    node["children"] = std::move(list);
  } else if (name == "TagBlock") {
    node["type"] = "row";
    auto list = Value::array();
    for (const auto& tag : p.at("tags").as_array()) list.push_back(Value::Object{{"type","badge"}, {"text",tag}});
    node["children"] = std::move(list);
  } else if (name == "Steps") {
    node["type"] = "list";
    auto list = Value::array();
    for (const auto& item : p.at("items").as_array()) {
      check(item.contains("title") && item.contains("details"), "Expected StepsItem");
      const auto n = std::to_string(list.size() + 1);
      list.push_back(Value::Object{{"key","step" + n},
          {"text",n + ". " + item.at("title").get<std::string>() + "  " + item.at("details").get<std::string>()}});
    }
    node["items"] = std::move(list);
  } else if (name == "Form") {
    auto key = attr("name");
    check(form.empty() && key_valid(key) && !field_keys.count("::" + key) &&
          form_names.insert(key).second, "Invalid or duplicate form name");
    Scope<std::string> scope(form, key), prefix(button_prefix, id);
    Scope<size_t> index(button_index, 0);
    std::string fields = omitted(e, 2) ? "[]" : children(e.args[2], depth + 1);
    const auto& buttons = resolve(e.args[1], depth + 1);
    check(buttons.kind == Kind::Call && (buttons.name == "Buttons" || buttons.name == "Button" ||
          buttons.name == "IconButton"),
          "Expected form buttons");
    auto group = component(e.args[1], depth + 1, {});
    if (group.empty()) return {};
    fields.pop_back();
    if (fields.size() > 1) fields += ',';
    node["type"] = "column";
    return container(std::move(node), fields + group + "]");
  } else if (name == "FormControl") {
    node["type"] = "column";
    if (!attr("hint").empty()) field_node += "," + encode(label(attr("hint")));
    return container(std::move(node), "[" + field_node + "]");
  } else if (input) {
    auto key = attr("name");
    const bool editable = name == "EditableTable";
    if (editable) {
      if (key.empty()) key = id;
      check(form.empty() && !field_keys.count("::" + key) && form_names.insert(key).second,
            "EditableTable requires its own form name");
    }
    Scope<std::string> scope(form, editable ? key : form);
    const auto local = ":" + form + ":" + key;
    check(key_valid(key) && (!form.empty() || !form_names.count(key)) &&
          field_keys.insert(local).second, "Invalid or duplicate field name");
    const auto index = group_component(name) ? group_binding(name) : size_t(4);
    const bool bound = !omitted(e,index) && e.args[index].kind == Kind::Ref && e.args[index].name.front() == '$';
    bind_field(id, bound ? e.args[index].name : local);
    auto& info = control_info[id];
    info = {name, form, key, attr("type")};
    if (p.contains("rules")) info.rules = p.at("rules").as_object();
    node["label"] = field_label.empty() ? attr("label", key.c_str()) : field_label;
    const auto current = bound ? std::optional<std::string>{} : field_value(local, name);
    if (group_component(name)) {
      node["type"] = "fieldgroup";
      make_group(info, p, current);
      if (editable) {
        const auto reset = id + "-reset";
        plan_reset(reset,local);
        control_info[reset] = {"Button", form, {}, "secondary"};
        Value buttons = Value::array({Value::Object{{"id",reset},{"type","button"},{"text","Reset"}}});
        auto& save = generated_actions.emplace_back(Expr{Kind::Call, "Button", {{Kind::Literal,R"("Save Changes")"}}});
        buttons.push_back(Value::parse(component(save, depth + 1, id + "-save")));
        auto row = Value::Object{{"type","row"},{"children",std::move(buttons)}};
        return encode(Value::Object{{"type","column"},{"children",Value::array({std::move(node),std::move(row)})}});
      }
      return encode(node);
    }
    auto selected = attr("value", attr("defaultValue").c_str());
    if (current) selected = Value::parse(*current).get<std::string>();
    if (name == "Input" || name == "TextArea") {
      node["type"] = name == "Input" ? "input" : "textarea";
      node["placeholder"] = attr("placeholder");
      node["value"] = selected;
    } else {
      node["type"] = "select";
      auto options = Value::array();
      for (const auto& item : p.at("items").as_array()) {
        check(item.contains("value") && item.contains("label"), "Expected item with value and label");
        options.push_back(Value::Object{{"key",item.at("value")}, {"text",item.at("label")}});
      }
      if (!selected.empty()) node["value"] = selected;
      node["options"] = std::move(options);
    }
    info.validation_error = react_validation_error(info, selected);
    if (name == "TextArea") {
      const double rows = p.contains("rows") ? p.at("rows").get<double>() : 3;
      check(rows >= 1 && rows <= 12 && rows == std::floor(rows), "Expected 1 to 12 rows");
      info.height = 22 * static_cast<int>(rows) + 20;
    }
  } else if (button) {
    node["type"] = "button";
    node["text"] = p.at(name == "IconButton" ? "name" : "label");
    const size_t action_index = name == "IconButton" ? 2 : 1;
    if (omitted(e, action_index)) {
      auto& fallback = generated_actions.emplace_back(Expr{Kind::Call, "@ToAssistant", {e.args[0]}});
      plan_button(id, fallback, depth + 1);
    } else plan_button(id, e.args[action_index], depth + 1);
    control_info[id] = {name, form, {}, attr("type") == "destructive" ? "destructive" : attr("variant")};
  } else throw std::invalid_argument("Component requires a parent");
  return encode(node);
} catch (const InvalidProps&) {
  return {};
} catch (const std::runtime_error&) {
  throw std::invalid_argument("Invalid component value");
}
} // namespace openui::detail
