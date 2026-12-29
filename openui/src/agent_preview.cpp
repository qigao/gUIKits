#include <openui/agent_preview.h>
#include "agent_actions.h"
#include "openui_group_view.h"
#include "reading_line.h"
#include <markdown/renderer.h>
#include <gChart/markdown_chart.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/components/badge_widget.h>
#include <gUIkits/components/card_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/markdown_viewport.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/spinner_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <gUIkits/components/tree_widget.h>
#include <gUIkits/components/virtualized_list_widget.h>
#include <gUIkits/keyed_repeater.h>
#include <gUIkits/event.h>
#include <gUIkits/stream_scroll_follow.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace openui {

gUIkits::StyleLayerSpec agent_preview_styles() {
  using namespace gUIkits::style;
  gUIkits::StyleLayerSpec layer;
  layer.rule({cls("agent-viewport")}).apply("w-full h-full min-h-[0] overflow-auto");
  layer.rule({cls("agent-transcript")}).apply("flex flex-col w-full h-full min-h-[0] gap-[16px] overflow-auto");
  layer.rule({cls("agent-message")}).apply("flex flex-col w-full shrink-0 gap-[12px]");
  layer.rule({cls("agent-markdown")}).apply("flex flex-col w-full shrink-0");
  layer.rule({cls("agent-markdown").attr("data-surface","card")})
      .apply("box-border p-[14px] bg-[#f8fafc] rounded-[10px]");
  layer.rule({cls("agent-markdown").attr("data-surface","sunk")})
      .apply("box-border p-[14px] bg-[#e6edf7] rounded-[10px]");
  layer.rule({cls("agent-markdown"), cls("md-p")}).apply("flex flex-wrap shrink-0");
  layer.rule({cls("agent-markdown"), cls("md-img-loaded")}).apply("shrink-0").set({
      {"width", "var(--md-img-w)"}, {"height", "var(--md-img-h)"}});
  layer.rule({cls("agent-markdown"), cls("md-img-loaded"), tag("span")}).apply("hidden");
  layer.rule({cls("agent-markdown"), cls("md-header")}).apply("flex text-[20px] shrink-0");
  layer.rule({cls("agent-markdown"), cls("md-code-block")}).apply("flex flex-col shrink-0");
  layer.rule({cls("agent-markdown"), cls("md-code-line")}).apply("flex h-[22px] shrink-0");
  layer.rule({cls("agent-markdown"), cls("md-chart-block")}).apply("w-full h-[280px] shrink-0");
  layer.rule({cls("agent-markdown"), cls("md-diagram-block")}).set({
      {"height", "auto"}, {"aspect-ratio", "var(--md-diagram-ratio, auto)"},
      {"min-height", "96px"}, {"max-height", "clamp(96px, var(--md-diagram-max-h, 96px), 360px)"}});
  layer.rule({cls("agent-markdown"), cls("md-chart-block"), cls("md-code-line")}).apply("hidden");
  layer.rule({cls("agent-markdown"), cls("md-chart-error")}).set("padding-top", "32px");
  layer.rule({cls("agent-error")}).set("border-left", "3px solid #be123c");
  layer.rule({cls("agent-card")}).apply("flex flex-col w-full box-border shrink-0 p-[16px] gap-[8px] rounded-[10px] bg-[#f8fafc] text-[#172033]");
  layer.rule({cls("agent-title")}).apply("h-[26px] text-[17px]").set("font-weight", "700");
  layer.rule({cls("agent-label")}).apply("min-h-[22px] shrink-0");
  layer.rule({cls("agent-label").attr("data-size", "small")}).apply("text-[13px] text-[#4b617b] min-h-[18px]");
  layer.rule({cls("agent-label").attr("data-size", "small-heavy")}).apply("text-[13px]").set("font-weight", "700");
  layer.rule({cls("agent-label").attr("data-size", "large")}).apply("text-[20px] min-h-[27px]");
  layer.rule({cls("agent-label").attr("data-size", "large-heavy")}).apply("text-[23px] min-h-[28px]").set("font-weight", "700");
  layer.rule({cls("agent-label").attr("data-size", "heading")}).apply("text-[18px] min-h-[25px]").set("font-weight", "700");
  layer.rule({cls("agent-heading")}).apply("flex flex-col w-full min-w-[0] shrink-0 gap-[2px]");
  layer.rule({cls("agent-subtitle")}).apply("text-[14px] text-[#4b617b] min-h-[19px] shrink-0");
  layer.rule({cls("agent-row"), cls("agent-card")}).max_width(480).apply("p-[8px] gap-[4px]");
  layer.rule({cls("agent-card"), cls("agent-label").attr("data-size", "large-heavy")})
      .max_width(480).apply("text-[16px] min-h-[22px]");
  layer.rule({cls("agent-metric")}).apply("flex flex-col gap-[4px] w-full shrink-0");
  layer.rule({cls("agent-progress")}).apply("h-[10px] w-full shrink-0");
  layer.rule({cls("agent-progress"), child_part("track")}).apply("bg-[#dbe4f0] rounded-[4px]");
  layer.rule({cls("agent-progress"), child_part("fill")}).apply("bg-[#2563eb] rounded-[4px]");
  layer.rule({cls("agent-badge")}).apply("w-[112px] h-[28px] rounded-[14px] text-white shrink-0");
  layer.rule({cls("agent-badge").attr("data-size","sm")}).apply("w-[88px] h-[24px] text-[13px]");
  layer.rule({cls("agent-badge").attr("data-size","md")}).apply("w-[96px]");
  layer.rule({cls("agent-badge").attr("data-size","lg")}).apply("h-[32px] text-[16px]");
  layer.rule({cls("agent-neutral")}).apply("bg-[#475569]");
  layer.rule({cls("agent-green")}).apply("bg-[#047857]");
  layer.rule({cls("agent-yellow")}).apply("bg-[#92400e]");
  layer.rule({cls("agent-red")}).apply("bg-[#be123c]");
  layer.rule({cls("agent-blue")}).apply("bg-[#1d4ed8]");
  // TableWidget paints a fixed-height row. Keep cell text on one line, and
  // leave room for a flag plus a short CJK label in a narrow three-column report.
  layer.rule({cls("agent-table")}).apply("w-full box-border h-[204px] shrink-0 bg-white text-[#172033] rounded-[8px] "
                                         "whitespace-nowrap text-ellipsis")
      .set("border", "1px solid #dbe4f0");
  layer.rule({cls("agent-table")}).max_width(440).apply("text-[14px]");
  layer.rule({cls("agent-table"), child_part("header")}).apply("bg-[#e6edf7] text-[#163154]");
  layer.rule({cls("agent-table"), child_part("row")}).apply("text-[#172033]");
  layer.rule({cls("agent-table"), child_part("stripe")}).apply("bg-[#f8fafc]");
  layer.rule({cls("agent-table"), child_part("highlight")}).apply("bg-[#edf2f7] text-[#172033]");
  layer.rule({cls("agent-table"), child_part("selection")}).apply("bg-[#dbeafe] text-[#163154]");
  layer.rule({cls("agent-table"), child_part("divider")}).apply("text-[#dbe4f0]");
  // Let a short streamed report grow in the page before the table itself
  // needs to scroll. Larger result sets keep a bounded viewport.
  for (int rows = 1; rows <= 8; ++rows)
    layer.rule({cls("agent-table").attr("data-visible-rows", std::to_string(rows))})
        .set("height",std::to_string(44 + rows * 40) + "px");
  layer.rule({cls("agent-chart")}).apply("w-full h-[280px] shrink-0");
  layer.rule({cls("agent-diagram")}).apply("w-full min-h-[96px] max-h-[360px] shrink-0");
  layer.rule({cls("agent-asset")}).apply("w-full shrink-0 min-h-[24px]");
  layer.rule({cls("agent-asset").attr("data-image-state", "loaded")}).apply("h-[144px]");
  layer.rule({cls("agent-divider")}).apply("w-full h-[1px] bg-[#dbe4f0] shrink-0");
  layer.rule({cls("agent-divider").attr("aria-orientation","vertical")})
      .apply("w-[1px] h-[32px]").set("flex","0 0 1px");
  layer.rule({cls("agent-list")}).apply("w-full h-[120px] shrink-0 overflow-hidden");
  layer.rule({cls("agent-tree")}).apply("w-full h-[160px] shrink-0");
  layer.rule({cls("agent-row")}).apply("flex flex-row w-full min-w-[0] gap-[12px] shrink-0")
      .set("align-items", "start");
  layer.rule({cls("agent-row-item")}).set({{"flex", "1 1 0px"}, {"min-width", "0px"}});
  layer.rule({cls("agent-column")}).apply("flex flex-col w-full min-w-[0] gap-[8px] shrink-0");
  layer.rule({cls("agent-column").attr("role","table")})
      .apply("box-border gap-[0px] rounded-[8px] overflow-auto").set("border","1px solid #dbe4f0");
  layer.rule({cls("agent-row").attr("role","row")})
      .apply("items-center box-border p-[8px] gap-[8px]")
      .set({{"border-bottom","1px solid #e6edf7"}, {"min-width","var(--agent-row-width)"}});
  layer.rule({cls("agent-row").attr("data-heading","true")})
      .apply("bg-[#e6edf7] text-[#163154]").set("font-weight","700");
  layer.rule({cls("agent-row").attr("role","row"),cls("agent-action")}).apply("h-[34px]");
  layer.rule({cls("agent-card").attr("data-surface", "sunk")}).apply("bg-[#e6edf7]");
  for (const auto* container : {"agent-row", "agent-column", "agent-card"}) {
    for (const auto& [key, value] : {std::pair{"none","0px"}, {"xs","4px"}, {"s","8px"},
                                     {"m","12px"}, {"l","16px"}, {"xl","24px"}, {"2xl","32px"}})
      layer.rule({cls(container).attr("data-gap", key)}).set("gap", value);
    for (const auto* key : {"start", "center", "end", "stretch", "baseline"})
      layer.rule({cls(container).attr("data-align", key)}).set("align-items", key);
    for (const auto& [key, value] : {std::pair{"start","start"}, {"center","center"}, {"end","end"},
                                     {"between","space-between"}, {"around","space-around"}, {"evenly","space-evenly"}})
      layer.rule({cls(container).attr("data-justify", key)}).set("justify-content", value);
  }
  layer.rule({cls("agent-wrap")}).apply("flex-wrap");
  layer.rule({cls("agent-wrap-item")}).set({{"flex", "1 1 140px"}, {"width","140px"}, {"min-width", "0px"}});
  layer.rule({cls("agent-grid")}).apply("grid w-full min-w-[0] gap-[12px] shrink-0")
      .set("align-items", "start");
  for (int columns = 1; columns <= 4; ++columns) {
    const auto count = std::to_string(columns);
    layer.rule({cls("agent-grid-" + count)})
        .set("grid-template-columns", "repeat(" + count + ", minmax(0, 1fr))");
  }
  layer.rule({cls("agent-grid").attr("data-responsive","true")}).max_width(560)
      .set("grid-template-columns", "repeat(1, minmax(0, 1fr))");
  layer.rule({cls("agent-tabs")}).apply("w-full min-w-[0] h-[40px] shrink-0 text-center whitespace-nowrap text-ellipsis");
  layer.rule({cls("agent-tabs").attr("data-state","empty")}).apply("hidden");
  layer.rule({cls("agent-waiting")}).apply("w-full h-[48px] shrink-0 text-[#2563eb]");
  layer.rule({cls("agent-panel")}).apply("flex flex-col w-full min-w-[0] shrink-0");
  layer.rule({cls("agent-panel").attr("aria-hidden", "true")}).apply("hidden");
  layer.rule({cls("agent-disclosure")}).apply("w-full h-[44px] shrink-0 text-[#172033]");
  layer.rule({cls("agent-disclosure").state("focus-visible")}).set("outline", "2px solid #2563eb");
  layer.rule({cls("agent-tabs").state("focus-visible")}).set("outline", "2px solid #2563eb");
  layer.rule({cls("agent-form")}).apply("flex flex-col w-full box-border shrink-0 gap-[12px] p-[16px] rounded-[10px] bg-[#f8fafc] text-[#172033]");
  layer.rule({cls("agent-field")}).apply("flex flex-col w-full shrink-0 gap-[4px]");
  for (int columns = 1; columns <= 6; ++columns) {
    const auto count = std::to_string(columns);
    layer.rule({cls("agent-field").attr("data-columns",count)})
        .apply("grid w-full min-w-[0] gap-[6px] overflow-auto")
        .set("grid-template-columns","repeat(" + count + ", minmax(112px, 1fr))");
    if (columns <= 3)
      layer.rule({cls("agent-field").attr("data-columns",count)}).max_width(520)
          .set("grid-template-columns","repeat(" + count + ", minmax(80px, 1fr))");
  }
  layer.rule({cls("agent-input")}).apply("w-full box-border h-[40px] shrink-0 bg-white text-[#172033] rounded-[6px]")
      .set("border", "1px solid #94a3b8");
  layer.rule({cls("agent-textarea")}).apply("p-[10px]");
  layer.rule({cls("agent-input").attr("aria-invalid", "true")}).set("border", "1px solid #be123c");
  layer.rule({cls("agent-field-error")}).apply("text-[#be123c]");
  layer.rule({cls("agent-sized")}).set("height", "var(--agent-height)");
  layer.rule({cls("agent-check")}).apply("w-full h-[32px] shrink-0");
  layer.rule({cls("agent-check"), child_part("box")}).apply("bg-white rounded-[4px]")
      .set("border","2px solid #64748b");
  layer.rule({cls("agent-check").state("checked"), child_part("box")})
      .apply("bg-[#1d4ed8]").set("border-color","#1d4ed8");
  layer.rule({cls("agent-check"), child_part("track")}).apply("bg-[#64748b]");
  layer.rule({cls("agent-check").state("checked"), child_part("track")}).apply("bg-[#1d4ed8]");
  layer.rule({cls("agent-radio")}).apply("gap-[8px] overflow-hidden");
  layer.rule({cls("agent-radio"), child_part("circle")}).apply("bg-white").set("border", "2px solid #64748b");
  layer.rule({cls("agent-radio").state("checked"), child_part("circle")})
      .apply("bg-[#1d4ed8]").set("border-color", "#1d4ed8");
  for (auto* choices : {"chips", "cards"})
    layer.rule({cls("agent-field").attr("data-choice", choices)})
        .apply("flex flex-row flex-wrap gap-[8px] min-w-[0]");
  layer.rule({cls("agent-choice")}).apply("box-border bg-white gap-[8px] overflow-hidden text-[#172033]")
      .set("border", "1px solid #94a3b8");
  layer.rule({cls("agent-choice").state("hover")}).set("border-color","#2563eb");
  layer.rule({cls("agent-choice").state("checked")}).apply("bg-[#eff6ff] text-[#1e40af]")
      .set("border-color","#2563eb");
  layer.rule({cls("agent-choice").attr("aria-disabled","true")}).apply("bg-[#f1f5f9] text-[#526781]")
      .set("border-color","#cbd5e1");
  layer.rule({cls("agent-choice"), child_part("label")}).apply("overflow-hidden");
  layer.rule({cls("agent-choice"), child_part("subtitle")})
      .apply("overflow-hidden text-[13px] text-[#4b617b]").set("text-align","left");
  layer.rule({cls("agent-chip")}).apply("rounded-[18px] h-[36px] min-w-[0]")
      .set({{"flex", "0 1 auto"}, {"width","auto"}, {"max-width","100%"}});
  layer.rule({cls("agent-option")}).apply("rounded-[8px] h-[64px] min-w-[0]")
      .set({{"flex","1 1 176px"}, {"width","176px"}});
  layer.rule({cls("agent-option"), child_part("label")}).set("font-weight","700");
  layer.rule({cls("agent-slider")}).apply("w-full h-[36px] shrink-0");
  layer.rule({cls("agent-slider"), child_part("track")}).apply("bg-[#dbe4f0] rounded-[4px]");
  layer.rule({cls("agent-slider"), child_part("fill")}).apply("bg-[#2563eb] rounded-[4px]");
  layer.rule({cls("agent-slider"), child_part("thumb")}).apply("bg-[#1d4ed8] rounded-[8px]");
  layer.rule({cls("agent-action")}).apply("w-full h-[40px] shrink-0 bg-[#1d4ed8] text-white rounded-[6px]");
  layer.rule({cls("agent-action").attr("data-variant","secondary")}).apply("bg-[#e6edf7] text-[#163154]");
  layer.rule({cls("agent-action").attr("data-variant","ghost")}).apply("bg-white text-[#1d4ed8]");
  layer.rule({cls("agent-action").attr("data-variant","destructive")}).apply("bg-[#be123c]");
  layer.rule({cls("agent-action").attr("aria-disabled", "true")}).apply("bg-[#64748b] text-white");
  for (const auto* name : {"agent-input", "agent-check", "agent-action", "agent-slider"})
    layer.rule({cls(name).state("focus-visible")}).set("outline", "2px solid #2563eb");
  return layer;
}

