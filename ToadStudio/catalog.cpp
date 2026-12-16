#include "project.h"

#include <algorithm>

namespace toadstudio {

const char *catalog_name(Catalog kit) {
  switch (kit) {
  case Catalog::Daisy: return "DaisyUI";
  case Catalog::Shadcn: return "shadcn";
  default: return "Native";
  }
}

Catalog widget_catalog(Xml node) {
  const std::string_view name = node.attribute("kit").value();
  if (name == "daisy") return Catalog::Daisy;
  if (name == "shadcn") return Catalog::Shadcn;
  return Catalog::Native;
}

bool container_kind(std::string_view kind) {
  constexpr std::string_view containers[] = {
      "Panel", "Card", "SplitView", "Viewport", "Window", "GroupBox", "ScrollArea",
      "Tabs", "Accordion", "Collapsible", "Sidebar", "Drawer", "Dialog"};
  return std::find(std::begin(containers), std::end(containers), kind) != std::end(containers);
}

const std::vector<std::string> &theme_options(Catalog kit) {
  static const std::vector<std::string> daisy{"dark", "light", "nord", "cupcake", "forest",
                                              "synthwave", "cyberpunk", "dracula", "business"};
  static const std::vector<std::string> shadcn{"dark", "light"}, none;
  return kit == Catalog::Daisy ? daisy : kit == Catalog::Shadcn ? shadcn : none;
}

std::string document_theme(Xml root, Catalog kit) {
  const auto attr = kit == Catalog::Daisy ? "daisyTheme" : "shadcnTheme";
  return root.attribute(attr).as_string("dark");
}

const std::vector<std::string> &variant_options(Catalog kit, std::string_view kind) {
  static const std::vector<std::string> none;
  static const std::vector<std::string> daisy_buttons{
      "primary", "secondary", "accent", "ghost", "neutral", "success", "warning", "error", "link"};
  static const std::vector<std::string> shadcn_buttons{
      "default", "secondary", "outline", "ghost", "destructive", "link"};
  static const std::vector<std::string> daisy_status{"info", "success", "warning", "error"};
  static const std::vector<std::string> shadcn_badges{"default", "secondary", "destructive"};
  static const std::vector<std::string> shadcn_alerts{"default", "destructive"};
  if (kit == Catalog::Native) return none;
  if (kind == "Button") return kit == Catalog::Daisy ? daisy_buttons : shadcn_buttons;
  if (kind == "Badge") return kit == Catalog::Daisy ? daisy_status : shadcn_badges;
  if (kind == "Alert") return kit == Catalog::Daisy ? daisy_status : shadcn_alerts;
  return none;
}

// Derive palette entries at load time so saved projects keep their original custom blocks.
Json make_catalog(const Json &palette, Catalog kit) {
  Json groups = Json::array();
  const bool native = kit == Catalog::Native;
  const auto group = [&](const char *id, const char *title) {
    groups.push_back({{"id", id}, {"title", title}, {"items", Json::array()}});
  };
  const auto entry_for = [&](const char *kind, const char *label, const char *type, const char *tw,
                             Json props = Json::object()) {
    Json entry = {{"kind", kind}, {"label", label}, {"className", type},
                  {"tw", tw}, {"props", std::move(props)}};
    if (std::string_view(kind) == "PanelRow") entry["desc"] = "Flex Row";
    if (std::string_view(kind) == "PanelCol") entry["desc"] = "Flex Column";
    if (!native) {
      entry["kit"] = kit == Catalog::Daisy ? "daisy" : "shadcn";
      const auto &options = variant_options(kit, type);
      if (!options.empty()) entry["variant"] = options.front();
      if (std::string_view(type) == "Button") entry["size"] = "md";
    }
    return entry;
  };
  const auto add = [&](const char *kind, const char *label, const char *type, const char *tw,
                       Json props = Json::object()) {
    groups.back()["items"].push_back(entry_for(kind, label, type, tw, std::move(props)));
  };
  group("containers", "Containers");
  add("Panel", "Panel", "Panel", "flex flex-col gap-2 p-3 rad-panel");
  add("Card", "Card", "Card", "flex flex-col gap-3 p-4 rad-panel", {{"title", "Card title"}});
  add("PanelRow", "Row", "Panel", "flex flex-row items-center gap-2 p-3 rad-panel");
  add("PanelCol", "Column", "Panel", "flex flex-col gap-2 p-3 rad-panel");
  add("Grid", "Grid", "Panel", "grid grid-cols-2 gap-3 p-3 rad-panel");
  add("SplitView", "Splitter", "SplitView", "flex flex-row gap-2 p-3 rad-panel");
  add("Tabs", "Tabs", "Tabs", "flex flex-col gap-2 rad-panel");
  add("ScrollArea", "Scroll area", "ScrollArea", "flex flex-col gap-2 p-3 rad-scroll");
  add("Accordion", "Accordion", "Accordion", "flex flex-col gap-2 rad-panel");
  add("Collapsible", "Collapsible", "Collapsible", "flex flex-col gap-2 rad-panel",
      {{"title", "Details"}, {"open", "true"}});
  add("Drawer", "Drawer", "Drawer", "flex flex-col gap-3 p-4 rad-panel", {{"title", "Drawer"}});
  add("Dialog", "Dialog", "Dialog", "flex flex-col gap-3 p-4 rad-panel", {{"title", "Dialog"}});
  add("Sidebar", "Sidebar", "Sidebar", "flex flex-col gap-2 p-3 rad-sidebar");
  add("GroupBox", "Group box", "GroupBox", "flex flex-col gap-2 p-3 rad-panel", {{"title", "Group"}});

  if (native) {
    // Avoid duplicating built-ins while keeping project-defined palette entries.
    for (auto section : palette) {
      auto &items = section.at("items");
      for (auto it = items.begin(); it != items.end();) {
        const auto kind = it->value("kind", "");
        if (kind == "PanelRow" || kind == "PanelCol" || kind == "SplitView" || kind == "Card")
          it = items.erase(it);
        else ++it;
      }
      if (!items.empty()) groups.push_back(std::move(section));
    }
    return groups;
  }

  group("inputs", "Inputs");
  add("Button", "Button", "Button", "", {{"text", "Button"}});
  add("Input", "Input", "Input", "", {{"placeholder", "Enter text"}});
  add("Checkbox", "Checkbox", "Checkbox", "", {{"text", "Checkbox"}, {"checked", "false"}});
  add("Switch", "Switch", "Switch", "", {{"text", "Switch"}, {"checked", "true"}});
  add("Slider", "Slider", "Slider", "w-[260px] h-[56px]",
      {{"text", "Volume"}, {"min", "0"}, {"max", "100"}, {"value", "50"}, {"step", "1"},
       {"showValue", "true"}});
  add("Select", "Select", "Select", "", {{"text", "One"}, {"options", "One,Two,Three"}});
  group("display", "Display & feedback");
  add("Label", "Label", "Label", "", {{"text", "Label"}});
  add("Badge", "Badge", "Badge", "", {{"text", "New"}});
  add("Alert", "Alert", "Alert", "", {{"text", "Changes saved"}});
  add("Progress", "Progress", "Progress", "", {{"value", "0.6"}});
  // Block children use the same defaults as single widgets. Insertion expands
  // them to regular project nodes so each can be edited or moved independently.
  group("composites", "Blocks");
  const auto block = [&](Json root, Json children) {
    root["desc"] = std::to_string(children.size() + 1) + " widgets";
    root["children"] = std::move(children);
    groups.back()["items"].push_back(std::move(root));
  };
  const auto part = [&](const char *type, const char *tw, Json props) {
    return entry_for(type, type, type, tw, std::move(props));
  };
  block(entry_for("SettingRow", "Setting row", "Panel",
                  "flex flex-row items-center justify-between gap-3 p-3 rad-panel"),
        {part("Label", "flex-1", {{"text", "Background music"}}),
         part("Switch", "w-[52px]", {{"checked", "true"}})});
  block(entry_for("SectionHeader", "Section header", "Panel",
                  "flex flex-row items-center gap-3 p-3 rad-panel"),
        {part("Label", "flex-1 font-bold", {{"text", "Audio settings"}}),
         part("Badge", "w-[84px]", {{"text", "New"}})});
  block(entry_for("SignInForm", "Sign-in form", "Card", "flex flex-col gap-3 p-4 rad-panel",
                  {{"title", "Sign in"}}),
        {part("Input", "w-full", {{"placeholder", "Email address"}}),
         part("Input", "w-full", {{"placeholder", "Password"}, {"password", "true"}}),
         part("Button", "w-full", {{"text", "Continue"}})});
  block(entry_for("LoadingState", "Loading state", "Card", "flex flex-col gap-2 p-4 rad-panel",
                  {{"title", "Loading assets"}}),
        {part("Progress", "w-full", {{"value", "0.6"}}),
         part("Label", "", {{"text", "60% complete"}})});
  auto cancel = part("Button", "w-[100px]", {{"text", "Cancel"}});
  cancel["variant"] = "ghost";
  block(entry_for("ActionRow", "Action row", "Panel",
                  "flex flex-row items-center justify-end gap-2 p-3 rad-panel"),
        {std::move(cancel), part("Button", "w-[140px]", {{"text", "Save changes"}})});
  return groups;
}

} // namespace toadstudio
