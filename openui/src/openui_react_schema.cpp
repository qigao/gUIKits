#include "openui_react.h"
#include "openui_native.h"

#include <algorithm>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;
constexpr ReactProp direction{"direction", "string", true, "row|column"};
constexpr ReactProp gap{"gap", "string", true, "none|xs|s|m|l|xl|2xl"};
constexpr ReactProp align{"align", "string", true, "start|center|end|stretch|baseline"};
constexpr ReactProp justify{"justify", "string", true, "start|center|end|between|around|evenly"};
constexpr ReactProp wrap{"wrap", "boolean", true};
constexpr ReactProp children{"children", "children"};
constexpr ReactProp labels{"labels", "string[]"};
constexpr ReactProp series{"series", "Series[]"};
constexpr ReactProp curve{"variant", "string", true, "linear|natural|step"};
constexpr ReactProp grouping{"variant", "string", true, "grouped|stacked"};
constexpr ReactProp x_label{"xLabel", "string", true}, y_label{"yLabel", "string", true};
constexpr ReactProp height{"height", "number", true}, values{"values", "number[]"};
constexpr ReactProp name{"name", "string"}, placeholder{"placeholder", "string", true};
constexpr ReactProp rules{"rules", "rules", true}, binding{"value", "binding", true};
constexpr ReactProp size{"size", "string", true, "small|medium|large"};
constexpr ReactProp tag_size{"size", "string", true, "sm|md|lg"};
constexpr ReactProp panel_key{"value", "string"}, trigger{"trigger", "string"}, content{"content", "children"};
constexpr ReactProp title{"title","string"}, subtitle{"subtitle","string",true}, src{"src","string"};
constexpr ReactProp alt{"alt","string",true}, bold{"bold","boolean",true,{},"false"};
constexpr ReactProp text_layout{"layout","string",true,"horizontal|vertical",R"("horizontal")"};
constexpr ReactProp card_id{"id","string",true}, bg_src{"bgImageSrc","string",true}, bg_alt{"bgImageAlt","string",true};
constexpr ReactProp layout{"layout","string",true,"grid|carousel",R"("grid")"};
constexpr ReactProp responsive{"responsive","boolean",true,{},"true"};
constexpr ReactProp action{"action","action",true}, card_gap{"gap","spacing",true};
const std::vector<ReactProp> rich_text = {
  {"variant","string",true,"text|number",R"("text")"}, {"value","string"}, {"subtext","string",true},
  {"subtextVariant","string",true,"text|number|metric",R"("text")"}, {"size","string",true,"xs|sm|md|lg",R"("sm")"}
};

