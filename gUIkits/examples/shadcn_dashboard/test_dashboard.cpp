#include "dashboard.h"

#include <gUIkits/render_command.h>
#include <gUIkits/render_manager.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/table_widget.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

void require(bool condition, const std::string &message) {
  if (!condition) throw std::runtime_error(message);
}

void click(gUIkits::DesktopApplication &app, gUIkits::Element &el) {
  const float x = el.absolute_x() + el.width() * 0.5f;
  const float y = el.absolute_y() + el.height() * 0.5f;
  auto down = gUIkits::Event::mouse_down(x, y);
  auto up = gUIkits::Event::mouse_up(x, y);
  const auto r1 = app.dispatch_event(down);
  require(static_cast<bool>(r1), "mouse_down failed on " + el.element_id_text() + ": " + r1.error.message);
  const auto r2 = app.dispatch_event(up);
  require(static_cast<bool>(r2), "mouse_up failed on " + el.element_id_text() + ": " + r2.error.message);
}

void pump_until(gUIkits::GCanvasWindowHost &host, const std::function<bool()> &pred, int max_steps = 80) {
  for (int i = 0; i < max_steps; ++i) {
    shadcn_dashboard::check(host.pump_once(0.05));
    if (pred()) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  throw std::runtime_error("Timed out waiting for async dashboard condition");
}

gUIkits::RenderCommandList render_chart(gUIkits::Element &el) {
  gUIkits::RenderCommandList cmds(gUIkits::graphics::RendererCapabilities{});
  el.widget->emit_render_commands(el, cmds);
  return cmds;
}

} // namespace

