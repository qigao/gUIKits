#include <gUIkits/components/registry.h>

#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/components/avatar_widget.h>
#include <gUIkits/components/badge_widget.h>
#include <gUIkits/components/breadcrumb_widget.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/calendar_widget.h>
#include <gUIkits/components/card_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/colorpicker_widget.h>
#include <gUIkits/components/divider_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/gradient_editor_widget.h>
#include <gUIkits/components/group_button_widget.h>
#include <gUIkits/components/image_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/markdown_widget.h>
#include <gUIkits/components/modal_widget.h>
#include <gUIkits/components/mobile_widgets.h>
#include <gUIkits/components/motion_widgets.h>
#include <gUIkits/components/pagination_widget.h>
#include <gUIkits/components/picker_widgets.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/spinner_widget.h>
#include <gUIkits/components/stepper_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/data_table_widget.h>
#include <gUIkits/components/dropzone_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <gUIkits/components/toast_widget.h>
#include <gUIkits/components/toggle_group_widget.h>
#include <gUIkits/components/tooltip_widget.h>
#include <gUIkits/components/tree_widget.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gUIkits::components {
namespace {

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

void add_basic(WidgetRegistry& registry) {
  {
    UiNodeDescriptor button_schema{UiNodeKind::Widget, UiContentModel::TextAndChildren};
    button_schema.properties = {{"icon-path", UiPropertyKind::String, false}};
    require_registration(registry.register_widget("button", [](const UiNodeDefinition &node) {
      auto widget = std::make_unique<ButtonWidget>(text_property(node));
      widget->set_icon_path(string_property(node, "icon-path"));
      widget->set_disabled(bool_property(node, "disabled"));
      widget->set_loading(bool_property(node, "loading"));
      return widget;
    }, std::move(button_schema)));
  }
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
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Text};
    schema.properties = {{"duration", UiPropertyKind::Number, false}};
    require_registration(registry.register_widget("number-flow", [](const UiNodeDefinition &node) {
      return std::make_unique<NumberFlowWidget>(float_property(node, "duration", 260));
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Empty};
    schema.properties = {{"length", UiPropertyKind::Integer, false},
                         {"value", UiPropertyKind::String, false},
                         {"readonly", UiPropertyKind::Boolean, false},
                         {"disabled", UiPropertyKind::Boolean, false}};
    require_registration(registry.register_widget("input-otp", [](const UiNodeDefinition &node) {
      auto widget = std::make_unique<InputOtpWidget>(integer_property(node, "length", 6));
      widget->set_text_value(string_property(node, "value"));
      widget->set_readonly(bool_property(node, "readonly"));
      widget->set_disabled(bool_property(node, "disabled"));
      return widget;
    }, std::move(schema)));
  }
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
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Text};
    schema.properties = {{"dot", UiPropertyKind::Boolean, false}};
    require_registration(registry.register_widget("badge", [](const UiNodeDefinition &node) {
      auto widget = std::make_unique<BadgeWidget>(text_property(node));
      widget->set_dot(bool_property(node, "dot"));
      return widget;
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Empty};
    schema.properties = {{"variant", UiPropertyKind::String, false}};
    require_registration(registry.register_widget("spinner", [](const UiNodeDefinition &node) {
      using Variant = SpinnerWidget::Variant;
      const auto value = string_property(node, "variant", "ring");
      if (value == "ring") return std::make_unique<SpinnerWidget>(Variant::Ring);
      if (value == "dots") return std::make_unique<SpinnerWidget>(Variant::Dots);
      if (value == "bars") return std::make_unique<SpinnerWidget>(Variant::Bars);
      throw std::invalid_argument("spinner: invalid variant");
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Empty};
    schema.properties = {{"orientation", UiPropertyKind::String, false},
                         {"label", UiPropertyKind::String, false}};
    require_registration(registry.register_widget("divider", [](const UiNodeDefinition &node) {
      const auto direction = string_property(node, "orientation", "horizontal");
      if (direction != "horizontal" && direction != "vertical")
        throw std::invalid_argument("divider: expected horizontal or vertical");
      using Axis = DividerWidget::Orientation;
      auto widget = std::make_unique<DividerWidget>(direction == "vertical" ? Axis::Vertical : Axis::Horizontal);
      widget->set_label(string_property(node, "label"));
      return widget;
    }, std::move(schema)));
  }
}

void add_selection(WidgetRegistry& registry) {
  {
    UiNodeDescriptor option_schema{UiNodeKind::Container, UiContentModel::Text};
    option_schema.properties = {
        {"value", UiPropertyKind::String, false},
        {"label", UiPropertyKind::String, false},
        {"disabled", UiPropertyKind::Boolean, false},
        {"selected", UiPropertyKind::Boolean, false},
    };
    require_registration(registry.register_element("option", std::move(option_schema)));
  }
  {
    UiNodeDescriptor tab_schema{UiNodeKind::Container, UiContentModel::TextAndChildren};
    tab_schema.properties = {
        {"icon-path", UiPropertyKind::String, false},
        {"title", UiPropertyKind::String, false},
        {"label", UiPropertyKind::String, false},
        {"value", UiPropertyKind::String, false},
        {"disabled", UiPropertyKind::Boolean, false},
        {"active", UiPropertyKind::Boolean, false},
    };
    require_registration(registry.register_element("tab", std::move(tab_schema)));
  }
  {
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
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Empty};
    schema.properties = {{"min-date", UiPropertyKind::String, true},
                         {"max-date", UiPropertyKind::String, true},
                         {"start-date", UiPropertyKind::String, false},
                         {"end-date", UiPropertyKind::String, false},
                         {"max-nights", UiPropertyKind::Integer, false},
                         {"locale", UiPropertyKind::String, false}};
    require_registration(registry.register_widget("date-range", [](const UiNodeDefinition &node) {
      auto range = std::make_unique<DateRangeWidget>(
          string_property(node, "min-date"), string_property(node, "max-date"),
          integer_property(node, "max-nights", 0), string_property(node, "locale", "en"));
      const auto start = string_property(node, "start-date");
      const auto end = string_property(node, "end-date");
      if (!start.empty() || !end.empty())
        range->set_interval(start, end);
      return range;
    }, std::move(schema)));
  }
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
  {
    UiNodeDescriptor tabs_schema{UiNodeKind::Widget, UiContentModel::Children};
    tabs_schema.properties = {
        {"variant", UiPropertyKind::String, false},
        {"active_index", UiPropertyKind::Integer, false},
        {"active_id", UiPropertyKind::String, false},
    };
    tabs_schema.allowed_child_tags = {"tab"};
    require_registration(registry.register_widget(
        "tabs", [](const UiNodeDefinition &node) {
          using Variant = TabsWidget::Variant;
          const auto variant = string_property(node, "variant");
          if (variant == "segmented") return std::make_unique<TabsWidget>(Variant::Segmented);
          if (variant == "floating") return std::make_unique<TabsWidget>(Variant::Floating);
          if (variant.empty() || variant == "underline") return std::make_unique<TabsWidget>();
          throw std::invalid_argument("tabs: expected underline, segmented or floating");
        },
        std::move(tabs_schema)));
  }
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
  register_default_widget<ColorPickerWidget>(registry, "colorpicker", UiContentModel::Empty);
  register_default_widget<GroupButtonWidget>(registry, "group-button", UiContentModel::Children);
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"multiple", UiPropertyKind::Boolean, false}};
    schema.allowed_child_tags = {"option"};
    schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("toggle-group", [](const UiNodeDefinition &node) {
      std::vector<ToggleGroupWidget::Option> options;
      std::vector<int> selected;
      const bool multiple = bool_property(node, "multiple");
      for (const auto &child : node.children) {
        auto label = string_property(child, "label", text_property(child));
        auto value = string_property(child, "value", label);
        if (label.empty()) label = value;
        if (bool_property(child, "selected")) selected.push_back(static_cast<int>(options.size()));
        options.push_back({std::move(value), std::move(label), bool_property(child, "disabled")});
      }
      auto widget = std::make_unique<ToggleGroupWidget>(options);
      widget->set_multi_select(multiple);
      if (multiple) widget->set_selected_indices(selected);
      else if (selected.size() > 1) throw std::invalid_argument("toggle-group: multiple selections");
      else if (!selected.empty()) widget->set_selected_index(selected.front());
      return widget;
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor crumb{UiNodeKind::Container, UiContentModel::Text};
    crumb.properties = {{"value", UiPropertyKind::String, true}};
    require_registration(registry.register_element("crumb", std::move(crumb)));
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"separator", UiPropertyKind::String, false}};
    schema.allowed_child_tags = {"crumb"};
    schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("breadcrumb", [](const UiNodeDefinition &node) {
      std::vector<BreadcrumbWidget::Item> items;
      for (const auto& child : node.children) {
        const auto value = string_property(child, "value");
        items.push_back({value, text_property(child, value)});
      }
      auto widget = std::make_unique<BreadcrumbWidget>();
      widget->set_separator(string_property(node, "separator", "/"));
      widget->set_items(items);
      return widget;
    }, std::move(schema)));
  }
  require_registration(registry.register_widget("pagination", [](const UiNodeDefinition &node) {
    return std::make_unique<PaginationWidget>(integer_property(node, "total_pages", 1),
                                              integer_property(node, "current_page", 1));
  }, UiContentModel::Empty));
  require_registration(registry.register_widget("stepper", [](const UiNodeDefinition &node) {
    return std::make_unique<StepperWidget>(
        integer_property(node, "value", 0), integer_property(node, "min", 0),
        integer_property(node, "max", 100), integer_property(node, "step", 1));
  }, UiContentModel::Empty));
}