// The order is the positional contract of @openuidev/react-ui's openuiLibrary.
// Keep the prompt, JSON Schema and native decoder on the same declarations.
const std::vector<ReactSignature> signatures = {
  {"Stack", {children, direction, gap, align, justify, wrap}},
  {"Card", {children, {"variant", "string", true, "card|sunk|clear"}, direction, gap, align, justify, wrap}},
  {"CardHeader", {{"title", "string", true}, {"subtitle", "string", true}}},
  {"InlineHeader", {{"heading", "string"}, {"description", "string", true}}},
  {"TextContent", {{"text", "string"}, {"size", "string", true, "small|default|large|small-heavy|large-heavy"}}},
  {"MarkDownRenderer", {{"textMarkdown","string"}, {"variant","string",true,"clear|card|sunk"}}},
  {"CodeBlock", {{"language", "string"}, {"codeString", "string"}}},
  {"Image", {{"alt", "string"}, {"src", "string", true}}},
  {"ImageBlock", {{"src", "string"}, {"alt", "string", true}}},
  {"ImageGallery", {{"images", "object[]"}}},
  {"Separator", {{"orientation", "string", true, "horizontal|vertical"}, {"decorative", "boolean", true}}},
  {"Label", {{"text", "string"}}},
  {"Tag", {{"text", "string"}, {"icon", "Icon", true}, tag_size,
           {"variant", "string", true, "neutral|info|success|warning|danger"}}},
  {"Icon", {name, {"category", "string", true}}},
  {"TagBlock", {{"tags", "string[]"}, tag_size}},
  {"Callout", {{"variant", "string", false, "info|warning|error|success|neutral"}, {"title", "string"},
               {"description", "string"}, {"visible", "boolean", true}}},
  {"TextCallout", {{"variant", "string", true, "neutral|info|warning|success|danger"},
                   {"title", "string", true}, {"description", "string", true}}},
  {"MetricIndicatorInline", {{"value", "string"}, {"subtext", "string", true}, {"trend", "object", true}}},
  {"Steps", {{"items", "StepsItem[]"}}},
  {"StepsItem", {{"title", "string"}, {"details", "string"}}},
  {"ListBlock", {{"items","ListItem[]"}, {"variant","string",true,"number|image"},
                 {"size","string",true,"default|small"}}},
  {"ListItem", {title, subtitle, {"image","object",true}, {"actionLabel","string",true}, action}},
  {"EntityList", {{"rows","object[]",true,{},"[]"}, {"size","string",true,"small|default",R"("default")"},
                  {"header","object",true}, {"footer","object",true}}},
  {"Text", rich_text}, {"BoldText", rich_text},
  {"IconText", {{"icon","Icon"}, {"iconVariant","string",true,"neutral|info|success|warning|danger|inverted|filled|soft",R"("neutral")"},
                {"iconSize","string",true,"xs|s|m|l|xl|sm|md|lg",R"("m")"}, title, subtitle, bold, text_layout}},
  {"ImageText", {src, alt, title, subtitle, bold, text_layout, {"imageSize","number",true}}},
  {"ImageTextLarge", {src, alt, title, subtitle, bold}},
  {"MetricIndicatorWithStrikethrough", {{"value","string"}, {"subtext","string",true},
                                        {"previousValue","string",true}, {"trend","object",true}}},
  {"SnippetCardBlock", {{"items","SnippetCardItem[]"}, {"layout","string",true,"grid",R"("grid")"},
                        responsive, action, card_gap}},
  {"SnippetCardItem", {card_id, {"lhs","IconText|ImageText"}, {"rhs","Text|BoldText",true}}},
  {"OverviewCardBlock", {{"items","OverviewCardItem[]"}, layout, responsive, action, card_gap}},
  {"OverviewCardItem", {card_id, {"top","IconText|ImageText|Text"}, {"bottom","MetricIndicatorInline",true}}},
  {"ContextCardBlock", {{"items","ContextCardItem[]"}, layout, responsive, action, card_gap}},
  {"ContextCardItem", {card_id, {"title","stringOrTag"}, {"body","string",true},
                       {"bgColor","string",true,"gray"}, bg_src, bg_alt}},
  {"CompositeCardBlock", {{"items","CompositeCardItem[]"}, layout, responsive, action, card_gap}},
  {"CompositeCardItem", {card_id, {"header","IconText|ImageText|ImageTextLarge|Text|Image",true},
                          {"body","children",true,{},"[]"}, {"footer","footer",true}}},
  {"VisualCardBlock", {{"items","VisualCardItem[]"}, layout, responsive, action, card_gap}},
  {"VisualCardItem", {{"body","BoldText"}, card_id, bg_src, {"tag","Tag",true}, bg_alt}},
  {"Carousel", {{"children","children[]"}, {"variant","string",true,"card|sunk"}}},
  {"Modal", {title, {"open","boolean",true}, children, tag_size}},
  {"Tabs", {{"items", "TabItem[]"}}},
  {"TabItem", {panel_key, trigger, content}},
  {"Accordion", {{"items", "AccordionItem[]"}}},
  {"AccordionItem", {panel_key, trigger, content}},
  {"Table", {{"columns", "Col[]"}}},
  {"EditableTable", {{"name","string",true,{},R"("")"}, {"columns","object[]",true,{},"[]"},
                     {"data","object[]",true,{},"[]"}}},
  {"Col", {{"label", "string"}, {"data", "any"}, {"type", "string", true, "string|number|action"}}},
  {"LineChart", {labels, series, curve, x_label, y_label, height}},
  {"AreaChart", {labels, series, curve, x_label, y_label, height}},
  {"BarChart", {labels, series, grouping, x_label, y_label, height, {"stackGroups", "object", true}}},
  {"HorizontalBarChart", {labels, series, grouping, x_label, y_label}},
  {"RadarChart", {labels, series}},
  {"Series", {{"category", "string"}, {"values", "number?[]"}}},
  {"Slice", {{"category","string"}, {"value","number"}}},
  {"PieChart", {labels, values, {"variant", "string", true, "pie|donut"},
                {"appearance", "string", true, "circular|semiCircular"}}},
  {"RadialChart", {labels, values}},
  {"SingleStackedBarChart", {labels, values}},
  {"ScatterChart", {{"datasets", "ScatterSeries[]"}, x_label, y_label}},
  {"ScatterSeries", {name, {"points", "Point[]"}}},
  {"Point", {{"x", "number"}, {"y", "number"}, {"z", "number", true}}},
  {"Form", {name, {"buttons", "Buttons"}, {"fields", "FormControl[]", true, {}, "[]"}}},
  {"FormControl", {{"label", "string"}, {"input", "field"}, {"hint", "string", true}}},
  {"Input", {name, placeholder, {"type", "string", true, "text|email|number|url"}, rules, binding}},
  {"TextArea", {name, placeholder, {"rows", "number", true}, rules, binding}},
  {"DatePicker", {name, {"mode","string",true,"single|range"}, rules, {"value","any",true}}},
  {"Select", {name, {"items", "SelectItem[]"}, placeholder, rules, binding, size}},
  {"SelectItem", {{"value", "string"}, {"label", "string"}}},
  {"RadioGroup", {name, {"items", "RadioItem[]"}, {"defaultValue", "string", true}, rules, binding}},
  {"RadioItem", {{"label", "string"}, {"description", "string"}, {"value", "string"}}},
  {"CheckBoxGroup", {name, {"items","CheckBoxItem[]"}, rules, {"value","object",true}}},
  {"CheckBoxItem", {{"label","string"}, {"description","string"}, name, {"defaultChecked","boolean",true}}},
  {"SwitchGroup", {name, {"items","SwitchItem[]"}, {"variant","string",true,"clear|card|sunk"},
                   {"value","object",true}}},
  {"SwitchItem", {{"label","string",true}, {"description","string",true}, name, {"defaultChecked","boolean",true}}},
  {"Slider", {name, {"variant","string",false,"continuous|discrete"}, {"min","number"}, {"max","number"},
              {"step","number",true}, {"defaultValue","number[]",true}, {"label","string",true}, rules,
              {"value","number[]",true}}},
  {"Chips", {name, {"type","string",true,"single|multiple",R"("multiple")"},
             {"items","ChipItem[]",true,{},"[]"}, rules, {"defaultValue","selection",true}}},
  {"ChipItem", {{"value","string"}, {"label","string"}, {"icon","Icon",true}, {"disabled","boolean",true}}},
  {"OptionCards", {name, {"type","string",true,"single|multiple",R"("single")"},
                   {"items","OptionCard[]",true,{},"[]"}, rules, {"defaultValue","selection",true}}},
  {"OptionCard", {{"value","string"}, {"title","string"}, {"subtitle","string",true},
                  {"topContent","topContent",true}, {"disabled","boolean",true}}},
  {"Buttons", {{"buttons", "Button[]"}, direction}},
  {"Button", {{"label", "string"}, {"action", "action", true},
              {"variant", "string", true, "primary|secondary|tertiary"},
              {"type", "string", true, "normal|destructive"},
              {"size", "string", true, "extra-small|small|medium|large"}}},
  {"IconButton", {name, {"icon","Icon"}, {"action","action",true},
                  {"variant","string",true,"primary|secondary|tertiary"},
                  {"size","string",true,"extra-small|small|medium|large"},
                  {"shape","string",true,"square|circle"}}}
};

