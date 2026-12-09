#include <flexUI/application_toad.h>
#include <flexUI/daisyui.h>
#include <flexUI/detail/css_render_transform.h>
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/widgets/dropdown_widget.h>
#include <nlohmann/json.hpp>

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

void require(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void pump(flexUI::GCanvasWindowHost &host, double seconds = 0.0) {
  const auto result = host.pump_once(seconds);
  if (!result) {
    throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  }
}

void run_smoke(flexUI::GCanvasWindowHost &host, const nlohmann::json &inventory) {
  auto &app = host.application();
  auto &box = app.box();
  const auto element = [&](const char *id) -> flexUI::Element & {
    auto *found = box.get_by_id(id);
    if (!found) {
      throw std::runtime_error(std::string("Missing gallery element ") + id);
    }
    return *found;
  };
  const auto send = [&](flexUI::Event event) {
    const auto result = app.dispatch_event(event);
    if (!result) {
      throw std::runtime_error(result.error.message);
    }
  };
  const auto key = [&](flexUI::KeyCode code, int modifiers = 0) {
    send(flexUI::Event::key_down(code, modifiers));
    send(flexUI::Event::key_up(code, modifiers));
  };
  const auto tab_to = [&](const char *id) {
    key(flexUI::KeyCode::Tab, static_cast<int>(flexUI::KeyMod::NumLock));
    if (box.focused_element() != &element(id)) {
      throw std::runtime_error(std::string("Tab did not focus ") + id);
    }
  };
  const auto click = [&](float x, float y) {
    send(flexUI::Event::mouse_down(x, y));
    send(flexUI::Event::mouse_up(x, y));
  };

  pump(host);
  auto &gallery = element("gallery");
  auto &picker = dynamic_cast<flexUI::DropdownWidget &>(*element("theme").widget);
  const auto names = inventory.at("themes").get<std::vector<std::string>>();
  const auto components = inventory.at("components").get<std::vector<std::string>>();
  require(names.size() == 35 && components.size() == 68 && picker.options().size() == names.size(),
          "Theme or component inventory is incomplete");
  for (const auto &name : components) {
    auto &sample = element(("component-" + name).c_str());
    require(sample.child_count() >= 2, "Catalog entry has no example content");
  }
  const auto light = gallery.computed_style->background_color;
  tab_to("theme");
  key(flexUI::KeyCode::Enter);
  key(flexUI::KeyCode::Down);
  key(flexUI::KeyCode::Enter);
  pump(host);
  require(picker.selected_value() == "dark" && gallery.computed_style->background_color.r < light.r,
          "Keyboard theme selection did not apply the dark palette");
  for (const auto &name : names) {
    box.bindings().inputs().set_string("theme", name);
    pump(host);
    const auto *theme = gallery.attribute("data-theme");
    require(theme && *theme == name && picker.selected_value() == name &&
            gallery.computed_style->background_color.a > 0.99f,
            "A DaisyUI theme did not resolve to a painted surface");
  }

  auto &inputs = box.bindings().inputs();
  inputs.set_string("category", "all");
  pump(host);
  for (const auto &name : components) {
    auto &sample = element(("component-" + name).c_str());
    if (sample.width() <= 0 || sample.height() <= 0 ||
        sample.absolute_x() + sample.width() > gallery.width() + 1) {
      throw std::runtime_error("Component sample is empty or exceeds the viewport: " + name);
    }
  }
  inputs.set_string("category", "display");
  pump(host);
  box.set_focus(&element("accordion-advanced"));
  key(flexUI::KeyCode::Enter);
  pump(host);
  require(!element("accordion-overview-panel").is_visible() &&
          element("accordion-advanced-panel").is_visible(),
          "Accordion did not enforce a single open section");
  inputs.set_string("category", "actions");
  pump(host);

  auto &modal_button = element("open-modal");
  box.set_focus(&modal_button);
  key(flexUI::KeyCode::Enter, static_cast<int>(flexUI::KeyMod::NumLock));
  pump(host);
  require(element("sample-modal").is_visible() && box.focused_element() == &element("sample-modal"),
          "Modal did not open and acquire focus");
  key(flexUI::KeyCode::Escape);
  pump(host);
  require(!element("sample-modal").is_visible() && box.focused_element() == &modal_button,
          "Escape did not dismiss the modal and restore focus");

  box.set_focus(&element("workspace"));
  key(flexUI::KeyCode::Enter);
  pump(host);
  auto &preferences = element("preferences");
  auto &overview = element("overview");
  require(overview.absolute_x() >= preferences.absolute_x() + preferences.width() - 1,
          "Wide gallery did not place the preview alongside preferences");
  require(overview.absolute_x() + overview.width() <= gallery.width() &&
          element("theme").absolute_x() + element("theme").width() <= gallery.width(),
          "Wide gallery clipped the preview or theme button");
  tab_to("workspace-name");
  key(flexUI::KeyCode::End);
  send(flexUI::Event::text_input(" Lab"));
  tab_to("workspace-view");
  key(flexUI::KeyCode::Down);
  pump(host);
  require(element("preview-name").text() == "Design Studio Lab" &&
          element("preview-view").text() == "Activity", "Preview did not reflect text and select edits");

  tab_to("show-activity");
  key(flexUI::KeyCode::Space);
  tab_to("notifications");
  key(flexUI::KeyCode::Space);
  pump(host);
  require(!element("activity-badge").is_visible() && element("notifications-badge").is_visible(),
          "Checkbox and switch did not update the preview badges");

  tab_to("apply");
  key(flexUI::KeyCode::Enter);
  pump(host);
  require(element("preview-status").has_class(flexUI::Symbol("alert-success")),
          "Confirm did not publish the success alert");

  tab_to("reset");
  key(flexUI::KeyCode::Enter);
  pump(host);
  require(element("preview-name").text() == "Design Studio" && element("preview-view").text() == "Overview" &&
          element("activity-badge").is_visible() && !element("notifications-badge").is_visible() &&
          !element("preview-status").has_class(flexUI::Symbol("alert-success")),
          "Reset did not restore the default preview");

  const auto select = flexUI::detail::css_render_world_bounds(&element("workspace-view"));
  click(select.x + 20, select.y + select.height / 2);
  pump(host, 0.2);
  click(select.x + 20, select.y + select.height * 3.5f);
  pump(host);
  require(element("preview-view").text() == "Files", "The last 42px select option was not clickable");
}

void verify_compact(flexUI::GCanvasWindowHost &host) {
  host.application().box().bindings().inputs().set_string("category", "all");
  pump(host);
  auto &scrollable = *host.application().box().get_by_id("gallery-scroll");
  require(scrollable.can_scroll_y() && !scrollable.can_scroll_x(),
          "Compact component catalog should scroll vertically");
  host.application().box().bindings().inputs().set_bool("workspace", true);
  pump(host);
  auto &box = host.application().box();
  const auto *gallery = box.get_by_id("gallery");
  const auto *preferences = box.get_by_id("preferences");
  const auto *overview = box.get_by_id("overview");
  const auto *scroll = box.get_by_id("gallery-scroll");
  require(gallery && preferences && overview &&
          overview->absolute_y() >= preferences->absolute_y() + preferences->height() - 1 &&
          overview->absolute_x() + overview->width() <= gallery->width(),
          "Compact gallery did not stack its cards within the viewport");
  require(scroll && scroll->can_scroll_y() && !scroll->can_scroll_x(),
          "Compact gallery did not provide vertical-only scrolling");
  auto wheel = flexUI::Event::mouse_wheel(scroll->absolute_x() + 40, scroll->absolute_y() + 40, 0, -3);
  require(static_cast<bool>(host.application().dispatch_event(wheel)) && scroll->scroll_y() > 0,
          "Compact gallery did not respond to wheel scrolling");
}

std::unique_ptr<flexUI::GCanvasWindowHost> open_gallery(const std::filesystem::path &assets,
    const nlohmann::json &inventory, int width, bool visible, daisy_gallery::Catalog &catalog) {
  flexUI::ToadControllerOptions toad;
  toad.execution_mode = flexUI::ToadExecutionMode::Interpreter;
  flexUI::DesktopApplicationBuilder builder;
  builder.widget_registry(daisy_gallery::widget_registry())
      .xml_entry(daisy_gallery::compose_xml(read_asset(assets / "gallery.xml"), read_asset(assets / "components.xml"),
                                           inventory.at("themes").get<std::vector<std::string>>()))
      .stylesheet(flexUI::daisyui_stylesheet(read_asset(assets / "gallery.css")))
      .script(read_asset(assets / "gallery.toad"), flexUI::make_toad_desktop_module_factory(toad), "daisy-gallery")
      .binding_input_string("theme", "light")
      .binding_input_string("category", "actions")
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

  flexUI::GCanvasWindowHostConfig config;
  config.window.title = "FlexUI Component Gallery";
  config.window.width = width;
  config.window.height = 780;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::OpenGL;
  config.frame_mode = flexUI::GCanvasWindowHostFrameMode::Continuous;

  auto built = flexUI::GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    for (const auto &diagnostic : built.error.application_error.css_diagnostics) {
      std::cerr << diagnostic.selector << ' ' << diagnostic.property << ' ' << diagnostic.value
                << ' ' << diagnostic.message << '\n';
    }
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message);
  }
  catalog.connect(built.host->application().box());
  return std::move(built.host);
}

void close_gallery(flexUI::GCanvasWindowHost &host) {
  require(static_cast<bool>(host.request_close()), "Gallery close request failed");
  pump(host);
}

} // namespace

int main(int argc, char **argv) {
  try {
    const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "daisy_gallery_assets";
    const auto inventory = nlohmann::json::parse(read_asset(assets / "catalog.json"));
    daisy_gallery::Catalog catalog;
    auto host = open_gallery(assets, inventory, 1100, !smoke, catalog);
    if (smoke) {
      run_smoke(*host, inventory);
      close_gallery(*host);
      host.reset();
      host = open_gallery(assets, inventory, 390, false, catalog);
      verify_compact(*host);
      close_gallery(*host);
      std::cout << "All 35 DaisyUI themes and 68 component examples are mounted. Gallery interaction tests passed.\n";
    } else {
      const auto ran = host->run({
        [&](auto, double seconds) { catalog.tick(host->application().box(), seconds); },
        {},
      });
      if (!ran) {
        throw std::runtime_error(ran.error.message + " " + ran.error.application_error.message);
      }
    }
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "FlexUI Component Gallery: " << error.what() << '\n';
    return 1;
  }
}
