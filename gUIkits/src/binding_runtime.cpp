#include <gUIkits/binding_runtime.h>

#include <gUIkits/box.h>
#include <gUIkits/element.h>
#include <gUIkits/keyed_repeater.h>
#include <gUIkits/style_property.h>
#include <gUIkits/text_value_widget.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/virtual_window.h>
#include <gUIkits/widget.h>
#include <gUIkits/widget_registry.h>
#include <gUIkits/widgets/badge_widget.h>
#include <gUIkits/widgets/button_widget.h>
#include <gUIkits/widgets/checkbox_widget.h>
#include <gUIkits/widgets/dropdown_widget.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/label_widget.h>
#include <gUIkits/widgets/select_widget.h>
#include <gUIkits/widgets/slider_widget.h>
#include <gUIkits/widgets/switch_widget.h>
#include <gUIkits/widgets/tabs_widget.h>
#include <gUIkits/widgets/textarea_widget.h>

#include <graphics/cmeta_types.h>
#include <expression/mir_program.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace gUIkits {

namespace {

enum class InputKind : std::uint8_t { Number, Bool, String, List };

struct InputRecord {
  InputKind kind = InputKind::Number;
  std::uint64_t version = 0;
};

std::string format_number(double value, const std::string& suffix) {
  if (!std::isfinite(value)) {
    throw std::runtime_error("UI binding produced a non-finite number");
  }
  std::ostringstream stream;
  stream << std::setprecision(15) << value;
  return stream.str() + suffix;
}

void validate_custom_property_name(const std::string& property) {
  if (property.size() < 3 || property[0] != '-' || property[1] != '-') {
    throw std::invalid_argument(
        "bound CSS custom property names must start with --");
  }
}

struct ClassTarget {
  std::string name;
  bool previous = false;
};

struct ClassListTarget {
  std::string previous;
};

struct UtilityTarget {
  std::string name;
  bool previous = false;
};

struct UtilityListTarget {
  std::string previous;
};

struct AttributeTarget {
  std::string name;
  std::optional<std::string> previous;
  std::string true_value;
  std::string false_value;
};

struct TextTarget {
  std::string previous;
};

struct ValueObserverRegistration {
  explicit ValueObserverRegistration(TextValueWidget& target) : widget(target) {}

  ~ValueObserverRegistration() {
    if (id != 0) {
      widget.remove_edit_observer(id);
    }
  }

  TextValueWidget& widget;
  TextValueObserverId id = 0;
};

struct ValueTarget {
  TextValueWidget* widget = nullptr;
  std::string previous;
  std::shared_ptr<ValueObserverRegistration> observer;
};

struct WidgetChangeObserverRegistration {
  explicit WidgetChangeObserverRegistration(Widget& target) : widget(target) {}

  ~WidgetChangeObserverRegistration() {
    if (id != 0) {
      widget.remove_change_observer(id);
    }
  }

  Widget& widget;
  Widget::ChangeObserverId id = 0;
};

struct CheckedTarget {
  CheckboxWidget* checkbox = nullptr;
  SwitchWidget* toggle = nullptr;
  bool previous = false;
  std::shared_ptr<WidgetChangeObserverRegistration> observer;
};

struct SelectedTarget {
  DropdownWidget* dropdown = nullptr;
  SelectWidget* select = nullptr;
  TabsWidget* tabs = nullptr;
  std::string previous;
  std::shared_ptr<WidgetChangeObserverRegistration> observer;
};

struct VisibleTarget {
  bool previous = true;
};

struct DisabledTarget {
  bool previous_disabled = false;
  std::optional<std::string> previous_aria;
};

enum class RepeatBindingKind : std::uint8_t {
  Text,
  Classes,
  ClassToggle,
  Attribute,
  Visible,
  Disabled,
};

struct RepeatLocalBinding {
  RepeatBindingKind kind = RepeatBindingKind::Text;
  std::string target_name;
  std::string field_name;
};

struct RepeatRowInstance {
  Element* root = nullptr;
  std::vector<std::pair<Element*, RepeatLocalBinding>> bindings;
};

struct RepeatState {
  Box* box = nullptr;
  Element* host = nullptr;
  std::string key_field;
  std::string item_alias;
  UiNodeDefinition template_root;
  std::optional<WidgetRegistry> registry;
  std::size_t key_capacity = UiKeyedRepeater::kDefaultKeyCapacity;
  bool virtualized = false;
  float item_height = 0.0f;
  float gap = 0.0f;
  std::size_t overscan = 3;
  Element* top_spacer = nullptr;
  Element* window_container = nullptr;
  Element* bottom_spacer = nullptr;
  VirtualWindowSlice last_slice{};
  float last_scroll_y = 0.0f;
  float last_viewport_height = 0.0f;
  bool slice_initialized = false;
  std::unique_ptr<UiKeyedRepeater> repeater;
  std::unordered_map<Element*, RepeatRowInstance> rows;
  UiBindingTargets::RepeatItemClickCallback click_callback;
};

struct RepeatTarget {
  std::shared_ptr<RepeatState> state;
};

struct CustomPropertyTarget {
  std::string name;
  std::optional<std::string> previous;
  std::string suffix;
};

struct StyleNumberTarget {
  const RegisteredStyleProperty* property = nullptr;
  std::optional<float> previous;
};

using BindingTarget =
    std::variant<ClassTarget, ClassListTarget, UtilityTarget,
                 UtilityListTarget, AttributeTarget, TextTarget, ValueTarget,
                 CheckedTarget, SelectedTarget, VisibleTarget, DisabledTarget,
                 RepeatTarget, CustomPropertyTarget, StyleNumberTarget>;

enum class BindingSource : std::uint8_t {
  StringInput,
  BoolInput,
  ListInput,
  BoolExpression,
  NumberExpression,
};

std::string unwrap_item_binding(const std::string& raw,
                                const std::string& alias) {
  std::string expr;
  if (raw.size() >= 3 && raw[0] == '$' &&
      ((raw[1] == '{' && raw.back() == '}') ||
       (raw[1] == '(' && raw.back() == ')'))) {
    expr = raw.substr(2, raw.size() - 3);
  } else if (raw.size() >= 2 && raw[0] == '$') {
    expr = raw.substr(1);
  } else {
    return {};
  }
  const auto first = expr.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  const auto last = expr.find_last_not_of(" \t\r\n");
  expr = expr.substr(first, last - first + 1);
  const std::string prefix = alias + ".";
  if (expr.rfind(prefix, 0) != 0 || expr.size() <= prefix.size()) {
    return {};
  }
  return expr.substr(prefix.size());
}

void collect_repeat_row_bindings(const UiNodeDefinition& def, Element& elem,
                                 const std::string& alias,
                                 RepeatRowInstance& row) {
  for (const auto& [name, value] : def.properties) {
    if (name.rfind("bind.", 0) != 0) continue;
    const auto* raw = std::get_if<std::string>(&value);
    if (!raw) continue;
    const std::string field = unwrap_item_binding(*raw, alias);
    if (field.empty()) continue;
    const std::string target = name.substr(5);
    if (target == "text") {
      row.bindings.emplace_back(
          &elem, RepeatLocalBinding{RepeatBindingKind::Text, {}, field});
    } else if (target == "classes") {
      row.bindings.emplace_back(
          &elem, RepeatLocalBinding{RepeatBindingKind::Classes, {}, field});
    } else if (target == "visible") {
      row.bindings.emplace_back(
          &elem, RepeatLocalBinding{RepeatBindingKind::Visible, {}, field});
    } else if (target == "disabled") {
      row.bindings.emplace_back(
          &elem, RepeatLocalBinding{RepeatBindingKind::Disabled, {}, field});
    } else if (target.rfind("class_", 0) == 0 && target.size() > 6) {
      row.bindings.emplace_back(
          &elem,
          RepeatLocalBinding{RepeatBindingKind::ClassToggle, target.substr(6), field});
    } else if (target.rfind("attr_", 0) == 0 && target.size() > 5) {
      row.bindings.emplace_back(
          &elem,
          RepeatLocalBinding{RepeatBindingKind::Attribute, target.substr(5), field});
    }
  }

  // Walk non-widget-owned children in lockstep with def.children.
  std::vector<Element*> app_children;
  app_children.reserve(elem.children().size());
  for (auto* child : elem.children()) {
    auto* child_elem = static_cast<Element*>(child);
    if (child_elem && !child_elem->is_widget_owned()) {
      app_children.push_back(child_elem);
    }
  }
  const std::size_t count = std::min(def.children.size(), app_children.size());
  for (std::size_t i = 0; i < count; ++i) {
    collect_repeat_row_bindings(def.children[i], *app_children[i], alias, row);
  }
}

void project_element_text(Element& elem, const std::string& text) {
  if (auto* label = dynamic_cast<LabelWidget*>(elem.widget)) {
    if (label->text() != text) label->set_text(text);
  } else if (auto* button = dynamic_cast<ButtonWidget*>(elem.widget)) {
    if (button->text() != text) button->set_text(text);
  } else if (auto* badge = dynamic_cast<BadgeWidget*>(elem.widget)) {
    if (badge->text() != text) badge->set_text(text);
  }
  if (elem.text() != text) {
    elem.set_text(text);
  }
}

void project_element_disabled(Element& elem, bool disabled) {
  if (disabled) {
    elem.set_attribute("disabled");
  } else {
    elem.remove_attribute("disabled");
  }
  elem.set_attribute("aria-disabled", disabled ? "true" : "false");
  elem.set_state("disabled", disabled);
  if (auto* w = dynamic_cast<ButtonWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  } else if (auto* w = dynamic_cast<InputWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  } else if (auto* w = dynamic_cast<TextAreaWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  } else if (auto* w = dynamic_cast<CheckboxWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  } else if (auto* w = dynamic_cast<SwitchWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  } else if (auto* w = dynamic_cast<SliderWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  } else if (auto* w = dynamic_cast<SelectWidget*>(elem.widget)) {
    if (w->is_disabled() != disabled) w->set_disabled(disabled);
  }
}

std::string resolve_item_key(const UiListItem& item,
                             const std::string& key_field) {
  if (!key_field.empty()) {
    const std::string from_field = item.field_string(key_field);
    if (!from_field.empty()) return from_field;
  }
  return item.key;
}

std::string target_key(const Element& target, const BindingTarget& binding_target) {
  const auto address = reinterpret_cast<std::uintptr_t>(&target);
  return std::visit(
      [address](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        std::string prefix;
        std::string name;
        if constexpr (std::is_same_v<T, ClassTarget>) {
          prefix = "class:";
          name = value.name;
        } else if constexpr (std::is_same_v<T, ClassListTarget>) {
          prefix = "classes:";
        } else if constexpr (std::is_same_v<T, UtilityTarget>) {
          prefix = "utility:";
          name = value.name;
        } else if constexpr (std::is_same_v<T, UtilityListTarget>) {
          prefix = "utilities:";
        } else if constexpr (std::is_same_v<T, AttributeTarget>) {
          prefix = "attribute:";
          name = value.name;
        } else if constexpr (std::is_same_v<T, TextTarget>) {
          prefix = "text:";
        } else if constexpr (std::is_same_v<T, ValueTarget>) {
          prefix = "value:";
        } else if constexpr (std::is_same_v<T, CheckedTarget>) {
          prefix = "checked:";
        } else if constexpr (std::is_same_v<T, SelectedTarget>) {
          prefix = "selected:";
        } else if constexpr (std::is_same_v<T, VisibleTarget>) {
          prefix = "visible:";
        } else if constexpr (std::is_same_v<T, DisabledTarget>) {
          prefix = "disabled:";
        } else if constexpr (std::is_same_v<T, RepeatTarget>) {
          prefix = "repeat:";
        } else if constexpr (std::is_same_v<T, CustomPropertyTarget>) {
          prefix = "custom-property:";
          name = value.name;
        } else {
          prefix = "style-property:";
          name = value.property && value.property->css_name
                     ? value.property->css_name
                     : "";
        }
        return std::to_string(address) + ":" + prefix + name;
      },
      binding_target);
}

}  // namespace

