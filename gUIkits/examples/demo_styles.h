#pragma once
#include <gUIkits/style_program.h>

#include <string>

namespace gUIkits {
namespace examples {

inline gUIkits::StyleLayerSpec DEMO_STYLES_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("root")}).apply("w-full h-full flex flex-row").set({
      {"--bg-app", "15, 23, 42, 255"},
      {"--bg-panel", "30, 41, 59, 255"},
      {"--bg-card", "51, 65, 85, 255"},
      {"--bg-input", "15, 23, 42, 255"},
      {"--text-main", "248, 250, 252, 255"},
      {"--text-muted", "148, 163, 184, 255"},
      {"--primary", "59, 130, 246, 255"},
      {"--primary-hover", "37, 99, 235, 255"},
      {"--success", "34, 197, 94, 255"},
      {"--danger", "239, 68, 68, 255"},
      {"--warning", "234, 179, 8, 255"},
      {"--border", "71, 85, 105, 255"},
      {"font-family", "NotoSansSC"},
      {"font-size", "14"},
      {"background-color", "15, 23, 42, 255"},
  });
  layer.rule({id("sidebar")}).apply("w-[240px] h-full box-border shrink-0 p-[20px] gap-[10px] flex flex-col overflow-y-auto").set({
      {"background-color", "30, 41, 59, 255"},
      {"box-shadow", "2 0 10 rgba(0,0,0,0.3)"},
  });
  layer.rule({id("main-content")}).apply("min-w-[0] h-full box-border p-[28px] gap-[24px] flex overflow-auto").set({
      {"flex", "1 1 0px"},
      {"flex-direction", "column"},
      {"background-color", "15, 23, 42, 255"},
  });
  layer.rule({cls("brand")}).apply("text-[24] h-[60] w-full box-border flex items-center").set({
      {"color", "var(--text-main)"},
      {"padding", "0 0 20 0"},
  });
  layer.rule({id("view-header")}).apply("flex flex-wrap items-center shrink-0 w-full gap-[12px]");
  layer.rule({id("view-title")}).apply("h-[36px] min-w-[0] max-w-[100%]").set("flex", "1 0 260px");
  layer.rule({id("view-container")}).apply("w-full min-w-[0] shrink-0 flex flex-col");
  layer.rule({cls("view-pane")}).apply("w-full min-w-[0] shrink-0 flex flex-col gap-[24]");
  layer.rule({cls("gallery-grid")}).apply("grid gap-[16px]").set({
      {"grid-template-columns", "repeat(auto-fit, minmax(280px, 1fr))"},
      {"align-items", "start"},
  });
  layer.rule({cls("card")}).apply("p-[20] rounded-[12] gap-[16] flex flex-col w-full min-w-[0]").set({
      {"background-color", "var(--bg-card)"},
      {"box-shadow", "0 4 6 rgba(0,0,0,0.2)"},
      {"box-sizing", "border-box"},
  });
  layer.rule({cls("card-title")}).apply("text-[16] h-[20]").set("color", "var(--text-muted)");
  layer.rule({cls("card-row")}).apply("flex flex-wrap items-center gap-[12] min-h-[40px]");
  layer.rule({tag("button")}).apply("h-[36] rounded-[6] text-[13]").set({
      {"padding", "0 16 0 16"},
      {"background-color", "var(--primary)"},
      {"color", "255,255,255,255"},
      {"box-shadow", "0 1 2 rgba(0,0,0,0.1)"},
  });
  layer.rule({tag("button").cls("ghost")}).set({
      {"background-color", "255,255,255,10"},
      {"color", "var(--text-main)"},
  });
  layer.rule({tag("button").cls("success")}).set("background-color", "var(--success)");
  layer.rule({tag("button").cls("danger")}).set("background-color", "var(--danger)");
  layer.rule({tag("label")}).apply("text-[13] w-[100] h-[24]").set("color", "var(--text-muted)");
  layer.rule({id("backend-status")}).apply("min-w-[0] max-w-[100%]").set({
      {"flex", "0 1 224px"},
      {"text-overflow", "ellipsis"},
  });
  layer.rule({id("search-box")}).apply("w-[224px] max-w-[100%] box-border");
  layer.rule({tag("input")}).apply("bg-[var(--bg-input)] rounded-[6] h-[36] w-[200] text-[13]").set({
      {"padding", "8 12 8 12"},
      {"box-shadow", "0 0 0 1 rgba(71,85,105,1.0)"},
      {"background-color", "var(--bg-input)"},
      {"color", "var(--text-main)"},
  });
  layer.rule({tag("textarea")}).apply("box-border bg-[var(--bg-input)] text-[var(--text-main)] text-[13]").set({
      {"border-width", "1px"},
      {"border-style", "solid"},
      {"border-color", "var(--border)"},
      {"border-radius", "6"},
      {"padding", "8 12 8 12"},
      {"background-color", "var(--bg-input)"},
      {"color", "var(--text-main)"},
  });
  layer.rule({tag("textarea"), child_part("placeholder")}).set("color", "var(--text-muted)");
  layer.rule({cls("nav-item")}).apply("w-full h-[40] shrink-0 box-border rounded-[8] flex items-center").set({
      {"background-color", "255,255,255,0"},
      {"color", "var(--text-muted)"},
      {"padding", "0 12 0 12"},
  });
  layer.rule({classes({"nav-item", "active"})}).set({
      {"background-color", "var(--primary)"},
      {"color", "255,255,255,255"},
  });
  layer.rule({tag("divider")}).apply("w-full h-[1]").set({
      {"background-color", "var(--border)"},
      {"margin", "10 0 10 0"},
  });
  layer.rule({tag("checkbox")}).apply("h-[20] rounded-[4] bg-[var(--bg-input)] m-[0]").set({
      {"border-width", "1"},
      {"border-color", "var(--border)"},
  });
  layer.rule({tag("checkbox"), child_part("box")}).set({
      {"width", "20px"},
      {"height", "20px"},
  });
  layer.rule({tag("checkbox").state("checked")}).apply("bg-primary border-primary").set("color", "255,255,255,255");
  layer.rule({tag("switch")}).apply("h-[24] rounded-[12] bg-[var(--bg-panel)]").set({
      {"border-width", "1"},
      {"border-color", "var(--border)"},
      {"transition", "all 0.2s"},
  });
  layer.rule({tag("switch"), child_part("track")}).set({
      {"width", "44px"},
      {"height", "24px"},
  });
  layer.rule({tag("switch").state("checked")}).apply("bg-[var(--success)]").set("border-color", "var(--success)");
  layer.rule({tag("slider")}).apply("w-full h-[32]");
  layer.rule({tag("slider"), child_tag("track")}).apply("bg-[var(--bg-panel)]");
  layer.rule({
      {tag("slider"), child_tag("fill")},
      {tag("slider"), child_tag("thumb")}
  }).apply("bg-primary");
  layer.rule({tag("progressbar")}).apply("w-full h-[6] rounded-[3]");
  layer.rule({tag("progressbar"), child_tag("track")}).apply("bg-[var(--bg-panel)]");
  layer.rule({tag("progressbar"), child_tag("fill")}).apply("bg-primary");
  layer.rule({tag("spinner")}).apply("w-[32] h-[32] shrink-0").set("color", "var(--primary)");
  layer.rule({tag("spinner"), child_part("track")}).set("border-width", "4px");
  layer.rule({tag("badge")}).apply("min-w-[80px] min-h-[26px] box-border rounded-[12] text-[11]").set({
      {"padding", "4 10 4 10"},
      {"flex-grow", "0"},
      {"flex-shrink", "0"},
      {"background-color", "var(--danger)"},
      {"color", "#ffffff"},
  });
  layer.rule({tag("badge").cls("success")}).set("background-color", "#166534");
  layer.rule({tag("avatar")}).apply("w-[56] h-[56]").set({
      {"background-color", "var(--primary)"},
      {"color", "#ffffffff"},
      {"border-color", "#0f172aff"},
      {"border-width", "2px"},
  });
  layer.rule({tag("avatar"), child_part("face")}).set({
      {"width", "48px"},
      {"height", "48px"},
  });
  layer.rule({tag("avatar"), child_part("status")}).set({
      {"width", "12px"},
      {"height", "12px"},
  });
  layer.rule({cls("avatar-row")}).apply("flex flex-wrap items-center gap-[12] min-h-[64px]");
  layer.rule({tag("tree")}).apply("w-full h-[160] bg-[var(--bg-input)] rounded-[6] p-[8]").set({
      {"color", "var(--text-main)"},
      {"--hover-color", "var(--bg-panel)"},
      {"--selected-color", "var(--primary)"},
      {"overflow-y", "scroll"},
  });
  layer.rule({tag("dropdown")}).apply("w-full h-[36] rounded-[6] bg-[var(--bg-input)] flex items-center").set({
      {"border-width", "1"},
      {"border-color", "var(--border)"},
      {"background-color", "var(--bg-input)"},
      {"padding", "0 12 0 12"},
      {"color", "var(--text-main)"},
  });
  layer.rule({tag("table")}).apply("w-full h-[240px] min-h-[240px] box-border bg-[var(--bg-input)] rounded-[8]").set({
      {"border-width", "1px"},
      {"border-color", "var(--border)"},
      {"background-color", "var(--bg-input)"},
      {"color", "var(--text-main)"},
  });
  layer.rule({tag("table"), child_part("header")}).set({
      {"background-color", "#1e293bff"},
      {"color", "#94a3b8ff"},
  });
  layer.rule({tag("table"), child_part("divider")}).set("color", "#47556950");
  layer.rule({tag("table"), child_part("highlight")}).set("background-color", "#ffffff0c");
  layer.rule({tag("table"), child_part("selection")}).set("background-color", "#3b82f650");
  layer.rule({tag("table"), child_part("stripe")}).set("background-color", "#ffffff05");
  layer.rule({tag("calendar")}).apply("w-[320] max-w-[100%] h-[340] bg-[var(--bg-input)] rounded-[8] flex").set({
      {"border-width", "1"},
      {"border-color", "var(--border)"},
  });
  layer.rule({cls("tabs-view")}).apply("gap-0");
  layer.rule({cls("tab-content")}).apply("w-full");
  layer.rule({cls("tab-page")}).apply("w-full box-border p-[20] rounded-[12] gap-[16] flex flex-col").set({
      {"background-color", "var(--bg-card)"},
      {"box-shadow", "0 4 6 rgba(0,0,0,0.2)"},
  });
  layer.rule({tag("tabs")}).apply("w-full h-[48] flex flex-row bg-[var(--bg-panel)]").set({
      {"border-bottom-width", "1"},
      {"border-color", "var(--border)"},
      {"background-color", "var(--bg-panel)"},
  });
  layer.rule({tag("tabs"), child_part("item")}).set("color", "var(--text-muted)");
  layer.rule({tag("tabs"), child_part("selection")}).set("color", "var(--primary)");
  layer.rule({tag("tabs"), child_part("indicator")}).set("background-color", "var(--primary)");
  layer.rule({tag("colorpicker")}).apply("w-full h-[160] mt-[10] rounded-[6] bg-[var(--bg-input)]").set({
      {"border-width", "1"},
      {"border-color", "var(--border)"},
  });
  layer.rule({tag("toast")}).apply("absolute bottom-[30] right-[30] min-w-[280] p-[16] rounded-[8] bg-[var(--bg-panel)] z-[1000] opacity-0").set({
      {"box-shadow", "0 10 15 rgba(0,0,0,0.3)"},
      {"border-left-width", "4"},
      {"border-color", "var(--success)"},
      {"color", "var(--text-main)"},
  });
  layer.rule({tag("modal")}).apply("absolute top-0 left-0 w-full h-full flex items-center justify-center z-[2000]");
  layer.rule({tag("modal"), child_part("backdrop")}).set("background-color", "rgba(0,0,0,0.6)");
  layer.rule({id("sidebar")}).max_width(760.0f).apply("w-[136px] p-[12px]");
  layer.rule({id("main-content")}).max_width(760.0f).apply("p-[16px]");
  layer.rule({cls("gallery-grid")}).max_width(760.0f).set("grid-template-columns", "minmax(0, 1fr)");
  layer.rule({id("sidebar")}).max_width(420.0f).apply("w-[100px] p-[8px]");
  layer.rule({id("main-content")}).max_width(420.0f).apply("p-[10px]");
  layer.rule({cls("card")}).max_width(420.0f).apply("p-[12px]");
  layer.rule({cls("hidden")}).apply("hidden");
  return layer;
}

inline gUIkits::StyleLayerSpec DEMO_STATE_STYLES_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({cls("hidden")}).apply("hidden");
  layer.rule({cls("tab-page").attr("data-state", "inactive")}).apply("hidden");
  layer.rule({cls("live-task-row")}).apply("text-foreground cursor-pointer").set("border", "1px solid var(--border)");
  layer.rule({cls("live-task-row").state("hover")}).apply("bg-accent");
  layer.rule({cls("live-task-row").attr("data-state", "complete")}).apply("text-muted-foreground");
  return layer;
}

} // namespace examples
} // namespace gUIkits
