#include <gUIkits/widget_registry.h>

#include <gUIkits/widgets/accordion_widget.h>
#include <gUIkits/widgets/avatar_widget.h>
#include <gUIkits/widgets/badge_widget.h>
#include <gUIkits/widgets/breadcrumb_widget.h>
#include <gUIkits/widgets/button_widget.h>
#include <gUIkits/widgets/calendar_widget.h>
#include <gUIkits/widgets/card_widget.h>
#include <gUIkits/widgets/checkbox_widget.h>
#include <gUIkits/widgets/colorpicker_widget.h>
#include <gUIkits/widgets/divider_widget.h>
#include <gUIkits/widgets/dropdown_widget.h>
#include <gUIkits/widgets/gradient_editor_widget.h>
#include <gUIkits/widgets/group_button_widget.h>
#include <gUIkits/widgets/image_widget.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/label_widget.h>
#include <gUIkits/widgets/markdown_widget.h>
#include <gUIkits/widgets/modal_widget.h>
#include <gUIkits/widgets/pagination_widget.h>
#include <gUIkits/widgets/progressbar_widget.h>
#include <gUIkits/widgets/radio_widget.h>
#include <gUIkits/widgets/select_widget.h>
#include <gUIkits/widgets/slider_widget.h>
#include <gUIkits/widgets/spinner_widget.h>
#include <gUIkits/widgets/stepper_widget.h>
#include <gUIkits/widgets/switch_widget.h>
#include <gUIkits/widgets/table_widget.h>
#include <gUIkits/widgets/tabs_widget.h>
#include <gUIkits/widgets/textarea_widget.h>
#include <gUIkits/widgets/toast_widget.h>
#include <gUIkits/widgets/toggle_group_widget.h>
#include <gUIkits/widgets/tooltip_widget.h>
#include <gUIkits/widgets/tree_widget.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace gUIkits {

namespace {

WidgetRegistryError make_error(WidgetRegistryErrorCode code, std::string message) {
  return {code, std::move(message)};
}

const UiDocumentValue *find_property(const UiNodeDefinition &definition, std::string_view name) {
  const auto found = definition.properties.find(std::string(name));
  return found == definition.properties.end() ? nullptr : &found->second;
}

std::string string_property(const UiNodeDefinition &definition, std::string_view name,
                            std::string fallback = {}) {
  const auto *value = find_property(definition, name);
  if (!value) {
    return fallback;
  }
  const auto *text = std::get_if<std::string>(value);
  if (!text) {
    throw std::invalid_argument("widget '" + definition.id + "' property '" + std::string(name) +
                                "' requires a string value");
  }
  return *text;
}

std::string text_property(const UiNodeDefinition &definition, std::string fallback = {}) {
  if (find_property(definition, "text")) {
    return string_property(definition, "text");
  }
  return string_property(definition, "content", std::move(fallback));
}

bool bool_property(const UiNodeDefinition &definition, std::string_view name,
                   bool fallback = false) {
  const auto *value = find_property(definition, name);
  if (!value) {
    return fallback;
  }
  const auto *boolean = std::get_if<bool>(value);
  if (!boolean) {
    throw std::invalid_argument("widget '" + definition.id + "' property '" + std::string(name) +
                                "' requires a bool value");
  }
  return *boolean;
}

float float_property(const UiNodeDefinition &definition, std::string_view name, float fallback) {
  const auto *value = find_property(definition, name);
  if (!value) {
    return fallback;
  }
  const auto *number = std::get_if<float>(value);
  if (!number || !std::isfinite(*number)) {
    throw std::invalid_argument("widget '" + definition.id + "' property '" + std::string(name) +
                                "' requires a finite numeric value");
  }
  return *number;
}

int integer_property(const UiNodeDefinition &definition, std::string_view name, int fallback) {
  const float number = float_property(definition, name, static_cast<float>(fallback));
  const double converted = static_cast<double>(number);
  if (std::floor(converted) != converted ||
      converted < static_cast<double>(std::numeric_limits<int>::min()) ||
      converted > static_cast<double>(std::numeric_limits<int>::max())) {
    throw std::invalid_argument("widget '" + definition.id + "' property '" + std::string(name) +
                                "' requires an integer value");
  }
  return static_cast<int>(converted);
}

std::vector<std::string> list_property(const UiNodeDefinition &definition, std::string_view name) {
  const auto source = string_property(definition, name);
  std::vector<std::string> values;
  std::size_t begin = 0;
  while (begin <= source.size()) {
    const auto end = source.find(',', begin);
    const auto token_end = end == std::string::npos ? source.size() : end;
    auto first = source.find_first_not_of(" \t\r\n", begin);
    if (first != std::string::npos && first < token_end) {
      const auto last = source.find_last_not_of(" \t\r\n", token_end - 1);
      values.push_back(source.substr(first, last - first + 1));
    }
    if (end == std::string::npos) {
      break;
    }
    begin = end + 1;
  }
  return values;
}

void require_registration(WidgetRegistryError error) {
  if (error) {
    throw std::logic_error("invalid built-in WidgetRegistry: " + error.message);
  }
}

template <typename WidgetT>
void register_default_widget(WidgetRegistry &registry, const char *tag,
                             UiContentModel content) {
  require_registration(registry.register_widget(
      tag, [](const UiNodeDefinition &) { return std::make_unique<WidgetT>(); }, content));
}

} // namespace

