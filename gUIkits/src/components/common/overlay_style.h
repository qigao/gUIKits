#pragma once

#include <gUIkits/core/presentation.h>
#include "part_style.h"

namespace gUIkits::detail {

// RenderManager applies the host opacity once to the whole overlay. After the
// logical close, keep drawing only while a CSS fade to zero is in progress.
inline bool overlay_is_painting(const Element& host, bool open) {
    return open || (host.computed_style().opacity == 0 &&
                    sample_unit_interval(host, StylePropertyId::Opacity, 0) > 0);
}

} // namespace gUIkits::detail
