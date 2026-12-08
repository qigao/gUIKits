#include "canvas_renderer.h"
#include "icons.h"

#include <flexUI/text_layout.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <sstream>
#include <utility>
#include <vector>

namespace streamflow {

namespace {

using flexUI::Color;
using flexUI::Paint;
using flexUI::RenderCommandList;

float measure_canvas_text(const std::string &text, const char *family, float font_size, bool bold) {
  flexUI::ComputedStyle st;
  st.font_family = family;
  st.font_size = font_size;
  st.font_weight = bold ? flexUI::FontWeight::Bold : flexUI::FontWeight::Normal;
  return flexUI::approximate_text_width(&st, text);
}

inline float centered_text_y(float rect_y, float rect_h, float font_size) {
  return rect_y + (rect_h - font_size) * 0.5f;
}

void draw_centered_pill(RenderCommandList &cmd, float x, float y, float w, float h, float radius,
                        Color bg, const std::string &text, const char *family, float font_size,
                        bool bold, Color fg) {
  cmd.draw_rect(x, y, w, h, radius, Paint::solid(bg), Paint::none(), 0.0f);
  const float tw = measure_canvas_text(text, family, font_size, bold);
  const float tx = x + std::max(4.0f, (w - tw) * 0.5f);
  cmd.draw_text(text, tx, centered_text_y(y, h, font_size), family, font_size, bold, fg);
}

std::string bezier_path(float x1, float y1, float x2, float y2, float &cx1, float &cx2) {
  const float dx = std::max(54.0f, std::fabs(x2 - x1) * 0.48f);
  cx1 = x1 + dx;
  cx2 = x2 - dx;
  char buf[160];
  std::snprintf(buf, sizeof(buf), "M %.2f %.2f C %.2f %.2f %.2f %.2f %.2f %.2f",
                static_cast<double>(x1), static_cast<double>(y1),
                static_cast<double>(cx1), static_cast<double>(y1),
                static_cast<double>(cx2), static_cast<double>(y2),
                static_cast<double>(x2), static_cast<double>(y2));
  return buf;
}

void eval_cubic(float t, float x1, float y1, float cx1, float cx2, float x2, float y2,
                float &ox, float &oy) {
  const float u = 1.0f - t;
  const float u2 = u * u;
  const float t2 = t * t;
  ox = u2 * u * x1 + 3.0f * u2 * t * cx1 + 3.0f * u * t2 * cx2 + t2 * t * x2;
  oy = u2 * u * y1 + 3.0f * u2 * t * y1 + 3.0f * u * t2 * y2 + t2 * t * y2;
}

struct Pt2 {
  float x = 0.0f;
  float y = 0.0f;
};

void stroke_dashed_polyline(RenderCommandList &cmd, const std::vector<Pt2> &pts, bool closed,
                            Color color, float stroke_w, float dash_len, float gap_len,
                            float phase = 0.0f) {
  if (pts.size() < 2) return;
  std::vector<Pt2> chain = pts;
  if (closed) chain.push_back(pts.front());

  std::vector<float> cum(chain.size(), 0.0f);
  for (std::size_t i = 1; i < chain.size(); ++i) {
    const float dx = chain[i].x - chain[i - 1].x;
    const float dy = chain[i].y - chain[i - 1].y;
    cum[i] = cum[i - 1] + std::hypot(dx, dy);
  }
  const float total = cum.back();
  if (total < 1.0f) return;

  const float period = std::max(2.0f, dash_len + gap_len);
  float offset = std::fmod(phase, period);
  if (offset < 0.0f) offset += period;

  auto sample_at = [&](float s) -> Pt2 {
    s = std::clamp(s, 0.0f, total);
    auto it = std::lower_bound(cum.begin(), cum.end(), s);
    std::size_t hi = static_cast<std::size_t>(std::distance(cum.begin(), it));
    if (hi == 0) return chain[0];
    if (hi >= chain.size()) return chain.back();
    const std::size_t lo = hi - 1;
    const float span = cum[hi] - cum[lo];
    const float f = span > 1e-5f ? (s - cum[lo]) / span : 0.0f;
    return {chain[lo].x + (chain[hi].x - chain[lo].x) * f,
            chain[lo].y + (chain[hi].y - chain[lo].y) * f};
  };

  std::string path;
  path.reserve(chain.size() * 24);
  char buf[64];

  for (float start = offset - period; start < total; start += period) {
    const float a = std::max(0.0f, start);
    const float b = std::min(total, start + dash_len);
    if (b - a < 0.5f) continue;

    const Pt2 p0 = sample_at(a);
    std::snprintf(buf, sizeof(buf), "M %.2f %.2f ", static_cast<double>(p0.x),
                  static_cast<double>(p0.y));
    path.append(buf);

    // Emit intermediate vertices inside [a, b] so dashes hug curves smoothly.
    auto it = std::upper_bound(cum.begin(), cum.end(), a);
    std::size_t idx = static_cast<std::size_t>(std::distance(cum.begin(), it));
    while (idx < cum.size() && cum[idx] < b) {
      std::snprintf(buf, sizeof(buf), "L %.2f %.2f ", static_cast<double>(chain[idx].x),
                    static_cast<double>(chain[idx].y));
      path.append(buf);
      ++idx;
    }

    const Pt2 p1 = sample_at(b);
    std::snprintf(buf, sizeof(buf), "L %.2f %.2f ", static_cast<double>(p1.x),
                  static_cast<double>(p1.y));
    path.append(buf);
  }

  if (!path.empty()) {
    cmd.stroke_path(std::move(path), Paint::solid(color), stroke_w);
  }
}

void draw_dashed_rounded_rect(RenderCommandList &cmd, float x, float y, float w, float h,
                              float radius, Color color, float stroke_w, float dash_len = 9.0f,
                              float gap_len = 6.0f) {
  const float r = std::clamp(radius, 0.0f, std::min(w, h) * 0.5f);
  constexpr int kArcSteps = 7;
  constexpr float kHalfPi = 1.57079632679f;
  std::vector<Pt2> pts;
  pts.reserve(4 * (kArcSteps + 1));

  auto add_arc = [&](float cx, float cy, float a0, float a1) {
    for (int i = 0; i <= kArcSteps; ++i) {
      const float a = a0 + (a1 - a0) * (static_cast<float>(i) / static_cast<float>(kArcSteps));
      pts.push_back({cx + std::cos(a) * r, cy + std::sin(a) * r});
    }
  };
  // Top-right -> bottom-right -> bottom-left -> top-left
  add_arc(x + w - r, y + r, -kHalfPi, 0.0f);
  add_arc(x + w - r, y + h - r, 0.0f, kHalfPi);
  add_arc(x + r, y + h - r, kHalfPi, 2.0f * kHalfPi);
  add_arc(x + r, y + r, 2.0f * kHalfPi, 3.0f * kHalfPi);

  stroke_dashed_polyline(cmd, pts, true, color, stroke_w, dash_len, gap_len, 0.0f);
}

void draw_dashed_bezier(RenderCommandList &cmd, float x1, float y1, float cx1, float cx2,
                        float x2, float y2, Color color, float stroke_w, float dash_len,
                        float gap_len, float phase) {
  constexpr int kSamples = 48;
  std::vector<Pt2> pts;
  pts.reserve(kSamples + 1);
  for (int i = 0; i <= kSamples; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(kSamples);
    float px = 0.0f;
    float py = 0.0f;
    eval_cubic(t, x1, y1, cx1, cx2, x2, y2, px, py);
    pts.push_back({px, py});
  }
  stroke_dashed_polyline(cmd, pts, false, color, stroke_w, dash_len, gap_len, phase);
}

Color apply_filter_tint(Color c, const std::string &filter) {
  if (filter == "grayscale") {
    const float luma = 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
    return Color(luma, luma, luma, c.a);
  }
  if (filter == "contrast") {
    const auto boost = [](float v) { return std::clamp((v - 0.5f) * 1.25f + 0.5f, 0.0f, 1.0f); };
    return Color(boost(c.r), boost(c.g), boost(c.b), c.a);
  }
  return c;
}

std::string truncate_text(const std::string &s, std::size_t max_cols) {
  std::size_t idx = 0;
  std::size_t cols = 0;
  std::size_t cut_byte = 0;
  while (idx < s.size()) {
    const unsigned char b = static_cast<unsigned char>(s[idx]);
    std::size_t step = 1;
    if ((b & 0xE0u) == 0xC0u) step = 2;
    else if ((b & 0xF0u) == 0xE0u) step = 3;
    else if ((b & 0xF8u) == 0xF0u) step = 4;
    if (idx + step > s.size()) break;
    cols += (step >= 3) ? 2 : 1;
    if (cols > max_cols) {
      return s.substr(0, cut_byte) + "...";
    }
    if (cols + 3 <= max_cols) {
      cut_byte = idx + step;
    }
    idx += step;
  }
  return s;
}

void draw_svg_icon_2x(RenderCommandList &cmd, const std::string &svg, float x, float y,
                      float w, float h) {
  cmd.save();
  cmd.translate(x, y);
  cmd.scale(0.5f, 0.5f);
  cmd.draw_svg_data(svg, 0.0f, 0.0f, w * 2.0f, h * 2.0f);
  cmd.restore();
}

void draw_shape(const CanvasShape &shape, bool selected, Lang lang, RenderCommandList &cmd) {
  const auto &th = shape_theme(shape.theme);
  const Color stroke_col = selected ? hex_color(0x2563eb) : th.border;
  const float stroke_w = selected ? 2.6f : (shape.dashed ? 1.8f : 1.5f);

  if (shape.kind == "note_sticky") {
    cmd.draw_rect(shape.x + 2.0f, shape.y + 4.0f, shape.w, shape.h, 14.0f,
                  Paint::solid(hex_color(0x0f172a, 0.08f)), Paint::none(), 0.0f);
    cmd.draw_rect(shape.x, shape.y, shape.w, shape.h, 14.0f,
                  Paint::solid(th.fill), Paint::solid(stroke_col), stroke_w);
    cmd.draw_rect(shape.x + 1.0f, shape.y + 1.0f, shape.w - 2.0f, 30.0f, 12.0f,
                  Paint::solid(th.header_bg), Paint::none(), 0.0f);
  } else if (shape.kind == "note_text") {
    if (selected) {
      cmd.draw_rect(shape.x, shape.y, shape.w, shape.h, 10.0f,
                    Paint::solid(hex_color(0x2563eb, 0.05f)), Paint::solid(stroke_col), 1.8f);
    }
  } else if (shape.kind == "shape_diamond") {
    const float mx = shape.x + shape.w * 0.5f;
    const float my = shape.y + shape.h * 0.5f;
    char d[180];
    std::snprintf(d, sizeof(d), "M %.1f %.1f L %.1f %.1f L %.1f %.1f L %.1f %.1f Z",
                  static_cast<double>(mx), static_cast<double>(shape.y),
                  static_cast<double>(shape.x + shape.w), static_cast<double>(my),
                  static_cast<double>(mx), static_cast<double>(shape.y + shape.h),
                  static_cast<double>(shape.x), static_cast<double>(my));
    cmd.fill_path(d, Paint::solid(th.soft_fill));
    cmd.stroke_path(d, Paint::solid(stroke_col), stroke_w);
  } else if (shape.kind == "shape_pill") {
    cmd.draw_rect(shape.x, shape.y, shape.w, shape.h, shape.h * 0.5f,
                  Paint::solid(th.soft_fill), Paint::solid(stroke_col), stroke_w);
  } else if (shape.kind == "shape_cylinder") {
    cmd.draw_rect(shape.x, shape.y + 14.0f, shape.w, shape.h - 24.0f, 12.0f,
                  Paint::solid(th.soft_fill), Paint::solid(stroke_col), stroke_w);
    cmd.draw_ellipse(shape.x + shape.w * 0.5f, shape.y + 16.0f, shape.w * 0.48f, 14.0f,
                     Paint::solid(th.fill), Paint::solid(stroke_col), stroke_w);
  } else if (shape.kind == "shape_cloud") {
    cmd.draw_rect(shape.x, shape.y + 10.0f, shape.w, shape.h - 14.0f, 32.0f,
                  Paint::solid(th.soft_fill), Paint::solid(stroke_col), stroke_w);
  } else if (shape.kind == "note_callout") {
    cmd.draw_rect(shape.x, shape.y, shape.w, shape.h, 14.0f,
                  Paint::solid(hex_color(0xffffff, 0.96f)), Paint::solid(stroke_col), stroke_w);
    cmd.draw_rect(shape.x + 2.0f, shape.y + 10.0f, 5.0f, shape.h - 20.0f, 3.0f,
                  Paint::solid(th.border), Paint::none(), 0.0f);
  } else {
    // shape_zone (dashed) or shape_rect
    if (shape.dashed && !selected) {
      cmd.draw_rect(shape.x, shape.y, shape.w, shape.h, 16.0f,
                    Paint::solid(th.soft_fill), Paint::none(), 0.0f);
      draw_dashed_rounded_rect(cmd, shape.x, shape.y, shape.w, shape.h, 16.0f,
                               stroke_col, stroke_w, 8.0f, 6.0f);
    } else {
      cmd.draw_rect(shape.x, shape.y, shape.w, shape.h, 16.0f,
                    Paint::solid(th.soft_fill), Paint::solid(stroke_col), stroke_w);
    }
  }

  const std::string title = shape.text.pick(lang);
  const bool show_icon = (shape.kind == "note_sticky" || shape.kind == "note_callout" ||
                          shape.kind == "shape_zone");
  const float base_x = shape.x + (shape.kind == "note_callout" ? 16.0f : 14.0f);
  const float title_y = shape.kind == "shape_diamond"
                            ? (shape.y + (shape.h - 13.0f) * 0.5f)
                            : (shape.y + (shape.kind == "shape_cylinder" ? 44.0f : 12.0f));
  if (show_icon) {
    draw_svg_icon_2x(cmd, icon_for_shape_kind(shape.kind, color_to_hex(th.text)),
                     base_x, title_y - 0.5f, 14.0f, 14.0f);
  }
  const float title_x = show_icon ? (base_x + 19.0f) : base_x;
  cmd.draw_text(truncate_text(title, 32), title_x, title_y, "sans-serif",
                13.0f, true, th.text);

  const std::string sub = shape.subtext.pick(lang);
  if (!sub.empty() && shape.kind != "shape_diamond") {
    std::istringstream iss(sub);
    std::string line;
    float ly = title_y + 20.0f;
    int count = 0;
    while (std::getline(iss, line) && count < 4) {
      cmd.draw_text(truncate_text(line, 44), base_x, ly, "sans-serif", 11.0f, false,
                    hex_color(0x475569));
      ly += 15.0f;
      ++count;
    }
  }
}

void draw_group_frame(const PipelineState &state, const GroupFrame &frame, RenderCommandList &cmd) {
  const auto &th = frame_theme(frame.theme);
  const bool selected = (state.selected_frame_id == frame.id);
  const Color border_col = selected ? hex_color(0x2563eb) : th.border;
  const float border_w = selected ? 2.4f : 2.0f;

  // Fill + dashed rounded border (switches to solid + blue glow ring when selected,
  // matching `.group-frame` & `.group-frame.selected` in streamflow_media_pipeline_canvas.html).
  if (selected) {
    cmd.draw_rect(frame.x - 3.5f, frame.y - 3.5f, frame.w + 7.0f, frame.h + 7.0f, 25.0f,
                  Paint::none(), Paint::solid(hex_color(0x2563eb, 0.22f)), 4.0f);
    cmd.draw_rect(frame.x, frame.y, frame.w, frame.h, 22.0f,
                  Paint::solid(th.soft_fill), Paint::solid(border_col), border_w);
  } else {
    cmd.draw_rect(frame.x, frame.y, frame.w, frame.h, 22.0f,
                  Paint::solid(th.soft_fill), Paint::none(), 0.0f);
    draw_dashed_rounded_rect(cmd, frame.x, frame.y, frame.w, frame.h, 22.0f,
                             border_col, border_w, 9.0f, 6.0f);
  }

  // Header strip with crisp SVG group icon
  const float hdr_y = frame.y + 2.0f;
  const float hdr_h = 38.0f;
  cmd.draw_rect(frame.x + 2.0f, hdr_y, frame.w - 4.0f, hdr_h, 19.0f,
                Paint::solid(th.header_bg), Paint::none(), 0.0f);
  draw_svg_icon_2x(cmd, icon_layers(color_to_hex(th.text)),
                   frame.x + 12.0f, hdr_y + (hdr_h - 16.0f) * 0.5f, 16.0f, 16.0f);

  const std::string title = frame.title.pick(state.lang);
  cmd.draw_text(truncate_text(title, 28), frame.x + 34.0f, centered_text_y(hdr_y, hdr_h, 13.0f),
                "sans-serif", 13.0f, true, th.text);

  const std::size_t member_count = state.nodes_inside_frame(frame).size();
  const std::string badge = std::to_string(member_count) + (state.lang == Lang::Zh ? " 项" : " items");
  const float badge_w = std::max(46.0f, measure_canvas_text(badge, "sans-serif", 11.0f, true) + 18.0f);
  const float badge_x = frame.x + frame.w - badge_w - 12.0f;
  if (frame.lock_members) {
    draw_svg_icon_2x(cmd, icon_lock(color_to_hex(th.text)),
                     badge_x - 20.0f, hdr_y + (hdr_h - 13.0f) * 0.5f, 13.0f, 13.0f);
  }
  draw_centered_pill(cmd, badge_x, hdr_y + (hdr_h - 20.0f) * 0.5f, badge_w, 20.0f, 10.0f,
                     hex_color(0xffffff, 0.85f), badge, "sans-serif", 11.0f, true, th.text);

  const std::string note = frame.notes.pick(state.lang);
  if (!note.empty()) {
    cmd.draw_text(truncate_text(note, 46), frame.x + 14.0f, frame.y + 46.0f,
                  "sans-serif", 11.0f, false, hex_color(0x64748b));
  }

  // Resize corner grip
  const float rx = frame.x + frame.w - 14.0f;
  const float ry = frame.y + frame.h - 14.0f;
  cmd.draw_line(rx + 2.0f, ry + 10.0f, rx + 10.0f, ry + 2.0f, Paint::solid(th.border), 1.6f);
  cmd.draw_line(rx + 6.0f, ry + 10.0f, rx + 10.0f, ry + 6.0f, Paint::solid(th.border), 1.6f);
}

void draw_flow_node(const PipelineState &state, const FlowNode &node, RenderCommandList &cmd) {
  const float w = PipelineState::kNodeWidth;
  const float h = PipelineState::estimate_node_height(node);
  const bool selected = (state.selected_node_id == node.id);
  const bool multi_sel = state.multi_nodes.count(node.id) > 0;
  const auto ctx = state.resolve_stream_context(node.id);
  const bool conflict = !ctx.conflicts.empty();

  cmd.save();
  if (node.bypassed) cmd.set_global_alpha(0.65f);

  // Soft elevation shadow
  cmd.draw_rect(node.x + 2.0f, node.y + 6.0f, w, h, 18.0f,
                Paint::solid(hex_color(0x0f172a, 0.08f)), Paint::none(), 0.0f);

  // Outer selection / conflict glow ring
  if (conflict) {
    cmd.draw_rect(node.x - 3.5f, node.y - 3.5f, w + 7.0f, h + 7.0f, 21.0f,
                  Paint::none(), Paint::solid(hex_color(0xef4444, 0.35f)), 4.0f);
  } else if (selected || multi_sel) {
    cmd.draw_rect(node.x - 3.5f, node.y - 3.5f, w + 7.0f, h + 7.0f, 21.0f,
                  Paint::none(), Paint::solid(hex_color(0x2563eb, 0.25f)), 4.0f);
  }

  // Main card body
  const Color bg = node.bypassed ? hex_color(0xf8fafc, 0.95f) : hex_color(0xffffff, 0.98f);
  const Color border = conflict                 ? hex_color(0xef4444)
                       : (selected || multi_sel) ? hex_color(0x2563eb)
                                                 : hex_color(0xe2e8f0);
  const float border_w = (conflict || selected || multi_sel) ? 2.0f : 1.5f;
  cmd.draw_rect(node.x, node.y, w, h, 18.0f, Paint::solid(bg), Paint::solid(border), border_w);

  // Top accent bar
  cmd.draw_rect(node.x + 14.0f, node.y + 1.0f, w - 28.0f, 3.5f, 2.0f,
                Paint::solid(conflict ? hex_color(0xef4444) : node.accent), Paint::none(), 0.0f);

  // Header SVG icon chip + badge pill
  const Color badge_bg(node.accent.r, node.accent.g, node.accent.b, 0.14f);
  cmd.draw_rect(node.x + 12.0f, node.y + 11.0f, 22.0f, 21.0f, 6.0f,
                Paint::solid(badge_bg), Paint::none(), 0.0f);
  draw_svg_icon_2x(cmd, icon_for_node_subtype(node.subtype, color_to_hex(node.accent)),
                   node.x + 15.5f, node.y + 14.0f, 15.0f, 15.0f);

  const float badge_x = node.x + 39.0f;
  const float badge_w = std::max(40.0f, measure_canvas_text(node.badge, "mono", 10.0f, true) + 14.0f);
  draw_centered_pill(cmd, badge_x, node.y + 12.0f, badge_w, 19.0f, 6.0f,
                     badge_bg, node.badge, "mono", 10.0f, true, node.accent);

  // Live / conflict / bypass status indicator on top-right
  if (conflict) {
    draw_centered_pill(cmd, node.x + w - 74.0f, node.y + 12.0f, 62.0f, 19.0f, 9.5f,
                       hex_color(0xffe4e6), "CONFLICT", "mono", 10.0f, true, hex_color(0xbe123c));
  } else if (node.bypassed) {
    draw_centered_pill(cmd, node.x + w - 66.0f, node.y + 12.0f, 54.0f, 19.0f, 9.5f,
                       hex_color(0xfef3c7), "BYPASS", "mono", 10.0f, true, hex_color(0xb45309));
  } else {
    cmd.draw_circle(node.x + w - 18.0f, node.y + 21.5f, 4.0f,
                    Paint::solid(state.live ? hex_color(0x10b981) : hex_color(0x94a3b8)),
                    Paint::none(), 0.0f);
  }

  // Title & subtitle
  cmd.draw_text(truncate_text(node.title.pick(state.lang), 28),
                node.x + 12.0f, node.y + 36.0f, "sans-serif", 13.0f, true,
                hex_color(0x0f172a));
  cmd.draw_text(truncate_text(node.subtitle.pick(state.lang), 34),
                node.x + 12.0f, node.y + 52.0f, "sans-serif", 11.0f, false,
                hex_color(0x64748b));

  // Divider line above ports
  cmd.draw_line(node.x + 10.0f, node.y + 70.0f, node.x + w - 10.0f, node.y + 70.0f,
                Paint::solid(hex_color(0xf1f5f9)), 1.0f);

  // Input ports (left edge)
  for (std::size_t i = 0; i < node.in_ports.size(); ++i) {
    float px = 0.0f, py = 0.0f;
    PipelineState::port_world_pos(node, false, i, px, py);
    cmd.draw_circle(px, py, 6.5f, Paint::solid(node.in_ports[i].color),
                    Paint::solid(hex_color(0xffffff)), 2.2f);
    cmd.draw_text(truncate_text(node.in_ports[i].label, 22),
                  node.x + 14.0f, py - 5.5f, "sans-serif", 11.0f, false, hex_color(0x475569));
  }

  // Output ports (right edge)
  for (std::size_t i = 0; i < node.out_ports.size(); ++i) {
    float px = 0.0f, py = 0.0f;
    PipelineState::port_world_pos(node, true, i, px, py);
    cmd.draw_circle(px, py, 6.5f, Paint::solid(node.out_ports[i].color),
                    Paint::solid(hex_color(0xffffff)), 2.2f);
    const std::string lbl = truncate_text(node.out_ports[i].label, 20);
    const float lx = node.in_ports.empty() ? (node.x + 14.0f) : (node.x + w * 0.48f);
    cmd.draw_text(lbl, lx, py - 5.5f, "sans-serif", 11.0f, false, hex_color(0x334155));
  }

  // Bottom summary pills
  const auto pills = state.node_summary_pills(node);
  float pill_x = node.x + 12.0f;
  const float pill_y = node.y + h - 22.0f;
  for (const auto &pill : pills) {
    const float pw = std::max(38.0f, measure_canvas_text(pill, "mono", 10.0f, false) + 12.0f);
    if (pill_x + pw > node.x + w - 10.0f) break;
    draw_centered_pill(cmd, pill_x, pill_y, pw, 16.0f, 5.0f,
                       hex_color(0xf1f5f9), pill, "mono", 10.0f, false, hex_color(0x334155));
    pill_x += pw + 6.0f;
  }

  cmd.restore();
}

} // namespace

void CanvasController::zoom_by(float delta, float pivot_x, float pivot_y) {
  const float prev = scale;
  const float next = std::clamp(prev + delta, 0.32f, 1.65f);
  const float ratio = next / prev;
  pan_x = pivot_x - (pivot_x - pan_x) * ratio;
  pan_y = pivot_y - (pivot_y - pan_y) * ratio;
  scale = next;
}

void CanvasController::fit_view(const PipelineState &state, float view_w, float view_h,
                                float left_inset, float right_inset) {
  if (view_w <= 40.0f || view_h <= 40.0f) return;
  float min_x = std::numeric_limits<float>::infinity();
  float min_y = std::numeric_limits<float>::infinity();
  float max_x = -std::numeric_limits<float>::infinity();
  float max_y = -std::numeric_limits<float>::infinity();
  for (const auto &n : state.nodes) {
    min_x = std::min(min_x, n.x);
    min_y = std::min(min_y, n.y - 30.0f);
    max_x = std::max(max_x, n.x + PipelineState::kNodeWidth);
    max_y = std::max(max_y, n.y + PipelineState::estimate_node_height(n));
  }
  for (const auto &f : state.frames) {
    min_x = std::min(min_x, f.x);
    min_y = std::min(min_y, f.y);
    max_x = std::max(max_x, f.x + f.w);
    max_y = std::max(max_y, f.y + f.h);
  }
  for (const auto &s : state.shapes) {
    min_x = std::min(min_x, s.x);
    min_y = std::min(min_y, s.y);
    max_x = std::max(max_x, s.x + s.w);
    max_y = std::max(max_y, s.y + s.h);
  }
  if (!std::isfinite(min_x)) {
    pan_x = left_inset + 24.0f;
    pan_y = 76.0f;
    scale = 0.85f;
    return;
  }
  const float avail_w = std::max(200.0f, view_w - left_inset - right_inset - 48.0f);
  const float avail_h = std::max(200.0f, view_h - 140.0f);
  const float world_w = std::max(100.0f, max_x - min_x);
  const float world_h = std::max(100.0f, max_y - min_y);
  scale = std::clamp(std::min(avail_w / world_w, avail_h / world_h), 0.38f, 1.05f);
  pan_x = left_inset + 24.0f + (avail_w - world_w * scale) * 0.5f - min_x * scale;
  pan_y = 76.0f + (avail_h - world_h * scale) * 0.5f - min_y * scale;
}

void CanvasController::paint_pipeline(const PipelineState &state, const flexUI::Element &elem,
                                      RenderCommandList &cmd) const {
  const float w = elem.width();
  const float h = elem.height();
  if (w <= 1.0f || h <= 1.0f) return;

  cmd.save();
  cmd.clip_rect(0.0f, 0.0f, w, h);

  // Light canvas base
  cmd.draw_rect(0.0f, 0.0f, w, h, 0.0f, Paint::solid(hex_color(0xf8fafc)), Paint::none(), 0.0f);

  // Dot-grid background aligned to world transform
  const float step = std::max(14.0f, 22.0f * scale);
  const float ox = std::fmod(pan_x, step);
  const float oy = std::fmod(pan_y, step);
  const float start_x = ox < 0.0f ? ox + step : ox;
  const float start_y = oy < 0.0f ? oy + step : oy;
  const Paint dot_paint = Paint::solid(hex_color(0xcbd5e1, 0.85f));
  for (float y = start_y; y < h; y += step) {
    for (float x = start_x; x < w; x += step) {
      cmd.draw_circle(x, y, 1.25f, dot_paint, Paint::none(), 0.0f);
    }
  }

  // World space transform
  cmd.save();
  cmd.translate(pan_x, pan_y);
  cmd.scale(scale, scale);

  // 1. Stage column headers
  struct StageHdr { float x; Color dot; const char *zh; const char *en; };
  const StageHdr stages[4] = {
      {50.0f, hex_color(0x3b82f6), "1. 接入源 (Sources)", "1. Stream Sources"},
      {396.0f, hex_color(0x8b5cf6), "2. 核心路由 (ZLMediaKit + GOWVP)", "2. Core Router (ZLM + GOWVP)"},
      {764.0f, hex_color(0x14b8a6), "3. 流处理应用 (App Processors)", "3. App Processors"},
      {1154.0f, hex_color(0xf97316), "4. 分发输出 (Sinks)", "4. Distribution Sinks"},
  };
  for (const auto &st : stages) {
    cmd.draw_circle(st.x, 22.0f, 4.0f, Paint::solid(st.dot), Paint::none(), 0.0f);
    cmd.draw_text(state.lang == Lang::Zh ? st.zh : st.en, st.x + 10.0f, 16.5f,
                  "sans-serif", 11.0f, true, hex_color(0x94a3b8));
  }

  // 2. Group frames
  for (const auto &frame : state.frames) {
    draw_group_frame(state, frame, cmd);
  }

  // 3. Background shapes
  for (const auto &shape : state.shapes) {
    if (!shape.front_layer) {
      const bool sel = (state.selected_shape_id == shape.id) || state.multi_shapes.count(shape.id) > 0;
      draw_shape(shape, sel, state.lang, cmd);
    }
  }

  // 4. Cubic Bezier media edges with live flow pulses
  for (const auto &edge : state.edges) {
    const auto *from = state.find_node(edge.from_node);
    const auto *to = state.find_node(edge.to_node);
    if (!from || !to) continue;
    std::size_t fi = 0, ti = 0;
    for (std::size_t i = 0; i < from->out_ports.size(); ++i) {
      if (from->out_ports[i].id == edge.from_port) { fi = i; break; }
    }
    for (std::size_t i = 0; i < to->in_ports.size(); ++i) {
      if (to->in_ports[i].id == edge.to_port) { ti = i; break; }
    }
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    PipelineState::port_world_pos(*from, true, fi, x1, y1);
    PipelineState::port_world_pos(*to, false, ti, x2, y2);
    float cx1 = 0, cx2 = 0;
    const std::string d = bezier_path(x1, y1, x2, y2, cx1, cx2);
    const bool conflict = state.edge_has_conflict(edge);
    const Color base_col = conflict ? hex_color(0xef4444) : edge.color;

    if (conflict) {
      cmd.stroke_path(d, Paint::solid(hex_color(0xef4444, 0.24f)), 7.2f);
    }

    if (state.live) {
      // Smooth translucent carrier track + animated flowing dashed stream (exact HTML edgeDashFlow)
      cmd.stroke_path(d, Paint::solid(Color(base_col.r, base_col.g, base_col.b, 0.24f)),
                      conflict ? 3.8f : 3.2f);
      const float phase = static_cast<float>(anim_time * 32.0);
      draw_dashed_bezier(cmd, x1, y1, cx1, cx2, x2, y2, base_col,
                         conflict ? 3.0f : 2.5f, 8.0f, 5.5f, phase);

      // Animated flowing packets riding along the Bezier curve
      const float base_t = static_cast<float>(std::fmod(anim_time * 0.55, 1.0));
      for (int p = 0; p < 3; ++p) {
        const float t = std::fmod(base_t + static_cast<float>(p) / 3.0f, 1.0f);
        float px = 0.0f, py = 0.0f;
        eval_cubic(t, x1, y1, cx1, cx2, x2, y2, px, py);
        cmd.draw_circle(px, py, conflict ? 4.2f : 3.4f,
                        Paint::solid(base_col),
                        Paint::solid(hex_color(0xffffff)), 1.4f);
      }
    } else {
      // Paused static dashed line matching `.edge-paused`
      draw_dashed_bezier(cmd, x1, y1, cx1, cx2, x2, y2,
                         Color(base_col.r, base_col.g, base_col.b, 0.52f),
                         2.2f, 5.5f, 5.5f, 0.0f);
    }
  }

  // Live wire drag preview (smooth flowing dashed preview)
  if (drag_mode == DragMode::Wire) {
    if (const auto *from = state.find_node(wire_from_node)) {
      std::size_t fi = 0;
      for (std::size_t i = 0; i < from->out_ports.size(); ++i) {
        if (from->out_ports[i].id == wire_from_port) { fi = i; break; }
      }
      float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
      PipelineState::port_world_pos(*from, true, fi, x1, y1);
      screen_to_world(cur_local_x, cur_local_y, x2, y2);
      float cx1 = 0, cx2 = 0;
      (void)bezier_path(x1, y1, x2, y2, cx1, cx2);
      draw_dashed_bezier(cmd, x1, y1, cx1, cx2, x2, y2, hex_color(0x2563eb),
                         2.8f, 8.0f, 5.0f, static_cast<float>(anim_time * 36.0));
      cmd.draw_circle(x2, y2, 5.0f, Paint::solid(hex_color(0x2563eb)), Paint::solid(hex_color(0xffffff)), 1.5f);
    }
  }

  // 5. Flow nodes
  for (const auto &node : state.nodes) {
    draw_flow_node(state, node, cmd);
  }

  // 6. Foreground annotations & sticky notes
  for (const auto &shape : state.shapes) {
    if (shape.front_layer) {
      const bool sel = (state.selected_shape_id == shape.id) || state.multi_shapes.count(shape.id) > 0;
      draw_shape(shape, sel, state.lang, cmd);
    }
  }

  cmd.restore(); // pop world transform

  // 7. Marquee selection box (screen-local space)
  if (drag_mode == DragMode::Marquee) {
    const float mx = std::min(start_local_x, cur_local_x);
    const float my = std::min(start_local_y, cur_local_y);
    const float mw = std::fabs(cur_local_x - start_local_x);
    const float mh = std::fabs(cur_local_y - start_local_y);
    cmd.draw_rect(mx, my, mw, mh, 6.0f,
                  Paint::solid(hex_color(0x2563eb, 0.12f)),
                  Paint::solid(hex_color(0x2563eb)), 1.8f);
  }

  cmd.restore();
}

bool CanvasController::handle_input(PipelineState &state, flexUI::NativeCanvasWidget &widget,
                                    const flexUI::Event &event, flexUI::Element &elem,
                                    const std::function<void()> &on_ui_changed) {
  using flexUI::EventType;
  using flexUI::MouseButton;

  const float lx = event.x - elem.absolute_x();
  const float ly = event.y - elem.absolute_y();

  if (event.type == EventType::MouseWheel) {
    const float delta = event.delta_y > 0.0f ? 0.10f : -0.10f;
    zoom_by(delta, lx, ly);
    elem.mark_paint_dirty();
    if (on_ui_changed) on_ui_changed();
    return true;
  }

  if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
    start_local_x = cur_local_x = lx;
    start_local_y = cur_local_y = ly;
    moved = false;
    float wx = 0.0f, wy = 0.0f;
    screen_to_world(lx, ly, wx, wy);

    const bool shift = (event.mods & static_cast<int>(flexUI::KeyMod::Shift)) != 0;

    // 1. Output port hit -> start wiring
    for (auto it = state.nodes.rbegin(); it != state.nodes.rend(); ++it) {
      for (std::size_t i = 0; i < it->out_ports.size(); ++i) {
        float px = 0, py = 0;
        PipelineState::port_world_pos(*it, true, i, px, py);
        if (std::hypot(wx - px, wy - py) <= 13.0f) {
          drag_mode = DragMode::Wire;
          wire_from_node = it->id;
          wire_from_port = it->out_ports[i].id;
          wire_color = it->out_ports[i].color;
          widget.request_pointer_capture();
          elem.mark_paint_dirty();
          return true;
        }
      }
    }

    // 2. Foreground shapes hit
    for (auto it = state.shapes.rbegin(); it != state.shapes.rend(); ++it) {
      if (!it->front_layer) continue;
      if (wx >= it->x && wx <= it->x + it->w && wy >= it->y && wy <= it->y + it->h) {
        if (shift) {
          if (!state.multi_shapes.erase(it->id)) state.multi_shapes.insert(it->id);
        } else {
          state.select_shape(it->id);
          drag_mode = DragMode::DragShape;
          drag_target_id = it->id;
          init_x = it->x; init_y = it->y;
          widget.request_pointer_capture();
        }
        elem.mark_paint_dirty();
        if (on_ui_changed) on_ui_changed();
        return true;
      }
    }

    // 3. FlowNode hit
    for (auto it = state.nodes.rbegin(); it != state.nodes.rend(); ++it) {
      const float nh = PipelineState::estimate_node_height(*it);
      if (wx >= it->x && wx <= it->x + PipelineState::kNodeWidth &&
          wy >= it->y && wy <= it->y + nh) {
        if (shift) {
          state.selected_node_id.clear();
          state.selected_frame_id.clear();
          state.selected_shape_id.clear();
          if (!state.multi_nodes.erase(it->id)) state.multi_nodes.insert(it->id);
        } else {
          const bool in_multi = state.multi_nodes.count(it->id) > 0 && state.multi_nodes.size() > 1;
          if (!in_multi) state.select_node(it->id);
          drag_mode = DragMode::DragNode;
          drag_target_id = it->id;
          init_x = it->x; init_y = it->y;
          batch_nodes.clear();
          if (in_multi) {
            for (const auto &nid : state.multi_nodes) {
              if (const auto *n = state.find_node(nid)) batch_nodes.push_back({nid, {n->x, n->y}});
            }
          } else {
            batch_nodes.push_back({it->id, {it->x, it->y}});
          }
          widget.request_pointer_capture();
        }
        elem.mark_paint_dirty();
        if (on_ui_changed) on_ui_changed();
        return true;
      }
    }

    // 4. GroupFrame hit (resize corner or header/body)
    for (auto it = state.frames.rbegin(); it != state.frames.rend(); ++it) {
      if (wx >= it->x && wx <= it->x + it->w && wy >= it->y && wy <= it->y + it->h) {
        if (wx >= it->x + it->w - 24.0f && wy >= it->y + it->h - 24.0f) {
          state.select_frame(it->id);
          drag_mode = DragMode::ResizeFrame;
          drag_target_id = it->id;
          init_w = it->w; init_h = it->h;
          widget.request_pointer_capture();
          elem.mark_paint_dirty();
          if (on_ui_changed) on_ui_changed();
          return true;
        }
        if (shift || pointer_mode == PointerMode::Select) {
          drag_mode = DragMode::Marquee;
          widget.request_pointer_capture();
          elem.mark_paint_dirty();
          return true;
        }
        state.select_frame(it->id);
        drag_mode = DragMode::DragFrame;
        drag_target_id = it->id;
        init_x = it->x; init_y = it->y;
        batch_nodes.clear();
        for (auto *n : state.nodes_inside_frame(*it)) {
          batch_nodes.push_back({n->id, {n->x, n->y}});
        }
        batch_shapes.clear();
        for (auto *s : state.shapes_inside_frame(*it)) {
          batch_shapes.push_back({s->id, {s->x, s->y}});
        }
        widget.request_pointer_capture();
        elem.mark_paint_dirty();
        if (on_ui_changed) on_ui_changed();
        return true;
      }
    }

    // 5. Background shape hit
    for (auto it = state.shapes.rbegin(); it != state.shapes.rend(); ++it) {
      if (it->front_layer) continue;
      if (wx >= it->x && wx <= it->x + it->w && wy >= it->y && wy <= it->y + it->h) {
        state.select_shape(it->id);
        drag_mode = DragMode::DragShape;
        drag_target_id = it->id;
        init_x = it->x; init_y = it->y;
        widget.request_pointer_capture();
        elem.mark_paint_dirty();
        if (on_ui_changed) on_ui_changed();
        return true;
      }
    }

    // 6. Empty canvas -> Marquee or Pan
    if (shift || pointer_mode == PointerMode::Select) {
      drag_mode = DragMode::Marquee;
      widget.request_pointer_capture();
      elem.mark_paint_dirty();
      return true;
    }

    drag_mode = DragMode::Pan;
    init_pan_x = pan_x;
    init_pan_y = pan_y;
    widget.request_pointer_capture();
    return true;
  }