int main(int, char **argv) {
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path();
    auto host = shadcn_dashboard::open(assets, 1280, 820, false);
    auto &app = host->application();
    auto &box = app.box();
    shadcn_dashboard::check(host->pump_once(0.0));

    // 1. Initial Overview layout: KPI cards, charts, orders table visible
    auto *root = box.get_by_id("shadcn-dashboard");
    auto *revenue = box.get_by_id("chart-revenue");
    auto *channels = box.get_by_id("chart-channels");
    auto *table_el = box.get_by_id("orders-table");
    require(root && revenue && channels && table_el, "Missing core dashboard elements");
    require(revenue->is_visible() && revenue->width() > 200 && revenue->height() > 180,
            "Revenue chart did not lay out");
    require(channels->is_visible() && channels->width() > 160 && channels->height() > 180,
            "Channel donut chart did not lay out");
    auto *summary = box.get_by_id("orders-summary");
    require(summary && summary->text() == "Showing 8 of 8 orders",
            "Orders table should start with 8 rows");

    // 2. Search filter narrows orders table live via real user text input
    auto *search_el = box.get_by_id("order-search");
    require(search_el != nullptr, "Missing order search input");
    box.set_focus(search_el);
    auto typing = gUIkits::Event::text_input("Northwind");
    require(static_cast<bool>(app.dispatch_event(typing)), "Text input failed on order-search");
    shadcn_dashboard::check(host->pump_once(0.0));
    require(summary->text() == "Showing 1 of 8 orders",
            "Search filter did not narrow orders table to 1 row (got: " + summary->text() + ")");
    for (int k = 0; k < 9; ++k) {
      auto bs = gUIkits::Event::key_down(gUIkits::KeyCode::Backspace);
      require(static_cast<bool>(app.dispatch_event(bs)), "Backspace failed on order-search");
    }
    shadcn_dashboard::check(host->pump_once(0.0));
    require(summary->text() == "Showing 8 of 8 orders",
            "Clearing search did not restore all 8 rows (got: " + summary->text() + ")");

    // 3. Dark / Light theme toggle updates shadcn-ui .dark class
    auto *theme_btn = box.get_by_id("btn-theme");
    require(!root->has_class("dark"), "Dashboard should start in light theme");
    click(app, *theme_btn);
    shadcn_dashboard::check(host->pump_once(0.0));
    require(root->has_class("dark"), "Dark theme toggle did not activate .dark class");
    click(app, *theme_btn);
    shadcn_dashboard::check(host->pump_once(0.0));
    require(!root->has_class("dark"), "Theme toggle did not return to light theme");

    // 4. Time range switch + Toad chart.data/1 async refresh & morph
    for (int f = 0; f < 8; ++f) shadcn_dashboard::check(host->pump_once(0.05));
    const auto before_rev = render_chart(*revenue).signature();
    const std::string before_run(box.bindings().inputs().string("chart_run"));
    click(app, *box.get_by_id("range-90d"));
    pump_until(*host, [&] {
      const auto *opt = revenue->attribute("data-chart-option");
      return opt && !opt->empty() && box.bindings().inputs().string("chart_run") != before_run;
    });
    shadcn_dashboard::check(host->pump_once(0.10));
    (void)render_chart(*revenue);
    (void)render_chart(*channels);
    const auto progress = revenue->widget->motion_progress().value_or(-1.0f);
    require(progress > 0 && progress < 1 && channels->widget->motion_progress() == progress,
            "Revenue and channel charts should share the refreshed Motion timeline");
    require(!revenue->widget->needs_frame_update(*revenue) && !channels->widget->needs_frame_update(*channels),
            "The dashboard should use only the style animation clock for reveals");
    for (int f = 0; f < 10; ++f) shadcn_dashboard::check(host->pump_once(0.05));
    require(render_chart(*revenue).signature() != before_rev, "Revenue chart did not update on 90D refresh");
    require(revenue->widget->motion_progress() == 1.0f, "Revenue animation did not finish");
    require(box.bindings().inputs().string("kpi_revenue") == "$418,900", "KPI revenue did not switch to 90D");

    // 5. Switch to Global Map and switch to native ECharts-GL 3D (map3D + geo3D)
    click(app, *box.get_by_id("nav-regions"));
    shadcn_dashboard::check(host->pump_once(0.0));
    auto *geo = box.get_by_id("chart-geo");
    require(geo && geo->is_visible() && geo->width() > 300, "Global Map view did not appear");
    click(app, *box.get_by_id("btn-3d"));
    shadcn_dashboard::check(host->pump_once(0.0));
    const auto *geo_opt = geo->attribute("data-chart-option");
    require(geo_opt && geo_opt->find("map3D") != std::string::npos,
            "3D toggle did not switch Global Map to native ECharts-GL map3D");
    const auto geo_3d = render_chart(*geo);
    const bool has_3d_polys = std::any_of(geo_3d.commands().begin(), geo_3d.commands().end(),
        [](const auto &cmd) { return std::holds_alternative<gUIkits::FillPathCommand>(cmd); });
    require(has_3d_polys, "3D Global Map did not emit extruded polygons");

    // 6. Switch to Analytics view and verify native ECharts-GL 3D bar3D heatmap
    click(app, *box.get_by_id("nav-analytics"));
    shadcn_dashboard::check(host->pump_once(0.0));
    auto *heatmap = box.get_by_id("chart-heatmap");
    require(heatmap && heatmap->is_visible() && heatmap->width() > 200, "Analytics heatmap not visible");
    const auto *hm_opt = heatmap->attribute("data-chart-option");
    require(hm_opt && hm_opt->find("bar3D") != std::string::npos,
            "3D toggle did not switch Analytics heatmap to native ECharts-GL bar3D");
    const auto hm_3d = render_chart(*heatmap);
    require(std::any_of(hm_3d.commands().begin(), hm_3d.commands().end(),
            [](const auto &cmd) { return std::holds_alternative<gUIkits::FillPathCommand>(cmd); }),
            "3D Analytics heatmap did not emit 3D bars");

    shadcn_dashboard::check(host->request_close());
    shadcn_dashboard::check(host->pump_once(0.0));
    std::cout << "shadcn_dashboard test PASS (overview KPIs, search table, dark/light theme, Toad chart.data/1 refresh, 3D GeoJSON map & heatmap)\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "test_shadcn_dashboard failed: " << error.what() << '\n';
    return 1;
  }
}
