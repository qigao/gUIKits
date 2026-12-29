#include <gUIkits/components/desktop_control.h>
#include <gUIkits/core/box.h>
#include <gUIkits/detail/css_render_transform.h>
#include <algorithm>
#include <cmath>

namespace gUIkits {

void DesktopControl::repaint() {
  if (auto* host = host_element()) repaint(0, 0, host->width(), host->height());
}

void DesktopControl::repaint_scroll(float dy, float fixed_right) {
  auto* host = host_element();
  if (!host) return;
  auto* box = host->owner_box_;
  if (!box || !box->incremental_rendering() || has_overlay() || dy == 0 ||
      dy != std::trunc(dy) || std::abs(dy) >= host->height()) return repaint();
  for (auto* ancestor = host; ancestor; ancestor = ancestor->parent_elem()) {
    const auto& style = ancestor->computed_style();
    if (style.group_blur || !style.filter_blur.empty() || !style.backdrop_blur.empty() ||
        style.filter_drop_shadow.enabled) return repaint();
  }
  const auto r = detail::css_render_rect_bounds(host, 0, 0, host->width(), host->height());
  if (r.top_left.x != r.bottom_left.x || r.top_left.y != r.top_right.y ||
      std::abs(r.bottom_right.y - r.top_left.y - host->height()) > .001f ||
      std::abs(r.bottom_right.x - r.top_left.x - host->width()) > .001f ||
      r.x < 0 || r.y < 0 || r.bottom_right.x > box->viewport_width() ||
      r.bottom_right.y > box->viewport_height()) return repaint();
  const int x = int(r.x), y = int(r.y);
  const int right = int(std::ceil(r.bottom_right.x));
  const int gutter = right - int(std::floor(r.bottom_right.x - fixed_right));
  host->mark_dirty(layout::DirtyFlags::Visual);
  box->invalidate_region({x, y, right - x, int(std::ceil(r.bottom_right.y)) - y, int(dy), gutter});
}

void DesktopControl::repaint(float x, float y, float width, float height) {
  auto* host = host_element();
  if (!host) return;
  auto* box = host->owner_box_;
  if (!box || !box->incremental_rendering() || has_overlay() || width <= 0 || height <= 0)
    return host->mark_paint_dirty();

  // Effects can extend outside the local clip. Leave them to the normal pass.
  for (auto* ancestor = host; ancestor; ancestor = ancestor->parent_elem()) {
    const auto& style = ancestor->computed_style();
    if (style.group_blur || !style.filter_blur.empty() || !style.backdrop_blur.empty() ||
        style.filter_drop_shadow.enabled) return host->mark_paint_dirty();
  }
  const auto r = detail::css_render_rect_bounds(host, x, y, width, height);
  const float right = std::ceil(r.x + r.width) + 1;
  const float bottom = std::ceil(r.y + r.height) + 1;
  if (!(r.x >= 0 && r.y >= 0 && right < 1e9f && bottom < 1e9f &&
        r.width > 0 && r.height > 0)) return host->mark_paint_dirty();
  const int left = std::max(0, int(r.x) - 1);
  const int top = std::max(0, int(r.y) - 1);
  const int end_x = int(std::min(right, box->viewport_width()));
  const int end_y = int(std::min(bottom, box->viewport_height()));
  host->mark_dirty(layout::DirtyFlags::Visual);
  box->invalidate_region({left, top, end_x - left, end_y - top});
}

} // namespace gUIkits
