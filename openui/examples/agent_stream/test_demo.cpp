#include "demo.h"
#include "gallery.h"

#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const std::string& what) {
  if (!ok) throw std::runtime_error(what);
}

bool has_attribute(gUIkits::Element& element, const char* key, const std::string& expected) {
  auto* value = element.attribute(key);
  if (value && *value == expected) return true;
  for (size_t i = 0; i < element.child_count(); ++i)
    if (has_attribute(*element.child_at(i), key, expected)) return true;
  return false;
}

void gallery(const std::string& path) {
  using namespace gUIkits;
  auto app = agent_demo::gallery_builder().build();
  require(bool(app), "gallery application");
  auto& box = app.application->box();
  box.set_viewport(820, 780);
  agent_demo::Gallery ui(box, path,true);
  require(ui.count() == 18, "documented gallery programs");
  auto now = agent_demo::Gallery::Clock::now();
  auto frame = [&] {
    now += std::chrono::milliseconds(100);
    ui.tick(now);
    box.update_time(100);
    box.update();
    ui.after_layout();
  };
  auto finish = [&] {
    for (int i = 0; ui.next_wake() && i < 64; ++i) frame();
    require(ui.page().closed() && ui.page().diagnostics.empty() && !ui.next_wake(), "complete gallery program");
  };
  auto press = [&](Element* target, KeyCode code) {
    require(target != nullptr, "gallery control");
    box.set_focus(target);
    auto event = Event::key_down(code);
    box.dispatch_event(event);
    frame();
  };
  for (size_t i = 0; i < ui.count(); ++i) {
    if (i == 0) frame();
    else press(box.get_by_id("pages"), KeyCode::Down);
    require(!ui.page().closed() && ui.next_wake(), "start streaming selected page");
    if (i == 1) {
      auto* play = box.get_by_id("replay");
      auto* button = play->widget_as<ButtonWidget>();
      for (int step = 0; step < 40 && (!ui.page().find("table") || ui.page().find("table")->rows.size() < 3);
           ++step) frame();
      require(button->text() == "Pause" && !ui.page().closed() && ui.page().find("table") &&
              ui.page().find("table")->rows.size() == 3, "stream rows in sample order");
      const auto generation = ui.page().generation();
      const auto revision = ui.page().revision();
      press(play, KeyCode::Enter);
      for (int step = 0; step < 8; ++step) frame();
      require(button->text() == "Resume" && !ui.next_wake() && ui.page().revision() == revision &&
              ui.page().find("table")->rows.size() == 3, "pause without a running timer");
      auto* tabs = ui.find("plots")->widget_as<TabsWidget>();
      tabs->set_active_index(1);
      press(play, KeyCode::Enter);
      require(button->text() == "Pause" && ui.next_wake() && ui.page().find("table")->rows.size() == 4,
              "continue from the exact sample");
      finish();
      require(button->text() == "Replay" && ui.page().generation() == generation &&
              ui.page().find("table")->rows.size() == 8 && tabs == ui.find("plots")->widget_as<TabsWidget>() &&
              tabs->active_index() == 1, "preserve the selected chart through completion");
      box.set_viewport(320, 920);
      frame();
      auto* table = ui.find("table");
      auto* stats = ui.find("stats");
      auto* average = ui.find("average");
      auto* usage = ui.find("usage");
      require(table && table->width() >= 272 && table->height() >= 364 &&
              stats && average && usage && usage->absolute_x() + usage->width() <= 297 &&
              stats->absolute_y() + stats->height() <= ui.find("plots")->absolute_y(),
              "show eight records and compact metrics at 320px");
      for (size_t k = 0; k < average->child_count(); ++k) {
        auto* child = average->child_at(k);
        if (child->is_effectively_visible())
          require(child->height() > 0 && child->absolute_y() + child->height() <=
                  average->absolute_y() + average->height() + 1, "metric text stays inside its card");
      }
      box.set_viewport(820, 780);
      frame();
    }
    if (i == 5) {
      size_t chips = 0, cards = 0;
      Element* first = nullptr;
      for (int step = 0; ui.next_wake() && step < 60; ++step) {
        frame();
        auto* colors = ui.find("colors");
        auto* samples = ui.find("samples");
        if (!colors) continue;
        if (!first) first = colors->child_at(0);
        require(first == colors->child_at(0), "preserve the first chip while adding options");
        if (colors->child_count() != chips) {
          require(colors->child_count() == ++chips && !ui.page().closed() && !first->focusable,
                  "receive one inactive chip at a time");
        }
        if (samples && samples->child_count() != cards) {
          require(samples->child_count() == ++cards && !ui.page().closed() && !samples->child_at(0)->focusable,
                  "receive one inactive card at a time");
        }
      }
      require(chips == 3 && cards == 2 && first && first->focusable, "activate complete selection groups");
    }
    if (i == 13) {
      size_t received = 0;
      for (int step = 0; ui.next_wake() && step < 65; ++step) {
        frame();
        const auto* plot = ui.page().find("trend");
        if (!plot) continue;
        const auto chart = JsonValue::parse(plot->text);
        const auto& series = chart.at("series");
        if (series.size() < 2) continue;
        const auto count = series[1].at("data").size();
        if (received == count) continue;
        require(!ui.page().closed() && count == received + 1 &&
                has_attribute(*ui.find("trend"), "data-chart-state", "completed"),
                "stream each point into the same comparison");
        received = count;
      }
      require(received == 8, "region series complete");
    }
    if (i == 14) {
      Element* plot = nullptr;
      size_t received = 0;
      for (int step = 0; ui.next_wake() && step < 70; ++step) {
        frame();
        const auto* details = ui.page().find("details");
        if (!details || details->rows.size() == received) continue;
        const auto* chart = ui.page().find("world");
        require(chart && details->rows.size() == received + 1 && ui.page().closed() == (received == 3),
                "publish readings at commas and the final closing bracket");
        const auto option = JsonValue::parse(chart->text);
        const auto& data = option.at("series")[0].at("data");
        if (!plot) plot = ui.find("world");
        ++received;
        require(plot && plot == ui.find("world") && has_attribute(*plot,"data-chart-state","completed") &&
                option.at("geo").at("map") == "world" && data.size() == received &&
                data[0].at("name") == "Singapore" && data[0].at("value").is_number(),
                "same map receives named metrics in step with the table");
        if (!ui.page().closed())
          require(!plot->widget->handle_event(Event::mouse_wheel(10,10,0,-120),*plot),
                  "no chart interactions before the program closes");
      }
      require(received == 4, "all region markers streamed");
    }
    if (i == 15) {
      box.set_viewport(820,780);
      Element* map = nullptr;
      Element* bars = nullptr;
      size_t records = 0;
      constexpr float averages[] = {64,82,81,86};
      for (int step = 0; ui.next_wake() && step < 72; ++step) {
        frame();
        const auto* regions = ui.page().find("regions");
        if (!regions) continue;
        const auto option = JsonValue::parse(regions->text);
        const auto& data = option.at("series")[0].at("data");
        if (data.size() == records) continue;
        require(data.size() == records + 1 && records < 4 && ui.page().find("bars") &&
                ui.find("progress") && ui.find("regions") && ui.find("bars"), "publish the whole dashboard row");
        if (!records) { map = ui.find("regions"); bars = ui.find("bars"); }
        const auto compare = JsonValue::parse(ui.page().find("bars")->text);
        require(map == ui.find("regions") && bars == ui.find("bars") &&
                has_attribute(*map,"data-chart-state","completed") && has_attribute(*bars,"data-chart-state","completed") &&
                option.at("geo").at("map") == "china" && compare.at("series")[0].at("data").size() == data.size() &&
                ui.find("progress")->widget_as<ProgressBarWidget>()->value() == averages[records] &&
                ui.find("filter")->widget_as<CheckboxWidget>()->is_disabled() == !ui.page().closed(),
                "extend both charts and progress together before enabling the checkbox");
        ++records;
      }
      require(records == 4, "all dashboard readings received");
    }
    if (i == 16) {
      for (int step = 0; step < 10 && !ui.find("flow"); ++step) frame();
      auto* flow = ui.find("flow");
      auto* views = ui.find("views");
      require(!ui.page().closed() && flow && views && views->widget_as<TabsWidget>() &&
              has_attribute(*flow,"data-chart-state","ready") && ui.page().find("flow")->diagram_draft &&
              ui.page().find("flow")->text.find("通过") == std::string::npos, "preview the first edge");
      auto* play = box.get_by_id("replay");
      press(play, KeyCode::Enter);
      const auto revision = ui.page().revision();
      for (int step = 0; step < 6; ++step) frame();
      require(!ui.next_wake() && ui.page().revision() == revision, "pause inside a diagram");
      press(play, KeyCode::Enter);
      require(flow == ui.find("flow") && has_attribute(*flow,"data-chart-state","updating") &&
              ui.page().find("flow")->text.find("通过") != std::string::npos, "resume with the second edge");
      for (int step = 0; step < 18 && !ui.find("links"); ++step) frame();
      require(flow == ui.find("flow") && has_attribute(*flow,"data-chart-state","completed") &&
              ui.find("links") && has_attribute(*ui.find("links"),"data-chart-state","ready") &&
              !ui.find("checks"), "finish Mermaid and begin a DOT preview");
      views->widget_as<TabsWidget>()->set_active_index(1);
      for (int step = 0; step < 28 && !ui.find("checks"); ++step) frame();
      require(ui.find("checks") && ui.page().find("checks")->diagram_draft &&
              has_attribute(*ui.find("checks"),"data-chart-state","ready") &&
              has_attribute(*ui.find("links"),"data-chart-state","completed"), "begin the infographic");
      finish();
      require(views == ui.find("views") && views->widget_as<TabsWidget>()->active_index() == 1 &&
              ui.find("links") && ui.find("checks") && has_attribute(*ui.find("links"),"data-diagram-language","dot") &&
              has_attribute(*ui.find("checks"),"data-chart-state","completed"), "retain selected diagram tab");
    }
    if (i == 17) {
      box.set_viewport(320,660);
      auto* sample = box.get_by_id("sample");
      TabsWidget* tabs = nullptr;
      size_t seen = 0;
      for (int step = 0; step < 70 && !ui.page().closed(); ++step) {
        frame();
        auto* table = ui.page().find("table");
        if (!table || table->rows.size() == seen) continue;
        ++seen;
        auto* views = ui.find("views");
        require(views && views->widget_as<TabsWidget>() && table->rows.size() == seen &&
                ui.page().find("views")->panels.size() == seen, "one station tab per streamed record");
        if (!tabs) tabs = views->widget_as<TabsWidget>();
        if (seen == 2) tabs->set_active_id("jp");
        if (seen == 7) {
          require(sample->max_scroll_y() > 100 && sample->set_scroll_offset(0,72),
                  "scroll back while the last station is still pending");
        }
        require(tabs == views->widget_as<TabsWidget>() && tabs->tabs().size() == seen &&
                tabs->header_widths(*views).at(tabs->active_index()) > 0 &&
                tabs->active_id() == (seen == 1 ? "sg" : "jp"), "append station tabs without changing selection");
      }
      require(seen == 8 && tabs && ui.find("table")->width() <= 272, "all station charts and rows arrived");
      require(ui.page().closed() && std::abs(sample->scroll_y() - 72) < 1,
              "finishing the report respects an earlier manual scroll");
      sample->set_scroll_offset(0,0);
      box.set_viewport(320,854);
      frame();
    }
    finish();
    if (i == 1) require(has_attribute(*box.get_by_id("sample"), "data-chart-state", "completed"), "gallery chart");
    if (i == 4) {
      auto* group = ui.find("ticket-priority");
      require(group && group->child_count() == 2 && *group->attribute("role") == "radiogroup" &&
              ui.page().find("ticket-priority")->initial_value == "normal", "native radio form");
      press(group->child_at(0),KeyCode::Right);
      require(ui.page().find("ticket-priority")->initial_value == "high" &&
              box.focused_element() == group->child_at(1), "form selection follows keyboard focus");
    }
    if (i == 5) {
      const auto generation = ui.page().generation();
      auto original = ui.page().find("status")->text;
      auto* colors = ui.find("colors");
      auto* cards = ui.find("samples");
      require(colors && cards && colors->child_count() == 3 && cards->child_count() == 2 &&
              colors->child_at(0)->has_class("agent-chip") && cards->child_at(0)->has_class("agent-option") &&
              cards->child_at(1)->absolute_x() > cards->child_at(0)->absolute_x() &&
              colors->child_at(0)->absolute_y() == colors->child_at(2)->absolute_y(), "wide selection rows");
      press(colors->child_at(2),KeyCode::Space);
      press(cards->child_at(0),KeyCode::Right);
      require(ui.page().find("colors")->openui_info->group->value[1] == "au" &&
              ui.page().find("samples")->openui_info->group->value == "outliers", "edit chip and card");
      box.set_viewport(320,980);
      frame();
      require(cards->child_at(1)->absolute_y() > cards->child_at(0)->absolute_y() &&
              colors->child_at(2)->absolute_y() > colors->child_at(0)->absolute_y() &&
              colors->child_at(2)->absolute_x() + colors->child_at(2)->width() <= 320 &&
              cards->child_at(1)->absolute_x() + cards->child_at(1)->width() <= 320, "wrap chips and cards");
      box.set_viewport(820,780);
      frame();
      press(ui.find("updates")->child_at(0), KeyCode::Space);
      require(ui.page().find("status")->text != original, "live switch updates text");
      press(box.get_by_id("replay"), KeyCode::Enter);
      finish();
      require(ui.page().generation() != generation && ui.page().find("status")->text == original,
              "replay starts an independent session");
    }
    if (i == 7) {
      press(ui.find("show"), KeyCode::Enter);
      require(ui.find("dialog-close") != nullptr, "local modal action");
      press(ui.find("dialog-close"), KeyCode::Enter);
      require(ui.find("dialog-close") != nullptr, "guard against repeated activation");
      frame(); // 300 ms after opening, beyond the per-message 250 ms cooldown.
      press(ui.find("dialog-close"), KeyCode::Enter);
      require(ui.find("dialog-close") == nullptr, "local dismiss");
    }
    if (i == 9) {
      press(ui.find("contexts-item1"), KeyCode::Enter);
      require(!ui.page().pending_effect &&
              box.get_by_id("status")->widget_as<LabelWidget>()->text().find("Message preview") == 0,
              "gallery previews and declines delivery");
    }
    auto activate = [&](const char* id) {
      frame();
      frame();
      press(ui.find(id), KeyCode::Enter);
    };
    if (i == 11) {
      activate("sort");
      activate("tickets-c3-b1");
      require(ui.find("edit-title") && ui.page().find("editor")->text.find("13") != std::string::npos,
              "open the first ticket in descending order");
      auto* title = ui.find("edit-title")->widget_as<InputWidget>();
      title->set_text("Release notes");
      frame();
      activate("save");
      require(!ui.find("edit-title") && ui.page().find("status")->text.find("13") != std::string::npos,
              "save current edit and close");
      activate("sort");
      activate("tickets-c3-b3");
      require(ui.find("edit-title") && ui.find("edit-title")->widget_as<InputWidget>()->text() == "Release notes",
              "editing a sorted row updates only that ticket");
    }
    if (i == 12) {
      auto input = [&](const char* id) {
        auto* element = ui.find(id);
        require(element && element->widget_as<InputWidget>(), "task input");
        return element->widget_as<InputWidget>();
      };
      auto cell = [&](size_t row, size_t column) -> const openui::AgentControl& {
        const auto& page = ui.page();
        auto* table = page.find("board");
        require(table && !page.pending_effect && page.diagnostics.empty(), "ready task list");
        const auto& line = page.controls.at(table->children.at(row));
        return *page.controls.at(line->children.at(column));
      };
      require(cell(1,1).kind == openui::AgentKind::Badge && cell(1,1).color == "green" &&
              cell(2,1).color == "blue" && ui.find("create")->widget_as<ButtonWidget>()->is_disabled(),
              "load tasks, preserve row tag colors and require a title");
      const auto existing = cell(1,0).text;
      input("newTask-title")->set_text(existing);
      activate("create");
      require(ui.find("feedback") && input("newTask-title")->text() == existing && !ui.find("board-c3-b3") &&
              !ui.page().pending_effect, "failed write stops refresh and reset");
      input("newTask-title")->set_text("Notes 👩🏽‍💻");
      activate("create");
      require(!ui.find("feedback") && cell(3,0).text == "Notes 👩🏽‍💻" &&
              input("newTask-title")->text().empty(), "create, refresh and clear");
      activate("board-c3-b3");
      require(input("edit-draft")->text() == "Notes 👩🏽‍💻", "populate edit form");
      input("edit-draft")->set_text(existing);
      activate("save");
      require(ui.find("issue") && ui.find("edit-draft") && cell(3,0).text == "Notes 👩🏽‍💻",
              "failed update keeps editor and previous data");
      input("edit-draft")->set_text("Notes");
      press(ui.find("edit-stage"),KeyCode::Down);
      activate("save");
      require(!ui.find("edit-draft") && cell(3,0).text == "Notes" && cell(3,1).color == "green",
              "update, refresh and dismiss");
      activate("board-c3-b1");
      activate("erase");
      require(!ui.find("edit-draft") && !ui.find("board-c3-b3") && cell(2,0).text == "Notes",
              "remove then refresh");
      press(box.get_by_id("replay"),KeyCode::Enter);
      finish();
      require(cell(1,0).text == existing && cell(2,1).color == "blue", "replay resets in-memory tasks");
    }
    if (i == 13) {
      auto* chart = ui.find("trend");
      auto* table = ui.find("services");
      require(chart && table && ui.page().find("services")->rows[0][1] == "912", "first station");
      activate("next");
      require(ui.find("trend") == chart && ui.find("services") == table &&
              ui.page().find("trend")->text.find("146,132") != std::string::npos &&
              ui.page().find("services")->rows[1][2] == "2.81%" && ui.page().find("health")->color == "red",
              "change the active region in chart, table and tag");
      box.set_viewport(320,900);
      frame();
      auto* title = ui.find("health")->parent_elem()->child_at(0);
      require(title->child_count() == 2 && title->child_at(1)->height() < 30 &&
              title->absolute_x() + title->width() <= ui.find("health")->absolute_x() &&
              table->height() == 164 && ui.find("ask")->absolute_x() + ui.find("ask")->width() <= 297,
              "compact region header, units and controls at 320px");
      box.set_viewport(820,780);
      frame();
      activate("ask");
      require(!ui.page().pending_effect &&
              box.get_by_id("status")->widget_as<LabelWidget>()->text().find("东京") != std::string::npos,
              "preview a message about the current region");
      activate("previous");
      activate("previous");
      require(ui.page().find("services")->rows[0][1] == "711" && ui.page().find("health")->color == "green",
              "wrap back to last region");
      activate("next");
      require(ui.page().find("services")->rows[0][1] == "912", "wrap forward to first region");
    }
    if (i == 14) {
      auto* map = ui.find("world");
      auto* details = ui.find("details");
      const auto revision = ui.page().revision();
      auto hover = [&](float dx, float dy) {
        auto event = Event::mouse_move(map->absolute_x() + map->width() / 2 + dx,
                                       map->absolute_y() + map->height() / 2 + dy);
        box.dispatch_event(event);
        return has_attribute(*map,"data-chart-hover","Singapore");
      };
      const auto x = map->absolute_x() + map->width() / 2;
      const auto y = map->absolute_y() + map->height() / 2;
      require(hover(0,0) && has_attribute(*map,"data-chart-hover-series","P95 (ms)"),
              "hit the named region through the chart host");
      auto wheel = Event::mouse_wheel(x,y,0,-120);
      box.dispatch_event(wheel);
      require(!map->attribute("data-chart-hover") && hover(0,0), "wheel keeps the pointer location fixed");
      auto down = Event::mouse_down(x,y);
      box.dispatch_event(down);
      require(!hover(24,12), "panning hides the tooltip");
      auto up = Event::mouse_up(x+24,y+12);
      box.dispatch_event(up);
      auto click = up;
      click.type = EventType::Click;
      require(!map->widget->activated_item(*map,click), "a drag has no click metadata");
      require(!map->attribute("data-chart-selection") && hover(24,12), "pan moves a point without selecting it");
      down = Event::mouse_down(x+24,y+12);
      up = Event::mouse_up(x+24,y+12);
      box.dispatch_event(down);
      box.dispatch_event(up);
      frame();
      const auto hit = map->widget->activated_item(*map,Event::change("Singapore"));
      require(hit && hit->id == "Singapore" && hit->value == 46, "local host receives the selected metric");
      require(has_attribute(*map,"data-chart-selection","Singapore") &&
              ui.page().revision() == revision && !ui.page().pending_effect, "map selection stays local");
      press(ui.find("filter"),KeyCode::Space);
      require(ui.find("world") == map && ui.find("details") == details &&
              !map->attribute("data-chart-selection") && !map->attribute("data-chart-hover") &&
              !map->widget->activated_item(*map,Event::change("Singapore")) &&
              ui.page().find("details")->rows.size() == 2 &&
              ui.page().find("world")->text.find("Australia") == std::string::npos,
              "alert filter removes stale map state and table rows");
      press(ui.find("filter"),KeyCode::Space);
      require(hover(24,12), "local data refresh preserves the panned viewport");
      activate("scale");
      require(!hover(0,0) && ui.page().find("scale")->text == "看亚太", "full world map");
      activate("scale");
      require(hover(0,0), "changing view clears the old local transform");
      box.set_viewport(320,900);
      frame();
      require(hover(0,0) && ui.find("ask")->absolute_x() + ui.find("ask")->width() <= 297,
              "resize updates the chart hit area and tools before painting");
      press(ui.find("filter"),KeyCode::Space);
      activate("ask");
      require(!ui.page().pending_effect && box.get_by_id("status")->widget_as<LabelWidget>()->text().find(
              "分析这 2 个区域") != std::string::npos, "preview only the displayed regions");
    }
    if (i == 15) {
      auto* regions = ui.find("regions");
      auto* progress = ui.find("progress");
      press(ui.find("filter"),KeyCode::Space);
      require(ui.find("regions") == regions && ui.find("progress") == progress &&
              progress->widget_as<ProgressBarWidget>()->value() == 72 &&
              ui.page().find("status")->text == "2 个区域" &&
              ui.page().find("regions")->text.find("北京") == std::string::npos,
              "native checkbox updates the ReactUI stack and both native controls");
      activate("view");
      const auto* table = ui.page().find("table");
      require(table && table->rows.size() == 2 && table->rows[1][0] == "广东" &&
              table->rows[1][1] == "80%" && !ui.find("bars") && ui.find("regions") == regions,
              "ReactUI button switches to the matching table without remounting the map");
      box.set_viewport(320,854);
      frame();
      require(ui.find("send")->absolute_x() + ui.find("send")->width() <= 297 &&
              ui.find("table")->width() <= 272, "dashboard controls fit on a narrow screen");
      activate("send");
      require(!ui.page().pending_effect && box.get_by_id("status")->widget_as<LabelWidget>()->text().find(
              "汇报 2 个区域的发布进度，平均 72%") != std::string::npos, "review filtered summary locally");
      press(ui.find("filter"),KeyCode::Space);
      activate("view");
      require(ui.find("bars") && ui.find("regions") == regions && ui.page().find("progress")->value == 86,
              "restore the original bars and map");
      press(box.get_by_id("replay"), KeyCode::Enter);
      finish();
      require(!ui.page().find("filter")->checked && ui.find("bars"), "replay registers fresh components");
    }
    if (i == 17) {
      auto* strip = ui.find("views");
      auto* tabs = strip->widget_as<TabsWidget>();
      auto click = [&](float left) {
        const float x = strip->absolute_x() + left;
        const float y = strip->absolute_y() + strip->height() / 2;
        auto down = Event::mouse_down(x,y);
        auto up = Event::mouse_up(x,y);
        box.dispatch_event(down);
        box.dispatch_event(up);
        frame();
      };
      auto layout = tabs->header_layout(*strip);
      require(layout.inset > 0 && layout.next > 0, "provide navigation for narrow tab strips");
      for (int page = 0; page < 8 && layout.next >= 0; ++page) {
        click(strip->width() - layout.inset / 2);
        require(tabs->active_index() == layout.next, "right arrow follows the visible group of station tabs");
        layout = tabs->header_layout(*strip);
      }
      require(layout.widths.back() > 0 && layout.previous >= 0, "last station is reachable");
      click(strip->width() - layout.inset - layout.widths.back() / 2);
      require(tabs->active_id() == "bom", "click the last visible label");
      click(layout.inset / 2);
      require(tabs->active_index() == layout.previous, "return to previous group");
      press(strip, KeyCode::Home);
      require(tabs->active_id() == "sg", "keyboard returns to first station");
      press(strip, KeyCode::End);
      require(tabs->active_id() == "bom" && tabs->header_widths(*strip).back() > 0, "keyboard reveals last station");
      auto visible_plot = [&]() -> Element* {
        for (auto* element : box.query_selector_all(".agent-chart"))
          if (element->is_effectively_visible()) return element;
        return nullptr;
      };
      auto* plot = visible_plot();
      activate("sort");
      require(tabs->active_id() == "bom" && tabs->active_index() == 0 && tabs->header_widths(*strip).front() > 0 &&
              ui.page().find("table")->rows[0][0] == "🇮🇳 孟买" && plot && visible_plot() == plot &&
              has_attribute(*plot,"data-chart-state","completed"), "sort preserves the active station chart");
      activate("sort");
      require(tabs->active_index() == 7 && tabs->header_widths(*strip).back() > 0 &&
              ui.page().find("table")->rows[7][2] == "128 ms" &&
              plot->is_effectively_visible(), "restore the original station order");
      box.set_viewport(1200,854);
      frame();
      require(tabs->header_layout(*strip).inset == 0 && tabs->active_id() == "bom" &&
              visible_plot() == plot, "resize fits all labels and retains the selected chart");
    }
  }
}

