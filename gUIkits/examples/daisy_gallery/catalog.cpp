#include <gUIkits/components/registry.h>
#include "catalog.h"

#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/modal_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/tabs_widget.h>

#include <nfd.h>
#include <pugixml.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <stdexcept>

namespace daisy_gallery {
namespace {

gUIkits::Element &required_element(gUIkits::Box &box, const char *id) {
  if (auto *element = box.get_by_id(id)) {
    return *element;
  }
  throw std::runtime_error(std::string("Missing gallery element ") + id);
}

class RadialProgress final : public gUIkits::Widget {
public:
  explicit RadialProgress(float value) : value_(std::clamp(value, 0.0f, 100.0f)) {}

  const char *type_name() const override { return "DaisyRadialProgress"; }
  bool needs_frame_update(const gUIkits::Element &) const override { return false; }

  void emit_render_commands(const gUIkits::Element &element, gUIkits::RenderCommandList &commands) override {
    const auto* style = &element.computed_style();
    constexpr float stroke = 5.0f;
    constexpr float pi = 3.14159265f;
    const float x = element.width() * 0.5f;
    const float y = element.height() * 0.5f;
    const float radius = std::min(x, y) - stroke;
    if (radius <= 0) {
      return;
    }
    using gUIkits::Paint;
    const auto track = Paint::solid(style->get_variable_color("--radial-track", {0.42f, 0.44f, 0.49f, 1}));
    const auto fill = Paint::solid(style->get_variable_color("--radial-fill", style->text_color));
    commands.draw_circle(x, y, radius, Paint::none(), track, stroke);
    if (value_ > 0 && commands.capabilities().path_drawing) {
      const auto end = -0.5f * pi + 2.0f * pi * value_ / 100.0f;
      std::ostringstream arc;
      arc << "M " << x << ' ' << y - radius;
      if (value_ == 100) {
        commands.draw_circle(x, y, radius, Paint::none(), fill, stroke);
      } else {
        arc << " A " << radius << ' ' << radius << " 0 " << (value_ > 50) << " 1 "
            << x + radius * std::cos(end) << ' ' << y + radius * std::sin(end);
        commands.stroke_path(arc.str(), fill, stroke);
      }
    }
    auto text_style = *style;
    text_style.text_align = gUIkits::TextAlign::Center;
    text_style.has_text_align = true;
    const auto label = std::to_string(static_cast<int>(std::lround(value_))) + "%";
    gUIkits::emit_text_block(commands, gUIkits::layout_text_block(&text_style, label, 0, 0,
        element.width(), element.height(), style->text_color, gUIkits::TextVerticalAlign::Middle));
  }

private:
  void sync_host_semantics() override {
    set_host_attribute("role", "progressbar");
    set_host_attribute("aria-valuemin", "0");
    set_host_attribute("aria-valuemax", "100");
    set_host_attribute("aria-valuenow", std::to_string(static_cast<int>(std::lround(value_))));
  }

