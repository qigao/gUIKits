#pragma once

#include <string>
#include <string_view>

namespace gUIkits {

/// Returns the built-in DaisyUI themes and component styles followed by app CSS.
/// Opt in on an XML container with class="daisy-ui" and data-theme="nord".
std::string daisyui_stylesheet(std::string_view application_css = {});

} // namespace gUIkits