struct ProjectionFailed {};

class AgentRange final : public gUIkits::MarkdownWidget {
public:
  bool project(gUIkits::Element& host, const Document& document,
               size_t first, size_t end, bool finished, size_t& remaining,
               const std::shared_ptr<const ImageMap>& images) {
    gUIkits::MarkdownViewport window;
    window.first = first;
    window.end = end;
    renderer_.detach();
    const bool ok = apply_prepared(host, document, window);
    if (ok) first_block_ = first;
    renderer_.rebuild_range(host, finished, remaining, images);
    return ok;
  }
  // A projected range has one direct child per top-level Markdown block.
  // Use document ordinals so an anchor never depends on a retained child.
  const gUIkits::Element* block(size_t ordinal) const {
    const auto* host = host_element();
    if (!host || ordinal < first_block_ || ordinal - first_block_ >= host->child_count()) return nullptr;
    return host->child_at(ordinal - first_block_);
  }
  size_t reading_block(float& offset) const {
    const auto* host = host_element();
    if (!host) return std::string::npos;
    // Markdown stacks its blocks vertically. Avoid a linear scan over a long
    // response on every update while the reader is near the bottom.
    size_t first = 0, end = host->child_count();
    while (first < end) {
      const size_t mid = first + (end - first) / 2;
      const auto* child = host->child_at(mid);
      if (child->y() + child->height() <= offset) first = mid + 1;
      else end = mid;
    }
    if (first == host->child_count()) return std::string::npos;
    offset -= host->child_at(first)->y();
    return first_block_ + first;
  }
  void refresh_images(bool finished, size_t& remaining, const std::shared_ptr<const ImageMap>& images) {
    auto& host = *host_element();
    renderer_.rebuild_range(host, finished, remaining, images);
    host.mark_paint_dirty();
  }
  void display(gUIkits::Element& host, const Document& document, bool changed,
               const std::shared_ptr<const ImageMap>& images) {
    if (!changed && nested_images_ == images) return;
    if (changed) {
      renderer_.detach();
      if (!apply_prepared(host, document)) throw ProjectionFailed{};
    }
    nested_images_ = images;
    size_t remaining = 0;
    renderer_.rebuild_range(host, true, remaining, images, true);
    host.mark_paint_dirty();
  }
  bool needs_frame_update(const gUIkits::Element& host) const override {
    return projection_pending() || renderer_.needs_frame_update() || renderer_.needs_image_resize(host);
  }
  void retire() {
    // The repeater retains this widget. Release the previous full document
    // and plot cache when the last pending code block turns into a control.
    renderer_.reset();
    nested_images_.reset();
    set_markdown({});
    if (auto* host = host_element()) MarkdownWidget::update(0, *host);
  }
  void update(float delta, gUIkits::Element& host) override {
    MarkdownWidget::update(delta, host);
    renderer_.resize(host);
    if (renderer_.needs_frame_update()) {
      renderer_.update(delta);
      host.mark_paint_dirty();
    }
  }
  void emit_render_commands(const gUIkits::Element& host,
                            gUIkits::RenderCommandList& out) override {
    renderer_.paint(host, out);
  }

private:
  size_t first_block_ = 0;
  markdown::Renderer renderer_;
  std::shared_ptr<const ImageMap> nested_images_;
};

namespace {
using namespace gUIkits;
using Control = std::shared_ptr<const AgentControl>;

// A host or the focus manager may scroll after publication. Layout can also
// clamp the old offset when content shrinks, which still permits restoration.
bool scroll_moved(const Element& viewport, float previous_y) {
  return std::abs(viewport.scroll_y() - std::min(previous_y, viewport.max_scroll_y())) > .5f;
}

bool valid_options(const ScrollOptions& options) {
  return std::isfinite(options.anchor_offset) && options.anchor_offset >= 0 &&
         std::isfinite(options.tail_threshold) && options.tail_threshold >= 0;
}

float reading_inset(const Element& viewport, const ScrollOptions& options) {
  return std::min(options.anchor_offset, std::max(0.f, viewport.height() - 1.f));
}

bool near_tail(const Element& viewport, const ScrollOptions& options) {
  // A resize can still clamp the reader to the exact end with following
  // disabled. Only automatic following uses the configured tolerance.
  const float tolerance = options.follow_tail ? options.tail_threshold : 0.f;
  return StreamScrollFollow::before_content_update(viewport, tolerance).was_at_tail;
}

// A paused or finished response can reflow without publishing anything.
// Keep the last measured reading point through a sequence of resizes, even
// when an intermediate size leaves no scroll range. Only a publication or a
// new scroll needs a fresh lookup. Idle paint frames just compare geometry.
template<class Anchor>
struct ResizePosition {
  std::optional<Anchor> saved;
  float width = -1, height = -1, y = 0, extent = 0;
  bool keep_position = false;

  // A resize can put a reader at the bottom without their choosing to
  // follow. A wider line can also start before the original word. Keep
  // both kinds of reading intent through the next publication.
  std::optional<Anchor> before_update(const Element& viewport) const {
    if (!keep_position || !saved || scroll_moved(viewport, y)) return {};
    auto result = saved;
    result->previous_y = viewport.scroll_y();
    return result;
  }

  // Move the current reading point to a new inset once, at the next layout.
  // A batch already in flight owns the last valid pre-publication geometry.
  template<class Capture>
  void configure(const Element& viewport, std::optional<Anchor>& pending,
                 ScrollOptions current, ScrollOptions next, Capture capture) {
    const bool follow_changed = current.follow_tail != next.follow_tail ||
                                current.tail_threshold != next.tail_threshold;
    if (!follow_changed && current.anchor_offset == next.anchor_offset) return;
    if (pending) {
      // The first publication can precede the viewport's first style pass.
      // In that case the previous document was empty and at its end.
      if (follow_changed && pending->following() &&
          (!next.follow_tail || (viewport.is_scroll_container() && !near_tail(viewport, next)))) {
        pending.reset();
        *this = {};
      }
      return;
    }
    if (follow_changed && (viewport.can_scroll_y() || (saved && saved->following())))
      keep_position = false;
    next.anchor_offset = current.anchor_offset;
    pending = capture(next);
  }