// The runtime keeps the full positional contract. Markdown exposes only
// renderable components. A null slot keeps a later argument (e.g. card gap)
// in the same position in the prompt, reference parser and native decoder.
const std::vector<ReactSignature>& exported_signatures(bool display_only) {
  if (!display_only) return signatures;
  static const auto display = [] {
    std::vector<ReactSignature> result;
    for (const auto& entry : signatures) {
      const auto name = entry.name;
      if (interactive_react_component(name) || name == "SelectItem" || name == "RadioItem" ||
          name == "CheckBoxItem" || name == "SwitchItem" || name == "ChipItem" || name == "OptionCard") continue;
      result.push_back(entry);
      auto& props = result.back().props;
      if (name == "ListItem") props.resize(3); // omit trailing actionLabel and action
      for (auto& prop : props) {
        if (prop.type == "action") prop.type = "null";
        if (prop.type == "footer") prop.type = "priceFooter";
        if (name == "Col" && prop.choices == "string|number|action") prop.choices = "string|number";
      }
    }
    return result;
  }();
  return display;
}

std::string component_ref(std::string_view type) {
  return R"({"$ref":"#/$defs/)" + std::string(type) + R"("})";
}

Value::Array options(std::string_view choices) {
  Value::Array out;
  while (!choices.empty()) {
    auto i = choices.find('|');
    out.emplace_back(choices.substr(0, i));
    if (i == choices.npos) break;
    choices.remove_prefix(i + 1);
  }
  return out;
}

