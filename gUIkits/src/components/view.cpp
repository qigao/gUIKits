/*
 * gUIkits - Mode B Fluent Declarative View & Keyed Reconciler Implementation
 */

#include <gUIkits/view.h>

#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/components/badge_widget.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/divider_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/textarea_widget.h>

#include <cmath>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gUIkits::view {

namespace {

const RegisteredStyleProperty *find_property_by_id(RegisteredStylePropertyId id) noexcept {
  const std::size_t count = registered_style_property_count();
  for (std::size_t i = 0; i < count; ++i) {
    const auto *prop = registered_style_property_at(i);
    if (prop && prop->id == id) {
      return prop;
    }
  }
  return nullptr;
}

const char *kind_prefix(ViewKind kind) noexcept {
  switch (kind) {
  case ViewKind::Element: return "el";
  case ViewKind::Label: return "label";
  case ViewKind::Button: return "button";
  case ViewKind::Input: return "input";
  case ViewKind::TextArea: return "textarea";
  case ViewKind::Checkbox: return "checkbox";
  case ViewKind::Switch: return "switch";
  case ViewKind::Slider: return "slider";
  case ViewKind::Progress: return "progress";
  case ViewKind::Dropdown: return "dropdown";
  case ViewKind::Select: return "select";
  case ViewKind::Tabs: return "tabs";
  case ViewKind::Badge: return "badge";
  case ViewKind::Divider: return "divider";
  case ViewKind::Canvas: return "canvas";
  }
  return "el";
}

std::string effective_key(const ViewNode &node, std::size_t index) {
  std::string result(kind_prefix(node.kind));
  result.push_back(':');
  result.append(node.tag.empty() ? "div" : node.tag);
  if (!node.key_value.empty()) {
    result.append("#k:");
    result.append(node.key_value);
  } else if (!node.id_value.empty()) {
    result.append("#id:");
    result.append(node.id_value);
  } else {
    result.append("#pos:");
    result.append(std::to_string(index));
  }
  return result;
}

void validate_tree(const ViewNode &node, const ViewReconcileLimits &limits,
                   std::size_t depth, std::size_t &visited) {
  if (depth > limits.max_depth) {
    throw std::invalid_argument("ViewReconciler tree exceeds maximum depth");
  }
  if (++visited > limits.max_nodes) {
    throw std::invalid_argument("ViewReconciler tree exceeds maximum node count");
  }
  if (node.tag.empty()) {
    throw std::invalid_argument("ViewNode tag must not be empty");
  }
  if (node.kind != ViewKind::Element && !node.child_nodes.empty()) {
    throw std::invalid_argument(
        "ViewNode widget '" + node.tag +
        "' is a leaf widget and cannot host reconciled children (use element/pressable instead)");
  }
  for (const auto &child : node.child_nodes) {
    validate_tree(child, limits, depth + 1, visited);
  }
}

Element *create_element_for_node(Box &box, const ViewNode &node) {
  switch (node.kind) {
  case ViewKind::Element:
    return box.create(node.tag, node.id_value);
  case ViewKind::Label:
    return box.create_widget<LabelWidget>(node.tag, node.id_value,
                                          node.text_value.value_or(""));
  case ViewKind::Button:
    return box.create_widget<ButtonWidget>(node.tag, node.id_value,
                                           node.text_value.value_or(""));
  case ViewKind::Input:
    return box.create_widget<InputWidget>(node.tag, node.id_value,
                                          node.placeholder_value.value_or(""),
                                          node.password_value.value_or(false));
  case ViewKind::TextArea:
    return box.create_widget<TextAreaWidget>(
        node.tag, node.id_value,
        node.string_value.value_or(node.text_value.value_or("")),
        node.placeholder_value.value_or(""));
  case ViewKind::Checkbox:
    return box.create_widget<CheckboxWidget>(node.tag, node.id_value,
                                             node.text_value.value_or(""),
                                             node.checked_value.value_or(false));
  case ViewKind::Switch:
    return box.create_widget<SwitchWidget>(node.tag, node.id_value,
                                           node.text_value.value_or(""),
                                           node.checked_value.value_or(false));
  case ViewKind::Slider:
    return box.create_widget<SliderWidget>(
        node.tag, node.id_value, node.min_value.value_or(0.0f),
        node.max_value.value_or(100.0f), node.number_val.value_or(50.0f),
        node.step_value.value_or(0.0f));
  case ViewKind::Progress:
    return box.create_widget<ProgressBarWidget>(
        node.tag, node.id_value, node.number_val.value_or(0.0f),
        node.indeterminate_value.value_or(false));
  case ViewKind::Dropdown:
    return box.create_widget<DropdownWidget>(
        node.tag, node.id_value, node.placeholder_value.value_or("Select..."));
  case ViewKind::Select: {
    std::vector<std::string> labels;
    labels.reserve(node.options_list.size());
    for (const auto &opt : node.options_list) {
      labels.push_back(opt.label);
    }
    return box.create_widget<SelectWidget>(
        node.tag, node.id_value, labels, node.selected_index_value.value_or(-1));
  }
  case ViewKind::Tabs:
    return box.create_widget<TabsWidget>(node.tag, node.id_value);
  case ViewKind::Badge:
    return box.create_widget<BadgeWidget>(node.tag, node.id_value,
                                          node.text_value.value_or(""));
  case ViewKind::Divider:
    return box.create_widget<DividerWidget>(node.tag, node.id_value);
  case ViewKind::Canvas: {
    NativeCanvasWidget::Callbacks cbs;
    if (node.canvas_callbacks) {
      cbs = *node.canvas_callbacks;
    } else {
      cbs.paint = [](const Element &, RenderCommandList &) {};
    }
    return box.create_widget<NativeCanvasWidget>(node.tag, node.id_value, std::move(cbs));
  }
  }
  return box.create(node.tag, node.id_value);
}

struct AppliedState {
  ViewKind kind = ViewKind::Element;
  std::string tag;
  std::string id;
  std::optional<std::string> classes;
  std::optional<std::string> utilities;
  std::optional<std::string> text;
  std::optional<bool> focusable;
  std::optional<bool> visible;
  std::optional<int> tab_index;
  std::vector<ViewOption> options;
  std::unordered_map<std::string, std::string> attributes;
  std::unordered_map<std::string, std::string> custom_properties;
  std::unordered_map<RegisteredStylePropertyId, double> style_numbers;
  bool initialized = false;
};

struct ReconcileGuard {
  std::shared_ptr<bool> flag;
  bool previous = false;

