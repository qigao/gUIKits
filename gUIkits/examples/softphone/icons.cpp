#include <gUIkits/core/element.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/core/widget_registry.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace relay {
namespace {

struct Glyph {
  std::string_view name;
  std::string_view geometry;
};

constexpr Glyph glyphs[] = {
    {"relay", R"(<path d="M3 13h3l2.4-5.7L12 17l3.2-8 2 4H21"/>)"},
    {"settings", R"(<path d="M9 3h6l.8 2.5 2.4 1 2.4-1 2 3.5-1.8 1.9v2.2l1.8 1.9-2 3.5-2.4-1-2.4 1L15 21H9l-.8-2.5-2.4-1-2.4 1-2-3.5 1.8-1.9v-2.2L1.4 9l2-3.5 2.4 1 2.4-1L9 3Z"/><circle cx="12" cy="12" r="3"/>)"},
    {"keypad", R"(<circle cx="6" cy="5" r="1"/><circle cx="12" cy="5" r="1"/><circle cx="18" cy="5" r="1"/><circle cx="6" cy="11" r="1"/><circle cx="12" cy="11" r="1"/><circle cx="18" cy="11" r="1"/><circle cx="6" cy="17" r="1"/><circle cx="12" cy="17" r="1"/><circle cx="18" cy="17" r="1"/><circle cx="12" cy="22" r=".8"/>)"},
    {"recents", R"(<path d="M3 10a9 9 0 1 1 1.4 7.1M3 4v6h6m3-3v5l4 2"/>)"},
    {"contacts", R"(<rect x="4" y="3" width="16" height="18" rx="3"/><circle cx="12" cy="9" r="2.2"/><path d="M8.5 16.5c.4-1.6 1.6-2.5 3.5-2.5s3.1.9 3.5 2.5M2.5 8h2m-2 7h2"/>)"},
    {"call", R"(<path d="M7 3 4.5 4c-1.2.5-1.6 1.6-1.4 2.9C4.3 14 10 19.7 17.1 20.9c1.3.2 2.5-.2 2.9-1.4L21 17l-4.8-2.8-1.8 2.1c-3.1-1.2-5.5-3.6-6.7-6.7L9.8 8 7 3Z"/>)"},
    {"incoming", R"(<path d="M7 3 4.5 4c-1.2.5-1.6 1.6-1.4 2.9C4.3 14 10 19.7 17.1 20.9c1.3.2 2.5-.2 2.9-1.4L21 17l-4.8-2.8-1.8 2.1c-3.1-1.2-5.5-3.6-6.7-6.7L9.8 8 7 3ZM20 3l-6 6m0-4v4h4"/>)"},
    {"end", R"(<path d="M2.5 14c0-4.4 4.3-6.5 9.5-6.5s9.5 2.1 9.5 6.5v2.5l-5-.8v-3c-2.7-1.2-6.3-1.2-9 0v3l-5 .8V14Z"/>)"},
    {"backspace", R"(<path d="m2 12 6-6h13v12H8l-6-6Zm9-2.5 5 5m0-5-5 5"/>)"},
    {"line", R"(<rect x="5" y="2.5" width="14" height="19" rx="3"/><path d="M8 6h8m-6 12h4"/>)"},
    {"moon", R"(<path d="M19.8 15.7A8.6 8.6 0 0 1 8.3 4.2 8.5 8.5 0 1 0 19.8 15.7Z"/>)"},
    {"wave", R"(<path d="M3 12h3l2-5 3.4 10 3.1-11 2.5 6H21"/>)"},
    {"mic-off", R"(<path d="M9.2 6.5V6a2.8 2.8 0 0 1 5.6 0v3.7m-5.6 1.4v.9a2.8 2.8 0 0 0 4.5 2.2M5.7 11v1a6.3 6.3 0 0 0 10.7 4.4m1.9-5.4v1c0 .7-.1 1.3-.3 1.9M12 18.3V22m-3 0h6M3 3l18 18"/>)"},
    {"speaker", R"(<path d="M3 9h4l5-4v14l-5-4H3V9Zm13 0a4 4 0 0 1 0 6m2.8-9a8 8 0 0 1 0 12"/>)"},
    {"pause", R"(<rect x="6" y="5" width="3.5" height="14" rx="1"/><rect x="14.5" y="5" width="3.5" height="14" rx="1"/>)"},
    {"chat", R"(<path d="M21 11.5a8 8 0 0 1-8 8H4l1.5-4A8 8 0 1 1 21 11.5Z"/><path d="M8 11h8m-8 4h5"/>)"},
    {"plus", R"(<path d="M5 12h14m-7-7v14"/>)"},
    {"chevron", R"(<path d="m9 5 7 7-7 7"/>)"},
    {"trash", R"(<path d="M4 6h16m-11 0V3h6v3M6 6l1 14h10l1-14M10 9v7m4-7v7"/>)"},
    {"server", R"(<rect x="3" y="3.5" width="18" height="7" rx="2"/><rect x="3" y="13.5" width="18" height="7" rx="2"/><path d="M7 7h.2m-.2 10h.2M12 7h5m-5 10h5"/>)"},
    {"video", R"(<rect x="3" y="6.5" width="12" height="11" rx="2"/><path d="m15 10 6-3v10l-6-3"/>)"},
    {"video-off", R"(<path d="M4 6.8a2 2 0 0 1 1-.3h8a2 2 0 0 1 2 2v2l6-3v9l-3-1.5M3 9v6.5a2 2 0 0 0 2 2h8a2 2 0 0 0 1-.3M3 3l18 18"/>)"},
};

constexpr auto line_art = R"(<svg xmlns="http://www.w3.org/2000/svg" width="162" height="102" viewBox="0 0 162 102">
  <path d="M74 78c30 0 34-54 70-54h22M61 93c43 0 49-54 83-54h22M55 109c57 0 65-54 89-54h22M89 52c19-5 24-42 55-42h22"
        fill="none" stroke="#bbabff" stroke-opacity=".38" stroke-width="1.1"/>
  <circle cx="74" cy="78" r="3" fill="#b9a8ff"/><circle cx="89" cy="52" r="2.7" fill="#b9a8ff"/>
</svg>)";

