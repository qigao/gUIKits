/*
 * gUIkits - Built-in Default Theme and Widget Style Layer
 *
 * Typed C++ replacement for assets/default_theme.styles.json (zero JSON).
 */

#include "default_style_assets.h"

namespace gUIkits::detail {

namespace {

StyleLayerSpec build_default_theme_layer() {
  using namespace style;
  StyleLayerSpec layer;

  layer.rule({{role("checkbox")}, {role("radio")}, {role("switch")}})
      .set("gap", "8px");

  layer.rule({
      {role("checkbox").state("checked"), child_tag("indicator")},
      {role("radio").state("checked"), child_tag("dot")},
      {role("switch").state("checked"), child_tag("thumb")},
  }).set("motion-progress", "1");

  layer.rule({role("radio"), child_tag("dot")})
      .set("transition", "motion-progress 200ms linear");

  layer.rule({role("slider"), child_tag("value")})
      .set("display", "none");

  layer.rule({role("slider").attr("data-dragging", ""), child_tag("thumb")})
      .set("transform", "scale(1.2)");

  layer.keyframe("guikits-progress", {
      {"motion-progress", {{0.0f, 0.5}, {0.25f, 1.0}, {0.75f, 0.0}, {1.0f, 0.5}}},
  });

  layer.rule({role("progressbar").state("indeterminate"), child_tag("fill")})
      .set({{"motion-progress", "0.5"}, {"animation", "guikits-progress 1500ms linear infinite"}});

  layer.keyframe("guikits-spinner", {
      {"motion-progress", {{0.0f, 0.0}, {1.0f, 1.0}}},
  });

  layer.keyframe("guikits-pulse", {
      {"motion-progress", {{0.f, 0.0}, {1.f, 1.0}}},
  });
  layer.rule({tag("pulse").attr("data-active", "true")})
      .set("animation", "guikits-pulse 760ms ease-out both");
  layer.rule({{tag("animated-stack")}, {tag("notification-stack")}})
      .set({{"flex-direction", "column"}, {"motion-progress", "0"},
            {"transition", "motion-progress 200ms ease-out"}});
  layer.rule({{tag("animated-stack").attr("data-expanded", "true")},
              {tag("notification-stack").attr("data-expanded", "true")}})
      .set("motion-progress", "1");
  layer.rule({tag("animated-list")}).set("flex-direction", "column");
  layer.keyframe("guikits-notice-in", {
      {"opacity", {{0.f, 0.0}, {1.f, 1.0}}},
      {"translateY", {{0.f, -12.0}, {1.f, 0.0}}},
  });
  layer.rule({tag("notification-stack"), child_part("notice")})
      .set("animation", "guikits-notice-in 180ms ease-out both");

  layer.rule({
      {role("status").attr("data-state", "spinning")},
      {role("button").attr("aria-busy", "true"), child_tag("spinner")},
      {role("button").state("loading"), child_tag("spinner")},
  }).set("animation", "guikits-spinner 1s linear infinite");

  layer.rule({tag("modal-panel")})
      .set("transition", "motion-progress 180ms ease-out");
  layer.rule({tag("input-otp")})
      .set("gap", "8px");
  layer.rule({tag("carousel-indicators")})
      .set("gap", "6px");
  layer.rule({tag("tabs-indicator")})
      .set("transition", "motion-progress 180ms ease-out");
  layer.rule({{tag("desktop-virtual-tree")}, {tag("tree-part").attr("part", "arrow")},
              {tag("desktop-toolbar")}, {tag("desktop-command-bar")}, {tag("desktop-rebar")},
              {tag("desktop-menu")}, {tag("desktop-menubar")}})
      .set("transition", "motion-progress 120ms ease-out");
  layer.rule({{tag("desktop-dialog")}, {tag("desktop-list")}})
      .set("transition", "motion-progress 160ms ease-out");
  layer.rule({tag("accordion-panel")})
      .set("transition", "motion-progress 220ms ease-out");
  layer.rule({tag("breadcrumb")})
      .set("gap", "8px");
  layer.rule({tag("toggle-group").state("focus-visible"), child_part("highlight")})
      .set({{"border-color", "#2563eb"}, {"border-width", "2px"}});

  layer.rule({tag("tooltip")})
      .set({{"gap", "9px"}, {"pointer-events", "none"}, {"transition", "opacity 100ms ease-out"}});
  layer.rule({tag("toast")})
      .set("transition", "opacity 180ms ease-out");
  layer.rule({
      {tag("tooltip").attr("data-state", "closed")},
      {tag("tooltip").attr("data-state", "delayed-open")},
      {tag("toast").attr("data-state", "closed")},
  }).set({{"opacity", "0"}, {"pointer-events", "none"}});
  layer.rule({tag("tooltip").attr("data-state", "open")})
      .set("transition", "opacity 150ms ease-out");
  layer.rule({tag("toast").attr("data-state", "open")})
      .set("transition", "opacity 160ms ease-out");
  layer.rule({has_attr("data-total-pages")})
      .set("gap", "4px");

  layer.rule({
      {tag("avatar-part")},
      {tag("card-header")},
      {tag("card-footer")},
      {tag("card-title")},
      {tag("card-subtitle")},
  }).set({{"position", "absolute"}, {"pointer-events", "none"}});
  layer.rule({{tag("card-header")}, {tag("card-footer")}})
      .set("background-color", "#f9fafb");
  layer.rule({{tag("card-title")}, {tag("card-subtitle")}})
      .set({{"white-space", "nowrap"}, {"text-overflow", "ellipsis"}});
  layer.rule({tag("card-title")})
      .set("font-size", "1.2em");
  layer.rule({tag("card-subtitle")})
      .set({{"font-size", "0.9em"}, {"color", "#6b7280"}});

  layer.rule({
      {role("spinbutton"), child_tag("decrement")},
      {role("spinbutton"), child_tag("value")},
      {role("spinbutton"), child_tag("increment")},
  }).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"text-align", "center"},
      {"border", "1px solid #d1d5db"},
      {"overflow", "hidden"},
  });
  layer.rule({
      {role("spinbutton"), child_tag("decrement")},
      {role("spinbutton"), child_tag("increment")},
  }).set({
      {"width", "32px"},
      {"border-radius", "4px"},
      {"background-color", "#f3f4f6"},
  });
  layer.rule({role("spinbutton"), child_tag("value")})
      .set("background-color", "#fff");
  layer.rule({
      {role("spinbutton"), child_tag("decrement").attr("data-state", "hover")},
      {role("spinbutton"), child_tag("increment").attr("data-state", "hover")},
  }).set("background-color", "#e5e7eb");
  layer.rule({
      {role("spinbutton"), child_tag("decrement").attr("aria-disabled", "true")},
      {role("spinbutton"), child_tag("increment").attr("aria-disabled", "true")},
  }).set("color", "#9ca3af");

  layer.rule({
      {role("combobox"), child_tag("label")},
      {role("combobox"), child_tag("arrow")},
      {role("combobox"), child_tag("popup")},
      {role("combobox"), child_tag("option")},
      {role("combobox"), child_tag("selection")},
      {role("combobox"), child_tag("highlight")},
      {role("combobox"), child_tag("disabled-option")},
  }).set({{"position", "absolute"}, {"pointer-events", "none"}});
  layer.rule({
      {role("combobox"), child_tag("label")},
      {role("combobox"), child_tag("option")},
  }).set({{"white-space", "nowrap"}, {"text-overflow", "ellipsis"}});
  layer.rule({role("combobox").attr("data-placeholder", "true"), child_tag("label")})
      .set("color", "#969696");
  layer.rule({role("combobox"), child_tag("arrow")})
      .set("color", "#636363");

  layer.rule({
      {role("checkbox"), child_tag("box")},
      {role("checkbox"), child_tag("indicator")},
      {role("checkbox"), child_tag("label")},
      {role("switch"), child_tag("track")},
      {role("switch"), child_tag("thumb")},
      {role("switch"), child_tag("label")},
      {role("radio"), child_tag("circle")},
      {role("radio"), child_tag("dot")},
      {role("radio"), child_tag("label")},
  }).set({{"position", "absolute"}, {"pointer-events", "none"}});

  layer.rule({role("checkbox"), child_tag("box")}).set({
      {"width", "20px"},
      {"height", "20px"},
      {"background-color", "#ffffff"},
      {"border-width", "2px"},
      {"border-style", "solid"},
      {"border-color", "#c8c8c8"},
      {"border-radius", "3px"},
  });
  layer.rule({role("checkbox").state("checked"), child_tag("box")})
      .set({{"background-color", "#3b82f6"}, {"background-color", "AccentColor"}});
  layer.rule({role("checkbox"), child_tag("indicator")})
      .set({{"color", "#ffffff"}, {"font-weight", "700"}, {"text-align", "center"}});

  layer.rule({role("radio"), child_tag("circle")}).set({
      {"width", "20px"},
      {"height", "20px"},
      {"background-color", "#ffffff"},
      {"border-width", "2px"},
      {"border-style", "solid"},
      {"border-color", "#c8c8c8"},
  });
  layer.rule({role("radio").state("checked"), child_tag("circle")})
      .set({{"background-color", "#3b82f6"}, {"background-color", "AccentColor"}});
  layer.rule({role("radio"), child_tag("dot")})
      .set("background-color", "#ffffff");

  layer.rule({
      {role("checkbox"), child_tag("label")},
      {role("switch"), child_tag("label")},
      {role("radio"), child_tag("label")},
  }).set({{"background-color", "transparent"}, {"color", "currentColor"}, {"text-align", "left"}});

  layer.rule({role("switch"), child_tag("track")}).set({
      {"width", "50px"},
      {"height", "28px"},
      {"background-color", "#c8c8c8"},
      {"border-width", "0px"},
      {"border-style", "solid"},
      {"border-color", "transparent"},
      {"border-radius", "999px"},
  });
  layer.rule({role("switch").state("checked"), child_tag("track")})
      .set({{"background-color", "#22c55e"}, {"background-color", "AccentColor"}});
  layer.rule({role("switch"), child_tag("thumb")}).set({
      {"width", "auto"},
      {"height", "auto"},
      {"background-color", "#ffffff"},
      {"border-radius", "999px"},
  });

  layer.rule({
      {role("button"), child_tag("ripple-layer")},
      {role("button"), child_tag("icon")},
      {role("button"), child_tag("label")},
      {role("button"), child_tag("spinner")},
  }).set({
      {"position", "absolute"},
      {"inset", "0"},
      {"pointer-events", "none"},
      {"background-color", "transparent"},
  });
  layer.rule({role("button"), child_tag("label")})
      .set("text-align", "center");
  layer.rule({
      {role("button").attr("aria-disabled", "true"), child_tag("label")},
      {role("button").attr("aria-disabled", "true"), child_tag("icon")},
  }).set("opacity", "0.65");

  auto multiline_textbox = []() { return role("textbox").attr("aria-multiline", "true"); };
  layer.rule({
      {tag("input"), child_tag("viewport")},
      {multiline_textbox(), child_tag("viewport")},
      {tag("input"), child_tag("selection-layer")},
      {multiline_textbox(), child_tag("selection-layer")},
      {tag("input"), child_tag("text")},
      {multiline_textbox(), child_tag("text")},
      {tag("input"), child_tag("placeholder")},
      {multiline_textbox(), child_tag("placeholder")},
      {tag("input"), child_tag("caret")},
      {multiline_textbox(), child_tag("caret")},
  }).set({{"position", "absolute"}, {"inset", "0"}, {"pointer-events", "none"}});
  layer.rule({
      {tag("input"), child_tag("viewport")},
      {multiline_textbox(), child_tag("viewport")},
  }).set("overflow", "hidden");

  layer.rule({role("slider"), child_tag("track")}).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"height", "4px"},
      {"background-color", "#e5e7eb"},
      {"border-radius", "999px"},
  });
  layer.rule({role("slider"), child_tag("fill")}).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"height", "4px"},
      {"background-color", "#3b82f6"},
      {"background-color", "AccentColor"},
      {"border-radius", "999px"},
  });
  layer.rule({role("slider"), child_tag("thumb")}).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"width", "20px"},
      {"height", "20px"},
      {"background-color", "#ffffff"},
      {"border", "2px solid #c8c8c8"},
      {"border-radius", "999px"},
  });
  layer.rule({role("slider"), child_tag("value")}).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"background-color", "transparent"},
      {"text-align", "center"},
  });

  layer.rule({role("progressbar"), child_tag("track")}).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"height", "8px"},
      {"background-color", "#e5e7eb"},
      {"border-radius", "4px"},
  });
  layer.rule({role("progressbar"), child_tag("fill")}).set({
      {"position", "absolute"},
      {"pointer-events", "none"},
      {"height", "8px"},
      {"background-color", "#3b82f6"},
      {"background-color", "AccentColor"},
      {"border-radius", "4px"},
  });

  auto light_palette = [](StyleRuleSpec& r, const char* scheme) {
    r.set({
        {"color-scheme", scheme},
        {"--background", "#ffffff"},
        {"--foreground", "#0f172a"},
        {"--card", "#ffffff"},
        {"--card-foreground", "#0f172a"},
        {"--popover", "#ffffff"},
        {"--popover-foreground", "#0f172a"},
        {"--primary", "#2563eb"},
        {"--primary-foreground", "#ffffff"},
        {"--secondary", "#f1f5f9"},
        {"--secondary-foreground", "#0f172a"},
        {"--muted", "#f1f5f9"},
        {"--muted-foreground", "#64748b"},
        {"--accent", "#e2e8f0"},
        {"--accent-foreground", "#0f172a"},
        {"--destructive", "#dc2626"},
        {"--destructive-foreground", "#ffffff"},
        {"--border", "#e2e8f0"},
        {"--input", "#e2e8f0"},
        {"--ring", "#2563eb"},
    });
  };
  auto dark_palette = [](StyleRuleSpec& r) {
    r.set({
        {"color-scheme", "dark"},
        {"--background", "#0f172a"},
        {"--foreground", "#f8fafc"},
        {"--card", "#1e293b"},
        {"--card-foreground", "#f8fafc"},
        {"--popover", "#1e293b"},
        {"--popover-foreground", "#f8fafc"},
        {"--primary", "#3b82f6"},
        {"--primary-foreground", "#ffffff"},
        {"--secondary", "#334155"},
        {"--secondary-foreground", "#f8fafc"},
        {"--muted", "#1e293b"},
        {"--muted-foreground", "#94a3b8"},
        {"--accent", "#334155"},
        {"--accent-foreground", "#f8fafc"},
        {"--destructive", "#ef4444"},
        {"--destructive-foreground", "#ffffff"},
        {"--border", "#334155"},
        {"--input", "#334155"},
        {"--ring", "#60a5fa"},
    });
  };

  light_palette(layer.rule({has_attr("data-guikits-theme-root")}), "light dark");
  dark_palette(layer.rule({has_attr("data-guikits-theme-root")}).dark(true));
  light_palette(layer.rule({has_attr("data-guikits-theme-root").attr("data-theme", "light")}), "light");
  dark_palette(layer.rule({has_attr("data-guikits-theme-root").attr("data-theme", "dark")}));

  layer.rule({cls("md-table"), classes({"md-td", "md-align-left"})}).set("text-align", "left");
  layer.rule({cls("md-table"), classes({"md-td", "md-align-center"})}).set("text-align", "center");
  layer.rule({cls("md-table"), classes({"md-td", "md-align-right"})}).set("text-align", "right");

  layer.rule({attr("data-slot", "chart"), attr("data-slot", "chart-title")})
      .set("overflow-wrap", "anywhere");
  layer.rule({attr("data-slot", "chart"), attr("data-slot", "chart-legend-indicator")})
      .set("background-color", "var(--series-color, var(--muted))");
  layer.rule({attr("data-slot", "chart"), child_attr("data-slot", "chart-tooltip")})
      .set({{"left", "var(--tooltip-x, 0px)"}, {"top", "var(--tooltip-y, 0px)"}});

  layer.rule({cls("guikits-virtual-spacer")}).set({
      {"width", "100%"},
      {"flex-shrink", "0"},
      {"height", "var(--guikits-virtual-height, 0px)"},
      {"pointer-events", "none"},
  });
  layer.rule({cls("guikits-virtual-window")}).set({
      {"width", "100%"},
      {"display", "flex"},
      {"flex-direction", "column"},
      {"flex-shrink", "0"},
      {"gap", "var(--guikits-virtual-gap, 0px)"},
  });

  return layer;
}

}  // namespace

const StyleLayerSpec& default_theme_layer() {
  static const StyleLayerSpec layer = build_default_theme_layer();
  return layer;
}

}  // namespace gUIkits::detail
