#include <tinytest.hpp>
#ifdef group
#undef group
#endif
#include "../test_support.h"
#include <gUIkits/json_value.h>

#include <gUIkits/components/switch_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/presets/mobile_ui.h>
#include <gUIkits/style_program.h>
#include <gUIkits/tailwindcss.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using json = gUIkits::JsonValue;
namespace fs = std::filesystem;

namespace {

json load_json_file(const fs::path& path) {
  std::ifstream input(path);
  if (!input) {
    throw std::runtime_error("unable to open json file: " + path.string());
  }
  json value;
  input >> value;
  return value;
}

void validate_utility_whitelist(const json& value) {
  check(value.contains("version"));
  check(value.at("version").get<int>() == 1);
  check(value.contains("tokens"));
  check(value.at("tokens").is_object());
  check(value.at("tokens").size() >= 1);

  for (auto it = value.at("tokens").begin(); it != value.at("tokens").end(); ++it) {
    const auto& token = it.value();
    check(token.contains("kind"));
    const auto kind = token.at("kind").get<std::string>();
    check(kind == "decl" || kind == "conditional" || kind == "pseudo" ||
          kind == "macro");

    if (kind == "decl" || kind == "conditional" || kind == "pseudo") {
      check(token.contains("decls"));
      check(token.at("decls").is_object());
      check(token.at("decls").size() >= 1);
    }
    if (kind == "pseudo") {
      check(token.contains("pseudo"));
      check(!token.at("pseudo").get<std::string>().empty());
    }
    if (kind == "macro") {
      check(token.contains("expand"));
      check(token.at("expand").is_array());
      check(token.at("expand").size() >= 1);
    }
  }
}

bool has_declaration(const json& catalog, const std::vector<std::string>& tokens,
                     const char* property, const std::string& value) {
  for (const auto& name : tokens) {
    const auto& item = catalog.at("tokens").at(name);
    if (!item.contains("decls")) continue;
    const auto& declarations = item.at("decls");
    if (declarations.contains(property) &&
        declarations.at(property).get<std::string>().find(value) == 0) return true;
  }
  return false;
}

bool has_token(const std::vector<std::string>& tokens, const std::string& name) {
  return std::find(tokens.begin(), tokens.end(), name) != tokens.end();
}

bool ends_with_text(const std::string& value, const std::string& suffix) {
  return value.size() >= suffix.size() &&
         value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool is_source_identifier_token(const std::string& token) {
  if (token.empty()) {
    return false;
  }
  if (std::isupper(static_cast<unsigned char>(token.front()))) {
    for (unsigned char ch : token) {
      if (!std::isalnum(ch) && ch != '[') {
        return false;
      }
    }
    if (ends_with_text(token, "[")) {
      return true;
    }
    for (unsigned char ch : token) {
      if (!std::isalnum(ch)) {
        return false;
      }
    }
    return true;
  }
  return ends_with_text(token, "Variants");
}

std::vector<std::string> class_tokens_from_summary(const json& summary) {
  std::vector<std::string> tokens;
  if (!summary.contains("extracted_class_tokens") ||
      !summary.at("extracted_class_tokens").is_array()) {
    return tokens;
  }
  for (const auto& token : summary.at("extracted_class_tokens")) {
    if (token.is_string()) {
      const std::string value = token.get<std::string>();
      if (!is_source_identifier_token(value)) {
        tokens.push_back(value);
      }
    }
  }
  return tokens;
}

void require_no_missing_utility_tokens(const json& whitelist,
                                       const std::vector<std::string>& tokens,
                                       const std::string& component) {
  const auto missing =
      gUIkits::tailwind::find_missing_tokens(whitelist, tokens);
  if (missing.empty()) {
    return;
  }

  std::ostringstream message;
  message << "missing shadcn utility whitelist entries for " << component
          << ": ";
  for (size_t i = 0; i < missing.size(); ++i) {
    if (i != 0) {
      message << ", ";
    }
    message << missing[i];
  }
  throw std::runtime_error(message.str());
}

}  // namespace

spec("shadcn utility catalog supports native style programs") {
  it("drives the live rectangle tree through Box utility JIT") {
    const fs::path schema_dir = fs::path(GUIKITS_PROJECT_SOURCE_DIR) / "gUIkits" / "assets";
    const auto whitelist = load_json_file(schema_dir / "utility_whitelist.json");

    validate_utility_whitelist(whitelist);
    gUIkits::Box box(nullptr, gUIkits::BoxOptions{gUIkits::UtilityJitMode::Disabled});
    box.enable_utility_jit(whitelist);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "jit-button");
    button->add_utilities(
        "inline-flex rounded-md focus-visible:ring-1");
    button->add_class("unknown-live-token");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.update();
    check(button->computed_style().display == gUIkits::Display::Flex);
    check(approx_eq(button->computed_style().border_radius[0], 6.0f, 0.001f));
    check(approx_eq(button->computed_style().ring_width, 0.0f, 0.001f));
    check(box.missing_utility_tokens().empty());

    button->set_focus_visible(true);
    box.update();
    check(approx_eq(button->computed_style().ring_width, 1.0f, 0.001f));

    button->remove_class("rounded-md");
    button->remove_class("unknown-live-token");
    box.update();
    check(approx_eq(button->computed_style().border_radius[0], 0.0f, 0.001f));
    check(box.missing_utility_tokens().empty());
  }