  explicit ReconcileGuard(std::shared_ptr<bool> f) noexcept
      : flag(std::move(f)), previous(flag ? *flag : false) {
    if (flag) *flag = true;
  }
  ~ReconcileGuard() noexcept {
    if (flag) *flag = previous;
  }
};

} // namespace

struct ViewReconciler::Impl {
  Box &box;
  Element *host = nullptr;
  Element *root_element = nullptr;
  ViewKind root_kind = ViewKind::Element;
  std::string root_tag;
  ViewReconcileLimits limits;
  std::shared_ptr<bool> reconciling = std::make_shared<bool>(false);
  std::unordered_map<Element *, std::unique_ptr<UiKeyedRepeater>> repeaters;
  std::unordered_map<Element *, AppliedState> applied;

  Impl(Box &b, Element *h, ViewReconcileLimits lim)
      : box(b), host(h), limits(lim) {}

  UiKeyedRepeater &repeater_for(Element &container) {
    auto &slot = repeaters[&container];
    if (!slot) {
      slot = std::make_unique<UiKeyedRepeater>(
          box, container, limits.key_capacity_per_container);
    }
    return *slot;
  }

  bool apply_props(Element &elem, const ViewNode &node) {
    auto &prev = applied[&elem];
    bool mutated = !prev.initialized;

    if (!prev.initialized || prev.id != node.id_value) {
      if (elem.element_id_text() != node.id_value) {
        elem.set_element_id(node.id_value);
        mutated = true;
      }
      prev.id = node.id_value;
    }

    if (prev.classes != node.class_list) {
      elem.set_classes(node.class_list.value_or(""));
      prev.classes = node.class_list;
      mutated = true;
    }

    if (prev.utilities != node.utility_list) {
      elem.set_utilities(node.utility_list.value_or(""));
      prev.utilities = node.utility_list;
      mutated = true;
    }

    if (node.focusable_value.has_value() && prev.focusable != node.focusable_value) {
      elem.focusable = *node.focusable_value;
      prev.focusable = node.focusable_value;
      mutated = true;
    }

    if (node.tab_index_value.has_value() && prev.tab_index != node.tab_index_value) {
      elem.tab_index = *node.tab_index_value;
      prev.tab_index = node.tab_index_value;
      mutated = true;
    }

    if (node.visible_value.has_value() && prev.visible != node.visible_value) {
      if (*node.visible_value) elem.remove_attribute("hidden");
      else elem.set_attribute("hidden");
      elem.set_visible(*node.visible_value);
      prev.visible = node.visible_value;
      mutated = true;
    } else if (!node.visible_value.has_value() && prev.visible.has_value()) {
      elem.remove_attribute("hidden");
      elem.set_visible(true);
      prev.visible.reset();
      mutated = true;
    }

    // Diff attributes
    for (const auto &[name, _] : prev.attributes) {
      if (node.attributes.find(name) == node.attributes.end()) {
        elem.remove_attribute(name);
        mutated = true;
      }
    }
    for (const auto &[name, value] : node.attributes) {
      const auto it = prev.attributes.find(name);
      if (it == prev.attributes.end() || it->second != value) {
        elem.set_attribute(name, value);
        mutated = true;
      }
    }
    prev.attributes = node.attributes;

    // Diff inline CSS custom properties
    for (const auto &[name, _] : prev.custom_properties) {
      if (node.custom_properties.find(name) == node.custom_properties.end()) {
        elem.remove_custom_property(name);
        mutated = true;
      }
    }
    for (const auto &[name, value] : node.custom_properties) {
      const auto it = prev.custom_properties.find(name);
      if (it == prev.custom_properties.end() || it->second != value) {
        elem.set_custom_property(name, value);
        mutated = true;
      }
    }
    prev.custom_properties = node.custom_properties;

    // Diff direct typed registered style numbers
    for (const auto &[prop_id, _] : prev.style_numbers) {
      if (node.style_numbers.find(prop_id) == node.style_numbers.end()) {
        elem.remove_registered_style_number(prop_id);
        mutated = true;
      }
    }
    for (const auto &[prop_id, val] : node.style_numbers) {
      const auto it = prev.style_numbers.find(prop_id);
      if (it == prev.style_numbers.end() || it->second != val) {
        if (const auto *desc = find_property_by_id(prop_id)) {
          elem.set_registered_style_number(*desc, val);
          mutated = true;
        }
      }
    }
    prev.style_numbers = node.style_numbers;

    // Click and scroll handlers
    elem.on_click(node.click_handler);
    if (node.scroll_handler) {
      auto guard_flag = reconciling;
      auto scb = node.scroll_handler;
      elem.on_scroll([guard_flag, scb = std::move(scb)](float sx, float sy) {
        if (!*guard_flag) scb(sx, sy);
      });
    } else {
      elem.on_scroll({});
    }

    // Widget-specific state & callbacks (guarded so reconciliation never fires user callbacks)
    mutated |= apply_widget_state(elem, node, prev);

    prev.kind = node.kind;
    prev.tag = node.tag;
    prev.initialized = true;
    return mutated;
  }

