#include <flexUI/ui_document.h>

#include <flexUI/box.h>
#include <flexUI/element.h>
#include <flexUI/widget_registry.h>
#include <flexUI/widgets/image_widget.h>
#include <flexUI/widgets/tabs_widget.h>
#include <flexUI/tailwind_native.h>

#include <flex/dsl/flex_parser.h>
#include <flex/core/expr_mir.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace flexUI {

namespace {

using flex::parser::AstNode;
using flex::parser::AstUiDocument;

UiDocumentError make_error(UiDocumentErrorCode code, std::string message, int line = 0,
                           int column = 0) {
  return UiDocumentError{code, std::move(message), line, column};
}

bool is_string_property(const std::string &name) {
  return name == "native-paint" || name == "class" || name == "classes" || name == "utility" || name == "utilities" ||
         name == "text" || name == "content" || name == "slot" ||
         name.rfind("var.", 0) == 0 || name.rfind("on.", 0) == 0 ||
         name.rfind("bind.", 0) == 0;
}

template <typename Properties>
bool has_alias_conflict(const Properties &properties, const char *first,
                        const char *second) {
  return properties.count(first) != 0 && properties.count(second) != 0;
}

template <typename Properties>
UiDocumentError validate_node_fields(
    const std::string &tag, const std::string &id,
    const Properties &properties, const UiDocumentLimits &limits,
    std::unordered_set<std::string> &ids) {
  if (tag.empty()) {
    return make_error(UiDocumentErrorCode::InvalidNode,
                      "UI nodes require a non-empty tag");
  }
  if (tag.size() > limits.max_string_bytes || id.size() > limits.max_string_bytes) {
    return make_error(UiDocumentErrorCode::StringLimitExceeded,
                      "UI node tag or id exceeds the string limit");
  }
  if (!id.empty() && !ids.insert(id).second) {
    return make_error(UiDocumentErrorCode::DuplicateElementId,
                      "duplicate UI element id: " + id);
  }
  if (properties.size() > limits.max_properties_per_node) {
    return make_error(UiDocumentErrorCode::PropertyLimitExceeded,
                      "UI node exceeds maximum property count: " + id);
  }
  if (has_alias_conflict(properties, "class", "classes") ||
      has_alias_conflict(properties, "utility", "utilities") ||
      has_alias_conflict(properties, "text", "content")) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "UI node contains conflicting property aliases: " + id);
  }

  if ((properties.count("layout_width") != 0) !=
      (properties.count("layout_height") != 0)) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "explicit layout size requires width and height together");
  }
  if (properties.count("slot") &&
      (properties.count("attr.data-slot") || properties.count("data-slot"))) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "UI slot cannot be overridden by a data-slot attribute");
  }

  for (const auto &[name, value] : properties) {
    if (name.empty() || name == "id" || name == "attr.id") {
      return make_error(UiDocumentErrorCode::InvalidProperty,
                        "invalid or reserved UI property on node: " + id);
    }
    if (name.size() > limits.max_string_bytes) {
      return make_error(UiDocumentErrorCode::StringLimitExceeded,
                        "UI property name exceeds the string limit");
    }
    if (const auto *text = std::get_if<std::string>(&value)) {
      if (text->size() > limits.max_string_bytes) {
        return make_error(UiDocumentErrorCode::StringLimitExceeded,
                          "UI property value exceeds the string limit: " + name);
      }
    }
    if (is_string_property(name) && !std::holds_alternative<std::string>(value)) {
      return make_error(UiDocumentErrorCode::InvalidProperty,
                        "UI property requires a string value: " + name);
    }
    if (name == "focusable" && !std::holds_alternative<bool>(value)) {
      return make_error(UiDocumentErrorCode::InvalidProperty, "focusable requires a bool value");
    }
    if (name == "layout_width" || name == "layout_height") {
      const auto *number = std::get_if<float>(&value);
      if (!number || !std::isfinite(*number) || *number <= 0.0F) {
        return make_error(UiDocumentErrorCode::InvalidProperty,
                          "explicit layout size requires finite positive floats");
      }
    }
    if (name == "tab_index") {
      const auto *number = std::get_if<float>(&value);
      const double converted = number ? static_cast<double>(*number) : 0.0;
      if (!number || !std::isfinite(converted) || std::floor(converted) != converted ||
          converted < static_cast<double>(std::numeric_limits<int>::min()) ||
          converted > static_cast<double>(std::numeric_limits<int>::max())) {
        return make_error(UiDocumentErrorCode::InvalidProperty,
                          "tab_index requires a finite integer value");
      }
    }
    if (name.rfind("var.", 0) == 0 && name.size() == 4) {
      return make_error(UiDocumentErrorCode::InvalidProperty,
                        "var. requires a CSS custom property name");
    }
    if (name.rfind("attr.", 0) == 0 && name.size() == 5) {
      return make_error(UiDocumentErrorCode::InvalidProperty, "attr. requires an attribute name");
    }
    if (name.rfind("on.", 0) == 0 && name.size() == 3) {
      return make_error(UiDocumentErrorCode::InvalidProperty, "on. requires an event name");
    }
  }
  return {};
}

UiDocumentError validate_node(const AstNode &node, const UiDocumentLimits &limits,
                              std::size_t depth, std::size_t &node_count,
                              std::unordered_set<std::string> &ids) {
  if (depth > limits.max_depth) {
    return make_error(UiDocumentErrorCode::DepthLimitExceeded,
                      "UI document exceeds maximum tree depth");
  }
  if (++node_count > limits.max_nodes) {
    return make_error(UiDocumentErrorCode::NodeLimitExceeded,
                      "UI document exceeds maximum node count");
  }
  auto error =
      validate_node_fields(node.type, node.id, node.properties, limits, ids);
  if (error) {
    return error;
  }
  for (const auto &duplicate : node.duplicate_properties) {
    if (duplicate.name.rfind("on.", 0) == 0) {
      return make_error(UiDocumentErrorCode::DuplicateEventBinding,
                        "duplicate UI event binding on element '" + node.id +
                            "': " + duplicate.name,
                        duplicate.source.line, duplicate.source.column);
    }
    if (duplicate.name.rfind("bind.", 0) == 0) {
      return make_error(UiDocumentErrorCode::DuplicateBindingTarget,
                        "duplicate UI binding target on element '" + node.id +
                            "': " + duplicate.name,
                        duplicate.source.line, duplicate.source.column);
    }
  }
  for (const auto &child : node.children) {
    if (!child) {
      return make_error(UiDocumentErrorCode::InvalidNode, "UI document contains a null child");
    }
    error = validate_node(*child, limits, depth + 1, node_count, ids);
    if (error) {
      return error;
    }
  }
  return {};
}

// Native chart/DOT projection is immutable typed UI input, not imperative
// mutation of a live Box. Reject nonfinite geometry or colors before any
// Element or Widget factory is invoked.
UiDocumentError validate_native_presentation(
    const UiNodeDefinition &node, const UiDocumentLimits &limits) {
  if (node.native_widget_key.size() > limits.max_string_bytes) {
    return make_error(UiDocumentErrorCode::StringLimitExceeded,
                      "native widget key exceeds the bounded string limit");
  }
  if (!node.presentation) return {};
  const auto &p = *node.presentation;
  if (p.absolute && p.relative) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "native UI position cannot be absolute and relative");
  }
  if (p.absolute && !p.has_bounds) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "native absolute positioning requires explicit bounds");
  }
  if (p.has_bounds &&
      (!std::isfinite(p.x) || !std::isfinite(p.y) ||
       !std::isfinite(p.width) || !std::isfinite(p.height) ||
       p.width <= 0.0f || p.height <= 0.0f)) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "native layout bounds must be finite and positive");
  }
  const auto color_ok = [](const std::optional<Color> &value) {
    if (!value) return true;
    const auto &v = *value;
    return std::isfinite(v.r) && std::isfinite(v.g) &&
           std::isfinite(v.b) && std::isfinite(v.a) &&
           v.r >= 0.0f && v.r <= 1.0f &&
           v.g >= 0.0f && v.g <= 1.0f &&
           v.b >= 0.0f && v.b <= 1.0f &&
           v.a >= 0.0f && v.a <= 1.0f;
  };
  if (!color_ok(p.background_color) ||
      !color_ok(p.border_color) || !color_ok(p.text_color)) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "native color components must be finite within [0, 1]");
  }
  if ((p.border_width &&
       (!std::isfinite(*p.border_width) || *p.border_width < 0.0f)) ||
      (p.border_radius &&
       (!std::isfinite(*p.border_radius) || *p.border_radius < 0.0f)) ||
      (p.opacity &&
       (!std::isfinite(*p.opacity) || *p.opacity < 0.0f ||
        *p.opacity > 1.0f)) ||
      (p.font_size &&
       (!std::isfinite(*p.font_size) || *p.font_size <= 0.0f)) ||
      (p.font_family && p.font_family->size() > limits.max_string_bytes)) {
    return make_error(UiDocumentErrorCode::InvalidProperty,
                      "invalid native border, opacity or font presentation");
  }
  return {};
}

UiDocumentError validate_definition_node(const UiNodeDefinition &node,
                                         const UiDocumentLimits &limits, std::size_t depth,
                                         std::size_t &node_count,
                                         std::unordered_set<std::string> &ids) {
  if (depth > limits.max_depth) {
    return make_error(UiDocumentErrorCode::DepthLimitExceeded,
                      "UI document exceeds maximum tree depth");
  }
  if (++node_count > limits.max_nodes) {
    return make_error(UiDocumentErrorCode::NodeLimitExceeded,
                      "UI document exceeds maximum node count");
  }
  auto error =
      validate_node_fields(node.tag, node.id, node.properties, limits, ids);
  if (error) {
    return error;
  }
  error = validate_native_presentation(node, limits);
  if (error) return error;
  for (const auto &child : node.children) {
    error = validate_definition_node(child, limits, depth + 1, node_count, ids);
    if (error) {
      return error;
    }
  }
  return {};
}

// Mounted native effect profile: image tint and isolated subtree opacity,
// unconditional or hover. Compile once before publication and charge
// immutable rule memory across the tree.
bool native_paint_has_image_tint(const tailwind::NativeProgram& program) {
  using Id = detail::StylePropertyId;
  return std::any_of(program.rules().begin(), program.rules().end(),
                     [](const auto& rule) {
    return rule.declaration.property == Id::ImageTintStrength ||
           rule.declaration.property == Id::ImageTintColor;
  });
}

bool native_paint_has_group(const tailwind::NativeProgram& program) {
  return std::any_of(program.rules().begin(), program.rules().end(),
                     [](const auto& rule) {
    return rule.declaration.property == detail::StylePropertyId::GroupOpacity ||
           rule.declaration.property == detail::StylePropertyId::GroupGaussian5 ||
           rule.declaration.property == detail::StylePropertyId::GroupBlur;
  });
}

bool native_paint_has_blur(const tailwind::NativeProgram& program) {
  return std::any_of(program.rules().begin(), program.rules().end(),
                     [](const auto& rule) {
    return rule.declaration.property == detail::StylePropertyId::GroupBlur;
  });
}

bool native_paint_has_gaussian5(const tailwind::NativeProgram& program) {
  return std::any_of(program.rules().begin(), program.rules().end(),
                     [](const auto& rule) {
    return rule.declaration.property == detail::StylePropertyId::GroupGaussian5;
  });
}

