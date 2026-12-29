#include <gUIkits/core/widget_registry.h>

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

void require_registration(WidgetRegistryError error) {
  if (error) {
    throw std::logic_error("invalid built-in WidgetRegistry: " + error.message);
  }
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

WidgetRegistry WidgetRegistry::elements() {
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

  {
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
  return registry;
}

} // namespace gUIkits