  if (event.type == EventType::MouseMove && drag_mode != DragMode::None) {
    cur_local_x = lx;
    cur_local_y = ly;
    const float dx_screen = lx - start_local_x;
    const float dy_screen = ly - start_local_y;
    if (std::hypot(dx_screen, dy_screen) > 3.0f) moved = true;
    const float dx_world = dx_screen / scale;
    const float dy_world = dy_screen / scale;

    if (drag_mode == DragMode::Pan) {
      pan_x = init_pan_x + dx_screen;
      pan_y = init_pan_y + dy_screen;
    } else if (drag_mode == DragMode::DragNode) {
      for (const auto &[nid, pos] : batch_nodes) {
        if (auto *n = state.find_node(nid)) {
          n->x = std::round(pos.first + dx_world);
          n->y = std::round(pos.second + dy_world);
        }
      }
      state.dirty = true;
    } else if (drag_mode == DragMode::DragFrame) {
      if (auto *f = state.find_frame(drag_target_id)) {
        f->x = std::round(init_x + dx_world);
        f->y = std::round(init_y + dy_world);
      }
      for (const auto &[nid, pos] : batch_nodes) {
        if (auto *n = state.find_node(nid)) {
          n->x = std::round(pos.first + dx_world);
          n->y = std::round(pos.second + dy_world);
        }
      }
      for (const auto &[sid, pos] : batch_shapes) {
        if (auto *s = state.find_shape(sid)) {
          s->x = std::round(pos.first + dx_world);
          s->y = std::round(pos.second + dy_world);
        }
      }
      state.dirty = true;
    } else if (drag_mode == DragMode::ResizeFrame) {
      if (auto *f = state.find_frame(drag_target_id)) {
        f->w = std::max(240.0f, std::round(init_w + dx_world));
        f->h = std::max(180.0f, std::round(init_h + dy_world));
      }
      state.dirty = true;
    } else if (drag_mode == DragMode::DragShape) {
      if (auto *s = state.find_shape(drag_target_id)) {
        s->x = std::round(init_x + dx_world);
        s->y = std::round(init_y + dy_world);
      }
      state.dirty = true;
    }
    elem.mark_paint_dirty();
    return true;
  }

