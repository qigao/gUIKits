#include <gUIkits/presets/daisyui.h>
#include "daisyui_themes.h"

namespace gUIkits {

namespace {
gUIkits::StyleLayerSpec build_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  add_daisyui_themes(layer);
  layer.rule({cls("daisy-ui")}).set({
      {"--daisy-base", "var(--color-base-200)"},
      {"--daisy-surface", "var(--color-base-100)"},
      {"--daisy-surface-hover", "var(--color-base-200)"},
      {"--daisy-content", "var(--color-base-content)"},
      {"--daisy-muted", "color-mix(in oklab, var(--color-base-content) 73%, var(--color-base-100))"},
      {"--daisy-border", "var(--color-base-300)"},
      {"--daisy-field-border", "color-mix(in oklab, var(--color-base-content) 54%, var(--color-base-100))"},
      {"--daisy-primary", "var(--color-primary)"},
      {"--daisy-primary-hover", "color-mix(in oklab, var(--color-primary) 86%, var(--color-base-content))"},
      {"--daisy-primary-content", "var(--color-primary-content)"},
      {"--daisy-focus", "var(--color-primary)"},
      {"--daisy-info", "var(--color-info)"},
      {"--daisy-info-content", "var(--color-info-content)"},
      {"--daisy-success", "var(--color-success)"},
      {"--daisy-success-content", "var(--color-success-content)"},
      {"--daisy-warning", "var(--color-warning)"},
      {"--daisy-warning-content", "var(--color-warning-content)"},
      {"--daisy-error", "var(--color-error)"},
      {"--daisy-error-content", "var(--color-error-content)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("card")}).set({
      {"background-color", "var(--daisy-surface)"},
      {"border", "1px solid var(--daisy-border)"},
      {"border-radius", "var(--radius-box)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn")}).set({
      {"height", "42px"},
      {"padding", "0 16px"},
      {"border-radius", "var(--radius-field)"},
      {"font-size", "14px"},
      {"font-weight", "600"},
      {"background-color", "var(--daisy-surface)"},
      {"border-color", "var(--daisy-field-border)"},
      {"border-width", "1px"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn").state("hover")}).set("background-color", "var(--daisy-surface-hover)");
  layer.rule({cls("daisy-ui"), cls("btn").state("active")}).set("background-color", "var(--daisy-border)");
  layer.rule({cls("daisy-ui"), cls("btn").state("focus")}).set("border-color", "var(--daisy-focus)");
  layer.rule({cls("daisy-ui"), cls("btn-primary")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"border-color", "var(--daisy-primary)"},
      {"color", "var(--daisy-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-primary").state("hover")}).set("background-color", "var(--daisy-primary-hover)");
  layer.rule({cls("daisy-ui"), cls("btn-primary").state("active")}).set("background-color", "var(--daisy-primary-hover)");
  layer.rule({cls("daisy-ui"), cls("btn-ghost")}).set({
      {"background-color", "transparent"},
      {"border-color", "transparent"},
  });
  layer.rule({cls("daisy-ui"), cls("btn").state("focus-visible")}).set({
      {"outline", "2px solid var(--daisy-focus)"},
      {"outline-offset", "2px"},
  });
  layer.rule({cls("daisy-ui"), cls("badge")}).set({
      {"height", "26px"},
      {"padding", "0 10px"},
      {"flex-shrink", "0"},
      {"font-size", "12px"},
      {"font-weight", "600"},
      {"background-color", "var(--daisy-surface-hover)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-info")}).set({
      {"background-color", "var(--daisy-info)"},
      {"color", "var(--daisy-info-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-success")}).set({
      {"background-color", "var(--daisy-success)"},
      {"color", "var(--daisy-success-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-warning")}).set({
      {"background-color", "var(--daisy-warning)"},
      {"color", "var(--daisy-warning-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-error")}).set({
      {"background-color", "var(--daisy-error)"},
      {"color", "var(--daisy-error-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("alert")}).set({
      {"padding", "13px 15px"},
      {"border-radius", "10px"},
      {"background-color", "var(--daisy-info)"},
      {"color", "var(--daisy-info-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("alert-success")}).set({
      {"background-color", "var(--daisy-success)"},
      {"color", "var(--daisy-success-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("alert-warning")}).set({
      {"background-color", "var(--daisy-warning)"},
      {"color", "var(--daisy-warning-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("alert-error")}).set({
      {"background-color", "var(--daisy-error)"},
      {"color", "var(--daisy-error-content)"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("input")},
      {cls("daisy-ui"), cls("select")}
  }).set({
      {"height", "42px"},
      {"font-size", "14px"},
  });
  layer.rule({cls("daisy-ui"), cls("input")}).set({
      {"border-radius", "var(--radius-field)"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
      {"border-color", "var(--daisy-field-border)"},
      {"caret-color", "var(--daisy-content)"},
      {"padding-left", "12px"},
      {"padding-right", "12px"},
  });
  layer.rule({cls("daisy-ui"), cls("input").state("hover")}).set("background-color", "var(--daisy-surface-hover)");
  layer.rule({cls("daisy-ui"), cls("input"), child_part("placeholder")}).set("color", "var(--daisy-muted)");
  layer.rule({cls("daisy-ui"), cls("input").state("focus")}).set("border-color", "var(--daisy-focus)");
  layer.rule({cls("daisy-ui"), cls("input"), child_part("selection-layer")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"color", "var(--daisy-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("select")}).set({
      {"border-radius", "var(--radius-field)"},
      {"height", "42px"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
      {"border-color", "var(--daisy-field-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("select"), child_part("option")}).set("height", "42px");
  layer.rule({cls("daisy-ui"), cls("select"), child_part("arrow")}).set("color", "var(--daisy-muted)");
  layer.rule({cls("daisy-ui"), cls("select"), child_part("popup")}).set({
      {"border-color", "var(--daisy-field-border)"},
      {"background-color", "var(--daisy-surface)"},
  });
  layer.rule({cls("daisy-ui"), cls("select"), child_part("highlight")}).set("background-color", "var(--daisy-surface-hover)");
  layer.rule({cls("daisy-ui"), cls("select"), child_part("selection")}).set("background-color", "var(--daisy-surface-hover)");
  layer.rule({cls("daisy-ui"), cls("select").state("focus-visible")}).set("border-color", "var(--daisy-focus)");
  layer.rule({
      {cls("daisy-ui"), cls("input").state("focus-visible")},
      {cls("daisy-ui"), cls("select").state("focus-visible")}
  }).set({
      {"outline", "2px solid var(--daisy-focus)"},
      {"outline-offset", "2px"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("checkbox")},
      {cls("daisy-ui"), cls("toggle")}
  }).set({
      {"min-height", "32px"},
      {"font-size", "14px"},
      {"gap", "10px"},
  });
  layer.rule({cls("daisy-ui"), cls("checkbox"), child_part("box")}).set({
      {"background-color", "var(--daisy-surface)"},
      {"border-color", "var(--daisy-field-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("checkbox"), child_part("indicator")}).set("color", "var(--daisy-primary-content)");
  layer.rule({cls("daisy-ui"), cls("checkbox").state("checked"), child_part("box")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({cls("daisy-ui"), cls("toggle"), child_part("track")}).set("background-color", "#636b85");
  layer.rule({cls("daisy-ui"), cls("toggle"), child_part("thumb")}).set("background-color", "#ffffff");
  layer.rule({cls("daisy-ui"), cls("toggle").state("checked"), child_part("track")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({cls("daisy-ui"), cls("toggle"), child_part("track")}).set({
      {"width", "44px"},
      {"height", "24px"},
  });
  layer.rule({cls("daisy-ui"), cls("toggle").attr("data-state", "checked"), child_part("thumb")}).set("background-color", "var(--daisy-primary-content)");
  layer.rule({
      {cls("daisy-ui"), cls("checkbox").state("focus-visible")},
      {cls("daisy-ui"), cls("toggle").state("focus-visible")}
  }).set({
      {"outline", "2px solid var(--daisy-focus)"},
      {"outline-offset", "2px"},
      {"border-radius", "6px"},
  });
  layer.rule({cls("daisy-ui"), cls("progress")}).set("height", "8px");
  layer.rule({
      {cls("daisy-ui"), cls("progress"), child_part("track")},
      {cls("daisy-ui"), cls("progress"), child_part("fill")}
  }).set("border-radius", "4px");
  layer.rule({cls("daisy-ui"), cls("progress"), child_part("track")}).set("background-color", "var(--daisy-border)");
  layer.rule({cls("daisy-ui"), cls("progress"), child_part("fill")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("progress"), child_part("track")},
      {cls("daisy-ui"), cls("progress"), child_part("fill")}
  }).set("height", "8px");
  layer.rule({cls("daisy-ui"), cls("btn-secondary")}).set({
      {"background-color", "var(--color-secondary)"},
      {"color", "var(--color-secondary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-accent")}).set({
      {"background-color", "var(--color-accent)"},
      {"color", "var(--color-accent-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-neutral")}).set({
      {"background-color", "var(--color-neutral)"},
      {"color", "var(--color-neutral-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-info")}).set({
      {"background-color", "var(--color-info)"},
      {"color", "var(--color-info-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-success")}).set({
      {"background-color", "var(--color-success)"},
      {"color", "var(--color-success-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-warning")}).set({
      {"background-color", "var(--color-warning)"},
      {"color", "var(--color-warning-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-error")}).set({
      {"background-color", "var(--color-error)"},
      {"color", "var(--color-error-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("btn-link")}).set({
      {"background-color", "transparent"},
      {"border-color", "transparent"},
      {"color", "var(--color-primary)"},
      {"text-decoration", "underline"},
  });
  layer.rule({cls("daisy-ui"), cls("alert-info")}).set({
      {"background-color", "var(--color-info)"},
      {"color", "var(--color-info-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-primary")}).set({
      {"background-color", "var(--color-primary)"},
      {"color", "var(--color-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-secondary")}).set({
      {"background-color", "var(--color-secondary)"},
      {"color", "var(--color-secondary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-accent")}).set({
      {"background-color", "var(--color-accent)"},
      {"color", "var(--color-accent-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("badge-neutral")}).set({
      {"background-color", "var(--color-neutral)"},
      {"color", "var(--color-neutral-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("dropdown")}).set({
      {"height", "42px"},
      {"border-radius", "var(--radius-field)"},
      {"background-color", "var(--daisy-surface)"},
      {"border-color", "var(--daisy-field-border)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("dropdown"), child_part("popup")}).set({
      {"background-color", "var(--daisy-surface)"},
      {"border-color", "var(--daisy-field-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("dropdown"), child_part("option")}).set("color", "var(--daisy-content)");
  layer.rule({cls("daisy-ui"), cls("dropdown"), child_part("highlight")}).set("background-color", "var(--daisy-surface-hover)");
  layer.rule({cls("daisy-ui"), cls("dropdown").state("focus-visible")}).set({
      {"outline", "2px solid var(--daisy-focus)"},
      {"outline-offset", "2px"},
  });
  layer.rule({cls("daisy-ui"), cls("accordion")}).set({
      {"min-height", "86px"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("accordion"), child_part("header")}).set("background-color", "var(--daisy-base)");
  layer.rule({cls("daisy-ui"), cls("accordion"), child_part("divider")}).set("color", "var(--daisy-border)");
  layer.rule({cls("daisy-ui"), cls("avatar")}).set({
      {"width", "44px"},
      {"height", "44px"},
      {"background-color", "var(--color-primary)"},
      {"color", "var(--color-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("avatar"), child_part("face")}).set({
      {"width", "44px"},
      {"height", "44px"},
  });
  layer.rule({cls("daisy-ui"), cls("avatar-accent")}).set({
      {"background-color", "var(--color-accent)"},
      {"color", "var(--color-accent-content)"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("card-body")},
      {cls("daisy-ui"), cls("collapse")},
      {cls("daisy-ui"), cls("fab")},
      {cls("daisy-ui"), cls("file-input")},
      {cls("daisy-ui"), cls("hero")},
      {cls("daisy-ui"), cls("list")},
      {cls("daisy-ui"), cls("megamenu")},
      {cls("daisy-ui"), cls("stat")}
  }).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"align-items", "flex-start"},
      {"gap", "8px"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("card-body")},
      {cls("daisy-ui"), cls("chat-bubble")},
      {cls("daisy-ui"), cls("collapse-content")},
      {cls("daisy-ui"), cls("dock")},
      {cls("daisy-ui"), cls("drawer")},
      {cls("daisy-ui"), cls("footer")},
      {cls("daisy-ui"), cls("list-row")},
      {cls("daisy-ui"), cls("menu")},
      {cls("daisy-ui"), cls("navbar")},
      {cls("daisy-ui"), cls("stat")}
  }).set({
      {"padding", "10px 12px"},
      {"border-radius", "var(--radius-box)"},
      {"background-color", "var(--daisy-base)"},
  });
  layer.rule({cls("daisy-ui"), cls("aura")}).set({
      {"outline", "2px solid var(--color-accent)"},
      {"outline-offset", "3px"},
  });
  layer.rule({cls("daisy-ui"), cls("breadcrumbs")}).set("color", "var(--daisy-muted)");
  layer.rule({cls("daisy-ui"), cls("carousel")}).set({
      {"display", "flex"},
      {"gap", "8px"},
      {"width", "100%"},
      {"min-height", "76px"},
      {"overflow-x", "auto"},
  });
  layer.rule({cls("daisy-ui"), cls("carousel-item")}).set("flex", "0 0 65%");
  layer.rule({cls("daisy-ui"), cls("chat")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"align-items", "flex-start"},
      {"gap", "6px"},
  });
  layer.rule({cls("daisy-ui"), cls("chat-end")}).set({
      {"align-self", "flex-end"},
      {"background-color", "var(--color-primary)"},
      {"color", "var(--color-primary-content)"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("countdown")},
      {cls("daisy-ui"), cls("stat-value")}
  }).set({
      {"font-size", "28px"},
      {"font-weight", "700"},
  });
  layer.rule({cls("daisy-ui"), cls("diff")}).set({
      {"display", "flex"},
      {"height", "54px"},
      {"border-radius", "var(--radius-box)"},
      {"overflow", "hidden"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("diff-before")},
      {cls("daisy-ui"), cls("diff-after-label")}
  }).set({
      {"flex", "1"},
      {"box-sizing", "border-box"},
      {"min-width", "0"},
      {"overflow", "hidden"},
      {"padding", "14px 10px"},
  });
  layer.rule({cls("daisy-ui"), cls("diff-before")}).set({
      {"flex", "0 0 var(--diff-split, 50%)"},
      {"background-color", "var(--color-secondary)"},
      {"color", "var(--color-secondary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("diff-after-label")}).set({
      {"background-color", "var(--color-primary)"},
      {"color", "var(--color-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("divider")}).set({
      {"height", "10px"},
      {"color", "var(--daisy-field-border)"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("dock")},
      {cls("daisy-ui"), cls("join")},
      {cls("daisy-ui"), cls("menu")}
  }).set({
      {"display", "flex"},
      {"flex-wrap", "wrap"},
  });
  layer.rule({cls("daisy-ui"), cls("drawer-side")}).set({
      {"padding", "8px"},
      {"background-color", "var(--color-neutral)"},
      {"color", "var(--color-neutral-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("fieldset")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"gap", "8px"},
      {"padding", "10px"},
      {"border", "1px solid var(--daisy-field-border)"},
      {"border-radius", "var(--radius-field)"},
  });
  layer.rule({cls("daisy-ui"), cls("filter")}).set({
      {"border", "1px solid var(--daisy-border)"},
      {"border-radius", "var(--radius-field)"},
      {"padding", "8px"},
  });
  layer.rule({cls("daisy-ui"), cls("hero")}).set({
      {"padding", "16px"},
      {"background-color", "var(--color-base-300)"},
      {"border-radius", "var(--radius-box)"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("hover-3d").state("hover")},
      {cls("daisy-ui"), cls("hover-3d").state("focus-visible")}
  }).set("transform", "rotate(-5deg) scale(1.05)");
  layer.rule({cls("daisy-ui"), cls("hover-gallery")}).set({
      {"display", "flex"},
      {"gap", "5px"},
  });
  layer.rule({cls("daisy-ui"), cls("hover-gallery"), child_cls("swatch")}).set("flex", "1");
  layer.rule({
      {cls("daisy-ui"), cls("hover-gallery"), child_cls("swatch").state("hover")},
      {cls("daisy-ui"), cls("hover-gallery"), child_cls("swatch").state("focus-visible")}
  }).set("flex", "2");
  layer.rule({cls("daisy-ui"), cls("indicator")}).set({
      {"position", "relative"},
      {"align-self", "flex-start"},
      {"padding-right", "12px"},
      {"padding-top", "6px"},
  });
  layer.rule({cls("daisy-ui"), cls("indicator-item")}).set({
      {"position", "absolute"},
      {"top", "0"},
      {"right", "0"},
  });
  layer.rule({cls("daisy-ui"), cls("join")}).set("gap", "1px");
  layer.rule({cls("daisy-ui"), cls("join-item")}).set("border-radius", "0");
  layer.rule({cls("daisy-ui"), cls("join-item").state("first-child")}).set({
      {"border-top-left-radius", "var(--radius-field)"},
      {"border-bottom-left-radius", "var(--radius-field)"},
  });
  layer.rule({cls("daisy-ui"), cls("join-item").state("last-child")}).set({
      {"border-top-right-radius", "var(--radius-field)"},
      {"border-bottom-right-radius", "var(--radius-field)"},
  });
  layer.rule({cls("daisy-ui"), cls("kbd")}).set({
      {"background-color", "var(--daisy-base)"},
      {"border", "1px solid var(--daisy-field-border)"},
      {"border-bottom", "3px solid var(--daisy-field-border)"},
      {"border-radius", "var(--radius-field)"},
      {"padding", "3px 7px"},
      {"font-family", "monospace"},
  });
  layer.rule({cls("daisy-ui"), cls("list-row")}).set({
      {"width", "100%"},
      {"box-sizing", "border-box"},
  });
  layer.rule({cls("daisy-ui"), cls("loading")}).set({
      {"width", "26px"},
      {"height", "26px"},
      {"color", "var(--daisy-primary)"},
  });
  layer.rule({cls("daisy-ui"), cls("mask")}).set("overflow", "hidden");
  layer.rule({cls("daisy-ui"), cls("mask-circle")}).set({
      {"width", "62px"},
      {"height", "62px"},
      {"border-radius", "31px"},
  });
  layer.rule({cls("daisy-ui"), cls("modal"), child_part("panel")}).set({
      {"border-radius", "var(--radius-box)"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("navbar")}).set("justify-content", "space-between");
  layer.rule({cls("daisy-ui"), cls("otp")}).set({
      {"font-family", "monospace"},
      {"letter-spacing", "4px"},
  });
  layer.rule({cls("daisy-ui"), cls("pagination")}).set("min-height", "36px");
  layer.rule({cls("daisy-ui"), cls("pagination"), child_part("page")}).set({
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
      {"border-color", "var(--daisy-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("pagination"), child_part("current")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"color", "var(--daisy-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("pagination"), child_part("highlight")}).set("background-color", "var(--daisy-base)");
  layer.rule({cls("daisy-ui"), cls("radial-progress")}).set({
      {"width", "68px"},
      {"height", "68px"},
      {"--radial-track", "var(--daisy-border)"},
      {"--radial-fill", "var(--daisy-primary)"},
  });
  layer.rule({cls("daisy-ui"), cls("radio"), child_part("circle")}).set({
      {"background-color", "var(--daisy-surface)"},
      {"border-color", "var(--daisy-field-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("radio"), child_part("dot")}).set("background-color", "var(--daisy-primary-content)");
  layer.rule({cls("daisy-ui"), cls("radio").state("checked"), child_part("circle")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"background-color", "AccentColor"},
  });
  layer.rule({cls("daisy-ui"), cls("range")}).set("min-height", "30px");
  layer.rule({cls("daisy-ui"), cls("range"), child_tag("track")}).set("background-color", "var(--daisy-border)");
  layer.rule({
      {cls("daisy-ui"), cls("range"), child_tag("fill")},
      {cls("daisy-ui"), cls("range"), child_tag("thumb")}
  }).set("background-color", "var(--daisy-primary)");
  layer.rule({cls("daisy-ui"), cls("rating"), cls("radio")}).set("min-height", "26px");
  layer.rule({cls("daisy-ui"), cls("skeleton")}).set({
      {"height", "20px"},
      {"border-radius", "var(--radius-box)"},
      {"background-color", "var(--daisy-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("skeleton-short")}).set("width", "65%");
  layer.rule({cls("daisy-ui"), cls("stack")}).set({
      {"position", "relative"},
      {"height", "58px"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("stack-layer")},
      {cls("daisy-ui"), cls("stack-top")}
  }).set({
      {"position", "absolute"},
      {"height", "34px"},
      {"border-radius", "var(--radius-box)"},
  });
  layer.rule({cls("daisy-ui"), cls("stack-layer")}).set({
      {"left", "16px"},
      {"right", "16px"},
      {"top", "18px"},
      {"background-color", "var(--color-base-300)"},
  });
  layer.rule({cls("daisy-ui"), cls("stack-layer").state("first-child")}).set({
      {"left", "28px"},
      {"right", "28px"},
      {"top", "24px"},
  });
  layer.rule({cls("daisy-ui"), cls("stack-top")}).set({
      {"left", "4px"},
      {"right", "4px"},
      {"top", "6px"},
      {"padding", "6px 12px"},
      {"background-color", "var(--color-primary)"},
      {"color", "var(--color-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("status")}).set({
      {"width", "10px"},
      {"height", "10px"},
      {"border-radius", "5px"},
      {"background-color", "var(--color-neutral)"},
  });
  layer.rule({cls("daisy-ui"), cls("status-success")}).set("background-color", "var(--color-success)");
  layer.rule({cls("daisy-ui"), cls("status-error")}).set("background-color", "var(--color-error)");
  layer.rule({cls("daisy-ui"), cls("steps")}).set("flex-wrap", "wrap");
  layer.rule({cls("daisy-ui"), cls("step")}).set({
      {"padding", "5px 7px"},
      {"border-bottom", "3px solid var(--daisy-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("step-primary")}).set("border-bottom-color", "var(--daisy-primary)");
  layer.rule({cls("daisy-ui"), cls("tabs")}).set({
      {"min-height", "42px"},
      {"background-color", "var(--daisy-surface)"},
  });
  layer.rule({cls("daisy-ui"), cls("tabs"), child_part("item")}).set("color", "var(--daisy-muted)");
  layer.rule({cls("daisy-ui"), cls("tabs"), child_part("selection")}).set("color", "var(--daisy-content)");
  layer.rule({cls("daisy-ui"), cls("tabs"), child_part("indicator")}).set("background-color", "var(--daisy-primary)");
  layer.rule({cls("daisy-ui"), cls("tab-content").attr("data-state", "inactive")}).set("display", "none");
  layer.rule({cls("daisy-ui"), cls("table")}).set({
      {"min-height", "116px"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("table"), child_part("header")}).set({
      {"background-color", "var(--daisy-base)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("table"), child_part("divider")}).set("color", "var(--daisy-border)");
  layer.rule({cls("daisy-ui"), cls("table"), child_part("stripe")}).set("background-color", "var(--daisy-base)");
  layer.rule({cls("daisy-ui"), cls("calendar")}).set({
      {"width", "100%"},
      {"height", "230px"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("calendar"), child_part("weekday")}).set("color", "var(--daisy-muted)");
  layer.rule({cls("daisy-ui"), cls("calendar"), child_part("selection")}).set({
      {"background-color", "var(--daisy-primary)"},
      {"color", "var(--daisy-primary-content)"},
  });
  layer.rule({cls("daisy-ui"), cls("text-rotate")}).set({
      {"font-size", "22px"},
      {"font-weight", "600"},
      {"color", "var(--daisy-primary)"},
  });
  layer.rule({cls("daisy-ui"), cls("textarea")}).set({
      {"min-height", "77px"},
      {"border-radius", "var(--radius-field)"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
      {"border-color", "var(--daisy-field-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("textarea"), child_part("placeholder")}).set("color", "var(--daisy-muted)");
  layer.rule({cls("daisy-ui"), cls("textarea").state("focus")}).set("border-color", "var(--daisy-focus)");
  layer.rule({cls("daisy-ui"), cls("timeline")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"gap", "8px"},
      {"padding-left", "12px"},
      {"border-left", "3px solid var(--daisy-primary)"},
  });
  layer.rule({cls("daisy-ui"), cls("toast")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"align-items", "flex-end"},
  });
  layer.rule({cls("daisy-ui"), cls("tooltip")}).set({
      {"position", "relative"},
      {"align-self", "flex-start"},
  });
  layer.rule({cls("daisy-ui"), cls("tooltip-content")}).set({
      {"display", "none"},
      {"position", "absolute"},
      {"left", "0"},
      {"top", "42px"},
      {"width", "128px"},
      {"z-index", "2"},
      {"padding", "6px 8px"},
      {"border-radius", "var(--radius-field)"},
      {"background-color", "var(--color-neutral)"},
      {"color", "var(--color-neutral-content)"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("tooltip"), child_tag("button").state("hover"), cls("tooltip-content").with_via(StyleRelation::Previous)},
      {cls("daisy-ui"), cls("tooltip"), child_tag("button").state("focus-visible"), cls("tooltip-content").with_via(StyleRelation::Previous)}
  }).set("display", "block");
  layer.rule({cls("daisy-ui"), cls("validator-error")}).set("border-color", "var(--color-error)");
  layer.rule({cls("daisy-ui"), cls("validator-error").state("focus")}).set("border-color", "var(--color-error)");
  layer.rule({
      {cls("daisy-ui"), cls("mockup-browser")},
      {cls("daisy-ui"), cls("mockup-window")},
      {cls("daisy-ui"), cls("mockup-phone")},
      {cls("daisy-ui"), cls("mockup-code")}
  }).set({
      {"background-color", "var(--daisy-base)"},
      {"border", "1px solid var(--daisy-border)"},
      {"border-radius", "var(--radius-box)"},
      {"overflow", "hidden"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("mockup-browser")},
      {cls("daisy-ui"), cls("mockup-window")}
  }).set({
      {"display", "flex"},
      {"flex-direction", "column"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("mockup-toolbar")},
      {cls("daisy-ui"), cls("mockup-browser-toolbar")}
  }).set({
      {"display", "flex"},
      {"align-items", "center"},
      {"box-sizing", "border-box"},
      {"min-height", "40px"},
      {"gap", "10px"},
      {"padding", "6px 10px"},
      {"border-bottom", "1px solid var(--daisy-border)"},
      {"border-start-start-radius", "var(--radius-box)"},
      {"border-start-end-radius", "var(--radius-box)"},
      {"background-color", "var(--color-base-300)"},
      {"font-size", "12px"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-controls")}).set({
      {"display", "flex"},
      {"gap", "4px"},
      {"flex-shrink", "0"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-controls"), child_tag("span")}).set({
      {"width", "6px"},
      {"height", "6px"},
      {"border-radius", "3px"},
      {"background-color", "currentColor"},
      {"opacity", "0.5"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-address")}).set({
      {"flex", "1"},
      {"min-width", "0"},
      {"padding", "3px 8px"},
      {"border-radius", "var(--radius-field)"},
      {"background-color", "var(--daisy-surface)"},
      {"color", "var(--daisy-content)"},
      {"overflow-wrap", "anywhere"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-content")}).set({
      {"box-sizing", "border-box"},
      {"min-height", "88px"},
      {"padding", "14px"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-code")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"gap", "6px"},
      {"box-sizing", "border-box"},
      {"min-height", "130px"},
      {"padding", "12px"},
      {"background-color", "var(--color-neutral)"},
      {"color", "var(--color-neutral-content)"},
      {"font-family", "monospace"},
      {"font-size", "13px"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-code"), child_cls("mockup-controls")}).set("margin-bottom", "4px");
  layer.rule({cls("daisy-ui"), cls("mockup-code-line")}).set({
      {"display", "flex"},
      {"gap", "8px"},
      {"min-width", "0"},
      {"overflow-wrap", "anywhere"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-code-prefix")}).set({
      {"width", "12px"},
      {"flex-shrink", "0"},
      {"opacity", "0.7"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-phone")}).set({
      {"display", "flex"},
      {"flex-direction", "column"},
      {"align-self", "center"},
      {"box-sizing", "border-box"},
      {"width", "124px"},
      {"max-width", "100%"},
      {"height", "204px"},
      {"gap", "7px"},
      {"padding", "7px"},
      {"border", "4px solid var(--daisy-field-border)"},
      {"border-radius", "20px"},
  });
  layer.rule({
      {cls("daisy-ui"), cls("mockup-camera")},
      {cls("daisy-ui"), cls("mockup-phone-camera")}
  }).set({
      {"align-self", "center"},
      {"flex-shrink", "0"},
      {"width", "28px"},
      {"height", "6px"},
      {"border-radius", "3px"},
      {"background-color", "var(--daisy-field-border)"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-phone-display")}).set({
      {"display", "flex"},
      {"flex", "1"},
      {"flex-direction", "column"},
      {"gap", "6px"},
      {"padding", "9px"},
      {"border-radius", "12px"},
      {"background-color", "var(--daisy-surface)"},
      {"font-size", "12px"},
      {"overflow-wrap", "anywhere"},
  });
  layer.rule({cls("daisy-ui"), cls("mockup-phone-display"), child_tag("h4")}).set({
      {"font-size", "13px"},
      {"font-weight", "700"},
  });
  return layer;
}
} // namespace

const gUIkits::StyleLayerSpec& daisyui_style_layer() {
  static const gUIkits::StyleLayerSpec layer = build_layer();
  return layer;
}

} // namespace gUIkits
