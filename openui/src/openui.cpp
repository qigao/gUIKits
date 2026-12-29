#include "openui_react.h"
#include "openui_native.h"
#include "openui_values.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace openui {
namespace {
using namespace detail::openui_values;

void require(bool ok, const char* why) {
  if (!ok) throw std::invalid_argument(why);
}

using detail::Expr;
using detail::Kind;
using detail::Missing;

struct Delimiters {
  int nesting = 0;
  bool quoted = false, escaped = false;
  void push(char c) {
    if (escaped) { escaped = false; return; }
    if (quoted && c == '\\') { escaped = true; return; }
    if (c == '"') quoted = !quoted;
    if (quoted) return;
    if (c == '(' || c == '[' || c == '{') ++nesting;
    if (c == ')' || c == ']' || c == '}') --nesting;
  }
};

struct Line {
  std::string_view text;
  size_t pos = 0, nodes = 0;
  const detail::NativeComponents* extensions = nullptr;
  size_t chart_boundary = 0;
  size_t* diagram_quote = nullptr;
  // Only display drafts may end inside a container, visible string, or
  // data array. Each inline point/cell still needs a complete expression.
  enum class Mode { Strict, Component, Children, Pages, Text, Diagram, DataItems, DataCall, Values,
                    Chart, Option, Series, Dataset, ChartRows };
  static bool chart_container(Mode mode) {
    return mode == Mode::Option || mode == Mode::Series || mode == Mode::Dataset;
  }
  // Only the path from an admitted Chart to series.data or dataset.source
  // can close early. Axes, styling, arbitrary nested objects and individual
  // records retain strict syntax. Support both singleton and array options.
  Mode chart_argument(const Expr& parent, Mode mode, char next) const {
    if (parent.kind == Kind::Call && parent.args.empty() && next == '{') {
      if (mode == Mode::Chart) return Mode::Option;
      if (mode == Mode::Component && extensions) {
        const auto* spec = detail::registered_component(*extensions,parent.name);
        if (spec && spec->native == "chart") return Mode::Option;
      }
    }
    if (!chart_container(mode) || (next != '[' && next != '{')) return Mode::Strict;
    if (parent.kind == Kind::Array) return next == '{' ? mode : Mode::Strict;
    if (parent.kind != Kind::Object) return Mode::Strict;
    const auto& key = parent.keys.back();
    auto has = [&](std::string_view k) {
      return std::find(parent.keys.begin(), parent.keys.end(), k) != parent.keys.end();
    };
    if (mode == Mode::Option) {
      if (key == "series") return Mode::Series;
      if (key == "dataset" && has("series")) return Mode::Dataset;
    }
    if (next == '[' && ((mode == Mode::Series && key == "data" && has("type")) ||
                        (mode == Mode::Dataset && key == "source"))) return Mode::ChartRows;
    return Mode::Strict;
  }
  static bool heading(std::string_view name) { return name == "CardHeader" || name == "InlineHeader"; }
  static bool prose(std::string_view name) {
    return heading(name) || name == "TextContent" || name == "Label" || name == "Tag" ||
           name == "MarkDownRenderer" || name == "CodeBlock";
  }
  static bool option_item(std::string_view name) {
    return name == "SelectItem" || name == "RadioItem" || name == "CheckBoxItem" ||
           name == "SwitchItem" || name == "ChipItem" || name == "OptionCard" || name == "StepsItem";
  }
  Mode array_mode(const Expr& call, Mode mode) const {
    if (mode == Mode::DataCall && call.args.size() == 1 &&
        (call.name == "Col" || call.name == "Series" || call.name == "ScatterSeries")) return Mode::Values;
    if (mode != Mode::Component) return Mode::Strict;
    if (extensions) {
      if (const auto* native = detail::registered_component(*extensions, call.name)) {
        if (call.args.size() >= native->props.size()) return Mode::Strict;
        const auto& prop = native->props[call.args.size()];
        if (std::string_view(prop.type) == "children") return Mode::Children;
        const std::string_view key(prop.key);
        if (key == "rows" || key == "items" || key == "options") return Mode::Values;
      }
    }
    const auto* spec = detail::react_signature(call.name);
    if (!spec || call.args.size() >= spec->props.size()) return Mode::Strict;
    const auto type = spec->props[call.args.size()].type;
    if (type == "children[]") return Mode::Pages;
    if (type == "children" || type == "Button[]" || type == "FormControl[]" ||
        type == "TabItem[]" || type == "AccordionItem[]" || type == "ListItem[]" ||
        type.find("CardItem[]") != type.npos) return Mode::Children;
    if (type.size() > 2 && type.substr(type.size() - 2) == "[]" &&
        option_item(type.substr(0, type.size() - 2))) return Mode::DataItems;
    if (type == "Col[]" || type == "Series[]" || type == "ScatterSeries[]") return Mode::DataItems;
    if ((type == "number[]" && call.name != "Slider") ||
        (type == "string[]" && call.name == "TagBlock") ||
        (type == "object[]" && (call.name == "EntityList" || call.name == "ImageGallery")))
      return Mode::Values;
    return Mode::Strict;
  }
  char peek() {
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n')) ++pos;
    return pos == text.size() ? 0 : text[pos];
  }
  bool eat(char c) {
    if (peek() != c) return false;
    ++pos;
    return true;
  }
  static bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static bool starts_assignment(std::string_view text) {
    Line line{text};
    line.eat('$');
    if (!alpha(line.peek())) return false;
    while (line.pos < text.size()) {
      const char c = text[line.pos];
      if (!alpha(c) && !digit(c) && c != '_') break;
      ++line.pos;
    }
    return line.eat('=') && line.peek() != '=';
  }
  std::string name() {
    require(alpha(peek()), "Expected identifier");
    auto start = pos++;
    while (pos < text.size() && (alpha(text[pos]) || digit(text[pos]) || text[pos] == '_')) ++pos;
    require(pos - start <= 64, "Identifier too long");
    return std::string(text.substr(start, pos - start));
  }
  std::string token(bool text_preview = false) {
    auto start = pos;
    if (eat('"')) {
      bool closed = false;
      while (pos < text.size()) {
        char c = text[pos++];
        if (c == '"') { closed = true; break; }
        if (c == '\\' && text_preview) {
          // Truncate only the display copy. An incomplete escape or high
          // surrogate must not hide the preceding valid text in this batch.
          const auto escape = text.substr(pos);
          const bool high = escape.size() >= 3 && (escape[1] == 'd' || escape[1] == 'D') &&
              (escape[2] == '8' || escape[2] == '9' || escape[2] == 'a' || escape[2] == 'A' ||
               escape[2] == 'b' || escape[2] == 'B');
          if (escape.empty() || (escape[0] == 'u' && escape.size() < (high ? 11u : 5u))) {
            text = text.substr(0, --pos);
            break;
          }
        }
        if (c == '\\' && pos < text.size()) ++pos;
      }
      if (!closed && text_preview) {
        // The streaming parser trims trailing source whitespace before
        // auto-closing. Retain escaped spaces and all bytes in the real input.
        while (pos > start + 1 && text[pos - 1] == ' ') --pos;
        text = text.substr(0, pos);
        // Still reject invalid escapes and control characters.
        return dump(parse(std::string(text.substr(start)) + '"').get());
      }
    } else {
      while (pos < text.size() && digit(text[pos])) ++pos;
      if (pos < text.size() && text[pos] == '.') {
        ++pos;
        while (pos < text.size() && digit(text[pos])) ++pos;
      }
      if (pos < text.size() && (text[pos] == 'e' || text[pos] == 'E')) {
        ++pos;
        if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) ++pos;
        while (pos < text.size() && digit(text[pos])) ++pos;
      }
    }
    auto literal = text.substr(start, pos - start);
    auto value = parse(literal);
    if (json_type(value.get()) == JSON_NUMBER)
      require(std::isfinite(json_number(value.get())), "Nonfinite number");
    return dump(value.get());
  }
  // Only a literal first argument of a registered diagram can stream as lines.
  // Keep the real program intact, including escapes and the uncommitted tail.
  bool diagram_prefix(Expr& out) {
    if (diagram_quote) *diagram_quote = pos + 1;
    size_t boundary = 0;
    for (size_t i = pos + 1; i < text.size(); ++i) {
      if (text[i] == '"') {
        if (text.find_first_not_of(" \r\n\t", i + 1) != text.npos) return false;
        break;
      }
      if (text[i] != '\\') continue;
      if (++i == text.size()) break;
      if (text[i] == 'n') boundary = i + 1;
      if (text[i] == 'u' && (text.substr(i,5) == "u000a" || text.substr(i,5) == "u000A"))
        boundary = i + 5;
    }
    if (!boundary) return false;
    auto literal = std::string(text.substr(pos, boundary - pos)) + '"';
    const auto body = string_value(parse(literal).get());
    const auto first = body.find_first_not_of(" \r\n\t");
    const auto header = body.find('\n', first);
    if (header == body.npos || body.find_first_not_of(" \r\n\t", header + 1) == body.npos) return false;
    out.args.push_back({Kind::Literal, std::move(literal)});
    out.diagram_draft = true;
    text = text.substr(0, boundary);
    pos = boundary;
    return true;
  }
  void sequence(Expr& out, char end, size_t depth, Mode mode) {
    if (eat(end)) return;
    const bool children = mode == Mode::Children && out.kind == Kind::Array;
    const bool pages = mode == Mode::Pages && out.kind == Kind::Array;
    const bool component = mode == Mode::Component && out.kind == Kind::Call;
    if (out.kind == Kind::Call && peek() == '"') {
      const auto* spec = component && extensions ? detail::registered_component(*extensions,out.name) : nullptr;
      if ((mode == Mode::Diagram || (spec && detail::is_diagram_type(spec->native))) && diagram_prefix(out))
        return;
    }
    const bool data_items = mode == Mode::DataItems && out.kind == Kind::Array;
    const bool values = (mode == Mode::Values || mode == Mode::ChartRows) && out.kind == Kind::Array;
    bool can_stop = false;
    do {
      if (can_stop && !peek()) return;
      if (out.kind == Kind::Object) {
        const auto key = peek() == '"' ? string_value(parse(token()).get()) : name();
        require(std::find(out.keys.begin(), out.keys.end(), key) == out.keys.end(), "Duplicate key");
        out.keys.push_back(key);
        require(eat(':'), "Expected colon");
      }
      Mode argument = mode == Mode::Strict ? Mode::Strict : chart_argument(out,mode,peek());
      if (pages && peek() == '[') argument = Mode::Children;
      if (children) argument = Mode::Component;
      if (data_items) argument = Mode::DataCall;
      if ((component || mode == Mode::DataCall) && peek() == '[') argument = array_mode(out, mode);
      if (component && out.args.size() == 1 && (out.name == "FormControl" || out.name == "Form"))
        argument = Mode::Component;
      if (component && prose(out.name) && peek() == '"' && (out.name == "CodeBlock" ? out.args.size() == 1 :
          out.args.empty() || (heading(out.name) && out.args.size() == 1))) argument = Mode::Text;
      const auto start = pos;
      try {
        auto item = expression(depth + 1, 0, argument);
        // A name can grow into a different reference. A number such as
        // "1" can still become "12.5" or "1e-3". Wait for its separator.
        if ((children || data_items) && !peek() && item.kind != Kind::Call)
          throw std::invalid_argument("Partial reference");
        if (values && peek() != ',' && peek() != end) throw std::invalid_argument("Partial data value");
        if (mode == Mode::ChartRows) {
          require(data_only(item), "Expected literal chart row");
          chart_boundary = pos + 1;
        }
        can_stop = children || pages || data_items || values || (argument == Mode::Text && item.kind == Kind::Literal) ||
                   ((argument == Mode::ChartRows || chart_container(argument)) && chart_boundary > start) ||
                   (argument == Mode::Component && item.kind == Kind::Call) ||
                   ((argument == Mode::Children || argument == Mode::Pages ||
                     argument == Mode::DataItems || argument == Mode::Values) &&
                    item.kind == Kind::Array);
        out.args.push_back(std::move(item));
      } catch (const std::invalid_argument&) {
        if ((!children && !pages && !data_items && !values) || out.args.empty()) throw;
        // Keep completed siblings when a chunk ends inside the next child.
        text = text.substr(0, start);
        pos = start;
        return;
      }
    } while (eat(','));
    if (can_stop && !peek()) return;
    require(eat(end), "Missing closing delimiter");
  }
  Expr expression(size_t depth = 0, int minimum = 0, Mode mode = Mode::Strict) {
    require(depth < 32 && ++nodes <= 8192, "Expression limit");
    auto c = peek();
    Expr out{Kind::Literal};
    if (c == '"' || digit(c)) out.name = token(mode == Mode::Text);
    else if (eat('[')) { out.kind = Kind::Array; sequence(out, ']', depth, mode); }
    else if (eat('{')) {
      out.kind = Kind::Object;
      sequence(out, '}', depth, chart_container(mode) ? mode : Mode::Strict);
    }
    else if (eat('(')) { out = expression(depth + 1); require(eat(')'), "Expected )"); }
    else if (eat('!') || eat('-')) {
      out = {Kind::Unary, std::string(1, c)};
      out.args.push_back(expression(depth + 1, 7));
    } else {
      const bool prefix = eat('@') || eat('$');
      out.name = (prefix ? std::string(1, c) : std::string{}) + name();
      if (eat('(')) { out.kind = Kind::Call; sequence(out, ')', depth, mode); }
      else if (out.name != "true" && out.name != "false" && out.name != "null") out.kind = Kind::Ref;
    }
    static const std::pair<std::string_view, int> ops[] = {
      {"||",1},{"&&",2},{"==",3},{"!=",3},{"<=",4},{">=",4},{"<",4},{">",4},
      {"+",5},{"-",5},{"*",6},{"/",6},{"%",6}};
    for (size_t chain = 0;; ++chain) {
      require(chain < 32, "Operator chain too long");
      if (eat('.')) {
        Expr access{Kind::Member};
        if (digit(peek())) {
          // matrix.0 projects the first column. matrix[0] selects a row.
          const auto start = pos++;
          while (pos < text.size() && digit(text[pos])) ++pos;
          require(pos - start <= 64, "Member name too long");
          access.name = text.substr(start, pos - start);
        } else access.name = name();
        access.args.push_back(std::move(out));
        out = std::move(access);
        continue;
      }
      if (eat('[')) {
        Expr access{Kind::Index};
        access.args.push_back(std::move(out));
        access.args.push_back(expression(depth + 1));
        require(eat(']'), "Expected index closing bracket");
        out = std::move(access);
        continue;
      }
      if (minimum == 0 && eat('?')) {
        Expr choice{Kind::Conditional};
        choice.args.push_back(std::move(out));
        choice.args.push_back(expression(depth + 1));
        require(eat(':'), "Expected :");
        choice.args.push_back(expression(depth + 1));
        return choice;
      }
      auto op = std::find_if(std::begin(ops), std::end(ops), [&](auto item) {
        return item.second >= minimum && text.substr(pos, item.first.size()) == item.first;
      });
      if (op == std::end(ops)) return out;
      pos += op->first.size();
      Expr bin{Kind::Binary, std::string(op->first)};
      bin.args.push_back(std::move(out));
      bin.args.push_back(expression(depth + 1, op->second + 1));
      out = std::move(bin);
    }
  }

