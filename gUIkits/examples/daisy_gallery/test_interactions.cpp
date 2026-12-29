#include "application.hpp"

#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/modal_widget.h>

#include <cmath>

namespace {

void require(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void pump(gUIkits::GCanvasWindowHost &host, double seconds = 0.0) {
  const auto result = host.pump_once(seconds);
  if (!result) {
    throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  }
}

void verify_tabs(gUIkits::GCanvasWindowHost &host) {
  auto &app = host.application();
  auto &box = app.box();
  box.bindings().inputs().set_bool("workspace", false);
  box.bindings().inputs().set_string("category", "navigation");
  pump(host);

  auto *tabs = box.get_by_id("sample-tabs");
  auto *details = box.get_by_id("sample-tabs-details-panel");
  auto *activity = box.get_by_id("sample-tabs-activity-panel");
  require(tabs && details && activity, "Missing tab strip or panels");
  box.set_focus(tabs);
  pump(host);
  const auto verify_panel = [&](const gUIkits::Element &shown, const gUIkits::Element &hidden) {
    require(shown.is_visible() && shown.has_layout() && !hidden.is_visible(),
            "Tabs must show only the selected panel");
    const auto strip = gUIkits::detail::css_render_world_bounds(tabs);
    const auto panel = gUIkits::detail::css_render_world_bounds(&shown);
    require(panel.height > 0 && panel.y > strip.y + strip.height && panel.x >= strip.x - 1 &&
            panel.x + panel.width <= strip.x + strip.width + 1,
            "The selected panel must fit below the tab strip");
  };
  verify_panel(*details, *activity);

  const auto send = [&](gUIkits::Event event) {
    require(static_cast<bool>(app.dispatch_event(event)), "Tabs event failed");
  };
  const auto strip = gUIkits::detail::css_render_world_bounds(tabs);
  send(gUIkits::Event::mouse_down(strip.x + 125, strip.y + strip.height / 2));
  send(gUIkits::Event::mouse_up(strip.x + 125, strip.y + strip.height / 2));
  pump(host);
  verify_panel(*activity, *details);

  send(gUIkits::Event::key_down(gUIkits::KeyCode::Left));
  send(gUIkits::Event::key_up(gUIkits::KeyCode::Left));
  pump(host);
  verify_panel(*details, *activity);
}

void verify_mockups(gUIkits::GCanvasWindowHost &host, bool compact) {
  auto &box = host.application().box();
  box.bindings().inputs().set_string("category", "mockup");
  pump(host);

  const auto sample = [&](const char *id) -> gUIkits::Element & {
    auto *card = box.get_by_id(id);
    require(card && card->is_visible() && card->child_count() == 2, "Missing mockup sample");
    return *card;
  };
  auto &browser = sample("component-mockup-browser");
  auto &code = sample("component-mockup-code");
  auto &phone = sample("component-mockup-phone");
  auto &window = sample("component-mockup-window");
  const auto bounds = [](const gUIkits::Element &element) {
    return gUIkits::detail::css_render_world_bounds(&element);
  };
  const auto browser_card = bounds(browser);
  const auto code_card = bounds(code);
  const auto phone_card = bounds(phone);
  const auto window_card = bounds(window);
  if (compact) {
    require(code_card.y >= browser_card.y + browser_card.height &&
            phone_card.y >= code_card.y + code_card.height &&
            window_card.y >= phone_card.y + phone_card.height,
            "Compact mockups must stack without overlapping");
  } else {
    require(code_card.x >= browser_card.x + browser_card.width &&
            window_card.x >= phone_card.x + phone_card.width &&
            code_card.y == browser_card.y && window_card.y == phone_card.y,
            "Desktop mockups must form two aligned rows");
  }

  for (const auto *card : {&browser, &window}) {
    const auto &frame = *card->child_at(1);
    const auto toolbar = bounds(*frame.child_at(0));
    const auto content = bounds(*frame.child_at(1));
    require(toolbar.width >= frame.width() - 3 && content.y >= toolbar.y + toolbar.height,
            "Mockup toolbar must span the frame above its content");
  }

  const auto &terminal = *code.child_at(1);
  const auto &font = terminal.child_at(1)->child_at(1)->computed_style();
  gUIkits::graphics::TextMetrics narrow, wide;
  require(box.measure_text("iiii", font.font_family, font.font_size, false, narrow) &&
          box.measure_text("WWWW", font.font_family, font.font_size, false, wide) &&
          std::abs(narrow.width - wide.width) < 0.1f,
          "Terminal command must use a monospace font");
  const auto &device = *phone.child_at(1);
  const auto device_box = bounds(device);
  const auto display = bounds(*device.child_at(1));
  require(std::abs(device_box.x + device_box.width / 2 - phone_card.x - phone_card.width / 2) <= 1 &&
          display.width > 0 && display.height > 0 && display.y + display.height < device_box.y + device_box.height,
          "Phone display must fit inside a centered handset");
}

void verify_gallery(gUIkits::GCanvasWindowHost &host, const gUIkits::JsonValue &inventory) {
  auto &app = host.application();
  auto &box = app.box();
  const auto element = [&](const char *id) -> gUIkits::Element & {
    auto *found = box.get_by_id(id);
    if (!found) {
      throw std::runtime_error(std::string("Missing gallery element ") + id);
    }
    return *found;
  };
  const auto send = [&](gUIkits::Event event) {
    const auto result = app.dispatch_event(event);
    if (!result) {
      throw std::runtime_error(result.error.message);
    }
  };
  const auto key = [&](gUIkits::KeyCode code, int modifiers = 0) {
    send(gUIkits::Event::key_down(code, modifiers));
    send(gUIkits::Event::key_up(code, modifiers));
  };
  const auto tab_to = [&](const char *id) {
    key(gUIkits::KeyCode::Tab, static_cast<int>(gUIkits::KeyMod::NumLock));
    if (box.focused_element() != &element(id)) {
      throw std::runtime_error(std::string("Tab did not focus ") + id);
    }
  };
  const auto click = [&](float x, float y) {
    send(gUIkits::Event::mouse_down(x, y));
    send(gUIkits::Event::mouse_up(x, y));
  };

  pump(host);
  auto &gallery = element("gallery");
  auto &picker = dynamic_cast<gUIkits::DropdownWidget &>(*element("theme").widget);
  const auto names = inventory.at("themes").get<std::vector<std::string>>();
  const auto components = inventory.at("components").get<std::vector<std::string>>();
  require(names.size() == 35 && components.size() == 68 && picker.options().size() == names.size(),
          "Theme or component inventory is incomplete");
  for (const auto &name : components) {
    auto &sample = element(("component-" + name).c_str());
    require(sample.child_count() >= 2, "Catalog entry has no example content");
  }
  const auto light = gallery.computed_style().background_color;
  tab_to("theme");
  key(gUIkits::KeyCode::Enter);
  key(gUIkits::KeyCode::Down);
  key(gUIkits::KeyCode::Enter);
  pump(host);
  require(picker.selected_value() == "dark" && gallery.computed_style().background_color.r < light.r,
          "Keyboard theme selection did not apply the dark palette");
  const auto part_color = [&](const char *selector, const char *token) {
    const auto *part = box.query_selector(selector);
    require(part, "Missing DaisyUI control part");
    const auto expected = gallery.computed_style().get_variable_color(token, gUIkits::Color{});
    const auto actual = part->computed_style().background_color;
    return actual.a > 0.99f && std::abs(expected.r - actual.r) < 0.005f &&
           std::abs(expected.g - actual.g) < 0.005f && std::abs(expected.b - actual.b) < 0.005f;
  };
  for (const auto &name : names) {
    box.bindings().inputs().set_string("theme", name);
    pump(host);
    const auto *theme = gallery.attribute("data-theme");
    require(theme && *theme == name && picker.selected_value() == name &&
            gallery.computed_style().background_color.a > 0.99f,
            "A DaisyUI theme did not resolve to a painted surface");
    require(part_color("#show-activity > box", "--color-primary"),
            "The checked box did not follow the current DaisyUI palette");
  }

  auto &category_navigation = element("category-nav-navigation");
  box.set_focus(&category_navigation);
  key(gUIkits::KeyCode::Enter);
  pump(host);
  const auto *selected_category = element("component-catalog").attribute("data-category");
  const auto *navigation_expanded = category_navigation.attribute("aria-expanded");
  const auto *actions_expanded = element("category-nav-actions").attribute("aria-expanded");
  require(selected_category && *selected_category == "navigation" &&
          navigation_expanded && *navigation_expanded == "true" &&
          actions_expanded && *actions_expanded == "false" &&
          element("category-nav-navigation-panel").is_visible() &&
          !element("category-nav-actions-panel").is_visible(),
          "Category accordion did not select and expand a single navigation section");
  require(element("category-navigation").is_visible() && !element("category-actions").is_visible(),
          "Category accordion did not filter the component catalog");
  const auto &category_sidebar = element("component-catalog").child_at(0)->child_at(0);
  const auto &category_content = element("component-catalog").child_at(0)->child_at(1);
  require(category_content->absolute_x() >= category_sidebar->absolute_x() + category_sidebar->width() - 1,
          "Wide category navigation was not placed to the left of the catalog");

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
  key(gUIkits::KeyCode::Enter);
  pump(host);
  require(!element("accordion-overview-panel").is_visible() &&
          element("accordion-advanced-panel").is_visible(),
          "Accordion did not enforce a single open section");

  inputs.set_string("category", "input");
  pump(host);
  const auto radio_state = [&](const char *id, bool checked) {
    auto &radio = element(id);
    const auto *widget = radio.widget_as<gUIkits::RadioWidget>();
    const auto *aria_checked = radio.attribute("aria-checked");
    return widget && widget->is_checked() == checked && radio.has_state("checked") == checked &&
           aria_checked && *aria_checked == (checked ? "true" : "false");
  };
  require(radio_state("sample-radio-daily", true) && radio_state("sample-radio-weekly", false),
          "Radio did not start with Daily selected");
  box.set_focus(&element("sample-radio-weekly"));
  pump(host);
  const auto weekly = gUIkits::detail::css_render_world_bounds(&element("sample-radio-weekly"));
  click(weekly.x + 10, weekly.y + weekly.height / 2);
  pump(host);
  require(radio_state("sample-radio-daily", false) && radio_state("sample-radio-weekly", true),
          "Clicking Weekly did not clear Daily");
  require(part_color("#sample-radio-weekly > circle", "--color-primary") &&
          part_color("#sample-radio-weekly > dot", "--color-primary-content") &&
          part_color("#sample-radio-daily > circle", "--color-base-100"),
          "Selecting Weekly did not update the radio part colors");
  box.set_focus(&element("sample-radio-daily"));
  key(gUIkits::KeyCode::Space);
  require(radio_state("sample-radio-daily", true) && radio_state("sample-radio-weekly", false),
          "Selecting Daily with Space did not clear Weekly");

  box.set_focus(&element("filter-open"));
  key(gUIkits::KeyCode::Space);
  pump(host);
  require(radio_state("filter-all", false) && radio_state("filter-open", true) &&
          element("filter-result").text() == "3 open reviews",
          "Filter did not clear All and update the result when selecting Open");
  box.set_focus(&element("sample-rating-five"));
  key(gUIkits::KeyCode::Space);
  require(radio_state("sample-rating-three", false) && radio_state("sample-rating-five", true) &&
          radio_state("filter-open", true),
          "Rating did not switch to five independently of the Filter selection");

  inputs.set_string("category", "actions");
  pump(host);

  auto &modal_button = element("open-modal");
  box.set_focus(&modal_button);
  key(gUIkits::KeyCode::Enter, static_cast<int>(gUIkits::KeyMod::NumLock));
  pump(host);
  auto &dialog = element("sample-modal");
  auto &modal = dynamic_cast<gUIkits::ModalWidget &>(*dialog.widget);
  require(dialog.is_visible() && modal.is_open() && box.focused_element() == &dialog,
          "Modal did not open and acquire focus");
  key(gUIkits::KeyCode::Escape);
  pump(host);
  require(!modal.is_open() && modal.is_inert() && box.focused_element() == &modal_button,
          "Escape did not dismiss the modal and restore focus");

  box.set_focus(&element("workspace"));
  key(gUIkits::KeyCode::Enter);
  pump(host);
  auto &preferences = element("preferences");
  auto &overview = element("overview");
  require(overview.absolute_x() >= preferences.absolute_x() + preferences.width() - 1,
          "Wide gallery did not place the preview alongside preferences");
  require(overview.absolute_x() + overview.width() <= gallery.width() &&
          element("theme").absolute_x() + element("theme").width() <= gallery.width(),
          "Wide gallery clipped the preview or theme button");
  tab_to("workspace-name");
  key(gUIkits::KeyCode::End);
  send(gUIkits::Event::text_input(" Lab"));
  tab_to("workspace-view");
  key(gUIkits::KeyCode::Down);
  pump(host);
  require(element("preview-name").text() == "Design Studio Lab" &&
          element("preview-view").text() == "Activity", "Preview did not reflect text and select edits");

  tab_to("show-activity");
  key(gUIkits::KeyCode::Space);
  tab_to("notifications");
  key(gUIkits::KeyCode::Space);
  pump(host);
  require(!element("activity-badge").is_visible() && element("notifications-badge").is_visible(),
          "Checkbox and switch did not update the preview badges");
  require(part_color("#show-activity > box", "--color-base-100") &&
          part_color("#notifications > track", "--color-primary") &&
          part_color("#notifications > thumb", "--color-primary-content"),
          "The preview controls did not paint their new states");

  tab_to("apply");
  key(gUIkits::KeyCode::Enter);
  pump(host);
  require(element("preview-status").has_class(gUIkits::Symbol("alert-success")),
          "Confirm did not publish the success alert");

  tab_to("reset");
  key(gUIkits::KeyCode::Enter);
  pump(host);
  require(element("preview-name").text() == "Design Studio" && element("preview-view").text() == "Overview" &&
          element("activity-badge").is_visible() && !element("notifications-badge").is_visible() &&
          !element("preview-status").has_class(gUIkits::Symbol("alert-success")),
          "Reset did not restore the default preview");

  const auto select = gUIkits::detail::css_render_world_bounds(&element("workspace-view"));
  click(select.x + 20, select.y + select.height / 2);
  pump(host, 0.2);
  click(select.x + 20, select.y + select.height * 3.5f);
  pump(host);
  require(element("preview-view").text() == "Files", "The last 42px select option was not clickable");
}

void verify_compact(gUIkits::GCanvasWindowHost &host) {
  host.application().box().bindings().inputs().set_string("category", "all");
  pump(host);
  auto &scrollable = *host.application().box().get_by_id("gallery-scroll");
  require(scrollable.can_scroll_y() && !scrollable.can_scroll_x(),
          "Compact component catalog should scroll vertically");
  auto &catalog = *host.application().box().get_by_id("component-catalog");
  const auto *category_sidebar = catalog.child_at(0)->child_at(0);
  const auto *category_content = catalog.child_at(0)->child_at(1);
  require(category_sidebar && category_content &&
          category_content->absolute_y() >= category_sidebar->absolute_y() + category_sidebar->height() - 1,
          "Compact category navigation should stack above the catalog");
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
  auto wheel = gUIkits::Event::mouse_wheel(scroll->absolute_x() + 40, scroll->absolute_y() + 40, 0, -3);
  require(static_cast<bool>(host.application().dispatch_event(wheel)) && scroll->scroll_y() > 0,
          "Compact gallery did not respond to wheel scrolling");
}

void close_gallery(gUIkits::GCanvasWindowHost &host) {
  require(static_cast<bool>(host.request_close()), "Gallery close request failed");
  pump(host);
}

} // namespace

int main(int, char **argv) {
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "daisy_gallery_assets";
    const auto inventory = gUIkits::JsonValue::parse(read_asset(assets / "catalog.json"));
    daisy_gallery::Catalog catalog;
    {
      auto host = open_gallery(assets, inventory, 1100, false, catalog);
      verify_gallery(*host, inventory);
      verify_tabs(*host);
      verify_mockups(*host, false);
      close_gallery(*host);
    }
    auto compact = open_gallery(assets, inventory, 390, false, catalog);
    verify_compact(*compact);
    verify_tabs(*compact);
    verify_mockups(*compact, true);
    close_gallery(*compact);
    std::cout << "All 35 DaisyUI themes and 68 component examples are mounted. Gallery interaction tests passed.\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Daisy Gallery tests: " << error.what() << '\n';
    return 1;
  }
}