  if (event.type == EventType::MouseUp && drag_mode != DragMode::None) {
    const DragMode finished = drag_mode;
    drag_mode = DragMode::None;
    widget.release_pointer_capture();

    if (finished == DragMode::Wire) {
      float wx = 0, wy = 0;
      screen_to_world(lx, ly, wx, wy);
      for (const auto &node : state.nodes) {
        if (node.id == wire_from_node) continue;
        for (std::size_t i = 0; i < node.in_ports.size(); ++i) {
          float px = 0, py = 0;
          PipelineState::port_world_pos(node, false, i, px, py);
          if (std::hypot(wx - px, wy - py) <= 18.0f) {
            if (state.connect_ports(wire_from_node, wire_from_port, node.id, node.in_ports[i].id)) {
              state.show_toast(state.lang == Lang::Zh ? "已连接媒体流端口" : "Connected stream ports");
              if (on_ui_changed) on_ui_changed();
            }
            break;
          }
        }
      }
    } else if (finished == DragMode::Marquee) {
      float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
      screen_to_world(std::min(start_local_x, lx), std::min(start_local_y, ly), x1, y1);
      screen_to_world(std::max(start_local_x, lx), std::max(start_local_y, ly), x2, y2);
      state.clear_selection();
      for (const auto &n : state.nodes) {
        const float cx = n.x + PipelineState::kNodeWidth * 0.5f;
        const float cy = n.y + PipelineState::estimate_node_height(n) * 0.5f;
        if (cx >= x1 && cx <= x2 && cy >= y1 && cy <= y2) state.multi_nodes.insert(n.id);
      }
      for (const auto &s : state.shapes) {
        const float cx = s.x + s.w * 0.5f;
        const float cy = s.y + s.h * 0.5f;
        if (cx >= x1 && cx <= x2 && cy >= y1 && cy <= y2) state.multi_shapes.insert(s.id);
      }
      if (on_ui_changed) on_ui_changed();
    } else if (finished == DragMode::Pan && !moved) {
      // Clicking empty canvas clears selection
      state.clear_selection();
      if (on_ui_changed) on_ui_changed();
    }
    elem.mark_paint_dirty();
    return true;
  }

