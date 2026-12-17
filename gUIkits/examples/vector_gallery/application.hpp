#pragma once

#include "specimens.h"

#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/render_command.h>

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

gUIkits::Element &element(gUIkits::Box &box, const std::string &id) {
  if (auto *found = box.get_by_id(id)) return *found;
  throw std::runtime_error("Missing gallery element " + id);
}

void set_pressed(gUIkits::Element &button, bool pressed) {
  button.set_attribute("aria-pressed", pressed ? "true" : "false");
}

class Gallery {
public:
  explicit Gallery(gUIkits::Box &box) : box_(box) {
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
    // Let the current frame remove the previous native animation before replaying.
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

  gUIkits::Box &box_;
  std::array<gUIkits::Element *, motions.size()> stages_{};
  std::array<bool, motions.size()> replay_{};
};

void check_host(const gUIkits::GCanvasWindowHostResult &result) {
  if (!result) {
    throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  }
}

std::unique_ptr<gUIkits::GCanvasWindowHost> open_gallery(const std::filesystem::path &assets,
                                                       int width, bool visible) {
  auto registry = gUIkits::WidgetRegistry::builtins();
  if (const auto error = vector_gallery::register_specimens(registry)) {
    throw std::runtime_error(error.message);
  }
  gUIkits::DesktopApplicationBuilder builder;
  builder.widget_registry(std::move(registry))
      .xml_entry(read_asset(assets / "gallery.html"))
      .native_styles(read_asset(assets / "gallery.styles.json"));

  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits Vector Gallery";
  config.window.width = width;
  config.window.height = 740;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Continuous;
  auto built = gUIkits::GCanvasWindowHost::create(config, std::move(builder));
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