  static bool data_only(const Expr& e) {
    if (e.kind == Kind::Literal) return true;
    if (e.kind == Kind::Unary && e.name == "-") return e.args[0].kind == Kind::Literal;
    // Literal option constructors are data. In particular, never run
    // functions or create actions while scanning a pending definition.
    return (e.kind == Kind::Array || e.kind == Kind::Object ||
            (e.kind == Kind::Call && option_item(e.name))) &&
           std::all_of(e.args.begin(), e.args.end(), data_only);
  }
};

struct EvaluationScope {
  bool& evaluating;
  explicit EvaluationScope(bool& flag) : evaluating(flag) { evaluating = true; }
  ~EvaluationScope() { evaluating = false; }
};
} // namespace

bool detail::openui_identifier(std::string_view name) {
  return !name.empty() && name.size() <= 64 && Line::alpha(name.front()) &&
         std::all_of(name.begin(), name.end(), [](char c) {
           return Line::alpha(c) || Line::digit(c) || c == '_';
         });
}

bool detail::openui_function_name(std::string_view name, OpenUILibrary profile) {
  static constexpr std::string_view reserved[] = {
    "Query", "Mutation", "Action", "Set", "Reset", "Run", "ToAssistant", "OpenUrl",
    "Each", "Count", "First", "Last", "Sum", "Avg", "Min", "Max", "Sort", "Filter",
    "Round", "Abs", "Floor", "Ceil", "true", "false", "null"
  };
  return openui_identifier(name) &&
         std::find(std::begin(reserved), std::end(reserved), name) == std::end(reserved) &&
         (profile == OpenUILibrary::ReactUI ? !react_component_name(name) : !native_signature(name));
}


std::string detail::program_prompt(bool edit, bool url_events, OpenUILibrary profile,
                                   const NativeComponents& components, AgentProtocol protocol) {
  const bool markdown = protocol == AgentProtocol::OpenUIMarkdown;
  const bool message = protocol == AgentProtocol::OpenUIMessage;
  std::string prompt;
  if (markdown) {
    prompt = "Respond in Markdown. Use prose, Unicode emoji and tables where helpful. "
        "Put each OpenUI Lang program in its own top-level fenced block, starting with ```openui on a line "
        "and ending with ``` on a line. Keep the prose outside the block. "
        "Each block is a separate display-only program. Use unique component IDs across the response. "
        "For a standalone plot you can use a ```gcharts fence with a JSON option object. "
        "For standalone diagrams use ```mermaid, ```dot or ```infographic fences. "
        "Inside OpenUI put one assignment per line. ";
  } else if (message && !edit) {
    prompt = "Start the response with ]]>openui:content on its own line, followed by an OpenUI Lang program, "
        "one assignment per line. End with ]]>openui:end on its own line. Omit stored context. ";
  } else {
    prompt = "Emit raw OpenUI Lang, one assignment per line. ";
  }
  prompt += edit && !markdown ?
      "Edit the previous program. Emit only changed or new assignments. Reuse stable statement names. "
      "To add or remove children, replace the parent assignment. Delete a statement with name = null. "
      "Keep root valid and preserve existing $variables unless asked to change them. " :
      "Start with root = Stack([a,b]). Define each referenced name once. ";
  prompt += "Use positional arguments and null for skipped options. "
      "Use only these components:\n";
  if (profile == OpenUILibrary::ReactUI) prompt += react_signatures(markdown);
  prompt += native_signatures(profile, components, markdown);
  if (profile == OpenUILibrary::Native || std::any_of(components.begin(), components.end(),
      [](const auto& entry) { return is_diagram_type(entry.second->native); }))
    prompt += "For diagrams pass source as one quoted string without code fences. Use \\n between "
              "lines and put each edge or item on its own line for streaming previews. ";
  if (profile == OpenUILibrary::Native) prompt +=
      "children are arrays of components. Progress is 0..100. Badge colors: neutral, blue, green, yellow, red. "
      "Table uses string columns and rows of strings. List and Tree take {key,text} items. ";
  if (!markdown && profile == OpenUILibrary::Native) prompt +=
      "Chart takes an ECharts option with series. For a regional plot use geo:{map:\"world\"} and a "
      "scatter series with coordinateSystem:\"geo\" and data:[{name:\"Singapore\",value:46}]. "
      "Use registered region names for regional metrics. Give fields and buttons unique statement names. "
      "Pass a declared $variable directly for each binding. Select takes {key,text} options, value is a key. ";
  if ((!markdown && profile == OpenUILibrary::Native) || std::any_of(components.begin(), components.end(),
      [](const auto& entry) { return entry.second->native == "chart"; }))
    prompt += "For inline gCharts streaming, put type before data and series before dataset. "
              "For shared records, define the named array last. ";
  prompt +=
      "Array functions: @Count, @First, @Last, @Sum, @Avg, @Min, @Max. Use rows.field for a column, "
      "rows.length for its count, rows[$index].field for one row and record[\"field name\"] for a key. "
      "Use @Filter(rows, \"field\", op, value) with ==, !=, >, <, >=, <= or contains. "
      "Use @Sort(rows, \"field\", \"asc\" or \"desc\"). Map with @Each(rows, \"r\", [r.name, \"\" + r.value]). "
      "Use @Round(value, decimals?), @Abs, @Floor or @Ceil on numbers or lists. ";
  if (markdown)
    return prompt + "Keep OpenUI self-contained. Omit user inputs, actions, tool calls, scripts and external assets.";
  prompt +=
      "Use @Set($var, value), @Reset($a, $b), @Run(request), or @ToAssistant(message, context?). "
      "Use a string message and only the relevant JSON data for context. "
      "Combine up to 16 steps using Action([...]). Buttons may share a named action. "
      "Use Query(tool, args, fallback, refreshSeconds?) or Mutation(tool, args) only for host-specified tools. "
      "Omit refreshSeconds for a single read. Positive values request periodic reads. "
      "Assign requests to regular names without $. Mutation.status is idle, loading, success or error. "
      "Use result.data for a successful mutation and result.error on failure. ";
  return prompt + (url_events ? "Propose a link with @OpenUrl(url) for host review. No Markdown or scripts."
                              : "No Markdown, scripts or URLs.");
}