  it("compiles conditional, pseudo and macro tokens without selector text") {
    const auto path = fs::path(GUIKITS_PROJECT_SOURCE_DIR) / "gUIkits" / "assets";
    gUIkits::tailwind::UtilityJit jit(load_json_file(path / "utility_whitelist.json"));
    const auto program = jit.replace_tokens({
        "bg-primary", "focus-visible:ring-1", "data-[state=open]:bg-accent",
        "placeholder:text-muted-foreground", "button-base", "unknown-token"});
    check(program.missing_tokens == std::vector<std::string>({"unknown-token"}));
    check(program.active_tokens.size() == 5);
    const auto& tokens = jit.catalog().definitions().at("tokens");
    check(tokens.at("focus-visible:ring-1").at("when")[0].at("name").get<std::string>() == "focus-visible");
    check(tokens.at("data-[state=open]:bg-accent").at("when")[0].at("equals").get<std::string>() == "open");
    check(tokens.at("placeholder:text-muted-foreground").at("pseudo").get<std::string>() == "::placeholder");
    gUIkits::StyleEngine engine;
    check(engine.set_utilities(0, jit.catalog(), program.active_tokens) != 0);
  }

  it("compiles shadcn arbitrary value utility tokens from registry sources") {
    const fs::path schema_dir = fs::path(GUIKITS_PROJECT_SOURCE_DIR) / "gUIkits" / "assets";
    const auto whitelist = load_json_file(schema_dir / "utility_whitelist.json");

    const std::vector<std::string> tokens{
        "left-[50%]",
        "top-[50%]",
        "translate-x-[-50%]",
        "translate-y-[-50%]",
        "data-[state=closed]:slide-out-to-top-[48%]",
        "data-[state=open]:slide-in-from-top-[48%]",
        "max-h-[var(--radix-dropdown-menu-content-available-height)]",
        "h-[var(--radix-select-trigger-height)]",
        "min-w-[var(--radix-select-trigger-width)]",
        "data-[swipe=end]:translate-x-[var(--radix-toast-swipe-end-x)]",
        "data-[swipe=move]:translate-x-[var(--radix-toast-swipe-move-x)]",
        "data-[side=bottom]:translate-y-1",
        "data-[side=left]:-translate-x-1",
        "[&+div]:text-xs",
        "border-b",
        "sr-only"};

    const auto missing =
        gUIkits::tailwind::find_missing_tokens(whitelist, tokens);
    check(missing.empty());

    gUIkits::tailwind::UtilityCatalog catalog(whitelist);
    gUIkits::StyleEngine engine;
    check(engine.set_utilities(0, catalog, tokens) != 0);
    check(has_declaration(whitelist, tokens, "left", "50%"));
    check(has_declaration(whitelist, tokens, "transform", "translateY(-48%)"));
    check(has_declaration(whitelist, tokens, "max-height", "var(--radix-dropdown-menu-content-available-height)"));
    check(has_declaration(whitelist, tokens, "transform", "translateX(var(--radix-toast-swipe-end-x))"));
    check(has_declaration(whitelist, tokens, "transform", "translateY(0.25rem)"));
    check(has_declaration(whitelist, tokens, "clip", "rect(0, 0, 0, 0)"));
  }

