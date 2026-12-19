#pragma once

#include <gChart/diagrams.h>

#include <gUIkits/box.h>
#include <gUIkits/render_command.h>

#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace gChart::diagrams {

constexpr float diagram_width = 740.0f;
constexpr float diagram_height = 410.0f;
constexpr auto diagram_font = "sans-serif";

class Diagram {
public:
  explicit Diagram(gUIkits::Box &box, float width = diagram_width, float height = diagram_height);
  gUIkits::graphics::TextMetrics measure(std::string_view label, float size = 14.0f, bool bold = false) const;
  void text(std::string_view label, float x, float y, float size = 14.0f,
            gUIkits::Color color = ink, bool bold = false);
  void center(std::string_view label, float x, float y, float size = 14.0f,
              gUIkits::Color color = ink, bool bold = false);
  void rect(float x, float y, float w, float h, gUIkits::Color fill,
            gUIkits::Color border = gUIkits::Color::Transparent, float radius = 5.0f);
  void line(float x1, float y1, float x2, float y2, gUIkits::Color color = rule, float width = 1.0f);
  void arrow(float x1, float y1, float x2, float y2, gUIkits::Color color = accent, bool dashed = false);
  gUIkits::Element *mount();

  static const gUIkits::Color ink, muted, rule, accent, surface;
  static gUIkits::Color series(std::size_t index);

  gUIkits::RenderCommandList commands;
  const float width;
  const float height;

private:
  gUIkits::Box &box_;
};

template <auto Parse, auto Free>
auto parse_mermaid(const Source &sample) {
  auto *parsed = Parse(sample.source.c_str());
  if (!parsed) throw std::runtime_error(std::string("Invalid Mermaid ") + sample.name);
  return std::unique_ptr<std::remove_pointer_t<decltype(parsed)>, decltype(Free)>(parsed, Free);
}

gUIkits::Element *dot_preview(gUIkits::Box &box, std::string_view source, bool polyline = false);
gUIkits::Element *mermaid_graph(gUIkits::Box &box, const Source &sample);
gUIkits::Element *mermaid_story(gUIkits::Box &box, const Source &sample);
gUIkits::Element *mermaid_chart(gUIkits::Box &box, const Source &sample);

} // namespace gChart::diagrams