std::string openui_prompt(OpenUILibrary profile) { return detail::program_prompt(false, false, profile); }
std::string openui_edit_prompt(OpenUILibrary profile) { return detail::program_prompt(true, false, profile); }

namespace detail {
using LoopValues = std::vector<std::pair<std::string, std::string>>;
struct Step {
  OpenUIAction action;
  std::shared_ptr<const Expr> argument;
  std::shared_ptr<const LoopValues> row;
};
using Plan = std::vector<Step>;

struct OpenUIProgram {
  size_t offset = 0, scanned = 0, lines = 0, statements = 0;
  size_t line_start = 0, statement_line = 1;
  size_t preview_end = 0;
  int nesting = 0;
  bool overflow = false;
  struct Definition { Expr expr; std::string source; };
  std::map<std::string, Definition> defs;
  std::vector<std::string> order, errors;
  std::map<std::string, std::string> state;
  LocalFields fields;
  struct Result {
    OpenUIRequest::Kind kind;
    std::string tool, arguments, json;
    bool mutation_state = false;
    bool matches(const OpenUIRequest& request) const {
      // A successful form submission survives the subsequent @Reset of
      // its inputs. A read and a raw host reply are tied to exact arguments.
      return kind == request.kind && tool == request.tool &&
             (mutation_state || arguments == request.arguments);
    }
  };
  std::map<std::string, Result> results;
  std::map<std::string, Plan> plans;
  // Copy the original steps across pauses, even if a conditional hides
  // the button. Only resume may advance this continuation.
  Plan running;
  std::string running_form;
  std::vector<std::string> running_variables;
  gUIkits::JsonValue::Object running_item;
  size_t cursor = 0;
  std::optional<OpenUIEffect> effect;

  // Temporary display data is separate from definitions, $state, and
  // action plans. The strict parser always consumes the original bytes.
  struct Draft {
    std::string id;
    Expr expr;
    size_t scanned = 0, nodes = 1;
    Delimiters delimiters;
    std::string record;
    bool stopped = false;
    // Session thread only. This prefix dies with the pending definition,
    // on the first non-flat row or when the 64 KiB encoding limit is hit.
    // Encode a row once in O(row bytes) time, O(total encoded bytes) space.
    struct FlatRecords {
      std::string json = "[";
      size_t cells = 0, expanded = 0;

      bool append(const Expr& row) {
        if (row.kind != Kind::Object) return false;
        std::string object = "{";
        for (size_t i = 0; i < row.args.size(); ++i) {
          const auto& item = row.args[i];
          if (item.kind != Kind::Literal) return false;
          if (i) object += ',';
          object += quote(row.keys[i]);
          object += ':';
          object += item.name;
          ++cells;
          expanded += item.name.size();
        }
        object += '}';
        // Include the separator and the final ']' supplied by evaluate().
        if (object.size() + (json.size() > 1 ? 1u : 0u) >= limit - json.size()) return false;
        expanded += object.size();
        append_item(json,object);
        return true;
      }
    };
    std::optional<FlatRecords> flat;

    // Plain scalar cells already hold the exact JSON produced by token().
    // Read a column in O(fields + output bytes) time and O(output bytes)
    // space, without reparsing every row for each view of the same data.
    std::string column(const std::string& key) const {
      if (key == "length") return std::to_string(expr.args.size());
      std::string list = "[";
      for (const auto& row : expr.args) {
        auto it = std::find(row.keys.begin(), row.keys.end(), key);
        if (it == row.keys.end()) append_item(list,"null");
        else append_item(list,row.args[static_cast<size_t>(it - row.keys.begin())].name);
      }
      return list + "]";
    }

    // A record can span transport lines. Scan new bytes once and parse
    // only the item ending at an outer comma or ]. Nested separators and
    // partial numbers stay buffered. No expression or callback is run here.
    bool append_rows(std::string_view body, std::string_view tail) {
      const auto before = expr.args.size();
      while (!stopped && scanned < body.size() + tail.size()) {
        const char c = scanned < body.size() ? body[scanned] : tail[scanned - body.size()];
        ++scanned;
        if (delimiters.quoted || delimiters.nesting || (c != ',' && c != ']')) {
          delimiters.push(c);
          record.push_back(c);
          if (delimiters.nesting < 0 || delimiters.nesting >= 32) stopped = true;
          continue;
        }
        stopped = c == ']';
        try {
          Line item{record, 0, nodes};
          if (!item.peek() || record.find('\0') != record.npos ||
              !vstr_utf8_valid(vstr_from_buf(record.data(), record.size()))) {
            stopped = true;
            break;
          }
          auto row = item.expression(1);
          if (item.peek() || !Line::data_only(row)) { stopped = true; break; }
          if (flat && !flat->append(row)) flat.reset();
          nodes = item.nodes;
          expr.args.push_back(std::move(row));
          record.clear();
        } catch (const std::invalid_argument&) {
          stopped = true;
        }
      }
      return expr.args.size() != before;
    }
  };
  std::optional<Draft> pending_definition;
  struct PreviewCursor {
    size_t scanned = 0, next = 0, quote_start = 0;
    size_t diagram_quote = 0, unicode_end = 0;
    Delimiters delimiters;
    bool closed = false;

    // A display snapshot contains an immutable component tree and possibly
    // a parsed Markdown document. Batch long prefixes even if the caller
    // flushes one byte at a time. For a known diagram literal only a line
    // boundary or closing delimiter can change the visible prefix.
    bool ready(std::string_view body, std::string_view tail) {
      const auto size = body.size() + tail.size();
      if (scanned >= size) return false;
      bool closing = false;
      while (scanned < size) {
        const auto c = scanned < body.size() ? body[scanned] : tail[scanned - body.size()];
        ++scanned;
        const bool quoted = delimiters.quoted;
        if (quoted && quote_start == diagram_quote) {
          if (delimiters.escaped && c == 'u') unicode_end = scanned + 4;
          if ((delimiters.escaped && c == 'n') || (scanned == unicode_end && (c == 'a' || c == 'A')))
            closing = true; // diagram_prefix checks the exact escape
        }
        delimiters.push(c);
        if (!quoted && delimiters.quoted) quote_start = scanned;
        if (quoted && !delimiters.quoted && scanned - quote_start >= 1024) closing = true;
        if (c == ')' && !delimiters.quoted) {
          if (diagram_quote && diagram_quote == quote_start) closing = true;
          if (!closed && !delimiters.nesting) closed = closing = true;
        }
      }
      if (!closing && (size < next || (delimiters.quoted && quote_start == diagram_quote))) return false;
      next = size + (size < 1024 ? 1 : std::min<size_t>(512, size / 64));
      return true;
    }
  } preview_cursor;

  const Draft* preview(std::string_view content, const NativeComponents& extensions,
                       std::string_view tail = {}, bool components = true) {
    if (statements >= 256 || overflow || offset > content.size() || content.size() > limit ||
        tail.size() > limit - content.size()) return nullptr;
    auto body = content.substr(offset);
    if (pending_definition && pending_definition->expr.kind == Kind::Array)
      return pending_definition->append_rows(body, tail) ? &*pending_definition : nullptr;
    if (!preview_cursor.ready(body, tail)) return nullptr;
    auto bytes = body.empty() ? tail : body;
    std::string joined;
    if (!body.empty() && !tail.empty()) {
      joined.assign(body).append(tail);
      bytes = joined;
    }
    Line line{bytes};
    line.extensions = &extensions;
    line.diagram_quote = &preview_cursor.diagram_quote;
    if (!Line::alpha(line.peek()) || !Line::starts_assignment(bytes)) return nullptr;
    try {
      auto id = line.name();
      if (defs.count(id) || (id != "root" && !defs.count("root")) || !line.eat('=')) return nullptr;
      const auto first = line.peek();
      const auto start = line.pos;
      if (first == '[' && id != "root") {
        auto& draft = pending_definition.emplace(Draft{std::move(id), Expr{Kind::Array}, start + 1});
        draft.flat.emplace();
        return draft.append_rows(body, tail) ? &draft : nullptr;
      }
      if (!Line::alpha(first)) return nullptr;
      auto name = line.name();
      if (!line.eat('(')) return nullptr;
      const auto* native = components ? registered_component(extensions,name) : native_signature(name);
      const bool chart = native && native->native == "chart";
      const bool diagram = native && is_diagram_type(native->native);
      if (!chart && !diagram && (!components || (!native && !react_component_name(name)))) return nullptr;
      if (bytes.find('\0') != bytes.npos) return nullptr;
      const auto invalid = vstr_utf8_invalid_offset(vstr_from_buf(bytes.data(), bytes.size()));
      if (invalid != VSTR_NPOS) {
        if (!preview_cursor.delimiters.quoted || bytes.size() - invalid > 3) return nullptr;
        line.text = bytes.substr(0, invalid);
      }
      line.pos = start;
      const auto mode = chart ? Line::Mode::Chart : diagram ? Line::Mode::Diagram : Line::Mode::Component;
      auto expr = line.expression(0, 0, mode);
      const auto boundary = chart ? line.chart_boundary : line.pos;
      if (!boundary || line.peek() || expr.kind != Kind::Call || boundary + offset <= preview_end) return nullptr;
      preview_end = boundary + offset;
      return &pending_definition.emplace(Draft{std::move(id), std::move(expr)});
    } catch (const std::invalid_argument&) {
      return nullptr;
    }
  }

  void accept_statement(std::string_view bytes, bool editing) {
    pending_definition.reset();
    preview_cursor = {};
    Line line{bytes};
    if (!line.peek()) return;
    const auto start = line.pos;
    overflow = ++statements > 256;
    require(!overflow, "Statement limit");
    try {
      require(line.text.find('\0') == line.text.npos &&
              vstr_utf8_valid(vstr_from_buf(line.text.data(), line.text.size())), "Invalid UTF-8");
      const bool is_state = line.eat('$');
      auto id = line.name();
      if (is_state) id = "$" + id;
      require(line.eat('='), "Expected assignment");
      auto expr = line.expression();
      require(!line.peek(), "Unexpected trailing input");
      require(!is_state || expr.kind != Kind::Call || (expr.name != "Query" && expr.name != "Mutation"),
              "Requests need a regular statement name");
      if (editing && expr.kind == Kind::Literal && expr.name == "null") {
        defs.erase(id);
        order.erase(std::remove(order.begin(), order.end(), id), order.end());
        state.erase(id);
        results.erase(id);
        return;
      }
      if (!defs.count(id)) order.push_back(id);
      const auto length = line.text.find_last_not_of(" \t\r") + 1 - start;
      defs.insert_or_assign(id, Definition{std::move(expr), std::string(line.text.substr(start, length))});
    } catch (const std::invalid_argument& e) {
      errors.push_back("Line " + std::to_string(statement_line) + ": " + e.what());
    }
  }