  it("supports backdrop classes and arbitrary pixel lengths in native recipes") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = root->append(box.create("div", "panel"));
    auto* label = panel->append(box.create("div", "label"));
    box.set_root(root);
    box.set_viewport(320, 120);
    panel->add_class("backdrop-blur-sm");
    box.update();
    check(panel->computed_style().backdrop_blur == "8px");
    check(panel->computed_style().get_variable(gUIkits::Symbol("--backdrop-blur")).empty());
    check(label->computed_style().backdrop_blur.empty());
    panel->remove_class("backdrop-blur-sm");
    panel->add_class("backdrop-blur-none");
    box.update();
    check(panel->computed_style().backdrop_blur.empty());
    panel->remove_class("backdrop-blur-none");
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).apply("backdrop-blur-[6.5px]");
      return layer;
    }()));
    box.update();
    check(panel->computed_style().backdrop_blur == "6.5px");
    check_throws_as(box.load_style_layer(
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).apply("backdrop-blur-[-2px]");
      return layer;
    }())), std::invalid_argument);
    check_throws_as(box.load_style_layer(
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).apply("backdrop-blur-[1.2.3px]");
      return layer;
    }())), std::invalid_argument);
  }

  it("applies Tailwind recipes in order and rejects conditional tokens without losing the layer") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = root->append(box.create("div", "panel"));
    box.set_root(root);
    box.set_viewport(320, 120);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).apply("w-full h-[36px] shrink-0");
      layer.rule({id("panel")}).max_height(130.0f).apply("w-[85px]").set("height", "40px");
      return layer;
    }()));
    box.update();
    check(approx_eq(panel->width(), 85.0f, 0.001f));
    check(approx_eq(panel->height(), 40.0f, 0.001f));
    check_throws_as(box.load_style_layer(
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).apply("w-[4px] [&_svg]:shrink-0");
      return layer;
    }())), std::invalid_argument);
    box.set_viewport(320, 160);
    box.update();
    check(approx_eq(panel->width(), 320.0f, 0.001f));
    check(approx_eq(panel->height(), 36.0f, 0.001f));
  }

  it("applies native utilities to nested components without a text stylesheet") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = root->append(box.create("div", "panel"));
    auto* icon = panel->append(box.create("svg", "icon"));
    panel->set_classes("w-full h-[80px] flex-wrap bg-card [&_svg]:shrink-0");
    box.set_root(root);
    box.set_viewport(320, 120);
    box.update();
    check(approx_eq(panel->width(), 320.0f, 0.001f));
    check(approx_eq(panel->height(), 80.0f, 0.001f));
    check(approx_eq(icon->computed_style().layout.flex_shrink, 0.0f, 0.001f));
    panel->remove_class("[&_svg]:shrink-0");
    box.update();
    check(icon->computed_style().layout.flex_shrink > 0.0f);
  }

  it("covers official stable registry summaries without missing tokens") {
    const fs::path schema_dir = fs::path(GUIKITS_PROJECT_SOURCE_DIR) / "gUIkits" / "assets";
    const fs::path registry_dir =
        fs::path(GUIKITS_PROJECT_SOURCE_DIR) / "gUIkits" / "tests" /
        "shadcn" / "registry-cache";
    const auto whitelist = load_json_file(schema_dir / "utility_whitelist.json");

    const std::vector<std::string> covered_components = {
        "button", "input", "select", "textarea", "toggle-group",
        "radio-group", "checkbox", "tooltip", "tabs", "switch",
        "accordion", "dropdown-menu", "dialog", "toast", "badge",
        "card", "alert", "avatar", "popover", "progress", "separator",
        "skeleton", "slider", "table", "label", "hover-card", "scroll-area",
        "input-otp", "drawer", "resizable", "toggle", "menubar", "command",
        "sheet", "form", "pagination", "sonner", "navigation-menu",
        "calendar", "chart"};

    gUIkits::tailwind::UtilityJit jit(whitelist);
    gUIkits::StyleEngine engine;
    gUIkits::StylesheetId layer = 0;
    for (const auto& component : covered_components) {
      const auto tokens = class_tokens_from_summary(
          load_json_file(registry_dir / (component + ".summary.json")));
      require_no_missing_utility_tokens(whitelist, tokens, component);
      const auto program = jit.replace_tokens(tokens);
      layer = engine.set_utilities(layer, jit.catalog(), program.active_tokens);
      check(layer != 0);
    }

    const auto button_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "button.summary.json"));
    check(has_token(button_tokens, "focus-visible:ring-1"));
    check(has_token(button_tokens, "[&_svg]:size-4"));
    check(has_declaration(whitelist, button_tokens, "transition-property", "color, background-color"));

    const auto input_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "input.summary.json"));
    check(has_token(input_tokens, "file:text-sm"));
    check(has_token(input_tokens, "md:text-sm"));
    check(whitelist.at("tokens").at("md:text-sm").at("minWidth").get<int>() == 768);

    const auto select_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "select.summary.json"));
    check(has_token(select_tokens, "data-[state=open]:animate-in"));
    check(has_token(select_tokens, "[&>span]:line-clamp-1"));
    check(has_declaration(whitelist, select_tokens, "max-height", "var(--radix-select-content-available-height)"));

    const auto checkbox_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "checkbox.summary.json"));
    check(has_token(checkbox_tokens, "data-[state=checked]:bg-primary"));
    check(has_token(checkbox_tokens, "place-content-center"));

    const auto tooltip_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "tooltip.summary.json"));
    check(has_token(tooltip_tokens, "origin-[--radix-tooltip-content-transform-origin]"));
    check(has_token(tooltip_tokens, "overflow-hidden"));

    const auto tabs_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "tabs.summary.json"));
    check(has_token(tabs_tokens, "data-[state=active]:bg-background"));
    check(has_token(tabs_tokens, "focus-visible:ring-2"));
    check(has_token(tabs_tokens, "transition-all"));

    const auto switch_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "switch.summary.json"));
    check(has_token(switch_tokens, "data-[state=checked]:translate-x-4"));
    check(has_declaration(whitelist, switch_tokens, "transform", "translateX(1rem)"));
    check(has_token(switch_tokens, "focus-visible:ring-offset-background"));
    check(has_token(switch_tokens, "transition-transform"));

    const auto accordion_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "accordion.summary.json"));
    check(has_token(accordion_tokens, "[&[data-state=open]>svg]:rotate-180"));
    check(has_token(accordion_tokens, "data-[state=closed]:animate-accordion-up"));
    check(has_declaration(whitelist, accordion_tokens, "animation-name", "accordion-down"));
    check(has_token(accordion_tokens, "duration-200"));

    const auto dropdown_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "dropdown-menu.summary.json"));
    check(has_token(dropdown_tokens, "[&>svg]:size-4"));
    check(has_token(dropdown_tokens, "origin-[--radix-dropdown-menu-content-transform-origin]"));
    check(has_token(dropdown_tokens, "tracking-widest"));
    check(has_token(dropdown_tokens, "opacity-60"));

    const auto dialog_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "dialog.summary.json"));
    check(has_token(dialog_tokens, "bg-black/80"));
    check(has_token(dialog_tokens, "data-[state=open]:slide-in-from-left-1/2"));
    check(has_token(dialog_tokens, "sm:flex-row"));
    check(whitelist.at("tokens").at("sm:flex-row").at("minWidth").get<int>() == 640);
    check(has_token(dialog_tokens, "sm:space-x-2"));

    const auto toast_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "toast.summary.json"));
    check(has_token(toast_tokens, "data-[swipe=move]:transition-none"));
    check(has_token(toast_tokens, "data-[state=open]:sm:slide-in-from-bottom-full"));
    check(has_token(toast_tokens, "group-[.destructive]:hover:bg-destructive"));
    check(has_token(toast_tokens, "group-hover:opacity-100"));
    check(has_token(toast_tokens, "text-foreground/50"));
    check(has_token(toast_tokens, "z-[100]"));

    const auto badge_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "badge.summary.json"));
    check(has_token(badge_tokens, "hover:bg-primary/80"));
    check(has_declaration(whitelist, badge_tokens, "padding-left", "0.625rem"));

    const auto alert_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "alert.summary.json"));
    check(has_declaration(whitelist, alert_tokens, "transform", "translateY(-3px)"));
    check(has_token(alert_tokens, "dark:border-destructive"));
    check(whitelist.at("tokens").at("dark:border-destructive").at("dark").get<bool>());

    const auto popover_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "popover.summary.json"));
    check(has_token(popover_tokens, "origin-[--radix-popover-content-transform-origin]"));
    check(has_declaration(whitelist, popover_tokens, "width", "18rem"));

    const auto table_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "table.summary.json"));
    check(has_declaration(whitelist, table_tokens, "caption-side", "bottom"));
    check(has_declaration(whitelist, table_tokens, "vertical-align", "middle"));
    check(has_declaration(whitelist, table_tokens, "transform", "translateY(2px)"));

    const auto label_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "label.summary.json"));
    check(has_token(label_tokens, "peer-disabled:opacity-70"));

    const auto command_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "command.summary.json"));
    check(has_token(command_tokens, "[&_[cmdk-item]]:py-3"));
    check(has_token(command_tokens, "data-[selected=true]:bg-accent"));

    const auto resizable_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "resizable.summary.json"));
    check(has_token(resizable_tokens, "after:absolute"));
    check(has_token(resizable_tokens, "data-[panel-group-direction=vertical]:after:h-1"));

    const auto sheet_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "sheet.summary.json"));
    check(has_token(sheet_tokens, "data-[state=closed]:duration-300"));
    check(has_token(sheet_tokens, "sm:max-w-sm"));

    const auto navigation_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "navigation-menu.summary.json"));
    check(has_token(navigation_tokens, "data-[motion=from-end]:slide-in-from-right-52"));
    check(has_token(navigation_tokens, "group-data-[state=open]:rotate-180"));
    check(has_declaration(whitelist, navigation_tokens, "height", "var(--radix-navigation-menu-viewport-height)"));

    const auto calendar_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "calendar.summary.json"));
    check(has_declaration(whitelist, calendar_tokens, "--cell-size", "2rem"));
    check(has_token(calendar_tokens, "data-[range-start=true]:bg-primary"));
    check(has_token(calendar_tokens, "group-data-[focused=true]/day:ring-[3px]"));

    const auto chart_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "chart.summary.json"));
    check(has_declaration(whitelist, chart_tokens, "aspect-ratio", "16 / 9"));
    check(has_declaration(whitelist, chart_tokens, "background-color", "var(--color-bg)"));
    check(has_declaration(whitelist, chart_tokens, "fill", "var(--muted-foreground)"));
  }
}

