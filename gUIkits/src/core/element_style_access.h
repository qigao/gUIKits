#pragma once

#include <gUIkits/core/element.h>

namespace gUIkits::detail {

// Internal style initialization for detached views and renderer fixtures.
// This header is not part of the installed SDK.
struct ElementStyleAccess {
  static ComputedStyle& edit(Element& element) noexcept { return element.style_; }
};

}  // namespace gUIkits::detail