  // Only inspect completed physical lines. An expression inside delimiters
  // may span many chunks. Never reparse its growing prefix on each newline.
  void append(std::string_view source, bool finished, bool editing = false) {
    require(source.size() <= limit, "Program exceeds 64 KiB");
    require(!overflow, "Statement limit");
    while (line_start < source.size()) {
      auto end = source.find('\n', scanned);
      if (end == source.npos && !finished) { scanned = source.size(); return; }
      if (end == source.npos) end = source.size();
      const auto part = source.substr(line_start, end - line_start);
      if (nesting && Line::starts_assignment(part)) {
        // A new assignment cannot be an argument. Recover the following
        // statement even if the previous expression lost its closing bracket.
        accept_statement(source.substr(offset, line_start - offset), editing);
        nesting = 0;
        offset = line_start;
      }
      ++lines;
      if (!nesting) statement_line = lines;
      Delimiters balance{nesting};
      for (const char c : part) {
        balance.push(c);
        if (balance.nesting < 0) break;
      }
      nesting = balance.nesting;
      scanned = line_start = std::min(source.size(), end + 1);
      if (nesting > 0 && !balance.quoted) continue;
      accept_statement(source.substr(offset, end - offset), editing);
      nesting = 0;
      offset = line_start;
    }
    if (finished && offset < source.size()) {
      accept_statement(source.substr(offset), editing);
      nesting = 0;
      offset = source.size();
    }
  }

  // Traverse expressions, including hidden branches, action operands and
  // state defaults. A rendered tree only describes the currently active branch.
  void prune() {
    if (!defs.count("root")) return;
    std::set<std::string> live;
    std::vector<const Expr*> pending;
    auto mark = [&](const std::string& id) {
      auto it = defs.find(id);
      if (it != defs.end() && live.insert(id).second) pending.push_back(&it->second.expr);
    };
    mark("root");
    for (const auto& id : order) if (id.front() == '$') mark(id);
    while (!pending.empty()) {
      const auto* e = pending.back();
      pending.pop_back();
      if (e->kind == Kind::Ref) mark(e->name);
      for (const auto& arg : e->args) pending.push_back(&arg);
    }
    order.erase(std::remove_if(order.begin(), order.end(), [&](const auto& id) {
      if (live.count(id)) return false;
      defs.erase(id);
      results.erase(id);
      return true;
    }), order.end());
  }

  std::string merge(std::string_view patch) {
    require(patch.size() <= limit && errors.empty() && patch.find('\0') == patch.npos &&
            vstr_utf8_valid(vstr_from_buf(patch.data(), patch.size())), "Invalid patch or base");
    std::string fenced;
    if (patch.find("```") != patch.npos || patch.find("~~~") != patch.npos) {
      using Widget = gUIkits::MarkdownWidget;
      // Terminate a closing fence at EOF, but reject a genuinely open one.
      auto document = Widget::prepare(std::string(patch) + "\n");
      require(bool(document), "Invalid Markdown patch");
      auto fences = Widget::top_level_fences(document, false);
      for (const auto& fence : fences) {
        if (agent_language(fence.info) != "openui") continue;
        require(!fence.open, "Incomplete patch fence");
        if (!fenced.empty()) fenced += '\n';
        fenced += fence.body;
      }
      if (!fences.empty()) patch = fenced;
    }
    const bool has_base = !defs.empty();
    offset = scanned = line_start = lines = statements = 0;
    nesting = 0;
    append(patch, true, has_base);
    require(statements && errors.empty(), "Missing or invalid patch statements");
    if (has_base) prune();
    require(order.size() <= 256, "Merged statement limit");
    std::string merged;
    for (const auto& id : order) {
      if (!merged.empty()) merged += '\n';
      merged += defs.at(id).source;
      require(merged.size() <= limit, "Merged program too large");
    }
    offset = scanned = line_start = merged.size();
    lines = statements = order.size();
    return merged;
  }
};

namespace {
struct Eval final : ComponentContext {
  Eval(const OpenUIProgram& source, AgentSnapshot& output, bool interactive, OpenUILibrary selected,
       const NativeComponents& components,
       const std::vector<OpenUIFunction>* funcs = nullptr,
       const std::vector<OpenUIActionDefinition>* definitions = nullptr, bool links = false)
    : ComponentContext(interactive, output, components), program(source), profile(selected),
      functions(funcs), actions(definitions), url_events(links) {
    for (const auto& control : model.controls) if (control->is_plot()) ++charts;
  }
  const OpenUIProgram& program;
  const OpenUIProgram::Draft* draft = nullptr;
  OpenUILibrary profile;
  const std::vector<OpenUIFunction>* functions = nullptr;
  const std::vector<OpenUIActionDefinition>* actions = nullptr;
  bool url_events = false;
  size_t invocations = 0;
  size_t work = 0, expanded = 0;
  std::map<std::string, Plan> plans;
  // Buttons can share a named plan, including large deferred expressions.
  // Cache only within this render, when the definitions and state are fixed.
  struct Operand {
    std::shared_ptr<const Expr> expression;
    std::optional<std::string> preview;
  };
  std::map<const Expr*, Operand> operands;

  Operand& capture(const Expr& expr) {
    auto& operand = operands[&expr];
    if (!operand.expression) operand.expression = std::make_shared<const Expr>(expr);
    if (loop_values) operand.preview.reset();
    return operand;
  }
  // A chart, table and summary often read the same sorted rows. Evaluate
  // each named definition once per render or action step.
  struct Cached {
    std::string json;
    std::set<std::string> reads;
    std::string origin;
  };
  std::map<std::string, Cached> values;
  std::set<std::string> reads;
  LoopValues locals;
  std::shared_ptr<const LoopValues> loop_values;

  void visit(size_t depth) override {
    require(depth < 48 && ++work <= 32768, "Cycle or expression limit");
  }
  const Expr& lookup(const std::string& key) override {
    if (draft && draft->id == key) return draft->expr;
    auto it = program.defs.find(key);
    if (it == program.defs.end()) throw Missing{key};
    return it->second.expr;
  }
  std::string value(const Expr& expr, size_t depth) override {
    return value(expr, depth, nullptr);
  }
  std::string value(const Expr& expr, size_t depth, std::string* origin) {
    visit(depth);
    auto result = evaluate(expr, depth + 1, origin);
    expanded += result.size();
    require(result.size() <= limit && expanded <= 32 * limit, "Expansion limit");
    return result;
  }
  std::string data(const std::string& name, const Expr& call, size_t depth) {
    const bool query = call.name == "Query";
    require(raw && (query ? (call.args.size() == 3 || call.args.size() == 4)
                          : call.args.size() == 2), "Invalid data declaration");
    auto tool = string_value(parse(value(call.args[0], depth)).get());
    auto args = value(call.args[1], depth);
    require(!tool.empty() && tool.size() <= 128 && tool.find('\0') == tool.npos &&
            args.front() == '{', "Invalid tool or arguments");
    OpenUIRequest request{query ? OpenUIRequest::Kind::Query : OpenUIRequest::Kind::Mutation,
                          name, std::move(tool), std::move(args)};
    if (call.args.size() == 4) {
      auto interval = value(call.args[3], depth);
      double seconds = interval == "null" ? 0 : numeric(parse(interval).get());
      using Clock = AgentStreamSession::QueryClock;
      require(std::isfinite(seconds) && seconds >= 0 &&
              seconds < std::chrono::duration<double>(Clock::duration::max()).count(),
              "Invalid query refresh interval");
      request.refresh_seconds = seconds;
    }
    request.dependencies.assign(reads.begin(), reads.end());
    auto it = program.results.find(name);
    request.has_result = it != program.results.end() && it->second.matches(request);
    std::string result;
    if (!query && program.effect && program.effect->running && program.effect->request &&
        program.effect->request->name == name) {
      result = R"({"status":"loading"})";
      request.has_result = false;
    } else if (request.has_result) result = it->second.json;
    else result = query ? value(call.args[2], depth) : R"({"status":"idle"})";
    require(model.requests.size() < 32, "Request limit");
    model.requests.push_back(std::move(request));
    return result;
  }
  std::string math(const json_value_t* v, std::string_view op, double scale, size_t depth) {
    visit(depth);
    if (json_type(v) == JSON_ARRAY) {
      std::string list = "[";
      for (size_t i = 0; i < json_array_size(v); ++i)
        append_item(list, math(json_array_get(v, i), op, scale, depth + 1));
      return list + "]";
    }
    double x = as_number(v).value_or(0);
    if (op == "@Abs") return number(std::abs(x));
    if (op == "@Floor") return number(std::floor(x));
    if (op == "@Ceil") return number(std::ceil(x));
    const double scaled = x * scale;
    const double lower = std::floor(scaled);
    return number((scaled - lower < 0.5 ? lower : lower + 1) / scale);
  }

  std::string each(const Expr& e, size_t depth, EachKind kind) override {
    require(e.args.size() == 3, "Expected @Each(array, variable, template)");
    auto rows = parse(value(e.args[0], depth));
    const auto& variable = e.args[1];
    require(variable.kind == Kind::Ref || variable.kind == Kind::Literal, "Invalid loop variable");
    auto key = variable.kind == Kind::Ref ? variable.name : string_value(parse(variable.name).get());
    Line line{key};
    require(line.name() == key, "Invalid loop variable");
    if (json_type(rows.get()) != JSON_ARRAY) return "[]";
    const size_t count = json_array_size(rows.get());
    if (kind == EachKind::Children) require(count <= 16, "Too many generated children");
    if (kind == EachKind::Tabs || kind == EachKind::Accordion) require(count <= 8, "Too many generated panels");
    std::string list = "[";
    locals.emplace_back(key, "");
    struct Pop { decltype(locals)& stack; ~Pop() { stack.pop_back(); } } pop{locals};
    for (size_t i = 0; i < count; ++i) {
      locals.back().second = dump(json_array_get(rows.get(), i));
      std::string item;
      switch (kind) {
        case EachKind::Data: item = value(e.args[2], depth + 1); break;
        case EachKind::Children: item = component(e.args[2], depth + 1); break;
        case EachKind::Tabs:
        case EachKind::Accordion: item = panel_item(e.args[2], depth + 1, kind); break;
      }
      if (!item.empty()) append_item(list, item);
    }
    return list + "]";
  }

