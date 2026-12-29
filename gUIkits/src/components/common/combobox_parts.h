#pragma once

#include "control_style.h"
#include "part_size.h"
#include <gUIkits/core/presentation.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <graphics/svg_path_format.h>

namespace gUIkits::detail {

enum class ComboKind { Select, Dropdown };

template<class Create>
void build_combo_parts(Create create) {
  create("label");
  create("arrow");
  // The popup is in world coordinates. These styles are shared by virtual
  // rows and must never draw a second copy inside the trigger.
  for (auto name : {"popup", "option", "selection", "highlight", "disabled-option"}) {
    // Layout recomputes visibility on every pass. Keep the style source
    // hidden structurally so it cannot cover the trigger after a reflow.
    if (auto* layer = create(name)) layer->set_attribute("hidden");
  }
}

inline Color combo_ink(const Element* part, Color fallback) {
  return part && part->computed_style().declares(ComputedStyle::Foreground)
      ? part->computed_style().text_color : fallback;
}

inline void combo_box(RenderCommandList& out, const ComputedStyle* s,
                      float x, float y, float w, float h, float radius,
                      float stroke, Color fill, float opacity = 1) {
  Color border{0.78f, 0.78f, 0.78f, 1};
  if (s) {
    if (control_has_fill(*s)) fill = s->background_color;
    if (control_has_border_color(*s)) border = s->border_color;
    if (s->declares(ComputedStyle::BorderWidth) || control_border_width(*s) > 0)
      stroke = control_border_width(*s);
    radius = control_radius(*s, radius);
  }
  fill.a *= opacity;
  border.a *= opacity;
  out.draw_rect(x, y, w, h, radius, Paint::solid(fill), Paint::none(), 0);
  if (stroke > 0)
    out.draw_rect(x, y, w, h, radius, Paint::none(), Paint::solid(border), stroke);
}

struct ComboTrigger {
  float left, label_width, x, y, w, h;
  ComboTrigger(const Element& host, const Element* arrow, ComboKind kind) {
    const auto& s = host.computed_style();
    const bool select = kind == ComboKind::Select;
    left = s.declares(ComputedStyle::Padding) ? s.padding[3] : 12;
    const float right = s.declares(ComputedStyle::Padding) ? s.padding[1] : 12;
    w = std::min(host.width(), part_width(arrow, select ? 12 : 8));
    h = std::min(host.height(), part_height(arrow, select ? 6 : 5));
    x = std::max(0.0f, host.width() - right - w);
    y = (host.height() - h) * 0.5f;
    label_width = std::max(0.0f, x - left - (w > 0 ? 14 : 0));
  }

  void layout(const Element& elem, Element* label, Element* arrow) const {
    if (label) {
      label->set_layout_bounds(left, 0, label_width, elem.height());
      label->set_visible(label_width > 0);
    }
    if (arrow) {
      arrow->set_layout_bounds(x, y, w, h);
      arrow->set_visible(w > 0 && h > 0);
    }
  }
};

inline void combo_arrow(RenderCommandList& out, const ComputedStyle& s,
                        float x, float y, float w, float h, bool open, ComboKind kind) {
  if (w <= 0 || h <= 0) return;
  const auto color = s.declares(ComputedStyle::Foreground)
      ? s.text_color : Color{0.39f, 0.39f, 0.39f, 1};
  if (!out.capabilities().path_drawing) {
    const float glyph = std::max(w, s.font_size);
    emit_text_block(out, layout_text_block(&s, open ? u8"▴" : u8"▾",
        x + (w - glyph) / 2, y + (h - glyph) / 2, glyph, glyph, color,
        TextVerticalAlign::Middle));
    return;
  }
  char path[160];
  const bool solid = kind == ComboKind::Select;
  graphics::format_svg_path(path, sizeof(path),
      solid ? "M %.4g %.4g L %.4g %.4g L %.4g %.4g Z" : "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
      x, open ? y + h : y, x + w / 2, open ? y : y + h, x + w, open ? y + h : y);
  if (solid) out.fill_path(path, Paint::solid(color));
  else out.stroke_path(path, Paint::solid(color), 2);
}

inline void draw_combo_trigger(RenderCommandList& out, const Element& host,
                               const Element* label, const Element* arrow,
                               const std::string& text, bool placeholder, bool open,
                               ComboKind kind, bool use_children) {
  const auto& s = host.computed_style();
  const bool select = kind == ComboKind::Select;
  combo_box(out, &s, 0, 0, host.width(), host.height(), select ? 4 : 6,
            select && (open || host.has_state("focus")) ? 2 : 1, {1, 1, 1, 1});
  if (use_children && label && arrow) return;
  const ComboTrigger box(host, arrow, kind);
  if (!text.empty() && box.label_width > 0) {
    auto ink = combo_ink(label, placeholder ? Color{0.59f, 0.59f, 0.59f, 1} : s.text_color);
    emit_text_block(out, layout_text_block(label ? &label->computed_style() : &s, text,
        box.left, 0, box.label_width, host.height(), ink, TextVerticalAlign::Middle));
  }
  combo_arrow(out, arrow ? arrow->computed_style() : s, box.x, box.y, box.w, box.h, open, kind);
}

inline bool combo_trigger_hit(const Element& elem, const Event& event) {
  const auto p = css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
  return p.x >= 0 && p.x < elem.width() && p.y >= 0 && p.y < elem.height();
}

struct ComboPopup {
  const Element& host;
  const Element* panel;
  const Element* option;
  const Element* selection;
  const Element* highlight;
  const Element* disabled;
  ComboKind kind;
  int count;

