#pragma once

#include <gUIkits/export.h>

#include <gUIkits/ui_document.h>

#include <cmath>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gUIkits {

/// Kinds currently instantiated by WidgetRegistry. Components and standalone
/// text nodes remain separate #16 work rather than placeholder factory kinds.
enum class UiNodeKind { Container, Widget };

enum class UiContentModel { Empty, Text, SingleChild, Children, TextAndChildren };

// Typed, compile-time native XML properties live in the ONE WidgetRegistry
// descriptor. This does not introduce a text template or a new UI runtime.
enum class UiPropertyKind { String, Boolean, Number, Integer };

struct UiPropertySpec {
  std::string name;
  UiPropertyKind kind = UiPropertyKind::String;
  bool required = false;
};

/// Registry-owned content metadata. This checks one node's declared content,
/// not tag lookup, arbitrary widget properties, or descendant schemas (#16).
/// A const descriptor returned by WidgetRegistry must not be modified.
struct GUIKITS_API UiNodeDescriptor {
  UiNodeKind kind = UiNodeKind::Container;
  UiContentModel content = UiContentModel::Children;
  // Empty retains the historical open-property behavior. Explicit schemas
  // can opt into closed native Props without changing shared XML parsing.
  std::vector<UiPropertySpec> properties;
  bool reject_unknown_properties = false;
  // Optional allowlist of direct child tag names. Empty permits any registered tag.
  std::vector<std::string> allowed_child_tags;
  // True when a widget factory consumes its children as structured model items
  // (e.g. <dropdown><option>), so UiDocumentInstantiator does not mount them
  // as runtime layout Element children.
  bool consumes_children_as_model = false;
  // True when a structural container holds a compiled template child
  // (e.g. <repeat>) instantiated dynamically by UiBindingRuntime.
  bool is_template_container = false;

  const UiPropertySpec *property(std::string_view name) const noexcept {
    for (const auto &spec : properties) {
      if (std::string_view(spec.name) == name) return &spec;
    }
    return nullptr;
  }

  bool allows_child_tag(std::string_view tag) const noexcept {
    if (allowed_child_tags.empty()) return true;
    for (const auto &allowed : allowed_child_tags) {
      if (std::string_view(allowed) == tag) return true;
    }
    return false;
  }

  bool valid() const noexcept {
    if (kind != UiNodeKind::Container && kind != UiNodeKind::Widget) {
      return false;
    }
    switch (content) {
    case UiContentModel::Empty:
    case UiContentModel::Text:
    case UiContentModel::SingleChild:
    case UiContentModel::Children:
    case UiContentModel::TextAndChildren:
      break;
    default:
      return false;
    }
    if (consumes_children_as_model &&
        (kind != UiNodeKind::Widget || content == UiContentModel::Empty ||
         content == UiContentModel::Text)) {
      return false;
    }
    if (is_template_container &&
        (kind != UiNodeKind::Container || content != UiContentModel::SingleChild)) {
      return false;
    }
    for (std::size_t i = 0; i < allowed_child_tags.size(); ++i) {
      if (allowed_child_tags[i].empty()) return false;
      for (std::size_t j = 0; j < i; ++j) {
        if (allowed_child_tags[j] == allowed_child_tags[i]) return false;
      }
    }
    for (std::size_t i = 0; i < properties.size(); ++i) {
      const auto &spec = properties[i];
      if (spec.name.empty() || spec.name == "id" || spec.name == "attr.id") return false;
      switch (spec.kind) {
      case UiPropertyKind::String:
      case UiPropertyKind::Boolean:
      case UiPropertyKind::Number:
      case UiPropertyKind::Integer:
        break;
      default:
        return false;
      }
      for (std::size_t j = 0; j < i; ++j) {
        if (properties[j].name == spec.name) return false;
      }
    }
    return true;
  }