  std::vector<OpenUIArgument> arguments(const Expr& e, size_t depth, size_t count) {
    std::vector<OpenUIArgument> args;
    for (size_t i = 0; i < std::min(e.args.size(), count); ++i) {
      const auto& expr = e.args[i];
      args.push_back({value(expr, depth), expr.kind == Kind::Literal ||
                      expr.kind == Kind::Object || expr.kind == Kind::Array});
    }
    return args;
  }

  bool direct_records(const Expr& ref) const {
    // The lexical loop variable wins over the global declaration.
    return draft && draft->expr.kind == Kind::Array && draft->flat &&
           ref.kind == Kind::Ref && ref.name == draft->id && locals.empty();
  }

  std::string function(const Expr& e, size_t depth) {
    const auto& op = e.name;
    const auto argc = e.args.size();
    if (op == "Query" || op == "Mutation") {
      diagnose("inline-reserved", op);
      return "null";
    }
    if (profile == OpenUILibrary::ReactUI && op.front() != '@') {
      if (auto data = react_data(e, depth)) return *data;
    }
    if (op == "@Each") return each(e, depth, EachKind::Data);
    if (functions && op.front() == '@') {
      const auto name = std::string_view(op).substr(1);
      for (const auto& fn : *functions) {
        if (fn.name != name) continue;
        require(!draft, "Wait for a complete statement before invoking a host function");
        require(++invocations <= 1024, "Function call limit");
        auto args = arguments(e, depth, fn.params.size());
        if (argc > fn.params.size()) diagnose("excess-args", op);
        const auto first = model.openui_diagnostics.size();
        auto result = invoke_openui_function(fn, args, model);
        for (size_t i = first; i < model.openui_diagnostics.size(); ++i)
          model.openui_diagnostics[i].statement_id = statement;
        return result;
      }
    }
    if (op.front() == '@' && openui_function_name(std::string_view(op).substr(1), profile) &&
        !registered_action(e)) {
      diagnose("unknown-function", op.substr(1));
      return "null";
    }
    require(argc > 0, "Missing function argument");
    auto first = value(e.args.front(), depth);
    if (op == "@Count" && argc == 1 && direct_records(e.args.front()))
      return std::to_string(draft->expr.args.size());
    auto input = parse(first);
    if (op == "@Abs" || op == "@Round" || op == "@Floor" || op == "@Ceil") {
      require(argc == 1 || (op == "@Round" && argc == 2), "Invalid math arguments");
      auto d = argc == 2 ? as_number(parse(value(e.args[1], depth)).get()).value_or(0) : 0;
      require(d >= -308 && d <= 308, "Invalid decimal scale");
      return math(input.get(), op, std::pow(10., d), depth);
    }
    const bool array = json_type(input.get()) == JSON_ARRAY;
    const size_t n = array ? json_array_size(input.get()) : 0;
    if (op == "@Count" || op == "@First" || op == "@Last") {
      require(argc == 1, "Expected one array");
      if (op == "@Count") return std::to_string(n);
      return n ? dump(json_array_get(input.get(), op == "@First" ? 0 : n - 1)) : "null";
    }
    work += n;
    visit(depth);
    if (op == "@Filter" || op == "@Sort") {
      require(op == "@Filter" ? argc == 4 : argc == 2 || argc == 3, "Invalid row arguments");
      auto field = string_value(parse(value(e.args[1], depth)).get());
      auto mode = argc >= 3 ? string_value(parse(value(e.args[2], depth)).get()) : "asc";
      auto target = argc == 4 ? parse(value(e.args[3], depth)) : Json(nullptr, json_free);
      if (!array) return target ? "[]" : dump(input.get());
      return select_rows(input.get(), field, mode, target.get());
    }
    require(argc == 1 && (op == "@Sum" || op == "@Avg" || op == "@Min" || op == "@Max"),
            "Unsupported function");
    double result = 0;
    for (size_t i = 0; i < n; ++i) {
      const auto x = as_number(json_array_get(input.get(), i)).value_or(0);
      if (op == "@Min") result = i ? std::min(result, x) : x;
      else if (op == "@Max") result = i ? std::max(result, x) : x;
      else result += x;
    }
    return number(op == "@Avg" && n ? result / static_cast<double>(n) : result);
  }

  // JSON is copied between evaluations. Track the path of live state and
  // request objects so comparing them does not turn into deep JSON equality.
  std::string evaluate(const Expr& e, size_t depth, std::string* origin) {
    const auto& name = e.name;
    auto arg = [&](size_t i, std::string* path = nullptr) { return value(e.args.at(i), depth, path); };
    switch (e.kind) {
      case Kind::Literal: return name;
      case Kind::Ref: {
        for (auto it = locals.rbegin(); it != locals.rend(); ++it)
          if (it->first == name) return it->second;
        if (auto it = program.state.find(name); it != program.state.end()) {
          if (origin) *origin = name;
          return it->second;
        }
        if (auto it = values.find(name); it != values.end()) {
          reads.insert(it->second.reads.begin(), it->second.reads.end());
          if (origin) *origin = it->second.origin;
          return it->second.json;
        }
        const auto& def = lookup(name);
        Scope<std::string_view> current(statement, name);
        // A global definition referenced by an @Each template must not
        // accidentally capture a row variable with the same name.
        struct Restore {
          decltype(locals)& current;
          decltype(locals) saved;
          ~Restore() { current = std::move(saved); }
        } restore{locals, std::exchange(locals, {})};
        const bool request = def.kind == Kind::Call && (def.name == "Query" || def.name == "Mutation");
        auto outer = std::exchange(reads, {});
        std::string source;
        auto result = request ? data(name, def, depth) : value(def, depth, &source);
        if (request || name.front() == '$') source = name;
        if (request && def.name == "Query") reads.insert(name);
        if (origin) *origin = source;
        values.emplace(name, Cached{result, reads, std::move(source)});
        reads.insert(outer.begin(), outer.end());
        return result;
      }
      case Kind::Object:
      case Kind::Array: {
        if (e.kind == Kind::Array && draft && &e == &draft->expr && draft->flat) {
          // Charge the same nested visits and byte count as value(row) and
          // value(cell). The surrounding value() charges the array itself.
          const auto& rows = *draft->flat;
          work += e.args.size() + rows.cells;
          require(work <= 32768 && depth + (rows.cells ? 1u : 0u) < 48, "Cycle or expression limit");
          expanded += rows.expanded;
          return rows.json + "]";
        }
        bool obj = e.kind == Kind::Object;
        std::string out = obj ? "{" : "[";
        for (size_t i = 0; i < e.args.size(); ++i) {
          if (i) out += ",";
          if (obj) out += quote(e.keys[i]) + ":";
          out += arg(i);
          require(out.size() <= limit, "Collection limit");
        }
        return out + (obj ? "}" : "]");
      }
      case Kind::Unary: {
        auto x = arg(0);
        if (name == "!") return truth(x) ? "false" : "true";
        return number(-as_number(parse(x).get()).value_or(0));
      }
      case Kind::Binary: {
        if (name == "&&" || name == "||") {
          auto a = arg(0, origin);
          if (truth(a) == (name == "||")) return a;
          if (origin) origin->clear();
          return arg(1, origin);
        }
        const bool equality = name == "==" || name == "!=";
        std::string left, right;
        auto a = arg(0, equality ? &left : nullptr);
        auto b = arg(1, equality ? &right : nullptr);
        return binary(name, a, b, !left.empty() && left == right);
      }
      case Kind::Conditional: return arg(truth(arg(0)) ? 1 : 2, origin);
      case Kind::Member: {
        // Evaluate the source first, even for a direct column, so the same
        // depth, work and expanded-byte limits apply to every projection.
        auto source = arg(0, origin);
        if (direct_records(e.args[0])) return draft->column(name);
        return member(parse(source).get(), name, origin);
      }
      case Kind::Index: {
        auto obj = parse(arg(0, origin));
        return indexed(obj.get(), parse(arg(1)).get(), origin);
      }
      case Kind::Call: return function(e, depth);
    }
    throw std::invalid_argument("Unsupported expression");
  }

  const OpenUIActionDefinition* registered_action(const Expr& expr) const {
    if (!actions || expr.name.empty() || expr.name.front() != '@') return nullptr;
    const auto name = std::string_view(expr.name).substr(1);
    for (const auto& def : *actions)
      if (def.name == name) return &def;
    return nullptr;
  }

  // An external step is resolved again at its position in the plan, after
  // any preceding edits or tool responses. Nothing is sent by evaluation.
  std::optional<OpenUIEffect> event(const Expr& expr, size_t depth) {
    OpenUIEffect effect;
    try {
      if (expr.name == "@ToAssistant") {
        effect.event_type = "continue_conversation";
        effect.message = string_value(parse(value(expr.args[0], depth)).get());
        if (expr.args.size() == 2) {
          auto context = value(expr.args[1], depth);
          if (context != "null") effect.params.emplace("context", gUIkits::JsonValue::parse(context));
        }
      } else if (expr.name == "@OpenUrl") {
        effect.event_type = "open_url";
        auto url = string_value(parse(value(expr.args[0], depth)).get());
        require(url_events && !url.empty(), "Expected URL");
        effect.params.emplace("url", std::move(url));
      } else {
        const auto* def = registered_action(expr);
        require(def != nullptr, "Unknown action");
        auto named = bind_openui_action(*def, arguments(expr, depth, def->params.size()), model);
        if (!named) return {};
        effect.event_type = def->name;
        effect.params = std::move(*named);
      }
      require(valid_openui_event(effect), "Invalid or oversized action event");
    } catch (const std::runtime_error&) {
      throw std::invalid_argument("Invalid action data");
    }
    return effect;
  }