UiDocumentError lower_native_paint(UiNodeDefinition &node,
                                   const UiDocumentLimits &limits,
                                   std::size_t &retained) {
  node.native_paint.reset();
  const auto found = node.properties.find("native-paint");
  if (found != node.properties.end()) {
    const auto span = node.property_spans.find("native-paint");
    const auto location = span == node.property_spans.end() ? node.source : span->second;
    const auto invalid = [&](std::string message) {
      return make_error(UiDocumentErrorCode::InvalidNativePaint,
                        std::move(message), location.line, location.column);
    };
    const auto *source = std::get_if<std::string>(&found->second);
    if (!source) return invalid("native-paint requires a class string");
    auto compiled = tailwind::compile_native_class_list(*source);
    if (!compiled) {
      return invalid("native-paint: " + compiled.diagnostic.message +
                     " (decoded attribute byte " +
                     std::to_string(compiled.diagnostic.source.offset) + ")");
    }
    if (compiled.program->rules().empty()) {
      return invalid("native-paint requires at least one supported effect declaration");
    }
    if (native_paint_has_gaussian5(*compiled.program) && native_paint_has_blur(*compiled.program))
      return invalid("one element cannot declare both Gaussian5 and variable group blur");
    for (const auto &rule : compiled.program->rules()) {
      using Id = detail::StylePropertyId;
      const auto property = rule.declaration.property;
      const bool tint = property == Id::ImageTintStrength || property == Id::ImageTintColor;
      if ((!tint && property != Id::GroupOpacity && property != Id::GroupGaussian5 &&
           property != Id::GroupBlur) ||
          (rule.condition.required & ~tailwind::NativeHover) != 0u) {
        return invalid("mounted native-paint admits image tint, group opacity, Gaussian5, group blur and hover");
      }
      if (tint && node.tag != "image")
        return invalid("image tint is admitted only on image widgets");
    }
    const auto bytes = compiled.program->retained_bytes();
    if (retained > limits.max_native_paint_bytes ||
        bytes > limits.max_native_paint_bytes - retained) {
      return make_error(UiDocumentErrorCode::ResourceLimitExceeded,
                        "compiled native paint exceeds document retained budget",
                        location.line, location.column);
    }
    retained += bytes;
    node.native_paint = std::move(compiled.program);
  }
  for (auto &child : node.children) {
    if (auto error = lower_native_paint(child, limits, retained)) return error;
  }
  return {};
}

UiNodeDefinition copy_node(const AstNode &source) {
  UiNodeDefinition target;
  target.tag = source.type;
  target.id = source.id;
  target.properties = source.properties;
  for (const auto &[name, span] : source.property_spans) {
    target.property_spans.emplace(
        name, SourceSpan{span.line, span.column, span.length});
  }
  target.children.reserve(source.children.size());
  for (const auto &child : source.children) {
    target.children.push_back(copy_node(*child));
  }
  return target;
}

static constexpr std::pair<std::string_view, UiEventKind> kUiEvents[] = {
    {"click", UiEventKind::Click},
    {"mouse_move", UiEventKind::MouseMove},
    {"mouse_down", UiEventKind::MouseDown},
    {"mouse_up", UiEventKind::MouseUp},
    {"mouse_wheel", UiEventKind::MouseWheel},
    {"key_down", UiEventKind::KeyDown},
    {"key_up", UiEventKind::KeyUp},
    {"text_input", UiEventKind::TextInput},
    {"key_input_complete", UiEventKind::KeyInputComplete},
    {"focus_in", UiEventKind::FocusIn},
    {"focus_out", UiEventKind::FocusOut},
    {"composition_start", UiEventKind::CompositionStart},
    {"composition_update", UiEventKind::CompositionUpdate},
    {"composition_end", UiEventKind::CompositionEnd},
    {"change", UiEventKind::Change},
    {"submit", UiEventKind::Submit},
};

bool resolve_event_kind(std::string_view name, UiEventKind &kind) {
  const auto found = std::find_if(
      std::begin(kUiEvents), std::end(kUiEvents),
      [name](const auto &entry) { return entry.first == name; });
  if (found == std::end(kUiEvents)) {
    return false;
  }
  kind = found->second;
  return true;
}

std::string_view event_kind_name(UiEventKind kind) {
  const auto found = std::find_if(
      std::begin(kUiEvents), std::end(kUiEvents),
      [kind](const auto &entry) { return entry.second == kind; });
  if (found == std::end(kUiEvents)) {
    throw std::logic_error("compiled UI program contains an invalid event kind");
  }
  return found->first;
}

UiDocumentError lower_event_bindings(const UiNodeDefinition &node,
                                     const UiDocumentLimits &limits,
                                     std::vector<EventBinding> &bindings) {
  std::vector<EventBinding> node_bindings;
  for (const auto &[name, value] : node.properties) {
    if (name.rfind("on.", 0) != 0) {
      continue;
    }

    const auto span_it = node.property_spans.find(name);
    const SourceSpan span =
        span_it == node.property_spans.end() ? SourceSpan{} : span_it->second;
    if (node.id.empty()) {
      return make_error(UiDocumentErrorCode::RequiredElementId,
                        "UI event bindings require an explicit element id",
                        span.line, span.column);
    }
    UiEventKind kind;
    if (!resolve_event_kind(std::string_view(name).substr(3), kind)) {
      return make_error(UiDocumentErrorCode::UnknownEvent,
                        "unknown UI event: " + name.substr(3), span.line,
                        span.column);
    }
    if (bindings.size() + node_bindings.size() >= limits.max_event_bindings) {
      return make_error(UiDocumentErrorCode::EventBindingLimitExceeded,
                        "UI document exceeds maximum event binding count",
                        span.line, span.column);
    }
    node_bindings.push_back(
        EventBinding{kind, node.id, std::get<std::string>(value), span});
  }

  std::sort(node_bindings.begin(), node_bindings.end(),
            [](const EventBinding &left, const EventBinding &right) {
              if (left.source.line != right.source.line) {
                return left.source.line < right.source.line;
              }
              if (left.source.column != right.source.column) {
                return left.source.column < right.source.column;
              }
              return left.handler < right.handler;
            });
  bindings.insert(bindings.end(),
                  std::make_move_iterator(node_bindings.begin()),
                  std::make_move_iterator(node_bindings.end()));

  if (node.tag != "repeat") {
    for (const auto &child : node.children) {
      auto error = lower_event_bindings(child, limits, bindings);
      if (error) {
        return error;
      }
    }
  }
  return {};
}

std::string unwrap_binding_expression(const std::string &value) {
  std::string expression;
  if (value.size() >= 3 && value[0] == '$' &&
      ((value[1] == '{' && value.back() == '}') ||
       (value[1] == '(' && value.back() == ')'))) {
    expression = value.substr(2, value.size() - 3);
  } else if (value.size() >= 2 && value[0] == '$') {
    expression = value.substr(1);
  } else {
    return {};
  }

  const auto first = expression.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const auto last = expression.find_last_not_of(" \t\r\n");
  return expression.substr(first, last - first + 1);
}

bool is_binding_identifier(std::string_view value) {
  if (value.empty() ||
      (std::isalpha(static_cast<unsigned char>(value.front())) == 0 &&
       value.front() != '_')) {
    return false;
  }
  return std::all_of(value.begin() + 1, value.end(), [](char character) {
    return std::isalnum(static_cast<unsigned char>(character)) != 0 ||
           character == '_';
  });
}

struct LoweredBinding {
  BindingDefinition definition;
  std::shared_ptr<const flex::MirExpressionProgram> mir_program;
  UiNodeDefinition repeat_template;
  std::string source_property;
};

UiDocumentError validate_binding_ownership(
    const std::vector<LoweredBinding> &bindings) {
  bool owns_class_list = false;
  std::unordered_set<std::string> owned_class_tokens;
  for (const auto &binding : bindings) {
    const auto target = binding.definition.target;
    const bool owns_whole_class_list =
        target == UiBindingTargetKind::Classes ||
        target == UiBindingTargetKind::Utilities;
    if (owns_whole_class_list) {
      if (owns_class_list || !owned_class_tokens.empty()) {
        return make_error(
            UiDocumentErrorCode::BindingTargetConflict,
            "UI binding target '" + binding.source_property +
                "' on element '" + binding.definition.element_id +
                "' conflicts with existing class-list ownership",
            binding.definition.source_span.line,
            binding.definition.source_span.column);
      }
      owns_class_list = true;
      continue;
    }
    if (target == UiBindingTargetKind::ClassToggle) {
      if (owns_class_list ||
          !owned_class_tokens.insert(binding.definition.target_name).second) {
        return make_error(
            UiDocumentErrorCode::BindingTargetConflict,
            "UI binding target '" + binding.source_property +
                "' on element '" + binding.definition.element_id +
                "' conflicts with existing class-list ownership",
            binding.definition.source_span.line,
            binding.definition.source_span.column);
      }
    }
  }
  return {};
}