spec("Native Tailwind utility compiler covers arbitrary values, palette, variants, and widget parts") {
  it("compiles arbitrary values, spacing, colors with alpha, grid, and typography directly in Box") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = root->append(box.create("div", "card"));
    card->set_classes(
        "flex flex-col w-[137px] h-[44px] p-4 px-8 pl-2 gap-x-[14px] "
        "rounded-lg rounded-tl-none border-2 border-emerald-500/40 "
        "bg-blue-600/80 text-[15px]/[22px] text-slate-300 font-semibold "
        "tracking-[0.02em] grid-cols-[1fr_2fr] -left-[14px] -translate-x-1/2 "
        "rotate-45 cursor-pointer select-none pointer-events-auto "
        "transition-colors duration-200");
    box.set_root(root);
    box.set_viewport(400.0f, 300.0f);
    box.update();

    const auto& s = card->computed_style();
    check(s.display == gUIkits::Display::Flex);
    check(approx_eq(s.width, 137.0f, 0.01f));
    check(approx_eq(s.height, 44.0f, 0.01f));
    // p-4 (16px) < px-8 (32px) < pl-2 (8px) deterministic cascade order
    check(approx_eq(s.padding[0], 16.0f, 0.01f));
    check(approx_eq(s.padding[1], 32.0f, 0.01f));
    check(approx_eq(s.padding[2], 16.0f, 0.01f));
    check(approx_eq(s.padding[3], 8.0f, 0.01f));
    check(approx_eq(s.layout.column_gap.value, 14.0f, 0.01f));
    check(approx_eq(s.border_radius[0], 0.0f, 0.01f));
    check(approx_eq(s.border_radius[1], 8.0f, 0.01f));
    check(approx_eq(s.border_width[0], 2.0f, 0.01f));
    // bg-blue-600/80 -> #2563eb at 0.8 alpha
    check(approx_eq(s.background_color.r, 0x25 / 255.0f, 0.01f));
    check(approx_eq(s.background_color.g, 0x63 / 255.0f, 0.01f));
    check(approx_eq(s.background_color.b, 0xeb / 255.0f, 0.01f));
    check(approx_eq(s.background_color.a, 0.8f, 0.01f));
    // border-emerald-500/40 -> #10b981 at 0.4 alpha
    check(approx_eq(s.border_color.r, 0x10 / 255.0f, 0.01f));
    check(approx_eq(s.border_color.g, 0xb9 / 255.0f, 0.01f));
    check(approx_eq(s.border_color.b, 0x81 / 255.0f, 0.01f));
    check(approx_eq(s.border_color.a, 0.4f, 0.01f));
    check(approx_eq(s.font_size, 15.0f, 0.01f));
    check(s.line_height.kind == gUIkits::LineHeightKind::Length);
    check(approx_eq(s.line_height.value, 22.0f, 0.01f));
    check(s.font_weight == gUIkits::FontWeight::SemiBold);
    check(s.layout.grid_template_columns == "1fr 2fr");
    check(approx_eq(s.left, -14.0f, 0.01f));
    check(s.cursor == "pointer");
    check(s.user_select == "none");
    check(s.pointer_events == gUIkits::PointerEvents::Auto);
    check(s.transition_longhands.duration == "200ms");
  }

  it("compiles responsive, container, dark, rtl, group, pseudo, and widget part variants without styles.json") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    root->set_classes("@container/card group w-full h-full");
    auto* badge = root->append(box.create("div", "badge"));
    badge->set_classes(
        "w-[100px] md:w-[240px] @[300px]/card:bg-emerald-500 "
        "dark:bg-slate-950 hover:bg-blue-500 rtl:text-right "
        "group-hover:opacity-75 data-[state=open]:border-2 "
        "before:content-['•'] before:-left-[14px] !p-3");
    auto* toggle_elem = box.create_widget<gUIkits::SwitchWidget>(
        "switch", "tw-switch", "Mode", false);
    toggle_elem->set_classes(
        "part-[track]:w-[44px] part-[track]:h-[24px] "
        "part-[track]:bg-slate-600 checked:part-[track]:bg-emerald-500 "
        "part-[thumb]:bg-white");
    root->append(toggle_elem);
    box.set_root(root);
    box.set_viewport(800.0f, 300.0f);
    box.update();

    check(approx_eq(badge->computed_style().width, 240.0f, 0.01f));
    check(approx_eq(badge->computed_style().padding[0], 12.0f, 0.01f));
    check(badge->computed_style().before_pseudo.has_value());
    if (badge->computed_style().before_pseudo) {
      check(badge->computed_style().before_pseudo->content == "•");
      check(badge->computed_style().before_pseudo->left == "-14px");
    }
    // @[300px]/card matches since root is 800px wide
    check(approx_eq(badge->computed_style().background_color.g, 0xb9 / 255.0f, 0.01f));

    // Switch part-[track] unchecked -> slate-600 (#475569)
    auto* sw = static_cast<gUIkits::SwitchWidget*>(toggle_elem->widget);
    check(approx_eq(sw->track_element()->computed_style().width, 44.0f, 0.01f));
    check(approx_eq(sw->track_element()->computed_style().background_color.r,
                    0x47 / 255.0f, 0.01f));

    // Checked switch -> emerald-500 (#10b981)
    sw->set_checked(true);
    box.update();
    check(approx_eq(sw->track_element()->computed_style().background_color.r,
                    0x10 / 255.0f, 0.01f));
    check(approx_eq(sw->track_element()->computed_style().background_color.g,
                    0xb9 / 255.0f, 0.01f));

    // Responsive, hover, group-hover, data-state, rtl, dark
    box.set_viewport(500.0f, 300.0f);
    root->set_attribute("dir", "rtl");
    root->set_hover(true);
    badge->set_attribute("data-state", "open");
    badge->set_hover(true);
    box.update();
    check(approx_eq(badge->computed_style().width, 100.0f, 0.01f));
    check(badge->computed_style().text_align == gUIkits::TextAlign::Right);
    check(approx_eq(badge->computed_style().opacity, 0.75f, 0.01f));
    check(approx_eq(badge->computed_style().border_width[0], 2.0f, 0.01f));
    check(approx_eq(badge->computed_style().background_color.b, 0xf6 / 255.0f, 0.01f));
  }

  it("supports native-only catalog and rejects malformed or unknown tokens") {
    auto native_catalog = std::make_shared<const gUIkits::tailwind::UtilityCatalog>(
        gUIkits::tailwind::UtilityCatalog::native_only());
    check(native_catalog->contains("w-[123px]"));
    check(native_catalog->contains("hover:bg-sky-500/50"));
    check(native_catalog->contains("part-[track]:rounded-full"));
    check_false(native_catalog->contains("not-a-utility"));
    check_false(native_catalog->contains("hover::flex"));
    check_false(native_catalog->contains("unknownvariant:flex"));
    check_false(native_catalog->contains("bg-[#zzzzzz]"));
    check_false(native_catalog->contains("backdrop-blur-[-4px]"));

    gUIkits::Box box(nullptr, gUIkits::BoxOptions{gUIkits::UtilityJitMode::Disabled});
    box.enable_utility_jit(native_catalog);
    auto* root = box.create("div", "root");
    root->add_utilities("flex px-[18px] bg-[#1e293b]");
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.update();
    check(root->computed_style().display == gUIkits::Display::Flex);
    check(approx_eq(root->computed_style().padding[3], 18.0f, 0.01f));
    check(approx_eq(root->computed_style().background_color.r, 0x1e / 255.0f, 0.01f));
    check_throws_as(root->add_utility("not-a-real-tailwind-class"), std::invalid_argument);
  }

  it("loads typed StyleLayerSpec presets, keyframes, media queries, and mobile_ui without JSON") {
    using namespace gUIkits::style;
    gUIkits::Box box(nullptr);
    const auto layer_id = box.load_style_layer(gUIkits::mobile_ui_style_layer());
    check(layer_id != 0);

    gUIkits::StyleLayerSpec app_layer;
    app_layer.keyframe("slide-up", {
        {"opacity", {{0.0f, 0.0}, {1.0f, 1.0}}},
        {"translateY", {{0.0f, 16.0}, {1.0f, 0.0}}},
    });
    app_layer.rule({id("card")})
        .apply("w-[200px] rounded-[12px]")
        .set({{"background-color", "var(--mobile-surface)"},
              {"animation", "slide-up 200ms ease-out both"}});
    app_layer.rule({id("card")}).max_height(400.0f).apply("w-[120px]");
    const auto app_id = box.load_style_layer(app_layer);
    check(app_id != 0);

    auto* root = box.create("div", "stage");
    root->set_classes("mobile-ui w-full h-full");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(600.0f, 600.0f);
    box.update();

    check(approx_eq(card->computed_style().width, 200.0f, 0.01f));
    check(approx_eq(card->computed_style().border_radius[0], 12.0f, 0.01f));
    // Light mode --mobile-surface is #ffffff
    check(approx_eq(card->computed_style().background_color.r, 1.0f, 0.01f));
    check(card->computed_style().animation_name == "slide-up");

    // Switch to dark theme and compact height
    root->set_attribute("data-theme", "dark");
    box.set_viewport(600.0f, 350.0f);
    box.update();
    check(approx_eq(card->computed_style().width, 120.0f, 0.01f));
    // Dark mode --mobile-surface is #191d25
    check(approx_eq(card->computed_style().background_color.r, 0x19 / 255.0f, 0.01f));

    // In-place replacement of typed style layer
    gUIkits::StyleLayerSpec updated;
    updated.rule({id("card")}).apply("w-[280px]");
    check(box.load_style_layer(updated, app_id) == app_id);
    box.update();
    check(approx_eq(card->computed_style().width, 280.0f, 0.01f));
  }
}