std::string UiListItem::field_string(const std::string& name,
                                     const std::string& fallback) const {
  const auto it = fields.find(name);
  if (it == fields.end()) return fallback;
  if (const auto* s = std::get_if<std::string>(&it->second)) return *s;
  if (const auto* b = std::get_if<bool>(&it->second)) return *b ? "true" : "false";
  if (const auto* n = std::get_if<double>(&it->second)) {
    return std::isfinite(*n) ? format_number(*n, "") : fallback;
  }
  return fallback;
}

bool UiListItem::field_bool(const std::string& name, bool fallback) const {
  const auto it = fields.find(name);
  if (it == fields.end()) return fallback;
  if (const auto* b = std::get_if<bool>(&it->second)) return *b;
  if (const auto* n = std::get_if<double>(&it->second)) return *n != 0.0;
  if (const auto* s = std::get_if<std::string>(&it->second)) {
    return !s->empty() && *s != "false" && *s != "0";
  }
  return fallback;
}

double UiListItem::field_number(const std::string& name, double fallback) const {
  const auto it = fields.find(name);
  if (it == fields.end()) return fallback;
  if (const auto* n = std::get_if<double>(&it->second)) {
    return std::isfinite(*n) ? *n : fallback;
  }
  if (const auto* b = std::get_if<bool>(&it->second)) return *b ? 1.0 : 0.0;
  return fallback;
}

struct UiDataContext::Impl {
  explicit Impl(std::function<void()> callback)
      : invalidated(std::move(callback)) {}

  void validate_name(const std::string& name) const {
    if (name.empty()) {
      throw std::invalid_argument("UI input name must not be empty");
    }
  }

  void validate_kind(const std::string& name, InputKind kind) const {
    auto it = records.find(gUIkits::graphics::Symbol(name));
    if (it != records.end() && it->second.kind != kind) {
      throw std::invalid_argument("UI input type cannot change: " + name);
    }
  }

  std::uint64_t commit(gUIkits::graphics::Symbol name, InputKind kind) {
    ++global_revision;
    records[name] = {kind, global_revision};
    if (invalidated) {
      invalidated();
    }
    return global_revision;
  }

  std::unordered_map<gUIkits::graphics::Symbol, InputRecord, gUIkits::graphics::SymbolHash> records;
  std::unordered_map<gUIkits::graphics::Symbol, double, gUIkits::graphics::SymbolHash> numeric_values;
  std::unordered_map<gUIkits::graphics::Symbol, std::string, gUIkits::graphics::SymbolHash> string_values;
  std::unordered_map<gUIkits::graphics::Symbol, UiListModel, gUIkits::graphics::SymbolHash> list_values;
  std::function<void()> invalidated;
  std::function<bool(gUIkits::graphics::Symbol)> input_in_use;
  std::uint64_t global_revision = 0;
};

UiDataContext::UiDataContext(std::function<void()> invalidated)
    : impl_(std::make_unique<Impl>(std::move(invalidated))) {}

UiDataContext::~UiDataContext() = default;

void UiDataContext::set_number(const std::string& name, double value) {
  impl_->validate_name(name);
  if (!std::isfinite(value)) {
    throw std::invalid_argument("UI numeric inputs must be finite");
  }
  impl_->validate_kind(name, InputKind::Number);
  const gUIkits::graphics::Symbol symbol(name);
  auto it = impl_->numeric_values.find(symbol);
  if (it != impl_->numeric_values.end() && it->second == value) {
    return;
  }
  impl_->numeric_values[symbol] = value;
  impl_->commit(symbol, InputKind::Number);
}

