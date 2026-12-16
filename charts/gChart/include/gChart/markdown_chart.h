#pragma once

#include <memory>
#include <string_view>

namespace gUIkits { class Widget; }

namespace gChart::api {

// Build a self-contained Markdown plot. The caller owns it and supplies its layout.
std::unique_ptr<gUIkits::Widget> create_markdown_chart(std::string_view source, float width, float height);

}  // namespace gChart::api
