#include <gUIkits/presets/mobile_ui.h>

namespace gUIkits {

StyleLayerSpec mobile_ui_style_layer() {
  using namespace style;
  StyleLayerSpec layer;

  layer.rule({cls("mobile-ui")}).set({
      {"--mobile-canvas", "#edf1f5"},
      {"--mobile-surface", "#ffffff"},
      {"--mobile-raised", "#ffffff"},
      {"--mobile-well", "#f2f5f9"},
      {"--mobile-line", "#e1e6ee"},
      {"--mobile-ink", "#141c2b"},
      {"--mobile-muted", "#59687e"},
      {"--mobile-faint", "#94a2b6"},
      {"--mobile-accent", "#125fc9"},
      {"--mobile-tint", "#eaf3ff"},
      {"--mobile-selected", "#dcecff"},
      {"--mobile-primary", "#1469e9"},
      {"--mobile-on-primary", "#ffffff"},
      {"--mobile-success", "#087b5b"},
      {"--mobile-danger", "#b73129"},
      {"--mobile-danger-tint", "#fff1ed"},
      {"--mobile-scrim", "#0b152d66"},
      {"--mobile-notice", "#172942"},
      {"--mobile-gutter", "24px"},
      {"--mobile-body", "16px"},
      {"--mobile-caption", "14px"},
      {"--mobile-control", "44px"},
      {"--mobile-card-radius", "20px"},
      {"--mobile-sheet-radius", "30px"},
      {"color", "var(--mobile-ink)"},
  });

  layer.rule({cls("mobile-ui").attr("data-theme", "dark")}).set({
      {"--mobile-canvas", "#101319"},
      {"--mobile-surface", "#191d25"},
      {"--mobile-raised", "#373f4e"},
      {"--mobile-well", "#252b36"},
      {"--mobile-line", "#394150"},
      {"--mobile-ink", "#f3f6fc"},
      {"--mobile-muted", "#b0bdd1"},
      {"--mobile-faint", "#78879c"},
      {"--mobile-accent", "#88bdff"},
      {"--mobile-tint", "#203856"},
      {"--mobile-selected", "#294b72"},
      {"--mobile-primary", "#2168d7"},
      {"--mobile-on-primary", "#ffffff"},
      {"--mobile-success", "#0e795f"},
      {"--mobile-danger", "#ff9b94"},
      {"--mobile-danger-tint", "#452928"},
      {"--mobile-scrim", "#02060c94"},
      {"--mobile-notice", "#344760"},
      {"color", "var(--mobile-ink)"},
  });

  layer.rule({
      {classes({"mobile-ui", "mobile-nav"})},
      {cls("mobile-ui"), cls("mobile-nav")},
  }).set({
      {"background-color", "var(--mobile-surface)"},
      {"border-radius", "32px"},
      {"box-shadow", "0 4px 20px rgba(16,32,58,0.18)"},
  });
  layer.rule({
      {classes({"mobile-ui", "mobile-nav"}), child_part("item")},
      {cls("mobile-ui"), cls("mobile-nav"), child_part("item")},
  }).set("color", "var(--mobile-muted)");
  layer.rule({
      {classes({"mobile-ui", "mobile-nav"}), child_part("selection")},
      {cls("mobile-ui"), cls("mobile-nav"), child_part("selection")},
  }).set("color", "var(--mobile-accent)");
  layer.rule({
      {classes({"mobile-ui", "mobile-nav"}), child_part("indicator")},
      {cls("mobile-ui"), cls("mobile-nav"), child_part("indicator")},
  }).set("background-color", "var(--mobile-tint)");

  layer.rule({
      {classes({"mobile-ui", "mobile-segments"})},
      {cls("mobile-ui"), cls("mobile-segments")},
  }).set({
      {"background-color", "var(--mobile-well)"},
      {"border-radius", "16px"},
  });
  layer.rule({
      {classes({"mobile-ui", "mobile-segments"}), child_part("item")},
      {cls("mobile-ui"), cls("mobile-segments"), child_part("item")},
  }).set("color", "var(--mobile-muted)");
  layer.rule({
      {classes({"mobile-ui", "mobile-segments"}), child_part("selection")},
      {cls("mobile-ui"), cls("mobile-segments"), child_part("selection")},
  }).set("color", "var(--mobile-ink)");
  layer.rule({
      {classes({"mobile-ui", "mobile-segments"}), child_part("indicator")},
      {cls("mobile-ui"), cls("mobile-segments"), child_part("indicator")},
  }).set("background-color", "var(--mobile-raised)");

  return layer;
}

}  // namespace gUIkits