  template<class Capture, class Restore>
  void update(Element& viewport, std::optional<Anchor>& pending, ScrollOptions options,
              Capture capture, Restore restore) {
    if (!viewport.is_scroll_container()) {
      pending.reset();
      *this = {};
      return;
    }
    const bool resized = width != viewport.width() || height != viewport.height();
    auto apply = [&](Anchor& anchor) {
      const float target = restore(anchor);
      viewport.set_scroll_offset(viewport.scroll_x(), target);
      // A reflow can also put the reading point just inside the follow
      // tolerance, even when the requested offset itself was reachable.
      return anchor.tracks_line() || near_tail(viewport, options);
    };
    if (pending) {
      auto change = std::exchange(pending, std::nullopt);
      const bool resizing = keep_position || (resized && width >= 0);
      keep_position = false;
      if (!scroll_moved(viewport, change->previous_y)) {
        const bool keep = apply(*change);
        keep_position = resizing && keep;
      }
      if (keep_position) saved = std::move(change);
      else saved = capture();
    } else if (resized && saved && !scroll_moved(viewport, y)) {
      keep_position = apply(*saved);
    } else if (resized || y != viewport.scroll_y() || extent != viewport.scroll_content_height()) {
      keep_position = false;
      saved = capture();
    } else {
      return;
    }
    width = viewport.width();
    height = viewport.height();
    y = viewport.scroll_y();
    extent = viewport.scroll_content_height();
  }
};

class AgentImage final : public LabelWidget {
public:
  void display(Element& host, const AgentControl& node, const std::shared_ptr<const ImageMap>& approved) {
    std::shared_ptr<const Image> next;
    if (approved) {
      auto it = approved->find(node.image_key);
      if (it != approved->end()) next = std::shared_ptr<const Image>(approved, &it->second);
    }
    const auto alt = node.text.empty() ? std::string("Image") : node.text;
    if (image_ == next && text() == alt) return;
    image_ = std::move(next);
    set_text(alt);
    host.set_attribute("role", "img");
    host.set_attribute("aria-label", alt);
    host.set_attribute("data-image-state", image_ ? "loaded" : "alt");
    host.mark_paint_dirty();
  }
  void clear(Element& host) {
    image_.reset();
    set_text({});
    host.remove_attribute("aria-label");
    host.remove_attribute("data-image-state");
  }
  void emit_render_commands(const Element& host, RenderCommandList& commands) override {
    if (!image_) return LabelWidget::emit_render_commands(host, commands);
    const float width = static_cast<float>(image_->width), height = static_cast<float>(image_->height);
    const float scale = std::min(host.width() / width, host.height() / height);
    const float w = width * scale, h = height * scale;
    const float x = std::floor((host.width() - w) * .5f), y = std::floor((host.height() - h) * .5f);
    if (!image_->svg_data.empty()) commands.draw_svg_data(image_->svg_data, x, y, w, h);
    else commands.draw_image(image_->path, x, y, w, h);
  }
private:
  std::shared_ptr<const Image> image_;
};

class AgentChart final : public Widget {
public:
  void enable(Element& host, bool enabled) {
    if (enabled_ && !enabled) reset_interaction(host);
    enabled_ = enabled;
  }
  void display(Element& host, const AgentControl& node) {
    if (node.text == previous_ && node.diagram_language == language_ && node.diagram_draft == draft_) return;
    if (enabled_ && plot_) reset_interaction(host);
    if (node.diagram_draft && (!draft_ || node.diagram_language != language_ ||
        node.text.compare(0, previous_.size(), previous_) != 0))
      plot_.reset();
    draft_ = node.diagram_draft;
    previous_ = node.text;
    language_ = node.diagram_language;
    try {
      const char* state = "completed";
      if (node.kind == AgentKind::Diagram) {
        // Reuse the fenced-diagram recorder and the host's text metrics.
        host.set_attribute("data-diagram-language", language_);
        host.set_attribute("aria-label", language_ + " diagram");
        auto next = draft_ ? gChart::api::preview_markdown_diagram(host, language_, previous_)
                           : gChart::api::create_markdown_diagram(host, language_, previous_);
        if (draft_) state = plot_ ? "updating" : next ? "ready" : "pending";
        if (next) {
          next->bind_host_element(&host);
          plot_ = std::move(next);
        }
        if (!plot_) host.set_attribute("aria-label", "Receiving " + language_ + " diagram");
      } else {
        // OpenUI data cannot supply asset paths to the plotting backend.
        auto change = gChart::api::update_markdown_chart(plot_, previous_, 640, 280, {});
        if (change == gChart::api::PlotUpdate::Created) plot_->bind_host_element(&host);
      }
      host.set_attribute("data-chart-state", state);
      host.remove_attribute("title");
    } catch (const std::exception& e) {
      plot_.reset();
      host.set_attribute("data-chart-state", "error");
      host.set_attribute("title", e.what());
      if (!language_.empty()) host.set_attribute("aria-label", language_ + " diagram: " + e.what());
    }
    if (node.kind == AgentKind::Diagram) host.mark_layout_dirty();
    host.mark_paint_dirty();
  }
  void clear(Element& host) {
    enable(host, false);
    previous_.clear();
    language_.clear();
    draft_ = false;
    plot_.reset();
  }
  const char* type_name() const override { return "AgentChart"; }
  bool measure_intrinsic_size(const Element& host, float width, float height,
                              float& out_width, float& out_height) const override {
    return !language_.empty() && plot_ &&
           plot_->measure_intrinsic_size(host, width, height, out_width, out_height);
  }
  bool handle_event(const Event& event, Element& host) override {
    return enabled_ && plot_ && plot_->handle_event(event, host);
  }
  std::optional<UiActivatedItem> activated_item(const Element& host, const Event& event) const override {
    if (!enabled_ || !plot_) return std::nullopt;
    return plot_->activated_item(host, event);
  }
  void sync_host_semantics_for_layout(Element& host) override {
    if (plot_) plot_->sync_host_semantics_for_layout(host);
  }
  bool needs_frame_update(const Element& host) const override {
    return plot_ && plot_->needs_frame_update(host);
  }
  void update(float delta, Element& host) override {
    if (plot_) { plot_->update(delta, host); host.mark_paint_dirty(); }
  }
  void emit_render_commands(const Element& host, RenderCommandList& commands) override {
    if (plot_) plot_->emit_render_commands(host, commands);
    else commands.draw_text(draft_ ? "Receiving diagram…" :
                            language_.empty() ? "Unable to render chart" : "Unable to render diagram",
                            12, 8, host.computed_style().font_family,
                            13, true, host.computed_style().text_color);
  }
private:
  // Pooled chart elements outlive their data and can switch message owners.
  // End a drag and remove the old datum before mounting another option.
  void reset_interaction(Element& host) {
    if (plot_) {
      Event leave{};
      leave.type = EventType::MouseLeave;
      plot_->handle_event(leave, host);
    }
    host.remove_attribute("data-chart-selection");
    host.remove_attribute("data-chart-selection-series");
    host.remove_attribute("data-chart-last-event");
  }
  bool enabled_ = false;
  bool draft_ = false;
  std::string previous_, language_;
  std::unique_ptr<Widget> plot_;
};

struct Part {
  std::string key;
  size_t first, end;
  size_t control = std::string::npos;
};

// A heading is still one label in a snapshot. Keep a distinct native
// layout in the repeater so a recycled plain label never inherits a subtitle.
constexpr size_t heading_layout = static_cast<size_t>(AgentKind::Diagram) + 1;
size_t layout_key(const AgentControl& node) {
  return node.kind == AgentKind::Label && node.openui_info && node.openui_info->title_bytes ?
         heading_layout : static_cast<size_t>(node.kind);
}

std::vector<Part> partition(const AgentSnapshot& model) {
  std::vector<Part> parts;
  size_t start = 0, ordinal = 0, interval = 0;
  auto prose = [&](size_t end) {
    if (end > start) parts.push_back({"text-" + std::to_string(interval), start, end});
  };
  for (const auto& block : model.blocks) {
    const bool valid = block.state == AgentBlockState::Preview ||
                       block.state == AgentBlockState::Committed;
    if (valid) {
      prose(block.block);
      if (block.creates) {
        const auto key = layout_key(*model.controls.at(block.target));
        parts.push_back({"control-" + std::to_string(key) + "-" + std::to_string(ordinal),
                         0, 0, block.target});
      }
      start = block.block + 1;
      interval = ordinal + 1;
    }
    ++ordinal;
  }
  prose(MarkdownWidget::block_count(model.document));
  return parts;
}

void add_branch(TreeWidget& tree, const AgentItem& item, TreeNode* parent = nullptr) {
  const auto node = tree.add_node(item.key, item.text, parent);
  for (const auto& child : item.children) add_branch(tree, child, node.get());
}

// The native accordion paints a fixed-height section. Give each section a
// native header and a sibling layout page so content can grow independently.
class Disclosure final : public AccordionWidget {
public:
  bool handle_event(const Event& event, Element& host) override {
    if (event.type == EventType::KeyDown && !host.has_state("disabled") &&
        (event.key == KeyCode::Enter || event.key == KeyCode::Space)) {
      if (const auto* key = host.attribute("data-panel-key")) toggle(*key);
      return true;
    }
    return AccordionWidget::handle_event(event, host);
  }
};

struct PanelView {
  Element* page;
  Element* header;
};

// The root can wrap a progress label or a tab strip and its pages.
struct Slot {
  AgentKind kind;
  Element* root = nullptr;
  Element* native = nullptr;
  Element* caption = nullptr;
  Element* subtitle = nullptr;
  Element* waiting = nullptr;
  size_t key() const { return subtitle ? heading_layout : static_cast<size_t>(kind); }
  Control previous;
  std::vector<Slot> children;
  std::vector<PanelView> panels;
  std::unique_ptr<UiKeyedRepeater> group;