void markdown_document(const std::filesystem::path& path) {
  using namespace gUIkits;
  auto app = agent_demo::gallery_builder().build();
  require(bool(app), "Markdown preview");
  auto& box = app.application->box();
  box.set_viewport(320,820);
  agent_demo::Gallery ui(box,path,true,agent_demo::Gallery::Mode::Markdown);
  auto* sample = box.get_by_id("sample");
  auto* latest = box.get_by_id("latest");
  require(latest && latest->has_attribute("hidden"), "no jump button before the report overflows");
  auto now = agent_demo::Gallery::Clock::now();
  auto frame = [&] {
    now += std::chrono::milliseconds(100);
    ui.tick(now);
    box.update_time(100);
    require(!box.update_view(false).rendered, "defer Markdown paint until scrolling settles");
    ui.after_layout();
    box.update();
  };
  auto play = [&] {
    box.set_focus(box.get_by_id("replay"));
    auto event = Event::key_down(KeyCode::Enter);
    box.dispatch_event(event);
    frame();
  };
  size_t seen = 0;
  Element* chart = nullptr;
  Element* flow = nullptr;
  TabsWidget* tabs = nullptr;
  for (int i = 0; i < 80; ++i) {
    frame();
    const auto& page = ui.page();
    require(page.document && !page.openui() && page.requests.empty(), "keep Markdown and the display-only policy");
    if (!flow && page.find("flow") && page.find("flow")->diagram_draft) {
      flow = ui.find("flow");
      tabs = ui.find("views") ? ui.find("views")->widget_as<TabsWidget>() : nullptr;
      require(flow && tabs && tabs->active_id() == "latency" && has_attribute(*flow,"data-chart-state","ready"),
              "preview the first edge before the measurements");
      tabs->set_active_id("followup");
    } else if (flow) {
      require(flow == ui.find("flow") && tabs->active_id() == "followup" && flow->is_effectively_visible(),
              "keep the selected flow during the entire report");
    }
    const auto* table = page.find("sites");
    if (table && table->rows.size() > seen) {
      ++seen;
      require(table->rows.size() == seen && page.find("progress") &&
              page.find("progress")->value == 25 * static_cast<double>(seen) &&
              ui.find("chart") && (!chart || chart == ui.find("chart")), "one consistent frame per station");
      chart = ui.find("chart");
      if (seen == 2) {
        const auto revision = page.revision();
        play();
        for (int idle = 0; idle < 6; ++idle) frame();
        require(!ui.next_wake() && ui.page().revision() == revision, "pause Markdown in an open fence");
        box.set_viewport(320,480);
        frame();
        box.set_focus(sample);
        auto home = Event::key_down(KeyCode::Home);
        box.dispatch_event(home);
        frame();
        require(sample->max_scroll_y() > 20 && sample->scroll_y() == 0 && latest->is_effectively_visible() &&
                latest->width() > 100 && latest->absolute_x() >= 0 &&
                latest->absolute_x() + latest->width() <= box.get_by_id("replay")->absolute_x(),
                "expose a keyboard-accessible jump action beside Resume on a narrow screen");
        box.set_viewport(840,1100);
        frame();
        require(!sample->can_scroll_y() && !latest->is_effectively_visible() && !ui.next_wake(),
                "hide Jump to latest while the paused report fits");
        box.set_viewport(320,480);
        frame();
        require(sample->scroll_y() == 0 && latest->is_effectively_visible() && ui.page().revision() == revision,
                "restore the paused position and jump action on a narrow screen");
        play();
      } else if (seen == 3) {
        require(sample->scroll_y() == 0 && latest->is_effectively_visible(),
                "incoming data keeps the reader at the earlier position");
        play();
        box.set_focus(latest);
        auto enter = Event::key_down(KeyCode::Enter);
        box.dispatch_event(enter);
        frame();
        require(!latest->is_effectively_visible() && box.focused_element() == sample &&
                sample->scroll_y() == sample->max_scroll_y(), "jump to the latest reading and restore focus");
        box.set_viewport(840,1100);
        frame();
        box.set_viewport(320,480);
        frame();
        require(sample->can_scroll_y() && sample->scroll_y() == sample->max_scroll_y() &&
                !latest->is_effectively_visible() && !ui.next_wake(), "a jump immediately before resize stays pinned");
        play();
      } else if (seen == 4) {
        require(sample->scroll_y() == sample->max_scroll_y() && !latest->is_effectively_visible(),
                "follow the next reading after jumping to the tail");
      }
    }
    if (ui.page().closed()) break;
  }
  const auto& page = ui.page();
  const auto* table = page.find("sites");
  const auto* status = page.find("status");
  require(flow && has_attribute(*flow,"data-chart-state","completed") && chart && !chart->is_effectively_visible(),
          "complete the visible diagram and update the chart in the background");
  box.set_viewport(320,820);
  tabs->set_active_id("latency");
  frame();
  require(seen == 4 && page.closed() && page.diagnostics.empty() && page.blocks.size() == 1 &&
          page.blocks.front().state == openui::AgentBlockState::Committed &&
          MarkdownWidget::block_count(page.document) >= 4 && table && table->rows.size() == 4 &&
          table->rows[2].size() == 3 && table->rows[2][0] == "🇰🇷 首尔" && table->rows[2][2] == "需复查" &&
          status && status->text == "1 个超标" && chart->is_effectively_visible() &&
          has_attribute(*chart,"data-chart-state","completed"),
          "prose, flags, chart and table in one document");
  auto* sites = ui.find("sites");
  auto* widget = sites ? sites->widget_as<TableWidget>() : nullptr;
  require(widget, "mounted station table");
  RenderCommandList draw(box.renderer_capabilities());
  widget->emit_render_commands(*sites,draw);
  bool complete_name = false;
  for (const auto& command : draw.commands())
    if (const auto* label = std::get_if<DrawTextCommand>(&command))
      complete_name |= label->text.find("新加坡") != std::string::npos;
  require(complete_name,"keep the full city name next to its flag in a 320px report");
  tabs->set_active_id("followup");
  const auto generation = page.generation();
  play();
  require(ui.page().generation() != generation && !ui.page().closed() && !ui.find("sites"),
          "replay starts a clean document");
  for (int i = 0; i < 20 && !ui.find("views"); ++i) frame();
  require(ui.find("views") && ui.find("views")->widget_as<TabsWidget>()->active_id() == "latency",
          "replay resets local navigation");
}