  return false;
}

void CanvasController::paint_stream_preview(const PipelineState &state, const FlowNode &node,
                                            const flexUI::Element &elem,
                                            RenderCommandList &cmd) const {
  const float w = elem.width();
  const float h = elem.height();
  if (w <= 8.0f || h <= 8.0f) return;

  const auto ctx = state.resolve_stream_context(node.id);
  const float tick = static_cast<float>(anim_time * 60.0);

  cmd.save();
  cmd.clip_rect(0.0f, 0.0f, w, h);

  // Apply optional zoom crop from Filter node
  cmd.save();
  if (ctx.zoom_crop > 1.01f) {
    cmd.translate(w * 0.5f, h * 0.5f);
    cmd.scale(ctx.zoom_crop, ctx.zoom_crop);
    cmd.translate(-w * 0.5f, -h * 0.5f);
  }

  if (ctx.scene == "warehouse") {
    cmd.draw_rect(0, 0, w, h, 0,
                  Paint::solid(apply_filter_tint(hex_color(0x131d31), ctx.filter)),
                  Paint::none(), 0.0f);
    const Paint rack = Paint::solid(apply_filter_tint(hex_color(0x94a3b8, 0.25f), ctx.filter));
    for (int i = 1; i < 5; ++i) {
      const float rx = (w / 5.0f) * static_cast<float>(i);
      cmd.draw_line(rx, h * 0.18f, rx, h * 0.90f, rack, 1.5f);
    }
    cmd.draw_line(0, h * 0.52f, w, h * 0.52f, rack, 1.2f);
  } else {
    cmd.draw_rect(0, 0, w, h * 0.45f, 0,
                  Paint::solid(apply_filter_tint(hex_color(0x162b4c), ctx.filter)),
                  Paint::none(), 0.0f);
    cmd.draw_rect(0, h * 0.45f, w, h * 0.55f, 0,
                  Paint::solid(apply_filter_tint(hex_color(0x1e293b), ctx.filter)),
                  Paint::none(), 0.0f);
    const Paint lane = Paint::solid(apply_filter_tint(hex_color(0xffffff, 0.26f), ctx.filter));
    cmd.draw_line(w * 0.46f, h * 0.45f, w * 0.18f, h, lane, 2.0f);
    cmd.draw_line(w * 0.54f, h * 0.45f, w * 0.82f, h, lane, 2.0f);
  }

  // Moving vehicles
  const float car1_x = std::fmod(tick * 1.8f, w + 100.0f) - 50.0f;
  const float car1_y = h * 0.58f;
  const float car_w = w * 0.17f;
  const float car_h = h * 0.14f;
  cmd.draw_rect(car1_x, car1_y, car_w, car_h, 5.0f,
                Paint::solid(apply_filter_tint(hex_color(0x38bdf8), ctx.filter)),
                Paint::none(), 0.0f);

  const float car2_x = w - (std::fmod(tick * 1.3f + 140.0f, w + 110.0f) - 50.0f);
  const float car2_y = h * 0.74f;
  cmd.draw_rect(car2_x, car2_y, car_w * 1.12f, car_h, 5.0f,
                Paint::solid(apply_filter_tint(hex_color(0xf59e0b), ctx.filter)),
                Paint::none(), 0.0f);

  // 1. AI YOLOv8 bounding boxes
  if (ctx.has_ai && ctx.ai_draw_boxes) {
    char conf_buf[32];
    std::snprintf(conf_buf, sizeof(conf_buf), "car %.2f",
                  static_cast<double>(std::clamp(0.94f - ctx.ai_conf * 0.08f, 0.5f, 0.99f)));
    cmd.draw_rect(car1_x - 3.0f, car1_y - 3.0f, car_w + 6.0f, car_h + 6.0f, 3.0f,
                  Paint::none(), Paint::solid(hex_color(0xa855f7)), 1.8f);
    draw_centered_pill(cmd, car1_x - 3.0f, car1_y - 18.0f, 66.0f, 15.0f, 3.0f,
                       hex_color(0xa855f7, 0.90f), conf_buf, "mono", 10.0f, true, hex_color(0xffffff));

    cmd.draw_rect(car2_x - 3.0f, car2_y - 3.0f, car_w * 1.12f + 6.0f, car_h + 6.0f, 3.0f,
                  Paint::none(), Paint::solid(hex_color(0x22c55e)), 1.8f);
    draw_centered_pill(cmd, car2_x - 3.0f, car2_y - 18.0f, 70.0f, 15.0f, 3.0f,
                       hex_color(0x22c55e, 0.90f), "truck 0.89", "mono", 10.0f, true, hex_color(0xffffff));
  }

  cmd.restore(); // pop zoom crop

  // 2. ROI Privacy Mosaic overlay
  if (ctx.has_privacy) {
    float rx = w * 0.33f, ry = h * 0.36f, rw = w * 0.34f, rh = h * 0.28f;
    if (ctx.privacy_region == "left-lane") { rx = w * 0.08f; ry = h * 0.44f; rw = w * 0.28f; rh = h * 0.32f; }
    if (ctx.privacy_region == "right-gate") { rx = w * 0.62f; ry = h * 0.36f; rw = w * 0.28f; rh = h * 0.32f; }
    const float cell = std::max(7.0f, static_cast<float>(ctx.privacy_mosaic_size) * 0.8f);
    for (float yy = ry; yy < ry + rh; yy += cell) {
      for (float xx = rx; xx < rx + rw; xx += cell) {
        const bool even = (static_cast<int>((xx - rx) / cell) + static_cast<int>((yy - ry) / cell)) % 2 == 0;
        cmd.draw_rect(xx, yy, std::min(cell, rx + rw - xx), std::min(cell, ry + rh - yy), 0.0f,
                      Paint::solid(even ? hex_color(0x94a3b8, 0.78f) : hex_color(0x475569, 0.86f)),
                      Paint::none(), 0.0f);
      }
    }
    cmd.draw_rect(rx, ry, rw, rh, 2.0f, Paint::none(), Paint::solid(hex_color(0xec4899)), 1.6f);
  }

  // 3. OSD Watermark pill
  if (ctx.has_osd && (!ctx.osd_text.empty() || ctx.osd_timestamp)) {
    char clock_buf[32];
    const int sec = static_cast<int>(anim_time) % 60;
    const int ms = static_cast<int>(anim_time * 1000.0) % 1000;
    std::snprintf(clock_buf, sizeof(clock_buf), "12:00:%02d.%03d", sec, ms);
    const std::string lbl = ctx.osd_text + (ctx.osd_timestamp ? (std::string(" ") + clock_buf) : "");
    const std::string disp_lbl = truncate_text(lbl, 34);
    const float pill_w = std::min(w - 20.0f, measure_canvas_text(disp_lbl, "mono", 10.0f, true) + 14.0f);
    float ox = w - pill_w - 10.0f;
    float oy = 32.0f;
    if (ctx.osd_position == "top-left") { ox = 10.0f; oy = 32.0f; }
    if (ctx.osd_position == "bottom-left") { ox = 10.0f; oy = h - 26.0f; }
    draw_centered_pill(cmd, ox, oy, pill_w, 19.0f, 5.0f,
                       hex_color(0x0f172a, 0.72f), disp_lbl, "mono", 10.0f, true, hex_color(0xf8fafc));
  }

  // 4. Audio VU meter
  const float meter_h = h * 0.36f;
  const float mx = w - 14.0f;
  const float my = h - meter_h - 10.0f;
  cmd.draw_rect(mx, my, 6.0f, meter_h, 3.0f, Paint::solid(hex_color(0x0f172a, 0.75f)), Paint::none(), 0.0f);
  const float wave = 0.45f + 0.35f * std::sin(tick * 0.18f) + (static_cast<float>(ctx.audio_gain_db) / 30.0f);
  const float fill_h = std::clamp(meter_h * wave, 4.0f, meter_h);
  cmd.draw_rect(mx, my + (meter_h - fill_h), 6.0f, fill_h, 3.0f,
                Paint::solid(ctx.audio_gain_db > 6 ? hex_color(0xf59e0b) : hex_color(0x10b981)),
                Paint::none(), 0.0f);

  // 5. Top HUD telemetry badges
  const std::string spec_tag = ctx.resolution + " · " + ctx.codec + " · " + std::to_string(ctx.fps) + "fps";
  const float spec_w = std::min(w * 0.65f, measure_canvas_text(spec_tag, "mono", 10.0f, true) + 16.0f);
  draw_centered_pill(cmd, 8.0f, 8.0f, spec_w, 19.0f, 6.0f,
                     hex_color(0x000000, 0.68f), spec_tag, "mono", 10.0f, true, hex_color(0x6ee7b7));

  const std::string lat_tag = "+" + std::to_string(ctx.latency_ms) + "ms";
  const float lat_w = std::max(52.0f, measure_canvas_text(lat_tag, "mono", 10.0f, true) + 14.0f);
  draw_centered_pill(cmd, w - lat_w - 8.0f, 8.0f, lat_w, 19.0f, 6.0f,
                     hex_color(0x000000, 0.68f), lat_tag, "mono", 10.0f, true, hex_color(0x7dd3fc));

  // 6. Conflict banner overlay
  if (!ctx.conflicts.empty()) {
    cmd.draw_rect(8.0f, h - 32.0f, w - 16.0f, 24.0f, 8.0f,
                  Paint::solid(hex_color(0xe11d48, 0.94f)), Paint::none(), 0.0f);
    cmd.draw_text(truncate_text(ctx.conflicts.front(), 46), 16.0f, centered_text_y(h - 32.0f, 24.0f, 11.0f),
                  "sans-serif", 11.0f, true, hex_color(0xffffff));
  }

  cmd.restore();
}

} // namespace streamflow
