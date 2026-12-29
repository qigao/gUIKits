#pragma once

#include <gUIkits/json_value.h>
#include <openui/export.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace openui {

// The two libraries share the language runtime but map positional component
// arguments differently. Both use "Stack" as the reference parser root.
// ReactUI sessions can add individual Native components under unused names
// with AgentStreamSession::register_openui_native_component().
enum class OpenUILibrary { Native, ReactUI };
struct OpenUIDiagnostic {
  std::string code, component, path, statement_id, message;
  bool warning = false;
};
OPENUI_API std::string openui_schema(OpenUILibrary library = OpenUILibrary::Native);
OPENUI_API std::string openui_prompt(OpenUILibrary library = OpenUILibrary::Native);
OPENUI_API std::string openui_edit_prompt(OpenUILibrary library = OpenUILibrary::Native);

// Parameters are positional in the program, named in the host callback.
// A default also makes a parameter optional. An omitted optional parameter
// without a default is absent from the callback's object.
enum class OpenUIType { Any, Number, String, Boolean, Array, Object };
struct OpenUIParameter {
  std::string name;
  OpenUIType type;
  std::optional<gUIkits::JsonValue> default_value;
  bool optional = false;
  std::vector<std::string> choices; // optional enum for string parameters
};
struct OpenUIFunction {
  std::string name, description; // Name without the @ prefix
  std::vector<OpenUIParameter> params;
  OpenUIType returns = OpenUIType::Any;
  std::function<gUIkits::JsonValue(const gUIkits::JsonValue::Object&)> invoke;
};

// A declaration only. Invoking @Name(...) proposes a named event for
// review by the host. Parsing and previewing never dispatch events.
struct OpenUIActionDefinition {
  std::string name, description;
  std::vector<OpenUIParameter> params;
};

// Merge complete assignments by name. Syntax/size failures return nullopt.
// A live session additionally validates the resulting UI before publishing.
OPENUI_API std::optional<std::string> merge_openui_statements(std::string_view existing, std::string_view patch);

using OpenUIAttributes = std::vector<std::pair<std::string, std::string>>;
// Assistant context as {formState: {...}} or the react-ui chat array [{...}].
enum class OpenUIStateFormat { FormState, Chat };
struct OpenUIMessage {
  std::string content;
  // Preserve the exact body, whether plain text or serialized JSON.
  std::optional<std::string> context;
  OpenUIAttributes attributes;
  bool end = false;
};

// Parse a complete message or the entire received prefix. While streaming,
// hold an unfinished marker line until a newline or the final parse.
OPENUI_API OpenUIMessage parse_openui_message(std::string_view bytes, bool streaming = false);
OPENUI_API std::string build_openui_message(const OpenUIMessage& message);

struct OpenUIRequest {
  enum class Kind { Query, Mutation };
  Kind kind;
  std::string name, tool, arguments; // arguments is a JSON object
  double refresh_seconds = 0; // zero means one read per argument set
  std::vector<std::string> dependencies; // queries used to compute inputs
  bool has_result = false; // a fallback does not count as a response
};

// Copy to a worker if needed. Return it to the session owner with the result.
// A ticket is valid for one outstanding read of this exact request.
struct OpenUIQueryCall {
  std::uint64_t generation, sequence;
  OpenUIRequest request;
};

struct OpenUIAction {
  enum class Kind { Set, Reset, Run, ToAssistant, Custom, OpenUrl };
  Kind kind;
  std::string target; // $variable, request or registered action name
  std::string value;  // first-step JSON preview of Set, message or event params
};

struct OpenUIField {
  std::string id;
  std::variant<std::string, bool, gUIkits::JsonValue> value;
};

// A compound field has one public identity and one atomic form value, even
// when the native view contains several independently focusable editors.
struct OpenUIGroup {
  enum class Kind { Checks, Switches, Single, Multiple, Slider, Date, DateRange, Table, Radios };
  struct Item {
    std::string key, label, description;
    bool disabled = false;
  };
  struct Column {
    std::string key, label, type;
    std::vector<Item> options;
  };
  Kind kind;
  std::vector<Item> items;
  gUIkits::JsonValue value;
  double min = 0, max = 0, step = 0;
  std::vector<Column> columns;
};

// Library metadata is separate from native control IDs and $bindings.
struct OpenUIControlInfo {
  std::string component, form, field, style;
  gUIkits::JsonValue::Object rules;
  std::string validation_error;
  int height = 0;
  std::string gap, align, justify;
  bool wrap = false;
  std::shared_ptr<const OpenUIGroup> group;
  // Card selection metadata is data only. Custom actions keep their declared parameters.
  gUIkits::JsonValue::Object item_context;
  // CardHeader and InlineHeader keep the public plain text fallback. Split
  // at the original title boundary, even if either part contains newlines.
  std::optional<std::size_t> title_bytes;
};

// A paused action. A request carries the exact arguments at @Run time.
// Otherwise event_type and params hold the resolved action event, and
// message holds its humanFriendlyMessage (empty except for @ToAssistant).
struct OpenUIEffect {
  std::optional<OpenUIRequest> request;
  std::string message;
  bool running = false; // host claimed this mutation or event for delivery
  std::string event_type;
  gUIkits::JsonValue::Object params;
  std::string form_name; // scope only, no fields are included implicitly
  gUIkits::JsonValue::Object state_variables; // host-selected $names, frozen at this step
};

namespace detail { struct OpenUIProgram; }

} // namespace openui
