#pragma once

#include <gChart/diagrams.h>

#include <charts/ui/chart_interaction.h>
#include <charts/ui/chart_theme.h>
#include <gUIkits/core/box.h>
#include <gUIkits/render_command.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace gChart::diagrams {

constexpr float diagram_width = 740.0f;
constexpr float diagram_height = 410.0f;
constexpr auto diagram_font = "sans-serif";

struct DiagramScene {
  gUIkits::RenderCommandList commands;
  float width = diagram_width;
  float height = diagram_height;
  std::vector<charts::ui::ChartHitRegion> regions;

  DiagramScene() : commands(gUIkits::graphics::RendererCapabilities{}) {}
  explicit DiagramScene(gUIkits::graphics::RendererCapabilities caps,
                        float w = diagram_width, float h = diagram_height)
      : commands(caps), width(w), height(h) {}
};

class Diagram {
public:
  Diagram(const gUIkits::Box *box, const charts::ui::ChartThemeTokens &theme,
          float width = diagram_width, float height = diagram_height);

  gUIkits::graphics::TextMetrics measure(std::string_view label, float size = 14.0f,
                                         bool bold = false) const;
  void text(std::string_view label, float x, float y, float size = 14.0f,
            gUIkits::Color color = gUIkits::Color::Transparent, bool bold = false);
  void center(std::string_view label, float x, float y, float size = 14.0f,
              gUIkits::Color color = gUIkits::Color::Transparent, bool bold = false);
  void rect(float x, float y, float w, float h, gUIkits::Color fill,
            gUIkits::Color border = gUIkits::Color::Transparent, float radius = 5.0f);
  void line(float x1, float y1, float x2, float y2,
            gUIkits::Color color = gUIkits::Color::Transparent, float width = 1.0f);
  void arrow(float x1, float y1, float x2, float y2,
             gUIkits::Color color = gUIkits::Color::Transparent, bool dashed = false);
  void hit_box(std::string id, std::string group, std::string label,
               float x, float y, float w, float h, double value = 0.0);

  DiagramScene finish();

  gUIkits::Color ink() const noexcept { return theme_.ink; }
  gUIkits::Color muted() const noexcept { return theme_.muted; }
  gUIkits::Color rule() const noexcept { return theme_.border; }
  gUIkits::Color accent() const noexcept { return theme_.accent; }
  gUIkits::Color surface() const noexcept { return theme_.surface; }
  gUIkits::Color card() const noexcept { return theme_.background; }
  gUIkits::Color on_accent() const noexcept { return theme_.accent_foreground; }
  gUIkits::Color series(std::size_t index) const noexcept { return theme_.series_color(index); }
  const std::string &font_family() const noexcept { return theme_.font_family; }
  bool is_dark() const noexcept { return theme_.is_dark; }

  gUIkits::RenderCommandList commands;
  const float width;
  const float height;
  std::vector<charts::ui::ChartHitRegion> regions;

private:
  const gUIkits::Box *box_;
  charts::ui::ChartThemeTokens theme_;
};

template <auto Parse, auto Free>
auto parse_mermaid(const Source &sample) {
  auto *parsed = Parse(sample.source.c_str());
  if (!parsed) throw std::runtime_error(std::string("Invalid Mermaid ") + sample.name);
  return std::unique_ptr<std::remove_pointer_t<decltype(parsed)>, decltype(Free)>(parsed, Free);
}

DiagramScene build_diagram_scene(const gUIkits::Box *box, Kind kind, std::string_view source,
                                 const charts::ui::ChartThemeTokens &theme, bool polyline);
DiagramScene build_dot_scene(const gUIkits::Box *box, std::string_view source,
                             const charts::ui::ChartThemeTokens &theme,
                             bool polyline = false,
                             std::string_view strip_id_prefix = {});
DiagramScene build_mermaid_graph_scene(const gUIkits::Box *box, const Source &sample,
                                       const charts::ui::ChartThemeTokens &theme);
DiagramScene build_mermaid_story_scene(const gUIkits::Box *box, const Source &sample,
                                       const charts::ui::ChartThemeTokens &theme);
DiagramScene build_mermaid_chart_scene(const gUIkits::Box *box, const Source &sample,
                                       const charts::ui::ChartThemeTokens &theme);

} // namespace gChart::diagrams