WidgetRegistryError WidgetRegistry::register_element(std::string tag, UiContentModel content) {
  return register_element(std::move(tag), UiNodeDescriptor{UiNodeKind::Container, content});
}

WidgetRegistryError WidgetRegistry::register_element(std::string tag, UiNodeDescriptor schema) {
  if (tag.empty()) {
    return make_error(WidgetRegistryErrorCode::InvalidTag, "WidgetRegistry tag must not be empty");
  }
  if (schema.kind != UiNodeKind::Container || !schema.valid()) {
    return make_error(WidgetRegistryErrorCode::InvalidDescriptor, "invalid container content model");
  }
  if (!entries_.emplace(std::move(tag), Entry{schema, {}}).second) {
    return make_error(WidgetRegistryErrorCode::DuplicateTag,
                      "WidgetRegistry tag is already registered");
  }
  return {};
}

WidgetRegistryError WidgetRegistry::register_widget(std::string tag, Factory factory,
                                                      UiContentModel content) {
  return register_widget(std::move(tag), std::move(factory),
                         UiNodeDescriptor{UiNodeKind::Widget, content});
}

WidgetRegistryError WidgetRegistry::register_widget(std::string tag, Factory factory,
                                                      UiNodeDescriptor schema) {
  if (tag.empty()) {
    return make_error(WidgetRegistryErrorCode::InvalidTag, "WidgetRegistry tag must not be empty");
  }
  if (!factory) {
    return make_error(WidgetRegistryErrorCode::InvalidFactory,
                      "WidgetRegistry factory must not be empty");
  }
  if (schema.kind != UiNodeKind::Widget || !schema.valid()) {
    return make_error(WidgetRegistryErrorCode::InvalidDescriptor, "invalid widget content model");
  }
  if (!entries_.emplace(std::move(tag), Entry{schema, std::move(factory)}).second) {
    return make_error(WidgetRegistryErrorCode::DuplicateTag,
                      "WidgetRegistry tag is already registered");
  }
  return {};
}

bool WidgetRegistry::contains(std::string_view tag) const {
  return entries_.find(std::string(tag)) != entries_.end();
}

const UiNodeDescriptor *WidgetRegistry::descriptor(std::string_view tag) const {
  const auto found = entries_.find(std::string(tag));
  return found == entries_.end() ? nullptr : &found->second.descriptor;
}

UiDocumentError WidgetRegistry::validate(const UiDocumentDefinition &definition,
                                         const UiDocumentLimits &limits) const {
  std::size_t visited = 0;
  const auto check_node = [&](const UiNodeDefinition &node, std::size_t depth) -> UiDocumentError {
    if (depth > limits.max_depth) {
      return {UiDocumentErrorCode::DepthLimitExceeded, "UI schema exceeds maximum tree depth",
              node.source.line, node.source.column};
    }
    if (visited >= limits.max_nodes) {
      return {UiDocumentErrorCode::NodeLimitExceeded, "UI schema exceeds maximum node count",
              node.source.line, node.source.column};
    }
    ++visited;
    const auto *schema = descriptor(node.tag);
    if (!schema) {
      return {UiDocumentErrorCode::UnknownElementTag, "unknown registered UI tag: " + node.tag,
              node.source.line, node.source.column};
    }
    if (auto error = schema->validate_content(node)) return error;
    return schema->validate_properties(node);
  };
  if (auto error = check_node(definition.root, 1)) {
    return error;
  }
  struct Frame { const UiNodeDefinition *node; std::size_t next_child; };
  std::vector<Frame> path{{&definition.root, 0}};
  while (!path.empty()) {
    auto &frame = path.back();
    if (frame.next_child == frame.node->children.size()) {
      path.pop_back();
      continue;
    }
    const auto *child = &frame.node->children[frame.next_child++];
    if (auto error = check_node(*child, path.size() + 1)) {
      return error;
    }
    path.push_back({child, 0});
  }
  return {};
}