std::string schema_type(std::string_view type, const NativeComponents* components = nullptr) {
  if (auto pos = type.find('|'); pos != type.npos) {
    std::string out = R"({"anyOf":[)";
    do {
      out += schema_type(type.substr(0,pos)) + ",";
      type.remove_prefix(pos + 1);
      pos = type.find('|');
    } while (pos != type.npos);
    return out + schema_type(type) + "]}";
  }
  if (type == "stringOrTag") return schema_type("string|Tag");
  if (type == "topContent") return schema_type("Icon|Image");
  if (type == "spacing") return R"({"type":["number","string"]})";
  if (type == "footer") return R"({"type":"object","properties":{"price":)" +
      schema_type("BoldText|MetricIndicatorWithStrikethrough") + R"(,"button":)" + component_ref("Button") + "}}";
  if (type == "priceFooter") return R"({"type":"object","properties":{"price":)" +
      schema_type("BoldText|MetricIndicatorWithStrikethrough") + R"(},"additionalProperties":false})";
  if (type == "action") return component_ref("ActionExpression");
  if (type == "field") {
    auto fields = R"({"anyOf":[)" + component_ref("Input") + "," + component_ref("TextArea") + "," + component_ref("Select") +
        "," + component_ref("RadioGroup") + "," + component_ref("CheckBoxGroup") + "," + component_ref("SwitchGroup") +
        "," + component_ref("Slider") + "," + component_ref("Chips") + "," + component_ref("OptionCards") + "," + component_ref("DatePicker");
    if (components) for (const auto& [alias, spec] : *components)
      if (spec->field()) fields += "," + component_ref(alias);
    return fields + "]}";
  }
  if (type == "Button[]" && components) {
    std::string extra;
    for (const auto& [alias, spec] : *components)
      if (spec->native == "button") extra += "," + component_ref(alias);
    if (!extra.empty()) return R"({"type":"array","items":{"anyOf":[)" + component_ref("Button") + extra + "]}}";
  }
  if (type == "selection") return R"({"anyOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]})";
  if (type == "children") return R"({"type":"array","items":{}})";
  if (type == "rules") {
    return R"({"type":"object","properties":{"required":{"type":"boolean"},"minLength":{"type":"number"},"maxLength":{"type":"number"},"min":{"type":"number"},"max":{"type":"number"},"numeric":{"type":"boolean"},"email":{"type":"boolean"},"url":{"type":"boolean"}},"additionalProperties":false})";
  }
  if (type == "binding") type = "string";
  if (type == "any") return "{}";
  if (type == "number?") return R"({"type":["number","null"]})";
  if (type.size() >= 2 && type.substr(type.size() - 2) == "[]")
    return R"({"type":"array","items":)" + schema_type(type.substr(0, type.size() - 2)) + "}";
  if (react_component_name(type)) return component_ref(type);
  return R"({"type":)" + Value(type).dump() + "}";
}
} // namespace