  void clear_waiting() {
    if (!waiting || !waiting->parent()) return;
    waiting->widget_as<SpinnerWidget>()->stop();
    root->remove(waiting);
    root->remove_attribute("aria-busy");
  }
};

Slot create_slot(Box& box, const AgentControl& node) {
  const auto kind = node.kind;
  Slot slot{kind};
  auto& element = slot.native;
  switch (kind) {
    case AgentKind::RichText:
      element = box.create_widget<AgentRange>("div", "");
      element->add_class("agent-markdown");
      break;
    case AgentKind::Image:
      element = box.create_widget<AgentImage>("div", "");
      element->focusable = false;
      element->add_class("agent-asset");
      break;
    case AgentKind::Separator:
      element = box.create("div");
      element->add_class("agent-divider");
      break;
    case AgentKind::Diagram:
    case AgentKind::Chart:
      element = box.create_widget<AgentChart>("div", "");
      element->focusable = false;
      element->add_class(kind == AgentKind::Diagram ? "agent-diagram" : "agent-chart");
      element->set_attribute("role", "img");
      element->set_attribute("aria-label", "gCharts plot");
      break;
    case AgentKind::Form:
    case AgentKind::Button:
      element = box.create_widget<openui::detail::ActionButton>("button", "");
      element->add_class("agent-action");
      element->widget_as<openui::detail::ActionButton>()->enable(false);
      if (kind == AgentKind::Form) {
        slot.root = box.create("div");
        slot.root->set_attribute("role", "form");
        slot.root->add_class("agent-form");
        slot.caption = box.create_widget<LabelWidget>("label", "");
        slot.caption->add_class("agent-title");
        slot.root->append(slot.caption);
      }
      break;
    case AgentKind::Input:
    case AgentKind::TextArea:
    case AgentKind::FieldGroup:
    case AgentKind::Select:
      if (kind == AgentKind::FieldGroup) {
        element = box.create("div");
        element->add_class("agent-field");
        element->set_attribute("role", "group");
        // 5 selection styles, 32 radio options, 2 calendar fields, 6 headers, and up to
        // 64 positions per editable cell type (text, date, select).
        slot.group = std::make_unique<UiKeyedRepeater>(box, *element, 16 * 5 + 32 + 2 + 6 + 64 * 3);
      } else if (kind == AgentKind::TextArea) {
        element = box.create_widget<TextAreaWidget>("textarea", "");
        element->add_class("agent-textarea");
      }
      else if (kind == AgentKind::Input) element = box.create_widget<InputWidget>("input", "");
      else element = box.create_widget<SelectWidget>("select", "");
      if (!slot.group) {
        element->focusable = true;
        element->add_class("agent-input");
      }
      slot.root = box.create("div");
      slot.root->add_class("agent-field");
      slot.caption = box.create_widget<LabelWidget>("label", "");
      slot.caption->add_class("agent-label");
      slot.root->append(slot.caption);
      slot.root->append(element);
      break;
    case AgentKind::Checkbox:
      element = box.create_widget<CheckboxWidget>("checkbox", "");
      element->focusable = true;
      element->add_class("agent-check");
      break;
    case AgentKind::Label:
      element = box.create_widget<LabelWidget>("label", "");
      element->focusable = false;
      element->add_class("agent-label");
      if (layout_key(node) == heading_layout) {
        slot.root = box.create("div");
        slot.root->add_class("agent-heading");
        slot.root->append(element);
        slot.subtitle = box.create_widget<LabelWidget>("label", "");
        slot.subtitle->focusable = false;
        slot.subtitle->add_class("agent-subtitle");
        slot.root->append(slot.subtitle);
      }
      break;
    case AgentKind::Badge:
      element = box.create_widget<BadgeWidget>("badge", "");
      element->focusable = false;
      element->add_class("agent-badge");
      break;
    case AgentKind::Progress:
      element = box.create_widget<ProgressBarWidget>("progress", "");
      element->focusable = false;
      element->add_class("agent-progress");
      slot.root = box.create("div");
      slot.root->add_class("agent-metric");
      slot.caption = box.create_widget<LabelWidget>("label", "");
      slot.root->append(slot.caption);
      slot.root->append(element);
      break;
    case AgentKind::Card:
      element = box.create_widget<CardWidget>("card", "");
      element->focusable = false;
      element->add_class("agent-card");
      slot.caption = box.create_widget<LabelWidget>("label", "");
      slot.caption->add_class("agent-title");
      element->append(slot.caption);
      break;
    case AgentKind::Table:
      element = box.create_widget<TableWidget>("table", "");
      element->add_class("agent-table");
      break;
    case AgentKind::List:
      element = box.create_widget<VirtualizedListWidget>("div", "");
      element->add_class("agent-list");
      element->widget_as<VirtualizedListWidget>()->set_create_row_fn([&box] {
        auto* label = box.create_widget<LabelWidget>("label", "");
        label->focusable = false;
        return label;
      });
      break;
    case AgentKind::Tree:
      element = box.create_widget<TreeWidget>("tree", "");
      element->add_class("agent-tree");
      break;
    case AgentKind::Row:
    case AgentKind::Column:
    case AgentKind::Grid:
    case AgentKind::Accordion:
      element = box.create("div");
      element->add_class(kind == AgentKind::Row ? "agent-row" :
                         kind == AgentKind::Grid ? "agent-grid" : "agent-column");
      if (kind == AgentKind::Accordion) {
        element->add_class("agent-accordion");
        element->set_attribute("role", "group");
      }
      break;
    case AgentKind::Tabs:
      slot.root = box.create("div");
      slot.root->add_class("agent-column");
      element = box.create_widget<TabsWidget>("tabs", "");
      element->add_class("agent-tabs");
      element->focusable = true;
      slot.root->append(element);
      break;
  }
  if (slot.caption) slot.caption->focusable = false;
  if (!slot.root) slot.root = element;
  return slot;
}

void presentation(Element& element, const OpenUIControlInfo* info) {
  auto attr = [&](const char* key, const std::string& value) {
    if (value.empty()) element.remove_attribute(key);
    else element.set_attribute(key, value);
  };
  const bool action = info && (info->component == "Button" || info->component == "IconButton");
  attr("data-size", info && !action ? info->style : "");
  attr("data-surface", info && (info->style == "sunk" || info->style == "card") ? info->style : "");
  attr("data-responsive", info && info->wrap ? "true" : "");
  attr("data-gap", info ? info->gap : "");
  attr("data-align", info ? info->align : "");
  attr("data-justify", info ? info->justify : "");
  element.toggle_class("agent-wrap", info && info->wrap);
  element.toggle_class("agent-sized", info && info->height);
  if (info && info->height) element.set_custom_property("--agent-height", std::to_string(info->height) + "px");
  else element.remove_custom_property("--agent-height");
}

void reset_slot(Slot& slot) {
  slot.clear_waiting();
  auto& element = *slot.native;
  if (slot.previous && !slot.previous->binding.empty() && !slot.group) {
    element.widget->project_disabled(false);
    element.focusable = true;
  }
  slot.root->toggle_class("agent-row-item", false);
  slot.root->toggle_class("agent-wrap-item", false);
  if (slot.kind == AgentKind::Row || slot.kind == AgentKind::Column || slot.kind == AgentKind::Label ||
      slot.kind == AgentKind::Badge)
    element.remove_attribute("role");
  if (slot.kind == AgentKind::Row) {
    element.remove_attribute("data-heading");
    element.remove_custom_property("--agent-row-width");
  }
  if (slot.kind == AgentKind::Button) element.remove_attribute("aria-label");
  if (slot.previous && slot.previous->openui_info) presentation(element, nullptr);
  element.remove_attribute("data-agent-state");
  if (slot.caption) {
    slot.caption->toggle_class("agent-field-error", false);
    element.remove_attribute("aria-invalid");
    slot.caption->widget_as<LabelWidget>()->set_text({});
    element.remove_attribute("aria-label");
  }
  switch (slot.kind) {
    case AgentKind::FieldGroup:
      detail::reset_group(*slot.group, element);
      break;
    case AgentKind::RichText:
      element.widget_as<AgentRange>()->retire();
      break;
    case AgentKind::Image:
      element.widget_as<AgentImage>()->clear(element);
      break;
    case AgentKind::Separator:
      element.remove_attribute("aria-orientation");
      element.remove_attribute("role");
      break;
    case AgentKind::Diagram:
      element.remove_attribute("data-diagram-language");
      element.remove_attribute("aria-label");
      [[fallthrough]];
    case AgentKind::Chart:
      element.widget_as<AgentChart>()->clear(element);
      element.remove_attribute("data-chart-state");
      element.remove_attribute("title");
      break;
    case AgentKind::Button:
    case AgentKind::Form:
      element.on_click({});
      element.widget_as<openui::detail::ActionButton>()->enable(false);
      element.widget_as<ButtonWidget>()->set_text({});
      if (slot.kind == AgentKind::Form) {
        slot.root->remove(slot.native);
        slot.root->remove_attribute("aria-label");
      }
      break;
    case AgentKind::Input: {
      auto* input = element.widget_as<InputWidget>();
      input->set_change_callback({});
      input->set_submit_callback({});
      input->set_placeholder({});
      input->reset_edit_session();
      break;
    }
    case AgentKind::TextArea: {
      auto* area = element.widget_as<TextAreaWidget>();
      area->set_change_callback({});
      area->set_placeholder({});
      area->reset_edit_session();
      break;
    }
    case AgentKind::Select: {
      auto* select = element.widget_as<SelectWidget>();
      select->set_change_callback({});
      select->set_items({});
      select->reset_selection(-1);
      break;
    }
    case AgentKind::Checkbox: {
      auto* checkbox = element.widget_as<CheckboxWidget>();
      checkbox->set_change_callback({});
      checkbox->set_label({});
      checkbox->reset_checked(false);
      break;
    }
    case AgentKind::Table: {
      auto* table = element.widget_as<TableWidget>();
      table->set_select_callback({});
      table->reset_data();
      break;
    }
    case AgentKind::Tree: {
      auto* tree = element.widget_as<TreeWidget>();
      tree->set_select_callback({});
      tree->clear();
      break;
    }
    case AgentKind::List:
      element.widget_as<VirtualizedListWidget>()->reset_items();
      break;
    case AgentKind::Label:
      element.widget_as<LabelWidget>()->set_text({});
      if (slot.subtitle) {
        slot.subtitle->widget_as<LabelWidget>()->set_text({});
        element.remove_attribute("aria-level");
      }
      break;
    case AgentKind::Badge:
      if (slot.previous) element.toggle_class("agent-" + slot.previous->color, false);
      element.widget_as<BadgeWidget>()->set_text({});
      break;
    case AgentKind::Progress:
      element.widget_as<ProgressBarWidget>()->set_value(0);
      break;
    case AgentKind::Grid:
      if (slot.previous)
        element.toggle_class("agent-grid-" + std::to_string(slot.previous->grid_columns), false);
      break;
    case AgentKind::Tabs: {
      auto* tabs = element.widget_as<TabsWidget>();
      tabs->set_change_callback({});
      tabs->clear_tabs();
      break;
    }
    case AgentKind::Row:
    case AgentKind::Column:
    case AgentKind::Accordion:
    case AgentKind::Card:
      break;
  }
  slot.previous.reset();
}

void update_leaf(Element& element, const Control& node, const Control& old,
                 const std::shared_ptr<const ImageMap>& images, bool openui) {
  if (node == old && node->kind != AgentKind::Image && node->kind != AgentKind::RichText) return;
  switch (node->kind) {
    case AgentKind::FieldGroup:
      break; // Projected together with the current authorization state.
    case AgentKind::RichText:
      element.widget_as<AgentRange>()->display(element, node->rich_text, !old || node->text != old->text, images);
      break;
    case AgentKind::Image:
      element.widget_as<AgentImage>()->display(element, *node, images);
      break;
    case AgentKind::Separator: {
      const auto& style = node->openui_info->style;
      element.set_attribute("aria-orientation", style.rfind("vertical",0) == 0 ? "vertical" : "horizontal");
      element.set_attribute("role", style.find("decorative") != style.npos ? "presentation" : "separator");
      break;
    }
    case AgentKind::Diagram:
    case AgentKind::Chart:
      element.widget_as<AgentChart>()->display(element, *node);
      break;
    case AgentKind::Button: {
      auto* button = element.widget_as<ButtonWidget>();
      using Variant = ButtonWidget::Variant;
      const auto style = node->openui_info ? node->openui_info->style : "";
      const auto variant = style == "secondary" ? Variant::Secondary : style == "tertiary" ? Variant::Ghost :
                           style == "destructive" ? Variant::Destructive : Variant::Default;
      if (button->variant() != variant) button->set_variant(variant);
      button->set_text(node->text);
      break;
    }
    case AgentKind::Input: {
      auto* input = element.widget_as<InputWidget>();
      if (!old || node->placeholder != old->placeholder) input->set_placeholder(node->placeholder);
      input->set_text(node->initial_value);
      break;
    }
    case AgentKind::TextArea: {
      auto* area = element.widget_as<TextAreaWidget>();
      if (!old || node->placeholder != old->placeholder) area->set_placeholder(node->placeholder);
      area->set_text(node->initial_value);
      break;
    }
    case AgentKind::Select: {
      auto* select = element.widget_as<SelectWidget>();
      const bool changed = !old || old->items != node->items;
      if (changed) {
        std::vector<SelectWidget::Option> options;
        for (const auto& item : node->items) options.push_back({item.text, item.key, false});
        select->set_items(std::move(options));
      }
      if (changed || select->selected_value() != node->initial_value)
        select->reset_selection(select->find_option_index(node->initial_value));
      break;
    }
    case AgentKind::Checkbox: {
      auto* checkbox = element.widget_as<CheckboxWidget>();
      if (!old || old->text != node->text) checkbox->set_label(node->text);
      if (!old || checkbox->is_checked() != node->checked) checkbox->reset_checked(node->checked);
      break;
    }
    case AgentKind::Form:
      break;
    case AgentKind::Label:
      element.widget_as<LabelWidget>()->set_text(node->text);
      break;
    case AgentKind::Badge:
      element.widget_as<BadgeWidget>()->set_text(node->text);
      if (old) element.toggle_class("agent-" + old->color, false);
      element.add_class("agent-" + node->color);
      break;
    case AgentKind::Progress:
      element.widget_as<ProgressBarWidget>()->set_value(static_cast<float>(node->value));
      break;
    case AgentKind::Table: {
      auto& table = *element.widget_as<TableWidget>();
      const bool report = node->openui_info && node->openui_info->component == "Table";
      if (report || openui)
        element.set_attribute("data-visible-rows",
                              std::to_string(std::clamp<size_t>(node->rows.size(),1,report ? 8 : 4)));
      else element.remove_attribute("data-visible-rows");
      if (!old) {
        const float minimum = report ? (node->columns.size() <= 3 ? 88.f : 68.f) : 100.f;
        for (const auto& column : node->columns) table.add_flexible_column(column,minimum);
      }
      size_t retained = old ? old->rows.size() : 0;
      if (retained > node->rows.size()) {
        // A provisional batch failed, or was superseded between frames.
        const int selection = table.selected_row();
        table.clear();
        for (const auto& row : node->rows) table.add_row(row);
        table.set_selected_row(selection);
      } else {
        // An updated query may replace values in the existing rows. Avoid
        // clear() here so a reader keeps their scroll and column widths.
        for (size_t r = 0; r < retained; ++r) {
          for (size_t c = 0; c < node->columns.size(); ++c) {
            if (node->rows[r][c] != old->rows[r][c])
              table.set_cell(static_cast<int>(r), static_cast<int>(c), node->rows[r][c]);
          }
        }
        for (size_t i = retained; i < node->rows.size(); ++i) table.add_row(node->rows[i]);
      }
      break;
    }
    case AgentKind::List: {
      auto& list = *element.widget_as<VirtualizedListWidget>();
      list.set_item_count(static_cast<int>(node->items.size()));
      list.set_bind_row_fn([node](Element* row, int index) {
        row->widget_as<LabelWidget>()->set_text(node->items.at(static_cast<size_t>(index)).text);
      });
      break;
    }
    case AgentKind::Tree: {
      auto& tree = *element.widget_as<TreeWidget>();
      size_t prefix = 0;
      if (old) {
        while (prefix < old->items.size() && prefix < node->items.size() &&
               old->items[prefix] == node->items[prefix]) ++prefix;
        for (size_t i = prefix; i < old->items.size(); ++i) tree.remove_node(old->items[i].key);
      }
      for (size_t i = prefix; i < node->items.size(); ++i) add_branch(tree, node->items[i]);
      break;
    }
    case AgentKind::Row:
    case AgentKind::Column:
    case AgentKind::Grid:
    case AgentKind::Tabs:
    case AgentKind::Accordion:
    case AgentKind::Card:
      break;
  }
  element.mark_paint_dirty();
}

} // namespace