  void action(const Expr& expr, size_t depth, Plan& plan) {
    using K = OpenUIAction::Kind;
    visit(depth);
    if (expr.kind == Kind::Ref) {
      require(expr.name.front() != '$', "State is data only");
      Scope<LoopValues> outer(locals, {});
      Scope<std::shared_ptr<const LoopValues>> row(loop_values, {});
      return action(lookup(expr.name), depth + 1, plan);
    }
    if (expr.kind == Kind::Conditional) {
      const bool choose = truth(value(expr.args[0], depth + 1));
      return action(expr.args[choose ? 1 : 2], depth + 1, plan);
    }
    require(expr.kind == Kind::Call, "Expected action");
    if (expr.name == "Action") {
      require(expr.args.size() == 1 && expr.args[0].kind == Kind::Array && !expr.args[0].args.empty(),
              "Expected nonempty action array");
      for (const auto& step : expr.args[0].args) action(step, depth + 1, plan);
      return;
    }
    require(plan.size() < 16, "Action step limit");
    const auto* custom = registered_action(expr);
    if (custom || expr.name == "@ToAssistant" || expr.name == "@OpenUrl") {
      OpenUIAction step{K::ToAssistant};
      if (custom) {
        require(expr.args.size() <= custom->params.size(), "Excess action arguments");
        for (size_t i = expr.args.size(); i < custom->params.size(); ++i)
          require(custom->params[i].optional || custom->params[i].default_value, "Missing action argument");
        step.kind = K::Custom;
        step.target = custom->name;
      } else if (expr.name == "@OpenUrl") {
        require(url_events && expr.args.size() == 1, "URL event unavailable");
        step.kind = K::OpenUrl;
      } else {
        require(expr.args.size() == 1 || expr.args.size() == 2, "Expected message and optional context");
      }
      auto& operand = capture(expr);
      if (plan.empty()) {
        if (!operand.preview) {
          auto preview = event(expr, depth);
          if (!preview) operand.preview = "";
          else if (step.kind == K::ToAssistant) operand.preview = quote(preview->message);
          else operand.preview = gUIkits::JsonValue(preview->params).dump();
        }
        step.value = *operand.preview;
      }
      plan.push_back({std::move(step), operand.expression, loop_values});
      return;
    }
    require(!expr.args.empty(), "Missing action target");
    const auto& first = expr.args.front();
    require(first.kind == Kind::Ref, "Expected action target");
    const auto& def = lookup(first.name);
    if (expr.name == "@Run" && expr.args.size() == 1) {
      require(def.kind == Kind::Call && (def.name == "Query" || def.name == "Mutation"), "Expected request");
      if (plan.empty()) value(first, depth);
      plan.push_back({{K::Run, first.name, {}}, {}});
      return;
    }
    require(first.name.front() == '$', "Expected state target");
    if (expr.name == "@Reset") {
      require(expr.args.size() <= 16 - plan.size(), "Action step limit");
      for (const auto& target : expr.args) {
        require(target.kind == Kind::Ref && target.name.front() == '$', "Expected state target");
        lookup(target.name);
        plan.push_back({{K::Reset, target.name, {}}, {}});
      }
      return;
    }
    require(expr.name == "@Set" && expr.args.size() == 2, "Unsupported action");
    auto& operand = capture(expr.args[1]);
    if (plan.empty() && !operand.preview) operand.preview = value(expr.args[1], depth);
    plan.push_back({{K::Set, first.name, plan.empty() ? *operand.preview : std::string{}}, operand.expression, loop_values});
  }

  std::string children(const Expr& e, size_t depth) override {
    visit(depth);
    if (e.kind == Kind::Ref) return children(lookup(e.name), depth + 1);
    if (e.kind == Kind::Call && e.name == "@Each") return each(e, depth, EachKind::Children);
    require(e.kind == Kind::Array && e.args.size() <= 16, "Expected up to 16 children");
    std::string out = "[";
    for (const auto& child : e.args) {
      try {
        auto item = component(child, depth + 1);
        if (item.empty()) continue;
        if (out.size() > 1) out += ",";
        out += item;
        require(out.size() <= limit, "Component tree too large");
      } catch (const Missing& ref) {
        missing(ref);
      }
    }
    return out + "]";
  }

  void plan_button(const std::string& id, const Expr& expr, size_t depth) override {
    require(raw && !id.empty() && (locals.empty() || profile == OpenUILibrary::ReactUI),
            "Expected a named button or an inline ReactUI button");
    // Freeze the row as JSON data, leaving $state and request results live.
    // A paused action can resume after @Set has hidden or re-sorted its row.
    Scope<std::shared_ptr<const LoopValues>> row(loop_values, {});
    if (!locals.empty()) {
      for (const auto& item : locals) expanded += item.second.size();
      require(expanded <= 32 * limit, "Row capture limit");
      loop_values = std::make_shared<const LoopValues>(locals);
    }
    Plan plan;
    action(expr, depth, plan);
    require(plans.emplace(id, std::move(plan)).second, "Duplicate button");
  }

  void plan_reset(const std::string& id, const std::string& binding) override {
    require(raw && locals.empty() && binding.front() == ':' && ids.insert(id).second,
            "Invalid table reset");
    plans[id].push_back({{OpenUIAction::Kind::Reset, binding, {}}, {}});
  }

  void bind_field(const std::string& id, const std::string& binding) override {
    require(raw && !id.empty() && locals.empty() && !binding.empty() &&
            (binding.front() == '$' || (profile == OpenUILibrary::ReactUI && binding.front() == ':')),
            "Expected named field bound to a $variable");
    require(bindings.emplace(id, binding).second, "Duplicate binding");
  }

  std::optional<std::string> field_value(const std::string& binding, const std::string& type) const override {
    auto it = program.fields.find(binding);
    if (it == program.fields.end() || it->second.component != type) return {};
    return it->second.json;
  }

  std::string component(const Expr& e, size_t depth, std::string id = {}) override {
    visit(depth);
    if (e.kind == Kind::Ref) {
      require(e.name.front() != '$', "State is data only");
      Scope<std::string_view> current(statement, e.name);
      return component(lookup(e.name), depth + 1, e.name);
    }
    if (e.kind == Kind::Conditional)
      return component(e.args[truth(value(e.args[0], depth + 1)) ? 1 : 2], depth + 1, id);
    if (e.kind == Kind::Literal && e.name == "null") return {};
    if (e.kind == Kind::Call && (e.name == "Query" || e.name == "Mutation")) {
      diagnose("inline-reserved", e.name);
      return {};
    }
    if (profile == OpenUILibrary::ReactUI && e.kind != Kind::Call) {
      diagnose("type-mismatch", "Stack", "/children");
      return {};
    }
    require(e.kind == Kind::Call, "Expected component");
    const bool react = profile == OpenUILibrary::ReactUI;
    const auto* spec = react ? registered_component(extensions, e.name) : native_signature(e.name);
    if (!spec) {
      if (react) return react_component(e, depth, std::move(id));
      diagnose("unknown-component", e.name);
      return {};
    }
    return native_component(e, depth, std::move(id), *spec, react);
  }

  AgentBlock render(size_t block, bool finished) {
    defer_missing = !finished && profile == OpenUILibrary::ReactUI;
    preview_expr = draft ? &draft->expr : nullptr;
    AgentBlock result{block};
    const auto before = model.controls.size();
    try {
      for (const auto& message : program.errors)
        report_openui(model, {"parse-failed", {}, {}, {}, message});
      if (program.defs.empty() && finished && program.errors.empty()) diagnose("parse-failed", "");
      std::string root = "root";
      if (!program.defs.count(root) && (!draft || draft->id != root)) {
        for (const auto& key : program.order) {
          const auto& entry = lookup(key);
          if (entry.kind == Kind::Call && entry.name == "Stack") { root = key; break; }
        }
        const bool fallback = root != "root";
        if (!program.defs.empty() && !defer_missing)
          report_openui(model, {"no-root", "Stack", {}, fallback ? root : "", {}, fallback});
      }
      Scope<std::string_view> current(statement, root);
      // Each embedded program can use its own entry name. Only explicitly
      // named descendants participate in the surrounding Markdown ID space.
      auto tree = component(lookup(root), 0, raw ? root : std::string{});
      require(!tree.empty(), "Empty root");
      result.target = admit_openui(model, tree);
      for (size_t i = before; i < model.controls.size(); ++i) {
        const auto& control = model.controls[i];
        auto binding = bindings.find(control->id);
        auto info = control_info.find(control->id);
        if (control->kind != AgentKind::Button && binding == bindings.end() && info == control_info.end()) continue;
        auto updated = std::make_shared<AgentControl>(*control);
        if (control->kind == AgentKind::Button)
          for (const auto& step : plans.at(control->id)) updated->actions.push_back(step.action);
        if (binding != bindings.end()) updated->binding = binding->second;
        if (info != control_info.end()) {
          updated->openui_info = info->second;
          // Keep the public scalar selection and options available to hosts
          // that previously displayed a RadioGroup as a Select.
          const auto& group = info->second.group;
          if (group && group->kind == OpenUIGroup::Kind::Radios) {
            updated->initial_value = group->value.get<std::string>();
            for (const auto& item : group->items) updated->items.push_back({item.key, item.label, {}});
          }
        }
        if (anonymous.count(control->id)) updated->id.clear();
        model.controls[i] = std::move(updated);
      }
      result.creates = true;
      result.state = finished ? AgentBlockState::Committed : AgentBlockState::Preview;
      if (!finished || !model.diagnostics.empty()) model.requests.clear();
      return result;
    } catch (const Missing& missing) {
      result.error = "Unresolved: " + missing.name;
    } catch (const std::invalid_argument& error) {
      result.error = error.what();
    }
    model.controls.resize(before);
    model.requests.clear();
    if (finished) result.state = AgentBlockState::Error;
    else result.error.clear();
    return result;
  }
};
} // namespace

struct OpenUIFence {
  OpenUIProgram program;
  std::string body;
};

AgentBlock openui_block(AgentSnapshot& model, const gUIkits::MarkdownWidget::Fence& fence,
                        OpenUILibrary profile, const NativeComponents& components,
                        std::shared_ptr<OpenUIFence>& cursor, const AgentSnapshot* previous) {
  try {
    if (!fence.open) {
      OpenUIProgram program;
      program.append(fence.body, true);
      return Eval{program, model, false, profile, components}.render(fence.block, true);
    }
    // Markdown may reclassify earlier blocks or normalize the final line.
    // The caller checked all closed fences. Only carry a cursor forward
    // when the new semantic body really extends the previous open fence.
    const bool extends = cursor && fence.body.compare(0, cursor->body.size(), cursor->body) == 0;
    if (!extends) cursor = std::make_shared<OpenUIFence>();
    auto& program = cursor->program;
    const auto before = program.offset;
    program.append(fence.body, false);
    cursor->body.append(fence.body, cursor->body.size(), std::string::npos);
    const auto* draft = program.preview(fence.body, components, {}, profile == OpenUILibrary::ReactUI);
    if (extends && previous && !draft && before == program.offset) {
      // Markdown still advances. Reuse only the immutable display result,
      // including earlier controls whose IDs are in scope in this fence.
      model.controls = previous->controls;
      model.diagnostics = previous->diagnostics;
      model.openui_diagnostics = previous->openui_diagnostics;
      auto block = previous->blocks.back();
      block.block = fence.block;
      return block;
    }
    Eval evaluator{program, model, false, profile, components};
    evaluator.draft = draft;
    return evaluator.render(fence.block, false);
  } catch (const std::invalid_argument& error) {
    cursor.reset();
    return {fence.block, AgentBlockState::Error, std::string::npos, false, error.what()};
  }
}
} // namespace detail

