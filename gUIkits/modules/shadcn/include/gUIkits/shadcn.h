#pragma once

#include <string>
#include <string_view>

namespace gUIkits {

/// Returns the scoped shadcn styles followed by the application's CSS.
/// Opt in with class="shadcn-ui" and select light or dark with data-theme.
std::string shadcn_stylesheet(std::string_view application_css = {});

} // namespace gUIkits