UiDocumentError WidgetRegistry::validate(const CompiledUiProgram &program,
                                         const UiDocumentLimits &limits) const {
  return validate(program.definition(), limits);
}

WidgetCreationResult WidgetRegistry::create(const UiNodeDefinition &definition) const {
  const auto found = entries_.find(definition.tag);
  if (found == entries_.end()) {
    return {{},
            make_error(WidgetRegistryErrorCode::UnknownTag,
                       "unknown registered UI tag: " + definition.tag)};
  }
  if (const auto error = found->second.descriptor.validate_content(definition)) {
    return {{}, make_error(WidgetRegistryErrorCode::InvalidContent, error.message)};
  }
  if (const auto error = found->second.descriptor.validate_properties(definition)) {
    return {{}, make_error(WidgetRegistryErrorCode::InvalidContent, error.message)};
  }
  if (!found->second.factory) {
    return {};
  }
  try {
    auto widget = found->second.factory(definition);
    if (!widget) {
      return {{},
              make_error(WidgetRegistryErrorCode::FactoryFailed,
                         "widget factory returned no widget for tag: " + definition.tag)};
    }
    return {std::move(widget), {}};
  } catch (const std::exception &exception) {
    return {
        {},
        make_error(WidgetRegistryErrorCode::FactoryFailed,
                   "widget factory failed for tag '" + definition.tag + "': " + exception.what())};
  } catch (...) {
    return {{},
            make_error(WidgetRegistryErrorCode::FactoryFailed, "widget factory failed for tag '" +
                                                                   definition.tag +
                                                                   "' with an unknown exception")};
  }
}