std::string svg(std::string_view geometry, const gUIkits::Color &color) {
  const auto channel = [](float value) {
    return static_cast<unsigned>(std::clamp(value, 0.0F, 1.0F) * 255.0F + 0.5F);
  };
  char stroke[8];
  std::snprintf(stroke, sizeof(stroke), "#%02x%02x%02x",
                channel(color.r), channel(color.g), channel(color.b));
  std::string data = R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"><g fill="none" stroke=")";
  data += stroke;
  data += R"(" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">)";
  data += geometry;
  data += "</g></svg>";
  return data;
}

void paint_icon(const gUIkits::Element &element, gUIkits::RenderCommandList &commands) {
  // Rasterize the SVG at twice its logical size for high-DPI desktop previews.
  const auto draw = [&](std::string source) {
    commands.save();
    commands.scale(0.5F, 0.5F);
    commands.draw_svg_data(std::move(source), 0, 0, element.width() * 2, element.height() * 2);
    commands.restore();
  };
  if (element.text() == "rings") {
    draw(line_art);
    return;
  }
  for (const auto &glyph : glyphs) {
    if (element.text() != glyph.name) continue;
    draw(svg(glyph.geometry, element.computed_style().text_color));
    return;
  }
}

} // namespace

gUIkits::WidgetRegistryError register_icons(gUIkits::WidgetRegistry &registry) {
  return registry.register_widget("phone-icon", [](const gUIkits::UiNodeDefinition &) {
    gUIkits::NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = paint_icon;
    return std::make_unique<gUIkits::NativeCanvasWidget>(std::move(callbacks));
  }, gUIkits::UiContentModel::Text);
}

} // namespace relay