void external_gallery(const std::string& path) {
  using namespace gUIkits;
  auto app = agent_demo::gallery_builder().build();
  require(bool(app), "external preview");
  auto& box = app.application->box();
  box.set_viewport(820,780);
  agent_demo::Gallery ui(box,path);
  ui.select(12);
  auto now = agent_demo::Gallery::Clock::now();
  for (int frame = 0; frame < 16; ++frame) {
    now += std::chrono::milliseconds(100);
    ui.tick(now,true);
    box.update();
    ui.after_layout();
    if (frame > 0 && ui.page().closed() && !ui.next_wake()) break;
  }
  require(ui.page().closed() && !ui.find("board-c3-b1") && ui.find("newTask-title"),
          "an external copy receives no simulated query data");
  ui.find("newTask-title")->widget_as<InputWidget>()->set_text("External task");
  ui.tick(now + std::chrono::milliseconds(100),true);
  require(ui.find("create")->widget_as<ButtonWidget>()->is_disabled() &&
          !ui.page().pending_effect, "external files have no write grants");
}

void react_report() {
  using namespace gUIkits;
  auto app = agent_demo::builder().build();
  require(bool(app), "OpenUI library example");
  auto& box = app.application->box();
  box.set_viewport(1080, 780);
  agent_demo::Demo demo(box, true, openui::OpenUILibrary::ReactUI);
  auto frame = [&](double time) {
    demo.tick(time);
    box.update_time(static_cast<float>(time * 1000));
    box.update();
    demo.after_layout();
  };
  auto press = [&](Element* target, KeyCode key) {
    require(target != nullptr, "mounted control");
    box.set_focus(target);
    auto event = Event::key_down(key);
    box.dispatch_event(event);
    frame(.1);
  };
  for (size_t i = 1; i <= 6; ++i) {
    frame(.3);
    auto* rows = demo.report().find("rows");
    require(rows && rows->rows.size() == i && demo.report().diagnostics.empty() &&
            demo.result_field("live")->widget_as<SelectWidget>()->is_disabled() == (i < 6) &&
            has_attribute(*box.get_by_id("results"),"data-chart-state","completed"), "partial React report");
  }
  auto* plot = demo.result_field("plot");
  require(plot && plot->height() == 184 && !demo.next_wake(), "sized chart starts idle");
  press(demo.result_field("live"), KeyCode::Down);
  require(demo.next_wake() && demo.report().find("rows")->rows[0][0] == "10:01", "enable live samples");
  frame(2.1);
  require(demo.report().find("rows")->rows[0][0] == "10:02" && demo.result_field("plot") == plot,
          "chart retained during refresh");
  press(demo.result_field("high"), KeyCode::Down);
  require(demo.report().find("rows")->rows.size() == 2 &&
          demo.report().find("rows")->rows[0][1] == "156 ms", "filter live column data");
  press(demo.result_field("peak"), KeyCode::Enter);
  require(demo.report().pending_effect && !demo.next_wake(), "pause for local review");
  press(box.get_by_id("confirm"), KeyCode::Enter);
  require(box.get_by_id("summary")->widget_as<LabelWidget>()->text() == "API peak   156 ms at 10:04",
          "confirmed peak from selected rows");
  press(box.get_by_id("editReport"), KeyCode::Enter);
  frame(.6);
  require(demo.result_field("range") && demo.result_field("plot") == plot, "insert latency range");
  press(box.get_by_id("saveReport"), KeyCode::Enter);
  press(demo.result_field("high"), KeyCode::Up);
  press(box.get_by_id("restoreReport"), KeyCode::Enter);
  require(demo.result_field("high")->widget_as<SelectWidget>()->selected_value() == "above" &&
          demo.result_field("range") && demo.next_wake(), "restore React library and resume polling");
  box.set_viewport(320, 740);
  frame(.05);
  auto below = [&](const char* upper, const char* lower) {
    auto* block = demo.result_field(upper);
    return block->absolute_y() + block->height() <= demo.result_field(lower)->absolute_y();
  };
  require(below("title", "peak") && below("peak", "controls") && below("average","range") &&
          below("range","plot") && below("plot","rows"), "avoid narrow report overlap");
}
}

