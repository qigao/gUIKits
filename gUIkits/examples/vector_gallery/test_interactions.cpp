#include <gUIkits/detail/motion_access.h>
#include "application.hpp"

#include <graphics/geometry.h>
#include <clocale>

namespace {

void require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

void verify_svg_coordinates() {
  const std::string previous_locale = std::setlocale(LC_NUMERIC, nullptr);
  if (!std::setlocale(LC_NUMERIC, "de-DE")) {
    std::setlocale(LC_NUMERIC, "de_DE.UTF-8");
  }
  const auto path = gUIkits::graphics::geometry_to_path(gUIkits::graphics::LineData{1.25f, 2.5f});
  std::setlocale(LC_NUMERIC, previous_locale.c_str());
  require(path == "M 0 0 L 1.25 2.5", "SVG coordinates depend on the numeric locale");
}

std::string sample_svg(gUIkits::Element &sample) {
  gUIkits::graphics::RendererCapabilities capabilities;
  capabilities.svg_images = true;
  gUIkits::RenderCommandList commands(capabilities);
  sample.widget->emit_render_commands(sample, commands);
  require(commands.commands().size() == 1, "Vector specimen did not issue one SVG draw");
  const auto &svg = std::get<gUIkits::DrawSvgDataCommand>(commands.commands().front());
  require(svg.width > 0 && svg.height > 0 && svg.data.find("<path") != std::string::npos,
          "Vector specimen has empty geometry or layout");
  return svg.data;
}

void verify_gallery(gUIkits::GCanvasWindowHost &host, Gallery &gallery) {
  auto &app = host.application();
  auto &box = app.box();
  const auto frame = [&](double delta = 0.0) {
    check_host(host.pump_once(delta));
    gallery.after_frame();
  };
  const auto click = [&](const char *id) {
    box.set_focus(&element(box, id));
    auto down = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
    auto up = gUIkits::Event::key_up(gUIkits::KeyCode::Enter);
    require(static_cast<bool>(app.dispatch_event(down)) && static_cast<bool>(app.dispatch_event(up)),
            "Gallery keyboard activation failed");
    frame();
  };
  const auto active = [&](const char *id) {
    return gUIkits::detail::MotionAccess::animations(box).has_active(reinterpret_cast<std::uintptr_t>(&element(box, id)),
                                       box.time());
  };

  frame();
  const auto shape_samples = box.query_selector_all("#shapes vector-sample");
  require(shape_samples.size() == 28, "Shapes gallery is incomplete");
  for (auto *sample : shape_samples) sample_svg(*sample);

  click("show-rough");
  const auto rough_samples = box.query_selector_all("#rough vector-sample");
  require(element(box, "rough").is_visible() && !element(box, "shapes").is_visible() &&
              rough_samples.size() == 9,
          "Rough styles panel did not open with all nine samples");
  auto &rectangle = element(box, "sketch-rectangle");
  const auto sketch = sample_svg(rectangle);
  auto previous = sketch;
  for (const char *style : {"style-rough", "style-very-rough", "style-crosshatch", "style-sketch"}) {
    click(style);
    const auto next = sample_svg(rectangle);
    require(next != previous, "Rough style did not change the SVG");
    previous = next;
  }
  require(previous == sketch, "Rough geometry was not reproducible");

  click("show-paths");
  require(element(box, "paths").is_visible(), "Path showcase did not open");
  click("play-patrol");
  click("play-menu");
  click("play-particles");
  click("play-camera");
  frame(0.2);
  for (const char *marker : {"patrol-marker", "demo-menu", "first-particle", "camera-marker"}) {
    if (!active(marker)) throw std::runtime_error(std::string("Native motion did not start for ") + marker);
  }
  for (int i = 0; i < 5; ++i) frame(0.2);
  require(!active("demo-menu") && active("patrol-marker"),
          "One-shot and looping motion did not complete independently");
  click("play-menu");
  frame(0.1);
  require(active("demo-menu"), "Menu animation did not restart");
  click("reset-motion");
  for (const char *marker : {"patrol-marker", "demo-menu", "first-particle", "camera-marker"}) {
    require(!active(marker), "Reset left a motion animation active");
  }
}

} // namespace

int main(int, char **argv) {
  try {
    verify_svg_coordinates();
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "vector_gallery_assets";
    {
      auto host = open_gallery(assets, 1060, false);
      Gallery gallery(host->application().box());
      verify_gallery(*host, gallery);
      check_host(host->request_close());
      check_host(host->pump_once(0));
    }

    auto compact = open_gallery(assets, 320, false);
    auto &box = compact->application().box();
    Gallery compact_gallery(box);
    compact_gallery.show("paths");
    check_host(compact->pump_once(0));
    const auto &patrol = element(box, "patrol-stage");
    const auto &menu = element(box, "menu-stage");
    require(menu.absolute_y() > patrol.absolute_y() && patrol.width() >= 252 &&
                patrol.absolute_x() + patrol.width() <= element(box, "gallery").width() &&
                element(box, "gallery-scroll").can_scroll_y(),
            "Motion stages did not fit the narrow scrolling layout");
    check_host(compact->request_close());
    check_host(compact->pump_once(0));
    std::cout << "Vector specimens, rough styles, Native motion playback, and compact layout passed.\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Vector Gallery: " << error.what() << '\n';
    return 1;
  }
}
