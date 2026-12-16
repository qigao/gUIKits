/*
 * gUIkits - Shared Virtual List Windowing Math (Mode A & Mode B)
 *
 * Computes bounded visible index slices and pixel-exact leading/trailing spacer
 * heights for 10k-100k+ row streams with O(visible window) Box elements.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace gUIkits {

struct VirtualWindowSpec {
  std::size_t total_items = 0;
  float item_height = 40.0f;
  float gap = 0.0f;
  float viewport_height = 0.0f;
  float scroll_y = 0.0f;
  std::size_t overscan = 3;
};

struct VirtualWindowSlice {
  std::size_t first_index = 0;
  std::size_t end_index = 0;
  float top_spacer_height = 0.0f;
  float bottom_spacer_height = 0.0f;
  float total_height = 0.0f;

  std::size_t visible_count() const noexcept {
    return end_index > first_index ? (end_index - first_index) : 0;
  }

  bool operator==(const VirtualWindowSlice &other) const noexcept {
    return first_index == other.first_index && end_index == other.end_index &&
           std::fabs(top_spacer_height - other.top_spacer_height) <= 0.01f &&
           std::fabs(bottom_spacer_height - other.bottom_spacer_height) <= 0.01f &&
           std::fabs(total_height - other.total_height) <= 0.01f;
  }
  bool operator!=(const VirtualWindowSlice &other) const noexcept {
    return !(*this == other);
  }
};

inline VirtualWindowSlice compute_virtual_window(const VirtualWindowSpec &spec) noexcept {
  VirtualWindowSlice slice;
  if (spec.total_items == 0 || !std::isfinite(spec.item_height) || spec.item_height <= 0.0f) {
    return slice;
  }
  const float gap = (std::isfinite(spec.gap) && spec.gap > 0.0f) ? spec.gap : 0.0f;
  const float stride = spec.item_height + gap;
  const double total_h =
      static_cast<double>(spec.total_items) * static_cast<double>(spec.item_height) +
      (spec.total_items > 1 ? static_cast<double>(spec.total_items - 1) * static_cast<double>(gap)
                            : 0.0);
  slice.total_height = static_cast<float>(total_h);

  const float viewport_h =
      (std::isfinite(spec.viewport_height) && spec.viewport_height > 0.0f)
          ? spec.viewport_height
          : (stride * 8.0f);
  const float max_scroll = std::max(0.0f, slice.total_height - viewport_h);
  const float clamped_scroll =
      std::clamp((std::isfinite(spec.scroll_y) ? spec.scroll_y : 0.0f), 0.0f, max_scroll);

  const std::size_t raw_first = std::min<std::size_t>(
      spec.total_items,
      static_cast<std::size_t>(std::floor(static_cast<double>(clamped_scroll) / stride)));
  const std::size_t first = (raw_first > spec.overscan) ? (raw_first - spec.overscan) : 0;
  const std::size_t visible_rows =
      static_cast<std::size_t>(std::ceil(static_cast<double>(viewport_h) / stride)) + 1;
  const std::size_t end =
      std::min<std::size_t>(spec.total_items, raw_first + visible_rows + spec.overscan);

  slice.first_index = first;
  slice.end_index = end;

  const std::size_t count = slice.visible_count();
  const double top_h = static_cast<double>(first) * static_cast<double>(stride);
  const double win_h =
      count == 0
          ? 0.0
          : (static_cast<double>(count) * static_cast<double>(spec.item_height) +
             (count > 1 ? static_cast<double>(count - 1) * static_cast<double>(gap) : 0.0));
  const double bottom_h = std::max(0.0, total_h - top_h - win_h);

  slice.top_spacer_height = static_cast<float>(top_h);
  slice.bottom_spacer_height = static_cast<float>(bottom_h);
  return slice;
}

} // namespace gUIkits