  float value_;
};

void choose_file(gUIkits::Element &selection) {
  if (NFD_Init() != NFD_OKAY) {
    selection.set_text("Cannot open file chooser.");
    return;
  }
  struct DialogSession { ~DialogSession() { NFD_Quit(); } } session;
  nfdu8char_t *path = nullptr;
  const auto result = NFD_OpenDialogU8(&path, nullptr, 0, nullptr);
  if (result == NFD_OKAY) {
    const std::unique_ptr<nfdu8char_t, decltype(&NFD_FreePathU8)> file(path, NFD_FreePathU8);
    selection.set_text(std::filesystem::u8path(file.get()).filename().u8string());
  } else if (result == NFD_ERROR) {
    selection.set_text("Cannot choose a file.");
  }
}

} // namespace

std::string compose_xml(const std::string &shell, const std::string &components,
                        const std::vector<std::string> &themes) {
  pugi::xml_document ui;
  pugi::xml_document library;
  if (!ui.load_string(shell.c_str()) || !library.load_string(components.c_str())) {
    throw std::runtime_error("Invalid gallery XML");
  }
  const auto root = ui.document_element();
  auto picker = root.find_node([](pugi::xml_node node) { return std::string_view(node.attribute("id").value()) == "theme"; });
  auto host = root.find_node([](pugi::xml_node node) { return std::string_view(node.attribute("id").value()) == "catalog-host"; });
  if (!picker || !host) {
    throw std::runtime_error("Gallery XML is missing its theme picker or component catalog host");
  }
  for (const auto &name : themes) {
    auto option = picker.append_child("option");
    option.append_attribute("value") = name.c_str();
    option.text().set(name.c_str());
  }
  host.append_copy(library.document_element());
  std::ostringstream serialized;
  ui.save(serialized);
  return serialized.str();
}

gUIkits::WidgetRegistry widget_registry() {
  auto registry = gUIkits::components::standard_registry();
  gUIkits::UiNodeDescriptor schema{gUIkits::UiNodeKind::Widget, gUIkits::UiContentModel::Empty};
  schema.properties = {{"value", gUIkits::UiPropertyKind::Number, false}};
  if (const auto error = registry.register_widget("radial-progress", [](const gUIkits::UiNodeDefinition &node) {
        const auto value = node.properties.find("value");
        return std::make_unique<RadialProgress>(value == node.properties.end() ? 0.0f : std::get<float>(value->second));
      }, std::move(schema))) {
    throw std::runtime_error(error.message);
  }
  return registry;
}

void Catalog::connect(gUIkits::Box &box) {
  auto &inputs = box.bindings().inputs();
  auto &targets = box.bindings().targets();
  box.bindings().targets().bind_attribute(required_element(box, "gallery"), "data-theme", "theme");
  targets.bind_attribute(required_element(box, "component-catalog"), "data-category", "category");
  static constexpr std::array<const char *, 7> categories = {
      "actions", "display", "navigation", "feedback", "input", "layout", "mockup"};
  for (const auto *category : categories) {
    const auto input = std::string("category_") + category + "_open";
    auto &trigger = required_element(box, (std::string("category-nav-") + category).c_str());
    targets.bind_attribute(trigger, "aria-expanded", input, "true", "false");
    targets.bind_attribute(trigger, "aria-current", input, "page", "false");
  }
  targets.bind_attribute(required_element(box, "accordion-overview"), "aria-expanded",
                         "accordion_overview", "true", "false");
  targets.bind_attribute(required_element(box, "accordion-advanced"), "aria-expanded",
                         "accordion_advanced", "true", "false");
  auto &modal_host = required_element(box, "sample-modal");
  auto &trigger = required_element(box, "open-modal");
  auto &modal = dynamic_cast<gUIkits::ModalWidget &>(*modal_host.widget);
  trigger.on_click([&] {
    modal.open();
    box.set_focus(&modal_host);
  });
  modal.set_close_callback([&] {
    box.set_focus(&trigger);
  });

  auto &file = required_element(box, "file-selection");
  required_element(box, "browse-file").on_click([&] { choose_file(file); });
  required_element(box, "start-countdown").on_click([&, this] {
    countdown_ = 10.0;
    inputs.set_string("countdown", "00:10");
  });

  auto &table = dynamic_cast<gUIkits::TableWidget &>(*required_element(box, "sample-table").widget);
  table.add_row({"Workspace", "Ready"});
  table.add_row({"Release", "In review"});

  auto &tabs = dynamic_cast<gUIkits::TabsWidget &>(*required_element(box, "sample-tabs").widget);
  tabs.set_tab_page("sample-tabs-details", &required_element(box, "sample-tabs-details-panel"));
  tabs.set_tab_page("sample-tabs-activity", &required_element(box, "sample-tabs-activity-panel"));

  auto &comparison = required_element(box, "sample-diff-view");
  auto &divider = dynamic_cast<gUIkits::SliderWidget &>(*required_element(box, "sample-diff").widget);
  divider.set_change_callback([&](float value) {
    comparison.set_custom_property("--diff-split", std::to_string(static_cast<int>(value)) + "%");
  });

  auto &otp = dynamic_cast<gUIkits::InputWidget &>(*required_element(box, "sample-otp").widget);
  otp.set_change_callback([&](const std::string &value) {
    const auto digits = std::all_of(value.begin(), value.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
    inputs.set_string("otp_status", digits && value.size() == 6 ? "Code ready" : "Enter exactly six digits");
  });
  auto &validator = dynamic_cast<gUIkits::InputWidget &>(*required_element(box, "sample-validator").widget);
  validator.set_change_callback([&](const std::string &value) {
    const auto length = std::count_if(value.begin(), value.end(), [](unsigned char ch) { return (ch & 0xc0) != 0x80; });
    inputs.set_bool("invalid", length < 3);
    inputs.set_string("validation_status", length < 3 ? "Use at least three characters." : "Identifier accepted.");
  });
  auto &filter_all = dynamic_cast<gUIkits::RadioWidget &>(*required_element(box, "filter-all").widget);
  auto &filter_open = dynamic_cast<gUIkits::RadioWidget &>(*required_element(box, "filter-open").widget);
  filter_all.set_change_callback([&](const auto &, const auto &) {
    inputs.set_string("filter_result", "3 open and 2 closed reviews");
  });
  filter_open.set_change_callback([&](const auto &, const auto &) {
    inputs.set_string("filter_result", "3 open reviews");
  });
}

void Catalog::tick(gUIkits::Box &box, double seconds) {
  auto &inputs = box.bindings().inputs();
  if (countdown_ > 0) {
    const auto previous = std::ceil(countdown_);
    countdown_ = std::max(0.0, countdown_ - seconds);
    const auto remaining = static_cast<int>(std::ceil(countdown_));
    if (remaining != previous) {
      inputs.set_string("countdown", (remaining < 10 ? "00:0" : "00:") + std::to_string(remaining));
    }
  }

  static constexpr std::array<const char *, 3> messages = {"Plan the work", "Build together", "Review the result"};
  const auto &rotating_text = required_element(box, "sample-rotating-text");
  if (rotating_text.has_state("hover") || rotating_text.has_state("focus")) {
    return;
  }
  rotate_elapsed_ += seconds;
  if (rotate_elapsed_ >= 3.0) {
    rotate_elapsed_ -= 3.0;
    rotate_index_ = (rotate_index_ + 1) % messages.size();
    inputs.set_string("rotating_text", messages[rotate_index_]);
  }
}

} // namespace daisy_gallery