const ReactSignature* react_signature(std::string_view key) {
  for (const auto& entry : signatures)
    if (entry.name == key) return &entry;
  return nullptr;
}

bool react_component_name(std::string_view key) { return react_signature(key) != nullptr; }

bool react_choice(std::string_view choices, std::string_view value) {
  while (!choices.empty()) {
    auto i = choices.find('|');
    if (choices.substr(0, i) == value) return true;
    if (i == choices.npos) break;
    choices.remove_prefix(i + 1);
  }
  return false;
}

void add_react_schema(ComponentSchema& schema, const NativeComponents& components, bool display_only) {
  if (!display_only) schema.definitions = R"("ActionExpression":{})";
  for (const auto& entry : exported_signatures(display_only)) {
    std::string defs = R"({"type":"object","properties":{)";
    Value::Array mandatory;
    for (const auto& p : entry.props) {
      if (&p != &entry.props.front()) defs += ",";
      auto field = schema_type(p.type, &components);
      if (!p.choices.empty()) {
        field.pop_back();
        field += R"(,"enum":)" + Value(options(p.choices)).dump() + "}";
      }
      if (p.default_json) {
        field.pop_back();
        field += std::string(R"(,"default":)") + p.default_json + "}";
      }
      if (!p.optional || p.default_json) mandatory.emplace_back(p.name);
      defs += Value(p.name).dump() + ":" + field;
    }
    defs += R"(},"additionalProperties":false)";
    if (!mandatory.empty()) defs += R"(,"required":)" + Value(std::move(mandatory)).dump();
    schema.add(entry.name, defs + "}");
  }
}

std::string react_signatures(bool display_only) {
  std::string prompt;
  for (const auto& entry : exported_signatures(display_only)) {
    prompt += std::string(entry.name) + "(";
    for (const auto& p : entry.props) {
      if (&p != &entry.props.front()) prompt += ", ";
      prompt += std::string(p.name) + (p.optional ? "?: " : ": ");
      if (!p.choices.empty()) prompt += Value(options(p.choices)).dump();
      else if (p.type == "binding") prompt += "$binding<string>";
      else prompt += p.type;
      if (p.default_json) prompt += std::string(" = ") + p.default_json;
    }
    prompt += ")\n";
  }
  prompt +=
      "Use Stack for layout, Card([children]) for groups and TextContent for text. "
      "For streaming reports define the components first, then emit one named array of literal records. "
      "Use the same record fields for the chart, table and summaries. "
      "Use Table([Col(\"Name\", rows.name),Col(\"Score\", rows.score, \"number\")]) for data. "
      "For up to 8 records use Tabs(@Each(rows,\"r\",TabItem(r.id,r.name,[Label(r.note)]))) "
      "or Accordion with AccordionItem. Use stable unique string keys so selection follows a sorted record. "
      "Chart labels are strings. Pass equally sized numbers to Series with null for gaps. ";
  if (display_only) return prompt + "Use only price in a card footer. ";
  return prompt +
      "In a small table use Col(\"Edit\", @Each(rows, \"r\", Button(\"Edit\", @Set($id, r.id))), \"action\") "
      "for one button per row. Limit interactive tables to 15 rows and 64 controls including cells. "
      "Use simple field names, bind inputs directly to declared $variables, and name buttons. "
      "Use FormControl(label, input) to label a field. Use RadioItem(label, description, value) for RadioGroup. "
      "Bind CheckBoxGroup and SwitchGroup to objects of booleans. Slider uses one or two numbers in an array. "
      "Chips and OptionCards store a local string or ordered array of strings. "
      "For streaming choices, emit complete item calls in the items array, one at a time. "
      "Use YYYY-MM-DD for DatePicker or {from,to} for range. "
      "EditableTable(name, [{key,header,type}], [{id,values}]) allows up to 6 columns and 64 editable cells. "
      "Rules support required, minLength, maxLength, min, max, numeric, email and url. ";
}
} // namespace openui::detail
