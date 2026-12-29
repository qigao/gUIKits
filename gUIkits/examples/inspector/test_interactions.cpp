#include "application.hpp"
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/event.h>

namespace inspector {
namespace {

void verify_interactions(gUIkits::GCanvasWindowHost &host, InspectorApp &app, v::ViewMount &mount) {
  using gUIkits::Event;
  using gUIkits::KeyCode;
  auto &box = host.application().box();

  const auto require = [](bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
  };
  const auto flush_and_pump = [&]() {
    mount.flush_if_dirty();
    require(static_cast<bool>(host.pump_once(0)), "gUIkits frame failed");
  };
  const auto send = [&](Event ev) {
    require(static_cast<bool>(host.application().dispatch_event(ev)), "Event dispatch failed");
  };
  const auto click_id = [&](const std::string &id) {
    flush_and_pump();
    auto *elem = box.get_by_id(id);
    require(elem != nullptr, ("Missing element: " + id).c_str());
    const float x = elem->absolute_x() + elem->width() * 0.5f;
    const float y = elem->absolute_y() + elem->height() * 0.5f;
    send(Event::mouse_move(x, y));
    send(Event::mouse_down(x, y));
    send(Event::mouse_up(x, y));
  };

  const auto event_window_count = [&]() -> std::size_t {
    auto *list = box.get_by_id("event-list");
    require(list != nullptr && list->child_count() == 3,
            "Virtualized event-list must contain [top_spacer, window, bottom_spacer]");
    return list->child_at(1)->child_count();
  };

  // 1. Initial mount & viewport geometry verification.
  flush_and_pump();
  auto *sidebar = box.get_by_id("sidebar");
  auto *stream = box.get_by_id("stream-pane");
  auto *inspector = box.get_by_id("inspector-pane");
  require(sidebar && stream && inspector, "3-pane Mode B workspace did not mount");
  require(inspector->absolute_x() + inspector->width() <= box.viewport_width() + 1.0f,
          "Inspector pane extended past viewport right edge");
  require(event_window_count() == 6,
          "Expected 6 initial keyed telemetry events");

  // 2. Live search filtering preserves #search-input pointer, focus, and caret!
  auto *search_before = box.get_by_id("search-input");
  require(search_before != nullptr, "Missing search input");
  click_id("search-input");
  send(Event::text_input("Vulkan"));
  const auto filter_stats = mount.flush_if_dirty();
  require(filter_stats.has_value() && filter_stats->created == 0 && filter_stats->reused > 0,
          "Search filter should reuse existing nodes with zero creations");
  require(box.get_by_id("search-input") == search_before,
          "Search input Element identity was not preserved across reconcile");
  require(box.focused_element() == search_before,
          "Search input lost focus across Mode B reconciliation");
  auto *search_widget = search_before->widget_as<gUIkits::InputWidget>();
  require(search_widget && search_widget->cursor_pos() == 6,
          "Search input caret position was not preserved");
  require(event_window_count() == 1,
          "Expected 1 event matching 'Vulkan'");

  // 3. Clear search and sort by duration -> keyed reorder with zero creations.
  search_widget->set_text("");
  app.search_query.clear();
  mount.mark_dirty();
  flush_and_pump();
  require(event_window_count() == 6,
          "Clearing search did not restore all 6 events");

  auto *sort_dd = box.get_by_id("sort-dd")->widget_as<gUIkits::DropdownWidget>();
  require(sort_dd != nullptr, "Missing sort dropdown");
  app.sort_mode = "duration";
  mount.mark_dirty();
  const auto sort_stats = mount.flush_if_dirty();
  require(sort_stats.has_value() && sort_stats->created == 0 && sort_stats->reused >= 6,
          "Re-sorting events should reuse all keyed rows");
  require(sort_dd->selected_value() == "duration", "Sort dropdown did not sync reconciled value");

  // 4. Re-entrant-safe deferred dismissal from inside a row button click.
  const std::string target_dismiss = app.events.back().id;
  click_id("del-" + target_dismiss);
  require(mount.is_dirty(), "Dismiss click did not schedule deferred reconcile");
  const auto dismiss_stats = mount.flush_if_dirty();
  require(dismiss_stats.has_value() && dismiss_stats->retired == 1,
          "Dismiss flush did not retire exactly 1 keyed row");
  require(event_window_count() == 5,
          "Event count did not drop to 5 after dismissal");

  // 5. Conditional `.when(over_budget, ...)` warning banner mounts & unmounts cleanly.
  require(box.query_selector("#budget-warning") == nullptr,
          "Budget warning should not be mounted while within budget");
  auto *slider = box.get_by_id("prop-budget")->widget_as<gUIkits::SliderWidget>();
  require(slider != nullptr, "Missing budget slider");
  app.subsystems[0].budget_ms = 5.0f; // below actual_ms 7.4f
  mount.mark_dirty();
  flush_and_pump();
  auto *warn_elem = box.query_selector("#budget-warning");
  require(warn_elem != nullptr && warn_elem->parent_elem() != nullptr,
          "Conditional budget warning banner did not mount when over budget");
  app.subsystems[0].budget_ms = 14.0f;
  mount.mark_dirty();
  flush_and_pump();
  require(box.query_selector("#budget-warning") == nullptr && warn_elem->parent_elem() == nullptr,
          "Conditional budget warning banner did not retire when back in budget");

  // 6. Checkbox toggle + property input rename & submit.
  click_id("prop-enabled");
  flush_and_pump();
  require(!app.subsystems[0].enabled && box.get_by_id("sub-render")->has_class("disabled"),
          "Checkbox toggle did not update subsystem disabled class");

  click_id("prop-name");
  send(Event::key_down(KeyCode::A, static_cast<int>(gUIkits::KeyMod::Control)));
  send(Event::text_input("Vulkan Frame Graph v2"));
  send(Event::key_down(KeyCode::Enter));
  flush_and_pump();
  require(app.submitted_renames == 1, "Property input Enter did not trigger Mode B on_submit");
  require(box.get_by_id("sub-name-render")->text() == "Vulkan Frame Graph v2",
          "Subsystem rename did not propagate to sidebar");

  // 7. Emit Sample recycles the retained slot back into the virtual window cleanly!
  click_id("emit-btn");
  const auto emit_stats = mount.flush_if_dirty();
  require(emit_stats.has_value() && emit_stats->created == 0 && emit_stats->reused > 0,
          "Emit Sample should recycle the previously retired virtual slot with 0 creations");
  require(event_window_count() == 6,
          "Event list did not grow to 6 after emitting sample");

  // 8. 15,000-row virtualization stress test: bounded O(window) DOM + zero allocs on scroll!
  click_id("stress-btn");
  flush_and_pump();
  require(app.events.size() == 15000, "Load 15k did not populate 15,000 events");
  const std::size_t window_rows = event_window_count();
  require(window_rows >= 8 && window_rows <= 24,
          "Virtualized 15k list did not bound mounted row count to visible window");
  auto *event_scroll = box.get_by_id("event-list");
  require(event_scroll->max_scroll_y() > 900000.0f,
          "Virtualized 15k list did not compute full 15k scroll content height");

  // Scroll deep into the 15,000-row stream (offset 400,000px ~ row 6,060)
  // First warm the full overscan pool once, then verify deep scrolling creates 0 elements!
  require(event_scroll->set_scroll_offset(0.0f, 200000.0f), "First deep scroll failed");
  require(mount.is_dirty(), "on_scroll did not schedule virtual window update");
  flush_and_pump();
  const std::size_t owned_after_warm = box.owned_element_count();

  require(event_scroll->set_scroll_offset(0.0f, 400000.0f), "Second deep scroll failed");
  const auto scroll_stats = mount.flush_if_dirty();
  require(scroll_stats.has_value() && scroll_stats->created == 0,
          "Deep scroll through 15k rows should recycle existing slot elements with 0 creations");
  flush_and_pump();
  require(box.owned_element_count() == owned_after_warm,
          "Deep scroll grew Box owned element count instead of recycling virtual slots");
  require(event_scroll->child_at(0)->height() > 390000.0f,
          "Leading virtual spacer did not track 400,000px scroll offset");
}

} // namespace
} // namespace inspector

int main(int, char **argv) {
  try {
    inspector::with_application(argv[0], 1240, 760, false,
      [](auto &host, auto &app, auto &mount) {
      verify_interactions(host, app, mount);
      const auto closed = host.request_close();
      const auto pumped = host.pump_once(0);
      if (!closed || !pumped) {
        throw std::runtime_error("gUIkits inspector shutdown failed");
      }
      std::cout << "gUIkits Mode B inspector keyed reconciliation, focus preservation, deferred dismissal, and conditional views passed\n";
      });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Inspector tests: " << error.what() << '\n';
    return 1;
  }
}