void UiDataContext::set_bool(const std::string& name, bool value) {
  impl_->validate_name(name);
  impl_->validate_kind(name, InputKind::Bool);
  const gUIkits::graphics::Symbol symbol(name);
  const double numeric = value ? 1.0 : 0.0;
  auto it = impl_->numeric_values.find(symbol);
  if (it != impl_->numeric_values.end() && it->second == numeric) {
    return;
  }
  impl_->numeric_values[symbol] = numeric;
  impl_->commit(symbol, InputKind::Bool);
}

void UiDataContext::set_string(const std::string& name, std::string value) {
  impl_->validate_name(name);
  impl_->validate_kind(name, InputKind::String);
  const gUIkits::graphics::Symbol symbol(name);
  auto it = impl_->string_values.find(symbol);
  if (it != impl_->string_values.end() && it->second == value) {
    return;
  }
  impl_->string_values[symbol] = std::move(value);
  impl_->commit(symbol, InputKind::String);
}

void UiDataContext::set_list(const std::string& name, UiListModel items) {
  impl_->validate_name(name);
  if (items.size() > kMaxListItems) {
    throw std::invalid_argument("UI list input exceeds maximum item count: " + name);
  }
  for (const auto& item : items) {
    for (const auto& [field_name, field_value] : item.fields) {
      if (const auto* number = std::get_if<double>(&field_value)) {
        if (!std::isfinite(*number)) {
          throw std::invalid_argument("UI list numeric field must be finite: " + field_name);
        }
      }
    }
  }
  impl_->validate_kind(name, InputKind::List);
  const gUIkits::graphics::Symbol symbol(name);
  auto it = impl_->list_values.find(symbol);
  if (it != impl_->list_values.end() && it->second == items) {
    return;
  }
  impl_->list_values[symbol] = std::move(items);
  impl_->commit(symbol, InputKind::List);
}

bool UiDataContext::commit_existing_number(const std::string& name,
                                           double value) noexcept {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  auto stored = impl_->numeric_values.find(symbol);
  if (record == impl_->records.end() || stored == impl_->numeric_values.end() ||
      record->second.kind != InputKind::Number || !std::isfinite(value) ||
      impl_->global_revision == std::numeric_limits<std::uint64_t>::max()) {
    std::terminate();
  }
  if (stored->second == value) {
    return false;
  }
  stored->second = value;
  record->second.version = ++impl_->global_revision;
  return true;
}

bool UiDataContext::commit_existing_bool(const std::string& name,
                                         bool value) noexcept {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  auto stored = impl_->numeric_values.find(symbol);
  if (record == impl_->records.end() || stored == impl_->numeric_values.end() ||
      record->second.kind != InputKind::Bool ||
      impl_->global_revision == std::numeric_limits<std::uint64_t>::max()) {
    std::terminate();
  }
  const double numeric = value ? 1.0 : 0.0;
  if (stored->second == numeric) {
    return false;
  }
  stored->second = numeric;
  record->second.version = ++impl_->global_revision;
  return true;
}

bool UiDataContext::commit_existing_string(const std::string& name,
                                           std::string& value) noexcept {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  auto stored = impl_->string_values.find(symbol);
  if (record == impl_->records.end() || stored == impl_->string_values.end() ||
      record->second.kind != InputKind::String ||
      impl_->global_revision == std::numeric_limits<std::uint64_t>::max()) {
    std::terminate();
  }
  if (stored->second == value) {
    return false;
  }
  stored->second.swap(value);
  record->second.version = ++impl_->global_revision;
  return true;
}

bool UiDataContext::commit_existing_list(const std::string& name,
                                         UiListModel& value) noexcept {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  auto stored = impl_->list_values.find(symbol);
  if (record == impl_->records.end() || stored == impl_->list_values.end() ||
      record->second.kind != InputKind::List ||
      value.size() > kMaxListItems ||
      impl_->global_revision == std::numeric_limits<std::uint64_t>::max()) {
    std::terminate();
  }
  if (stored->second == value) {
    return false;
  }
  stored->second.swap(value);
  record->second.version = ++impl_->global_revision;
  return true;
}

bool UiDataContext::erase(const std::string& name) {
  const gUIkits::graphics::Symbol symbol(name);
  if (impl_->input_in_use && impl_->input_in_use(symbol)) {
    throw std::invalid_argument("cannot erase UI input while it is bound: " +
                                name);
  }
  if (impl_->records.erase(symbol) == 0) {
    return false;
  }
  impl_->numeric_values.erase(symbol);
  impl_->string_values.erase(symbol);
  impl_->list_values.erase(symbol);
  ++impl_->global_revision;
  if (impl_->invalidated) {
    impl_->invalidated();
  }
  return true;
}

bool UiDataContext::contains(const std::string& name) const {
  return impl_->records.count(gUIkits::graphics::Symbol(name)) > 0;
}

std::uint64_t UiDataContext::revision() const {
  return impl_->global_revision;
}

double UiDataContext::number(const std::string& name) const {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  if (record == impl_->records.end()) {
    throw std::invalid_argument("UI input does not exist: " + name);
  }
  if (record->second.kind != InputKind::Number) {
    throw std::invalid_argument("UI input is not a number: " + name);
  }
  return impl_->numeric_values.at(symbol);
}

bool UiDataContext::boolean(const std::string& name) const {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  if (record == impl_->records.end()) {
    throw std::invalid_argument("UI input does not exist: " + name);
  }
  if (record->second.kind != InputKind::Bool) {
    throw std::invalid_argument("UI input is not a bool: " + name);
  }
  return impl_->numeric_values.at(symbol) != 0.0;
}

const std::string& UiDataContext::string(const std::string& name) const {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  if (record == impl_->records.end()) {
    throw std::invalid_argument("UI input does not exist: " + name);
  }
  if (record->second.kind != InputKind::String) {
    throw std::invalid_argument("UI input is not a string: " + name);
  }
  return impl_->string_values.at(symbol);
}

const UiListModel& UiDataContext::list(const std::string& name) const {
  const gUIkits::graphics::Symbol symbol(name);
  auto record = impl_->records.find(symbol);
  if (record == impl_->records.end()) {
    throw std::invalid_argument("UI input does not exist: " + name);
  }
  if (record->second.kind != InputKind::List) {
    throw std::invalid_argument("UI input is not a list: " + name);
  }
  return impl_->list_values.at(symbol);
}

struct UiBindingRuntime::Impl {
  struct Binding {
    UiBindingId id = 0;
    Element* element = nullptr;
    BindingTarget target;
    BindingSource source = BindingSource::StringInput;
    gUIkits::graphics::Symbol string_input;
    std::vector<gUIkits::graphics::Symbol> dependencies;
    std::vector<const double*> numeric_inputs;
    std::vector<double> numeric_slots;
    std::vector<std::uint64_t> observed_versions;
    std::shared_ptr<const gUIkits::expression::MirExpressionProgram> program;
    std::string owned_target_key;
    bool applied = false;
  };

  explicit Impl(std::function<void()> invalidated)
      : invalidated_callback(std::move(invalidated)),
        data(invalidated_callback) {
    data.impl_->input_in_use = [this](gUIkits::graphics::Symbol input) {
      return std::any_of(bindings.begin(), bindings.end(),
                         [input](const Binding& binding) {
                           return std::find(binding.dependencies.begin(),
                                            binding.dependencies.end(),
                                            input) != binding.dependencies.end();
                         });
    };
  }

