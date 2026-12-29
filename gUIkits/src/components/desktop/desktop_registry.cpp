#include <gUIkits/components/registry.h>
#include <gUIkits/components/command_bar_widget.h>
#include <gUIkits/components/dialog_widget.h>
#include <gUIkits/components/listview_widget.h>
#include <gUIkits/components/popup_menu_widget.h>
#include <gUIkits/components/toolbar_dock.h>
#include <gUIkits/components/splitter_widget.h>
#include <gUIkits/components/status_bar_widget.h>
#include <gUIkits/components/virtual_tree_widget.h>
#include <gUIkits/components/virtualized_list_widget.h>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace gUIkits::components {
namespace {
using Node = UiNodeDefinition;
using Item = CommandBarWidget::Item;
using Prop = UiPropertyKind;

template<class T>
T property(const Node& node, const char* name, T fallback = {}) {
  auto it = node.properties.find(name);
  if (it == node.properties.end()) return fallback;
  if (auto* value = std::get_if<T>(&it->second)) return *value;
  throw std::invalid_argument(node.tag + " invalid property " + name);
}

std::string required(const Node& node, const char* name) {
  auto value = property<std::string>(node, name);
  if (value.empty()) throw std::invalid_argument(node.tag + " requires " + name);
  return value;
}

float row_height(const Node& node) {
  const float height = property(node, "row-height", 24.f);
  if (!std::isfinite(height) || height < 1) throw std::invalid_argument("invalid row height");
  return height;
}

Item popup(const Node& node) {
  std::vector<std::string> ids;
  bool any = false;
  for (const auto& child : node.children) {
    if (child.tag == "desktop-separator") ids.emplace_back();
    else {
      ids.push_back(required(child, "command"));
      any = true;
    }
  }
  if (!any) throw std::invalid_argument("desktop-menu requires at least one action");
  return Item::popup(required(node, "label"), std::move(ids));
}

std::vector<Item> items(const Node& node) {
  std::vector<Item> result;
  for (const auto& child : node.children) {
    if (child.tag == "desktop-separator") result.push_back(Item::separator());
    else if (child.tag == "desktop-menu") result.push_back(popup(child));
    else result.push_back(Item::button(required(child, "command")));
  }
  return result;
}

std::unique_ptr<Widget> tree(const Node& node) {
  auto result = std::make_unique<VirtualTreeWidget>();
  result->set_row_height(row_height(node));
  std::vector<VirtualTreeWidget::Node> nodes;
  auto append = [&](auto& self, const Node& parent, int depth) -> void {
    for (const auto& child : parent.children) {
      auto id = required(child, "value");
      nodes.push_back({id, property(child, "label", id), depth, property(child, "expanded", false)});
      self(self, child, depth + 1);
    }
  };
  append(append, node, 0);
  if (!result->set_nodes(std::move(nodes))) throw std::invalid_argument("duplicate tree node");
  auto selected = property<std::string>(node, "value");
  result->select_value(selected);
  if (result->selection() != selected) throw std::invalid_argument("unknown tree selection");
  return result;
}
} // namespace

