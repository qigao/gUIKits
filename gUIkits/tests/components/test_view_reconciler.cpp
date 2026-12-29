#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/registry.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/event.h>
#include <gUIkits/style_program.h>
#include <gUIkits/style_property.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/ui_xml.h>
#include <gUIkits/view.h>
#include <tinytest.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace gUIkits::view;
} // namespace

spec("gUIkits Mode B fluent ViewReconciler mounts and diffs over Box") {
  it("mounts fluent views, reconciles minimal diffs, and preserves keyed focus and caret") {
    gUIkits::Box box(nullptr);
    box.set_viewport(640.0f, 480.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("shell")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"width", "640px"},
          {"height", "480px"},
      });
      layer.rule({cls("row")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"gap", "8px"},
      });
      return layer;
    }()));

    struct State {
      std::string query = "hello";
      bool reversed = false;
      bool enabled = true;
      float volume = 40.0f;
      std::string layout = "left";
      int clicks = 0;
      std::vector<std::string> changes;
      std::vector<std::string> submits;
      std::vector<bool> toggles;
      std::vector<float> sliders;
    } state;

    auto render = [&]() -> ViewNode {
      std::vector<ViewNode> items;
      auto first = input()
                       .key("search")
                       .id("search-box")
                       .placeholder("Search...")
                       .value(state.query)
                       .on_change([&](const std::string &v) {
                         state.query = v;
                         state.changes.push_back(v);
                       })
                       .on_submit([&](const std::string &v) { state.submits.push_back(v); });
      auto second = button("Run")
                        .key("run")
                        .id("run-btn")
                        .classes("primary")
                        .attr("data-role", "action")
                        .var("accent", "#2563eb")
                        .on_click([&]() { ++state.clicks; });
      if (state.reversed) {
        items.push_back(std::move(second));
        items.push_back(std::move(first));
      } else {
        items.push_back(std::move(first));
        items.push_back(std::move(second));
      }

      return div()
          .id("shell")
          .classes("shell")
          .child(label("Inspector").id("heading"))
          .child(div().key("toolbar").classes("row").children(std::move(items)))
          .child(checkbox("Enabled", state.enabled)
                     .key("chk")
                     .id("chk-enabled")
                     .on_toggle([&](bool v) {
                       state.enabled = v;
                       state.toggles.push_back(v);
                     }))
          .child(slider(0.0f, 100.0f, state.volume, 1.0f)
                     .key("vol")
                     .id("vol-slider")
                     .on_number_change([&](float v) {
                       state.volume = v;
                       state.sliders.push_back(v);
                     }))
          .child(dropdown("Arrange")
                     .key("dd")
                     .id("layout-dd")
                     .option("Align left", "left")
                     .option("Align right", "right")
                     .value(state.layout)
                     .on_change([&](const std::string &v) {
                       state.layout = v;
                       state.changes.push_back("dd:" + v);
                     }));
    };

    ViewReconciler reconciler(box);
    const auto first_pass = reconciler.reconcile(render());
    check_not_null(first_pass.root);
    check(box.root() == first_pass.root);
    check(first_pass.created >= 6);
    check_equal(first_pass.reused, std::size_t{0});

    // Programmatic initial mount must NOT spuriously trigger change callbacks.
    check(state.changes.empty());
    check(state.toggles.empty());
    check(state.sliders.empty());

    auto *search_elem = box.get_by_id("search-box");
    auto *btn_elem = box.get_by_id("run-btn");
    auto *dd_elem = box.get_by_id("layout-dd");
    check_not_null(search_elem);
    check_not_null(btn_elem);
    check_not_null(dd_elem);
    if (!search_elem || !btn_elem || !dd_elem) return;

    auto *search_widget = dynamic_cast<gUIkits::InputWidget *>(search_elem->widget);
    auto *dd_widget = dynamic_cast<gUIkits::DropdownWidget *>(dd_elem->widget);
    check_not_null(search_widget);
    check_not_null(dd_widget);
    if (!search_widget || !dd_widget) return;
    check_equal(search_widget->text(), "hello");
    check_equal(dd_widget->options().size(), std::size_t{2});
    check_equal(dd_widget->selected_value(), "left");

    // Re-rendering identical tree reports zero updates and reuses every node.
    const auto noop_pass = reconciler.reconcile(render());
    check_equal(noop_pass.created, std::size_t{0});
    check_equal(noop_pass.updated, std::size_t{0});
    check(noop_pass.reused >= 6);

    // Focus the search box and move caret to index 3, then reorder siblings!
    box.update();
    box.set_focus(search_elem);
    search_widget->set_cursor_pos(3);
    state.reversed = true;
    const auto reorder_pass = reconciler.reconcile(render());
    check_equal(reorder_pass.created, std::size_t{0});
    check(reorder_pass.moved > 0);
    check(box.get_by_id("search-box") == search_elem);
    check(box.get_by_id("run-btn") == btn_elem);
    check(box.focused_element() == search_elem);
    check_equal(search_widget->cursor_pos(), std::size_t{3});

    // Real user events invoke Mode B callbacks cleanly.
    auto typed = gUIkits::Event::text_input("X");
    box.dispatch_event(typed);
    check_equal(state.query, "helXlo");
    check_equal(state.changes.size(), std::size_t{1});

    auto enter = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
    box.dispatch_event(enter);
    check_equal(state.submits.size(), std::size_t{1});
    check_equal(state.submits.front(), "helXlo");

    // Programmatic state updates via reconcile() stay silent (no callback re-entry).
    state.enabled = false;
    state.volume = 75.0f;
    state.layout = "right";
    const auto update_pass = reconciler.reconcile(render());
    check(update_pass.updated >= 3);
    check(state.toggles.empty());
    check(state.sliders.empty());
    check_equal(dd_widget->selected_value(), "right");
    check_false(dynamic_cast<gUIkits::CheckboxWidget *>(box.get_by_id("chk-enabled")->widget)
                    ->is_checked());
  }

  it("supports hybrid Mode A XML host with Mode B keyed children and cleans up removed attrs/vars") {
    const auto registry = gUIkits::components::standard_registry();
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"Hybrid\"><main id=\"shell\"><div id=\"inspector-host\"/></main></ui>",
        registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    gUIkits::Box box(nullptr);
    const auto mounted =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;

    auto *host = box.get_by_id("inspector-host");
    check_not_null(host);
    if (!host) return;

    ViewReconciler inspector(box, *host);
    std::vector<ViewNode> first_items;
    first_items.push_back(div()
                              .key("row-1")
                              .id("row-1")
                              .attr("data-status", "active")
                              .var("tint", "#10b981")
                              .style_number(gUIkits::RegisteredStylePropertyId::Opacity, 0.5)
                              .text("Row 1"));
    first_items.push_back(badge("New").key("row-2").id("row-2"));

    const auto r1 = inspector.reconcile_children(first_items);
    check_equal(r1.created, std::size_t{2});
    check_equal(host->child_count(), std::size_t{2});

    auto *row1 = box.get_by_id("row-1");
    check_not_null(row1);
    check_not_null(row1->attribute("data-status"));
    check_not_null(row1->custom_property("--tint"));
    check_not_null(row1->registered_style_number(gUIkits::RegisteredStylePropertyId::Opacity));

    // Remove row-2, drop attr/var/style_number from row-1.
    std::vector<ViewNode> second_items;
    second_items.push_back(div().key("row-1").id("row-1").text("Row 1 updated"));
    const auto r2 = inspector.reconcile_children(second_items);
    check_equal(r2.reused, std::size_t{1});
    check_equal(r2.retired, std::size_t{1});
    check_equal(host->child_count(), std::size_t{1});
    check(box.get_by_id("row-1") == row1);
    check_equal(row1->text(), "Row 1 updated");
    check_null(row1->attribute("data-status"));
    check_null(row1->custom_property("--tint"));
    check_null(row1->registered_style_number(gUIkits::RegisteredStylePropertyId::Opacity));
  }

  it("fails closed on empty tags, duplicate keys, and bounded limits") {
    gUIkits::Box box(nullptr);
    ViewReconcileLimits limits;
    limits.max_nodes = 3;
    limits.max_depth = 2;
    ViewReconciler reconciler(box, limits);

    bool threw_empty_tag = false;
    try {
      reconciler.reconcile(element(""));
    } catch (const std::invalid_argument &) {
      threw_empty_tag = true;
    }
    check_true(threw_empty_tag);

    bool threw_node_limit = false;
    try {
      reconciler.reconcile(div().child(span()).child(span()).child(span()));
    } catch (const std::invalid_argument &) {
      threw_node_limit = true;
    }
    check_true(threw_node_limit);

    bool threw_depth_limit = false;
    try {
      reconciler.reconcile(div().child(div().child(span())));
    } catch (const std::invalid_argument &) {
      threw_depth_limit = true;
    }
    check_true(threw_depth_limit);

    bool threw_dup_key = false;
    try {
      reconciler.reconcile(div().child(span().key("same")).child(span().key("same")));
    } catch (const std::invalid_argument &) {
      threw_dup_key = true;
    }
    check_true(threw_dup_key);

    bool threw_leaf_children = false;
    try {
      reconciler.reconcile(div().child(button("Leaf").child(span().text("bad"))));
    } catch (const std::invalid_argument &) {
      threw_leaf_children = true;
    }
    check_true(threw_leaf_children);
  }

  it("supports ViewMount deferred reconciliation, class_if, each, pressable, and tabs") {
    gUIkits::Box box(nullptr);
    box.set_viewport(640.0f, 480.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"width", "640px"},
          {"height", "480px"},
          {"gap", "8px"},
      });
      layer.rule({cls("row")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"height", "32px"},
          {"gap", "8px"},
      });
      layer.rule({classes({"row", "active"})}).set("background-color", "#1e293b");
      layer.rule({tag("tabs")}).set("height", "36px");
      return layer;
    }()));

    struct Row {
      std::string id;
      std::string title;
    };
    struct Model {
      std::string active_tab = "events";
      std::string selected_id = "r1";
      std::vector<Row> rows{{"r1", "Render Pass"}, {"r2", "Layout Sync"}, {"r3", "Audio Mix"}};
    } model;

    std::unique_ptr<ViewMount> mount;
    mount = std::make_unique<ViewMount>(box, [&]() -> ViewNode {
      return div()
          .id("root")
          .child(tabs()
                     .key("nav-tabs")
                     .id("nav-tabs")
                     .tab("events", "Events")
                     .tab("metrics", "Metrics")
                     .value(model.active_tab)
                     .on_change([&](const std::string &id) {
                       model.active_tab = id;
                       mount->mark_dirty();
                     }))
          .child(div().key("list").id("list").each(model.rows, [&](const Row &row) {
            const std::string row_id = row.id;
            return pressable()
                .key(row_id)
                .id("row-" + row_id)
                .classes("row")
                .class_if("active", model.selected_id == row_id)
                .on_click([&, row_id]() {
                  model.selected_id = row_id;
                  mount->mark_dirty();
                })
                .child(span().text(row.title))
                .child(button("Dismiss")
                           .key("del-" + row_id)
                           .id("del-" + row_id)
                           .on_click([&, row_id]() {
                             model.rows.erase(
                                 std::remove_if(model.rows.begin(), model.rows.end(),
                                                [&](const Row &r) { return r.id == row_id; }),
                                 model.rows.end());
                             mount->mark_dirty();
                           }));
          }));
    });

    check_true(mount->is_dirty());
    const auto initial = mount->flush_if_dirty();
    check_true(initial.has_value());
    check_false(mount->is_dirty());
    check_equal(mount->render_count(), std::uint64_t{1});
    check_false(mount->flush_if_dirty().has_value());

    auto *tabs_elem = box.get_by_id("nav-tabs");
    check_not_null(tabs_elem);
    auto *tabs_widget = dynamic_cast<gUIkits::TabsWidget *>(tabs_elem->widget);
    check_not_null(tabs_widget);
    check_equal(tabs_widget->tabs().size(), std::size_t{2});
    check_equal(tabs_widget->active_id(), "events");

    auto *row1 = box.get_by_id("row-r1");
    auto *row2 = box.get_by_id("row-r2");
    check_not_null(row1);
    check_not_null(row2);
    check_true(row1->has_class("active"));
    check_false(row2->has_class("active"));

    // Click dismiss on r2: deferred mark_dirty keeps r2 alive until flush_if_dirty().
    auto *del2 = box.get_by_id("del-r2");
    check_not_null(del2);
    check_true(static_cast<bool>(del2->click_callback()));
    del2->click_callback()();
    check_true(mount->is_dirty());
    check_equal(box.get_by_id("list")->child_count(), std::size_t{3});

    const auto after_delete = mount->flush_if_dirty();
    check_true(after_delete.has_value());
    check_equal(after_delete->created, std::size_t{0});
    check_equal(after_delete->retired, std::size_t{1});
    check_equal(box.get_by_id("list")->child_count(), std::size_t{2});
    check(box.get_by_id("row-r1") == row1);
  }

  it("virtualizes 15,000-row Mode B virtual_list streams with zero element growth on scroll") {
    gUIkits::Box box(nullptr);
    box.set_viewport(480.0f, 320.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("vroot")}).set({
          {"width", "480px"},
          {"height", "320px"},
          {"display", "flex"},
          {"flex-direction", "column"},
      });
      layer.rule({id("vlist")}).set({
          {"width", "480px"},
          {"height", "320px"},
          {"overflow-y", "auto"},
          {"display", "flex"},
          {"flex-direction", "column"},
      });
      layer.rule({cls("vrow")}).set({
          {"width", "100%"},
          {"height", "32px"},
          {"flex-shrink", "0"},
      });
      return layer;
    }()));

    std::vector<std::string> items;
    items.reserve(15000);
    for (std::size_t i = 0; i < 15000; ++i) {
      items.push_back("Entry #" + std::to_string(i));
    }
    float scroll_y = 0.0f;
    std::unique_ptr<ViewMount> mount;
    mount = std::make_unique<ViewMount>(box, [&]() -> ViewNode {
      return div().id("vroot").child(
          virtual_list("vlist", items,
                       VirtualListConfig{32.0f, 4.0f, 3, scroll_y, 320.0f},
                       [](const std::string &title, std::size_t idx) {
                         return div()
                             .classes("vrow")
                             .attr("data-index", std::to_string(idx))
                             .text(title);
                       })
              .id("vlist")
              .on_scroll([&](float, float sy) {
                scroll_y = sy;
                mount->mark_dirty();
              }));
    });

    mount->flush_if_dirty();
    box.update();
    auto *vlist = box.get_by_id("vlist");
    check_not_null(vlist);
    if (!vlist) return;
    check_equal(vlist->child_count(), std::size_t{3});
    check(vlist->max_scroll_y() > 530000.0f);

    // Warm full overscan pool once, then verify deep scroll creates 0 new Box elements!
    check(vlist->set_scroll_offset(0.0f, 180000.0f));
    check_true(mount->is_dirty());
    mount->flush_if_dirty();
    box.update();
    const std::size_t owned_warm = box.owned_element_count();
    check(owned_warm < 40);

    check(vlist->set_scroll_offset(0.0f, 360000.0f));
    const auto stats = mount->flush_if_dirty();
    check_true(stats.has_value());
    check_equal(stats->created, std::size_t{0});
    box.update();
    check_equal(box.owned_element_count(), owned_warm);
    auto *window = vlist->child_at(1);
    check_equal(*window->child_at(0)->attribute("data-index"), "9997");
    check_equal(window->child_at(0)->text(), "Entry #9997");
  }
}