  const InputRecord& require_input(const std::string& name, InputKind kind) const {
    const gUIkits::graphics::Symbol symbol(name);
    auto it = data.impl_->records.find(symbol);
    if (it == data.impl_->records.end()) {
      throw std::invalid_argument("UI binding references a missing input: " +
                                  name);
    }
    if (it->second.kind != kind) {
      throw std::invalid_argument(
          "UI binding input has an incompatible type: " + name);
    }
    return it->second;
  }

  void attach_expression(
      const std::vector<std::string>& names,
      std::shared_ptr<const gUIkits::expression::MirExpressionProgram> program,
      Binding& binding) const {
    if (!program || program->names() != names) {
      throw std::invalid_argument(
          "compiled MIR UI binding inputs do not match its dependencies");
    }
    binding.dependencies.reserve(names.size());
    binding.numeric_inputs.reserve(names.size());
    binding.numeric_slots.resize(names.size());
    for (const auto& name : names) {
      const gUIkits::graphics::Symbol symbol(name);
      auto it = data.impl_->records.find(symbol);
      if (it == data.impl_->records.end() ||
          (it->second.kind != InputKind::Number && it->second.kind != InputKind::Bool)) {
        throw std::invalid_argument(
            "MIR UI expression requires declared numeric or bool inputs: " + name);
      }
      binding.dependencies.push_back(symbol);
      binding.numeric_inputs.push_back(&data.impl_->numeric_values.at(symbol));
    }
    binding.program = std::move(program);
  }

  void compile_expression(const std::string& expression, Binding& binding) {
    const auto names = gUIkits::expression::MirExpressionProgram::collect_variables(expression);
    ++expression_compile_count;
    auto program = gUIkits::expression::MirExpressionProgram::compile(expression, names);
    if (!program) {
      throw std::invalid_argument("invalid MIR UI binding expression: " + expression);
    }
    attach_expression(
        names,
        std::shared_ptr<const gUIkits::expression::MirExpressionProgram>(std::move(program)),
        binding);
  }

  UiBindingHandle add_binding(Binding binding) {
    binding.owned_target_key = target_key(*binding.element, binding.target);
    const bool new_owns_class_list =
        std::holds_alternative<ClassListTarget>(binding.target) ||
        std::holds_alternative<UtilityListTarget>(binding.target);
    const bool new_owns_one_class =
        std::holds_alternative<ClassTarget>(binding.target) ||
        std::holds_alternative<UtilityTarget>(binding.target);
    const auto class_token = [](const BindingTarget& target)
        -> const std::string* {
      if (const auto* value = std::get_if<ClassTarget>(&target)) {
        return &value->name;
      }
      if (const auto* value = std::get_if<UtilityTarget>(&target)) {
        return &value->name;
      }
      return nullptr;
    };
    const bool class_conflict =
        (new_owns_class_list || new_owns_one_class) &&
        std::any_of(bindings.begin(), bindings.end(), [&](const Binding& existing) {
          if (existing.element != binding.element) {
            return false;
          }
          const bool existing_owns_class_list =
              std::holds_alternative<ClassListTarget>(existing.target) ||
              std::holds_alternative<UtilityListTarget>(existing.target);
          const bool existing_owns_one_class =
              std::holds_alternative<ClassTarget>(existing.target) ||
              std::holds_alternative<UtilityTarget>(existing.target);
          return (new_owns_class_list &&
                  (existing_owns_class_list || existing_owns_one_class)) ||
                 (new_owns_one_class && existing_owns_class_list) ||
                 (new_owns_one_class && existing_owns_one_class &&
                  *class_token(binding.target) ==
                      *class_token(existing.target));
        });
    if (class_conflict || owned_targets.count(binding.owned_target_key) != 0) {
      throw std::invalid_argument("UI binding target is already owned");
    }
    binding.id = next_id;
    const UiBindingHandle handle{binding.id,
                                 binding.program && binding.program->uses_jit()};
    bindings.push_back(std::move(binding));
    try {
      if (!owned_targets.insert(bindings.back().owned_target_key).second) {
        bindings.pop_back();
        throw std::invalid_argument("UI binding target is already owned");
      }
    } catch (...) {
      if (bindings.size() > 0 && bindings.back().id == handle.id) {
        bindings.pop_back();
      }
      throw;
    }
    ++next_id;
    if (!transaction_active && invalidated_callback) {
      invalidated_callback();
    }
    return handle;
  }

  bool dependencies_changed(const Binding& binding) const {
    if (!binding.applied ||
        binding.observed_versions.size() != binding.dependencies.size()) {
      return true;
    }
    for (size_t i = 0; i < binding.dependencies.size(); ++i) {
      auto it = data.impl_->records.find(binding.dependencies[i]);
      if (it == data.impl_->records.end()) {
        throw std::runtime_error("UI binding input was removed while in use");
      }
      if (binding.observed_versions[i] != it->second.version) {
        return true;
      }
    }
    return false;
  }

  void observe_dependencies(Binding& binding) const {
    binding.observed_versions.clear();
    binding.observed_versions.reserve(binding.dependencies.size());
    for (const auto dependency : binding.dependencies) {
      auto it = data.impl_->records.find(dependency);
      if (it == data.impl_->records.end()) {
        throw std::runtime_error("UI binding input was removed while in use");
      }
      binding.observed_versions.push_back(it->second.version);
    }
  }

  void restore(Binding& binding) {
    std::visit(
        [&binding](auto& target) {
          using T = std::decay_t<decltype(target)>;
          if constexpr (std::is_same_v<T, ClassTarget>) {
            binding.element->toggle_class(target.name, target.previous);
          } else if constexpr (std::is_same_v<T, ClassListTarget>) {
            binding.element->set_classes(target.previous);
          } else if constexpr (std::is_same_v<T, UtilityTarget>) {
            binding.element->toggle_utility(target.name, target.previous);
          } else if constexpr (std::is_same_v<T, UtilityListTarget>) {
            binding.element->set_utilities(target.previous);
          } else if constexpr (std::is_same_v<T, AttributeTarget>) {
            if (target.previous) {
              binding.element->set_attribute(target.name, *target.previous);
            } else {
              binding.element->remove_attribute(target.name);
            }
          } else if constexpr (std::is_same_v<T, TextTarget>) {
            binding.element->set_text(target.previous);
          } else if constexpr (std::is_same_v<T, ValueTarget>) {
            target.observer.reset();
            target.widget->set_text_value(target.previous);
          } else if constexpr (std::is_same_v<T, CheckedTarget>) {
            target.observer.reset();
            if (target.checkbox) target.checkbox->set_checked(target.previous);
            else if (target.toggle) target.toggle->set_checked(target.previous);
          } else if constexpr (std::is_same_v<T, SelectedTarget>) {
            target.observer.reset();
            if (target.dropdown) target.dropdown->set_selected_value(target.previous);
            else if (target.tabs) target.tabs->set_active_id(target.previous);
            else if (target.select) {
              target.select->set_selected_index(target.select->find_option_index(target.previous));
            }
          } else if constexpr (std::is_same_v<T, VisibleTarget>) {
            if (target.previous) {
              binding.element->remove_attribute("hidden");
            } else {
              binding.element->set_attribute("hidden");
            }
            binding.element->set_visible(target.previous);
          } else if constexpr (std::is_same_v<T, DisabledTarget>) {
            project_element_disabled(*binding.element, target.previous_disabled);
            if (target.previous_aria) {
              binding.element->set_attribute("aria-disabled", *target.previous_aria);
            } else {
              binding.element->remove_attribute("aria-disabled");
            }
          } else if constexpr (std::is_same_v<T, RepeatTarget>) {
            if (target.state) {
              if (target.state->repeater) {
                target.state->repeater->clear();
                target.state->repeater.reset();
              }
              if (target.state->virtualized && target.state->host) {
                if (target.state->top_spacer) {
                  target.state->host->remove(target.state->top_spacer);
                  target.state->top_spacer = nullptr;
                }
                if (target.state->window_container) {
                  target.state->host->remove(target.state->window_container);
                  target.state->window_container = nullptr;
                }
                if (target.state->bottom_spacer) {
                  target.state->host->remove(target.state->bottom_spacer);
                  target.state->bottom_spacer = nullptr;
                }
              }
            }
          } else if constexpr (std::is_same_v<T, CustomPropertyTarget>) {
            if (target.previous) {
              binding.element->set_custom_property(target.name, *target.previous);
            } else {
              binding.element->remove_custom_property(target.name);
            }
          } else if (target.property) {
            if (target.previous) {
              (void)binding.element->set_registered_style_number(
                  *target.property, *target.previous);
            } else {
              (void)binding.element->remove_registered_style_number(
                  target.property->id);
            }
          }
        },
        binding.target);
  }

