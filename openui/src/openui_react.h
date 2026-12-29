#pragma once

#include "openui_internal.h"

#include <deque>
#include <map>
#include <set>

namespace openui::detail {

template<class T> struct Scope {
  T& current;
  T previous;
  Scope(T& slot, T next) : current(slot), previous(std::exchange(slot, std::move(next))) {}
  Scope(const Scope&) = delete;
  ~Scope() { current = std::move(previous); }
};

enum class Kind { Literal, Ref, Call, Object, Array, Member, Index, Binary, Unary, Conditional };
struct Missing { std::string name; };
enum class EachKind { Data, Children, Tabs, Accordion };
struct Expr {
  Kind kind;
  std::string name;
  std::vector<Expr> args;
  std::vector<std::string> keys;
  bool diagram_draft = false;
};

std::string react_signatures(bool display_only);
bool interactive_react_component(std::string_view name);
bool react_component_name(std::string_view name);
struct ReactProp {
  const char* name;
  std::string_view type;
  bool optional = false;
  std::string_view choices;
  const char* default_json = nullptr;
};
struct ReactSignature {
  std::string_view name;
  std::vector<ReactProp> props;
};
const ReactSignature* react_signature(std::string_view name);
bool react_choice(std::string_view choices, std::string_view value);
gUIkits::JsonValue react_chart(std::string_view name, const gUIkits::JsonValue& props, bool preview);
std::string react_validation_error(const OpenUIControlInfo& info, const std::string& text,
                                   std::optional<size_t> selections = {});
size_t group_binding(std::string_view component);
bool group_component(std::string_view component);
void make_group(OpenUIControlInfo& info, const gUIkits::JsonValue& props,
                const std::optional<std::string>& local);
bool valid_group_edit(const OpenUIGroup& group, const gUIkits::JsonValue& next);
void make_date_or_table(OpenUIGroup& group, OpenUIControlInfo& info, const gUIkits::JsonValue& props,
                        gUIkits::JsonValue initial);
bool valid_date_or_table(const OpenUIGroup& group, const gUIkits::JsonValue& next);
struct LocalField {
  std::string component, json;
};
using LocalFields = std::map<std::string, LocalField>;
bool read_local_field(LocalFields& out, const std::string& key, const gUIkits::JsonValue& entry);
gUIkits::JsonValue local_form_state(const LocalFields& fields);
bool sync_local_fields(LocalFields& fields, const AgentSnapshot& model, bool restoring);

// Both libraries share the parser, state, call limits, expression evaluator
// and action planner. This adapter only maps positional props to native nodes.
struct ComponentContext {
  ComponentContext(bool interactive, AgentSnapshot& output, const NativeComponents& components)
      : extensions(components), raw(interactive), model(output) {}
  const NativeComponents& extensions;
  const bool raw;
  AgentSnapshot& model;
  const Expr* preview_expr = nullptr;
  bool previewed_panel = false;
  bool defer_missing = false;
  size_t deferred = 0;
  void missing(const Missing& ref) {
    if (defer_missing) ++deferred;
    else report_openui(model, {"unresolved", {}, {}, ref.name, "Unresolved: " + ref.name});
  }
  std::string_view statement;
  void diagnose(const char* code, const std::string& name, std::string path = {}) {
    report_openui(model, {code, name, std::move(path), std::string(statement)});
  }
  size_t charts = 0;
  std::set<std::string> ids;
  std::map<std::string, std::string> bindings;
  std::map<std::string, OpenUIControlInfo> control_info;
  std::set<std::string> anonymous;

  virtual void visit(size_t depth) = 0;
  virtual const Expr& lookup(const std::string& key) = 0;
  virtual std::string value(const Expr& expr, size_t depth) = 0;
  virtual std::string each(const Expr& expr, size_t depth, EachKind kind) = 0;
  virtual std::string children(const Expr& expr, size_t depth) = 0;
  virtual std::string component(const Expr& expr, size_t depth, std::string id) = 0;
  virtual void plan_button(const std::string& id, const Expr& action, size_t depth) = 0;
  virtual void plan_reset(const std::string& id, const std::string& binding) = 0;
  virtual void bind_field(const std::string& id, const std::string& binding) = 0;
  virtual std::optional<std::string> field_value(const std::string& binding, const std::string& type) const = 0;

  std::string react_component(const Expr& expr, size_t depth, std::string id);
  std::string panel_item(const Expr& expr, size_t depth, EachKind kind);
  void describe_extension(const std::string& id, const std::string& name, const NativeSignature& spec);
  std::string native_component(const Expr& expr, size_t depth, std::string id,
                               const NativeSignature& spec, bool extension);
  std::optional<std::string> react_data(const Expr& expr, size_t depth);

protected:
  ~ComponentContext() = default;

private:
  std::deque<Expr> generated_actions;
  std::string form, field_label, button_prefix;
  struct Collection {
    std::string id, item;
    const Expr* action = nullptr;
    size_t index = 0;
    bool numbered = false;
  } collection;
  std::set<std::string> field_keys, form_names;
  size_t button_index = 0;
  const Expr& resolve(const Expr& expr, size_t depth);
  void react_table(const Expr& columns, size_t depth, const std::string& id, gUIkits::JsonValue& node);
  std::string react_collection(const Expr& expr, size_t depth, const std::string& id,
                               const gUIkits::JsonValue& props, gUIkits::JsonValue node);
};

} // namespace openui::detail