std::optional<std::string> merge_openui_statements(std::string_view existing, std::string_view patch) {
  if (patch.size() > limit) return {};
  try {
    detail::OpenUIProgram program;
    program.append(existing, true);
    if (patch.find_first_not_of(" \t\r\n") == patch.npos && program.errors.empty())
      return std::string(existing);
    return program.merge(patch);
  } catch (const std::invalid_argument&) {
    return {};
  }
}

void AgentStreamSession::preview_openui() {
  if (closed_ || !program_ || !committed_) return;
  std::string_view tail;
  if (protocol_ == AgentProtocol::OpenUIMessage && !preview_message_tail(tail)) return;
  // Both libraries can project delimited rows, including inline gCharts data.
  // ReactUI can additionally preview partially constructed component trees.
  auto draft = program_->preview(openui_content(), components_, tail, library_ == OpenUILibrary::ReactUI);
  if (!draft) return;
  auto next = std::shared_ptr<AgentSnapshot>(new AgentSnapshot);
  next->generation_ = generation_;
  next->revision_ = visible_->revision() + 1;
  next->openui_ = true;
  next->document = committed_->document;
  detail::Eval evaluator{*program_, *next, true, library_, components_, &functions_, &actions_, url_events_};
  evaluator.draft = draft;
  auto block = evaluator.render(0, false);
  // An unresolved row source may leave only the *previous* siblings in
  // the tree. Do not publish a new revision for an invisible component.
  // Named TabItem and AccordionItem calls contribute a page descriptor
  // and an anonymous content column, so they never own a control ID.
  if (!block.creates || (draft->expr.kind == Kind::Call && !evaluator.previewed_panel &&
                         !next->find(draft->id))) return;
  if (draft->expr.kind == Kind::Array && !evaluator.values.count(draft->id)) return;
  next->blocks.push_back(std::move(block));
  // Nothing from this evaluation is persisted: no plans, requests, field
  // defaults, effects or source edits. Cancel restores committed_ verbatim.
  visible_ = std::move(next);
}

bool AgentStreamSession::publish_openui(std::shared_ptr<detail::OpenUIProgram> program, bool runtime, bool restoring) {
  const auto& content = openui_content();
  if (program && !runtime && !closed_ && visible_ && content.find('\n', program->scanned) == content.npos) {
    program->scanned = content.size();
    dirty_ = false;
    preview_openui();
    return valid_;
  }
  if (!program) program = std::make_shared<detail::OpenUIProgram>();
  auto next = std::shared_ptr<AgentSnapshot>(new AgentSnapshot);
  next->generation_ = generation_;
  next->revision_ = visible_ ? visible_->revision() + 1 : 1;
  next->closed_ = closed_;
  next->openui_ = true;
  try {
    EvaluationScope scope(evaluating_);
    if (!runtime) {
      const auto before = program->offset;
      program->append(content, closed_);
      if (!closed_ && visible_ && before == program->offset && program == program_) {
        dirty_ = false;
        preview_openui();
        return valid_;
      }
    }
    detail::Eval evaluator{*program, *next, true, library_, components_, &functions_, &actions_, url_events_};
    next->blocks.push_back(evaluator.render(0, closed_));
    program->plans = std::move(evaluator.plans);
    next->pending_effect = program->effect;
  } catch (const std::invalid_argument& error) {
    next->blocks.push_back({0, AgentBlockState::Error, std::string::npos, false, error.what()});
  }
  const auto& block = next->blocks.front();
  if (runtime && (!block.creates || !next->diagnostics.empty())) return false;
  if (!detail::sync_local_fields(program->fields, *next, restoring)) return false;
  // Results belong to a specific request, tool and argument set. A transition
  // A -> B -> A must not bring back stale data from the first A.
  for (auto it = program->results.begin(); it != program->results.end();) {
    const auto current = std::find_if(next->requests.begin(), next->requests.end(), [&](const auto& req) {
      return req.name == it->first;
    });
    // A continuation may need a result that the current UI doesn't display.
    const bool keep = current == next->requests.end() ? program->effect.has_value() : it->second.matches(*current);
    if (!keep) it = program->results.erase(it);
    else ++it;
  }
  // Raw programs never become Markdown. Only a fixed diagnostic can enter
  // the fallback document, even if the source contains nested fences.
  if (block.state == AgentBlockState::Error)
    next->document = gUIkits::MarkdownWidget::prepare("    OpenUI: " + block.error);
  else if (visible_ && visible_->blocks.front().state != AgentBlockState::Error)
    next->document = visible_->document;
  else next->document = gUIkits::MarkdownWidget::prepare("");
  if (!next->document) return false;
  sync_openui_queries(*next);
  program_ = std::move(program);
  committed_ = visible_ = std::move(next);
  dirty_ = false;
  valid_ = true;
  if (!runtime) preview_openui();
  return true;
}

namespace {
Json checked_update(std::string_view json, int max_depth = 24) {
  Json invalid(nullptr, json_free);
  if (json.empty() || json.size() > limit || json.find('\0') != json.npos ||
      !vstr_utf8_valid(vstr_from_buf(json.data(), json.size()))) return invalid;
  int depth = 0;
  bool quoted = false;
  for (size_t i = 0; i < json.size(); ++i) {
    if (quoted && json[i] == '\\') { ++i; continue; }
    if (json[i] == '"') quoted = !quoted;
    if (quoted) continue;
    if ((json[i] == '[' || json[i] == '{') && ++depth > max_depth) return invalid;
    if ((json[i] == ']' || json[i] == '}') && --depth < 0) return invalid;
  }
  return Json(json_parse(json.data(), json.size()), json_free);
}

std::optional<std::string> canonical_update(std::string_view json, int max_depth = 24) {
  auto parsed = checked_update(json, max_depth);
  if (!parsed) return {};
  // Store the compact JSON using the parser's original numeric tokens.
  // Enforce the encoded value limit before staging any session edits.
  try {
    return dump(parsed.get());
  } catch (const std::invalid_argument&) {
    return {};
  }
}
}

bool AgentStreamSession::editable_openui(const AgentSnapshot& basis) const {
  return !evaluating_ && program_ && visible_.get() == &basis && closed_ && !basis.cancelled() &&
         basis.diagnostics.empty() && !basis.pending_effect && basis.blocks.front().creates;
}

bool AgentStreamSession::apply_openui_patch(const AgentSnapshot& basis, std::string_view patch) {
  if (!editable_openui(basis) || patch.empty() || patch.size() > limit) return false;
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  std::string merged;
  try {
    merged = copy->merge(patch);
  } catch (const std::invalid_argument&) {
    return false;
  }
  if (!publish_openui(std::move(copy), true)) return false;
  message_content_ = std::move(merged);
  return true;
}

std::optional<std::string> AgentStreamSession::save_openui_message(
    const AgentSnapshot& basis, OpenUIAttributes attributes, OpenUIStateFormat format) const {
  if (!editable_openui(basis)) return {};
  const bool chat = format == OpenUIStateFormat::Chat;
  std::string context = chat ? "[{" : R"({"formState":{)";
  bool first = true;
  auto save = [&](const std::string& key, const std::string& value) {
    if (!first) context += ',';
    first = false;
    context += quote(key) + ":";
    // A string typed into a field may contain a literal retry marker.
    // Escape '>' in JSON to keep the message framing unambiguous.
    for (char c : value) {
      if (c == '>') context += "\\u003e";
      else context += c;
      if (context.size() > limit) return false;
    }
    return true;
  };
  const auto local = detail::local_form_state(program_->fields);
  if (local.size() + program_->state.size() > 256) return {};
  for (const auto& [key, value] : program_->state) if (!save(key, value)) return {};
  for (const auto& [key, value] : local.as_object()) if (!save(key, value.dump())) return {};
  context += chat ? "}]" : "}}";
  if (!checked_update(context)) return {};
  size_t budget = limit;
  for (const auto& [key, value] : attributes) {
    if (key.empty() || key.size() > budget || value.size() > budget - key.size()) return {};
    budget -= key.size() + value.size();
  }
  return detail::checked_openui_message({openui_content(), std::move(context), std::move(attributes), true});
}

bool AgentStreamSession::restore_openui_message(std::string_view stored) {
  if (protocol_ != AgentProtocol::OpenUI || closed_ || visible_ || !source_.empty() ||
      stored.size() > detail::max_openui_message) return false;
  auto message = parse_openui_message(stored);
  if (!message.end || message.content.empty() || message.content.size() > limit) return false;
  auto restored = std::make_shared<detail::OpenUIProgram>();
  try {
    restored->append(message.content, true);
    if (message.context) {
      auto context = checked_update(*message.context);
      if (!context) return false;
      const json_value_t* state = nullptr;
      if (json_type(context.get()) == JSON_OBJECT) state = json_object_get(context.get(), "formState");
      else if (json_type(context.get()) == JSON_ARRAY && json_array_size(context.get()) == 1)
        state = json_array_get(context.get(), 0);
      if (!state || json_type(state) != JSON_OBJECT || json_object_size(state) > 256) return false;
      for (size_t i = 0; i < json_object_size(state); ++i) {
        std::string key(json_object_key(state, i), json_object_key_len(state, i));
        if (key.empty()) return false;
        auto encoded = dump(json_object_value(state, i));
        if (key.front() == '$') {
          if (!restored->defs.count(key) || !restored->state.emplace(key, std::move(encoded)).second) return false;
        } else if (library_ != OpenUILibrary::ReactUI ||
                   !detail::read_local_field(restored->fields, key, gUIkits::JsonValue::parse(encoded))) return false;
      }
    }
  } catch (const std::invalid_argument&) {
    return false;
  }
  // Validate and publish only the final state. Neither the defaults nor
  // partially applied fields should be observable during restoration.
  source_ = std::move(message.content);
  closed_ = true;
  if (publish_openui(std::move(restored), true, true)) return true;
  source_.clear();
  closed_ = false;
  return false;
}