void add_collections(WidgetRegistry& registry) {
  register_default_widget<AnimatedListWidget>(registry, "animated-list", UiContentModel::Children);
  for (const bool notifications : {false, true}) {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"step", UiPropertyKind::Number, false}};
    require_registration(registry.register_widget(notifications ? "notification-stack" : "animated-stack",
        [notifications](const UiNodeDefinition& node) {
          return std::make_unique<AnimatedStackWidget>(float_property(node, "step", 6), notifications);
        }, std::move(schema)));
  }
  {
    UiNodeDescriptor command_schema{UiNodeKind::Container, UiContentModel::Text};
    command_schema.properties = {
        {"value", UiPropertyKind::String, true},
        {"label", UiPropertyKind::String, false},
        {"keywords", UiPropertyKind::String, false},
        {"hint", UiPropertyKind::String, false},
        {"src", UiPropertyKind::String, false},
        {"aspect", UiPropertyKind::Number, false},
    };
    require_registration(registry.register_element("command", std::move(command_schema)));
  }
  {
    UiNodeDescriptor column_schema{UiNodeKind::Container, UiContentModel::Empty};
    column_schema.properties = {
        {"field", UiPropertyKind::String, false},
        {"sort", UiPropertyKind::String, false},
        {"prefix", UiPropertyKind::String, false},
        {"title", UiPropertyKind::String, false},
        {"header", UiPropertyKind::String, false},
        {"width", UiPropertyKind::Number, false},
    };
    require_registration(registry.register_element("column", std::move(column_schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"aspect", UiPropertyKind::Number, false},
                         {"index", UiPropertyKind::Integer, false}};
    schema.allowed_child_tags = {"image"};
    schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("carousel", [](const UiNodeDefinition &node) {
      std::vector<std::string> paths;
      for (const auto &child : node.children)
        paths.push_back(string_property(child, "src"));
      return std::make_unique<CarouselWidget>(std::move(paths), float_property(node, "aspect", 1.6f),
                                              integer_property(node, "index", 0));
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"placeholder", UiPropertyKind::String, false},
                         {"empty", UiPropertyKind::String, false}};
    schema.allowed_child_tags = {"command"};
    schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("command-palette", [](const UiNodeDefinition &node) {
      std::vector<CommandPaletteWidget::Command> entries;
      for (const auto &child : node.children) {
        entries.push_back({string_property(child, "value"),
                           string_property(child, "label", text_property(child)),
                           string_property(child, "keywords"), string_property(child, "hint"),
                           string_property(child, "src"), float_property(child, "aspect", 1)});
      }
      return std::make_unique<CommandPaletteWidget>(
          std::move(entries), string_property(node, "placeholder", "Search"),
          string_property(node, "empty", "No results"));
    }, std::move(schema)));
  }
  require_registration(registry.register_widget("sortable-list", [](const UiNodeDefinition &) {
    return std::make_unique<SortableListWidget>();
  }, UiContentModel::Text));
  {
    require_registration(registry.register_element("cell", UiContentModel::Text));
    UiNodeDescriptor row{UiNodeKind::Container, UiContentModel::Children};
    row.allowed_child_tags = {"cell"};
    row.properties = {{"value", UiPropertyKind::String, true}};
    require_registration(registry.register_element("row", std::move(row)));

    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"value-column", UiPropertyKind::String, false},
                         {"descending-first", UiPropertyKind::Boolean, false},
                         {"allow-deselect", UiPropertyKind::Boolean, false}};
    schema.allowed_child_tags = {"column", "row"};
    schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("data-table", [](const UiNodeDefinition &node) {
      std::vector<DataTableWidget::Column> columns;
      std::vector<DataTableWidget::Row> rows;
      for (const auto &child : node.children) {
        if (child.tag == "column") {
          const auto field = string_property(child, "field");
          const auto sort = string_property(child, "sort", "text");
          if (!rows.empty() || (sort != "text" && sort != "number"))
            throw std::invalid_argument("data-table requires text or number columns before rows");
          columns.push_back({field, string_property(child, "title", field),
                             float_property(child, "width", 1), sort == "number",
                             string_property(child, "prefix")});
        } else {
          DataTableWidget::Row entry{string_property(child, "value"), {}};
          for (const auto &cell : child.children)
            entry.cells.push_back(text_property(cell));
          rows.push_back(std::move(entry));
        }
      }
      auto table = std::make_unique<DataTableWidget>(std::move(columns), std::move(rows),
                                                     string_property(node, "value-column"));
      table->set_descending_first(bool_property(node, "descending-first"));
      table->set_allow_deselect(bool_property(node, "allow-deselect", true));
      return table;
    }, std::move(schema)));
  }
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
  {
    UiNodeDescriptor item{UiNodeKind::Container, UiContentModel::Children};
    item.properties = {{"value", UiPropertyKind::String, true},
                       {"label", UiPropertyKind::String, false},
                       {"expanded", UiPropertyKind::Boolean, false}};
    item.allowed_child_tags = {"tree-item"};
    require_registration(registry.register_element("tree-item", std::move(item)));
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"value", UiPropertyKind::String, false}};
    schema.allowed_child_tags = {"tree-item"};
    schema.consumes_children_as_model = true;
    require_registration(registry.register_widget("tree", [](const UiNodeDefinition &node) {
      auto tree = std::make_unique<TreeWidget>();
      std::unordered_set<std::string> ids;
      auto append = [&](auto& self, const UiNodeDefinition& branch, TreeNode* parent) -> void {
        for (const auto& child : branch.children) {
          const auto value = string_property(child, "value");
          if (value.empty() || !ids.insert(value).second)
            throw std::invalid_argument("tree: each item requires a unique nonempty value");
          auto item = tree->add_node(value, string_property(child, "label", value), parent);
          item->expanded = bool_property(child, "expanded");
          self(self, child, item.get());
        }
      };
      append(append, node, nullptr);
      const auto selected = string_property(node, "value");
      if (!selected.empty()) {
        if (!ids.count(selected)) throw std::invalid_argument("tree: unknown selection");
        tree->set_selected(selected);
      }
      return tree;
    }, std::move(schema)));
  }
}