  std::function<void()> invalidated_callback;
  UiDataContext data;
  std::vector<Binding> bindings;
  std::unordered_set<std::string> owned_targets;
  UiBindingId next_id = 1;
  bool transaction_active = false;
  std::size_t evaluation_depth = 0;
  std::uint64_t update_count = 0;
  std::uint64_t evaluation_count = 0;
  std::uint64_t expression_compile_count = 0;
};

UiBindingRuntime::UiBindingRuntime(std::function<void()> invalidated)
    : impl_(std::make_unique<Impl>(std::move(invalidated))), targets_(*this) {}

UiBindingRuntime::~UiBindingRuntime() = default;

UiDataContext& UiBindingRuntime::inputs() { return impl_->data; }
const UiDataContext& UiBindingRuntime::inputs() const { return impl_->data; }

UiBindingTargets::UiBindingTargets(UiBindingRuntime& runtime)
    : runtime_(&runtime) {}

UiBindingTargets& UiBindingRuntime::targets() { return targets_; }
const UiBindingTargets& UiBindingRuntime::targets() const { return targets_; }

UiBindingRuntime::TransactionCheckpoint
UiBindingRuntime::begin_transaction() {
  if (impl_->transaction_active) {
    throw std::logic_error("nested UI binding transactions are not supported");
  }
  impl_->transaction_active = true;
  return TransactionCheckpoint{impl_->bindings.size(), impl_->next_id, true};
}

void UiBindingRuntime::commit_transaction(TransactionCheckpoint& checkpoint) {
  if (!checkpoint.active || !impl_->transaction_active) {
    throw std::logic_error("UI binding transaction is not active");
  }
  const bool changed = impl_->bindings.size() != checkpoint.binding_count;
  impl_->transaction_active = false;
  checkpoint.active = false;
  if (changed && impl_->invalidated_callback) {
    impl_->invalidated_callback();
  }
}

void UiBindingRuntime::rollback_transaction(
    TransactionCheckpoint& checkpoint) noexcept {
  if (!checkpoint.active || !impl_->transaction_active) {
    return;
  }
  while (impl_->bindings.size() > checkpoint.binding_count) {
    auto& binding = impl_->bindings.back();
    impl_->owned_targets.erase(binding.owned_target_key);
    impl_->bindings.pop_back();
  }
  impl_->next_id = checkpoint.next_id;
  impl_->transaction_active = false;
  checkpoint.active = false;
}