UiDocumentError lower_bindings(const UiNodeDefinition &node,
                               const UiDocumentLimits &limits,
                               std::vector<BindingDefinition> &definitions,
                               std::vector<std::shared_ptr<const flex::MirExpressionProgram>> &programs,
                               std::vector<UiNodeDefinition> &repeat_templates) {
  std::vector<LoweredBinding> node_bindings;
  for (const auto &[name, value] : node.properties) {
    if (name.rfind("bind.", 0) != 0) {
      continue;
    }

    const auto span_it = node.property_spans.find(name);
    const SourceSpan span =
        span_it == node.property_spans.end() ? SourceSpan{} : span_it->second;
    if (definitions.size() + node_bindings.size() >= limits.max_bindings) {
      return make_error(UiDocumentErrorCode::BindingLimitExceeded,
                        "UI document exceeds maximum binding count", span.line,
                        span.column);
    }

    const auto *source = std::get_if<std::string>(&value);
    const std::string expression =
        source ? unwrap_binding_expression(*source) : std::string{};
    if (expression.empty()) {
      return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                        "UI binding requires a $input or ${expression} value",
                        span.line, span.column);
    }

    if (node.id.empty()) {
      return make_error(UiDocumentErrorCode::RequiredElementId,
                        "UI bindings require an explicit element id",
                        span.line, span.column);
    }

    const std::string target_name = name.substr(5);
    LoweredBinding lowered;
    lowered.source_property = name;
    lowered.definition.element_id = node.id;
    lowered.definition.expression = expression;
    lowered.definition.source_span = span;

    if (target_name == "text" || target_name == "value" ||
        target_name == "selected" || target_name == "classes" ||
        target_name == "utilities") {
      if (!is_binding_identifier(expression)) {
        return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                          "string UI bindings require one input identifier",
                          span.line, span.column);
      }
      if (target_name == "text") {
        lowered.definition.target = UiBindingTargetKind::Text;
      } else if (target_name == "value") {
        lowered.definition.target = UiBindingTargetKind::Value;
      } else if (target_name == "selected") {
        lowered.definition.target = UiBindingTargetKind::Selected;
      } else if (target_name == "classes") {
        lowered.definition.target = UiBindingTargetKind::Classes;
      } else {
        lowered.definition.target = UiBindingTargetKind::Utilities;
      }
      lowered.definition.source = UiBindingSourceKind::StringInput;
      lowered.definition.dependencies = {expression};
    } else if (target_name == "checked") {
      if (!is_binding_identifier(expression)) {
        return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                          "bool UI bindings require one input identifier",
                          span.line, span.column);
      }
      lowered.definition.target = UiBindingTargetKind::Checked;
      lowered.definition.source = UiBindingSourceKind::BoolInput;
      lowered.definition.dependencies = {expression};
    } else if (target_name == "visible" || target_name == "disabled") {
      lowered.definition.target = target_name == "visible"
                                      ? UiBindingTargetKind::Visible
                                      : UiBindingTargetKind::Disabled;
      lowered.definition.source = UiBindingSourceKind::BoolExpression;
      lowered.definition.dependencies =
          flex::MirExpressionProgram::collect_variables(expression);
      auto mir_program = flex::MirExpressionProgram::compile(
          expression, lowered.definition.dependencies);
      if (!mir_program) {
        return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                          "invalid MIR UI binding expression: " + expression,
                          span.line, span.column);
      }
      lowered.mir_program =
          std::shared_ptr<const flex::MirExpressionProgram>(std::move(mir_program));
      lowered.definition.uses_jit = lowered.mir_program->uses_jit();
    } else if (target_name.rfind("class_", 0) == 0 &&
               target_name.size() > 6) {
      lowered.definition.target = UiBindingTargetKind::ClassToggle;
      lowered.definition.source = UiBindingSourceKind::BoolExpression;
      lowered.definition.target_name = target_name.substr(6);
      lowered.definition.dependencies =
          flex::MirExpressionProgram::collect_variables(expression);
      auto mir_program = flex::MirExpressionProgram::compile(
          expression, lowered.definition.dependencies);
      if (!mir_program) {
        return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                          "invalid MIR UI binding expression: " + expression,
                          span.line, span.column);
      }
      lowered.mir_program =
          std::shared_ptr<const flex::MirExpressionProgram>(std::move(mir_program));
      lowered.definition.uses_jit = lowered.mir_program->uses_jit();
    } else {
      return make_error(UiDocumentErrorCode::UnknownBindingTarget,
                        "unknown UI binding target: " + target_name, span.line,
                        span.column);
    }
    node_bindings.push_back(std::move(lowered));
  }

  // Lower declarative <if cond="..."> directive into a Visible binding.
  if (node.tag == "if") {
    const auto cond_it = node.properties.find("cond");
    const auto span_it = node.property_spans.find("cond");
    const SourceSpan span =
        span_it == node.property_spans.end() ? node.source : span_it->second;
    if (cond_it == node.properties.end()) {
      return make_error(UiDocumentErrorCode::InvalidProperty,
                        "<if> requires a cond binding expression",
                        span.line, span.column);
    }
    if (node.id.empty()) {
      return make_error(UiDocumentErrorCode::RequiredElementId,
                        "<if> directive requires an explicit element id",
                        span.line, span.column);
    }
    if (definitions.size() + node_bindings.size() >= limits.max_bindings) {
      return make_error(UiDocumentErrorCode::BindingLimitExceeded,
                        "UI document exceeds maximum binding count",
                        span.line, span.column);
    }
    const auto *source = std::get_if<std::string>(&cond_it->second);
    const std::string expression =
        source ? unwrap_binding_expression(*source) : std::string{};
    if (expression.empty()) {
      return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                        "<if> cond requires a $input or ${expression} value",
                        span.line, span.column);
    }
    LoweredBinding lowered;
    lowered.source_property = "cond";
    lowered.definition.element_id = node.id;
    lowered.definition.target = UiBindingTargetKind::Visible;
    lowered.definition.source = UiBindingSourceKind::BoolExpression;
    lowered.definition.expression = expression;
    lowered.definition.source_span = span;
    lowered.definition.dependencies =
        flex::MirExpressionProgram::collect_variables(expression);
    auto mir_program = flex::MirExpressionProgram::compile(
        expression, lowered.definition.dependencies);
    if (!mir_program) {
      return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                        "invalid MIR <if> cond expression: " + expression,
                        span.line, span.column);
    }
    lowered.mir_program =
        std::shared_ptr<const flex::MirExpressionProgram>(std::move(mir_program));
    lowered.definition.uses_jit = lowered.mir_program->uses_jit();
    node_bindings.push_back(std::move(lowered));
  }

  // Lower declarative <repeat items="$list" key="..." as="..."> directive.
  if (node.tag == "repeat") {
    const auto items_it = node.properties.find("items");
    const auto span_it = node.property_spans.find("items");
    const SourceSpan span =
        span_it == node.property_spans.end() ? node.source : span_it->second;
    if (items_it == node.properties.end()) {
      return make_error(UiDocumentErrorCode::InvalidProperty,
                        "<repeat> requires an items=\"$list\" property",
                        span.line, span.column);
    }
    if (node.id.empty()) {
      return make_error(UiDocumentErrorCode::RequiredElementId,
                        "<repeat> directive requires an explicit element id",
                        span.line, span.column);
    }
    if (node.children.size() != 1) {
      return make_error(UiDocumentErrorCode::InvalidNode,
                        "<repeat> requires exactly one template child element",
                        node.source.line, node.source.column);
    }
    if (definitions.size() + node_bindings.size() >= limits.max_bindings) {
      return make_error(UiDocumentErrorCode::BindingLimitExceeded,
                        "UI document exceeds maximum binding count",
                        span.line, span.column);
    }
    const auto *source = std::get_if<std::string>(&items_it->second);
    const std::string expression =
        source ? unwrap_binding_expression(*source) : std::string{};
    if (!is_binding_identifier(expression)) {
      return make_error(UiDocumentErrorCode::InvalidBindingExpression,
                        "<repeat> items requires one $list input identifier",
                        span.line, span.column);
    }
    std::string key_field;
    if (const auto key_it = node.properties.find("key"); key_it != node.properties.end()) {
      if (const auto *k = std::get_if<std::string>(&key_it->second)) {
        key_field = *k;
      }
    }
    std::string alias = "item";
    if (const auto as_it = node.properties.find("as"); as_it != node.properties.end()) {
      if (const auto *a = std::get_if<std::string>(&as_it->second); a && !a->empty()) {
        if (!is_binding_identifier(*a)) {
          return make_error(UiDocumentErrorCode::InvalidProperty,
                            "<repeat> as must be a valid identifier",
                            node.source.line, node.source.column);
        }
        alias = *a;
      }
    }
    bool repeat_virtual = false;
    float repeat_item_height = 0.0f;
    float repeat_gap = 0.0f;
    std::size_t repeat_overscan = 3;
    if (const auto virt_it = node.properties.find("virtual"); virt_it != node.properties.end()) {
      if (const auto *b = std::get_if<bool>(&virt_it->second)) {
        repeat_virtual = *b;
      } else if (const auto *s = std::get_if<std::string>(&virt_it->second);
                 s && (*s == "true" || *s == "false")) {
        repeat_virtual = (*s == "true");
      } else {
        return make_error(UiDocumentErrorCode::InvalidProperty,
                          "<repeat> virtual must be a boolean",
                          node.source.line, node.source.column);
      }
    }
    if (const auto ih_it = node.properties.find("item-height"); ih_it != node.properties.end()) {
      if (const auto *f = std::get_if<float>(&ih_it->second); f && std::isfinite(*f) && *f > 0.0f) {
        repeat_item_height = *f;
      } else {
        return make_error(UiDocumentErrorCode::InvalidProperty,
                          "<repeat> item-height must be a positive finite number",
                          node.source.line, node.source.column);
      }
    }
    if (const auto gap_it = node.properties.find("gap"); gap_it != node.properties.end()) {
      if (const auto *f = std::get_if<float>(&gap_it->second); f && std::isfinite(*f) && *f >= 0.0f) {
        repeat_gap = *f;
      } else {
        return make_error(UiDocumentErrorCode::InvalidProperty,
                          "<repeat> gap must be a non-negative finite number",
                          node.source.line, node.source.column);
      }
    }
    if (const auto os_it = node.properties.find("overscan"); os_it != node.properties.end()) {
      if (const auto *f = std::get_if<float>(&os_it->second);
          f && std::isfinite(*f) && *f >= 0.0f && *f <= 64.0f && std::floor(*f) == *f) {
        repeat_overscan = static_cast<std::size_t>(*f);
      } else {
        return make_error(UiDocumentErrorCode::InvalidProperty,
                          "<repeat> overscan must be an integer in [0, 64]",
                          node.source.line, node.source.column);
      }
    }
    if (repeat_virtual && repeat_item_height <= 0.0f) {
      return make_error(UiDocumentErrorCode::InvalidProperty,
                        "<repeat virtual=\"true\"> requires a positive item-height",
                        node.source.line, node.source.column);
    }
    LoweredBinding lowered;
    lowered.source_property = "items";
    lowered.definition.element_id = node.id;
    lowered.definition.target = UiBindingTargetKind::Repeat;
    lowered.definition.source = UiBindingSourceKind::ListInput;
    lowered.definition.expression = expression;
    lowered.definition.dependencies = {expression};
    lowered.definition.source_span = span;
    lowered.definition.repeat_key_field = std::move(key_field);
    lowered.definition.repeat_item_alias = std::move(alias);
    lowered.definition.repeat_virtual = repeat_virtual;
    lowered.definition.repeat_item_height = repeat_item_height;
    lowered.definition.repeat_gap = repeat_gap;
    lowered.definition.repeat_overscan = repeat_overscan;
    lowered.repeat_template = node.children.front();
    node_bindings.push_back(std::move(lowered));
  }

  std::sort(node_bindings.begin(), node_bindings.end(),
            [](const LoweredBinding &left, const LoweredBinding &right) {
              if (left.definition.source_span.line !=
                  right.definition.source_span.line) {
                return left.definition.source_span.line <
                       right.definition.source_span.line;
              }
              return left.definition.source_span.column <
                     right.definition.source_span.column;
            });
  auto ownership_error = validate_binding_ownership(node_bindings);
  if (ownership_error) {
    return ownership_error;
  }
  for (auto &binding : node_bindings) {
    definitions.push_back(std::move(binding.definition));
    programs.push_back(std::move(binding.mir_program));
    repeat_templates.push_back(std::move(binding.repeat_template));
  }

  if (node.tag != "repeat") {
    for (const auto &child : node.children) {
      auto error = lower_bindings(child, limits, definitions, programs, repeat_templates);
      if (error) {
        return error;
      }
    }
  }
  return {};
}

std::vector<std::string> split_tokens(const std::string &value) {
  std::istringstream input(value);
  std::vector<std::string> tokens;
  std::string token;
  while (input >> token) {
    tokens.push_back(std::move(token));
  }
  return tokens;
}

std::string value_to_string(const UiDocumentValue &value) {
  if (const auto *text = std::get_if<std::string>(&value)) {
    return *text;
  }
  if (const auto *boolean = std::get_if<bool>(&value)) {
    return *boolean ? "true" : "false";
  }
  std::ostringstream output;
  output << std::setprecision(std::numeric_limits<float>::max_digits10) << std::get<float>(value);
  return output.str();
}

// Slots belong to one component instance, not the Box-global ID namespace.
// Check the entire tree before any factory invocation or Box modification.
UiDocumentError validate_slots(const UiNodeDefinition &root,
                               const UiMountOptions &options) {
  std::unordered_set<std::string> names;
  std::vector<const UiNodeDefinition *> pending{&root};
  while (!pending.empty()) {
    const auto *node = pending.back();
    pending.pop_back();
    const auto it = node->properties.find("slot");
    if (it != node->properties.end()) {
      const auto *slot = std::get_if<std::string>(&it->second);
      if (!slot || slot->empty() || !names.emplace(*slot).second) {
        const auto location = node->property_spans.find("slot");
        const auto span = location == node->property_spans.end()
                              ? node->source : location->second;
        return make_error(UiDocumentErrorCode::DuplicateSlot,
                          "UI slot must be a unique non-empty string",
                          span.line, span.column);
      }
    }
    for (const auto &child : node->children) pending.push_back(&child);
  }
  if (options.required_slots.size() > UiDocumentLimits{}.max_nodes) {
    return make_error(UiDocumentErrorCode::NodeLimitExceeded,
                      "component requires more slots than the node budget");
  }
  for (const auto &required : options.required_slots) {
    if (required.empty() || names.count(required) == 0) {
      return make_error(UiDocumentErrorCode::MissingSlot,
                        "UI component requires missing slot: " + required);
    }
  }
  return {};
}