void add_feedback(WidgetRegistry& registry) {
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"rings", UiPropertyKind::Integer, false}};
    require_registration(registry.register_widget("pulse", [](const UiNodeDefinition& node) {
      return std::make_unique<PulseWidget>(integer_property(node, "rings", 2));
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Empty};
    schema.properties = {{"bars", UiPropertyKind::Integer, false}};
    require_registration(registry.register_widget("level-meter", [](const UiNodeDefinition& node) {
      return std::make_unique<LevelMeterWidget>(integer_property(node, "bars", 5));
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Children};
    schema.properties = {{"snap-points", UiPropertyKind::String, false},
                         {"index", UiPropertyKind::Integer, false}};
    require_registration(registry.register_widget("bottom-sheet", [](const UiNodeDefinition &node) {
      return std::make_unique<BottomSheetWidget>(
          string_property(node, "snap-points", "25%,50%,90%"), integer_property(node, "index", 1));
    }, std::move(schema)));
  }
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::TextAndChildren};
    schema.properties = {{"anchor", UiPropertyKind::String, false},
                         {"side", UiPropertyKind::String, false},
                         {"delay", UiPropertyKind::Number, false}};
    require_registration(registry.register_widget("tooltip", [](const UiNodeDefinition &node) {
      auto widget = std::make_unique<TooltipWidget>(text_property(node));
      widget->set_anchor(string_property(node, "anchor"));
      widget->set_delay(float_property(node, "delay", widget->delay()));
      const auto side = string_property(node, "side", "top");
      if (side == "bottom") widget->set_position(TooltipWidget::Position::Bottom);
      else if (side == "left") widget->set_position(TooltipWidget::Position::Left);
      else if (side == "right") widget->set_position(TooltipWidget::Position::Right);
      else if (side != "top") throw std::invalid_argument("tooltip: invalid side");
      return widget;
    }, std::move(schema)));
  }
  require_registration(registry.register_widget("modal", [](const UiNodeDefinition &node) {
    return std::make_unique<ModalWidget>(string_property(node, "title"));
  }, UiContentModel::TextAndChildren));
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Text};
    schema.properties = {{"message", UiPropertyKind::String, false},
                         {"type", UiPropertyKind::String, false},
                         {"action", UiPropertyKind::String, false},
                         {"duration", UiPropertyKind::Number, false}};
    require_registration(registry.register_widget("toast", [](const UiNodeDefinition &node) {
      using Type = ToastWidget::Type;
      const auto name = string_property(node, "type", "default");
      Type type = Type::Default;
      if (name == "success") type = Type::Success;
      else if (name == "error") type = Type::Error;
      else if (name == "warning") type = Type::Warning;
      else if (name == "info") type = Type::Info;
      else if (name != "default") throw std::invalid_argument("toast: invalid type");
      auto widget = std::make_unique<ToastWidget>(string_property(node, "message", text_property(node)), type);
      widget->set_action(string_property(node, "action"));
      widget->set_duration(float_property(node, "duration", widget->duration()));
      return widget;
    }, std::move(schema)));
  }
}