  struct View {
    float x, y, width, height, viewport, row, max_scroll, scroll;

    int hit(const Event& event) const {
      if (row <= 0 || event.x < x || event.x >= x + width ||
          event.y < y || event.y >= y + height) return -1;
      return static_cast<int>((event.y - y + scroll) / row);
    }

    float reveal(int index) const {
      if (index < 0 || viewport <= 0) return scroll;
      const float top = index * row;
      return std::clamp(scroll, std::max(0.0f, top - std::max(0.0f, viewport - row)), top);
    }

    float wheel(const Event& event) const {
      return std::clamp(scroll - event.delta_y * 20, 0.0f, max_scroll);
    }
  };

  float row_height() const {
    return part_height(option, kind == ComboKind::Select
        ? 32.0f : host.computed_style().font_size * 2.5f);
  }

  View view(float offset) const {
    const auto anchor = css_render_world_bounds(&host);
    const bool select = kind == ComboKind::Select;
    const float row = row_height();
    const float content = row * count;
    float limit = select ? content : 200.0f;
    if (panel) {
      const auto& max = panel->computed_style().layout.max_height;
      if (max.kind == CssSizeKind::Length) limit = std::max(0.0f, max.value);
      limit = std::min(limit, part_height(panel, limit));
    }
    const float height = std::min(content, limit);
    const float max_scroll = content - height;
    // Reveal clips the list without moving the scroll target on each frame.
    const float reveal = panel ? sample_unit_interval(*panel, StylePropertyId::MotionProgress, 1) : 1;
    return {anchor.x, anchor.y + anchor.height + (select ? 0 : 4), anchor.width,
            height * reveal, height, row, max_scroll, std::clamp(offset, 0.0f, max_scroll)};
  }

  template<class Label, class Enabled>
  void draw(RenderCommandList& out, float offset, int selected, int hovered,
            Label label, Enabled enabled) const {
    const auto v = view(offset);
    if (v.height <= 0 || v.width <= 0 || v.row <= 0) return;
    const auto* s = panel ? &panel->computed_style() : nullptr;
    const float opacity = panel ? sample_unit_interval(*panel, StylePropertyId::Opacity, s->opacity) : 1;
    if (opacity <= 0) return;
    const bool select = kind == ComboKind::Select;
    const float radius = s ? control_radius(*s, select ? 4 : 6) : (select ? 4 : 6);
    if (!select && (!s || !control_has_fill(*s) || s->background_color.a > 0)) {
      out.draw_rect(v.x + 2, v.y + 2, v.width, v.height, radius,
          Paint::solid(Color{0, 0, 0, 0.12f * opacity}), Paint::none(), 0);
    }
    combo_box(out, s, v.x, v.y, v.width, v.height, radius, 1, {1, 1, 1, 1}, opacity);
    out.save();
    if (radius > 0 && out.capabilities().rounded_clip)
      out.clip_rounded_rect(v.x, v.y, v.width, v.height, radius);
    else
      out.clip_rect(v.x, v.y, v.width, v.height);
    const auto& base = option ? option->computed_style() : host.computed_style();
    const Color normal = combo_ink(option, combo_ink(panel, host.computed_style().text_color));
    const float left = base.declares(ComputedStyle::Padding) ? base.padding[3] : 12;
    const float right = base.declares(ComputedStyle::Padding) ? base.padding[1] : 12;
    const float available = std::max(0.0f, v.width - left - right - (select ? 12 : 18));
    for (int i = static_cast<int>(v.scroll / v.row); i < count; ++i) {
      const float y = v.y + i * v.row - v.scroll;
      if (y >= v.y + v.height) break;
      const bool inactive = !enabled(i);
      const bool hot = !inactive && i == hovered;
      const Element* layer = inactive ? disabled : hot ? highlight : i == selected ? selection : nullptr;
      Color bg = option ? base.background_color : Color{0, 0, 0, 0};
      if (hot) bg = {0.94f, 0.94f, 0.94f, 1};
      else if (i == selected && select) bg = {0.90f, 0.94f, 1, 1};
      if (layer && control_has_fill(layer->computed_style())) bg = layer->computed_style().background_color;
      bg.a *= opacity;
      if (bg.a > 0)
        out.draw_rect(v.x, y, v.width, v.row, 0, Paint::solid(bg), Paint::none(), 0);
      Color ink = normal;
      if (inactive) ink.a *= 0.5f;
      ink = combo_ink(layer, ink);
      ink.a *= opacity;
      if (available > 0)
        emit_text_block(out, layout_text_block(&base, label(i), v.x + left, y, available,
                                              v.row, ink, TextVerticalAlign::Middle));
      if (!select && i == selected && out.capabilities().path_drawing) {
        const float cx = v.x + v.width - right - 6, cy = y + v.row / 2;
        char path[128];
        graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
                                  cx - 4, cy, cx - 1, cy + 3, cx + 4, cy - 3);
        out.stroke_path(path, Paint::solid(ink), 2);
      }
    }
    out.restore();
  }
};

} // namespace gUIkits::detail
