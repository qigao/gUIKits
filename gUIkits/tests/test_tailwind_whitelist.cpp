#include <tinytest.hpp>
#ifdef group
#undef group
#endif
#include "test_support.h"
#include <gUIkits/json_value.h>

#include <gUIkits/box.h>
#include <gUIkits/element.h>
#include <gUIkits/tailwindcss.h>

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

void require_contains(const std::string& text, const std::string& needle) {
  check_contains(text.c_str(), needle.c_str());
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

spec("shadcn utility whitelist can emit tailwind-like css") {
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
    check(button->computed_style->display == gUIkits::Display::Flex);
    check(approx_eq(button->computed_style->border_radius[0], 6.0f, 0.001f));
    check(approx_eq(button->computed_style->ring_width, 0.0f, 0.001f));
    check(box.missing_utility_tokens().empty());

    button->set_focus_visible(true);
    box.update();
    check(approx_eq(button->computed_style->ring_width, 1.0f, 0.001f));

    button->remove_class("rounded-md");
    button->remove_class("unknown-live-token");
    box.update();
    check(approx_eq(button->computed_style->border_radius[0], 0.0f, 0.001f));
    check(box.missing_utility_tokens().empty());
  }

  it("emits escaped class selectors for direct conditional pseudo and macro tokens") {
    const fs::path schema_dir = fs::path(GUIKITS_PROJECT_SOURCE_DIR) / "gUIkits" / "assets";
    const auto whitelist = load_json_file(schema_dir / "utility_whitelist.json");

    const std::string css = gUIkits::tailwind::emit_css(
        whitelist,
        std::vector<std::string>{
            "bg-primary",
            "focus-visible:ring-1",
            "data-[state=open]:bg-accent",
            "placeholder:text-muted-foreground",
            "button-base",
            "unknown-token"});

    require_contains(css, ".bg-primary {");
    require_contains(css, "background-color: var(--primary);");
    require_contains(css, ".focus-visible\\:ring-1:focus-visible {");
    require_contains(css, "ring-width: 1px;");
    require_contains(css,
                     ".data-\\[state\\=open\\]\\:bg-accent[data-state=\"open\"] {");
    require_contains(css, "background-color: var(--accent);");
    require_contains(css,
                     ".placeholder\\:text-muted-foreground::placeholder {");
    require_contains(css, "color: var(--muted-foreground);");
    require_contains(css, ".button-base {");
    require_contains(css, "border-radius: 0.375rem;");
    require_contains(css, "font-size: 0.875rem;");
    check(css.find("unknown-token") == std::string::npos);
  }

  it("emits shadcn arbitrary value utility tokens from registry sources") {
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

    const std::string css =
        gUIkits::tailwind::emit_css(whitelist, tokens);
    require_contains(css, ".left-\\[50\\%\\] {");
    require_contains(css, "left: 50%;");
    require_contains(
        css,
        ".data-\\[state\\=closed\\]\\:slide-out-to-top-\\[48\\%\\][data-state=\"closed\"] {");
    require_contains(css, "transform: translateY(-48%);");
    require_contains(css,
                     ".max-h-\\[var\\(--radix-dropdown-menu-content-available-height\\)\\] {");
    require_contains(css,
                     "max-height: var(--radix-dropdown-menu-content-available-height);");
    require_contains(
        css,
        ".data-\\[swipe\\=end\\]\\:translate-x-\\[var\\(--radix-toast-swipe-end-x\\)\\][data-swipe=\"end\"] {");
    require_contains(css, "transform: translateX(var(--radix-toast-swipe-end-x));");
    require_contains(
        css,
        ".data-\\[side\\=bottom\\]\\:translate-y-1[data-side=\"bottom\"] {");
    require_contains(css, "transform: translateY(0.25rem);");
    require_contains(css, ".\\[\\&\\+div\\]\\:text-xs+div {");
    require_contains(css, "clip: rect(0, 0, 0, 0);");
  }

  it("applies Tailwind recipes in order and rejects conditional tokens without losing the layer") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = root->append(box.create("div", "panel"));
    box.set_root(root);
    box.set_viewport(320, 120);
    box.load_native_styles(R"([
      {"targets":[[{"id":"panel"}]],"apply":"w-full h-[36px] shrink-0"},
      {"targets":[[{"id":"panel"}]],"maxHeight":130,"apply":"w-[85px]","set":[["height","40px"]]}
    ])");
    box.update();
    check(approx_eq(panel->width(), 85.0f, 0.001f));
    check(approx_eq(panel->height(), 40.0f, 0.001f));
    check_throws_as(box.load_native_styles(
        R"([{"targets":[[{"id":"panel"}]],"apply":"w-[4px] [&_svg]:shrink-0"}])"), std::invalid_argument);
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
    check(approx_eq(icon->computed_style->layout.flex_shrink, 0.0f, 0.001f));
    panel->remove_class("[&_svg]:shrink-0");
    box.update();
    check(icon->computed_style->layout.flex_shrink > 0.0f);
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

    for (const auto& component : covered_components) {
      const auto tokens = class_tokens_from_summary(
          load_json_file(registry_dir / (component + ".summary.json")));
      require_no_missing_utility_tokens(whitelist, tokens, component);
    }

    const auto button_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "button.summary.json"));
    const std::string button_css =
        gUIkits::tailwind::emit_css(whitelist, button_tokens);
    require_contains(button_css, ".focus-visible\\:ring-1:focus-visible {");
    require_contains(button_css, ".\\[\\&_svg\\]\\:size-4 svg {");
    require_contains(button_css, "transition-property: color, background-color");

    const auto input_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "input.summary.json"));
    const std::string input_css =
        gUIkits::tailwind::emit_css(whitelist, input_tokens);
    require_contains(input_css, ".file\\:text-sm::file-selector-button {");
    require_contains(input_css, "@media (min-width: 768px) {");

    const auto select_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "select.summary.json"));
    const std::string select_css =
        gUIkits::tailwind::emit_css(whitelist, select_tokens);
    require_contains(
        select_css,
        ".data-\\[state\\=open\\]\\:animate-in[data-state=\"open\"] {");
    require_contains(select_css,
                     ".\\[\\&\\>span\\]\\:line-clamp-1>span {");
    require_contains(select_css,
                     "max-height: var(--radix-select-content-available-height);");

    const auto checkbox_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "checkbox.summary.json"));
    const std::string checkbox_css =
        gUIkits::tailwind::emit_css(whitelist, checkbox_tokens);
    require_contains(
        checkbox_css,
        ".data-\\[state\\=checked\\]\\:bg-primary[data-state=\"checked\"] {");
    require_contains(checkbox_css, ".place-content-center {");

    const auto tooltip_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "tooltip.summary.json"));
    const std::string tooltip_css =
        gUIkits::tailwind::emit_css(whitelist, tooltip_tokens);
    require_contains(tooltip_css, ".origin-\\[--radix-tooltip-content-transform-origin\\] {");
    require_contains(tooltip_css, ".overflow-hidden {");

    const auto tabs_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "tabs.summary.json"));
    const std::string tabs_css =
        gUIkits::tailwind::emit_css(whitelist, tabs_tokens);
    require_contains(
        tabs_css,
        ".data-\\[state\\=active\\]\\:bg-background[data-state=\"active\"] {");
    require_contains(tabs_css, ".focus-visible\\:ring-2:focus-visible {");
    require_contains(tabs_css, ".transition-all {");

    const auto switch_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "switch.summary.json"));
    const std::string switch_css =
        gUIkits::tailwind::emit_css(whitelist, switch_tokens);
    require_contains(
        switch_css,
        ".data-\\[state\\=checked\\]\\:translate-x-4[data-state=\"checked\"] {");
    require_contains(switch_css, "transform: translateX(1rem);");
    require_contains(switch_css,
                     ".focus-visible\\:ring-offset-background:focus-visible {");
    require_contains(switch_css, ".transition-transform {");

    const auto accordion_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "accordion.summary.json"));
    const std::string accordion_css =
        gUIkits::tailwind::emit_css(whitelist, accordion_tokens);
    require_contains(
        accordion_css,
        ".\\[\\&\\[data-state\\=open\\]\\>svg\\]\\:rotate-180[data-state=open]>svg {");
    require_contains(
        accordion_css,
        ".data-\\[state\\=closed\\]\\:animate-accordion-up[data-state=\"closed\"] {");
    require_contains(accordion_css, "animation-name: accordion-down;");
    require_contains(accordion_css, ".duration-200 {");

    const auto dropdown_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "dropdown-menu.summary.json"));
    const std::string dropdown_css =
        gUIkits::tailwind::emit_css(whitelist, dropdown_tokens);
    require_contains(dropdown_css, ".\\[\\&\\>svg\\]\\:size-4>svg {");
    require_contains(
        dropdown_css,
        ".origin-\\[--radix-dropdown-menu-content-transform-origin\\] {");
    require_contains(dropdown_css, ".tracking-widest {");
    require_contains(dropdown_css, ".opacity-60 {");

    const auto dialog_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "dialog.summary.json"));
    const std::string dialog_css =
        gUIkits::tailwind::emit_css(whitelist, dialog_tokens);
    require_contains(dialog_css, ".bg-black\\/80 {");
    require_contains(
        dialog_css,
        ".data-\\[state\\=open\\]\\:slide-in-from-left-1\\/2[data-state=\"open\"] {");
    require_contains(dialog_css, "@media (min-width: 640px) {");
    require_contains(
        dialog_css, ".sm\\:space-x-2 > :not([hidden]) ~ :not([hidden]) {");

    const auto toast_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "toast.summary.json"));
    const std::string toast_css =
        gUIkits::tailwind::emit_css(whitelist, toast_tokens);
    require_contains(
        toast_css,
        ".data-\\[swipe\\=move\\]\\:transition-none[data-swipe=\"move\"] {");
    require_contains(
        toast_css,
        ".data-\\[state\\=open\\]\\:sm\\:slide-in-from-bottom-full[data-state=\"open\"] {");
    require_contains(
        toast_css,
        ".destructive .group-\\[\\.destructive\\]\\:hover\\:bg-destructive:hover {");
    require_contains(toast_css, ".group:hover .group-hover\\:opacity-100 {");
    require_contains(toast_css, ".text-foreground\\/50 {");
    require_contains(toast_css, ".z-\\[100\\] {");

    const auto badge_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "badge.summary.json"));
    const std::string badge_css =
        gUIkits::tailwind::emit_css(whitelist, badge_tokens);
    require_contains(badge_css, ".hover\\:bg-primary\\/80:hover {");
    require_contains(badge_css, "padding-left: 0.625rem;");

    const auto alert_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "alert.summary.json"));
    const std::string alert_css =
        gUIkits::tailwind::emit_css(whitelist, alert_tokens);
    require_contains(alert_css, "transform: translateY(-3px);");
    require_contains(alert_css, "@media (prefers-color-scheme: dark) {");

    const auto popover_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "popover.summary.json"));
    const std::string popover_css =
        gUIkits::tailwind::emit_css(whitelist, popover_tokens);
    require_contains(popover_css,
                     ".origin-\\[--radix-popover-content-transform-origin\\] {");
    require_contains(popover_css, "width: 18rem;");

    const auto table_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "table.summary.json"));
    const std::string table_css =
        gUIkits::tailwind::emit_css(whitelist, table_tokens);
    require_contains(table_css, "caption-side: bottom;");
    require_contains(table_css, "vertical-align: middle;");
    require_contains(table_css, "transform: translateY(2px);");

    const auto label_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "label.summary.json"));
    const std::string label_css =
        gUIkits::tailwind::emit_css(whitelist, label_tokens);
    require_contains(label_css, ".peer:disabled ~ .peer-disabled\\:opacity-70 {");

    const auto command_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "command.summary.json"));
    const std::string command_css =
        gUIkits::tailwind::emit_css(whitelist, command_tokens);
    require_contains(command_css,
                     ".\\[\\&_\\[cmdk-item\\]\\]\\:py-3 [cmdk-item] {");
    require_contains(command_css,
                     ".data-\\[selected\\=true\\]\\:bg-accent[data-selected=\"true\"] {");

    const auto resizable_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "resizable.summary.json"));
    const std::string resizable_css =
        gUIkits::tailwind::emit_css(whitelist, resizable_tokens);
    require_contains(resizable_css, ".after\\:absolute::after {");
    require_contains(
        resizable_css,
        ".data-\\[panel-group-direction\\=vertical\\]\\:after\\:h-1[data-panel-group-direction=\"vertical\"]::after {");

    const auto sheet_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "sheet.summary.json"));
    const std::string sheet_css =
        gUIkits::tailwind::emit_css(whitelist, sheet_tokens);
    require_contains(sheet_css,
                     ".data-\\[state\\=closed\\]\\:duration-300[data-state=\"closed\"] {");
    require_contains(sheet_css, ".sm\\:max-w-sm {");

    const auto navigation_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "navigation-menu.summary.json"));
    const std::string navigation_css =
        gUIkits::tailwind::emit_css(whitelist, navigation_tokens);
    require_contains(
        navigation_css,
        ".data-\\[motion\\=from-end\\]\\:slide-in-from-right-52[data-motion=\"from-end\"] {");
    require_contains(
        navigation_css,
        ".group[data-state=\"open\"] .group-data-\\[state\\=open\\]\\:rotate-180 {");
    require_contains(navigation_css, "height: var(--radix-navigation-menu-viewport-height);");

    const auto calendar_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "calendar.summary.json"));
    const std::string calendar_css =
        gUIkits::tailwind::emit_css(whitelist, calendar_tokens);
    require_contains(calendar_css, "--cell-size: 2rem;");
    require_contains(
        calendar_css,
        ".data-\\[range-start\\=true\\]\\:bg-primary[data-range-start=\"true\"] {");
    require_contains(calendar_css,
                     ".group\\/day[data-focused=\"true\"] "
                     ".group-data-\\[focused\\=true\\]\\/day\\:ring-\\[3px\\] {");

    const auto chart_tokens = class_tokens_from_summary(
        load_json_file(registry_dir / "chart.summary.json"));
    const std::string chart_css =
        gUIkits::tailwind::emit_css(whitelist, chart_tokens);
    require_contains(chart_css, "aspect-ratio: 16 / 9;");
    require_contains(chart_css, "background-color: var(--color-bg);");
    require_contains(chart_css, "fill: var(--muted-foreground);");
  }
}
