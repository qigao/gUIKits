#pragma once

#include <gUIkits/application_toad.h>
#include <gUIkits/presets/daisyui.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/json_value.h>

#include "catalog.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace {

std::string read_asset(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    throw std::runtime_error("Cannot open " + path.string());
  }
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::unique_ptr<gUIkits::GCanvasWindowHost> open_gallery(const std::filesystem::path &assets,
    const gUIkits::JsonValue &inventory, int width, bool visible, daisy_gallery::Catalog &catalog) {
  gUIkits::ToadControllerOptions toad;
  toad.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
  gUIkits::DesktopApplicationBuilder builder;
  builder.widget_registry(daisy_gallery::widget_registry())
      .xml_entry(daisy_gallery::compose_xml(read_asset(assets / "gallery.xml"), read_asset(assets / "components.xml"),
                                           inventory.at("themes").get<std::vector<std::string>>()))
      .style_layer(gUIkits::daisyui_style_layer())
      .css_entry(read_asset(assets / "gallery.css"))
      .script(read_asset(assets / "gallery.toad"), gUIkits::make_toad_desktop_module_factory(toad), "daisy-gallery")
      .binding_input_string("theme", "light")
      .binding_input_string("category", "actions")
      .binding_input_bool("category_actions_open", true)
      .binding_input_bool("category_display_open", false)
      .binding_input_bool("category_navigation_open", false)
      .binding_input_bool("category_feedback_open", false)
      .binding_input_bool("category_input_open", false)
      .binding_input_bool("category_layout_open", false)
      .binding_input_bool("category_mockup_open", false)
      .binding_input_bool("workspace", false)
      .binding_input_string("feedback", "Use Save to send an action.")
      .binding_input_string("countdown", "00:10")
      .binding_input_string("rotating_text", "Plan the work")
      .binding_input_string("swap_label", "Sound off")
      .binding_input_string("otp_status", "Enter exactly six digits")
      .binding_input_string("validation_status", "")
      .binding_input_bool("invalid", false)
      .binding_input_bool("fab_open", false)
      .binding_input_bool("collapse_open", false)
      .binding_input_bool("accordion_overview", true)
      .binding_input_bool("accordion_advanced", false)
      .binding_input_string("filter_result", "3 open and 2 closed reviews")
      .binding_input_bool("drawer_open", false)
      .binding_input_bool("mega_open", false)
      .binding_input_bool("toast_open", false)
      .binding_input_string("workspace_name", "Design Studio")
      .binding_input_string("workspace_view", "Overview")
      .binding_input_bool("show_activity", true)
      .binding_input_bool("notifications", false)
      .binding_input_bool("confirmed", false)
      .binding_input_string("status", "Preview ready. Preferences are local to this session.");

  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits Component Gallery";
  config.window.width = width;
  config.window.height = 780;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Continuous;

  auto built = gUIkits::GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message);
  }
  auto &box = built.host->application().box();
  const auto font = assets / "studio-code-sc.otf";
  if (!box.register_font("monospace", font.string())) {
    throw std::runtime_error("Cannot register monospace font " + font.string());
  }
  catalog.connect(box);
  return std::move(built.host);
}

} // namespace