bool AgentStreamSession::set_openui_state(const AgentSnapshot& basis, std::string_view variable,
                                          std::string_view json) {
  const std::string key(variable);
  if (!editable_openui(basis) || key.empty() || key.front() != '$' || !program_->defs.count(key)) return false;
  auto canonical = canonical_update(json);
  if (!canonical) return false;
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  copy->state[key] = std::move(*canonical);
  return publish_openui(std::move(copy), true);
}

bool AgentStreamSession::edit_openui_fields(const AgentSnapshot& basis,
                                            const std::vector<OpenUIField>& edits) {
  if (!editable_openui(basis) || edits.size() > basis.controls.size()) return false;
  if (edits.empty()) return true;
  std::map<std::string, std::string> updates;
  detail::LocalFields local;
  for (const auto& edit : edits) {
    const auto* field = basis.find(edit.id);
    if (!field || field->binding.empty()) return false;
    std::string encoded;
    if (const auto* text = std::get_if<std::string>(&edit.value)) {
      const bool choice = field->kind == AgentKind::Select ||
          (field->openui_info && field->openui_info->component == "RadioGroup");
      if ((field->kind != AgentKind::Input && field->kind != AgentKind::TextArea && !choice) ||
          text->size() > 4096 || text->find('\0') != text->npos) return false;
      auto bytes = vstr_from_buf(text->data(), text->size());
      if (!vstr_utf8_valid(bytes) || vstr_utf8_len(bytes) > 1024) return false;
      if (choice &&
          std::none_of(field->items.begin(), field->items.end(),
                       [&](const auto& option) { return option.key == *text; })) return false;
      encoded = quote(*text);
    } else if (const auto* group = std::get_if<gUIkits::JsonValue>(&edit.value)) {
      if (!field->openui_info || !field->openui_info->group ||
          !detail::valid_group_edit(*field->openui_info->group, *group)) return false;
      encoded = group->dump();
    } else {
      if (field->kind != AgentKind::Checkbox) return false;
      encoded = std::get<bool>(edit.value) ? "true" : "false";
    }
    auto [it, inserted] = updates.emplace(field->binding, encoded);
    if (!inserted && it->second != encoded) return false;
    if (field->binding.front() == ':') {
      if (!field->openui_info) return false;
      local[field->binding] = {field->openui_info->component, std::move(encoded)};
    }
  }
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  for (auto& [name, value] : updates)
    if (name.front() == '$') copy->state[name] = std::move(value);
  for (auto& [name, value] : local) copy->fields[name] = std::move(value);
  return publish_openui(std::move(copy), true);
}

bool AgentStreamSession::resolve_openui(const AgentSnapshot& basis, std::string_view request,
                                        std::string_view json) {
  if (!editable_openui(basis)) return false;
  for (const auto& proposal : basis.requests) {
    if (proposal.name != request) continue;
    const auto name = proposal.name;
    if (!store_openui_result(proposal, json, false)) return false;
    for (auto& slot : queries_)
      if (visible_->requests[slot.index].name == name) slot.active = 0;
    return true;
  }
  return false;
}

bool AgentStreamSession::store_openui_result(const OpenUIRequest& proposal, std::string_view json,
                                              bool skip_unchanged) {
  auto canonical = canonical_update(json);
  if (!canonical) return false;
  if (skip_unchanged && proposal.has_result && program_->results.at(proposal.name).json == *canonical)
    return true;
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  copy->results[proposal.name] = {proposal.kind, proposal.tool, proposal.arguments, std::move(*canonical)};
  return publish_openui(std::move(copy), true);
}

bool AgentStreamSession::apply_openui_action(const AgentSnapshot& basis, std::string_view button) {
  if (!editable_openui(basis)) return false;
  const auto* control = basis.find(button);
  if (!control) return false;
  for (const auto& step : control->actions)
    if (step.kind != OpenUIAction::Kind::Set && step.kind != OpenUIAction::Kind::Reset) return false;
  return begin_openui_action(basis, button);
}

bool AgentStreamSession::begin_openui_action(const AgentSnapshot& basis, std::string_view button,
                                            const std::vector<std::string>& variables) {
  if (!editable_openui(basis) || variables.size() > 16) return false;
  std::set<std::string_view> selected;
  for (const auto& key : variables) {
    if (key.empty() || key.front() != '$' || !detail::openui_identifier(std::string_view(key).substr(1)) ||
        !program_->defs.count(key) || !selected.insert(key).second) return false;
  }
  auto plan = program_->plans.find(std::string(button));
  if (plan == program_->plans.end() || plan->second.empty()) return false;
  const auto* control = basis.find(button);
  if (!control || !detail::react_form_ready(basis, *control)) return false;
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  copy->running = plan->second;
  copy->running_variables = variables;
  copy->running_form = control->openui_info ? control->openui_info->form : "";
  copy->running_item = control->openui_info ? control->openui_info->item_context : gUIkits::JsonValue::Object{};
  copy->cursor = 0;
  return advance_openui(std::move(copy));
}

bool AgentStreamSession::start_openui_event(const AgentSnapshot& basis) {
  if (evaluating_ || visible_.get() != &basis || !basis.pending_effect ||
      basis.pending_effect->running || basis.pending_effect->request ||
      basis.pending_effect->event_type.empty()) return false;
  // Event delivery has no language-visible loading state. Keep the exact
  // reviewed controls and parameters without invoking host functions again.
  auto running = std::shared_ptr<AgentSnapshot>(new AgentSnapshot(basis));
  ++running->revision_;
  running->pending_effect->running = true;
  program_->effect->running = true;
  committed_ = visible_ = std::move(running);
  return true;
}

bool AgentStreamSession::start_openui_mutation(const AgentSnapshot& basis) {
  if (evaluating_ || visible_.get() != &basis || !basis.pending_effect ||
      basis.pending_effect->running || !basis.pending_effect->request ||
      basis.pending_effect->request->kind != OpenUIRequest::Kind::Mutation) return false;
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  copy->effect->running = true;
  return publish_openui(std::move(copy), true);
}

bool AgentStreamSession::complete_openui_mutation(const AgentSnapshot& running, bool success,
                                                  std::string_view response) {
  if (evaluating_ || visible_.get() != &running || !running.pending_effect ||
      !running.pending_effect->running || !running.pending_effect->request || response.size() > limit) return false;
  const auto& request = *running.pending_effect->request;
  std::string result;
  try {
    if (success) {
      auto data = canonical_update(response, 23); // reserve a level for the status object
      if (!data) return false;
      result = R"({"status":"success","data":)" + *data + "}";
    } else {
      if (response.find('\0') != response.npos ||
          !vstr_utf8_valid(vstr_from_buf(response.data(), response.size()))) return false;
      result = R"({"status":"error","error":)" + quote(response) + "}";
    }
    if (result.size() > limit) return false;
  } catch (const std::invalid_argument&) {
    return false;
  }
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  copy->results[request.name] = {request.kind, request.tool, request.arguments, std::move(result), true};
  if (!success) copy->running.clear();
  copy->effect.reset();
  return advance_openui(std::move(copy));
}

bool AgentStreamSession::resume_openui_action(const AgentSnapshot& basis, bool success,
                                              std::string_view result) {
  if (evaluating_ || !program_ || visible_.get() != &basis || !basis.pending_effect ||
      (success && basis.pending_effect->running && basis.pending_effect->request)) return false;
  auto copy = std::make_shared<detail::OpenUIProgram>(*program_);
  const auto& request = basis.pending_effect->request;
  if (!success) {
    copy->running.clear();
  } else if (request) {
    auto canonical = canonical_update(result);
    if (!canonical) return false;
    copy->results[request->name] = {request->kind, request->tool, request->arguments, std::move(*canonical)};
  }
  copy->effect.reset();
  return advance_openui(std::move(copy));
}

bool AgentStreamSession::advance_openui(std::shared_ptr<detail::OpenUIProgram> copy) {
  using K = OpenUIAction::Kind;
  // Stage a local segment in isolation. Re-evaluate operands in order,
  // including tool arguments, rather than reusing pre-click values.
  AgentSnapshot scratch;
  detail::Eval eval{*copy, scratch, true, library_, components_, &functions_, &actions_, url_events_};
  try {
    EvaluationScope scope(evaluating_);
    while (copy->cursor < copy->running.size()) {
      const auto& step = copy->running[copy->cursor++];
      const auto& target = step.action.target;
      eval.locals = step.row ? *step.row : detail::LoopValues{};
      eval.values.clear();
      eval.reads.clear();
      scratch.requests.clear();
      if (step.action.kind == K::Set) {
        copy->state[target] = eval.value(*step.argument, 0);
      } else if (step.action.kind == K::Reset) {
        if (target.front() == ':') copy->fields.erase(target);
        else copy->state.erase(target);
      } else {
        if (step.action.kind == K::Run) {
          eval.data(target, eval.lookup(target), 0);
          copy->effect.emplace().request = scratch.requests.back();
        } else {
          copy->effect = eval.event(*step.argument, 0);
          if (!copy->effect) return false;
          // Reuse the event evaluation cache. A selected default can refer
          // to a pure host function. Reviewing or claiming the event later
          // must neither call it again nor change the reviewed payload.
          size_t remaining = limit;
          for (const auto& variable : copy->running_variables) {
            const auto json = eval.value({Kind::Ref,variable}, 0);
            if (json.size() > remaining) return false;
            remaining -= json.size();
            copy->effect->state_variables.emplace(variable, gUIkits::JsonValue::parse(json));
          }
          if (step.action.kind == K::ToAssistant && !copy->running_item.empty()) {
            auto& context = copy->effect->params["context"];
            std::string prefix;
            if (!context.is_null()) prefix = (context.is_string() ? context.get<std::string>() : context.dump()) + "\n";
            context = prefix + "Selected item: " + gUIkits::JsonValue(copy->running_item).dump();
          }
        }
        copy->effect->form_name = copy->running_form;
        if (!copy->effect->request && !detail::valid_openui_event(*copy->effect)) return false;
        break;
      }
      if (!scratch.diagnostics.empty()) return false;
    }
    if (!scratch.diagnostics.empty()) return false;
  } catch (const Missing&) {
    return false;
  } catch (const std::invalid_argument&) {
    return false;
  } catch (const std::runtime_error&) {
    return false;
  }
  if (!copy->effect) {
    copy->running.clear();
    copy->running_variables.clear();
    copy->cursor = 0;
  }
  return publish_openui(std::move(copy), true);
}
} // namespace openui