std::string scoped_id(std::string_view local, const UiMountOptions &options) {
  if (options.id_policy == UiIdPolicy::Scoped) {
    return options.id_scope + "::" + std::string(local);
  }
  return std::string(local);
}

UiDocumentError validate_target(Box &box, const UiDocumentDefinition &definition,
                                const UiMountOptions &options,
                                bool compiled_with_registry) {
  if (options.mode == UiMountMode::Root && box.root()) {
    return make_error(UiDocumentErrorCode::BoxAlreadyHasRoot,
                      "UI document requires a Box without an installed root");
  }

  std::vector<const UiNodeDefinition *> pending{&definition.root};
  while (!pending.empty()) {
    const UiNodeDefinition *node = pending.back();
    pending.pop_back();
    if (!node->id.empty() && options.id_policy != UiIdPolicy::LocalOnly &&
        box.get_by_id(scoped_id(node->id, options))) {
      return make_error(UiDocumentErrorCode::ElementIdConflict,
                        "Box already contains element id: " +
                            scoped_id(node->id, options));
    }
    if (node->properties.count("native-paint") || node->native_paint) {
      if (!compiled_with_registry || !node->native_paint) {
        return make_error(UiDocumentErrorCode::InvalidNativePaint,
                          "native-paint requires a compiled program and WidgetRegistry");
      }
      // Admission is independent of the currently sampled amount. A hover
      // rule or identity baseline may later become a nonidentity draw.
      const auto caps = box.renderer_capabilities();
      if (native_paint_has_image_tint(*node->native_paint) &&
          (!caps.raster_images || !caps.image_tint || caps.retained_mode)) {
        return make_error(UiDocumentErrorCode::UnsupportedNativePaintTarget,
                          "renderer does not admit immediate raster image tint");
      }
      if (native_paint_has_group(*node->native_paint) &&
          (!caps.isolated_layers || caps.retained_mode)) {
        return make_error(UiDocumentErrorCode::UnsupportedNativePaintTarget,
                          "renderer does not admit isolated subtree effects");
      }
      if (native_paint_has_gaussian5(*node->native_paint) && !caps.gaussian_layers) {
        return make_error(UiDocumentErrorCode::UnsupportedNativePaintTarget,
                          "renderer does not admit isolated Gaussian5");
      }
      if (native_paint_has_blur(*node->native_paint) && !caps.variable_gaussian_layers) {
        return make_error(UiDocumentErrorCode::UnsupportedNativePaintTarget,
                          "renderer does not admit variable group blur");
      }
    }
    for (const auto &[name, value] : node->properties) {
      if (name != "utility" && name != "utilities") {
        continue;
      }
      if (!box.utility_jit_enabled()) {
        return make_error(UiDocumentErrorCode::UtilityJitDisabled,
                          "explicit UI utilities require an enabled utility JIT");
      }
      for (const auto &token : split_tokens(std::get<std::string>(value))) {
        if (!box.is_known_utility(token)) {
          return make_error(UiDocumentErrorCode::UnknownUtility,
                            "unknown explicit utility token: " + token);
        }
      }
    }
    for (const auto &child : node->children) pending.push_back(&child);
  }
  return {};
}

struct DetachedTree {
  Element *root = nullptr;
  std::vector<std::unique_ptr<Element>> elements;
  std::unordered_map<std::string, Element *> elements_by_id;
  std::unordered_map<std::string, Element *> slots_by_name;
  struct DetachedWidget {
    Element *host = nullptr;
    std::unique_ptr<Widget> widget;
  };
  std::vector<DetachedWidget> widgets;
  std::vector<std::pair<Element*, std::shared_ptr<const tailwind::NativeProgram>>> native_paint;
};

void apply_native_presentation(Element &element,
                               const UiNodePresentation &p) {
  auto &style = element.style_;
  if (p.has_bounds) {
    style.width_size.kind = CssSizeKind::Length;
    style.width_size.value = p.width;
    style.width_size.expression.clear();
    style.height_size.kind = CssSizeKind::Length;
    style.height_size.value = p.height;
    style.height_size.expression.clear();
    style.width = p.width;
    style.height = p.height;
    style.width_is_percent = false;
    style.height_is_percent = false;
    element.set_layout_size(p.width, p.height);
  }
  if (p.absolute) {
    style.position = Position::Absolute;
    style.left = p.x;
    style.top = p.y;
    style.right = NAN;
    style.bottom = NAN;
    element.set_position_mode(flex::PositionMode::Absolute);
    element.set_position_offsets(p.y, NAN, NAN, p.x);
    element.set_position(p.x, p.y);
  } else if (p.relative) {
    style.position = Position::Relative;
  }
  if (p.clipped) element.set_clip(true);
  if (p.background_color) style.background_color = *p.background_color;
  if (p.border_color) {
    style.border_color = *p.border_color;
    style.has_border_side_colors = true;
    for (auto &color : style.border_colors) color = *p.border_color;
  }
  if (p.border_width) {
    for (auto &width : style.border_width) width = *p.border_width;
  }
  if (p.border_style) {
    for (auto &border : style.border_style) border = *p.border_style;
  }
  if (p.border_radius) {
    for (auto &radius : style.border_radius) radius = *p.border_radius;
  }
  if (p.opacity) style.opacity = *p.opacity;
  if (p.font_size) style.font_size = *p.font_size;
  if (p.font_family) style.font_family = *p.font_family;
  if (p.text_color) style.text_color = *p.text_color;
  if (p.text_align) {
    style.text_align = *p.text_align;
    style.has_text_align = true;
  }
  if (p.z_index) element.set_z_index(*p.z_index);
}

void apply_properties(Element &element, const UiNodeDefinition &definition,
                      bool include_event_attributes) {
  const auto find_property = [&](const char *first,
                                 const char *second = nullptr) -> const UiDocumentValue * {
    auto it = definition.properties.find(first);
    if (it != definition.properties.end()) {
      return &it->second;
    }
    if (second) {
      it = definition.properties.find(second);
      if (it != definition.properties.end()) {
        return &it->second;
      }
    }
    return nullptr;
  };

  if (const auto *classes = find_property("class", "classes")) {
    element.set_classes(std::get<std::string>(*classes));
  }
  if (const auto *utilities = find_property("utility", "utilities")) {
    element.set_utilities(std::get<std::string>(*utilities));
  }
  if (const auto *text = find_property("text", "content")) {
    element.set_text(std::get<std::string>(*text));
  }
  if (const auto *slot = find_property("slot")) {
    element.set_attribute("data-slot", std::get<std::string>(*slot));
  }
  if (const auto *width = find_property("layout_width")) {
    const auto *height = find_property("layout_height");
    // Both fields were validated during whole-tree preflight. Stage layout
    // before ownership publication, including the prepared native Plot host.
    element.set_layout_size(std::get<float>(*width), std::get<float>(*height));
  }
  if (const auto *focusable = find_property("focusable")) {
    element.focusable = std::get<bool>(*focusable);
  }
  if (const auto *tab_index = find_property("tab_index")) {
    element.tab_index = static_cast<int>(std::get<float>(*tab_index));
    element.set_attribute("tabindex", std::to_string(element.tab_index));
    if (!find_property("focusable")) {
      element.focusable = true;
    }
  }

  for (const auto &[name, value] : definition.properties) {
    if (name == "native-paint" || name == "class" || name == "classes" || name == "utility" || name == "utilities" ||
        name == "text" || name == "content" || name == "slot" ||
        name == "layout_width" || name == "layout_height" ||
        name == "focusable" || name == "tab_index") {
      continue;
    }
    if (name.rfind("var.", 0) == 0) {
      element.set_custom_property("--" + name.substr(4), value_to_string(value));
    } else if (name.rfind("attr.", 0) == 0) {
      element.set_attribute(name.substr(5), value_to_string(value));
    } else if (include_event_attributes && name.rfind("on.", 0) == 0) {
      element.set_attribute("data-flexui-on-" + name.substr(3), std::get<std::string>(value));
    } else if (name.rfind("on.", 0) == 0) {
      continue;
    } else if (name.rfind("bind.", 0) == 0) {
      continue;
    } else if (const auto *boolean = std::get_if<bool>(&value)) {
      if (*boolean) {
        element.set_attribute(name);
      }
    } else {
      element.set_attribute(name, value_to_string(value));
    }
  }
  if (definition.presentation) {
    apply_native_presentation(element, *definition.presentation);
  }
}

Element *build_node(const UiNodeDefinition &definition, DetachedTree &tree,
                    bool include_event_attributes,
                    const WidgetRegistry *registry,
                    UiDocumentError &build_error) {
  std::unique_ptr<Widget> widget;
  if (registry) {
    auto created = registry->create(definition);
    if (!created) {
      build_error = make_error(
          created.error.code == WidgetRegistryErrorCode::UnknownTag
              ? UiDocumentErrorCode::UnknownElementTag
              : UiDocumentErrorCode::WidgetFactoryFailed,
          created.error.message);
      return nullptr;
    }
    widget = std::move(created.widget);
  }

  if (definition.native_paint && native_paint_has_image_tint(*definition.native_paint)) {
    auto* image = dynamic_cast<ImageWidget*>(widget.get());
    if (!image || !image->has_raster_source()) {
      build_error = make_error(UiDocumentErrorCode::UnsupportedNativePaintTarget,
                              "native-paint requires a raster ImageWidget source",
                              definition.source.line, definition.source.column);
      return nullptr;
    }
  }
  auto element = std::make_unique<Element>();
  element->set_tag(definition.tag);
  if (!definition.id.empty()) {
    element->set_element_id(definition.id);
  }
  if (widget) {
    element->widget = widget.get();
    element->focusable = definition.tag != "label";
  }
  apply_properties(*element, definition, include_event_attributes);

  Element *raw = element.get();
  if (definition.native_paint) {
    tree.native_paint.emplace_back(raw, definition.native_paint);
  }
  if (!definition.id.empty()) {
    tree.elements_by_id.emplace(definition.id, raw);
  }
  tree.elements.push_back(std::move(element));
  if (const auto found = definition.properties.find("slot");
      found != definition.properties.end()) {
    tree.slots_by_name.emplace(std::get<std::string>(found->second), raw);
  }
  if (widget) {
    tree.widgets.push_back({raw, std::move(widget)});
  }

  const UiNodeDescriptor *descriptor =
      registry ? registry->descriptor(definition.tag) : nullptr;
  const bool skip_static_children =
      (descriptor && (descriptor->consumes_children_as_model ||
                      descriptor->is_template_container)) ||
      definition.tag == "repeat";
  std::vector<Element *> built_children;
  if (!skip_static_children) {
    built_children.reserve(definition.children.size());
    for (const auto &child_definition : definition.children) {
      Element *child = build_node(child_definition, tree,
                                  include_event_attributes, registry,
                                  build_error);
      if (build_error) {
        return nullptr;
      }
      if (!raw->append(child)) {
        throw std::logic_error("failed to attach detached UI element");
      }
      built_children.push_back(child);
    }
  }
  if (auto *tabs = dynamic_cast<TabsWidget *>(raw->widget);
      tabs && !definition.children.empty()) {
    const auto read_string = [](const UiNodeDefinition &node, const char *key,
                                std::string fallback = {}) -> std::string {
      const auto it = node.properties.find(key);
      if (it == node.properties.end()) return fallback;
      const auto *s = std::get_if<std::string>(&it->second);
      return s ? *s : fallback;
    };
    const auto read_bool = [](const UiNodeDefinition &node, const char *key) -> bool {
      const auto it = node.properties.find(key);
      if (it == node.properties.end()) return false;
      const auto *b = std::get_if<bool>(&it->second);
      return b ? *b : false;
    };
    int child_active_index = -1;
    for (std::size_t i = 0; i < definition.children.size() && i < built_children.size(); ++i) {
      const auto &child_def = definition.children[i];
      std::string label = read_string(child_def, "title");
      if (label.empty()) label = read_string(child_def, "label");
      if (label.empty()) label = read_string(child_def, "text");
      if (label.empty()) label = "Tab " + std::to_string(i + 1);
      std::string tab_id = !child_def.id.empty()
                               ? child_def.id
                               : read_string(child_def, "value", "tab-" + std::to_string(i));
      const bool disabled = read_bool(child_def, "disabled");
      tabs->add_tab(label, tab_id, built_children[i], disabled);
      if (read_bool(child_def, "active")) {
        child_active_index = static_cast<int>(i);
      }
    }
    const std::string active_id = read_string(definition, "active_id");
    if (!active_id.empty()) {
      tabs->set_active_id(active_id);
    } else if (const auto it = definition.properties.find("active_index");
               it != definition.properties.end()) {
      if (const auto *idx = std::get_if<float>(&it->second)) {
        tabs->set_active_index(static_cast<int>(*idx));
      }
    } else if (child_active_index >= 0) {
      tabs->set_active_index(child_active_index);
    }
  }
  return raw;
}