struct AgentPreview::Impl {
  Box& box;
  Element& message_host;
  UiKeyedRepeater parts;
  std::unordered_map<Element*, Slot> slots;
  static constexpr size_t kinds = heading_layout + 1;
  std::array<std::vector<Slot>, kinds> spare_children;
  std::vector<PanelView> spare_tabs, spare_sections;
  std::vector<Element*> bound;
  std::vector<AgentRange*> ranges;
  std::shared_ptr<const ImageMap> images;
  std::shared_ptr<const AgentSnapshot> shown;
  openui::detail::ActionBindings actions;

  // 128 UI fence ordinals, each with a bounded set of control kinds, plus
  // at most 129 text intervals. No message IDs enter the repeater key set.
  Impl(Box& box, Element& host) : box(box), message_host(host), parts(box, host, 128 * kinds + 129) {
    host.add_class("agent-message");
  }

  // Store logical identities only. A publication may rebind a pooled element
  // or replace the Markdown projection before the next layout.
  struct ReadingPosition {
    std::uint64_t generation;
    float message_offset;
    std::string id;
    size_t block = std::string::npos;
    float inset = 0;
    std::optional<openui::detail::ReadingLine> line;
    size_t fence = std::string::npos;
    bool rewrapped() const { return line && line->rewrapped(); }
  };

  ReadingPosition position(float offset) const {
    ReadingPosition point{shown->generation(), offset, {}};
    if (offset <= 0) return point;
    // Prefer the most specific visible control at the top of the viewport.
    // The same named control can move when a forward reference resolves.
    const Element* target = nullptr;
    float top = 0;
    for (size_t i = 0; i < bound.size(); ++i) {
      const auto& id = shown->controls[i]->id;
      const auto* element = bound[i];
      float x, y, w, h;
      if (id.empty() || !element->bounds_in_ancestor_content(&message_host, x, y, w, h) ||
          y > offset || y + h <= offset || !element->is_effectively_visible()) continue;
      if (target && (y < top || (y == top && h >= target->height()))) continue;
      point.id = id;
      target = element;
      top = y;
    }
    auto read_range = [&](const AgentRange& range) {
      point.block = range.reading_block(point.inset);
      if (const auto* block = range.block(point.block))
        point.line = openui::detail::ReadingLine::capture(*block, point.inset);
    };
    if (target) {
      point.inset = offset - top;
      if (const auto* range = target->widget_as<AgentRange>()) read_range(*range);
      else point.line = openui::detail::ReadingLine::capture(*target, point.inset);
    } else {
      for (size_t i = 0; i < message_host.child_count(); ++i) {
        auto* child = message_host.child_at(i);
        if (child->y() > offset || child->y() + child->height() <= offset) continue;
        point.inset = offset - child->y();
        // A Markdown fence omits the root ID so several programs can
        // coexist. Use its fence ordinal for a standalone prose control.
        if (slots.count(child) && (child->widget_as<AgentRange>() || child->has_class("agent-label"))) {
          for (size_t n = 0; n < shown->blocks.size(); ++n) {
            const auto& fence = shown->blocks[n];
            if (fence.creates && fence.target < bound.size() && bound[fence.target] == child) {
              point.fence = n;
              break;
            }
          }
        }
        if (const auto* range = child->widget_as<AgentRange>()) read_range(*range);
        else if (point.fence != std::string::npos)
          point.line = openui::detail::ReadingLine::capture(*child, point.inset);
        break;
      }
    }
    return point;
  }

  float restore(ReadingPosition& point, float extent) const {
    const Element* target = find(point.id);
    if (point.fence < shown->blocks.size()) {
      const auto& fence = shown->blocks[point.fence];
      if (fence.creates && fence.target < bound.size()) target = bound[fence.target];
    }
    if (point.block != std::string::npos) {
      const auto* range = target ? target->widget_as<AgentRange>() : nullptr;
      target = range ? range->block(point.block) : nullptr;
      if (point.id.empty() && point.fence == std::string::npos) {
        for (const auto* candidate : ranges) {
          target = candidate->block(point.block);
          if (target) break;
        }
      }
    }
    float x, y, w, h;
    if (target && target->is_effectively_visible() &&
        target->bounds_in_ancestor_content(&message_host, x, y, w, h) && h > 0) {
      if (point.line) {
        if (auto offset = point.line->restore(box, *target)) return y + std::min(*offset, h);
        point.line.reset();
      }
      return y + std::min(point.inset, h);
    }
    point.line.reset();
    return std::min(point.message_offset, extent);
  }

  struct ScrollChange {
    float previous_y;
    std::optional<ReadingPosition> point; // empty when following the tail
    bool following() const { return !point; }
    bool tracks_line() const { return point && point->rewrapped(); }
  };
  struct ScrollBinding {
    explicit ScrollBinding(Element* element) : viewport(element) {}
    Element* viewport;
    std::optional<ScrollChange> pending;
    ResizePosition<ScrollChange> resize;
  };
  std::shared_ptr<ScrollBinding> scroll;
  ScrollOptions scroll_options;

  // The message may itself be the viewport, or it may sit below a header
  // in a larger scroll container. Recompute its origin after layout.
  bool message_bounds(const Element* viewport, float& top, float& extent) const {
    if (viewport == &message_host) {
      top = 0;
      extent = message_host.scroll_content_height();
      return true;
    }
    float x, width;
    return message_host.bounds_in_ancestor_content(viewport, x, top, width, extent);
  }

  std::optional<ScrollChange> capture_scroll(ScrollOptions options) const {
    if (!scroll || scroll->pending) return {};
    float top, extent;
    if (!message_bounds(scroll->viewport, top, extent)) return {};
    const auto& viewport = *scroll->viewport;
    if (auto saved = scroll->resize.before_update(viewport)) return saved;
    // An empty viewport may not have received its first style/layout pass.
    if (options.follow_tail && ((!shown && !viewport.is_scroll_container()) || near_tail(viewport, options)))
      return ScrollChange{viewport.scroll_y(), {}};
    const float offset = viewport.scroll_y() + reading_inset(viewport, options) - top;
    if (!shown || !viewport.is_scroll_container() || offset < 0 || offset >= extent) return {};
    return ScrollChange{viewport.scroll_y(), position(offset)};
  }

  void after_layout() {
    if (!scroll) return;
    // A native on_scroll handler may unbind the viewport during restoration.
    auto binding = scroll;
    float top, extent;
    if (!message_bounds(binding->viewport, top, extent)) {
      binding->pending.reset();
      binding->resize = {};
      return;
    }
    auto& viewport = *binding->viewport;
    binding->resize.update(viewport, binding->pending, scroll_options,
        [&] { return capture_scroll(scroll_options); },
        [&](ScrollChange& change) {
          if (change.following()) return viewport.max_scroll_y();
          return top + restore(*change.point, extent) - reading_inset(viewport, scroll_options);
        });
  }

