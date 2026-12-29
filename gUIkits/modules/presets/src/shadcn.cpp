#include <gUIkits/presets/shadcn.h>

namespace gUIkits {

namespace {
gUIkits::StyleLayerSpec build_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({
      {cls("shadcn-ui")},
      {cls("shadcn-ui").attr("data-theme", "light")}
  }).set({
      {"--background", "#ffffff"},
      {"--foreground", "#171717"},
      {"--card", "#ffffff"},
      {"--card-foreground", "#171717"},
      {"--popover", "#ffffff"},
      {"--popover-foreground", "#171717"},
      {"--primary", "#262626"},
      {"--primary-foreground", "#fafafa"},
      {"--secondary", "#f5f5f5"},
      {"--secondary-foreground", "#262626"},
      {"--muted", "#f5f5f5"},
      {"--muted-foreground", "#616161"},
      {"--accent", "#ededed"},
      {"--accent-foreground", "#262626"},
      {"--destructive", "#bd232b"},
      {"--destructive-foreground", "#ffffff"},
      {"--border", "#e5e5e5"},
      {"--input", "#c2c2c2"},
      {"--ring", "#707070"},
      {"--radius", "8px"},
      {"background-color", "var(--background)"},
      {"color", "var(--foreground)"},
  });
  layer.rule({
      {cls("shadcn-ui").attr("data-theme", "dark")},
      {classes({"shadcn-ui", "dark"})}
  }).set({
      {"--background", "#171717"},
      {"--foreground", "#fafafa"},
      {"--card", "#202020"},
      {"--card-foreground", "#fafafa"},
      {"--popover", "#252525"},
      {"--popover-foreground", "#fafafa"},
      {"--primary", "#ededed"},
      {"--primary-foreground", "#171717"},
      {"--secondary", "#2b2b2b"},
      {"--secondary-foreground", "#fafafa"},
      {"--muted", "#292929"},
      {"--muted-foreground", "#b4b4b4"},
      {"--accent", "#393939"},
      {"--accent-foreground", "#fafafa"},
      {"--destructive", "#ef565e"},
      {"--destructive-foreground", "#171717"},
      {"--border", "#3d3d3d"},
      {"--input", "#646464"},
      {"--ring", "#bbbbbb"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger")}
  }).set({
      {"height", "36px"},
      {"box-sizing", "border-box"},
      {"padding", "0 14px"},
      {"border-radius", "var(--radius)"},
      {"font-size", "14px"},
      {"font-weight", "600"},
      {"cursor", "pointer"},
      {"background-color", "var(--primary)"},
      {"color", "var(--primary-foreground)"},
      {"border-color", "transparent"},
      {"border-width", "1px"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button").state("hover")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger").state("hover")}
  }).set("background-color", "color-mix(in oklab, var(--primary) 88%, var(--background))");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button").state("active")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger").state("active")}
  }).set("background-color", "color-mix(in oklab, var(--primary) 88%, var(--background))");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button").state("focus")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger").state("focus")}
  }).set("border-color", "var(--ring)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "secondary")}).set({
      {"background-color", "var(--secondary)"},
      {"color", "var(--secondary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "secondary").state("hover")}).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "secondary").state("active")}).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "outline")}).set({
      {"background-color", "var(--background)"},
      {"border-color", "var(--input)"},
      {"color", "var(--foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "outline").state("hover")}).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "outline").state("active")}).set("background-color", "var(--accent)");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "ghost")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger")}
  }).set({
      {"background-color", "transparent"},
      {"color", "var(--foreground)"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "ghost").state("hover")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger").state("hover")}
  }).set("background-color", "var(--accent)");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "ghost").state("active")},
      {cls("shadcn-ui"), attr("data-slot", "accordion-trigger").state("active")}
  }).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "link")}).set({
      {"background-color", "transparent"},
      {"color", "var(--foreground)"},
      {"text-decoration", "underline"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "link").state("hover")}).set("background-color", "transparent");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "link").state("active")}).set("background-color", "transparent");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "destructive")}).set({
      {"background-color", "var(--destructive)"},
      {"color", "var(--destructive-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "destructive").state("hover")}).set("background-color", "color-mix(in oklab, var(--destructive) 86%, var(--foreground))");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-variant", "destructive").state("active")}).set("background-color", "color-mix(in oklab, var(--destructive) 86%, var(--foreground))");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-size", "sm")}).set({
      {"height", "32px"},
      {"padding", "0 11px"},
      {"font-size", "13px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-size", "lg")}).set({
      {"height", "42px"},
      {"padding", "0 18px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").attr("data-shadcn-size", "icon")}).set({
      {"width", "36px"},
      {"padding", "0"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "button").state("disabled")}).set({
      {"cursor", "default"},
      {"background-color", "var(--muted)"},
      {"color", "var(--foreground)"},
      {"border-color", "var(--border)"},
  });
  layer.rule({cls("shadcn-ui"), step().state("focus-visible")}).set({
      {"outline", "2px solid var(--ring)"},
      {"outline-offset", "2px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "card")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"gap", "16px"},
      {"padding", "20px"},
      {"min-width", "0"},
      {"background-color", "var(--card)"},
      {"color", "var(--card-foreground)"},
      {"border", "1px solid var(--border)"},
      {"border-radius", "var(--radius)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "card-title")}).set({
      {"font-size", "16px"},
      {"font-weight", "700"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "card-description")},
      {cls("shadcn-ui"), attr("data-slot", "field-description")}
  }).set({
      {"color", "var(--muted-foreground)"},
      {"font-size", "13px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "separator")}).set({
      {"height", "1px"},
      {"flex-shrink", "0"},
      {"background-color", "var(--border)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "badge")}).set({
      {"padding", "3px 9px"},
      {"font-size", "12px"},
      {"border-radius", "999px"},
      {"background-color", "var(--primary)"},
      {"color", "var(--primary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "badge").attr("data-shadcn-variant", "secondary")}).set({
      {"background-color", "var(--secondary)"},
      {"color", "var(--secondary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "badge").attr("data-shadcn-variant", "destructive")}).set({
      {"background-color", "var(--destructive)"},
      {"color", "var(--destructive-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "avatar")}).set({
      {"width", "36px"},
      {"height", "36px"},
      {"background-color", "var(--secondary)"},
      {"color", "var(--secondary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "alert")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"gap", "5px"},
      {"padding", "13px 15px"},
      {"border", "1px solid var(--border)"},
      {"border-radius", "var(--radius)"},
      {"background-color", "var(--card)"},
      {"color", "var(--card-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "alert").attr("data-shadcn-variant", "destructive")}).set("color", "var(--destructive)");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "alert-title")},
      {cls("shadcn-ui"), attr("data-slot", "label")}
  }).set({
      {"font-size", "14px"},
      {"font-weight", "600"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "alert-description")}).set("font-size", "13px");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "skeleton")}).set({
      {"background-color", "var(--muted)"},
      {"border-radius", "var(--radius)"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "input")},
      {cls("shadcn-ui"), attr("data-slot", "textarea")},
      {cls("shadcn-ui"), attr("data-slot", "select")},
      {cls("shadcn-ui"), attr("data-slot", "dropdown-menu")}
  }).set({
      {"min-width", "0"},
      {"min-height", "36px"},
      {"border-radius", "var(--radius)"},
      {"color", "var(--foreground)"},
      {"font-size", "14px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input")}).set({
      {"background-color", "var(--background)"},
      {"color", "var(--foreground)"},
      {"border-color", "var(--input)"},
      {"caret-color", "var(--foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input").state("hover")}).set("background-color", "var(--background)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input").state("active")}).set("background-color", "var(--background)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input"), child_part("placeholder")}).set("color", "var(--muted-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input").state("focus")}).set("border-color", "var(--ring)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input"), child_part("selection-layer")}).set({
      {"background-color", "var(--primary)"},
      {"color", "var(--primary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "textarea")}).set({
      {"padding", "8px 11px"},
      {"background-color", "var(--background)"},
      {"border-color", "var(--input)"},
      {"color", "var(--foreground)"},
      {"caret-color", "var(--foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "textarea"), child_part("placeholder")}).set("color", "var(--muted-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "textarea"), child_part("selection-layer")}).set({
      {"background-color", "var(--primary)"},
      {"color", "var(--primary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "select")}).set({
      {"background-color", "var(--background)"},
      {"border-color", "var(--input)"},
      {"color", "var(--foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "select"), child_part("arrow")}).set("color", "var(--muted-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "dropdown-menu")}).set({
      {"background-color", "var(--popover)"},
      {"border-color", "var(--input)"},
      {"color", "var(--popover-foreground)"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "select"), child_part("popup")},
      {cls("shadcn-ui"), attr("data-slot", "dropdown-menu"), child_part("popup")}
  }).set({
      {"background-color", "var(--popover)"},
      {"border-color", "var(--input)"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "select"), child_part("option")},
      {cls("shadcn-ui"), attr("data-slot", "dropdown-menu"), child_part("option")}
  }).set("color", "var(--popover-foreground)");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "select"), child_part("highlight")},
      {cls("shadcn-ui"), attr("data-slot", "dropdown-menu"), child_part("highlight")}
  }).set("background-color", "var(--accent)");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "select"), child_part("selection")},
      {cls("shadcn-ui"), attr("data-slot", "dropdown-menu"), child_part("selection")}
  }).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "input").attr("aria-invalid", "true")}).set("border-color", "var(--destructive)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "textarea").attr("aria-invalid", "true")}).set("border-color", "var(--destructive)");
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "checkbox")},
      {cls("shadcn-ui"), attr("data-slot", "radio-group-item")},
      {cls("shadcn-ui"), attr("data-slot", "switch")}
  }).set({
      {"min-height", "32px"},
      {"font-size", "14px"},
      {"color", "var(--foreground)"},
      {"cursor", "pointer"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "checkbox"), child_part("box")}).set({
      {"background-color", "var(--background)"},
      {"border-color", "var(--input)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "checkbox"), child_part("indicator")}).set("color", "var(--primary-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "checkbox").state("checked"), child_part("box")}).set({
      {"background-color", "var(--primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "checkbox"), child_part("box")}).set({
      {"width", "16px"},
      {"height", "16px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "radio-group-item"), child_part("circle")}).set({
      {"width", "16px"},
      {"height", "16px"},
      {"background-color", "var(--background)"},
      {"border-color", "var(--input)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "radio-group-item"), child_part("dot")}).set("background-color", "var(--primary-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "radio-group-item").state("checked"), child_part("circle")}).set({
      {"background-color", "var(--primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "switch"), child_part("track")}).set("background-color", "var(--input)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "switch"), child_part("thumb")}).set("background-color", "var(--background)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "switch").state("checked"), child_part("track")}).set({
      {"background-color", "var(--primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "switch"), child_part("track")}).set({
      {"width", "34px"},
      {"height", "20px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "slider")}).set("min-height", "32px");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "slider"), child_part("track")}).set({
      {"height", "6px"},
      {"background-color", "var(--muted)"},
      {"border-radius", "3px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "slider"), child_part("fill")}).set({
      {"height", "6px"},
      {"background-color", "var(--primary)"},
      {"border-radius", "3px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "slider"), child_part("thumb")}).set({
      {"width", "16px"},
      {"height", "16px"},
      {"border", "1px solid var(--primary)"},
      {"border-radius", "8px"},
      {"background-color", "var(--background)"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "progress"), child_part("track")},
      {cls("shadcn-ui"), attr("data-slot", "progress"), child_part("fill")}
  }).set("border-radius", "4px");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "progress"), child_part("track")}).set("background-color", "var(--muted)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "progress"), child_part("fill")}).set({
      {"background-color", "var(--primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "progress"), child_part("track")},
      {cls("shadcn-ui"), attr("data-slot", "progress"), child_part("fill")}
  }).set("height", "7px");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tabs")}).set("background-color", "var(--muted)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tabs"), child_part("item")}).set("color", "var(--muted-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tabs"), child_part("selection")}).set("color", "var(--foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tabs"), child_part("indicator")}).set("background-color", "var(--primary)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tabs-content").attr("data-state", "inactive")}).set("display", "none");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "accordion-item")}).set("border-bottom", "1px solid var(--border)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "accordion-content")}).set({
      {"padding", "6px 12px 14px"},
      {"color", "var(--muted-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "scroll-area")}).set("overflow-y", "auto");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "table")}).set({
      {"background-color", "var(--background)"},
      {"color", "var(--foreground)"},
      {"border-color", "var(--border)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "table"), child_part("header")}).set({
      {"background-color", "var(--muted)"},
      {"color", "var(--muted-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "table"), child_part("divider")}).set("color", "var(--border)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "table"), child_part("highlight")}).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "table"), child_part("selection")}).set("background-color", "var(--accent)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "table"), child_part("stripe")}).set("background-color", "var(--card)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "calendar")}).set({
      {"background-color", "var(--background)"},
      {"color", "var(--foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "calendar"), child_part("weekday")}).set("color", "var(--muted-foreground)");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "calendar"), child_part("selection")}).set({
      {"background-color", "var(--primary)"},
      {"color", "var(--primary-foreground)"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "dialog-content"), child_part("panel")}).set({
      {"border-radius", "var(--radius)"},
      {"background-color", "var(--popover)"},
      {"color", "var(--popover-foreground)"},
      {"width", "400px"},
      {"height", "166px"},
  });
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tooltip")}).set("position", "relative");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "tooltip-content")}).set({
      {"display", "none"},
      {"position", "absolute"},
      {"bottom", "100%"},
      {"left", "0"},
      {"z-index", "3"},
      {"padding", "6px 9px"},
      {"border-radius", "var(--radius)"},
      {"background-color", "var(--foreground)"},
      {"color", "var(--background)"},
      {"font-size", "12px"},
      {"white-space", "nowrap"},
  });
  layer.rule({
      {cls("shadcn-ui"), attr("data-slot", "tooltip"), child_attr("data-slot", "button").state("hover"), attr("data-slot", "tooltip-content").with_via(StyleRelation::Previous)},
      {cls("shadcn-ui"), attr("data-slot", "tooltip"), child_attr("data-slot", "button").state("focus-visible"), attr("data-slot", "tooltip-content").with_via(StyleRelation::Previous)}
  }).set("display", "block");
  layer.rule({cls("shadcn-ui"), attr("data-slot", "toast")}).set({
      {"background-color", "var(--popover)"},
      {"color", "var(--popover-foreground)"},
  });
  return layer;
}
} // namespace

const gUIkits::StyleLayerSpec& shadcn_style_layer() {
  static const gUIkits::StyleLayerSpec layer = build_layer();
  return layer;
}

} // namespace gUIkits