struct ParsedUiSource {
  std::shared_ptr<const UiDocumentDefinition> definition;
  std::vector<UiResourceDefinition> resources;
  UiDocumentError error;

  explicit operator bool() const {
    return definition != nullptr && !static_cast<bool>(error);
  }
};

enum class ResourceLowering { Omit, Include };

ParsedUiSource parse_ui_source(std::string_view source,
                               std::string_view document_name,
                               const UiDocumentLimits &limits,
                               ResourceLowering resource_lowering) {
  ParsedUiSource result;
  if (source.size() > limits.max_source_bytes) {
    result.error = make_error(UiDocumentErrorCode::SourceTooLarge,
                              "UI document source exceeds configured limit");
    return result;
  }
  if (source.find('\0') != std::string_view::npos) {
    result.error = make_error(UiDocumentErrorCode::ParseError,
                              "UI document source must not contain embedded NUL bytes");
    return result;
  }
  if (document_name.size() > limits.max_string_bytes) {
    result.error = make_error(UiDocumentErrorCode::StringLimitExceeded,
                              "requested UI document name exceeds the string limit");
    return result;
  }

  const std::string owned_source(source);
  auto program = flex::parser::parse(owned_source.c_str());
  if (!program) {
    result.error = make_error(UiDocumentErrorCode::ParseError, flex::parser::get_error(),
                              flex::parser::get_error_line(), flex::parser::get_error_column());
    return result;
  }

  std::unordered_set<std::string> document_names;
  for (const auto &document : program->ui_documents) {
    if (!document || document->name.empty()) {
      result.error = make_error(UiDocumentErrorCode::DuplicateDocumentName,
                                "UI document names must be non-empty and unique");
      return result;
    }
    if (document->name.size() > limits.max_string_bytes) {
      result.error = make_error(UiDocumentErrorCode::StringLimitExceeded,
                                "UI document name exceeds the string limit");
      return result;
    }
    if (!document_names.insert(document->name).second) {
      result.error = make_error(UiDocumentErrorCode::DuplicateDocumentName,
                                "UI document names must be non-empty and unique");
      return result;
    }
  }
  if (program->ui_documents.empty()) {
    result.error =
        make_error(UiDocumentErrorCode::MissingDocument, "source does not contain a ui document");
    return result;
  }

  const AstUiDocument *selected = nullptr;
  if (!document_name.empty()) {
    for (const auto &document : program->ui_documents) {
      if (document->name == document_name) {
        selected = document.get();
        break;
      }
    }
    if (!selected) {
      result.error = make_error(UiDocumentErrorCode::MissingDocument,
                                "UI document not found: " + std::string(document_name));
      return result;
    }
  } else if (program->ui_documents.size() == 1) {
    selected = program->ui_documents.front().get();
  } else {
    result.error = make_error(UiDocumentErrorCode::AmbiguousDocument,
                              "multiple UI documents require an explicit document name");
    return result;
  }

  if (selected->children.size() != 1) {
    result.error = make_error(UiDocumentErrorCode::InvalidRootCount,
                              "UI document must contain exactly one root");
    return result;
  }

  std::size_t node_count = 0;
  std::unordered_set<std::string> ids;
  result.error = validate_node(*selected->children.front(), limits, 1, node_count, ids);
  if (result.error) {
    return result;
  }

  if (resource_lowering == ResourceLowering::Include && program->assets) {
    if (program->assets->assets.size() > limits.max_resources) {
      result.error = make_error(
          UiDocumentErrorCode::ResourceLimitExceeded,
          "UI document exceeds maximum declared resource count");
      return result;
    }
    result.resources.reserve(program->assets->assets.size());
    for (const auto &asset : program->assets->assets) {
      result.resources.push_back(
          UiResourceDefinition{asset.type, asset.id, asset.path, asset.options});
    }
  }

  auto definition = std::make_shared<UiDocumentDefinition>();
  definition->name = selected->name;
  definition->root = copy_node(*selected->children.front());
  result.definition = std::move(definition);
  return result;
}

} // namespace

UiDocumentParseResult parse_ui_document(std::string_view source,
                                        std::string_view document_name,
                                        const UiDocumentLimits &limits) {
  auto parsed = parse_ui_source(source, document_name, limits,
                                ResourceLowering::Omit);
  return UiDocumentParseResult{std::move(parsed.definition),
                               std::move(parsed.error)};
}

struct CompiledUiProgram::Impl {
  std::shared_ptr<const UiDocumentDefinition> definition;
  std::vector<EventBinding> event_bindings;
  std::unordered_map<flex::Symbol, std::vector<std::size_t>, flex::SymbolHash>
      event_binding_index;
  std::vector<BindingDefinition> bindings;
  std::vector<std::shared_ptr<const flex::MirExpressionProgram>> binding_programs;
  std::vector<UiNodeDefinition> repeat_templates;
  std::vector<UiResourceDefinition> resources;
};

CompiledUiProgram::CompiledUiProgram(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

CompiledUiProgram::~CompiledUiProgram() = default;

const std::string &CompiledUiProgram::name() const noexcept {
  return impl_->definition->name;
}

const UiDocumentDefinition &CompiledUiProgram::definition() const noexcept {
  return *impl_->definition;
}

const std::vector<EventBinding> &
CompiledUiProgram::event_bindings() const noexcept {
  return impl_->event_bindings;
}

const EventBinding *CompiledUiProgram::find_event_binding(
    std::string_view element_id, UiEventKind event) const noexcept {
  const auto found = impl_->event_binding_index.find(flex::Symbol(element_id));
  if (found == impl_->event_binding_index.end()) {
    return nullptr;
  }
  for (const auto index : found->second) {
    const auto &binding = impl_->event_bindings[index];
    if (binding.event == event &&
        std::string_view(binding.element_id) == element_id) {
      return &binding;
    }
  }
  return nullptr;
}

const std::vector<BindingDefinition> &
CompiledUiProgram::bindings() const noexcept {
  return impl_->bindings;
}

const std::vector<UiResourceDefinition> &
CompiledUiProgram::resources() const noexcept {
  return impl_->resources;
}

UiDocumentCompileResult compile_ui_document(std::string_view source,
                                            std::string_view document_name,
                                            const UiDocumentLimits &limits) {
  auto parsed = parse_ui_source(source, document_name, limits,
                                ResourceLowering::Include);
  if (!parsed) {
    UiDocumentCompileResult result;
    result.error = std::move(parsed.error);
    return result;
  }

  return compile_ui_definition(*parsed.definition, std::move(parsed.resources),
                               limits);
}

UiDocumentCompileResult compile_ui_definition(
    UiDocumentDefinition definition,
    std::vector<UiResourceDefinition> resources,
    const UiDocumentLimits &limits) {
  UiDocumentCompileResult result;
  if (definition.name.empty()) {
    result.error = make_error(UiDocumentErrorCode::InvalidNode,
                              "UI document definition requires a name");
    return result;
  }
  if (definition.name.size() > limits.max_string_bytes) {
    result.error = make_error(UiDocumentErrorCode::StringLimitExceeded,
                              "UI document name exceeds the string limit");
    return result;
  }
  std::size_t node_count = 0;
  std::unordered_set<std::string> ids;
  result.error = validate_definition_node(definition.root, limits, 1,
                                          node_count, ids);
  if (result.error) {
    return result;
  }
  if (resources.size() > limits.max_resources) {
    result.error = make_error(
        UiDocumentErrorCode::ResourceLimitExceeded,
        "UI document exceeds maximum declared resource count");
    return result;
  }

  std::size_t native_bytes = 0;
  result.error = lower_native_paint(definition.root, limits, native_bytes);
  if (result.error) return result;

  auto impl = std::make_unique<CompiledUiProgram::Impl>();
  impl->definition =
      std::make_shared<const UiDocumentDefinition>(std::move(definition));
  impl->resources = std::move(resources);
  result.error = lower_event_bindings(impl->definition->root, limits,
                                      impl->event_bindings);
  if (result.error) {
    return result;
  }
  impl->event_binding_index.reserve(impl->event_bindings.size());
  for (std::size_t index = 0; index < impl->event_bindings.size(); ++index) {
    const auto &binding = impl->event_bindings[index];
    impl->event_binding_index[flex::Symbol(binding.element_id)].push_back(index);
  }
  result.error = lower_bindings(impl->definition->root, limits,
                                impl->bindings, impl->binding_programs,
                                impl->repeat_templates);
  if (result.error) {
    return result;
  }

  result.program = std::shared_ptr<const CompiledUiProgram>(
      new CompiledUiProgram(std::move(impl)));
  return result;
}

// Remap whole variable identifiers in previously compiled binding expressions
// without touching literal strings, escaped bytes or function call names.
// The size cap applies during construction, before any Box is touched.
static std::optional<std::string> remap_scoped_binding_expression(
    std::string_view source,
    const std::unordered_map<std::string, std::string> &aliases,
    std::size_t limit) {
  std::string result;
  result.reserve(source.size());
  const auto append = [&](std::string_view span) {
    if (result.size() > limit || span.size() > limit - result.size())
      return false;
    result.append(span.data(), span.size());
    return true;
  };
  char quote = '\0';
  for (std::size_t i = 0; i < source.size();) {
    const char ch = source[i];
    if (quote != '\0') {
      if (!append(source.substr(i++, 1))) return std::nullopt;
      if (ch == '\\' && i < source.size()) {
        if (!append(source.substr(i++, 1))) return std::nullopt;
      } else if (ch == quote) {
        quote = '\0';
      }
      continue;
    }
    if (ch == '\'' || ch == '"') {
      quote = ch;
      if (!append(source.substr(i++, 1))) return std::nullopt;
      continue;
    }
    const bool identifier =
        (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
    if (!identifier) {
      if (!append(source.substr(i++, 1))) return std::nullopt;
      continue;
    }
    const std::size_t start = i++;
    while (i < source.size()) {
      const char c = source[i];
      if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '_')) break;
      ++i;
    }
    const auto name = source.substr(start, i - start);
    std::size_t end = i;
    while (end < source.size() &&
           (source[end] == ' ' || source[end] == '\t')) ++end;
    const bool call = end < source.size() && source[end] == '(';
    const auto mapped = call ? aliases.end()
                             : aliases.find(std::string(name));
    if (!append(mapped == aliases.end() ? name
                                        : std::string_view(mapped->second)))
      return std::nullopt;
  }
  return result;
}