WidgetRegistryError register_desktop_controls(WidgetRegistry& registry,
                                               std::shared_ptr<DesktopCommands> commands) {
  if (!commands) commands = std::make_shared<DesktopCommands>();
  struct Entry {
    std::string tag;
    std::vector<UiPropertySpec> props;
    std::vector<std::string> children;
    WidgetRegistry::Factory factory;
  };
  const std::vector<std::string> actions{"desktop-action", "desktop-separator"};
  const std::vector<std::string> buttons{"desktop-action", "desktop-separator", "desktop-menu"};
  const auto toolbar = [commands](const Node& node) {
    return std::make_unique<CommandBarWidget>(commands, items(node));
  };
  const std::vector<Entry> entries{
    {"desktop-action", {{"command", Prop::String, true}}, {}, {}},
    {"desktop-separator", {}, {}, {}},
    {"desktop-field", {{"name", Prop::String, true}, {"label", Prop::String},
                       {"size", Prop::Number}}, {}, {}},
    {"desktop-band", {{"name", Prop::String, true}, {"size", Prop::Number}}, buttons, {}},
    {"desktop-node", {{"value", Prop::String, true}, {"label", Prop::String},
                      {"expanded", Prop::Boolean}}, {"desktop-node"}, {}},
    {"desktop-toolbar", {}, buttons, toolbar},
    {"desktop-toolbar-grip", {}, {}, [](const Node&) {
      return std::make_unique<ToolbarGripWidget>();
    }},
    {"desktop-popup-menu", {}, {}, [](const Node&) {
      return std::make_unique<PopupMenuWidget>();
    }},
    {"desktop-command-bar", {}, buttons, toolbar},
    {"desktop-menu", {{"label", Prop::String, true}}, actions, [commands](const Node& node) {
      return std::make_unique<MenuBarWidget>(commands, std::vector<Item>{popup(node)});
    }},
    {"desktop-menubar", {}, {"desktop-menu"}, [commands](const Node& node) {
      return std::make_unique<MenuBarWidget>(commands, items(node));
    }},
    {"desktop-rebar", {}, {"desktop-band"}, [commands](const Node& node) {
      auto result = std::make_unique<ReBarWidget>(commands);
      for (const auto& band : node.children) {
        if (!result->add_band({required(band, "name"), items(band), property(band, "size", 0.f)}))
          throw std::invalid_argument("invalid or duplicate desktop band");
      }
      return result;
    }},
    {"desktop-status", {}, {"desktop-field"}, [](const Node& node) {
      auto result = std::make_unique<StatusBarWidget>();
      for (const auto& field : node.children) {
        if (!result->add_field({required(field, "name"), property<std::string>(field, "label"),
                                property(field, "size", 0.f)}))
          throw std::invalid_argument("invalid or duplicate status field");
      }
      return result;
    }},
    {"desktop-virtual-tree", {{"value", Prop::String}, {"row-height", Prop::Number}},
      {"desktop-node"}, tree},
    {"desktop-list-item", {{"value", Prop::String, true}, {"label", Prop::String},
                           {"secondary", Prop::String}, {"selected", Prop::Boolean}}, {}, {}},
    {"desktop-list", {{"multiple", Prop::Boolean}}, {"desktop-list-item"}, [](const Node& node) {
      const bool multiple = property(node, "multiple", false);
      std::vector<ListViewWidget::Item> rows;
      std::unordered_set<std::string> ids;
      int selected = 0;
      for (const auto& child : node.children) {
        auto id = required(child, "value");
        const bool active = property(child, "selected", false);
        if (active) ++selected;
        if (!ids.insert(id).second || (!multiple && selected > 1))
          throw std::invalid_argument("duplicate list item or multiple selections in single mode");
        rows.push_back({id, property(child, "label", id),
                        property<std::string>(child, "secondary"), active});
      }
      auto result = std::make_unique<ListViewWidget>();
      result->set_multi_select(multiple);
      result->set_items(std::move(rows));
      return result;
    }},
    {"desktop-dialog", {{"title", Prop::String, true}, {"message", Prop::String},
                        {"type", Prop::String}}, {}, [](const Node& node) {
      using Type = DialogWidget::Type;
      auto type = property<std::string>(node, "type", "info");
      Type kind = Type::Info;
      if (type == "confirm") kind = Type::Confirm;
      else if (type == "warning") kind = Type::Warning;
      else if (type == "error") kind = Type::Error;
      else if (type != "info") throw std::invalid_argument("unknown dialog type");
      auto result = std::make_unique<DialogWidget>(required(node, "title"), kind);
      result->set_message(property<std::string>(node, "message"));
      result->set_alert_role(kind == Type::Warning || kind == Type::Error);
      return result;
    }},
    {"desktop-virtual-list", {{"row-height", Prop::Number}}, {}, [](const Node& node) {
      auto result = std::make_unique<VirtualizedListWidget>();
      result->set_row_height(row_height(node));
      return result;
    }},
    {"desktop-splitter", {{"orientation", Prop::String}, {"target", Prop::String}}, {},
     [](const Node& node) {
       using Splitter = SplitterWidget;
       auto axis = property<std::string>(node, "orientation", "horizontal");
       auto target = property<std::string>(node, "target", "previous");
       if ((axis != "horizontal" && axis != "vertical") || (target != "previous" && target != "next"))
         throw std::invalid_argument("invalid desktop splitter orientation or target");
       return std::make_unique<Splitter>(
           axis == "horizontal" ? Splitter::Orientation::Horizontal : Splitter::Orientation::Vertical,
           target == "previous" ? Splitter::ResizeTarget::Previous : Splitter::ResizeTarget::Next);
    }}
  };

  for (const auto& entry : entries) {
    if (registry.contains(entry.tag))
      return {WidgetRegistryErrorCode::DuplicateTag, "already registered: " + entry.tag};
  }
  for (const auto& entry : entries) {
    UiNodeDescriptor descriptor{entry.factory ? UiNodeKind::Widget : UiNodeKind::Container,
                                entry.children.empty() ? UiContentModel::Empty : UiContentModel::Children};
    descriptor.properties = entry.props;
    descriptor.allowed_child_tags = entry.children;
    descriptor.consumes_children_as_model = entry.factory && !entry.children.empty();
    auto error = entry.factory ? registry.register_widget(entry.tag, entry.factory, descriptor)
                               : registry.register_element(entry.tag, descriptor);
    if (error) return error;
  }
  return {};
}

} // namespace gUIkits::components
