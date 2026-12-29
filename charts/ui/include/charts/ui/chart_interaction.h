#pragma once

#include <charts/ui/chart_theme.h>
#include <gUIkits/interaction/pan_zoom.h>
#include <gUIkits/motion/spring.h>
#include <gUIkits/render_command.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace charts::ui {

/// Semantic hit region in logical diagram/infographic canvas coordinates.
struct ChartHitRegion {
  std::string id;
  std::string group;
  std::string label;
  double value = 0.0;
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;

  bool contains(float px, float py, float pad = 2.0f) const noexcept {
    return px >= x - pad && px <= x + width + pad &&
           py >= y - pad && py <= y + height + pad;
  }
};

struct CanvasPlacement {
  float scale = 1.0f;
  float tx = 0.0f;
  float ty = 0.0f;

  void screen_to_canvas(float sx, float sy, float& cx, float& cy) const noexcept {
    const float inv = (scale > 1e-5f) ? (1.0f / scale) : 1.0f;
    cx = (sx - tx) * inv;
    cy = (sy - ty) * inv;
  }
};

/// Spring-driven camera (PanZoom) + entrance/data-transition reveal progress powered by gUIkits::motion.
class ChartViewportMotion {
public:
  void trigger_reveal(bool reduced_motion) {
    if (reduced_motion) {
      reveal_.position = 1.0;
      reveal_.velocity = 0.0;
      reveal_target_ = 1.0;
    } else {
      reveal_.position = 0.0;
      reveal_.velocity = 0.0;
      reveal_target_ = 1.0;
    }
  }

  void snap_camera(float zoom, float pan_x, float pan_y) {
    camera_.zoom = std::clamp(zoom, 1.0f, max_zoom_);
    camera_.panX = pan_x;
    camera_.panY = pan_y;
    zoom_spring_.position = camera_.zoom;
    zoom_spring_.velocity = 0.0;
    pan_x_spring_.position = camera_.panX;
    pan_x_spring_.velocity = 0.0;
    pan_y_spring_.position = camera_.panY;
    pan_y_spring_.velocity = 0.0;
  }

  void set_camera_target(float zoom, float pan_x, float pan_y,
                         float view_w, float view_h, float content_w, float content_h,
                         bool reduced_motion) {
    camera_.zoom = std::clamp(zoom, 1.0f, max_zoom_);
    camera_.panX = pan_x;
    camera_.panY = pan_y;
    const auto layout = fit_layout(view_w, view_h, content_w, content_h);
    camera_.clamp(layout);
    if (reduced_motion) {
      snap_camera(camera_.zoom, camera_.panX, camera_.panY);
    }
  }

  void magnify_at(float view_w, float view_h, float content_w, float content_h,
                  float local_x, float local_y, float factor, bool reduced_motion) {
    const auto layout = fit_layout(view_w, view_h, content_w, content_h);
    camera_.magnify(layout, max_zoom_, local_x, local_y, factor);
    if (reduced_motion) {
      snap_camera(camera_.zoom, camera_.panX, camera_.panY);
    }
  }

  void pan_by(float view_w, float view_h, float content_w, float content_h,
              float dx, float dy, bool immediate = true) {
    const auto layout = fit_layout(view_w, view_h, content_w, content_h);
    camera_.panX += dx;
    camera_.panY += dy;
    camera_.clamp(layout);
    if (immediate) {
      pan_x_spring_.position = camera_.panX;
      pan_x_spring_.velocity = 0.0;
      pan_y_spring_.position = camera_.panY;
      pan_y_spring_.velocity = 0.0;
    }
  }

  void reset(bool reduced_motion) {
    camera_.zoom = 1.0f;
    camera_.panX = 0.0f;
    camera_.panY = 0.0f;
    if (reduced_motion) {
      snap_camera(1.0f, 0.0f, 0.0f);
    }
  }

  /// Smoothly focus camera onto a hit region in logical canvas coordinates.
  void focus_region(const ChartHitRegion& region, float view_w, float view_h,
                    float content_w, float content_h, bool reduced_motion,
                    float desired_zoom = 2.0f) {
    if (content_w <= 0.0f || content_h <= 0.0f || view_w <= 0.0f || view_h <= 0.0f) return;
    const auto layout = fit_layout(view_w, view_h, content_w, content_h);
    const float target_zoom = std::clamp(desired_zoom, 1.25f, max_zoom_);
    const float u = std::clamp((region.x + region.width * 0.5f) / content_w, 0.0f, 1.0f);
    const float v = std::clamp((region.y + region.height * 0.5f) / content_h, 0.0f, 1.0f);
    const float pan_x = (0.5f - u) * layout.content_width * target_zoom;
    const float pan_y = (0.5f - v) * layout.content_height * target_zoom;
    set_camera_target(target_zoom, pan_x, pan_y, view_w, view_h, content_w, content_h,
                      reduced_motion);
  }

  bool active() const noexcept {
    auto moving = [](const gUIkits::motion::Spring& s, double target, double eps) {
      return std::abs(s.position - target) > eps || std::abs(s.velocity) > eps;
    };
    return moving(reveal_, reveal_target_, 1e-3) ||
           moving(zoom_spring_, camera_.zoom, 1e-3) ||
           moving(pan_x_spring_, camera_.panX, 0.25) ||
           moving(pan_y_spring_, camera_.panY, 0.25);
  }

