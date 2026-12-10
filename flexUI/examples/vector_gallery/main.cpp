#include "specimens.h"

#include <flexUI/gcanvas_window_host.h>
#include <flexUI/render_command.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace {

constexpr std::array views{"shapes", "paths", "rough"};
constexpr std::array styles{"sketch", "rough", "very-rough", "crosshatch"};
constexpr std::array motions{"patrol", "menu", "particles", "camera"};

std::string read_asset(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("Cannot open " + path.string());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

flexUI::Element &element(flexUI::Box &box, const std::string &id) {
  if (auto *found = box.get_by_id(id)) return *found;
  throw std::runtime_error("Missing gallery element " + id);
}

void set_pressed(flexUI::Element &button, bool pressed) {
  button.set_attribute("aria-pressed", pressed ? "true" : "false");
}

class Gallery {
public:
  explicit Gallery(flexUI::Box &box) : box_(box) {
    for (const auto *view : views) {
      element(box_, std::string("show-") + view).on_click([this, view] { show(view); });
    }
    for (std::size_t i = 0; i < styles.size(); ++i) {
      element(box_, std::string("style-") + styles[i]).on_click([this, i] { set_style(i); });
    }
    for (std::size_t i = 0; i < motions.size(); ++i) {
      stages_[i] = &element(box_, std::string(motions[i]) + "-stage");
      element(box_, std::string("play-") + motions[i]).on_click([this, i] { play(i); });
    }
    element(box_, "reset-motion").on_click([this] { reset_motion(); });
    set_style(0);
  }

  void show(std::string_view view) {
    if (view != "paths") reset_motion();
    element(box_, "gallery").set_attribute("data-view", std::string(view));
    element(box_, "gallery-scroll").set_scroll_offset(0, 0);
    for (const auto *name : views) {
      set_pressed(element(box_, std::string("show-") + name), view == name);
    }
  }

  void after_frame() {
    // Let the current frame remove the previous CSS animation before replaying.
    for (std::size_t i = 0; i < stages_.size(); ++i) {
      if (!replay_[i]) continue;
      stages_[i]->add_class("running");
      replay_[i] = false;
    }
  }

private:
  void set_style(std::size_t index) {
    vector_gallery::set_rough_style(box_, static_cast<vector_gallery::RoughStyle>(index));
    for (std::size_t i = 0; i < styles.size(); ++i) {
      set_pressed(element(box_, std::string("style-") + styles[i]), i == index);
    }
  }

  void play(std::size_t index) {
    auto &stage = *stages_[index];
    const bool running = stage.has_class("running");
    if (index == 0) {
      if (running) stage.remove_class("running");
      else stage.add_class("running");
      set_pressed(element(box_, "play-patrol"), !running);
    } else if (running) {
      stage.remove_class("running");
      replay_[index] = true;
    } else {
      stage.add_class("running");
      replay_[index] = false;
    }
  }

  void reset_motion() {
    replay_.fill(false);
    for (auto *stage : stages_) stage->remove_class("running");
    set_pressed(element(box_, "play-patrol"), false);
  }

  flexUI::Box &box_;
  std::array<flexUI::Element *, motions.size()> stages_{};
  std::array<bool, motions.size()> replay_{};
};

void check_host(const flexUI::GCanvasWindowHostResult &result) {
  if (!result) {
    throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  }
}

std::string sample_svg(flexUI::Element &sample) {
  stun::graphics::RendererCapabilities capabilities;
  capabilities.svg_images = true;
  flexUI::RenderCommandList commands(capabilities);
  sample.widget->emit_render_commands(sample, commands);
  require(commands.commands().size() == 1, "Vector specimen did not issue one SVG draw");
  const auto &svg = std::get<flexUI::DrawSvgDataCommand>(commands.commands().front());
  require(svg.width > 0 && svg.height > 0 && svg.data.find("<path") != std::string::npos,
          "Vector specimen has empty geometry or layout");
  return svg.data;
}

void run_smoke(flexUI::GCanvasWindowHost &host, Gallery &gallery) {
  auto &app = host.application();
  auto &box = app.box();
  const auto frame = [&](double delta = 0.0) {
    check_host(host.pump_once(delta));
    gallery.after_frame();
  };
  const auto click = [&](const char *id) {
    box.set_focus(&element(box, id));
    auto down = flexUI::Event::key_down(flexUI::KeyCode::Enter);
    auto up = flexUI::Event::key_up(flexUI::KeyCode::Enter);
    require(static_cast<bool>(app.dispatch_event(down)) && static_cast<bool>(app.dispatch_event(up)),
            "Gallery keyboard activation failed");
    frame();
  };
  const auto active = [&](const char *id) {
    return box.animations().has_active(reinterpret_cast<std::uintptr_t>(&element(box, id)),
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
    if (!active(marker)) throw std::runtime_error(std::string("CSS motion did not start for ") + marker);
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

std::unique_ptr<flexUI::GCanvasWindowHost> open_gallery(const std::filesystem::path &assets,
                                                       int width, bool visible) {
  auto registry = flexUI::WidgetRegistry::builtins();
  if (const auto error = vector_gallery::register_specimens(registry)) {
    throw std::runtime_error(error.message);
  }
  flexUI::DesktopApplicationBuilder builder;
  builder.widget_registry(std::move(registry))
      .xml_entry(read_asset(assets / "gallery.html"))
      .stylesheet(read_asset(assets / "gallery.css"));

  flexUI::GCanvasWindowHostConfig config;
  config.window.title = "FlexUI Vector Gallery";
  config.window.width = width;
  config.window.height = 740;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::OpenGL;
  config.frame_mode = flexUI::GCanvasWindowHostFrameMode::Continuous;
  auto built = flexUI::GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    for (const auto &diagnostic : built.error.application_error.css_diagnostics) {
      std::cerr << diagnostic.selector << ' ' << diagnostic.property << ' '
                << diagnostic.value << ' ' << diagnostic.message << '\n';
    }
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message);
  }
  return std::move(built.host);
}

} // namespace

int main(int argc, char **argv) {
  try {
    const std::string_view mode = argc > 1 ? argv[1] : "shapes";
    const bool smoke = mode == "--smoke";
    if (!smoke && mode != "shapes" && mode != "paths" && mode != "rough") {
      std::cerr << "Usage: flexui_vector_gallery [shapes|paths|rough]\n";
      return 2;
    }
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "vector_gallery_assets";
    auto host = open_gallery(assets, 1060, !smoke);
    Gallery gallery(host->application().box());
    if (!smoke) {
      gallery.show(mode);
      check_host(host->run({{}, [&] { gallery.after_frame(); }}));
      return 0;
    }

    run_smoke(*host, gallery);
    check_host(host->request_close());
    check_host(host->pump_once(0));
    host.reset();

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
    std::cout << "Vector specimens, rough styles, CSS motion playback, and compact layout passed.\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "FlexUI Vector Gallery: " << error.what() << '\n';
    return 1;
  }
}