  bool apply_widget_state(Element &elem, const ViewNode &node, AppliedState &prev) {
    bool mutated = false;
    auto guard_flag = reconciling;

    switch (node.kind) {
    case ViewKind::Element: {
      if (prev.text != node.text_value) {
        elem.set_text(node.text_value.value_or(""));
        prev.text = node.text_value;
        mutated = true;
      }
      break;
    }
    case ViewKind::Label: {
      if (auto *w = dynamic_cast<LabelWidget *>(elem.widget)) {
        const std::string desired = node.text_value.value_or("");
        if (w->text() != desired) {
          w->set_text(desired);
          mutated = true;
        }
      }
      break;
    }
    case ViewKind::Button: {
      if (auto *w = dynamic_cast<ButtonWidget *>(elem.widget)) {
        const std::string desired = node.text_value.value_or("");
        if (w->text() != desired) {
          w->set_text(desired);
          mutated = true;
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        const bool load = node.loading_value.value_or(false);
        if (w->is_loading() != load) {
          w->set_loading(load);
          mutated = true;
        }
      }
      break;
    }
    case ViewKind::Input: {
      if (auto *w = dynamic_cast<InputWidget *>(elem.widget)) {
        if (node.placeholder_value.has_value() && w->placeholder() != *node.placeholder_value) {
          w->set_placeholder(*node.placeholder_value);
          mutated = true;
        }
        if (node.string_value.has_value() && w->text() != *node.string_value) {
          w->set_text(*node.string_value);
          mutated = true;
        }
        const bool ro = node.readonly_value.value_or(false);
        if (w->is_readonly() != ro) {
          w->set_readonly(ro);
          mutated = true;
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        const bool pw = node.password_value.value_or(false);
        if (w->is_password() != pw) {
          w->set_password(pw);
          mutated = true;
        }
        if (node.change_handler) {
          auto cb = node.change_handler;
          w->set_change_callback([guard_flag, cb = std::move(cb)](const std::string &v) {
            if (!*guard_flag) cb(v);
          });
        } else {
          w->set_change_callback({});
        }
        if (node.submit_handler) {
          auto cb = node.submit_handler;
          w->set_submit_callback([guard_flag, cb = std::move(cb)](const std::string &v) {
            if (!*guard_flag) cb(v);
          });
        } else {
          w->set_submit_callback({});
        }
      }
      break;
    }
    case ViewKind::TextArea: {
      if (auto *w = dynamic_cast<TextAreaWidget *>(elem.widget)) {
        if (node.placeholder_value.has_value() && w->placeholder() != *node.placeholder_value) {
          w->set_placeholder(*node.placeholder_value);
          mutated = true;
        }
        const std::optional<std::string> &desired =
            node.string_value.has_value() ? node.string_value : node.text_value;
        if (desired.has_value() && w->text() != *desired) {
          w->set_text(*desired);
          mutated = true;
        }
        const bool ro = node.readonly_value.value_or(false);
        if (w->is_readonly() != ro) {
          w->set_readonly(ro);
          mutated = true;
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        if (node.change_handler) {
          auto cb = node.change_handler;
          w->set_change_callback([guard_flag, cb = std::move(cb)](const std::string &v) {
            if (!*guard_flag) cb(v);
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Checkbox: {
      if (auto *w = dynamic_cast<CheckboxWidget *>(elem.widget)) {
        const std::string desired_label = node.text_value.value_or("");
        if (w->label() != desired_label) {
          w->set_label(desired_label);
          mutated = true;
        }
        if (node.checked_value.has_value() && w->is_checked() != *node.checked_value) {
          w->set_checked(*node.checked_value);
          mutated = true;
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        if (node.toggle_handler || node.change_handler) {
          auto tcb = node.toggle_handler;
          auto scb = node.change_handler;
          w->set_change_callback([guard_flag, tcb = std::move(tcb), scb = std::move(scb)](bool v) {
            if (*guard_flag) return;
            if (tcb) tcb(v);
            if (scb) scb(v ? "true" : "false");
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Switch: {
      if (auto *w = dynamic_cast<SwitchWidget *>(elem.widget)) {
        const std::string desired_label = node.text_value.value_or("");
        if (w->label() != desired_label) {
          w->set_label(desired_label);
          mutated = true;
        }
        if (node.checked_value.has_value() && w->is_checked() != *node.checked_value) {
          w->set_checked(*node.checked_value);
          mutated = true;
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        if (node.toggle_handler || node.change_handler) {
          auto tcb = node.toggle_handler;
          auto scb = node.change_handler;
          w->set_change_callback([guard_flag, tcb = std::move(tcb), scb = std::move(scb)](bool v) {
            if (*guard_flag) return;
            if (tcb) tcb(v);
            if (scb) scb(v ? "true" : "false");
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Slider: {
      if (auto *w = dynamic_cast<SliderWidget *>(elem.widget)) {
        if (node.min_value.has_value() && w->min() != *node.min_value) {
          w->set_min(*node.min_value);
          mutated = true;
        }
        if (node.max_value.has_value() && w->max() != *node.max_value) {
          w->set_max(*node.max_value);
          mutated = true;
        }
        if (node.step_value.has_value() && w->step() != *node.step_value) {
          w->set_step(*node.step_value);
          mutated = true;
        }
        if (node.number_val.has_value() && std::fabs(w->value() - *node.number_val) > 1e-6f) {
          w->set_value(*node.number_val);
          mutated = true;
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        if (node.number_change_handler || node.change_handler) {
          auto ncb = node.number_change_handler;
          auto scb = node.change_handler;
          w->set_change_callback([guard_flag, ncb = std::move(ncb), scb = std::move(scb)](float v) {
            if (*guard_flag) return;
            if (ncb) ncb(v);
            if (scb) scb(std::to_string(v));
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Progress: {
      if (auto *w = dynamic_cast<ProgressBarWidget *>(elem.widget)) {
        if (node.number_val.has_value() && std::fabs(w->value() - *node.number_val) > 1e-6f) {
          w->set_value(*node.number_val);
          mutated = true;
        }
        const bool indet = node.indeterminate_value.value_or(false);
        if (w->is_indeterminate() != indet) {
          w->set_indeterminate(indet);
          mutated = true;
        }
      }
      break;
    }
    case ViewKind::Dropdown: {
      if (auto *w = dynamic_cast<DropdownWidget *>(elem.widget)) {
        const std::string ph = node.placeholder_value.value_or("Select...");
        if (w->placeholder() != ph) {
          w->set_placeholder(ph);
          mutated = true;
        }
        if (!prev.initialized || prev.options != node.options_list) {
          const std::string keep_value = w->selected_value();
          w->clear_options();
          for (const auto &opt : node.options_list) {
            w->add_option(opt.label, opt.value, opt.disabled);
          }
          if (!keep_value.empty() && !node.string_value.has_value() &&
              !node.selected_index_value.has_value()) {
            w->set_selected_value(keep_value);
          }
          prev.options = node.options_list;
          mutated = true;
        }
        if (node.string_value.has_value() && w->selected_value() != *node.string_value) {
          w->set_selected_value(*node.string_value);
          mutated = true;
        } else if (node.selected_index_value.has_value() &&
                   w->selected_index() != *node.selected_index_value) {
          w->set_selected_index(*node.selected_index_value);
          mutated = true;
        }
        if (node.change_handler) {
          auto cb = node.change_handler;
          w->set_change_callback([guard_flag, cb = std::move(cb)](const std::string &v) {
            if (!*guard_flag) cb(v);
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Select: {
      if (auto *w = dynamic_cast<SelectWidget *>(elem.widget)) {
        if (!prev.initialized || prev.options != node.options_list) {
          std::vector<SelectWidget::Option> options;
          options.reserve(node.options_list.size());
          for (const auto &opt : node.options_list) {
            options.push_back({opt.label, opt.value, opt.disabled});
          }
          w->set_items(std::move(options));
          prev.options = node.options_list;
          mutated = true;
        }
        if (node.selected_index_value.has_value() &&
            w->selected_index() != *node.selected_index_value) {
          w->set_selected_index(*node.selected_index_value);
          mutated = true;
        } else if (node.string_value.has_value() && w->selected_value() != *node.string_value) {
          const int index = w->find_option_index(*node.string_value);
          if (index >= 0) {
            w->set_selected_index(index);
            mutated = true;
          }
        }
        const bool dis = node.disabled_value.value_or(false);
        if (w->is_disabled() != dis) {
          w->set_disabled(dis);
          mutated = true;
        }
        if (node.change_handler) {
          auto cb = node.change_handler;
          w->set_change_callback([guard_flag, cb = std::move(cb)](int, const std::string &v) {
            if (!*guard_flag) cb(v);
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Tabs: {
      if (auto *w = dynamic_cast<TabsWidget *>(elem.widget)) {
        if (!prev.initialized || prev.options != node.options_list) {
          w->clear_tabs();
          for (const auto &opt : node.options_list) {
            w->add_tab(opt.label, opt.value, nullptr, opt.disabled);
          }
          prev.options = node.options_list;
          mutated = true;
        }
        if (node.string_value.has_value() && w->active_id() != *node.string_value) {
          w->set_active_id(*node.string_value);
          mutated = true;
        } else if (node.selected_index_value.has_value() &&
                   w->active_index() != *node.selected_index_value) {
          w->set_active_index(*node.selected_index_value);
          mutated = true;
        }
        if (node.change_handler) {
          auto cb = node.change_handler;
          w->set_change_callback([guard_flag, cb = std::move(cb)](int, const std::string &id) {
            if (!*guard_flag) cb(id);
          });
        } else {
          w->set_change_callback({});
        }
      }
      break;
    }
    case ViewKind::Badge: {
      if (auto *w = dynamic_cast<BadgeWidget *>(elem.widget)) {
        const std::string desired = node.text_value.value_or("");
        if (w->text() != desired) {
          w->set_text(desired);
          mutated = true;
        }
      }
      break;
    }
    case ViewKind::Divider:
      break;
    case ViewKind::Canvas: {
      if (auto *w = dynamic_cast<NativeCanvasWidget *>(elem.widget)) {
        if (node.canvas_callbacks && node.canvas_callbacks->paint) {
          w->set_callbacks(*node.canvas_callbacks);
        }
      }
      break;
    }
    }
    return mutated;
  }

  void reconcile_container_children(Element &container,
                                    const std::vector<ViewNode> &children,
                                    ViewReconcileStats &stats) {
    if (children.empty() && repeaters.find(&container) == repeaters.end()) {
      return;
    }
    auto &repeater = repeater_for(container);

    struct IndexedNode {
      const ViewNode *node;
      std::size_t index;
    };
    std::vector<IndexedNode> indexed;
    indexed.reserve(children.size());
    for (std::size_t i = 0; i < children.size(); ++i) {
      indexed.push_back({&children[i], i});
    }

    const auto result = repeater.reconcile(
        indexed,
        [](const IndexedNode &item) { return effective_key(*item.node, item.index); },
        [](Box &b, const IndexedNode &item) { return create_element_for_node(b, *item.node); },
        [this, &stats](Element &child_elem, const IndexedNode &item) {
          if (apply_props(child_elem, *item.node)) {
            ++stats.updated;
          }
          if (item.node->kind == ViewKind::Element) {
            reconcile_container_children(child_elem, item.node->child_nodes, stats);
          }
        });

    stats.created += result.created;
    stats.reused += result.reused;
    stats.retired += result.retired;
    stats.moved += result.moved;
  }
};

ViewReconciler::ViewReconciler(Box &box, ViewReconcileLimits limits)
    : impl_(std::make_unique<Impl>(box, nullptr, limits)) {}

ViewReconciler::ViewReconciler(Box &box, Element &host, ViewReconcileLimits limits)
    : impl_(std::make_unique<Impl>(box, &host, limits)) {}

ViewReconciler::~ViewReconciler() noexcept = default;

ViewReconcileStats ViewReconciler::reconcile(const ViewNode &root) {
  std::size_t visited = 0;
  validate_tree(root, impl_->limits, 1, visited);

  ReconcileGuard guard(impl_->reconciling);
  ViewReconcileStats stats;

  if (impl_->host != nullptr) {
    std::vector<ViewNode> single;
    single.push_back(root);
    impl_->reconcile_container_children(*impl_->host, single, stats);
    impl_->root_element =
        impl_->host->child_count() > 0 ? impl_->host->child_at(0) : nullptr;
    stats.root = impl_->root_element;
    return stats;
  }

  const bool need_new_root =
      impl_->root_element == nullptr || impl_->root_kind != root.kind ||
      impl_->root_tag != root.tag;
  if (need_new_root) {
    impl_->root_element = create_element_for_node(impl_->box, root);
    impl_->root_kind = root.kind;
    impl_->root_tag = root.tag;
    impl_->box.set_root(impl_->root_element);
    ++stats.created;
  } else {
    ++stats.reused;
  }

  if (impl_->apply_props(*impl_->root_element, root)) {
    ++stats.updated;
  }
  if (root.kind == ViewKind::Element) {
    impl_->reconcile_container_children(*impl_->root_element, root.child_nodes, stats);
  }
  stats.root = impl_->root_element;
  return stats;
}

ViewReconcileStats ViewReconciler::reconcile_children(const std::vector<ViewNode> &children) {
  Element *container = impl_->host != nullptr ? impl_->host : impl_->root_element;
  if (!container) {
    throw std::invalid_argument(
        "ViewReconciler::reconcile_children requires a mounted host or root element");
  }
  std::size_t visited = 0;
  for (const auto &child : children) {
    validate_tree(child, impl_->limits, 1, visited);
  }

  ReconcileGuard guard(impl_->reconciling);
  ViewReconcileStats stats;
  impl_->reconcile_container_children(*container, children, stats);
  stats.root = container;
  return stats;
}

Element *ViewReconciler::root() const noexcept {
  return impl_->root_element;
}

ViewMount::ViewMount(Box &box, std::function<ViewNode()> render,
                     ViewReconcileLimits limits)
    : box_(box), reconciler_(box, limits), render_(std::move(render)) {}

ViewMount::ViewMount(Box &box, Element &host, std::function<ViewNode()> render,
                     ViewReconcileLimits limits)
    : box_(box), reconciler_(box, host, limits), render_(std::move(render)) {}

void ViewMount::mark_dirty() {
  dirty_ = true;
  box_.notify_dirty_paint();
}

ViewReconcileStats ViewMount::render_now() {
  if (!render_) {
    throw std::invalid_argument("ViewMount render callback must not be empty");
  }
  dirty_ = false;
  last_stats_ = reconciler_.reconcile(render_());
  ++render_count_;
  return last_stats_;
}

std::optional<ViewReconcileStats> ViewMount::flush_if_dirty() {
  if (!dirty_) {
    return std::nullopt;
  }
  return render_now();
}

} // namespace gUIkits::view