  bool advance(float delta_ms, const gUIkits::ComputedStyle& style, bool reduced_motion) {
    if (reduced_motion) {
      const bool was_active = active();
      reveal_.position = reveal_target_;
      reveal_.velocity = 0.0;
      snap_camera(camera_.zoom, camera_.panX, camera_.panY);
      return was_active;
    }
    if (delta_ms <= 0.0f || !std::isfinite(delta_ms)) return false;
    if (!active()) return false;
    const double dt = std::min(static_cast<double>(delta_ms) * 0.001, 0.05);
    const auto cfg = gUIkits::motion::spring_config(style);
    reveal_.advance(dt, reveal_target_, cfg.frequency, cfg.damping);
    zoom_spring_.advance(dt, camera_.zoom, cfg.frequency, cfg.damping);
    pan_x_spring_.advance(dt, camera_.panX, cfg.frequency, cfg.damping);
    pan_y_spring_.advance(dt, camera_.panY, cfg.frequency, cfg.damping);
    if (!active()) {
      reveal_.position = reveal_target_;
      reveal_.velocity = 0.0;
      snap_camera(camera_.zoom, camera_.panX, camera_.panY);
    }
    return true;
  }

  CanvasPlacement placement(float view_w, float view_h,
                            float content_w, float content_h) const noexcept {
    if (view_w <= 0.0f || view_h <= 0.0f || content_w <= 0.0f || content_h <= 0.0f) {
      return {};
    }
    const auto layout = fit_layout(view_w, view_h, content_w, content_h);
    gUIkits::interaction::PanZoom live;
    live.zoom = static_cast<float>(std::clamp(zoom_spring_.position, 0.5, static_cast<double>(max_zoom_)));
    live.panX = static_cast<float>(pan_x_spring_.position);
    live.panY = static_cast<float>(pan_y_spring_.position);
    const auto b = live.bounds(layout);
    const float base_scale = (std::min)(view_w / content_w, view_h / content_h);
    return {base_scale * live.zoom, b.x, b.y};
  }

  float reveal_progress() const noexcept {
    return std::clamp(static_cast<float>(reveal_.position), 0.0f, 1.0f);
  }

  float zoom() const noexcept { return camera_.zoom; }

private:
  static gUIkits::interaction::PanZoom::Layout fit_layout(
      float view_w, float view_h, float content_w, float content_h) noexcept {
    if (content_w <= 0.0f || content_h <= 0.0f || view_w <= 0.0f || view_h <= 0.0f) {
      return {view_w, view_h, 0.0f, 0.0f};
    }
    const float s = (std::min)(view_w / content_w, view_h / content_h);
    return {view_w, view_h, content_w * s, content_h * s};
  }

  float max_zoom_ = 5.0f;
  gUIkits::interaction::PanZoom camera_{};
  gUIkits::motion::Spring zoom_spring_{1.0, 0.0};
  gUIkits::motion::Spring pan_x_spring_{0.0, 0.0};
  gUIkits::motion::Spring pan_y_spring_{0.0, 0.0};
  gUIkits::motion::Spring reveal_{1.0, 0.0};
  double reveal_target_ = 1.0;
};

inline std::unordered_set<std::string> parse_id_list(std::string_view csv) {
  std::unordered_set<std::string> out;
  std::size_t pos = 0;
  while (pos < csv.size()) {
    const auto next = csv.find_first_of(",;", pos);
    const auto end = (next == std::string_view::npos) ? csv.size() : next;
    std::size_t first = pos;
    while (first < end && (csv[first] == ' ' || csv[first] == '\t')) ++first;
    std::size_t last = end;
    while (last > first && (csv[last - 1] == ' ' || csv[last - 1] == '\t')) --last;
    if (last > first) out.emplace(csv.substr(first, last - first));
    if (next == std::string_view::npos) break;
    pos = next + 1;
  }
  return out;
}

inline const ChartHitRegion* hit_test_regions(
    const std::vector<ChartHitRegion>& regions, float canvas_x, float canvas_y) noexcept {
  // Search in reverse so top-most / last-drawn regions win.
  for (auto it = regions.rbegin(); it != regions.rend(); ++it) {
    if (it->contains(canvas_x, canvas_y)) return &(*it);
  }
  return nullptr;
}

inline const ChartHitRegion* find_region_by_id(
    const std::vector<ChartHitRegion>& regions, std::string_view id) noexcept {
  for (const auto& r : regions) {
    if (r.id == id) return &r;
  }
  return nullptr;
}

inline void paint_region_overlays(
    gUIkits::RenderCommandList& commands,
    const std::vector<ChartHitRegion>& regions,
    const ChartThemeTokens& theme,
    std::string_view selected_id,
    std::string_view hovered_id,
    const std::unordered_set<std::string>& highlighted_ids) {
  for (const auto& r : regions) {
    const bool is_selected = !selected_id.empty() && r.id == selected_id;
    const bool is_hovered = !hovered_id.empty() && r.id == hovered_id;
    const bool is_highlighted = highlighted_ids.count(r.id) > 0;
    if (!is_selected && !is_hovered && !is_highlighted) continue;

    if (is_selected || is_highlighted) {
      gUIkits::Color tint = theme.selection;
      tint.a = is_selected ? 0.14f : 0.10f;
      gUIkits::Color ring = theme.selection;
      ring.a = is_selected ? 0.95f : 0.80f;
      commands.draw_rect(r.x - 3.0f, r.y - 3.0f, r.width + 6.0f, r.height + 6.0f, 8.0f,
                         gUIkits::Paint::solid(tint), gUIkits::Paint::solid(ring),
                         is_selected ? 2.5f : 2.0f);
    } else if (is_hovered) {
      gUIkits::Color tint = theme.hover;
      tint.a = 0.08f;
      gUIkits::Color ring = theme.hover;
      ring.a = 0.65f;
      commands.draw_rect(r.x - 2.0f, r.y - 2.0f, r.width + 4.0f, r.height + 4.0f, 7.0f,
                         gUIkits::Paint::solid(tint), gUIkits::Paint::solid(ring), 1.5f);
    }
  }
}

}  // namespace charts::ui