int main(int argc, char** argv) try {
  using namespace gUIkits;
  require(argc == 2, "pass openui_gallery.md");
  gallery(argv[1]);
  external_gallery(argv[1]);
  markdown_document(std::filesystem::path(argv[1]).parent_path() / "streaming.md");
  react_report();
  auto app = agent_demo::builder().build();
  require(bool(app), app.error.message + " " + app.error.ui_error.message);
  auto& box = app.application->box();
  box.set_viewport(1080, 780);
  agent_demo::Demo demo(box);
  auto step = [&] {
    demo.tick(0.3);
    box.update_time(300);
    box.update();
    demo.after_layout();
  };
  auto activate = [&](Element* button) {
    require(button && button->width() > 0 && button->height() > 0, "missing button");
    box.set_focus(button);
    auto key = Event::key_down(KeyCode::Enter);
    box.dispatch_event(key);
    step();
  };
  auto click = [&](Element* button) {
    const float x = button->absolute_x() + button->width() / 2;
    const float y = button->absolute_y() + button->height() / 2;
    require(x > 0 && x < 1080 && y > 0 && y < 780, "offscreen button");
    auto down = Event::mouse_down(x, y);
    auto up = Event::mouse_up(x, y);
    box.dispatch_event(down);
    box.dispatch_event(up);
    step();
  };
  auto* confirm = box.get_by_id("confirm");
  auto* summary = box.get_by_id("summary")->widget_as<LabelWidget>();
  auto* output = box.get_by_id("results");
  step();
  require(output->width() > 300 && output->height() > 300, "report layout");
  require(has_attribute(*output, "aria-label", "Latency"), "host-approved report icon");
  require(confirm->widget_as<ButtonWidget>()->is_disabled() && has_attribute(*output, "data-chart-state", "ready"),
          "initial chart preview and disabled confirm");
  const auto first = demo.report().generation();
  activate(demo.field("filter"));
  require(summary->text() == "api  /  All samples" && has_attribute(*output, "data-chart-state", "updating"),
          "review while streaming");
  click(box.get_by_id("reject"));
  require(demo.report().generation() == first && confirm->widget_as<ButtonWidget>()->is_disabled(),
          "cancel preserves response");
  demo.field("service")->widget_as<SelectWidget>()->set_selected_index(1);
  demo.field("slow")->widget_as<CheckboxWidget>()->set_checked(true);
  click(demo.field("filter"));
  require(summary->text() == "worker  /  Over 100 ms", "display exact fields");
  demo.field("slow")->widget_as<CheckboxWidget>()->set_checked(false);
  click(confirm);
  require(demo.report().generation() != first && !demo.report().closed(), "fresh response");
  const auto second = demo.report().generation();
  for (int i = 0; i < 16; ++i) step();
  const auto* worker_rows = demo.report().find("rows");
  require(!box.get_by_id("history")->is_effectively_visible() &&
          !box.get_by_id("editReport")->is_effectively_visible(),
          "Markdown hides OpenUI-only actions across layout passes");
  require(demo.report().closed() && demo.report().generation() == second && worker_rows &&
          worker_rows->rows.size() == 4 && worker_rows->rows.at(0).at(1) == "112 ms" &&
          demo.report().find("progress") && demo.report().find("progress")->value == 100 &&
          has_attribute(*output, "data-chart-state", "completed") && has_attribute(*output, "aria-label", "Latency"),
          "confirmed frozen request produces filtered rows, progress and chart");
  activate(demo.field("filter"));
  activate(confirm);
  for (int i = 0; i < 16; ++i) step();
  worker_rows = demo.report().find("rows");
  require(worker_rows && worker_rows->rows.size() == 6 && demo.report().generation() != second,
          "next request picks up the edit and replaces previous rows");
  box.set_viewport(540, 740);
  step();
  require(output->width() > 350 && output->absolute_y() > confirm->absolute_y(),
          "narrow window stacks report below controls");
  auto second_app = agent_demo::builder().build();
  require(bool(second_app), "OpenUI example");
  auto& second_box = second_app.application->box();
  second_box.set_viewport(1080, 780);
  agent_demo::Demo raw(second_box, true);
  auto* save = second_box.get_by_id("saveReport");
  auto* restore = second_box.get_by_id("restoreReport");
  require(save->widget_as<ButtonWidget>()->is_disabled() && restore->widget_as<ButtonWidget>()->is_disabled(),
          "incomplete report is not saved");
  for (size_t i = 1; i <= 6; ++i) {
    raw.tick(0.3);
    second_box.update_time(300);
    second_box.update();
    raw.after_layout();
    const auto* rows = raw.report().find("rows");
    require(raw.report().openui() && rows && rows->rows.size() == i &&
            raw.result_field("peak") &&
            raw.result_field("peak")->widget_as<ButtonWidget>()->is_disabled() == (i < 6) &&
            has_attribute(*second_box.get_by_id("results"), "data-chart-state", "completed"),
            "raw OpenUI chart and row updates");
  }
  require(raw.report().closed() && raw.report().diagnostics.empty() && !raw.next_wake() &&
          second_box.get_by_id("history")->is_effectively_visible(),
          "finished OpenUI report can idle");
  const auto generation = raw.report().generation();
  auto* chart = raw.result_field("plot");
  auto* high = raw.result_field("high");
  require(high && chart, "local filter and plot");
  auto* service = raw.field("service");
  auto* sidebar = second_box.get_by_id("sidebar");
  auto* report_table = raw.result_field("rows");
  auto* report_panel = second_box.get_by_id("output");
  require(service->absolute_x() + service->width() < sidebar->absolute_x() + sidebar->width() &&
          report_panel->absolute_x() + report_panel->width() <= 1061 &&
          chart->absolute_x() + chart->width() < report_panel->absolute_x() + report_panel->width() &&
          report_table->absolute_y() + report_table->height() <= 741,
          "padded panels and six samples stay inside the desktop viewport");
  const auto& table_style = report_table->computed_style();
  require(table_style.background_color.a > .99f && table_style.background_color.r > .9f &&
          table_style.text_color.r < .25f, "explicit light surface under dark table text");
  auto* table = report_table->widget_as<TableWidget>();
  const auto header_y = report_table->absolute_y() + 12;
  const auto middle = report_table->absolute_x() + report_table->width() / 2;
  require(table->handle_event(Event::mouse_down(middle, header_y), *report_table) &&
          table->handle_event(Event::mouse_move(middle - 48, header_y), *report_table) &&
          table->handle_event(Event::mouse_up(middle - 48, header_y), *report_table),
          "streamed columns share available space and can be resized");
  second_box.set_focus(high);
  for (bool filtered : {true, false}) {
    auto key = Event::key_down(KeyCode::Space);
    second_box.dispatch_event(key);
    raw.tick(0.01);
    second_box.update_time(10);
    second_box.update();
    raw.after_layout();
    const auto& report = raw.report();
    const auto& rows = report.find("rows")->rows;
    require(report.generation() == generation && raw.result_field("plot") == chart &&
            has_attribute(*chart, "data-chart-state", "completed") &&
            report.find("stats")->text == (filtered ? "Showing 2 of 6   •   Overall average 91.5 ms" :
                                                       "Showing 6 of 6   •   Overall average 91.5 ms") &&
            rows.size() == (filtered ? 2 : 6) && rows.front()[0] == (filtered ? "10:04" : "10:00") &&
            report.find("plot")->text.find(filtered ? "[156,124]" : "[48,124,62,78,156,81]") != std::string::npos,
            "local filter updates stats, chart and table in sync");
  }
  auto* toggle = raw.result_field("showRows");
  require(raw.result_field("rows") == report_table &&
          table->handle_event(Event::mouse_down(middle - 48, header_y), *report_table) &&
          table->handle_event(Event::mouse_up(middle - 48, header_y), *report_table),
          "filtering keeps the user's column width");
  require(toggle && !toggle->widget_as<CheckboxWidget>()->is_disabled(), "report toggle available");
  second_box.set_focus(toggle);
  for (bool show : {false, true}) {
    auto key = Event::key_down(KeyCode::Space);
    second_box.dispatch_event(key);
    raw.tick(0.01);
    second_box.update_time(10);
    second_box.update();
    raw.after_layout();
    require(second_box.focused_element() == toggle, "keep keyboard focus when toggling the table");
    require(bool(raw.result_field("rows")) == show && raw.report().find("plot") &&
            (!show || raw.report().find("rows")->rows.size() == 6), "toggle preserves streamed data");
  }
  auto press = [&](Element* target, KeyCode code) {
    second_box.set_focus(target);
    auto key = Event::key_down(code);
    second_box.dispatch_event(key);
    raw.tick(0.3);
    second_box.update_time(300);
    second_box.update();
    raw.after_layout();
  };
  auto* live = raw.result_field("live");
  require(live && raw.report().requests.empty(), "live queries are opt-in");
  press(live, KeyCode::Space);
  const auto live_revision = raw.report().revision();
  require(raw.next_wake() && raw.report().requests.size() == 1 && raw.report().requests.front().has_result &&
          raw.report().find("rows")->rows.front()[0] == "10:01" &&
          raw.report().find("rows")->rows.back()[1] == "104 ms" &&
          raw.report().find("stats")->text == "Showing 6 of 6   •   Overall average 100.8 ms" &&
          raw.report().find("plot")->text.find("[124,62,78,156,81,104]") != std::string::npos,
          "local query and host formatter update the dashboard together");
  raw.tick(1.9);
  require(raw.report().revision() == live_revision, "no redraw before deadline");
  raw.tick(0.11);
  second_box.update_time(2010);
  second_box.update();
  raw.after_layout();
  require(raw.report().revision() == live_revision + 1 && raw.result_field("plot") == chart &&
          second_box.focused_element() == live && raw.result_field("live") == live &&
          raw.report().find("rows")->rows.front()[0] == "10:02" &&
          raw.report().find("plot")->text.find("[62,78,156,81,104,66]") != std::string::npos,
          "refresh retains focus and the native chart");
  press(live, KeyCode::Space);
  const auto off = raw.report().revision();
  raw.tick(20);
  require(!raw.next_wake() && raw.report().requests.empty() && raw.report().revision() == off &&
          raw.report().find("rows")->rows.front()[1] == "48 ms", "disable timer and restore original data");
  press(high, KeyCode::Space);
  auto* edit = second_box.get_by_id("editReport");
  auto* review = second_box.get_by_id("summary")->widget_as<LabelWidget>();
  auto* accept = second_box.get_by_id("confirm");
  auto* reject = second_box.get_by_id("reject");
  auto* peak = raw.result_field("peak");
  press(peak, KeyCode::Enter);
  require(raw.report().pending_effect && raw.report().pending_effect->event_type == "FindPeak" &&
          raw.report().pending_effect->params.at("samples").size() == 2 &&
          raw.report().pending_effect->params.at("samples")[0].at("ms").get<int>() == 156 &&
          review->text() == "API  /  2 samples  /  ≥ average" && !accept->widget_as<ButtonWidget>()->is_disabled() &&
          high->widget_as<CheckboxWidget>()->is_disabled() && edit->widget_as<ButtonWidget>()->is_disabled() &&
          raw.field("filter")->widget_as<ButtonWidget>()->is_disabled() && !raw.next_wake() &&
          second_box.focused_element() == reject,
          "review freezes the exact filtered sample set and serializes confirmations");
  press(reject, KeyCode::Enter);
  require(!raw.report().pending_effect && review->text() == "No request pending" && second_box.focused_element() == peak &&
          !peak->widget_as<ButtonWidget>()->is_disabled() && !raw.field("filter")->widget_as<ButtonWidget>()->is_disabled(),
          "rejecting an OpenUI action restores the filter and report");
  const float px = peak->absolute_x() + peak->width() / 2, py = peak->absolute_y() + peak->height() / 2;
  auto down = Event::mouse_down(px, py);
  auto up = Event::mouse_up(px, py);
  second_box.dispatch_event(down);
  second_box.dispatch_event(up);
  raw.tick(0.3);
  second_box.update_time(300);
  second_box.update();
  raw.after_layout();
  require(raw.report().pending_effect && raw.result_field("plot") == chart, "mouse review on a retained report");
  press(accept, KeyCode::Enter);
  require(!raw.report().pending_effect && review->text() == "API peak   156 ms at 10:04" &&
          second_box.focused_element() == peak && raw.report().find("rows")->rows.size() == 2 &&
          !save->widget_as<ButtonWidget>()->is_disabled(),
          "the local receiver reads only the approved event");
  press(raw.field("filter"), KeyCode::Enter);
  require(peak->widget_as<ButtonWidget>()->is_disabled() && review->text() == "api  /  All samples",
          "pending sidebar review excludes the generated button");
  press(reject, KeyCode::Enter);
  require(!peak->widget_as<ButtonWidget>()->is_disabled(), "grant restored on the same revision");
  const auto revision = raw.report().revision();
  press(edit, KeyCode::Enter);
  require(!raw.result_field("range") && raw.report().revision() == revision &&
          peak->widget_as<ButtonWidget>()->is_disabled() && save->widget_as<ButtonWidget>()->is_disabled(),
          "edit waits for the last assignment");
  raw.tick(0.5);
  second_box.update();
  raw.after_layout();
  require(raw.report().generation() == generation && raw.report().revision() == revision + 1 &&
          edit->text() == "Remove latency range" &&
          raw.report().find("range") && raw.report().find("range")->text == "Latency range   124–156 ms" &&
          raw.result_field("plot") == chart && raw.result_field("high") == high, "incremental report edit");
  press(save, KeyCode::Enter);
  require(!restore->widget_as<ButtonWidget>()->is_disabled(), "saved report available");
  press(high, KeyCode::Space);
  require(raw.report().find("rows")->rows.size() == 6 &&
          raw.report().find("range")->text == "Latency range   48–156 ms", "new field stays reactive");
  press(edit, KeyCode::Enter);
  raw.tick(0.5);
  second_box.update();
  raw.after_layout();
  require(!raw.result_field("range") && raw.result_field("plot") == chart &&
          edit->text() == "Add latency range", "remove one report field");
  press(restore, KeyCode::Enter);
  require(raw.report().generation() != generation && raw.report().find("rows")->rows.size() == 2 &&
          raw.report().find("range") && raw.report().find("range")->text == "Latency range   124–156 ms" &&
          raw.result_field("high")->widget_as<CheckboxWidget>()->is_checked() &&
          raw.report().find("plot")->text.find("[156,124]") != std::string::npos &&
          has_attribute(*raw.result_field("plot"), "data-chart-state", "completed"), "restored dashboard");
  press(raw.result_field("high"), KeyCode::Space);
  require(raw.report().find("rows")->rows.size() == 6, "restored report stays editable");
  press(edit, KeyCode::Enter);
  press(raw.result_field("high"), KeyCode::Space);
  raw.tick(0.3);
  require(raw.result_field("range") && raw.report().find("rows")->rows.size() == 2 &&
          !edit->widget_as<ButtonWidget>()->is_disabled() &&
          second_box.get_by_id("historyStatus")->widget_as<LabelWidget>()->text() == "Report changed. Try again.",
          "editing a filter during a patch preserves the new selection");
  press(raw.result_field("live"), KeyCode::Space);
  const auto before_edit = raw.report().revision();
  raw.tick(1.5);
  press(edit, KeyCode::Enter);
  raw.tick(0.3);
  require(raw.report().revision() == before_edit, "defer due polls while receiving an edit");
  raw.tick(0.3);
  require(!raw.report().find("range") && raw.report().revision() == before_edit + 2 &&
          raw.report().find("rows")->rows.front()[1] == "156 ms" &&
          raw.report().find("plot")->text.find("[156,122,104]") != std::string::npos,
          "apply the edit then poll with the current filter");
  press(save, KeyCode::Enter);
  const auto saved_generation = raw.report().generation();
  press(raw.result_field("live"), KeyCode::Space);
  press(restore, KeyCode::Enter);
  require(raw.report().generation() != saved_generation &&
          raw.result_field("live")->widget_as<CheckboxWidget>()->is_checked() &&
          raw.report().requests.size() == 1 && raw.report().requests.front().has_result &&
          raw.report().find("plot")->text.find("[131,122,104]") != std::string::npos,
          "restored live report performs a fresh read");
  press(raw.result_field("peak"), KeyCode::Enter);
  const auto paused = raw.report().revision();
  raw.tick(10);
  require(raw.report().pending_effect && !raw.next_wake() && raw.report().revision() == paused &&
          raw.report().pending_effect->params.at("samples").size() == 3 &&
          review->text() == "API  /  3 samples  /  ≥ average", "user review suspends live refresh");
  press(accept, KeyCode::Enter);
  require(raw.next_wake() && raw.report().revision() == paused + 3 && !raw.report().pending_effect &&
          review->text() == "API peak   131 ms at 10:10", "approve frozen values before the next read");
  raw.field("service")->widget_as<SelectWidget>()->set_selected_index(1);
  press(raw.field("filter"), KeyCode::Enter);
  press(accept, KeyCode::Enter);
  for (int i = 0; i < 6; ++i) raw.tick(0.3);
  second_box.update_time(1800);
  second_box.update();
  raw.after_layout();
  press(raw.result_field("peak"), KeyCode::Enter);
  press(accept, KeyCode::Enter);
  require(review->text() == "Worker peak   173 ms at 10:03", "fresh generation authorizes only its own samples");
  second_box.set_viewport(320, 740);
  second_box.update();
  raw.after_layout();
  press(raw.result_field("peak"), KeyCode::Enter);
  auto* panel = second_box.get_by_id("review");
  require(second_box.focused_element() == reject && panel->absolute_y() >= 0 &&
          panel->absolute_y() + panel->height() <= 740, "narrow viewport reveals the complete review");
  press(accept, KeyCode::Enter);
  require(second_box.focused_element() == second_box.get_by_id("summary") &&
          panel->absolute_y() >= 0 && panel->absolute_y() + panel->height() <= 740,
          "narrow viewport keeps the approved result visible");
  press(raw.result_field("peak"), KeyCode::Enter);
  press(reject, KeyCode::Enter);
  require(second_box.focused_element() == raw.result_field("peak") &&
          raw.result_field("peak")->absolute_y() + raw.result_field("peak")->height() <= 740,
          "narrow viewport returns to the report after cancel");
  return 0;
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 1;
}