WidgetRegistry WidgetRegistry::builtins() {
  WidgetRegistry registry;
  static constexpr const char *kElementTags[] = {
      "div", "span",  "main", "section",  "article", "header", "footer",
      "nav", "aside", "form", "fieldset", "legend",  "p",      "a",
      "ul",  "ol",    "li",   "window",   "view",    "box",    "content",
      "figure", "figcaption", "h1", "h2", "h3", "h4", "h5", "h6"};
  for (const auto *tag : kElementTags) {
    // Generic Elements already support scalar text and ordered children.
    // Preserve that explicit container contract, not an unknown-tag fallback.
    require_registration(registry.register_element(tag, UiContentModel::TextAndChildren));
  }

  // Declarative composite child elements for Mode A XML schemas.
  {
    UiNodeDescriptor option_schema{UiNodeKind::Container, UiContentModel::Text};
    option_schema.properties = {
        {"value", UiPropertyKind::String, false},
        {"label", UiPropertyKind::String, false},
        {"disabled", UiPropertyKind::Boolean, false},
        {"selected", UiPropertyKind::Boolean, false},
    };
    require_registration(registry.register_element("option", std::move(option_schema)));

    UiNodeDescriptor tab_schema{UiNodeKind::Container, UiContentModel::TextAndChildren};
    tab_schema.properties = {
        {"title", UiPropertyKind::String, false},
        {"label", UiPropertyKind::String, false},
        {"value", UiPropertyKind::String, false},
        {"disabled", UiPropertyKind::Boolean, false},
        {"active", UiPropertyKind::Boolean, false},
    };
    require_registration(registry.register_element("tab", std::move(tab_schema)));

    UiNodeDescriptor accordion_item_schema{UiNodeKind::Container, UiContentModel::TextAndChildren};
    accordion_item_schema.properties = {
        {"title", UiPropertyKind::String, false},
        {"label", UiPropertyKind::String, false},
        {"value", UiPropertyKind::String, false},
        {"expanded", UiPropertyKind::Boolean, false},
        {"content_height", UiPropertyKind::Number, false},
    };
    require_registration(
        registry.register_element("accordion-item", std::move(accordion_item_schema)));

    UiNodeDescriptor column_schema{UiNodeKind::Container, UiContentModel::Empty};
    column_schema.properties = {
        {"field", UiPropertyKind::String, false},
        {"title", UiPropertyKind::String, false},
        {"header", UiPropertyKind::String, false},
        {"width", UiPropertyKind::Number, false},
    };
    require_registration(registry.register_element("column", std::move(column_schema)));

    UiNodeDescriptor if_schema{UiNodeKind::Container, UiContentModel::Children};
    if_schema.properties = {
        {"cond", UiPropertyKind::String, true},
    };
    require_registration(registry.register_element("if", std::move(if_schema)));

    UiNodeDescriptor repeat_schema{UiNodeKind::Container, UiContentModel::SingleChild};
    repeat_schema.properties = {
        {"items", UiPropertyKind::String, true},
        {"key", UiPropertyKind::String, false},
        {"as", UiPropertyKind::String, false},
        {"virtual", UiPropertyKind::Boolean, false},
        {"item-height", UiPropertyKind::Number, false},
        {"gap", UiPropertyKind::Number, false},
        {"overscan", UiPropertyKind::Integer, false},
    };
    repeat_schema.is_template_container = true;
    require_registration(registry.register_element("repeat", std::move(repeat_schema)));
  }

  require_registration(registry.register_widget("button", [](const UiNodeDefinition &node) {
    auto widget = std::make_unique<ButtonWidget>(text_property(node));
    widget->set_disabled(bool_property(node, "disabled"));
    widget->set_loading(bool_property(node, "loading"));
    return widget;
  }, UiContentModel::TextAndChildren));
  require_registration(registry.register_widget("label", [](const UiNodeDefinition &node) {
    return std::make_unique<LabelWidget>(text_property(node));
  }, UiContentModel::Text));
  {
    UiNodeDescriptor input_schema{UiNodeKind::Widget, UiContentModel::Empty};
    input_schema.properties = {
        {"type", UiPropertyKind::String, false},
        {"placeholder", UiPropertyKind::String, false},
        {"value", UiPropertyKind::String, false},
    };
    require_registration(registry.register_widget("input", [](const UiNodeDefinition &node) {
      auto type = string_property(node, "type");
      std::transform(type.begin(), type.end(), type.begin(), [](unsigned char ch) {
        return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
      });
      auto widget = std::make_unique<InputWidget>(string_property(node, "placeholder"),
                                                  type == "password" || bool_property(node, "password"));
      widget->set_text(string_property(node, "value"));
      widget->set_readonly(bool_property(node, "readonly"));
      widget->set_disabled(bool_property(node, "disabled"));
      return widget;
    }, std::move(input_schema)));
  }
  require_registration(registry.register_widget("checkbox", [](const UiNodeDefinition &node) {
    auto widget = std::make_unique<CheckboxWidget>(
        string_property(node, "label", text_property(node)), bool_property(node, "checked"));
    widget->set_disabled(bool_property(node, "disabled"));
    return widget;
  }, UiContentModel::Text));
  require_registration(registry.register_widget("radio", [](const UiNodeDefinition &node) {
    auto widget = std::make_unique<RadioWidget>(
        string_property(node, "label", text_property(node)), string_property(node, "value"),
        string_property(node, "group"), bool_property(node, "checked"));
    widget->set_disabled(bool_property(node, "disabled"));
    return widget;
  }, UiContentModel::Text));
  require_registration(registry.register_widget("switch", [](const UiNodeDefinition &node) {
    auto widget = std::make_unique<SwitchWidget>(
        string_property(node, "label", text_property(node)), bool_property(node, "checked"));
    widget->set_disabled(bool_property(node, "disabled"));
    return widget;
  }, UiContentModel::Text));
  require_registration(registry.register_widget("slider", [](const UiNodeDefinition &node) {
    auto widget = std::make_unique<SliderWidget>(
        float_property(node, "min", 0.0F), float_property(node, "max", 100.0F),
        float_property(node, "value", 50.0F), float_property(node, "step", 0.0F));
    widget->set_disabled(bool_property(node, "disabled"));
    return widget;
  }, UiContentModel::Empty));
  require_registration(registry.register_widget("progress", [](const UiNodeDefinition &node) {
    return std::make_unique<ProgressBarWidget>(float_property(node, "value", 0.0F),
                                               bool_property(node, "indeterminate"));
  }, UiContentModel::Empty));
  require_registration(registry.register_widget("textarea", [](const UiNodeDefinition &node) {
    auto widget = std::make_unique<TextAreaWidget>(
        string_property(node, "value", text_property(node)), string_property(node, "placeholder"));
    widget->set_readonly(bool_property(node, "readonly"));
    widget->set_disabled(bool_property(node, "disabled"));
    return widget;
  }, UiContentModel::Text));
  {
    UiNodeDescriptor select_schema{UiNodeKind::Widget, UiContentModel::Children};
    select_schema.properties = {
        {"options", UiPropertyKind::String, false},
        {"selected_index", UiPropertyKind::Integer, false},
        {"value", UiPropertyKind::String, false},
        {"disabled", UiPropertyKind::Boolean, false},
    };
    select_schema.allowed_child_tags = {"option"};
    select_schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("select", [](const UiNodeDefinition &node) {
      std::vector<std::string> options = list_property(node, "options");
      if (!options.empty() && !node.children.empty()) {
        throw std::invalid_argument("select '" + node.id +
                                    "' cannot declare both options attribute and <option> children");
      }
      std::vector<SelectWidget::Option> items;
      items.reserve(node.children.size());
      int child_selected_index = -1;
      int first_enabled_index = -1;
      for (std::size_t index = 0; index < node.children.size(); ++index) {
        const auto &child = node.children[index];
        const auto text = text_property(child);
        auto value = string_property(child, "value", text);
        std::string label = string_property(child, "label", text);
        if (label.empty()) {
          label = value;
        }
        const bool disabled = bool_property(child, "disabled");
        items.push_back({std::move(label), std::move(value), disabled});
        if (!disabled && first_enabled_index < 0) {
          first_enabled_index = static_cast<int>(index);
        }
        if (bool_property(child, "selected")) {
          child_selected_index = static_cast<int>(index);
        }
      }
      auto widget = std::make_unique<SelectWidget>(options);
      if (!items.empty()) {
        widget->set_items(std::move(items));
      }
      int selected_index = integer_property(node, "selected_index", child_selected_index);
      if (selected_index < 0 && find_property(node, "value")) {
        selected_index = widget->find_option_index(string_property(node, "value"));
      } else if (!find_property(node, "selected_index") && selected_index < 0) {
        selected_index = first_enabled_index;
      }
      widget->set_selected_index(selected_index);
      widget->set_disabled(bool_property(node, "disabled"));
      return widget;
    }, std::move(select_schema)));
  }
  require_registration(registry.register_widget("tooltip", [](const UiNodeDefinition &node) {
    return std::make_unique<TooltipWidget>(text_property(node));
  }, UiContentModel::TextAndChildren));
  require_registration(registry.register_widget("modal", [](const UiNodeDefinition &node) {
    return std::make_unique<ModalWidget>(string_property(node, "title"));
  }, UiContentModel::TextAndChildren));
  {
    UiNodeDescriptor tabs_schema{UiNodeKind::Widget, UiContentModel::Children};
    tabs_schema.properties = {
        {"active_index", UiPropertyKind::Integer, false},
        {"active_id", UiPropertyKind::String, false},
    };
    tabs_schema.allowed_child_tags = {"tab"};
    require_registration(registry.register_widget(
        "tabs", [](const UiNodeDefinition &) { return std::make_unique<TabsWidget>(); },
        std::move(tabs_schema)));
  }
  require_registration(registry.register_widget("image", [](const UiNodeDefinition &node) {
    return std::make_unique<ImageWidget>(string_property(node, "src"));
  }, UiContentModel::Empty));
  require_registration(registry.register_widget("badge", [](const UiNodeDefinition &node) {
    return std::make_unique<BadgeWidget>(text_property(node));
  }, UiContentModel::Text));
  register_default_widget<SpinnerWidget>(registry, "spinner", UiContentModel::Empty);
  register_default_widget<DividerWidget>(registry, "divider", UiContentModel::Empty);
  require_registration(registry.register_widget("toast", [](const UiNodeDefinition &node) {
    return std::make_unique<ToastWidget>(string_property(node, "message", text_property(node)));
  }, UiContentModel::Text));
  {
    UiNodeDescriptor dropdown_schema{UiNodeKind::Widget, UiContentModel::Children};
    dropdown_schema.properties = {
        {"placeholder", UiPropertyKind::String, false},
        {"value", UiPropertyKind::String, false},
        {"selected_index", UiPropertyKind::Integer, false},
    };
    dropdown_schema.allowed_child_tags = {"option"};
    dropdown_schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("dropdown", [](const UiNodeDefinition &node) {
      auto widget =
          std::make_unique<DropdownWidget>(string_property(node, "placeholder", "Select..."));
      int child_selected_index = -1;
      for (std::size_t index = 0; index < node.children.size(); ++index) {
        const auto &child = node.children[index];
        const std::string label = string_property(child, "label", text_property(child));
        const std::string value = string_property(child, "value", label);
        const bool disabled = bool_property(child, "disabled");
        widget->add_option(label, value, disabled);
        if (bool_property(child, "selected")) {
          child_selected_index = static_cast<int>(index);
        }
      }
      if (find_property(node, "value")) {
        widget->set_selected_value(string_property(node, "value"));
      } else if (find_property(node, "selected_index")) {
        widget->set_selected_index(integer_property(node, "selected_index", -1));
      } else if (child_selected_index >= 0) {
        widget->set_selected_index(child_selected_index);
      }
      return widget;
    }, std::move(dropdown_schema)));
  }
  {
    UiNodeDescriptor accordion_schema{UiNodeKind::Widget, UiContentModel::Children};
    accordion_schema.properties = {
        {"allow_multiple", UiPropertyKind::Boolean, false},
    };
    accordion_schema.allowed_child_tags = {"accordion-item"};
    accordion_schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("accordion", [](const UiNodeDefinition &node) {
      auto widget = std::make_unique<AccordionWidget>();
      widget->set_allow_multiple(bool_property(node, "allow_multiple"));
      for (std::size_t index = 0; index < node.children.size(); ++index) {
        const auto &child = node.children[index];
        const std::string title =
            string_property(child, "title", string_property(child, "label", text_property(child)));
        const std::string section_id =
            !child.id.empty()
                ? child.id
                : string_property(child, "value",
                                  title.empty() ? ("section-" + std::to_string(index)) : title);
        const float content_height = float_property(child, "content_height", 100.0F);
        widget->add_section(title, section_id, content_height);
        if (bool_property(child, "expanded")) {
          widget->expand(section_id);
        }
      }
      return widget;
    }, std::move(accordion_schema)));
  }
  register_default_widget<CalendarWidget>(registry, "calendar", UiContentModel::Empty);
  {
    UiNodeDescriptor table_schema{UiNodeKind::Widget, UiContentModel::Children};
    table_schema.allowed_child_tags = {"column"};
    table_schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("table", [](const UiNodeDefinition &node) {
      auto widget = std::make_unique<TableWidget>();
      for (const auto &child : node.children) {
        const std::string header = string_property(
            child, "title", string_property(child, "header", string_property(child, "field")));
        const float width = float_property(child, "width", 100.0F);
        widget->add_column(header, width);
      }
      return widget;
    }, std::move(table_schema)));
  }
  register_default_widget<TreeWidget>(registry, "tree", UiContentModel::Children);
  register_default_widget<ColorPickerWidget>(registry, "colorpicker", UiContentModel::Empty);
  register_default_widget<GroupButtonWidget>(registry, "group-button", UiContentModel::Children);
  register_default_widget<ToggleGroupWidget>(registry, "toggle-group", UiContentModel::Children);
  require_registration(registry.register_widget("avatar", [](const UiNodeDefinition &node) {
    return std::make_unique<AvatarWidget>(string_property(node, "name"),
                                          string_property(node, "image_url"));
  }, UiContentModel::Empty));
  register_default_widget<CardWidget>(registry, "card", UiContentModel::TextAndChildren);
  register_default_widget<BreadcrumbWidget>(registry, "breadcrumb", UiContentModel::Children);
  require_registration(registry.register_widget("pagination", [](const UiNodeDefinition &node) {
    return std::make_unique<PaginationWidget>(integer_property(node, "total_pages", 1),
                                              integer_property(node, "current_page", 1));
  }, UiContentModel::Empty));
  require_registration(registry.register_widget("stepper", [](const UiNodeDefinition &node) {
    return std::make_unique<StepperWidget>(
        integer_property(node, "value", 0), integer_property(node, "min", 0),
        integer_property(node, "max", 100), integer_property(node, "step", 1));
  }, UiContentModel::Empty));
  register_default_widget<GradientEditorWidget>(registry, "gradient-editor", UiContentModel::Empty);
  require_registration(registry.register_widget("markdown", [](const UiNodeDefinition &node) {
    return std::make_unique<MarkdownWidget>(string_property(node, "markdown", text_property(node)));
  }, UiContentModel::Text));
  return registry;
}

} // namespace gUIkits