UiDocumentCompileResult compile_scoped_ui_components(
    const CompiledUiProgram &application,
    const std::vector<UiScopedComponent> &components,
    const WidgetRegistry &registry, const UiDocumentLimits &limits) {
  UiDocumentCompileResult result;
  if (components.size() > limits.max_nodes) {
    result.error = make_error(UiDocumentErrorCode::NodeLimitExceeded,
                              "too many scoped XML component instances");
    return result;
  }
  // Build a detached compiler input. No Box or live Widget/Controller is
  // touched until ALL component programs are accepted and recompiled into
  // ONE authoritative immutable program.
  UiDocumentDefinition merged = application.definition();
  // A composition of individually bounded XML templates is NOT itself
  // bounded until we charge the total node cost. Reject oversized repeated
  // component graphs BEFORE copying or adding any child subtrees.
  const auto count_nodes = [&limits](const UiNodeDefinition &root) {
    std::size_t total = 0;
    std::vector<const UiNodeDefinition *> pending{&root};
    while (!pending.empty()) {
      const UiNodeDefinition *node = pending.back();
      pending.pop_back();
      if (++total > limits.max_nodes) return total;
      for (const auto &child : node->children) pending.push_back(&child);
    }
    return total;
  };
  std::size_t used_nodes = count_nodes(merged.root);
  if (used_nodes > limits.max_nodes) {
    result.error = make_error(UiDocumentErrorCode::NodeLimitExceeded,
                              "base application exceeds XML node budget");
    return result;
  }
  std::unordered_set<std::string> base_hosts;
  {
    std::vector<const UiNodeDefinition *> pending{&merged.root};
    while (!pending.empty()) {
      const UiNodeDefinition *node = pending.back();
      pending.pop_back();
      if (!node->id.empty()) base_hosts.insert(node->id);
      for (const auto &child : node->children) pending.push_back(&child);
    }
  }
  std::unordered_set<std::string> scopes;
  // Exactly one candidate-local provenance ledger, staged with the combined
  // compiler definition and returned only after every scope is accepted.
  std::vector<UiScopedComponentOwnership> scoped_ownership;
  scoped_ownership.reserve(components.size());
  for (const auto &instance : components) {
    const auto valid_scope = [&] {
      if (instance.scope.empty() ||
          instance.scope.size() > limits.max_string_bytes / 2 ||
          !((instance.scope.front() >= 'A' && instance.scope.front() <= 'Z') ||
            (instance.scope.front() >= 'a' && instance.scope.front() <= 'z') ||
            instance.scope.front() == '_')) {
        return false;
      }
      return std::all_of(instance.scope.begin() + 1, instance.scope.end(),
                         [](char ch) {
                           return (ch >= 'A' && ch <= 'Z') ||
                                  (ch >= 'a' && ch <= 'z') ||
                                  (ch >= '0' && ch <= '9') ||
                                  ch == '_' || ch == '-';
                         });
    };
    if (!valid_scope() || !scopes.emplace(instance.scope).second ||
        !instance.program) {
      result.error = make_error(
          UiDocumentErrorCode::InvalidComponentScope,
          "component requires a unique ASCII scope and a compiled program");
      return result;
    }
    if (base_hosts.count(instance.host_id) == 0) {
      result.error = make_error(
          UiDocumentErrorCode::MissingComponentHost,
          "scoped XML component host must exist in the base application: " +
              instance.host_id);
      return result;
    }
    if (!instance.program->resources().empty()) {
      result.error = make_error(
          UiDocumentErrorCode::UnsupportedComponentResources,
          "component-specific resources require an explicit scoped resource "
          "ownership contract");
      return result;
    }
    // Count the exact candidate after replacing compile-only outlets,
    // before copying any caller content. All quotas remain fail-closed.
    const auto template_nodes = count_nodes(instance.program->definition().root);
    if (template_nodes > limits.max_nodes - used_nodes) {
      result.error = make_error(
          UiDocumentErrorCode::NodeLimitExceeded,
          "combined scoped XML components exceed application node budget");
      return result;
    }
    std::unordered_map<std::string, const CompiledUiProgram *> named_fills;
    const auto valid_slot_name = [&limits](const std::string &name) {
      if (name.empty() || name.size() > limits.max_string_bytes) return false;
      const auto initial = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
      };
      if (!initial(name.front())) return false;
      return std::all_of(name.begin() + 1, name.end(), [&](char c) {
        return initial(c) || (c >= '0' && c <= '9') || c == '-';
      });
    };
    std::unordered_set<std::string> declared_outlets;
    std::vector<const UiNodeDefinition *> template_nodes_to_visit{
        &instance.program->definition().root};
    while (!template_nodes_to_visit.empty()) {
      const auto *node = template_nodes_to_visit.back();
      template_nodes_to_visit.pop_back();
      if (node->tag == "slot") {
        const auto at = node->properties.find("name");
        const auto *name = at == node->properties.end()
                               ? nullptr : std::get_if<std::string>(&at->second);
        if (node == &instance.program->definition().root ||
            !node->id.empty() || !node->children.empty() ||
            !node->native_widget_key.empty() || node->properties.size() != 1 ||
            !name || !valid_slot_name(*name)) {
          result.error = make_error(UiDocumentErrorCode::InvalidNode,
                                    "component slot outlet needs only a valid name",
                                    node->source.line, node->source.column);
          return result;
        }
        if (!declared_outlets.emplace(*name).second) {
          result.error = make_error(UiDocumentErrorCode::DuplicateSlot,
                                    "duplicate component slot outlet: " + *name,
                                    node->source.line, node->source.column);
          return result;
        }
      }
      for (const auto &child : node->children)
        template_nodes_to_visit.push_back(&child);
    }
    // Each declared outlet removes one compile-only node; its one caller
    // root takes its place, keeping exact expanded node-budget accounting.
    std::size_t staged_nodes = template_nodes - declared_outlets.size();
    if (instance.slot_fills.size() > limits.max_nodes) {
      result.error = make_error(UiDocumentErrorCode::NodeLimitExceeded,
                                "too many scoped slot fills");
      return result;
    }
    for (const auto &fill : instance.slot_fills) {
      if (!valid_slot_name(fill.name) || !fill.program ||
          !named_fills.emplace(fill.name, fill.program.get()).second) {
        result.error = make_error(UiDocumentErrorCode::DuplicateSlot,
                                  "slot fills need unique valid names and one compiled root");
        return result;
      }
      if (!fill.program->resources().empty()) {
        result.error = make_error(UiDocumentErrorCode::UnsupportedComponentResources,
                                  "caller slot resources require an explicit resource owner");
        return result;
      }
      const auto nodes = count_nodes(fill.program->definition().root);
      if (nodes > limits.max_nodes - used_nodes - staged_nodes) {
        result.error = make_error(UiDocumentErrorCode::NodeLimitExceeded,
                                  "scoped slot fills exceed combined XML node budget");
        return result;
      }
      staged_nodes += nodes;
    }
    if (declared_outlets.size() != named_fills.size()) {
      result.error = make_error(UiDocumentErrorCode::MissingSlot,
                                "caller fills must match the declared slot set");
      return result;
    }
    for (const auto &name : declared_outlets) {
      if (named_fills.find(name) == named_fills.end()) {
        result.error = make_error(UiDocumentErrorCode::MissingSlot,
                                  "component slot is missing its caller fill: " + name);
        return result;
      }
    }
    // Host lookup occurs on the new private candidate for each insertion.
    // Only base_hosts are allowed so a child component cannot attach to a
    // prior component or depend on insertion order.
    UiNodeDefinition *host = nullptr;
    std::vector<UiNodeDefinition *> pending{&merged.root};
    while (!pending.empty()) {
      UiNodeDefinition *node = pending.back();
      pending.pop_back();
      if (node->id == instance.host_id) {
        host = node;
        break;
      }
      for (auto &child : node->children) pending.push_back(&child);
    }
    if (!host || !registry.descriptor(host->tag) ||
        registry.descriptor(host->tag)->kind != UiNodeKind::Container) {
      result.error = make_error(
          UiDocumentErrorCode::InvalidMountTarget,
          "scoped XML component requires a structural, non-Widget host");
      return result;
    }

    std::unordered_map<std::string, std::string> input_aliases;
    if (instance.input_aliases.size() > limits.max_bindings) {
      result.error = make_error(UiDocumentErrorCode::BindingLimitExceeded,
                                "component input alias count exceeds binding budget");
      return result;
    }
    std::unordered_set<std::string> dependencies;
    for (const auto &binding : instance.program->bindings())
      for (const auto &dependency : binding.dependencies)
        dependencies.insert(dependency);
    for (const auto &alias : instance.input_aliases) {
      if (!is_binding_identifier(alias.local_name) ||
          !is_binding_identifier(alias.application_name) ||
          alias.local_name.size() > limits.max_string_bytes ||
          alias.application_name.size() > limits.max_string_bytes ||
          dependencies.count(alias.local_name) == 0 ||
          !input_aliases.emplace(alias.local_name, alias.application_name).second) {
        result.error = make_error(UiDocumentErrorCode::InvalidComponentScope,
                                  "component input alias needs a unique referenced "
                                  "identifier and valid application input name");
        return result;
      }
    }

    UiNodeDefinition subtree = instance.program->definition().root;
    // Validate local semantic references against this one immutable component
    // before qualifying IDs. Never silently link a label/ARIA target from one
    // instance to another instance or to an application-global element.
    std::unordered_set<std::string> local_ids;
    {
      std::vector<const UiNodeDefinition *> pending{&subtree};
      while (!pending.empty()) {
        const auto *node = pending.back();
        pending.pop_back();
        if (!node->id.empty()) local_ids.insert(node->id);
        for (const auto &child : node->children) pending.push_back(&child);
      }
    }
    std::vector<UiNodeDefinition *> nodes{&subtree};
    while (!nodes.empty()) {
      UiNodeDefinition *node = nodes.back();
      nodes.pop_back();
      if (!node->native_widget_key.empty()) {
        result.error = make_error(
            UiDocumentErrorCode::InvalidComponentScope,
            "native component Widget factory keys need an explicit "
            "per-instance registry contract");
        return result;
      }
      if (!node->id.empty()) {
        if (node->id.find("::") != std::string::npos ||
            node->id.size() + instance.scope.size() + 2 >
                limits.max_string_bytes) {
          result.error = make_error(
              UiDocumentErrorCode::InvalidComponentScope,
              "component element ID cannot be safely qualified");
          return result;
        }
        node->id = instance.scope + "::" + node->id;
      }
      // Static input redirects are lowered before the merged program's one
      // compiler pass. Dependencies remain application-global typed sources;
      // this does not install a component-private data/runtime owner.
      if (!input_aliases.empty()) {
        for (auto &[name, value] : node->properties) {
          if (name.rfind("bind.", 0) != 0) continue;
          auto *expression = std::get_if<std::string>(&value);
          if (!expression) {
            result.error = make_error(UiDocumentErrorCode::InvalidBindingExpression,
                                      "component binding source must be a string");
            return result;
          }
          auto renamed = remap_scoped_binding_expression(
              *expression, input_aliases, limits.max_string_bytes);
          if (!renamed) {
            result.error = make_error(UiDocumentErrorCode::StringLimitExceeded,
                                      "scoped binding source exceeds string budget");
            return result;
          }
          *expression = std::move(*renamed);
        }
      }
      // Semantic IDREF attributes, including multi-token ARIA references,
      // must point to this component's OWN known IDs. External URLs remain
      // ordinary URLs; fragment links (#id) refer to qualified local IDs.
      for (auto &[name, value] : node->properties) {
        const bool namespaced = name.rfind("attr.", 0) == 0;
        const std::string_view key = namespaced
                                         ? std::string_view(name).substr(5)
                                         : std::string_view(name);
        const bool multiple = key == "aria-labelledby" ||
                              key == "aria-describedby" ||
                              key == "aria-controls" ||
                              key == "aria-owns" ||
                              key == "aria-flowto" ||
                              key == "headers";
        const bool single = key == "for" || key == "list" ||
                            key == "form" ||
                            key == "aria-activedescendant" ||
                            key == "aria-details" ||
                            key == "aria-errormessage";
        const bool href = key == "href";
        if (!multiple && !single && !href) continue;
        // The plain and attr:-prefixed spellings map to the same Element
        // attribute. Never allow one to override the scoped IDREF of another.
        const std::string alias = namespaced
                                      ? std::string(key)
                                      : "attr." + name;
        if (node->properties.count(alias) != 0) {
          result.error = make_error(
              UiDocumentErrorCode::InvalidProperty,
              "component IDREF attribute has conflicting XML aliases: " +
                  std::string(key));
          return result;
        }
        const auto *ref = std::get_if<std::string>(&value);
        if (!ref) {
          result.error = make_error(UiDocumentErrorCode::InvalidProperty,
                                    "component IDREF attribute must be a string");
          return result;
        }
        if (href && (ref->empty() || ref->front() != '#')) continue;
        const std::string raw = href ? ref->substr(1) : *ref;
        std::istringstream tokens(raw);
        std::string id;
        std::string qualified;
        std::size_t count = 0;
        while (tokens >> id) {
          if (local_ids.count(id) == 0 ||
              id.size() + instance.scope.size() + 2 >
                  limits.max_string_bytes) {
            result.error = make_error(
                UiDocumentErrorCode::InvalidComponentScope,
                "component IDREF must resolve inside the same scope: " + id);
            return result;
          }
          if (++count > 1) qualified += " ";
          qualified += instance.scope + "::" + id;
        }
        if (count == 0 || (!multiple && count != 1)) {
          result.error = make_error(
              UiDocumentErrorCode::InvalidProperty,
              "component IDREF requires valid local target IDs");
          return result;
        }
        value = href ? "#" + qualified : qualified;
      }
      // The same template can appear more than once in a single program.
      // Its slot names stay available to CSS/semantic matching via
      // data-slot, but must not enter the app-wide UNIQUE slot index.
      if (auto it = node->properties.find("slot");
          it != node->properties.end()) {
        const auto *slot = std::get_if<std::string>(&it->second);
        if (!slot || node->properties.count("attr.data-slot") != 0) {
          result.error = make_error(
              UiDocumentErrorCode::InvalidProperty,
              "component slot cannot shadow data-slot");
          return result;
        }
        std::string value = *slot;
        node->properties.erase(it);
        node->properties.emplace("attr.data-slot", std::move(value));
        node->property_spans.erase("slot");
      }
      for (auto &child : node->children) nodes.push_back(&child);
    }
    // Replace compile-only <slot name="..."/> outlets in the PRIVATE
    // candidate AFTER the template's ID/IDREF and input aliases are scoped.
    // Caller-filled XML therefore preserves its own binding and handler
    // expressions: a child authored by the caller never borrows the
    // component's lexical data scope. Each slot currently accepts exactly
    // one immutable caller root; wider cardinality belongs to the next gate.
    std::unordered_set<std::string> placed_fills;
    std::vector<UiNodeDefinition *> outlets{&subtree};
    while (!outlets.empty()) {
      UiNodeDefinition *node = outlets.back();
      outlets.pop_back();
      if (node->tag == "slot") {
        const auto name = node->properties.find("name");
        const auto *slot_name = name != node->properties.end()
                                    ? std::get_if<std::string>(&name->second)
                                    : nullptr;
        if (node == &subtree || !node->id.empty() || !node->children.empty() ||
            !node->native_widget_key.empty() || node->properties.size() != 1 ||
            !slot_name || !valid_slot_name(*slot_name)) {
          result.error = make_error(
              UiDocumentErrorCode::InvalidNode,
              "component slot must be a nametag-only, childless non-root outlet",
              node->source.line, node->source.column);
          return result;
        }
        if (!placed_fills.emplace(*slot_name).second) {
          result.error = make_error(UiDocumentErrorCode::DuplicateSlot,
                                    "duplicate component slot outlet: " + *slot_name,
                                    node->source.line, node->source.column);
          return result;
        }
        const auto fill = named_fills.find(*slot_name);
        if (fill == named_fills.end()) {
          result.error = make_error(UiDocumentErrorCode::MissingSlot,
                                    "missing caller fill for component slot: " + *slot_name,
                                    node->source.line, node->source.column);
          return result;
        }
        *node = fill->second->definition().root;
        // No nested compile-only outlet or private native factory key may
        // escape through caller content: final Registry preflight sees only
        // genuine Elements and Widgets.
        std::vector<const UiNodeDefinition *> filled{node};
        while (!filled.empty()) {
          const UiNodeDefinition *child = filled.back();
          filled.pop_back();
          if (child->tag == "slot" || !child->native_widget_key.empty()) {
            result.error = make_error(
                UiDocumentErrorCode::InvalidComponentScope,
                "caller slot content cannot contain another slot or native factory key",
                child->source.line, child->source.column);
            return result;
          }
          for (const auto &nested : child->children) filled.push_back(&nested);
        }
        continue;
      }
      for (auto &child : node->children) outlets.push_back(&child);
    }
    if (placed_fills.size() != named_fills.size()) {
      result.error = make_error(UiDocumentErrorCode::MissingSlot,
                                "caller slot fill does not match a declared component outlet");
      return result;
    }
    const auto added = count_nodes(subtree);
    if (added > limits.max_nodes - used_nodes) {
      result.error = make_error(UiDocumentErrorCode::NodeLimitExceeded,
                                "expanded scoped XML exceeds the combined node budget");
      return result;
    }
    used_nodes += added;

    // Capture exact structural owner provenance BEFORE transferring the
    // component root to the merged document. Root ordinals resolve even an
    // anonymous component root. Parent indices resolve every other anonymous
    // node, including Widget factory hosts, without guessing ID prefixes.
    UiScopedComponentOwnership ownership;
    ownership.scope = instance.scope;
    ownership.host_id = instance.host_id;
    ownership.root_child_index = host->children.size();
    ownership.nodes.reserve(added);
    struct PendingOwnerNode {
      const UiNodeDefinition *node;
      std::size_t parent_index;
      std::size_t child_index;
    };
    std::vector<PendingOwnerNode> owner_pending;
    owner_pending.push_back({&subtree, UiScopedOwnedNode::kNoParent,
                       ownership.root_child_index});
    std::size_t skipped_model_children = 0;
    while (!owner_pending.empty()) {
      const auto next = owner_pending.back();
      owner_pending.pop_back();
      const auto *descriptor = registry.descriptor(next.node->tag);
      if (descriptor == nullptr) {
        result.error = make_error(UiDocumentErrorCode::UnknownElementTag,
                                  "scoped provenance contains an unregistered tag");
        return result;
      }
      UiScopedOwnedNode owned;
      owned.parent_index = next.parent_index;
      owned.child_index = next.child_index;
      owned.qualified_id = next.node->id;
      owned.tag = next.node->tag;
      owned.widget = descriptor->kind == UiNodeKind::Widget;
      for (const auto &[key, value] : next.node->properties) {
        if (key.rfind("on.", 0) == 0) owned.has_compiled_events = true;
        if (key.rfind("bind.", 0) == 0) owned.has_compiled_bindings = true;
      }
      const auto owner_index = ownership.nodes.size();
      ownership.nodes.push_back(std::move(owned));
      if (descriptor->consumes_children_as_model || descriptor->is_template_container) {
        for (const auto &model_child : next.node->children) {
          skipped_model_children += count_nodes(model_child);
        }
      } else {
        for (std::size_t i = next.node->children.size(); i > 0; --i) {
          owner_pending.push_back({&next.node->children[i - 1], owner_index, i - 1});
        }
      }
    }
    if (ownership.nodes.size() + skipped_model_children != added) {
      result.error = make_error(
          UiDocumentErrorCode::InvalidNode,
          "scoped provenance does not cover every compiled component node");
      return result;
    }
    scoped_ownership.push_back(std::move(ownership));
    host->children.push_back(std::move(subtree));
  }
  result = compile_ui_definition(std::move(merged), application.resources(),
                                 limits);
  if (result) {
    if (auto error = registry.validate(*result.program, limits)) {
      result.program.reset();
      result.error = std::move(error);
    } else {
      // Candidate is now complete. Publish exactly the compiler-derived
      // ownership ledger; no mutable second controller, Box or ID table.
      result.scoped_ownership = std::move(scoped_ownership);
    }
  }
  return result;
}

