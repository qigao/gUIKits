#include "preview.h"

#include <gUIkits/box_mutation_host.h>
#include <gUIkits/controller_toad.h>
#include <gUIkits/daisyui.h>
#include <gUIkits/shadcn.h>
#include <gUIkits/ui_xml.h>
#include <gUIkits/render_manager.h>
#include <gUIkits/widgets/tabs_widget.h>
#include <gUIkits/widgets/splitter_widget.h>
#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/widgets/checkbox_widget.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/slider_widget.h>
#include <gUIkits/widgets/select_widget.h>
#include <gUIkits/widgets/switch_widget.h>
#include <gUIkits/widgets/table_widget.h>
#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace toadstudio {
namespace {
using namespace gUIkits;

constexpr auto css = R"(
#rad_preview_root {
  width: 100%; height: 100%; display: flex; flex-direction: column;
  padding: 16px; gap: 10px; overflow: auto;
  background-color: #101827; color: #e2e8f0; font-family: studio-cjk;
}
#rad_preview_root, #rad_preview_root * { box-sizing: border-box; }
#rad_preview_root.rad-game { padding: 0; }
.items-start { align-items: flex-start; }
.items-center { align-items: center; }
.items-end { align-items: flex-end; }
.items-stretch { align-items: stretch; }
.justify-start { justify-content: flex-start; }
.justify-center { justify-content: center; }
.justify-end { justify-content: flex-end; }
.justify-between { justify-content: space-between; }
.rad-game .bg-gray-900 { background-color: #141922; }
.rad-game .text-2xl { font-size: 28px; }
.rad-game .font-bold { font-weight: 700; }
.rad-game .text-emerald-400 { color: #2de4b2; }
.rad-game .text-slate-400 { color: #94a3b8; }
.rad-game .text-slate-200 { color: #e2e8f0; }
.rad-game .rad-gradient { color: transparent; }
.rad-game checkbox.rad-plain { --checkbox-bg: #222831; --checkbox-border: #48515d; --checkbox-bg-checked: #13e6b1; }
.rad-game switch.rad-plain { --switch-width: 40; --switch-height: 22; --switch-bg-off: #343a44; --switch-bg-on: #13e6b1; --switch-thumb: #fafafa; }
.rad-preview-control { min-height: 26px; flex-shrink: 0; }
.rad-document { width: 100%; height: 100%; display: flex; flex-direction: column; gap: 10px; }
.rad-panel, .rad-page, .rad-scroll, .rad-sidebar {
  border: 1px solid #475569; border-radius: 8px; min-height: 62px; flex-shrink: 0;
}
.rad-scroll { height: 148px; overflow: auto; }
.rad-sidebar { width: 218px; min-height: 180px; }
.rad-tabbar, .rad-trigger { height: 36px; flex-shrink: 0; }
.rad-split > .rad-page { width: 45%; }
.rad-split > .rad-page:last-child { flex: 1; }
.rad-divider { width: 6px; min-height: 60px; flex-shrink: 0; }
.rad-overlay {
  position: absolute; top: 0; left: 0; width: 100%; height: 100%; z-index: 100;
  background-color: rgba(0,0,0,0.56); align-items: center; justify-content: center;
}
.rad-overlay > .rad-dialog { width: 65%; background-color: #1e293b; }
.rad-overlay > .rad-drawer { height: 100%; width: 40%; margin-right: auto; background-color: #1e293b; }
.rad-hidden, .rad-tabset > [data-state="inactive"] { display: none; }
.daisy-ui .btn-sm { height: 32px; padding: 0 10px; font-size: 13px; }
.daisy-ui .btn-lg { height: 44px; padding: 0 18px; }
.daisy-ui .rad-daisy { border-color: var(--daisy-border); }
.shadcn-ui .rad-shadcn { border-color: var(--border); }
.rad-slider { flex-direction: column; }
.rad-slider > label { height: 20px; }
.rad-slider > slider { width: 100%; flex: 1; --thumb-size: 16; }
.rad-native > slider > [part="track"] { background-color: #343a44; height: 6px; border-radius: 3px; }
.rad-native > slider > [part="fill"] { background-color: #13e6b1; height: 6px; border-radius: 3px; }
.rad-native > slider > [part="thumb"] { background-color: #ffffff; width: 16px; height: 16px; border-radius: 8px; }
.rad-value { --show-value: true; }
.rad-preview-table { width: 100%; min-height: 260px; }
.rad-preview-chart { width: 100%; min-height: 240px; --chart-axis-color: #94a3b8; }
#rad_preview_status { min-height: 25px; color: #93c5fd; }
)";

const std::string &preview_stylesheet() {
  static const std::string stylesheet = [] {
    std::string rules(css);
    // The design surface accepts these numeric grid utilities.
    for (int i = 1; i <= max_grid_columns; ++i) {
      const auto count = std::to_string(i);
      rules += ".grid-cols-" + count + " { grid-template-columns: repeat(" + count +
               ", minmax(0, 1fr)); }\n";
      rules += ".col-span-" + count + " { grid-column: span " + count + "; }\n";
    }
    return rules;
  }();
  return stylesheet;
}

struct Control {
  std::string id, kind, text, text_binding, value_binding, action, document, options_source;
  bool native_markup = false;
};
struct Link {
  std::string sender, signal, target, owner;
  SlotCall slot;
  ScriptExportHandle export_handle;
};
struct Page {
  std::string name, xml, rules;
  bool design = false, daisy = false, shadcn = false;
  struct Tabs {
    std::string bar;
    std::vector<std::string> panels;
    int active = 0;
  };
  struct Disclosure {
    std::string trigger, body, group, close;
    bool open;
  };
  std::vector<Tabs> tabs;
  std::vector<Disclosure> panels;
  std::string stylesheet() const {
    auto result = preview_stylesheet() + rules;
    if (daisy) result = daisyui_stylesheet(result);
    if (shadcn) result = shadcn_stylesheet(result);
    return result;
  }
  std::vector<Control> controls;
  std::vector<Link> links;
  std::map<std::string, std::unique_ptr<IScriptModule>, std::less<>> controllers;
  std::map<std::string, std::shared_ptr<const gChart::Option>, std::less<>> charts;
  struct Timer {
    std::string sender;
    std::chrono::milliseconds interval;
    Clock::time_point next;
  };
  std::vector<Timer> timers;
  struct Shortcut {
    KeyCode key = KeyCode::Unknown;
    int modifiers = 0;
    std::string sender;
  };
  std::vector<Shortcut> shortcuts;
};

Page::Shortcut shortcut(std::string_view value, const std::string &sender) {
  Page::Shortcut result;
  result.sender = sender;
  auto plus = value.find('+');
  while (plus != std::string_view::npos) {
    const auto token = value.substr(0, plus);
    if (token == "Ctrl") result.modifiers |= static_cast<int>(KeyMod::Control);
    else if (token == "Shift") result.modifiers |= static_cast<int>(KeyMod::Shift);
    else if (token == "Alt") result.modifiers |= static_cast<int>(KeyMod::Alt);
    else return result;
    value.remove_prefix(plus + 1);
    plus = value.find('+');
  }
  if (value.size() == 1 && value.front() >= 'A' && value.front() <= 'Z')
    result.key = static_cast<KeyCode>(static_cast<int>(KeyCode::A) + value.front() - 'A');
  else if (value.size() > 1 && value.front() == 'F') {
    int number = 0;
    const auto parsed = std::from_chars(value.data() + 1, value.data() + value.size(), number);
    if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() &&
        number >= 1 && number <= 12)
      result.key = static_cast<KeyCode>(static_cast<int>(KeyCode::F1) + number - 1);
  }
  return result;
}

const char *tag(std::string_view kind) {
  if (kind == "Button") return "button";
  if (kind == "Input") return "input";
  if (kind == "Select") return "select";
  if (kind == "Checkbox") return "checkbox";
  if (kind == "Slider") return "slider";
  if (kind == "Switch") return "switch";
  if (kind == "Badge" || kind == "StatusBadge") return "badge";
  if (kind == "Label") return "label";
  if (kind == "DataTable") return "table";
  if (kind == "Chart") return "chart";
  if (kind == "Progress") return "progress";
  if (kind == "Alert") return "label";
  if (kind == "StatCard" || container_kind(kind)) return "div";
  throw std::runtime_error("No native preview widget for " + std::string(kind));
}

void append_page(Page &page, const Project &project, Xml parent, const std::string &document,
                 const std::string &scope, unsigned depth);

WidgetRegistry preview_registry() {
  auto registry = WidgetRegistry::builtins();
  const auto error = registry.register_widget("splitter", [](const UiNodeDefinition &) {
    return std::make_unique<SplitterWidget>();
  }, UiContentModel::Empty);
  if (error) throw std::runtime_error(error.message);
  return registry;
}

// The designer supports arbitrary pixel sizes in addition to the bundled utilities.
std::string layout_classes(Page &page, Xml source) {
  std::string classes(widget_classes(source)), rule;
  std::istringstream in(classes);
  for (std::string token; in >> token;) {
    const auto dash = token.find('-');
    if (dash == std::string::npos) continue;
    const auto key = token.substr(0, dash);
    std::string_view value(token);
    value.remove_prefix(dash + 1);
    const bool pixels = value.size() > 4 && value.front() == '[' && value.substr(value.size()-3) == "px]";
    if (pixels) value = value.substr(1, value.size() - 4);
    int n = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), n);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || n < 0 || n > 16384)
      continue;
    const auto property = key == "w" ? "width" : key == "h" ? "height" :
                          key == "gap" ? "gap" : key == "p" ? "padding" : nullptr;
    if (property) rule += std::string(property) + ":" + std::to_string(pixels ? n : n * 4) + "px;";
  }
  const auto offset = widget_offset(source);
  if (offset.x || offset.y)
    rule += "translate:" + std::to_string(offset.x) + "px " + std::to_string(offset.y) + "px;";
  if (!rule.empty()) {
    const auto name = "rad-size-" + std::to_string(page.rules.size());
    page.rules += "#rad_preview_root ." + name + "{" + rule + "}\n";
    classes += " " + name;
  }
  return classes;
}

void decorate(Xml element, Xml source, std::string_view kind) {
  const auto kit = widget_catalog(source);
  if (kit == Catalog::Native) return;
  const auto &options = variant_options(kit, kind);
  const std::string variant = source.attribute("variant").value();
  const std::string size = source.attribute("size").value();
  const bool valid = std::find(options.begin(), options.end(), variant) != options.end();
  if (kit == Catalog::Daisy) {
    std::string base = kind == "Button" ? "btn" : kind == "Switch" ? "toggle" :
        kind == "Slider" ? "range" : kind == "Card" || kind == "Dialog" ? "card" :
        kind == "Alert" ? "alert" : kind == "GroupBox" ? "fieldset" :
        kind == "Drawer" ? "drawer-side" : container_kind(kind) ? "rad-daisy" : tag(kind);
    auto classes = std::string(element.attribute("class").value()) + " " + base;
    if (valid) classes += " " + base + "-" + variant;
    if (kind == "Button" && (size == "sm" || size == "lg")) classes += " btn-" + size;
    element.attribute("class") = classes.c_str();
  } else {
    const auto slot = kind == "Card" ? "card" : kind == "Alert" ? "alert" :
        kind == "ScrollArea" ? "scroll-area" : kind == "Dialog" ? "dialog-content" :
        kind == "Accordion" ? "accordion" : container_kind(kind) ? "group" : tag(kind);
    element.append_attribute("data-slot") = slot;
    if (valid) element.append_attribute("data-shadcn-variant") = variant.c_str();
    if (kind == "Button") element.append_attribute("data-shadcn-size") = size.c_str();
    if (container_kind(kind))
      element.attribute("class") = (std::string(element.attribute("class").value()) + " rad-shadcn").c_str();
  }
}

Xml trigger(Xml parent, Xml source, const std::string &id, const std::string &caption) {
  auto button = parent.append_child("button");
  button.append_attribute("id") = id.c_str();
  button.append_attribute("class") = "rad-trigger";
  button.append_attribute("tabindex") = "0";
  decorate(button, source, "Button");
  button.text() = caption.c_str();
  return button;
}

void lower_widget(Page &page, const Project &project, Xml parent, Xml source,
                  const std::string &document, const std::string &scope, unsigned depth) {
  const std::string id = source.attribute("id").value();
  const bool native = native_widget(source);
  Control control{id.empty() ? id : scope + id, std::string(widget_kind(source)),
                  prop(source, "text"), binding_value(source, "text"),
                  binding_value(source, "value"), prop(source, "action"), document,
                  prop(source, "optionsFrom"), native};
  const auto &kind = control.kind;
  const bool overlay = !native && (kind == "Dialog" || kind == "Drawer");
  if (overlay && !page.design) {
    trigger(parent, source, control.id + "__show", prop(source, "title"));
    parent = parent.append_child("div");
    parent.append_attribute("id") = (control.id + "__overlay").c_str();
    parent.append_attribute("class") = "rad-overlay";
    page.panels.push_back({control.id + "__show", control.id + "__overlay", {},
                           control.id + "__close", false});
  }
  auto element = parent.append_child(native ? source.name() : tag(control.kind));
  if (!control.id.empty()) element.append_attribute("id") = control.id.c_str();
  auto classes = layout_classes(page, source) +
      (control.kind == "DataTable" ? " rad-preview-table" :
       control.kind == "Chart" ? " rad-preview-chart" :
       container(source) ? "" : " rad-preview-control");
  if (!native && widget_catalog(source) == Catalog::Native) classes += " rad-plain";
  if (page.design && kind == "Label" && prop(project.root(document), "canvas") == "constellation" &&
      classes.find("text-2xl") != std::string::npos && classes.find("font-bold") != std::string::npos)
    classes += " rad-gradient";
  if (kind == "Tabs") classes += " rad-tabset";
  const bool split = kind == "SplitView" && classes.find("flex-row") != std::string::npos;
  if (split) classes += " rad-split";
  if (overlay) classes += kind == "Drawer" ? " rad-drawer" : " rad-dialog";
  element.append_attribute("class") = classes.c_str();
  if (!native && control.kind == "Slider") {
    auto wrapper = parent.insert_child_before("div", element);
    wrapper.append_attribute("class") = (classes + (widget_catalog(source) == Catalog::Native ? " rad-slider rad-native" : " rad-slider")).c_str();
    if (!control.text.empty()) wrapper.append_child("label").text() = control.text.c_str();
    element = wrapper.append_move(element);
    element.attribute("class") = prop(source, "showValue") == "false" ? "" : "rad-value";
  }
  if (!native) decorate(element, source, kind);
  if (widget_catalog(source.parent()) == Catalog::Shadcn && !element.attribute("data-slot")) {
    if (widget_kind(source.parent()) == "Tabs") element.append_attribute("data-slot") = "tabs-content";
    if (widget_kind(source.parent()) == "Accordion") element.append_attribute("data-slot") = "accordion-content";
  }
  if (native) {
    for (auto attribute : source.attributes()) {
      const std::string_view name = attribute.name();
      if (name == "id" || name == "class" || name == "offsetX" || name == "offsetY") continue;
      std::string value = attribute.value();
      if (!scope.empty() &&
          (name == "for" || name == "aria-labelledby" || name == "aria-describedby" ||
           name == "aria-controls" || name == "aria-owns")) {
        std::istringstream refs(value);
        value.clear();
        for (std::string ref; refs >> ref;) {
          if (!value.empty()) value += ' ';
          value += scope + ref;
        }
      }
      element.append_attribute(attribute.name()) = value.c_str();
    }
  } else if (control.kind == "Chart") {
    const auto spec = prop(source, "spec");
    std::string error;
    gChart::Option parsed;
    if (spec.size() > 16 * 1024 || !gChart::parse_option(spec, parsed, error)) {
      throw std::runtime_error(control.id + ": " + (error.empty() ? "Invalid chart specification" : error));
    }
    auto chart = std::make_shared<gChart::Option>(std::move(parsed));
    element.append_attribute("spec") = control.id.c_str();
    element.append_attribute("attr:role") = "img";
    std::string title;
    if (chart->contains("title") && (*chart)["title"].is_object()) {
      title = (*chart)["title"].value("text", std::string{});
    }
    const auto label = title.empty() ? control.id : title;
    element.append_attribute("attr:aria-label") = label.c_str();
    page.charts.emplace(control.id, std::move(chart));
  } else if (kind == "Progress") {
    element.append_attribute("value") = prop(source, "value").c_str();
  } else if (kind == "Select") {
    std::istringstream items(prop(source, "options"));
    for (std::string option; std::getline(items, option, ',');)
      element.append_child("option").text() = option.c_str();
  } else if (control.kind == "Input") {
    element.append_attribute("placeholder") = prop(source, "placeholder").c_str();
    element.append_attribute("value") = prop(source, "value").c_str();
    for (const auto *key : {"type", "password", "readonly", "disabled"}) {
      const auto value = prop(source, key);
      if (!value.empty()) element.append_attribute(key) = value.c_str();
    }
  } else if (control.kind == "Slider") {
    element.append_attribute("attr:aria-label") = control.text.c_str();
    for (const auto *key : {"min", "max", "value", "step"}) {
      const auto value = prop(source, key);
      if (!value.empty()) element.append_attribute(key) = value.c_str();
    }
  } else if (control.kind == "Switch" || control.kind == "Checkbox") {
    element.text() = control.text.c_str();
    element.append_attribute("checked") = (prop(source, "checked") == "true") ? "true" : "false";
  } else if (kind == "Card" || kind == "StatCard" || kind == "GroupBox" || overlay) {
    const auto title = prop(source, "title");
    const auto value = prop(source, "value");
    if (!title.empty()) {
      auto label = element.append_child("label");
      label.text() = title.c_str();
      if (widget_catalog(source) == Catalog::Shadcn) label.append_attribute("data-slot") = "card-title";
    }
    if (overlay && !page.design) trigger(element, source, control.id + "__close", "Close");
    if (!value.empty()) element.append_child("label").text() = value.c_str();
  } else if (control.kind == "Button" || control.kind == "Label" ||
             kind == "Badge" || kind == "StatusBadge" || kind == "Alert") {
    element.text() = control.text.c_str();
  }
  const auto host = control.id;
  if (!host.empty()) page.controls.push_back(control);
  auto selected_inside = [&](Xml node) {
    if (!page.design || project.state.selection.doc != document) return false;
    for (auto sel = project.selected(); sel; sel = sel.parent())
      if (sel == node) return true;
    return false;
  };
  Page::Tabs tabs{host + "__bar"};
  Xml bar;
  if (!native && kind == "Tabs") {
    bar = element.append_child("tabs");
    bar.append_attribute("id") = tabs.bar.c_str();
    bar.append_attribute("class") = widget_catalog(source) == Catalog::Daisy ? "rad-tabbar tabs" : "rad-tabbar";
    bar.append_attribute("tabindex") = "0";
    if (widget_catalog(source) == Catalog::Shadcn) bar.append_attribute("data-slot") = "tabs";
  }
  if (!native && kind == "Collapsible") {
    trigger(element, source, host + "__toggle", prop(source, "title"));
    element = element.append_child("div");
    element.append_attribute("id") = (host + "__body").c_str();
    element.append_attribute("class") = "flex flex-col gap-2 p-3 rad-page";
    page.panels.push_back({host + "__toggle", host + "__body", {}, {},
                           prop(source, "open") != "false" || (selected_inside(source) && project.selected() != source)});
  }
  const auto active = bar || kind == "Accordion"
      ? project.active_page(source, page.design && project.state.selection.doc == document) : Xml{};
  int index = 0;
  for (auto child : source.children()) {
    if (visual_widget(child)) {
      const auto panel = scope + child.attribute("id").value();
      auto title = prop(child, "title");
      if (title.empty()) title = child.attribute("id").value();
      if (bar) {
        auto tab = bar.append_child("tab");
        tab.append_attribute("id") = (panel + "__tab").c_str();
        tab.append_attribute("title") = title.c_str();
        tabs.panels.push_back(panel);
        if (child == active) tabs.active = index;
      } else if (!native && kind == "Accordion") {
        auto header = trigger(element, source, panel + "__toggle", title);
        if (widget_catalog(source) == Catalog::Shadcn) header.attribute("data-slot") = "accordion-trigger";
        page.panels.push_back({panel + "__toggle", panel, host, {}, child == active});
      } else if (!native && split && index > 0) {
        element.append_child("splitter").append_attribute("class") = "rad-divider";
      }
      ++index;
      lower_widget(page, project, element, child, document, scope, depth);
    }
    else if (native && (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata ||
                         (std::string_view(source.name()) == "select" &&
                          std::string_view(child.name()) == "option")))
      element.append_copy(child);
  }
  if (bar) page.tabs.push_back(std::move(tabs));
  if (widget_kind(source) != "Viewport") return;
  for (const auto &[name, manifest] : project.docs) {
    if (!manifest.error.empty()) continue;
    const auto window = project.root(name).child("windows")
        .find_child_by_attribute("window", "src", document.c_str());
    const auto viewport = window.find_child_by_attribute("viewport", "id", id.c_str());
    const auto initial = viewport.find_child_by_attribute(
        "page", "id", viewport.attribute("default").value());
    if (initial) {
      append_page(page, project, element, initial.attribute("src").value(),
                  scope + id + "__", depth + 1);
      break;
    }
  }
}

ScriptExportHandle resolve(Page &page, const Project &project, const Link &link) {
  const auto script = project.controllers.find(link.owner);
  if (script != project.controllers.end() && !script->second.empty()) {
    auto &module = page.controllers[link.owner];
    if (!module) {
      auto compiled = create_toad_controller_module(script->second, link.owner);
      if (!compiled) throw std::runtime_error(compiled.error.message);
      module = std::move(compiled.module);
    }
    const auto result = module->resolve_export(link.slot.name, ScriptCallbackKind::Event);
    if (!result) throw std::runtime_error(result.error.message);
    if (result.handle) return *result.handle;
  }
  if ((link.owner == user_page && link.slot.name == "handleManualSync") ||
      (link.owner == "AuthStore.dm.xml" && link.slot.name == "logout")) return {};
  throw std::runtime_error("Controller export not found: " + link.slot.name);
}

void append_page(Page &page, const Project &project, Xml parent, const std::string &document,
                 const std::string &scope, unsigned depth) {
  if (depth > 8) throw std::runtime_error("Nested preview viewports exceed the depth limit");
  const auto found = project.docs.find(document);
  if (found == project.docs.end() || (!page.design && !found->second.error.empty()))
    throw std::runtime_error("Fix the page XML before previewing " + document);
  const auto root = project.root(document);
  if (std::string_view(root.name()) != "ui")
    throw std::runtime_error("Select a visual .ui.xml document");
  for (auto kit : {Catalog::Daisy, Catalog::Shadcn}) {
    if (!root.find_node([kit](Xml node) { return widget_catalog(node) == kit; })) continue;
    const bool daisy = kit == Catalog::Daisy;
    (daisy ? page.daisy : page.shadcn) = true;
    parent = parent.append_child("div");
    parent.append_attribute("class") = daisy ? "rad-document daisy-ui" : "rad-document shadcn-ui";
    parent.append_attribute("data-theme") = document_theme(root, kit).c_str();
  }
  for (auto child : widgets(root))
    lower_widget(page, project, parent, child, document, scope, depth);
  if (page.design) return;
  for (auto source : root.child("connections").children("connection")) {
    const std::string receiver = source.attribute("receiver").value();
    Link link{scope + source.attribute("sender").value(), source.attribute("signal").value(),
              receiver, document, parse_slot(source.attribute("slot").value()), {}};
    if (receiver == "$controller") link.export_handle = resolve(page, project, link);
    else if (!receiver.empty() && receiver.front() != '$') link.target = scope + receiver;
    if (link.signal == "onTick" && std::none_of(page.timers.begin(), page.timers.end(),
            [&](const Page::Timer &timer) { return timer.sender == link.sender; })) {
      const auto timer = project.node(document, source.attribute("sender").value());
      if (prop(timer, "enabled") != "false") {
        const auto value = prop(timer, "interval");
        int interval = 1000;
        if (!value.empty()) {
          const auto parsed = std::from_chars(value.data(), value.data() + value.size(), interval);
          if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || interval <= 0)
            throw std::runtime_error("Invalid interval on Timer " + link.sender);
        }
        page.timers.push_back({link.sender, std::chrono::milliseconds(interval), {}});
      }
    }
    page.links.push_back(std::move(link));
  }
}

Page lower(const Project &project, std::string document, bool design = false) {
  Page page;
  page.design = design;
  page.name = std::move(document);
  pugi::xml_document xml;
  auto ui = xml.append_child("ui");
  ui.append_attribute("name") = "RadPreview";
  ui.append_attribute("xmlns:attr") = "urn:guikits:attribute";
  auto main = ui.append_child("main");
  main.append_attribute("id") = "rad_preview_root";
  main.append_attribute("tabindex") = "0";
  if (prop(project.root(page.name), "canvas") == "constellation")
    main.append_attribute("class") = "rad-game";
  append_page(page, project, main, page.name, {}, 0);
  if (!design) {
    auto status = main.append_child("label");
    status.append_attribute("id") = "rad_preview_status";
    status.append_attribute("role") = "status";
    status.text() = "运行预览";
    for (const auto &control : page.controls) {
      if (control.action.empty()) continue;
      auto action = project.node(control.document, control.action);
      auto owner = control.document;
      if (!action) {
        for (const auto &[name, doc] : project.docs) {
          const auto candidate = project.node(name, control.action);
          if (!doc.error.empty() || std::string_view(candidate.name()) != "action") continue;
          if (action) throw std::runtime_error("Ambiguous Action: " + control.action);
          action = candidate;
          owner = name;
        }
      }
      if (std::string_view(action.name()) != "action")
        throw std::runtime_error("Unknown Action: " + control.action);
      const auto key = shortcut(prop(action, "shortcut"), control.id);
      if (key.key != KeyCode::Unknown &&
          std::none_of(page.shortcuts.begin(), page.shortcuts.end(), [&](const auto &existing) {
            return existing.key == key.key && existing.modifiers == key.modifiers;
          })) page.shortcuts.push_back(key);
      if (std::any_of(page.links.begin(), page.links.end(), [&](const Link &link) {
            return link.sender == control.id && link.signal == "onClick";
          })) continue;
      Link link{control.id, "onClick", "$controller", owner, parse_slot(prop(action, "slot")), {}};
      link.export_handle = resolve(page, project, link);
      page.links.push_back(std::move(link));
    }
  }
  std::ostringstream out;
  xml.save(out, "  ", pugi::format_no_declaration, pugi::encoding_utf8);
  page.xml = out.str();
  return page;
}

void set_panel(Box &box, const Page::Disclosure &panel, bool open) {
  auto *body = box.get_by_id(panel.body);
  body->set_visible(open);
  if (open) body->remove_class("rad-hidden");
  else body->add_class("rad-hidden");
  box.get_by_id(panel.trigger)->set_attribute("aria-expanded", open ? "true" : "false");
  if (!panel.close.empty() && (open || box.focused_element()))
    box.set_focus(box.get_by_id(open ? panel.close : panel.trigger));
}

void bind_containers(Box &box, const Page &page) {
  for (const auto &tabs : page.tabs) {
    auto *bar = box.get_by_id(tabs.bar)->widget_as<TabsWidget>();
    for (int i = 0; i < static_cast<int>(tabs.panels.size()); ++i)
      bar->set_tab_page(i, box.get_by_id(tabs.panels[i]));
    if (!tabs.panels.empty()) bar->set_active_index(tabs.active);
  }
  for (const auto &panel : page.panels) {
    set_panel(box, panel, panel.open);
    if (page.design) continue;
    auto *button = box.get_by_id(panel.trigger);
    button->set_attribute("aria-controls", panel.body);
    button->on_click([&box, &page, panel] {
      const bool show = !box.get_by_id(panel.body)->visible();
      if (show && !panel.group.empty())
        for (const auto &peer : page.panels)
          if (peer.group == panel.group && peer.body != panel.body) set_panel(box, peer, false);
      set_panel(box, panel, show);
    });
    if (!panel.close.empty())
      box.get_by_id(panel.close)->on_click([&box, panel] { set_panel(box, panel, false); });
  }
}

} // namespace

struct DesignSurface::State {
  Page page;
  Box box{nullptr};
  std::uint64_t revision;
  Selection selected;
  float width, height;
  std::vector<RenderCommand> commands;
};

DesignSurface::DesignSurface() = default;
DesignSurface::~DesignSurface() = default;

Box &DesignSurface::draw(const Project &project, const std::string &doc,
                         float x, float y, float width, float height, float scale,
                         RenderCommandList &out) {
  const auto &selected = project.state.selection;
  if (!state_ || state_->revision != project.revision || state_->page.name != doc ||
      state_->selected.id != selected.id || state_->selected.doc != selected.doc ||
      state_->width != width || state_->height != height) {
    auto next = std::make_unique<State>();
    next->revision = project.revision;
    next->selected = selected;
    next->width = width;
    next->height = height;
    next->page = lower(project, doc, true);
    auto registry = preview_registry();
    const auto error = gChart::api::register_chart_widget(registry,
        [&charts = next->page.charts](std::string_view id) -> std::shared_ptr<const gChart::Option> {
          const auto found = charts.find(id);
          return found == charts.end() ? nullptr : found->second;
        });
    if (error) throw std::runtime_error(error.message);
    auto compiled = compile_ui_xml(next->page.xml, registry, {});
    if (!compiled) throw std::runtime_error(compiled.error.message);
    auto &box = next->box;
    box.load_css(next->page.stylesheet());
    box.set_viewport(width, height);
    auto mounted = UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    if (!mounted) throw std::runtime_error(mounted.error.message);
    bind_containers(box, next->page);
    box.update();
    if (auto *target = box.get_by_id(selected.id); target && selected.doc == doc) {
      constexpr float margin[4] = {0, 0, 0, 0};
      for (auto *parent = target->parent_elem(); parent; parent = parent->parent_elem())
        if (parent->scroll_descendant_into_view(target, margin, margin)) box.update();
    }
    RenderManager manager(nullptr);
    auto frame = manager.build_frame_commands({box.root(), {width, height, 1}}, out.capabilities());
    for (const auto &command : frame.commands()) {
      if (std::holds_alternative<BeginFrameCommand>(command) ||
          std::holds_alternative<EndFrameCommand>(command) ||
          std::holds_alternative<ClearCommand>(command)) continue;
      next->commands.push_back(command);
    }
    state_ = std::move(next);
  }
  out.save();
  out.push_transform_prefix(stun::graphics::make_translation(x, y) *
                            stun::graphics::make_scale(scale, scale));
  out.translate(x, y);
  out.scale(scale, scale);
  out.append_with_transform_prefix(state_->commands);
  out.pop_transform_prefix();
  out.restore();
  return state_->box;
}

struct Preview::State {
  Project &project;
  Fonts fonts;
  bool visible;
  Page page;
  const Page *loading_page = nullptr;
  std::unique_ptr<GCanvasWindowHost> host;
  std::string pending_page, parent_page;
  struct TableState {
    std::string filter, department;
    std::vector<std::size_t> rows;
  };
  std::map<std::string, TableState, std::less<>> tables;

  Box &box() { return host->application().box(); }
  Element *element(const std::string &id) { return box().get_by_id(id); }
  void status(const std::string &message) { element("rad_preview_status")->set_text(message); }

  void details() {
    if (project.state.selected_user >= project.users.size()) return;
    const auto &user = project.users[project.state.selected_user];
    for (const auto &control : page.controls) {
      if (control.text_binding.find("selectedRow?.name") != std::string::npos)
        element(control.id)->set_text("当前选中: " + user.name + " (" + user.id + ")");
      else if (control.text_binding.find("selectedRow?.dept") != std::string::npos)
        element(control.id)->set_text(user.dept + " · " + user.role);
    }
  }

  void rows(std::string_view only = {}) {
    for (auto &[id, state] : tables) {
      if (!only.empty() && id != only) continue;
      state.rows.clear();
      const auto query = fold(state.filter);
      for (std::size_t i = 0; i < project.users.size(); ++i) {
        const auto &user = project.users[i];
        if ((state.department.empty() || state.department == user.dept) &&
            contains(user.name + " " + user.id + " " + user.dept, query)) state.rows.push_back(i);
      }
      auto *table = element(id)->widget_as<TableWidget>();
      table->clear();
      for (auto i : state.rows) {
        const auto &u = project.users[i];
        table->add_row({u.id, u.name, u.dept, u.role, u.online ? "在线" : "离线"});
      }
      element(id)->mark_paint_dirty();
    }
    details();
  }

  void script(const Link &link, std::string_view signal, const std::string &value,
              const std::optional<UiActivatedItem>& item) {
    ScriptEventSnapshot event;
    if (auto *source = element(link.sender)) event.target = event.current_target = box().handle_for(*source);
    event.event = signal == "onClick" || item ? UiEventKind::Click : UiEventKind::TextInput;
    event.text = value;
    event.item = item;
    const auto result = page.controllers.at(link.owner)->call(
        link.export_handle, {ScriptCallbackKind::Event, &event});
    if (!result) { status(result.error.message); return; }
    if (!result.commands.commands().empty()) {
      status("当前工程未为预览注册应用服务");
      return;
    }
    BoxMutationHost mutations(box());
    UiMutationEngine engine(mutations);
    const auto applied = engine.apply(result.mutations);
    if (!applied) status(applied.error.message);
  }

  void route(const SlotCall &call) {
    const auto target = call.argument.substr(1, call.argument.size() - 2);
    for (const auto &[name, _] : project.docs) {
      if (target != project.root(name).attribute("class").value()) continue;
      if (call.name == "openModal") parent_page = page.name;
      pending_page = name;
      return;
    }
    status("Unknown page: " + target);
  }

  void close_modal(bool save) {
    if (parent_page.empty()) return;
    if (save) {
      std::string name, role;
      for (const auto &control : page.controls) {
        if (control.kind != "Input") continue;
        const auto &value = element(control.id)->widget_as<InputWidget>()->text_value();
        if (control.value_binding == "params.userName") name = value;
        if (control.value_binding == "params.userRole") role = value;
      }
      if (!project.save_user(std::move(name), std::move(role))) {
        status(project.state.notice);
        return;
      }
    }
    pending_page = std::exchange(parent_page, {});
  }

  void dispatch(const std::string &sender, std::string_view signal, std::string value = {},
                const std::optional<UiActivatedItem>& item = std::nullopt) {
    for (const auto &link : page.links) {
      if (link.sender != sender || link.signal != signal) continue;
      if (link.export_handle) script(link, signal, value, item);
      else if (link.target == "$router") route(link.slot);
      else if (link.target == "$modal") close_modal(link.slot.argument == "true");
      else if (link.slot.name == "logout") pending_page = "LoginWindow.ui.xml";
      else if (link.slot.name == "filter" || link.slot.name == "filterDepartment") {
        auto &table = tables.at(link.target);
        if (link.slot.name == "filter") table.filter = value;
        else table.department = value;
        rows(link.target);
      }
      else if (link.slot.name == "reload" || link.slot.name == "handleManualSync") {
        rows();
        status("本地数据已刷新");
      } else if (link.slot.name == "setText") {
        auto *target = element(link.target);
        if (auto *input = target->widget_as<InputWidget>()) input->set_text_value(value);
        else target->set_text(value);
      }
    }
  }

  void bind() {
    bind_containers(box(), page);
    // This preview hosts its own controller modules for each RAD document.
    box().set_framework_event_callback([this](Element& host, const Event& event) {
      if (event.type != EventType::Click || event.target != &host ||
          !page.charts.count(host.id())) return;
      if (const auto item = host.widget->activated_item(host, event)) {
        dispatch(host.id(), "onSelect(point)", {}, item);
      }
    });
    for (const auto &control : page.controls) {
      auto *host_element = element(control.id);
      const auto id = control.id;
      if (control.kind == "Button") {
        host_element->on_click([this, id] { dispatch(id, "onClick"); });
      } else if (auto *input = host_element->widget_as<InputWidget>()) {
        if (project.state.selected_user < project.users.size()) {
          const auto &user = project.users[project.state.selected_user];
          if (control.value_binding == "params.userName") input->set_text_value(user.name);
          if (control.value_binding == "params.userRole") input->set_text_value(user.role);
        }
        input->set_change_callback([this, id](const std::string &value) { dispatch(id, "onChange(text)", value); });
      } else if (auto *select = host_element->widget_as<SelectWidget>()) {
        if ((control.native_markup || !prop(project.node(control.document, id), "options").empty()) && control.options_source.empty()) {
          select->set_change_callback([this, id](int, const std::string &value) {
            dispatch(id, "onChange(text)", value);
          });
          continue;
        }
        std::vector<std::string> options = {control.text};
        if (!control.options_source.empty()) {
          const auto dot = control.options_source.find('.');
          const auto source = project.node(control.document, control.options_source.substr(0, dot));
          if (dot != std::string::npos && control.options_source.substr(dot) == ".departments" &&
              std::string_view(source.attribute("class").value()) == "HttpClient") {
            std::set<std::string> departments;
            for (const auto &user : project.users) departments.insert(user.dept);
            options.insert(options.end(), departments.begin(), departments.end());
          }
        }
        select->set_options(options);
        select->set_selected_index(0);
        const bool first_is_all = options.size() > 1;
        select->set_change_callback([this, id, first_is_all](int index, const std::string &value) {
          dispatch(id, "onChange(text)", first_is_all && index == 0 ? std::string{} : value);
        });
      } else if (auto *slider = host_element->widget_as<SliderWidget>()) {
        slider->set_change_callback([this, id](float value) {
          dispatch(id, "onChange(value)", std::to_string(value));
        });
      } else if (auto *check = host_element->widget_as<CheckboxWidget>()) {
        check->set_change_callback([this, id](bool value) {
          dispatch(id, "onChange(checked)", value ? "true" : "false");
        });
      } else if (auto *toggle = host_element->widget_as<SwitchWidget>()) {
        toggle->set_change_callback([this, id](bool value) { dispatch(id, "onChange(checked)", value ? "true" : "false"); });
      } else if (auto *table = host_element->widget_as<TableWidget>()) {
        tables.try_emplace(id);
        for (const auto *label : {"工号", "姓名", "部门", "角色", "状态"}) table->add_column(label);
        table->set_select_callback([this, id](int row) {
          const auto &rows = tables.at(id).rows;
          if (row < 0 || static_cast<std::size_t>(row) >= rows.size()) return;
          project.state.selected_user = rows[row];
          details();
          dispatch(id, "onSelect(row)", std::to_string(row));
        });
      }
    }
    rows();
    const auto now = Clock::now();
    for (auto &timer : page.timers) timer.next = now + timer.interval;
    box().set_focus(element("rad_preview_root"));
    box().set_event_callback([this](Element &, const Event &event) {
      if (event.type != EventType::KeyDown || event.repeat) return;
      if (event.key == KeyCode::Escape) {
        for (auto it = page.panels.rbegin(); it != page.panels.rend(); ++it)
          if (!it->close.empty() && box().get_by_id(it->body)->is_visible()) {
            set_panel(box(), *it, false);
            return;
          }
      }
      if (event.key == KeyCode::F9) {
        host->request_close();
        return;
      }
      for (const auto &key : page.shortcuts)
        if (event.key == key.key && event.mods == key.modifiers) dispatch(key.sender, "onClick");
    });
  }

  std::string load(std::string document) {
    try {
      auto next = lower(project, std::move(document));
      loading_page = &next;
      struct ClearLoadingPage {
        const Page*& page;
        ~ClearLoadingPage() { page = nullptr; }
      } clear{loading_page};
      if (!host) {
        GCanvasWindowHostConfig config;
        config.window.title = "ToadStudio — gUIkits Preview";
        config.window.width = 960;
        config.window.height = 640;
        config.window.native_pixel_size = true;
        config.window.visible = visible;
        config.window.backend = gcanvas::Backend::Vulkan;
        DesktopApplicationBuilder builder;
        auto registry = preview_registry();
        const auto error = gChart::api::register_chart_widget(registry,
            [this](std::string_view id) -> std::shared_ptr<const gChart::Option> {
              const auto& specs = (loading_page ? *loading_page : page).charts;
              const auto found = specs.find(id);
              return found == specs.end() ? nullptr : found->second;
            });
        if (error) return error.message;
        builder.widget_registry(std::move(registry)).xml_entry(next.xml).stylesheet(next.stylesheet());
        auto built = GCanvasWindowHost::create(std::move(config), std::move(builder));
        if (!built) {
          const auto &error = built.error;
          return error.application_error.ui_error.message.empty() ? error.message
                                                                  : error.application_error.ui_error.message;
        }
        if (fonts) fonts(built.host->application().box());
        host = std::move(built.host);
      } else {
        const auto width = box().viewport_width(), height = box().viewport_height();
        const auto loaded = host->application().reload({next.xml, next.stylesheet(), {}});
        if (!loaded) return loaded.error.message;
        box().set_viewport(width, height);
      }
      page = std::move(next);
      tables.clear();
      bind();
      return {};
    } catch (const std::exception &error) {
      return error.what();
    }
  }
};

Preview::Preview(Project &project, Fonts fonts, bool visible)
    : state_(new State{project, std::move(fonts), visible}) {}
Preview::~Preview() { close(); }
std::string Preview::open(std::string document) { return state_->load(std::move(document)); }
Box *Preview::box() const { return state_->host ? &state_->box() : nullptr; }

std::string Preview::pump(double seconds) {
  if (!state_->host) return {};
  if (!state_->pending_page.empty()) {
    const auto error = state_->load(std::exchange(state_->pending_page, {}));
    if (!error.empty()) state_->status(error);
  }
  const auto now = Clock::now();
  for (auto &timer : state_->page.timers) {
    if (now < timer.next) continue;
    timer.next = now + timer.interval;
    state_->dispatch(timer.sender, "onTick");
  }
  const double limit = gUIkits::GCanvasWindowHostConfig{}.max_frame_delta_seconds;
  const double delta = std::isfinite(seconds) ? std::clamp(seconds, 0.0, limit) : 0.0;
  const auto result = state_->host->pump_once(delta);
  if (!result) return result.error.message;
  if (state_->host->application().state() == DesktopApplicationState::Shutdown) close();
  return {};
}

void Preview::close() {
  if (state_->host) {
    state_->host->request_close();
    state_->host.reset();
  }
  state_->page = {};
  state_->pending_page.clear();
  state_->parent_page.clear();
}

} // namespace toadstudio