  // No Box/Widget factory is called during this check. An explicit closed
  // Props schema rejects unknown attributes rather than silently coercing
  // them into native widget state. Shared properties must be declared by an
  // author opting into a closed schema.
  UiDocumentError validate_properties(const UiNodeDefinition &node) const {
    const auto fail = [&node](std::string message, const std::string *name = nullptr) {
      SourceSpan source = node.source;
      if (name) {
        const auto at = node.property_spans.find(*name);
        if (at != node.property_spans.end()) source = at->second;
      }
      return UiDocumentError{UiDocumentErrorCode::InvalidProperty,
                             std::move(message), source.line, source.column};
    };
    for (const auto &spec : properties) {
      const auto found = node.properties.find(spec.name);
      if (found == node.properties.end()) {
        if (spec.required)
          return fail("UI tag '" + node.tag + "' requires property '" + spec.name + "'");
        continue;
      }
      bool correct = false;
      switch (spec.kind) {
      case UiPropertyKind::String:
        correct = std::holds_alternative<std::string>(found->second);
        break;
      case UiPropertyKind::Boolean:
        correct = std::holds_alternative<bool>(found->second);
        break;
      case UiPropertyKind::Number:
        if (const auto *value = std::get_if<float>(&found->second))
          correct = std::isfinite(*value);
        break;
      case UiPropertyKind::Integer:
        if (const auto *value = std::get_if<float>(&found->second)) {
          const double numeric = static_cast<double>(*value);
          correct = std::isfinite(numeric) && std::floor(numeric) == numeric &&
                    numeric >= static_cast<double>(std::numeric_limits<int>::min()) &&
                    numeric <= static_cast<double>(std::numeric_limits<int>::max());
        }
        break;
      }
      if (!correct)
        return fail("UI tag '" + node.tag + "' property '" + spec.name +
                    "' has the wrong declared type", &spec.name);
    }
    if (reject_unknown_properties) {
      for (const auto &entry : node.properties) {
        if (!property(entry.first))
          return fail("UI tag '" + node.tag + "' has unknown property '" +
                      entry.first + "'", &entry.first);
      }
    }
    return {};
  }

  /// Rejects disallowed children/text before any widget factory runs.
  /// Empty text declarations still count as text; bindings to text cannot
  /// bypass the content model. Attribute locations take precedence when known.
  /// This operation never mutates the definition or invokes application code.
  UiDocumentError validate_content(const UiNodeDefinition &node) const {
    const auto fail = [&node](UiDocumentErrorCode code, std::string message,
                              const char *property = nullptr) {
      SourceSpan location = node.source;
      if (property) {
        const auto found = node.property_spans.find(property);
        if (found != node.property_spans.end()) {
          location = found->second;
        }
      }
      return UiDocumentError{code, std::move(message), location.line, location.column};
    };
    if (!valid()) {
      return fail(UiDocumentErrorCode::InvalidNode, "invalid UI node descriptor");
    }
    if ((content == UiContentModel::Empty || content == UiContentModel::Text) &&
        !node.children.empty()) {
      return fail(UiDocumentErrorCode::InvalidNode,
                  "UI tag '" + node.tag + "' does not accept child elements");
    }
    if (content == UiContentModel::SingleChild && node.children.size() != 1) {
      return fail(UiDocumentErrorCode::InvalidNode,
                  "UI tag '" + node.tag + "' requires exactly one child element");
    }
    if (!allowed_child_tags.empty()) {
      for (const auto &child : node.children) {
        if (!allows_child_tag(child.tag)) {
          const SourceSpan location =
              child.source.line != 0 ? child.source : node.source;
          return UiDocumentError{
              UiDocumentErrorCode::InvalidNode,
              "UI tag '" + node.tag + "' does not allow child element '" + child.tag + "'",
              location.line, location.column};
        }
      }
    }
    if (consumes_children_as_model) {
      for (const auto &child : node.children) {
        for (const auto &[prop_name, _] : child.properties) {
          if (prop_name.rfind("on.", 0) == 0 || prop_name.rfind("bind.", 0) == 0) {
            SourceSpan location = child.source.line != 0 ? child.source : node.source;
            const auto span_it = child.property_spans.find(prop_name);
            if (span_it != child.property_spans.end() && span_it->second.line != 0) {
              location = span_it->second;
            }
            return UiDocumentError{
                UiDocumentErrorCode::InvalidProperty,
                "model child '" + child.tag + "' inside '" + node.tag +
                    "' cannot declare event or data bindings",
                location.line, location.column};
          }
        }
      }
    }
    const bool accepts_text = content == UiContentModel::Text ||
                              content == UiContentModel::TextAndChildren;
    for (const char *property : {"text", "content", "bind.text"}) {
      const auto found = node.properties.find(property);
      if (found == node.properties.end()) {
        continue;
      }
      if (!accepts_text) {
        return fail(UiDocumentErrorCode::InvalidProperty,
                    "UI tag '" + node.tag + "' does not accept '" + property + "'",
                    property);
      }
      if (!std::holds_alternative<std::string>(found->second)) {
        return fail(UiDocumentErrorCode::InvalidProperty,
                    "UI text property '" + std::string(property) + "' requires a string",
                    property);
      }
    }
    return {};
  }
};

} // namespace gUIkits
