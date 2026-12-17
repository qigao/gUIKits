#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace gUIkits { class Widget; class Element; }

namespace gChart::api {

// Build a self-contained Markdown plot. The caller owns it and supplies its layout.
std::unique_ptr<gUIkits::Widget> create_markdown_chart(std::string_view source, float width, float height);

using ResolveImage = std::function<std::string(std::string_view)>;
std::unique_ptr<gUIkits::Widget> create_markdown_chart(
    std::string_view source, float width, float height, const ResolveImage& resolve);

// Record a Mermaid, DOT or Infographic fence using the host's text metrics.
std::unique_ptr<gUIkits::Widget> create_markdown_diagram(
    const gUIkits::Element& host, std::string_view language, std::string_view source);

}  // namespace gChart::api