  void detach_panel(Slot& slot, size_t i) {
    auto panel = slot.panels[i];
    if (panel.header) {
      auto* disclosure = panel.header->widget_as<AccordionWidget>();
      disclosure->set_change_callback({});
      disclosure->clear_sections();
      panel.header->remove_attribute("data-panel-key");
      panel.header->remove_attribute("aria-label");
      slot.root->remove(panel.header);
    }
    panel.page->remove(slot.children[i].root);
    panel.page->remove_attribute("aria-label");
    panel.page->remove_attribute("aria-hidden");
    panel.page->set_visible(true);
    slot.root->remove(panel.page);
    (panel.header ? spare_sections : spare_tabs).push_back(panel);
  }

  void release(Slot& slot) {
    // Drop native page references before detaching or reassigning children.
    reset_slot(slot);
    for (size_t i = 0; i < slot.children.size(); ++i) {
      auto& child = slot.children[i];
      if (i < slot.panels.size()) detach_panel(slot, i);
      else slot.root->remove(child.root);
      release(child);
      spare_children[child.key()].push_back(std::move(child));
    }
    slot.children.clear();
    slot.panels.clear();
  }

  void recycle() {
    actions.clear();
    images.reset();
    parts.clear();
    for (auto* range : ranges) range->retire();
    ranges.clear();
    for (auto& entry : slots) {
      auto& slot = entry.second;
      if (!slot.previous && slot.children.empty()) continue;
      release(slot);
    }
    shown.reset();
    bound.clear();
  }

  void append_panel(Slot& slot, const AgentPanel& panel, Element* content, bool expanded) {
    const bool section = slot.kind == AgentKind::Accordion;
    auto& pool = section ? spare_sections : spare_tabs;
    if (pool.empty()) {
      auto* page = box.create("div");
      page->add_class("agent-panel");
      page->set_attribute("role", section ? "region" : "tabpanel");
      Element* header = nullptr;
      if (section) {
        header = box.create_widget<Disclosure>("accordion", "");
        header->add_class("agent-disclosure");
        header->set_attribute("role", "button");
        header->focusable = true;
      }
      pool.push_back({page, header});
    }
    slot.panels.push_back(pool.back());
    pool.pop_back();
    auto* page = slot.panels.back().page;
    auto* header = slot.panels.back().header;
    page->set_attribute("aria-label", panel.title);
    page->append(content);
    if (section) {
      auto* disclosure = header->widget_as<AccordionWidget>();
      header->set_attribute("data-panel-key", panel.key);
      header->set_attribute("aria-label", panel.title);
      disclosure->add_section(panel.title, panel.key, 0);
      const auto reveal = [page](const std::string&, bool open) {
        page->set_attribute("aria-hidden", open ? "false" : "true");
        page->set_visible(open);
        page->mark_layout_dirty();
      };
      disclosure->set_change_callback(reveal);
      if (expanded) disclosure->expand(panel.key);
      else reveal(panel.key, false);
      slot.root->append(header);
    } else {
      slot.native->widget_as<TabsWidget>()->add_tab(panel.title, panel.key, page);
    }
    slot.root->append(page);
  }

  Element* find(std::string_view id) const {
    if (id.empty() || !shown) return nullptr;
    for (size_t i = 0; i < shown->controls.size(); ++i)
      if (shown->controls[i]->id == id) return bound.at(i);
    return nullptr;
  }

  // Sample on the owner between dispatches. Avoid mutating a widget tree
  // from a native input callback, and coalesce all field changes per frame.
  std::vector<OpenUIField> edits() const {
    std::vector<OpenUIField> result;
    if (!shown || !shown->openui() || !shown->closed() || shown->cancelled() ||
        shown->pending_effect || !shown->diagnostics.empty()) return result;
    for (size_t i = 0; i < bound.size(); ++i) {
      const auto& field = *shown->controls[i];
      if (field.binding.empty()) continue;
      auto* element = bound[i];
      if (!element->is_effectively_visible() || element->has_state("disabled")) continue;
      if (field.kind == AgentKind::FieldGroup) {
        if (auto edit = detail::group_edit(*element, field)) result.push_back(std::move(*edit));
      } else if (auto* input = element->widget_as<InputWidget>()) {
        if (!input->is_password() && !input->is_disabled() && !input->is_readonly() &&
            input->text() != field.initial_value)
          result.push_back({field.id, input->text()});
      } else if (auto* area = element->widget_as<TextAreaWidget>()) {
        if (!area->is_disabled() && !area->is_readonly() && area->text() != field.initial_value)
          result.push_back({field.id, area->text()});
      } else if (auto* select = element->widget_as<SelectWidget>()) {
        if (!select->is_disabled() && select->selected_value() != field.initial_value)
          result.push_back({field.id, select->selected_value()});
      } else if (auto* checkbox = element->widget_as<CheckboxWidget>()) {
        if (!checkbox->is_disabled() && checkbox->is_checked() != field.checked)
          result.push_back({field.id, checkbox->is_checked()});
      }
    }
    return result;
  }

  bool sync(AgentStreamSession& session) {
    if (shown != session.snapshot()) return false;
    const auto changes = edits();
    if (changes.empty()) return true;
    actions.clear(false);
    return session.edit_openui_fields(*shown, changes);
  }

  Slot acquire(const AgentControl& node) {
    auto& spare = spare_children[layout_key(node)];
    if (spare.empty()) return create_slot(box, node);
    auto child = std::move(spare.back());
    spare.pop_back();
    return child;
  }

  // Page roots can be anonymous columns. Match by the panel's stable key
  // instead of its label or position, keeping the entire content subtree.
  void reorder_panels(Slot& slot, const AgentSnapshot& model, const AgentControl& node) {
    auto* tabs = slot.native->widget_as<TabsWidget>();
    const std::string active = tabs ? tabs->active_id() : "";
    if (tabs) tabs->clear_tabs();
    std::vector<Slot*> retained(node.panels.size());
    std::vector<bool> expanded(node.panels.size());
    bool any_matched = false;
    for (size_t i = 0; i < slot.panels.size(); ++i) {
      const auto& key = slot.previous->panels[i].key;
      auto match = std::find_if(node.panels.begin(), node.panels.end(),
                                [&](const AgentPanel& p) { return p.key == key; });
      auto& child = slot.children[i];
      bool keep = false;
      if (match != node.panels.end()) {
        any_matched = true;
        const auto j = static_cast<size_t>(match - node.panels.begin());
        if (auto* header = slot.panels[i].header)
          expanded[j] = header->widget_as<AccordionWidget>()->is_expanded(key);
        keep = child.key() == layout_key(*model.controls.at(node.children[j]));
        if (keep) retained[j] = &child;
      }
      detach_panel(slot, i);
      if (!keep) {
        release(child);
        spare_children[child.key()].push_back(std::move(child));
      }
    }
    slot.panels.clear();
    std::vector<Slot> ordered;
    ordered.reserve(retained.size());
    for (size_t i = 0; i < retained.size(); ++i) {
      ordered.push_back(retained[i] ? std::move(*retained[i]) : acquire(*model.controls.at(node.children[i])));
      append_panel(slot, node.panels[i], ordered.back().root, expanded[i] || (!any_matched && i == 0));
    }
    slot.children.swap(ordered);
    if (tabs) tabs->set_active_id(active);
  }

  // Forward references in a Markdown fence and conditional siblings in a
  // live program can both insert controls ahead of a mounted widget.
  void reorder_children(Slot& slot, const AgentSnapshot& model, const AgentControl& node) {
    std::vector<Slot*> retained(node.children.size());
    for (auto& old : slot.children) {
      if (old.previous && !old.previous->id.empty()) {
        auto match = std::find_if(node.children.begin(), node.children.end(), [&](size_t index) {
          const auto& child = model.controls.at(index);
          return child->id == old.previous->id && layout_key(*child) == old.key();
        });
        if (match != node.children.end()) {
          retained[static_cast<size_t>(match - node.children.begin())] = &old;
          continue;
        }
      }
      slot.root->remove(old.root);
      release(old);
      spare_children[old.key()].push_back(std::move(old));
    }
    std::vector<Slot> ordered;
    std::vector<Element*> roots;
    ordered.reserve(retained.size());
    if (slot.caption) roots.push_back(slot.caption);
    for (size_t i = 0; i < retained.size(); ++i) {
      ordered.push_back(retained[i] ? std::move(*retained[i]) : acquire(*model.controls.at(node.children[i])));
      roots.push_back(ordered.back().root);
    }
    slot.root->replace_children(roots);
    slot.children.swap(ordered);
  }

  void bind_table_row(Slot& slot, bool heading) {
    auto& row = *slot.root;
    row.set_attribute("role","row");
    row.set_attribute("data-heading",heading ? "true" : "false");
    row.set_custom_property("--agent-row-width", std::to_string(84 * slot.children.size() + 8) + "px");
    std::string first;
    for (const auto& child : slot.children) {
      if (child.kind != AgentKind::Label && child.kind != AgentKind::Badge) continue;
      child.native->set_attribute("role",heading ? "columnheader" : "cell");
      if (first.empty()) first = child.previous->text;
    }
    for (const auto& child : slot.children)
      if (child.kind == AgentKind::Button)
        child.native->set_attribute("aria-label", child.previous->text + (first.empty() ? "" : " " + first));
  }