UiDocumentInstantiateResult
UiDocumentInstantiator::instantiate(Box &box, const UiDocumentDefinition &definition) {
  return instantiate_impl(box, definition, nullptr, nullptr, {});
}

UiDocumentInstantiateResult UiDocumentInstantiator::instantiate_impl(
    Box &box, const UiDocumentDefinition &definition,
    const CompiledUiProgram *program, const WidgetRegistry *registry,
    const UiMountOptions &options) {
  UiDocumentInstantiateResult result;
  if (definition.name.empty()) {
    result.error =
        make_error(UiDocumentErrorCode::InvalidNode, "UI document definition requires a name");
    return result;
  }
  if (definition.name.size() > UiDocumentLimits{}.max_string_bytes) {
    result.error = make_error(UiDocumentErrorCode::StringLimitExceeded,
                              "UI document definition name exceeds the string limit");
    return result;
  }

  std::size_t node_count = 0;
  std::unordered_set<std::string> ids;
  result.error = validate_definition_node(definition.root, UiDocumentLimits{}, 1, node_count, ids);
  if (result.error) {
    return result;
  }

  if (registry) {
    result.error = registry->validate(definition);
    if (result.error) {
      return result;
    }
  }

  if (options.mode == UiMountMode::Root) {
    if (options.parent || options.id_policy != UiIdPolicy::Global ||
        !options.id_scope.empty()) {
      result.error = make_error(UiDocumentErrorCode::InvalidMountTarget,
                                "root mount requires global IDs and no parent");
      return result;
    }
  } else if (options.mode == UiMountMode::DetachedFragment) {
    if (options.parent) {
      result.error = make_error(UiDocumentErrorCode::InvalidMountTarget,
                                "detached fragment must not have a parent");
      return result;
    }
  } else if (options.mode == UiMountMode::Child) {
    if (!options.parent || !box.owns_element(options.parent) ||
        options.parent->is_widget_owned() || options.parent->widget != nullptr) {
      result.error = make_error(UiDocumentErrorCode::InvalidMountTarget,
                                "child mount requires a Box-owned application parent");
      return result;
    }
  } else {
    result.error = make_error(UiDocumentErrorCode::InvalidMountTarget,
                              "unknown UI mount mode");
    return result;
  }
  if (options.id_policy != UiIdPolicy::Global &&
      options.id_policy != UiIdPolicy::LocalOnly &&
      options.id_policy != UiIdPolicy::Scoped) {
    result.error = make_error(UiDocumentErrorCode::InvalidIdScope,
                              "unknown UI ID policy");
    return result;
  }
  if (options.id_policy == UiIdPolicy::Scoped) {
    if (options.id_scope.empty() ||
        options.id_scope.size() > UiDocumentLimits{}.max_string_bytes / 2 ||
        options.id_scope.find("::") != std::string::npos) {
      result.error = make_error(UiDocumentErrorCode::InvalidIdScope,
                                "scoped IDs require a bounded nonempty namespace");
      return result;
    }
  } else if (!options.id_scope.empty()) {
    result.error = make_error(UiDocumentErrorCode::InvalidIdScope,
                              "ID namespace supplied without scoped policy");
    return result;
  }
  if (options.mode != UiMountMode::Root && program &&
      (!program->event_bindings().empty() || !program->bindings().empty())) {
    result.error = make_error(UiDocumentErrorCode::UnsupportedFragmentBindings,
                              "compiled fragment controller bindings require scoped resolution");
    return result;
  }

  result.error = validate_slots(definition.root, options);
  if (result.error) return result;
  if (options.id_policy == UiIdPolicy::Scoped) {
    for (const auto &id : ids) {
      if (id.size() + options.id_scope.size() + 2 >
          UiDocumentLimits{}.max_string_bytes) {
        result.error = make_error(UiDocumentErrorCode::InvalidIdScope,
                                  "qualified UI ID exceeds string limit");
        return result;
      }
    }
  }
  result.error = validate_target(box, definition, options, program && registry);
  if (result.error) return result;

  DetachedTree detached;
  std::optional<UiBindingRuntime::TransactionCheckpoint> binding_transaction;
  std::optional<SourceSpan> active_binding_span;
  const std::size_t original_element_count = box.elements_.size();
  const std::size_t original_widget_count = box.widgets_.size();
  const std::size_t original_active_widget_count = box.active_widgets_.size();
  const std::uint64_t original_element_generation =
      box.next_element_generation_;
  bool index_committed = false;
  // Keep the original ID map as a no-allocation rollback snapshot after
  // publishing a new global/scoped index. This also handles OOM failure in
  // Element::replace_children without constructing new scoped IDs in catch.
  decltype(box.elements_by_id_) next_index;
  bool child_attached = false;
  std::vector<Element *> original_children;
  // Do not open a no-op binding transaction for controller-free fragments:
  // Child publication must be the last potentially failing operation.
  const auto *bindings = program && !program->impl_->bindings.empty()
                             ? &program->impl_->bindings : nullptr;
  try {
    UiDocumentError build_error;
    detached.root = build_node(definition.root, detached, program == nullptr,
                               registry, build_error);
    if (build_error) {
      result.error = std::move(build_error);
      return result;
    }
    for (auto& [element, paint] : detached.native_paint) {
      element->native_paint_ = std::move(paint);
    }
    if (program) {
      for (const auto &event_binding : program->impl_->event_bindings) {
        const auto element =
            detached.elements_by_id.find(event_binding.element_id);
        if (element == detached.elements_by_id.end()) {
          throw std::logic_error(
              "compiled UI event references an unknown element: " +
              event_binding.element_id);
        }
        element->second->set_attribute(
            "data-flexui-on-" +
                std::string(event_kind_name(event_binding.event)),
            event_binding.handler);
      }
    }
    if (options.mode == UiMountMode::Root) {
      detached.root->set_attribute("data-flexui-theme-root");
      switch (box.theme_mode()) {
        case ThemeMode::System:
          break;
        case ThemeMode::Light:
          detached.root->set_attribute("data-theme", "light");
          break;
        case ThemeMode::Dark:
          detached.root->set_attribute("data-theme", "dark");
          break;
      }
    }

    // Anonymous/local component instances do not require a potentially
    // O(Box-global IDs) index copy for every chart in a dashboard.
    if (options.id_policy != UiIdPolicy::LocalOnly) {
      next_index = box.elements_by_id_;
    }
    std::uint64_t next_generation = box.next_element_generation_;
    for (const auto &[id, element] : detached.elements_by_id) {
      if (options.id_policy == UiIdPolicy::LocalOnly) continue;
      const auto global_id = scoped_id(id, options);
      if (options.id_policy == UiIdPolicy::Scoped) {
        element->set_element_id(global_id);
      }
      if (next_generation == 0) {
        throw std::overflow_error(
            "FlexUI element handle generation exhausted");
      }
      next_index[global_id] = {element, next_generation++};
    }
    // Stage the Child parent's target list before adopting anything into Box.
    // Element::replace_children does all allocation before its pointer swap.
    std::vector<Element *> next_children;
    if (options.mode == UiMountMode::Child) {
      const auto &children = options.parent->children();
      original_children.reserve(children.size());
      next_children.reserve(children.size() + 1);
      for (auto *child : children) {
        auto *entry = static_cast<Element *>(child);
        original_children.push_back(entry);
        next_children.push_back(entry);
      }
      next_children.push_back(detached.root);
    }
    box.elements_.reserve(box.elements_.size() + detached.elements.size());
    box.widgets_.reserve(box.widgets_.size() + detached.widgets.size());
    box.active_widgets_.reserve(box.active_widgets_.size() +
                                detached.widgets.size());

    if (bindings) {
      binding_transaction.emplace(box.bindings_.begin_transaction());
      for (std::size_t binding_index = 0;
           binding_index < bindings->size(); ++binding_index) {
        const auto &binding = (*bindings)[binding_index];
        active_binding_span = binding.source_span;
        auto element = detached.elements_by_id.find(binding.element_id);
        if (element == detached.elements_by_id.end()) {
          throw std::invalid_argument("UI binding references an unknown element: " +
                                      binding.element_id);
        }
        switch (binding.target) {
        case UiBindingTargetKind::Text:
          box.bindings_.targets().bind_text(*element->second,
                                            binding.expression);
          break;
        case UiBindingTargetKind::Value:
          box.bindings_.targets().bind_value(*element->second,
                                             binding.expression);
          break;
        case UiBindingTargetKind::Checked:
          box.bindings_.targets().bind_checked(*element->second,
                                               binding.expression);
          break;
        case UiBindingTargetKind::Selected:
          box.bindings_.targets().bind_selected(*element->second,
                                                binding.expression);
          break;
        case UiBindingTargetKind::Visible:
          if (binding_index >= program->impl_->binding_programs.size()) {
            throw std::logic_error("compiled UI binding program table is incomplete");
          }
          box.bindings_.bind_compiled_visible(
              *element->second, binding.dependencies,
              program->impl_->binding_programs[binding_index]);
          break;
        case UiBindingTargetKind::Disabled:
          if (binding_index >= program->impl_->binding_programs.size()) {
            throw std::logic_error("compiled UI binding program table is incomplete");
          }
          box.bindings_.bind_compiled_disabled(
              *element->second, binding.dependencies,
              program->impl_->binding_programs[binding_index]);
          break;
        case UiBindingTargetKind::Repeat:
          if (binding_index >= program->impl_->repeat_templates.size()) {
            throw std::logic_error("compiled UI repeat template table is incomplete");
          }
          {
            UiRepeatOptions repeat_opts;
            repeat_opts.virtualized = binding.repeat_virtual;
            repeat_opts.item_height = binding.repeat_item_height;
            repeat_opts.gap = binding.repeat_gap;
            repeat_opts.overscan = binding.repeat_overscan;
            box.bindings_.bind_repeat(
                box, *element->second, binding.expression,
                binding.repeat_key_field, binding.repeat_item_alias,
                program->impl_->repeat_templates[binding_index], registry,
                repeat_opts);
          }
          break;
        case UiBindingTargetKind::Classes:
          box.bindings_.targets().bind_classes(*element->second,
                                               binding.expression);
          break;
        case UiBindingTargetKind::Utilities:
          box.bindings_.targets().bind_utilities(*element->second,
                                                 binding.expression);
          break;
        case UiBindingTargetKind::ClassToggle:
          if (binding_index >= program->impl_->binding_programs.size()) {
            throw std::logic_error("compiled UI binding program table is incomplete");
          }
          box.bindings_.bind_compiled_class(
              *element->second, binding.target_name, binding.dependencies,
              program->impl_->binding_programs[binding_index]);
          break;
        }
      }
      active_binding_span.reset();
    }

    for (auto &element : detached.elements) {
      element->owner_box_ = &box;
      box.elements_.push_back(std::move(element));
    }
    for (auto &detached_widget : detached.widgets) {
      Widget *widget = detached_widget.widget.get();
      box.widgets_.push_back(std::move(detached_widget.widget));
      widget->bind_host_element(detached_widget.host);
      box.active_widgets_.push_back(detached_widget.host);
    }
    if (options.id_policy != UiIdPolicy::LocalOnly) {
      box.elements_by_id_.swap(next_index);
      box.next_element_generation_ = next_generation;
      index_committed = true;
    }
    if (options.mode == UiMountMode::Root) {
      box.set_root(detached.root);
    } else if (options.mode == UiMountMode::Child) {
      options.parent->replace_children(next_children);
      child_attached = true;
    }
    if (binding_transaction) {
      box.bindings_.commit_transaction(*binding_transaction);
    }
    // A compiled program remains the identity/event/binding authority for
    // its entire Box lifetime. Structural-only retirement cannot change it.
    if (program != nullptr) box.compiled_program_installed_ = true;
  } catch (const std::exception &exception) {
    if (child_attached) {
      try { options.parent->replace_children(original_children); }
      catch (...) { /* commit path must be no-throw after child publication */ }
    }
    if (binding_transaction) {
      box.bindings_.rollback_transaction(*binding_transaction);
    }
    if (options.mode == UiMountMode::Root) box.root_ = nullptr;
    box.next_element_generation_ = original_element_generation;
    box.active_widgets_.resize(original_active_widget_count);
    box.widgets_.resize(original_widget_count);
    if (index_committed) {
      // swap is nonallocating for std::map with its default allocator; the
      // previous complete index (including handle generations) is restored.
      box.elements_by_id_.swap(next_index);
    }
    box.elements_.resize(original_element_count);
    const auto code = active_binding_span
                          ? UiDocumentErrorCode::BindingInstallFailed
                          : UiDocumentErrorCode::BuildFailed;
    const char *operation = active_binding_span ? "install UI binding" :
                                                  "build UI document";
    result.error = make_error(
        code, std::string("failed to ") + operation + ": " + exception.what(),
        active_binding_span ? active_binding_span->line : 0,
        active_binding_span ? active_binding_span->column : 0);
    return result;
  }

  result.tree.root = detached.root;
  result.tree.elements_by_id = std::move(detached.elements_by_id);
  result.tree.slots_by_name = std::move(detached.slots_by_name);
  return result;
}

UiDocumentInstantiateResult
UiDocumentInstantiator::instantiate(Box &box, const CompiledUiProgram &program) {
  return instantiate_impl(box, program.definition(), &program, nullptr, {});
}

UiDocumentInstantiateResult UiDocumentInstantiator::instantiate(
    Box &box, const UiDocumentDefinition &definition,
    const WidgetRegistry &registry) {
  return instantiate_impl(box, definition, nullptr, &registry, {});
}

UiDocumentInstantiateResult UiDocumentInstantiator::instantiate(
    Box &box, const CompiledUiProgram &program,
    const WidgetRegistry &registry) {
  return instantiate_impl(box, program.definition(), &program, &registry, {});
}

UiDocumentInstantiateResult UiDocumentInstantiator::instantiate(
    Box &box, const CompiledUiProgram &program, const WidgetRegistry &registry,
    const UiMountOptions &options) {
  return instantiate_impl(box, program.definition(), &program, &registry, options);
}

UiDocumentInstantiateResult UiDocumentInstantiator::instantiate(
    Box &box, const UiDocumentDefinition &definition,
    const WidgetRegistry &registry, const UiMountOptions &options) {
  return instantiate_impl(box, definition, nullptr, &registry, options);
}

} // namespace flexUI