UiBindingHandle UiBindingRuntime::bind_compiled_class(
    Element& target, std::string class_name,
    const std::vector<std::string>& dependencies,
    std::shared_ptr<const gUIkits::expression::MirExpressionProgram> program) {
  if (class_name.empty()) {
    throw std::invalid_argument("bound class name must not be empty");
  }
  if (!program || !program->uses_jit()) {
    throw std::invalid_argument(
        "shared MIR UI bindings require an immutable JIT artifact");
  }
  Impl::Binding binding;
  binding.element = &target;
  binding.target =
      ClassTarget{class_name, target.class_names().count(class_name) > 0};
  binding.source = BindingSource::BoolExpression;
  impl_->attach_expression(dependencies, std::move(program), binding);
  return impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingRuntime::bind_compiled_visible(
    Element& target,
    const std::vector<std::string>& dependencies,
    std::shared_ptr<const gUIkits::expression::MirExpressionProgram> program) {
  if (!program || !program->uses_jit()) {
    throw std::invalid_argument(
        "shared MIR UI bindings require an immutable JIT artifact");
  }
  Impl::Binding binding;
  binding.element = &target;
  binding.target = VisibleTarget{target.is_visible()};
  binding.source = BindingSource::BoolExpression;
  impl_->attach_expression(dependencies, std::move(program), binding);
  return impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingRuntime::bind_compiled_disabled(
    Element& target,
    const std::vector<std::string>& dependencies,
    std::shared_ptr<const gUIkits::expression::MirExpressionProgram> program) {
  if (!program || !program->uses_jit()) {
    throw std::invalid_argument(
        "shared MIR UI bindings require an immutable JIT artifact");
  }
  const std::string* prev_aria = target.attribute("aria-disabled");
  Impl::Binding binding;
  binding.element = &target;
  binding.target = DisabledTarget{
      target.has_attribute("disabled") || target.has_state("disabled"),
      prev_aria ? std::optional<std::string>(*prev_aria) : std::nullopt};
  binding.source = BindingSource::BoolExpression;
  impl_->attach_expression(dependencies, std::move(program), binding);
  return impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingRuntime::bind_repeat(
    Box& box, Element& host, std::string list_input, std::string key_field,
    std::string item_alias, const UiNodeDefinition& template_root,
    const WidgetRegistry* registry, UiRepeatOptions options) {
  impl_->require_input(list_input, InputKind::List);
  auto state = std::make_shared<RepeatState>();
  state->box = &box;
  state->host = &host;
  state->key_field = std::move(key_field);
  state->item_alias = item_alias.empty() ? std::string("item") : std::move(item_alias);
  state->template_root = template_root;
  state->key_capacity = options.key_capacity;
  state->virtualized = options.virtualized;
  state->item_height = options.item_height;
  state->gap = options.gap;
  state->overscan = options.overscan;
  if (registry) {
    state->registry = *registry;
  }

  const gUIkits::graphics::Symbol input_symbol(list_input);
  Impl::Binding binding;
  binding.element = &host;
  binding.target = RepeatTarget{std::move(state)};
  binding.source = BindingSource::ListInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};
  return impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_class(Element& target,
                                             std::string class_name,
                                             std::string bool_expression) {
  if (class_name.empty()) {
    throw std::invalid_argument("bound class name must not be empty");
  }
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target =
      ClassTarget{class_name, target.class_names().count(class_name) > 0};
  binding.source = BindingSource::BoolExpression;
  runtime_->impl_->compile_expression(bool_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_classes(Element& target,
                                               std::string string_input) {
  const gUIkits::graphics::Symbol input_symbol(string_input);
  runtime_->impl_->require_input(string_input, InputKind::String);
  const std::string* previous = target.attribute("class");
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = ClassListTarget{previous ? *previous : std::string{}};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_utility(Element& target,
                                               std::string utility,
                                               std::string bool_expression) {
  if (utility.empty()) {
    throw std::invalid_argument("bound utility name must not be empty");
  }
  const bool previous = target.utility_names().count(utility) > 0;
  if (!previous) {
    target.add_utility(utility);
    target.remove_utility(utility);
  }
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = UtilityTarget{std::move(utility), previous};
  binding.source = BindingSource::BoolExpression;
  runtime_->impl_->compile_expression(bool_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_utilities(Element& target,
                                                 std::string string_input) {
  const gUIkits::graphics::Symbol input_symbol(string_input);
  runtime_->impl_->require_input(string_input, InputKind::String);
  std::vector<std::string> previous_tokens(target.utility_names().begin(),
                                           target.utility_names().end());
  std::sort(previous_tokens.begin(), previous_tokens.end());
  std::string previous;
  for (const auto& token : previous_tokens) {
    if (!previous.empty()) {
      previous.push_back(' ');
    }
    previous += token;
  }
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = UtilityListTarget{std::move(previous)};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_attribute(Element& target,
                                                 std::string attribute,
                                                 std::string string_input) {
  if (attribute.empty()) {
    throw std::invalid_argument("bound attribute name must not be empty");
  }
  if (attribute == "class") {
    throw std::invalid_argument("use bind_classes() for the class attribute");
  }
  const gUIkits::graphics::Symbol input_symbol(string_input);
  runtime_->impl_->require_input(string_input, InputKind::String);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  const std::string* previous = target.attribute(attribute);
  binding.target = AttributeTarget{attribute,
                                   previous ? std::optional<std::string>(*previous)
                                            : std::nullopt,
                                   {}, {}};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_attribute(
    Element& target, std::string attribute, std::string bool_expression,
    std::string true_value, std::string false_value) {
  if (attribute.empty()) {
    throw std::invalid_argument("bound attribute name must not be empty");
  }
  if (attribute == "class") {
    throw std::invalid_argument("use bind_classes() for the class attribute");
  }
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  const std::string* previous = target.attribute(attribute);
  binding.target = AttributeTarget{attribute,
                                   previous ? std::optional<std::string>(*previous)
                                            : std::nullopt,
                                   std::move(true_value), std::move(false_value)};
  binding.source = BindingSource::BoolExpression;
  runtime_->impl_->compile_expression(bool_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_text(Element& target,
                                            std::string string_input) {
  const gUIkits::graphics::Symbol input_symbol(string_input);
  runtime_->impl_->require_input(string_input, InputKind::String);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = TextTarget{target.text()};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_value(Element& target,
                                             std::string string_input) {
  runtime_->impl_->require_input(string_input, InputKind::String);
  auto* value_widget =
      target.widget ? dynamic_cast<TextValueWidget*>(target.widget) : nullptr;
  if (!value_widget) {
    throw std::invalid_argument(
        "bind_value() requires an editable text value widget");
  }

  const gUIkits::graphics::Symbol input_symbol(string_input);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target =
      ValueTarget{value_widget, value_widget->text_value(),
                  std::make_shared<ValueObserverRegistration>(*value_widget)};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};

  auto& observer = std::get<ValueTarget>(binding.target).observer;
  observer->id = value_widget->add_edit_observer(
      [runtime = runtime_, registration = std::weak_ptr(observer),
       input = std::move(string_input)](const std::string& value) {
        // The widget can already have copied this callback when an earlier
        // observer removes the binding. All notifications run on the UI thread.
        if (!registration.expired()) {
          runtime->inputs().set_string(input, value);
        }
      });
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_checked(Element& target,
                                               std::string bool_input) {
  runtime_->impl_->require_input(bool_input, InputKind::Bool);
  auto* checkbox = target.widget ? dynamic_cast<CheckboxWidget*>(target.widget) : nullptr;
  auto* toggle = target.widget ? dynamic_cast<SwitchWidget*>(target.widget) : nullptr;
  if (!checkbox && !toggle) {
    throw std::invalid_argument(
        "bind_checked() requires a CheckboxWidget or SwitchWidget");
  }
  Widget& widget = checkbox ? static_cast<Widget&>(*checkbox) : static_cast<Widget&>(*toggle);
  const bool previous = checkbox ? checkbox->is_checked() : toggle->is_checked();

  const gUIkits::graphics::Symbol input_symbol(bool_input);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = CheckedTarget{
      checkbox, toggle, previous,
      std::make_shared<WidgetChangeObserverRegistration>(widget)};
  binding.source = BindingSource::BoolInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};

  auto& observer = std::get<CheckedTarget>(binding.target).observer;
  observer->id = widget.add_change_observer(
      [runtime = runtime_, registration = std::weak_ptr(observer),
       input = std::move(bool_input)](const std::string& value) {
        if (!registration.expired() && !runtime->is_updating()) {
          runtime->inputs().set_bool(input, value == "true" || value == "1");
        }
      });
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_selected(Element& target,
                                                std::string string_input) {
  runtime_->impl_->require_input(string_input, InputKind::String);
  auto* dropdown = target.widget ? dynamic_cast<DropdownWidget*>(target.widget) : nullptr;
  auto* select = target.widget ? dynamic_cast<SelectWidget*>(target.widget) : nullptr;
  auto* tabs = target.widget ? dynamic_cast<TabsWidget*>(target.widget) : nullptr;
  if (!dropdown && !select && !tabs) {
    throw std::invalid_argument(
        "bind_selected() requires a DropdownWidget, SelectWidget, or TabsWidget");
  }
  Widget& widget = *target.widget;
  std::string previous;
  if (dropdown) previous = dropdown->selected_value();
  else if (select) previous = select->selected_value();
  else if (tabs) previous = tabs->active_id();

  const gUIkits::graphics::Symbol input_symbol(string_input);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = SelectedTarget{
      dropdown, select, tabs, std::move(previous),
      std::make_shared<WidgetChangeObserverRegistration>(widget)};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};

  auto& observer = std::get<SelectedTarget>(binding.target).observer;
  observer->id = widget.add_change_observer(
      [runtime = runtime_, registration = std::weak_ptr(observer),
       input = std::move(string_input)](const std::string& value) {
        if (!registration.expired() && !runtime->is_updating()) {
          runtime->inputs().set_string(input, value);
        }
      });
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_visible(Element& target,
                                               std::string bool_expression) {
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = VisibleTarget{target.is_visible()};
  binding.source = BindingSource::BoolExpression;
  runtime_->impl_->compile_expression(bool_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_disabled(Element& target,
                                                std::string bool_expression) {
  const std::string* prev_aria = target.attribute("aria-disabled");
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = DisabledTarget{
      target.has_attribute("disabled") || target.has_state("disabled"),
      prev_aria ? std::optional<std::string>(*prev_aria) : std::nullopt};
  binding.source = BindingSource::BoolExpression;
  runtime_->impl_->compile_expression(bool_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

void UiBindingTargets::set_repeat_item_click_callback(
    Element& repeat_host, RepeatItemClickCallback callback) {
  for (auto& binding : runtime_->impl_->bindings) {
    if (binding.element != &repeat_host) continue;
    if (auto* repeat = std::get_if<RepeatTarget>(&binding.target)) {
      if (repeat->state) {
        repeat->state->click_callback = std::move(callback);
        return;
      }
    }
  }
  throw std::invalid_argument("element does not have an active repeat binding");
}

UiBindingHandle UiBindingTargets::bind_custom_property(
    Element& target, std::string property, std::string string_input) {
  validate_custom_property_name(property);
  const gUIkits::graphics::Symbol input_symbol(string_input);
  runtime_->impl_->require_input(string_input, InputKind::String);
  const std::string* previous = target.custom_property(property);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = CustomPropertyTarget{
      property, previous ? std::optional<std::string>(*previous) : std::nullopt, {}};
  binding.source = BindingSource::StringInput;
  binding.string_input = input_symbol;
  binding.dependencies = {input_symbol};
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_custom_property(
    Element& target, std::string property, std::string number_expression,
    std::string suffix) {
  validate_custom_property_name(property);
  const std::string* previous = target.custom_property(property);
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  binding.target = CustomPropertyTarget{
      property, previous ? std::optional<std::string>(*previous) : std::nullopt,
      std::move(suffix)};
  binding.source = BindingSource::NumberExpression;
  runtime_->impl_->compile_expression(number_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

UiBindingHandle UiBindingTargets::bind_style_number(
    Element& target, std::string property_name,
    std::string number_expression) {
  const auto* property = find_registered_style_property(property_name);
  if (!property) {
    throw std::invalid_argument("unknown registered style property: " +
                                property_name);
  }
  if (!property->write ||
      !detail::style_property_accepts_type(*property, &cmeta_type_float)) {
    throw std::invalid_argument("registered style property is not numeric: " +
                                property_name);
  }
  UiBindingRuntime::Impl::Binding binding;
  binding.element = &target;
  const float* previous = target.registered_style_number(property->id);
  binding.target =
      StyleNumberTarget{property, previous ? std::optional<float>(*previous)
                                           : std::nullopt};
  binding.source = BindingSource::NumberExpression;
  runtime_->impl_->compile_expression(number_expression, binding);
  return runtime_->impl_->add_binding(std::move(binding));
}

bool UiBindingTargets::unbind(UiBindingId id) {
  auto it = std::find_if(runtime_->impl_->bindings.begin(),
                         runtime_->impl_->bindings.end(),
                         [id](const auto& binding) { return binding.id == id; });
  if (it == runtime_->impl_->bindings.end()) {
    return false;
  }
  runtime_->impl_->restore(*it);
  runtime_->impl_->owned_targets.erase(it->owned_target_key);
  runtime_->impl_->bindings.erase(it);
  if (runtime_->impl_->invalidated_callback) {
    runtime_->impl_->invalidated_callback();
  }
  return true;
}

void UiBindingTargets::clear() {
  for (auto it = runtime_->impl_->bindings.rbegin();
       it != runtime_->impl_->bindings.rend(); ++it) {
    runtime_->impl_->restore(*it);
  }
  runtime_->impl_->bindings.clear();
  runtime_->impl_->owned_targets.clear();
  if (runtime_->impl_->invalidated_callback) {
    runtime_->impl_->invalidated_callback();
  }
}

bool UiBindingRuntime::has_binding_target(const Element *element) const noexcept {
  return element != nullptr &&
         std::any_of(impl_->bindings.begin(), impl_->bindings.end(),
                     [element](const auto &binding) {
                       return binding.element == element;
                     });
}

bool UiBindingRuntime::can_retire_target_set(
    const std::unordered_set<Element *> &targets) const noexcept {
  if (impl_->transaction_active || impl_->evaluation_depth != 0) return false;
  for (const auto &binding : impl_->bindings) {
    if (targets.count(binding.element) == 0) continue;
    // ValueTarget installs a two-way observer on a Widget. The Box structural
    // retirement contract rejects Widgets, so silently detaching an observer
    // here would violate component/widget lifecycle.
    if (std::holds_alternative<ValueTarget>(binding.target) ||
        std::holds_alternative<CheckedTarget>(binding.target) ||
        std::holds_alternative<SelectedTarget>(binding.target) ||
        std::holds_alternative<RepeatTarget>(binding.target) ||
        impl_->owned_targets.count(binding.owned_target_key) == 0)
      return false;
  }
  return true;
}

void UiBindingRuntime::discard_retired_target_set(
    const std::unordered_set<Element *> &targets) noexcept {
  // This commit is only called after the Box successfully validates the full
  // target set and ownership ledger. No Element is mutated or restored.
  static_assert(std::is_nothrow_move_assignable_v<Impl::Binding>,
                "Binding retirement requires no-throw vector compaction");
  for (const auto &binding : impl_->bindings) {
    if (targets.count(binding.element) == 0) continue;
    const auto entry = impl_->owned_targets.find(binding.owned_target_key);
    if (entry != impl_->owned_targets.end())
      impl_->owned_targets.erase(entry);
  }
  auto kept = std::remove_if(
      impl_->bindings.begin(), impl_->bindings.end(),
      [&targets](const Impl::Binding &binding) {
        return targets.count(binding.element) != 0;
      });
  impl_->bindings.erase(kept, impl_->bindings.end());
}

bool UiBindingRuntime::is_updating() const noexcept {
  return impl_->evaluation_depth != 0;
}

bool UiBindingRuntime::update() {
  if (impl_->evaluation_depth != 0)
    throw std::logic_error("UI Binding update cannot reenter itself");
  struct EvaluationScope {
    std::size_t &depth;
    explicit EvaluationScope(std::size_t &value) noexcept : depth(value) { ++depth; }
    ~EvaluationScope() { --depth; }
  } scope(impl_->evaluation_depth);
  ++impl_->update_count;
  bool changed = false;
  for (auto& binding : impl_->bindings) {
    const bool deps_changed = impl_->dependencies_changed(binding);
    bool virtual_scroll_changed = false;
    if (const auto* repeat = std::get_if<RepeatTarget>(&binding.target);
        repeat && repeat->state && repeat->state->virtualized && repeat->state->host) {
      const auto& st = *repeat->state;
      virtual_scroll_changed =
          !st.slice_initialized ||
          std::fabs(st.host->scroll_y() - st.last_scroll_y) > 0.5f ||
          std::fabs(st.host->height() - st.last_viewport_height) > 0.5f;
    }
    if (!deps_changed && !virtual_scroll_changed) {
      continue;
    }

    if (binding.source == BindingSource::StringInput) {
      auto input = impl_->data.impl_->string_values.find(binding.string_input);
      if (input == impl_->data.impl_->string_values.end()) {
        throw std::runtime_error("UI string binding input was removed while in use");
      }
      std::visit(
          [&binding, &input](auto& target) {
            using T = std::decay_t<decltype(target)>;
            if constexpr (std::is_same_v<T, AttributeTarget>) {
              binding.element->set_attribute(target.name, input->second);
            } else if constexpr (std::is_same_v<T, ClassListTarget>) {
              binding.element->set_classes(input->second);
            } else if constexpr (std::is_same_v<T, UtilityListTarget>) {
              binding.element->set_utilities(input->second);
            } else if constexpr (std::is_same_v<T, TextTarget>) {
              binding.element->set_text(input->second);
            } else if constexpr (std::is_same_v<T, ValueTarget>) {
              if (target.widget->text_value() != input->second) {
                target.widget->set_text_value(input->second);
              }
            } else if constexpr (std::is_same_v<T, SelectedTarget>) {
              if (target.dropdown) {
                if (target.dropdown->selected_value() != input->second) {
                  target.dropdown->set_selected_value(input->second);
                }
              } else if (target.tabs) {
                if (target.tabs->active_id() != input->second) {
                  target.tabs->set_active_id(input->second);
                }
              } else if (target.select) {
                if (target.select->selected_value() != input->second) {
                  target.select->set_selected_index(target.select->find_option_index(input->second));
                }
              }
            } else if constexpr (std::is_same_v<T, CustomPropertyTarget>) {
              binding.element->set_custom_property(target.name, input->second);
            }
          },
          binding.target);
    } else if (binding.source == BindingSource::BoolInput) {
      auto input = impl_->data.impl_->numeric_values.find(binding.string_input);
      if (input == impl_->data.impl_->numeric_values.end()) {
        throw std::runtime_error("UI bool binding input was removed while in use");
      }
      const bool flag = input->second != 0.0;
      if (auto* target = std::get_if<CheckedTarget>(&binding.target)) {
        if (target->checkbox && target->checkbox->is_checked() != flag) {
          target->checkbox->set_checked(flag);
        } else if (target->toggle && target->toggle->is_checked() != flag) {
          target->toggle->set_checked(flag);
        }
      }
    } else if (binding.source == BindingSource::ListInput) {
      auto input = impl_->data.impl_->list_values.find(binding.string_input);
      if (input == impl_->data.impl_->list_values.end()) {
        throw std::runtime_error("UI list binding input was removed while in use");
      }
      if (auto* target = std::get_if<RepeatTarget>(&binding.target);
          target && target->state) {
        auto state = target->state;
        const auto create_row = [state](Box& b, const UiListItem& item) -> Element* {
          UiDocumentDefinition row_doc;
          row_doc.name = "__repeat_row__";
          row_doc.root = state->template_root;
          UiMountOptions opts;
          opts.mode = UiMountMode::DetachedFragment;
          opts.id_policy = UiIdPolicy::LocalOnly;
          UiDocumentInstantiateResult built =
              UiDocumentInstantiator::instantiate(
                  b, row_doc,
                  state->registry ? *state->registry : WidgetRegistry::builtins(),
                  opts);
          if (!built) {
            throw std::runtime_error("failed to instantiate <repeat> row: " +
                                     built.error.message);
          }
          Element* row_root = built.tree.root;
          RepeatRowInstance instance;
          instance.root = row_root;
          collect_repeat_row_bindings(state->template_root, *row_root,
                                      state->item_alias, instance);
          state->rows[row_root] = std::move(instance);
          const std::string item_key = resolve_item_key(item, state->key_field);
          row_root->set_attribute("data-repeat-key", item_key);
          std::weak_ptr<RepeatState> weak_state = state;
          row_root->on_click([weak_state, row_root]() {
            if (auto locked = weak_state.lock(); locked && locked->click_callback) {
              const auto* key_attr = row_root->attribute("data-repeat-key");
              locked->click_callback(key_attr ? *key_attr : std::string{}, *row_root);
            }
          });
          return row_root;
        };
        const auto project_row = [state](Element& row_root, const UiListItem& item) {
          const std::string item_key = resolve_item_key(item, state->key_field);
          const auto* current_key = row_root.attribute("data-repeat-key");
          if (!current_key || *current_key != item_key) {
            row_root.set_attribute("data-repeat-key", item_key);
          }
          const auto found = state->rows.find(&row_root);
          if (found == state->rows.end()) return;
          for (const auto& [target_elem, spec] : found->second.bindings) {
            if (!target_elem) continue;
            switch (spec.kind) {
            case RepeatBindingKind::Text:
              project_element_text(*target_elem, item.field_string(spec.field_name));
              break;
            case RepeatBindingKind::Classes:
              target_elem->set_classes(item.field_string(spec.field_name));
              break;
            case RepeatBindingKind::ClassToggle:
              target_elem->toggle_class(spec.target_name,
                                        item.field_bool(spec.field_name));
              break;
            case RepeatBindingKind::Attribute:
              target_elem->set_attribute(spec.target_name,
                                         item.field_string(spec.field_name));
              break;
            case RepeatBindingKind::Visible: {
              const bool vis = item.field_bool(spec.field_name);
              if (vis) target_elem->remove_attribute("hidden");
              else target_elem->set_attribute("hidden");
              target_elem->set_visible(vis);
              break;
            }
            case RepeatBindingKind::Disabled:
              project_element_disabled(*target_elem, item.field_bool(spec.field_name));
              break;
            }
          }
        };

        if (state->virtualized) {
          if (!state->repeater) {
            state->top_spacer = state->box->create("div");
            state->top_spacer->add_class("guikits-virtual-spacer");
            state->top_spacer->set_custom_property("--guikits-virtual-height", "0px");
            state->window_container = state->box->create("div");
            state->window_container->add_class("guikits-virtual-window");
            if (state->gap > 0.0f) {
              state->window_container->set_custom_property(
                  "--guikits-virtual-gap", std::to_string(state->gap) + "px");
            }
            state->bottom_spacer = state->box->create("div");
            state->bottom_spacer->add_class("guikits-virtual-spacer");
            state->bottom_spacer->set_custom_property("--guikits-virtual-height", "0px");
            state->host->append(state->top_spacer);
            state->host->append(state->window_container);
            state->host->append(state->bottom_spacer);
            state->repeater = std::make_unique<UiKeyedRepeater>(
                *state->box, *state->window_container, state->key_capacity);
          }
          const VirtualWindowSpec vspec{
              input->second.size(), state->item_height, state->gap,
              state->host->height(), state->host->scroll_y(), state->overscan};
          const VirtualWindowSlice slice = compute_virtual_window(vspec);
          state->last_scroll_y = state->host->scroll_y();
          state->last_viewport_height = state->host->height();
          if (!deps_changed && state->slice_initialized && slice == state->last_slice) {
            continue;
          }
          state->last_slice = slice;
          state->slice_initialized = true;
          state->top_spacer->set_custom_property(
              "--guikits-virtual-height", std::to_string(slice.top_spacer_height) + "px");
          state->bottom_spacer->set_custom_property(
              "--guikits-virtual-height", std::to_string(slice.bottom_spacer_height) + "px");

          struct SlotItem {
            std::size_t slot_index;
            const UiListItem* item;
          };
          std::vector<SlotItem> window_items;
          window_items.reserve(slice.visible_count());
          for (std::size_t i = slice.first_index; i < slice.end_index; ++i) {
            window_items.push_back({i - slice.first_index, &input->second[i]});
          }
          state->repeater->reconcile(
              window_items,
              [](const SlotItem& s) {
                return "__vslot_" + std::to_string(s.slot_index);
              },
              [&create_row](Box& b, const SlotItem& s) -> Element* {
                return create_row(b, *s.item);
              },
              [&project_row](Element& row_root, const SlotItem& s) {
                project_row(row_root, *s.item);
              });
        } else {
          if (!state->repeater) {
            state->repeater = std::make_unique<UiKeyedRepeater>(
                *state->box, *state->host, state->key_capacity);
          }
          state->repeater->reconcile(
              input->second,
              [&](const UiListItem& item) {
                return resolve_item_key(item, state->key_field);
              },
              create_row,
              project_row);
        }
      }
    } else {
      for (size_t i = 0; i < binding.numeric_inputs.size(); ++i) {
        binding.numeric_slots[i] = *binding.numeric_inputs[i];
      }
      const double result =
          binding.program->evaluate_slots(binding.numeric_slots);
      if (!std::isfinite(result)) {
        throw std::runtime_error("MIR UI binding produced a non-finite number");
      }
      std::visit(
          [&binding, result](auto& target) {
            using T = std::decay_t<decltype(target)>;
            if constexpr (std::is_same_v<T, ClassTarget>) {
              binding.element->toggle_class(target.name, result != 0.0);
            } else if constexpr (std::is_same_v<T, VisibleTarget>) {
              const bool vis = result != 0.0;
              if (vis) binding.element->remove_attribute("hidden");
              else binding.element->set_attribute("hidden");
              binding.element->set_visible(vis);
            } else if constexpr (std::is_same_v<T, DisabledTarget>) {
              project_element_disabled(*binding.element, result != 0.0);
            } else if constexpr (std::is_same_v<T, UtilityTarget>) {
              binding.element->toggle_utility(target.name, result != 0.0);
            } else if constexpr (std::is_same_v<T, AttributeTarget>) {
              binding.element->set_attribute(
                  target.name, result != 0.0 ? target.true_value : target.false_value);
            } else if constexpr (std::is_same_v<T, CustomPropertyTarget>) {
              binding.element->set_custom_property(
                  target.name, format_number(result, target.suffix));
            } else if constexpr (std::is_same_v<T, StyleNumberTarget>) {
              if (!target.property ||
                  !binding.element->set_registered_style_number(
                      *target.property, result)) {
                throw std::runtime_error(
                    "UI style binding produced an invalid numeric value");
              }
            }
          },
          binding.target);
    }
    ++impl_->evaluation_count;
    impl_->observe_dependencies(binding);
    binding.applied = true;
    changed = true;
  }
  return changed;
}

UiBindingStats UiBindingRuntime::stats() const {
  return {impl_->bindings.size(), impl_->update_count,
          impl_->evaluation_count};
}

std::uint64_t UiBindingRuntime::expression_compile_count() const {
  return impl_->expression_compile_count;
}

}  // namespace gUIkits