  void bind(Slot& slot, const AgentSnapshot& model, size_t index, std::vector<Element*>& next) {
    const auto& node = model.controls.at(index);
    // Resolving a forward reference may insert a child before an already
    // visible sibling. Never bind a new kind into the old widget instance.
    if (slot.previous) {
      const bool table_change = (slot.kind == AgentKind::Row || slot.kind == AgentKind::Column) &&
          (slot.previous->openui_info ? slot.previous->openui_info->component : "") !=
          (node->openui_info ? node->openui_info->component : "");
      const bool replace = table_change || slot.previous->id != node->id ||
                           slot.previous->binding != node->binding ||
                           (slot.group && (slot.previous->openui_info->component != node->openui_info->component ||
                            slot.previous->openui_info->group->kind != node->openui_info->group->kind)) ||
                           slot.previous->grid_columns != node->grid_columns ||
                           slot.previous->columns != node->columns;
      bool changed = slot.children.size() > node->children.size();
      for (size_t i = 0; !changed && i < slot.children.size(); ++i) {
        const auto& child = model.controls.at(node->children[i]);
        const auto& old = slot.children[i];
        changed = old.key() != layout_key(*child) || !old.previous || old.previous->id != child->id;
      }
      // A panel owns its page and header. Forms own a separate submit button.
      const auto& previous = slot.previous->panels;
      const bool rebuild_panels = !previous.empty() && (changed || previous.size() > node->panels.size() ||
          !std::equal(previous.begin(), previous.end(), node->panels.begin(),
              [](const auto& a, const auto& b) { return a.key == b.key && a.title == b.title; }));
      if (replace || (changed && slot.kind == AgentKind::Form)) release(slot);
      else if (rebuild_panels) reorder_panels(slot, model, *node);
      else if (changed) reorder_children(slot, model, *node);
    }
    next.at(index) = slot.native;
    // A pending page and an intentionally empty page have the same child
    // count. Keep the native indicator out of the agent's control tree.
    if (node->unresolved_children && !model.closed()) {
      if (!slot.waiting) {
        slot.waiting = box.create_widget<SpinnerWidget>("spinner", "", SpinnerWidget::Variant::Dots);
        slot.waiting->add_class("agent-waiting");
        slot.waiting->set_attribute("aria-label", "Receiving content");
        slot.waiting->focusable = false;
      }
      if (!slot.waiting->parent()) {
        slot.root->set_attribute("aria-busy", "true");
        slot.waiting->widget_as<SpinnerWidget>()->start();
        slot.root->append(slot.waiting);
      }
    } else slot.clear_waiting();
    if (slot.kind == AgentKind::Tabs) slot.native->focusable = !node->panels.empty();
    if (node->kind == AgentKind::Chart) {
      // Local gCharts pointer input never starts an OpenUI action. Mixed
      // Markdown and incomplete or paused programs stay display-only.
      slot.native->widget_as<AgentChart>()->enable(*slot.native,
          model.openui() && model.closed() && !model.cancelled() && !model.pending_effect && model.diagnostics.empty());
    }
    if (!node->binding.empty()) {
      const bool enabled = model.closed() && !model.cancelled() &&
                           !model.pending_effect && model.diagnostics.empty();
      if (slot.group) detail::display_group(*slot.group, *slot.native, *node, enabled, slot.previous.get());
      else {
        slot.native->widget->project_disabled(!enabled);
        slot.native->focusable = enabled;
      }
    }
    const auto* info = node->openui_info ? &*node->openui_info : nullptr;
    const auto* old = slot.previous && slot.previous->openui_info ? &*slot.previous->openui_info : nullptr;
    if ((info || old) && (!info || !old || info->component != old->component || info->style != old->style ||
        info->height != old->height || info->gap != old->gap || info->align != old->align ||
        info->justify != old->justify || info->wrap != old->wrap)) presentation(*slot.native, info);
    if (slot.caption && (!slot.previous || slot.previous->text != node->text ||
        (info && !old) || (!info && old) || (info && old && info->validation_error != old->validation_error))) {
      const bool invalid = info && !info->validation_error.empty();
      slot.caption->toggle_class("agent-field-error", invalid);
      if (invalid) slot.native->set_attribute("aria-invalid", "true");
      else slot.native->remove_attribute("aria-invalid");
      slot.caption->widget_as<LabelWidget>()->set_text(invalid ? node->text + " · " + info->validation_error : node->text);
      slot.caption->set_visible(!node->text.empty());
      if (node->text.empty()) slot.caption->set_attribute("hidden");
      else slot.caption->remove_attribute("hidden");
      auto* labelled = node->kind == AgentKind::Form ? slot.root : slot.native;
      if (node->text.empty()) labelled->remove_attribute("aria-label");
      else labelled->set_attribute("aria-label", node->text);
    }
    if (node->kind == AgentKind::Grid && !slot.previous)
      slot.root->add_class("agent-grid-" + std::to_string(node->grid_columns));
    if (!node->children.empty()) {
      // Only append newly completed children. Rebuilding a tab strip would
      // discard local navigation on every streamed value update.
      while (slot.children.size() < node->children.size()) {
        const auto child = node->children[slot.children.size()];
        slot.children.push_back(acquire(*model.controls.at(child)));
        auto* content = slot.children.back().root;
        if (!node->panels.empty())
          append_panel(slot, node->panels.at(slot.children.size() - 1), content, slot.panels.empty());
        else {
          slot.root->append(content);
        }
      }
      for (size_t i = 0; i < node->children.size(); ++i) {
        bind(slot.children[i], model, node->children[i], next);
        // Binding can reset a recycled slot. Apply the parent's layout last.
        if (slot.kind == AgentKind::Row) {
          auto* root = slot.children[i].root;
          const bool badge = slot.children[i].kind == AgentKind::Badge &&
              (info ? info->component == "Stack" && info->justify == "between" && !info->wrap :
                      model.openui() && slot.children.size() == 2 && slot.children[1-i].kind == AgentKind::Label);
          root->toggle_class("agent-row-item", !badge);
          root->toggle_class("agent-wrap-item", info && info->wrap);
        }
      }
      if (info && slot.kind == AgentKind::Column && info->component == "Table")
        slot.root->set_attribute("role","table");
      if (info && (info->component == "TableRow" || info->component == "TableHeader"))
        bind_table_row(slot, info->component == "TableHeader");
      if (node->kind == AgentKind::Form && !slot.previous) {
        slot.native->widget_as<ButtonWidget>()->set_text(node->submit);
        slot.root->append(slot.native);
      }
    } else if (slot.subtitle) {
      const size_t title = *info->title_bytes;
      const size_t start = title + (title && node->text.size() > title ? 1 : 0);
      auto bind_line = [](Element& line, const std::string& text) {
        line.widget_as<LabelWidget>()->set_text(text);
        line.set_visible(!text.empty());
        if (text.empty()) line.set_attribute("hidden");
        else line.remove_attribute("hidden");
      };
      slot.native->set_attribute("role", "heading");
      slot.native->set_attribute("aria-level", info->component == "CardHeader" ? "2" : "3");
      bind_line(*slot.native, node->text.substr(0, title));
      bind_line(*slot.subtitle, node->text.substr(start));
    } else {
      update_leaf(*slot.native, node, slot.previous, images, model.openui());
    }
    slot.previous = node;
  }

  bool set_images(ImageMap next) {
    if (next.size() > markdown::Renderer::kMaxImages || (shown && shown->cancelled())) return false;
    for (const auto& [key, image] : next) {
      if (key.empty() || key.find('\0') != key.npos ||
          image.width <= 0 || image.height <= 0 ||
          image.path.empty() == image.svg_data.empty() ||
          image.path.find('\0') != image.path.npos ||
          image.svg_data.find('\0') != image.svg_data.npos) return false;
    }
    auto saved = shown ? capture_scroll(scroll_options) : std::nullopt;
    images = next.empty() ? nullptr : std::make_shared<const ImageMap>(std::move(next));
    if (shown) {
      size_t remaining = chart_budget(*shown);
      for (auto* range : ranges) range->refresh_images(shown->closed(), remaining, images);
      for (size_t i = 0; i < bound.size(); ++i) {
        const auto& node = shown->controls[i];
        if (node->kind == AgentKind::RichText || node->kind == AgentKind::Image)
          update_leaf(*bound[i], node, node, images, shown->openui());
      }
    }
    if (saved) scroll->pending = std::move(saved);
    return true;
  }

  static size_t chart_budget(const AgentSnapshot& model) {
    size_t remaining = markdown::Renderer::kMaxCharts;
    for (const auto& item : model.controls) if (item->is_plot() && remaining) --remaining;
    return remaining;
  }

  bool publish(std::shared_ptr<const AgentSnapshot> model) {
    if (shown == model) return true;
    auto saved = capture_scroll(scroll_options);
    if (model->cancelled()) images.reset();
    if (model->openui()) actions.clear(false);
    auto plan = partition(*model);
    std::vector<Element*> next(model->controls.size());
    std::vector<AgentRange*> active;
    size_t remaining = chart_budget(*model);
    try {
      parts.reconcile(plan, [](const Part& part) { return part.key; },
        [&](Box& owner, const Part& part) {
          if (part.control == std::string::npos) {
            auto* range = owner.create_widget<AgentRange>("div", "");
            range->add_class("agent-markdown");
            return range;
          }
          auto slot = create_slot(owner, *model->controls.at(part.control));
          auto* root = slot.root;
          slots.emplace(root, std::move(slot));
          return root;
        },
        [&](Element& element, const Part& part) {
          if (part.control != std::string::npos) {
            bind(slots.at(&element), *model, part.control, next);
          } else {
            auto* range = element.widget_as<AgentRange>();
            // Register before projection. If a later range fails, recycling
            // the staged host still releases every earlier document lease.
            if (std::find(ranges.begin(), ranges.end(), range) == ranges.end())
              ranges.push_back(range);
            if (!range->project(element, model->document, part.first, part.end, model->closed(), remaining, images))
              throw ProjectionFailed{};
            active.push_back(range);
            for (const auto& block : model->blocks) {
              if (block.block < part.first || block.block >= part.end) continue;
              auto* code = element.child_at(block.block - part.first);
              if (!code) continue;
              code->toggle_class("agent-error", !block.error.empty());
              if (!block.error.empty()) code->set_attribute("title", block.error);
            }
          }
        });
    } catch (const ProjectionFailed&) {
      return false;
    }
    for (auto* range : ranges)
      if (std::find(active.begin(), active.end(), range) == active.end()) range->retire();
    ranges.swap(active);
    bound.swap(next);
    for (auto* control : bound) control->set_attribute("data-agent-state", "committed");
    if (!model->blocks.empty() && model->blocks.back().state == AgentBlockState::Preview)
      bound.at(model->blocks.back().target)->set_attribute("data-agent-state", "preview");
    actions.published(*model);
    shown = std::move(model);
    if (saved) scroll->pending = std::move(saved);
    return true;
  }
};

AgentPreview::AgentPreview(Box& box, Element& host)
    : AgentPreview(box, host, AgentProtocol::DisplayV1) {}
AgentPreview::AgentPreview(Box& box, Element& host, AgentProtocol protocol)
    : impl_(std::make_unique<Impl>(box, host)), stream_(protocol) {}
AgentPreview::~AgentPreview() {
  // Box retains detached widgets. Retire their message and image references
  // even when this single-message preview will never be mounted again.
  try { impl_->recycle(); } catch (...) { /* Repeater destruction still detaches the tree. */ }
}

bool AgentPreview::flush() {
  if (!stream_.flush()) return false;
  if (impl_->shown == stream_.snapshot() && !impl_->sync(stream_)) return false;
  return impl_->publish(stream_.snapshot());
}

bool AgentPreview::finish_openui_patch(OpenUIPatch& patch) {
  return flush() && patch.finish(stream_) && flush();
}

bool AgentPreview::complete_openui_query(const OpenUIQueryCall& call,
                                         std::optional<std::string_view> result) {
  if (call.generation != stream_.generation() || !impl_->shown || !impl_->sync(stream_)) return false;
  const bool accepted = stream_.complete_openui_query(call, result);
  return (impl_->shown == stream_.snapshot() || impl_->publish(stream_.snapshot())) && accepted;
}

bool AgentPreview::set_images(ImageMap images) {
  if (auto model = stream_.snapshot(); model && model->cancelled()) return false;
  return impl_->set_images(std::move(images));
}

bool AgentPreview::set_scroll_viewport(Element* viewport) {
  if (!viewport) {
    impl_->scroll.reset();
    return true;
  }
  float top, extent;
  if (viewport->owner_box_ != &impl_->box || !impl_->message_bounds(viewport, top, extent)) return false;
  if (!impl_->scroll || impl_->scroll->viewport != viewport)
    impl_->scroll = std::make_shared<Impl::ScrollBinding>(viewport);
  return true;
}

bool AgentPreview::set_scroll_options(ScrollOptions options) {
  if (!valid_options(options)) return false;
  if (auto& binding = impl_->scroll; binding && impl_->shown)
    binding->resize.configure(*binding->viewport, binding->pending, impl_->scroll_options, options,
        [&](ScrollOptions sample) { return impl_->capture_scroll(sample); });
  impl_->scroll_options = options;
  return true;
}

void AgentPreview::after_layout() { impl_->after_layout(); }

Element* AgentPreview::find(std::string_view id) const {
  return impl_->find(id);
}

bool AgentPreview::authorize(const AgentPermission& permit) {
  if (auto model = stream_.snapshot(); model &&
      (model->cancelled() || (model->openui() && model != impl_->shown))) return false;
  return impl_->shown && impl_->actions.authorize(impl_->box, *impl_->shown, impl_->bound, permit);
}

void AgentPreview::revoke(std::string_view id) { impl_->actions.revoke(std::string(id)); }

