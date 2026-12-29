#pragma once

#include <gUIkits/core/element.h>
#include <algorithm>

namespace gUIkits::detail {

// Intrinsic measurement and final layout use the same part dimensions.
// An explicit zero is meaningful, including on terminal backends.
inline float part_width(const Element* part, float intrinsic) {
  if (!part || part->computed_style().width_size.kind == CssSizeKind::Auto)
    return intrinsic;
  return std::max(part->computed_style().width, 0.0f);
}

inline float part_height(const Element* part, float intrinsic) {
  if (!part || part->computed_style().height_size.kind == CssSizeKind::Auto)
    return intrinsic;
  return std::max(part->computed_style().height, 0.0f);
}

}  // namespace gUIkits::detail