void add_content(WidgetRegistry& registry) {
  require_registration(registry.register_widget("image", [](const UiNodeDefinition &node) {
    return std::make_unique<ImageWidget>(string_property(node, "src"));
  }, UiContentModel::Empty));
  {
    UiNodeDescriptor schema{UiNodeKind::Widget, UiContentModel::Empty};
    schema.properties = {{"accept", UiPropertyKind::String, false},
                         {"max-bytes", UiPropertyKind::Integer, false},
                         {"label", UiPropertyKind::String, false},
                         {"locale", UiPropertyKind::String, false}};
    require_registration(registry.register_widget("dropzone", [](const UiNodeDefinition &node) {
      return std::make_unique<DropzoneWidget>(string_property(node, "accept"),
          integer_property(node, "max-bytes", 10000000), string_property(node, "label"),
          string_property(node, "locale", "en"));
    }, std::move(schema)));
  }
  require_registration(registry.register_widget("avatar", [](const UiNodeDefinition &node) {
    return std::make_unique<AvatarWidget>(string_property(node, "name"),
                                          string_property(node, "image_url"));
  }, UiContentModel::Empty));
  register_default_widget<CardWidget>(registry, "card", UiContentModel::TextAndChildren);
  register_default_widget<GradientEditorWidget>(registry, "gradient-editor", UiContentModel::Empty);
  require_registration(registry.register_widget("markdown", [](const UiNodeDefinition &node) {
    return std::make_unique<MarkdownWidget>(string_property(node, "markdown", text_property(node)));
  }, UiContentModel::Text));
}

} // namespace

WidgetRegistry registry(std::initializer_list<Group> groups) {
  auto result = WidgetRegistry::elements();
  auto has = [&](Group group) { return std::find(groups.begin(), groups.end(), group) != groups.end(); };
  if (has(Group::Basic)) add_basic(result);
  if (has(Group::Selection)) add_selection(result);
  if (has(Group::Collections)) add_collections(result);
  if (has(Group::Feedback)) add_feedback(result);
  if (has(Group::Content)) add_content(result);
  return result;
}

WidgetRegistry standard_registry() {
  return registry({Group::Basic, Group::Selection, Group::Collections, Group::Feedback, Group::Content});
}

} // namespace gUIkits::components