const AgentEvent* AgentPreview::pending_event() const {
  if (auto model = stream_.snapshot(); model &&
      (model->cancelled() || (model->openui() && model != impl_->shown))) return nullptr;
  return impl_->edits().empty() ? impl_->actions.pending() : nullptr;
}

std::optional<std::string> AgentPreview::confirm_event(std::uint64_t sequence) {
  return pending_event() ? impl_->actions.confirm(sequence) : std::nullopt;
}

bool AgentPreview::reject_event(std::uint64_t sequence) {
  return impl_->actions.reject(sequence);
}

std::optional<AgentEvent> AgentPreview::take_event() {
  return pending_event() ? impl_->actions.take() : std::nullopt;
}

struct AgentTranscriptWindow::Impl {
  using ReadingPosition = AgentPreview::Impl::ReadingPosition;

  struct Entry {
    std::string key;
    Element* host;
    AgentPreview::Impl view;
    Entry(Box& box, size_t index)
        : key(std::to_string(index)), host(box.create("div")), view(box, *host) {}
    std::uint64_t generation() const { return view.shown ? view.shown->generation() : 0; }
  };

  Box& box;
  Element& viewport;
  const size_t capacity;
  std::vector<std::unique_ptr<Entry>> pool;
  std::vector<Entry*> visible;
  UiKeyedRepeater rows;
  struct Anchor {
    float previous_y = 0;
    std::uint64_t tail = 0;
    std::vector<ReadingPosition> positions;
    bool following() const { return tail != 0; }
    bool tracks_line() const { return !tail && !positions.empty() && positions.front().rewrapped(); }
  };
  std::optional<Anchor> anchor;
  ResizePosition<Anchor> resize;
  ScrollOptions scroll_options;
  bool publishing = false;

  Impl(Box& box, Element& viewport, size_t capacity)
      : box(box), viewport(viewport), capacity(capacity), rows(box, viewport, 2 * capacity) {
    if (capacity > 64) throw std::invalid_argument("Agent window capacity must be 1..64");
    pool.reserve(2 * capacity);
    viewport.add_class("agent-transcript");
  }

  Entry* lookup(std::uint64_t generation) const {
    for (auto* entry : visible)
      if (entry->generation() == generation) return entry;
    return nullptr;
  }

  bool update_openui(AgentStreamSession& stream, const OpenUIQueryCall* call = nullptr,
                     std::optional<std::string_view> result = {}) {
    auto* entry = lookup(stream.generation());
    if (!entry || publishing || !entry->view.shown->openui() ||
        (call && call->generation != stream.generation()) || !entry->view.sync(stream)) return false;
    const bool accepted = !call || stream.complete_openui_query(*call, result);
    if (entry->view.shown == stream.snapshot()) return accepted;
    std::vector<Snapshot> messages;
    for (auto* row : visible)
      messages.push_back(row == entry ? stream.snapshot() : row->view.shown);
    return show(messages) && accepted;
  }

  Anchor capture(ScrollOptions options, bool for_resize = false) const {
    Anchor result;
    result.previous_y = viewport.scroll_y();
    if (visible.empty()) return result;
    auto saved = for_resize ? std::nullopt : resize.before_update(viewport);
    if (near_tail(viewport, options)) {
      if (saved && !saved->tail && !saved->positions.empty()) return std::move(*saved);
      if (options.follow_tail) result.tail = visible.back()->generation();
    }
    // When pinned, a publication can sample fresh fallback rows. When
    // reading, keep the following rows too. The first row can be evicted
    // while a larger viewport temporarily fits the entire transcript.
    if (for_resize && result.tail) return result;
    const float reading_y = viewport.scroll_y() + reading_inset(viewport, options);
    for (auto* entry : visible) {
      // A surviving pinned tail needs no block lookup. If it disappears,
      // only the preceding messages can provide a fallback.
      if (entry->generation() == result.tail) break;
      if (entry->host->y() + entry->host->height() <= reading_y) continue;
      // Preserve the exact word but refresh fallback offsets for the
      // current slice. Earlier resizes may have moved the following rows.
      if (result.positions.empty() && saved && saved->tracks_line() &&
          saved->positions.front().generation == entry->generation())
        result.positions.push_back(std::move(saved->positions.front()));
      else
        result.positions.push_back(entry->view.position(reading_y - entry->host->y()));
    }
    return result;
  }

  bool show(const std::vector<Snapshot>& messages) {
    if (publishing || messages.size() > capacity) return false;
    std::vector<Entry*> next(messages.size());
    bool changed = messages.size() != visible.size();
    for (size_t i = 0; i < messages.size(); ++i) {
      const auto& message = messages[i];
      if (!message || !message->document) return false;
      for (size_t j = 0; j < i; ++j)
        if (messages[j]->generation() == message->generation()) return false;
      next[i] = lookup(message->generation());
      if (next[i] && next[i]->view.shown->revision() > message->revision()) return false;
      if (!next[i] || i >= visible.size() || visible[i] != next[i] || next[i]->view.shown != message)
        changed = true;
    }
    if (!changed) return true;
    publishing = true;
    struct Guard { bool& flag; ~Guard() { flag = false; } } guard{publishing};
    // Repeated show() and set_images() calls may precede one Box update.
    // Only the first change sees the last committed geometry.
    auto saved = anchor ? Anchor{} : capture(scroll_options);
    // Only slots outside the live tree can receive a new generation.
    // At most one full window is staged beside the currently visible one.
    std::vector<Entry*> staged;
    staged.reserve(messages.size());
    auto discard = [&] { for (auto* entry : staged) entry->view.recycle(); };
    try {
      for (size_t i = 0; i < messages.size(); ++i) {
        if (next[i]) continue;
        auto free = std::find_if(pool.begin(), pool.end(),
            [](const auto& entry) { return !entry->view.shown; });
        if (free == pool.end()) {
          if (pool.size() >= 2 * capacity) { discard(); return false; }
          pool.push_back(std::make_unique<Entry>(box, pool.size()));
          next[i] = pool.back().get();
        } else {
          next[i] = free->get();
        }
        staged.push_back(next[i]);
        if (!next[i]->view.publish(messages[i])) { discard(); return false; }
      }
      for (size_t i = 0; i < messages.size(); ++i) {
        if (next[i]->view.shown == messages[i]) continue;
        if (!next[i]->view.publish(messages[i])) { discard(); return false; }
      }
      if (visible != next) {
        rows.reconcile(next, [](Entry* e) { return e->key; },
                       [](Box&, Entry* e) { return e->host; }, [](Element&, Entry*) {});
      }
    } catch (...) {
      discard();
      throw;
    }
    if (!anchor) anchor = std::move(saved);
    if (visible == next) return true;
    visible.swap(next);
    if (anchor->tail && !lookup(anchor->tail)) anchor->tail = 0;
    auto& positions = anchor->positions;
    positions.erase(std::remove_if(positions.begin(), positions.end(),
        [&](const auto& point) { return !lookup(point.generation); }), positions.end());
    for (auto* entry : next)
      if (std::find(visible.begin(), visible.end(), entry) == visible.end()) entry->view.recycle();
    return true;
  }
};

AgentTranscriptWindow::AgentTranscriptWindow(Box& box, Element& viewport, size_t capacity)
    : impl_(std::make_unique<Impl>(box, viewport, capacity)) {}

AgentTranscriptWindow::~AgentTranscriptWindow() {
  try { impl_->show({}); } catch (...) { /* Repeater destruction still detaches all hosts. */ }
}

bool AgentTranscriptWindow::show(const std::vector<Snapshot>& messages) {
  return impl_->show(messages);
}

std::vector<OpenUIField> AgentTranscriptWindow::openui_edits(const AgentSnapshot& basis) const {
  auto* entry = impl_->lookup(basis.generation());
  if (!entry || entry->view.shown.get() != &basis) return {};
  return entry->view.edits();
}

bool AgentTranscriptWindow::sync_openui_fields(AgentStreamSession& stream) {
  return impl_->update_openui(stream);
}

bool AgentTranscriptWindow::complete_openui_query(AgentStreamSession& stream, const OpenUIQueryCall& call,
                                                  std::optional<std::string_view> result) {
  return impl_->update_openui(stream, &call, result);
}

bool AgentTranscriptWindow::set_images(std::uint64_t generation, ImageMap images) {
  auto* entry = impl_->lookup(generation);
  if (!entry || impl_->publishing) return false;
  auto saved = impl_->anchor ? Impl::Anchor{} : impl_->capture(impl_->scroll_options);
  if (!entry->view.set_images(std::move(images))) return false;
  if (!impl_->anchor) impl_->anchor = std::move(saved);
  return true;
}

bool AgentTranscriptWindow::set_scroll_options(ScrollOptions options) {
  if (!valid_options(options)) return false;
  if (!impl_->visible.empty())
    impl_->resize.configure(impl_->viewport, impl_->anchor, impl_->scroll_options, options,
        [&](ScrollOptions sample) { return impl_->capture(sample); });
  impl_->scroll_options = options;
  return true;
}

void AgentTranscriptWindow::after_layout() {
  auto& viewport = impl_->viewport;
  impl_->resize.update(viewport, impl_->anchor, impl_->scroll_options,
      [&] { return impl_->capture(impl_->scroll_options, true); },
      [&](Impl::Anchor& anchor) {
        float y = 0;
        if (anchor.tail) y = viewport.max_scroll_y();
        else if (!anchor.positions.empty()) {
          auto& point = anchor.positions.front();
          if (auto* entry = impl_->lookup(point.generation))
            y = entry->host->y() + entry->view.restore(point, entry->host->height()) -
                reading_inset(viewport, impl_->scroll_options);
        }
        return y;
      });
}

size_t AgentTranscriptWindow::visible_count() const { return impl_->visible.size(); }

Element* AgentTranscriptWindow::message(std::uint64_t generation) const {
  auto* entry = impl_->lookup(generation);
  return entry ? entry->host : nullptr;
}

Element* AgentTranscriptWindow::find(std::uint64_t generation, std::string_view id) const {
  auto* entry = impl_->lookup(generation);
  return entry ? entry->view.find(id) : nullptr;
}

bool AgentTranscriptWindow::authorize(const AgentPermission& permit) {
  auto* entry = impl_->lookup(permit.generation);
  if (!entry) return false;
  auto& view = entry->view;
  return view.actions.authorize(impl_->box, *view.shown, view.bound, permit);
}

void AgentTranscriptWindow::revoke(std::uint64_t generation, std::string_view id) {
  if (auto* entry = impl_->lookup(generation)) entry->view.actions.revoke(std::string(id));
}

const AgentEvent* AgentTranscriptWindow::pending_event(std::uint64_t generation) const {
  auto* entry = impl_->lookup(generation);
  return entry && entry->view.edits().empty() ? entry->view.actions.pending() : nullptr;
}

std::optional<std::string> AgentTranscriptWindow::confirm_event(std::uint64_t generation,
                                                                std::uint64_t sequence) {
  auto* entry = impl_->lookup(generation);
  return entry && entry->view.edits().empty() ? entry->view.actions.confirm(sequence) : std::nullopt;
}

bool AgentTranscriptWindow::reject_event(std::uint64_t generation, std::uint64_t sequence) {
  auto* entry = impl_->lookup(generation);
  return entry && entry->view.actions.reject(sequence);
}

std::optional<AgentEvent> AgentTranscriptWindow::take_event(std::uint64_t generation) {
  auto* entry = impl_->lookup(generation);
  return entry && entry->view.edits().empty() ? entry->view.actions.take() : std::nullopt;
}

} // namespace openui
