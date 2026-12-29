#include <gUIkits/components/registry.h>
#include "dashboard.h"

#include <gChart/chart_data_service.h>
#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/binding_runtime.h>
#include <gUIkits/service_registry.h>
#include <gUIkits/presets/shadcn.h>
#include <gUIkits/text_value_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/table_widget.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace shadcn_dashboard {
namespace {

using namespace gUIkits;
namespace fs = std::filesystem;

struct OrderRow {
  const char *id;
  const char *customer;
  const char *region;
  const char *plan;
  const char *amount;
  const char *status;
};

constexpr std::array<OrderRow, 8> kOrders{{
    {"INV-4092", "Northwind Labs", "North America", "Enterprise", "$12,400", "Paid"},
    {"INV-4091", "Kestrel Systems", "Europe", "Enterprise", "$9,800", "Paid"},
    {"INV-4090", "Solstice Bio", "Asia", "Pro Team", "$2,450", "Pending"},
    {"INV-4089", "Helios Robotics", "North America", "Enterprise", "$14,200", "Paid"},
    {"INV-4088", "Cinder Media", "South America", "Pro Team", "$1,890", "Paid"},
    {"INV-4087", "Vanguard Cloud", "Oceania", "Scale", "$6,400", "Pending"},
    {"INV-4086", "Lumen Analytics", "Europe", "Pro Team", "$2,100", "Refunded"},
    {"INV-4085", "Atlas Freight", "Africa", "Scale", "$5,320", "Paid"},
}};

struct GeoContinent {
  const char *name;
  double base;
  const char *geom;
};

constexpr std::array<GeoContinent, 6> kContinents{{
    {"North America", 84.0,
     R"({"type":"Polygon","coordinates":[[[-166,65],[-140,70],[-95,70],[-60,52],[-76,35],[-82,25],[-97,22],[-106,20],[-117,32],[-125,49],[-148,60],[-166,65]]]})"},
    {"South America", 47.0,
     R"({"type":"Polygon","coordinates":[[[-80,10],[-62,11],[-35,-6],[-42,-23],[-58,-38],[-68,-54],[-74,-45],[-71,-18],[-81,-4],[-80,10]]]})"},
    {"Europe", 73.0,
     R"({"type":"Polygon","coordinates":[[[-10,36],[4,43],[14,45],[28,41],[42,46],[52,66],[26,70],[5,61],[-8,49],[-10,36]]]})"},
    {"Africa", 52.0,
     R"({"type":"Polygon","coordinates":[[[-17,15],[-6,35],[11,37],[33,31],[43,12],[51,11],[40,-10],[33,-26],[18,-35],[12,-17],[9,4],[-8,5],[-17,15]]]})"},
    {"Asia", 96.0,
     R"({"type":"Polygon","coordinates":[[[36,41],[52,66],[95,73],[142,68],[162,60],[140,42],[122,31],[106,10],[96,17],[77,8],[66,25],[48,30],[36,41]]]})"},
    {"Oceania", 61.0,
     R"({"type":"Polygon","coordinates":[[[114,-22],[131,-12],[143,-11],[153,-26],[148,-38],[136,-35],[115,-34],[114,-22]]]})"},
}};

std::string read_asset(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("Cannot open " + path.string());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

Element &element(Box &box, const std::string &id) {
  auto *el = box.get_by_id(id);
  if (!el) throw std::runtime_error("Missing shadcn dashboard element: " + id);
  return *el;
}

bool contains_icase(std::string_view haystack, std::string_view needle) {
  if (needle.empty()) return true;
  auto lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
  std::string h(haystack.size(), '\0');
  std::string n(needle.size(), '\0');
  std::transform(haystack.begin(), haystack.end(), h.begin(), lower);
  std::transform(needle.begin(), needle.end(), n.begin(), lower);
  return h.find(n) != std::string::npos;
}

std::shared_ptr<gChart::Option> parse_single_chart(const char *json_spec, const char *name) {
  std::string error;
  gChart::Option opt;
  if (!gChart::parse_option(json_spec, opt, error)) {
    throw std::runtime_error(std::string("Cannot parse ") + name + " chart: " + error);
  }
  return std::make_shared<gChart::Option>(std::move(opt));
}

void register_dashboard_charts(WidgetRegistry &registry) {
  auto revenue = parse_single_chart(R"json({
    "legend": { "show": true },
    "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
    "yAxis": { "type": "value" },
    "series": [
      { "name": "Enterprise", "type": "bar", "data": [
        { "id": "jan", "name": "Jan", "value": [0, 42] },
        { "id": "feb", "name": "Feb", "value": [1, 56] },
        { "id": "apr", "name": "Apr", "value": [3, 74] }
      ]},
      { "name": "Pro", "type": "bar", "data": [
        { "id": "mar", "name": "Mar", "value": [2, 48] },
        { "id": "may", "name": "May", "value": [4, 63] }
      ]},
      { "name": "Scale", "type": "bar", "data": [
        { "id": "jun", "name": "Jun", "value": [5, 88] }
      ]}
    ]
  })json", "revenue");

  auto channels = parse_single_chart(R"json({
    "legend": { "show": true },
    "series": [{
      "type": "pie",
      "radius": ["45%", "72%"],
      "data": [
        { "name": "Direct", "value": 46 },
        { "name": "Partners", "value": 27 },
        { "name": "Self-Serve", "value": 18 },
        { "name": "Marketplace", "value": 9 }
      ]
    }]
  })json", "channels");

  auto traffic = parse_single_chart(R"json({
    "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"] },
    "yAxis": { "type": "value" },
    "series": [{
      "type": "line",
      "smooth": true,
      "areaStyle": { "opacity": 0.28 },
      "data": [34, 49, 61, 55, 78, 64, 72]
    }]
  })json", "traffic");

  auto heatmap = parse_single_chart(R"json({
    "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed"] },
    "yAxis": { "type": "category", "data": ["09:00", "13:00", "17:00"] },
    "visualMap": { "min": 20, "max": 100, "show": false },
    "series": [{
      "type": "heatmap",
      "data": [
        [0, 0, 38], [1, 0, 64], [2, 0, 82],
        [0, 1, 71], [1, 1, 53], [2, 1, 44],
        [0, 2, 29], [1, 2, 61], [2, 2, 92]
      ]
    }]
  })json", "heatmap");

  auto geo = parse_single_chart(R"json({
    "series": [{
      "type": "map",
      "map": "world_continents",
      "data": [
        { "name": "North America", "value": 84, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[-166,65],[-140,70],[-95,70],[-60,52],[-76,35],[-82,25],[-97,22],[-106,20],[-117,32],[-125,49],[-148,60],[-166,65]]]}" },
        { "name": "South America", "value": 47, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[-80,10],[-62,11],[-35,-6],[-42,-23],[-58,-38],[-68,-54],[-74,-45],[-71,-18],[-81,-4],[-80,10]]]}" },
        { "name": "Europe", "value": 73, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[-10,36],[4,43],[14,45],[28,41],[42,46],[52,66],[26,70],[5,61],[-8,49],[-10,36]]]}" },
        { "name": "Africa", "value": 52, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[-17,15],[-6,35],[11,37],[33,31],[43,12],[51,11],[40,-10],[33,-26],[18,-35],[12,-17],[9,4],[-8,5],[-17,15]]]}" },
        { "name": "Asia", "value": 96, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[36,41],[52,66],[95,73],[142,68],[162,60],[140,42],[122,31],[106,10],[96,17],[77,8],[66,25],[48,30],[36,41]]]}" },
        { "name": "Oceania", "value": 61, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[114,-22],[131,-12],[143,-11],[153,-26],[148,-38],[136,-35],[115,-34],[114,-22]]]}" }
      ]
    }]
  })json", "geo");

  if (const auto err = gChart::api::register_chart_widget(
          registry, [=](std::string_view spec) -> std::shared_ptr<const gChart::Option> {
            if (spec == "revenue") return revenue;
            if (spec == "channels") return channels;
            if (spec == "traffic") return traffic;
            if (spec == "heatmap") return heatmap;
            if (spec == "geo") return geo;
            return nullptr;
          })) {
    throw std::runtime_error("Cannot register dashboard chart widget: " + err.message);
  }
}

double wave_value(uint64_t tick, int idx, double base, double scale, double amp, double lo = 8.0) {
  const double v = base * scale +
      std::sin(static_cast<double>(tick) * 0.85 + static_cast<double>(idx) * 0.9) * amp;
  return std::round((std::max)(lo, v));
}

std::string build_dashboard_bundle(std::string_view range, uint64_t tick) {
  using gChart::Option;
  const double scale = (range == "7d") ? 0.65 : (range == "90d" ? 1.38 : 1.0);

  constexpr std::array<double, 6> rev_base{44, 58, 50, 76, 65, 90};
  Option revenue{
      {"legend", Option{{"show", true}}},
      {"xAxis", Option{{"type", "category"}, {"data", Option::array({"Jan", "Feb", "Mar", "Apr", "May", "Jun"})}}},
      {"yAxis", Option{{"type", "value"}}},
      {"series", Option::array({
          Option{{"name", "Enterprise"}, {"type", "bar"}, {"universalTransition", true}, {"data", Option::array({
              Option{{"id", "jan"}, {"name", "Jan"}, {"value", Option::array({0, wave_value(tick, 0, rev_base[0], scale, 16.0)})}},
              Option{{"id", "feb"}, {"name", "Feb"}, {"value", Option::array({1, wave_value(tick, 1, rev_base[1], scale, 16.0)})}},
              Option{{"id", "apr"}, {"name", "Apr"}, {"value", Option::array({3, wave_value(tick, 3, rev_base[3], scale, 16.0)})}}
          })}},
          Option{{"name", "Pro"}, {"type", "bar"}, {"universalTransition", true}, {"data", Option::array({
              Option{{"id", "mar"}, {"name", "Mar"}, {"value", Option::array({2, wave_value(tick, 2, rev_base[2], scale, 16.0)})}},
              Option{{"id", "may"}, {"name", "May"}, {"value", Option::array({4, wave_value(tick, 4, rev_base[4], scale, 16.0)})}}
          })}},
          Option{{"name", "Scale"}, {"type", "bar"}, {"universalTransition", true}, {"data", Option::array({
              Option{{"id", "jun"}, {"name", "Jun"}, {"value", Option::array({5, wave_value(tick, 5, rev_base[5], scale, 16.0)})}}
          })}}
      })}
  };

  Option ch_data = Option::array();
  constexpr std::array<const char *, 4> ch_names{"Direct", "Partners", "Self-Serve", "Marketplace"};
  constexpr std::array<double, 4> ch_base{46, 27, 18, 9};
  for (size_t i = 0; i < ch_names.size(); ++i) {
    ch_data.push_back(Option{
        {"name", ch_names[i]},
        {"value", wave_value(tick, static_cast<int>(i) + 1, ch_base[i], 1.0, 7.0, 5.0)}
    });
  }
  Option channels{
      {"legend", Option{{"show", true}}},
      {"series", Option::array({Option{{"type", "pie"}, {"radius", Option::array({"45%", "72%"})}, {"data", ch_data}}})}
  };

  Option tr_data = Option::array();
  constexpr std::array<double, 7> rps_base{36, 51, 63, 58, 79, 66, 74};
  for (size_t i = 0; i < rps_base.size(); ++i) {
    tr_data.push_back(wave_value(tick, static_cast<int>(i), rps_base[i], scale, 14.0));
  }
  Option traffic{
      {"xAxis", Option{{"type", "category"}, {"data", Option::array({"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"})}}},
      {"yAxis", Option{{"type", "value"}}},
      {"series", Option::array({Option{{"type", "line"}, {"smooth", true}, {"areaStyle", Option{{"opacity", 0.28}}}, {"data", tr_data}}})}
  };

  Option hm_data = Option::array();
  int idx = 0;
  for (int yi = 0; yi < 3; ++yi) {
    for (int xi = 0; xi < 3; ++xi) {
      hm_data.push_back(Option::array({xi, yi, std::clamp(wave_value(tick, idx++, 56.0, 1.0, 32.0, 12.0), 12.0, 98.0)}));
    }
  }
  Option heatmap{
      {"xAxis", Option{{"type", "category"}, {"data", Option::array({"Mon", "Tue", "Wed"})}}},
      {"yAxis", Option{{"type", "category"}, {"data", Option::array({"09:00", "13:00", "17:00"})}}},
      {"visualMap", Option{{"min", 20}, {"max", 100}, {"show", false}}},
      {"series", Option::array({Option{{"type", "heatmap"}, {"data", hm_data}}})}
  };

  Option geo_data = Option::array();
  for (size_t i = 0; i < kContinents.size(); ++i) {
    geo_data.push_back(Option{
        {"name", kContinents[i].name},
        {"value", std::clamp(wave_value(tick, static_cast<int>(i), kContinents[i].base, scale, 18.0, 18.0), 18.0, 140.0)},
        {"geometry", kContinents[i].geom}
    });
  }
  Option geo{
      {"series", Option::array({Option{{"type", "map"}, {"map", "world_continents"}, {"data", geo_data}}})}
  };

  Option bundle{
      {"revenue", revenue},
      {"channels", channels},
      {"traffic", traffic},
      {"heatmap", heatmap},
      {"geo", geo}
  };
  return bundle.dump();
}

std::string build_geo_3d_option() {
  return R"json({
    "visualMap": { "min": 20, "max": 100, "show": false },
    "geo3D": { "map": "world", "viewControl": { "alpha": 36, "beta": 10 } },
    "series": [{ "type": "map3D", "map": "world", "data": [
      { "name": "United States of America", "value": 84 },
      { "name": "China", "value": 96 },
      { "name": "Germany", "value": 73 },
      { "name": "Brazil", "value": 47 },
      { "name": "Australia", "value": 61 }
    ]}]
  })json";
}

std::string build_heatmap_3d_option() {
  return R"json({
    "visualMap": { "min": 20, "max": 100, "show": false },
    "grid3D": { "boxWidth": 100, "boxDepth": 80 },
    "xAxis3D": { "type": "category", "data": ["Mon", "Tue", "Wed"] },
    "yAxis3D": { "type": "category", "data": ["09:00", "13:00", "17:00"] },
    "zAxis3D": { "type": "value" },
    "series": [{ "type": "bar3D", "data": [
      [0, 0, 38], [1, 0, 64], [2, 0, 82],
      [0, 1, 71], [1, 1, 53], [2, 1, 44],
      [0, 2, 29], [1, 2, 61], [2, 2, 92]
    ]}]
  })json";
}

// Hidden 0x0 bridge widget that fans out a single chart.data/1 JSON bundle
// across all 5 dashboard charts without re-entering UiBindingRuntime::update().
class BundleSyncWidget final : public Widget, public TextValueWidget {
public:
  void set_callback(std::function<void(const std::string &)> cb) {
    callback_ = std::move(cb);
  }

  const char *type_name() const override { return "BundleSyncWidget"; }
  bool needs_frame_update(const Element &) const override { return false; }
  void emit_render_commands(const Element &, RenderCommandList &) override {}
  const std::string &text_value() const override { return value_; }

  void set_text_value(const std::string &value) override {
    if (value_ == value) return;
    value_ = value;
    if (callback_ && !value_.empty()) {
      callback_(value_);
    }
  }

  TextValueObserverId add_edit_observer(EditObserver) override { return 0; }
  bool remove_edit_observer(TextValueObserverId) override { return false; }

private:
  std::string value_;
  std::function<void(const std::string &)> callback_;
};

void wire_tables(Box &box) {
  auto &search_el = element(box, "order-search");
  auto &search = *search_el.widget_as<InputWidget>();
  auto &status_el = element(box, "order-status");
  auto &status = *status_el.widget_as<SelectWidget>();
  auto &table_el = element(box, "orders-table");
  auto &table = *table_el.widget_as<TableWidget>();
  auto &summary = element(box, "orders-summary");

  auto refresh_overview_table = [&]() {
    const std::string q = search.text();
    const std::string st = status.selected_value();
    table.clear();
    std::size_t shown = 0;
    for (const auto &row : kOrders) {
      if (!st.empty() && st != "all" && st != row.status) continue;
      if (!contains_icase(row.id, q) && !contains_icase(row.customer, q) &&
          !contains_icase(row.plan, q) && !contains_icase(row.status, q)) {
        continue;
      }
      table.add_row({row.id, row.customer, row.plan, row.amount, row.status});
      ++shown;
    }
    table_el.mark_paint_dirty();
    summary.set_text("Showing " + std::to_string(shown) + " of " + std::to_string(kOrders.size()) + " orders");
  };

  search.set_change_callback([refresh_overview_table](const std::string &) { refresh_overview_table(); });
  status.set_change_callback([refresh_overview_table](int, const std::string &) { refresh_overview_table(); });
  refresh_overview_table();

  auto &full_search_el = element(box, "full-order-search");
  auto &full_search = *full_search_el.widget_as<InputWidget>();
  auto &full_table_el = element(box, "full-orders-table");
  auto &full_table = *full_table_el.widget_as<TableWidget>();
  auto &full_summary = element(box, "full-orders-summary");

  auto refresh_full_table = [&]() {
    const std::string q = full_search.text();
    full_table.clear();
    std::size_t shown = 0;
    for (const auto &row : kOrders) {
      if (!contains_icase(row.id, q) && !contains_icase(row.customer, q) &&
          !contains_icase(row.region, q) && !contains_icase(row.plan, q) &&
          !contains_icase(row.status, q)) {
        continue;
      }
      full_table.add_row({row.id, row.customer, row.region, row.plan, row.amount, row.status});
      ++shown;
    }
    full_table_el.mark_paint_dirty();
    full_summary.set_text("Showing " + std::to_string(shown) + " of " + std::to_string(kOrders.size()) + " invoices");
  };

  full_search.set_change_callback([refresh_full_table](const std::string &) { refresh_full_table(); });
  refresh_full_table();
}

void wire_bindings(Box &box) {
  auto &targets = box.bindings().targets();
  targets.bind_attribute(element(box, "shadcn-dashboard"), "data-section", "active_section");
  targets.bind_attribute(element(box, "shadcn-dashboard"), "data-range", "active_range");
  targets.bind_attribute(element(box, "nav-overview"), "aria-current", "nav_overview_current");
  targets.bind_attribute(element(box, "nav-analytics"), "aria-current", "nav_analytics_current");
  targets.bind_attribute(element(box, "nav-regions"), "aria-current", "nav_regions_current");
  targets.bind_attribute(element(box, "nav-orders"), "aria-current", "nav_orders_current");
  targets.bind_attribute(element(box, "range-7d"), "aria-pressed", "range_7d_pressed");
  targets.bind_attribute(element(box, "range-30d"), "aria-pressed", "range_30d_pressed");
  targets.bind_attribute(element(box, "range-90d"), "aria-pressed", "range_90d_pressed");

  auto &mode_sync_el = element(box, "mode-sync");
  if (auto *mode_sync = mode_sync_el.widget_as<BundleSyncWidget>()) {
    mode_sync->set_callback([&box](const std::string &mode_val) {
      const bool enable3d = (mode_val == "3d");
      if (auto *geo = box.get_by_id("chart-geo")) {
        geo->set_attribute("data-chart-option", enable3d ? build_geo_3d_option()
            : gChart::Option::parse(build_dashboard_bundle("30d", 0))["geo"].dump());
        geo->mark_paint_dirty();
      }
      if (auto *hm = box.get_by_id("chart-heatmap")) {
        hm->set_attribute("data-chart-option", enable3d ? build_heatmap_3d_option()
            : gChart::Option::parse(build_dashboard_bundle("30d", 0))["heatmap"].dump());
        hm->mark_paint_dirty();
      }
    });
  }

  auto &sync_el = element(box, "bundle-sync");
  if (auto *sync = sync_el.widget_as<BundleSyncWidget>()) {
    sync->set_callback([&box](const std::string &payload) {
      const auto parsed = gChart::Option::parse(payload);
      if (!parsed.is_object()) return;
      const std::array<std::pair<const char *, const char *>, 5> map{{
          {"revenue", "chart-revenue"},
          {"channels", "chart-channels"},
          {"traffic", "chart-traffic"},
          {"heatmap", "chart-heatmap"},
          {"geo", "chart-geo"},
      }};
      for (const auto &[key, id] : map) {
        if (parsed.contains(key) && parsed[key].is_object()) {
          if (auto *chart = box.get_by_id(id)) {
            chart->set_attribute("data-chart-option", parsed[key].dump());
          }
        }
      }
    });
  }
  box.bindings().update();
}

} // namespace

void check(const GCanvasWindowHostResult &result) {
  if (result) return;
  std::string message = result.error.message + " " + result.error.application_error.message;
  throw std::runtime_error(message);
}

std::unique_ptr<GCanvasWindowHost> open(const fs::path &assets, int width, int height, bool visible) {
  auto registry = gUIkits::components::standard_registry();
  if (const auto err = registry.register_widget(
          "bundle-sync",
          [](const UiNodeDefinition &) { return std::make_unique<BundleSyncWidget>(); },
          UiContentModel::Empty)) {
    throw std::runtime_error("Cannot register bundle-sync widget: " + err.message);
  }
  register_dashboard_charts(registry);

  auto tick = std::make_shared<std::atomic<uint64_t>>(0);
  auto chart_service = std::make_shared<gChart::api::ChartDataService>(
      [tick](std::string_view,
             std::string_view payload,
             const std::function<bool()> &is_cancelled) -> gChart::api::ChartDataResponse {
        if (is_cancelled && is_cancelled()) {
          return gChart::api::ChartDataResponse::failure("cancelled", "Request cancelled");
        }
        const uint64_t next = tick->fetch_add(1) + 1;
        return gChart::api::ChartDataResponse::success(build_dashboard_bundle(payload, next));
      });

  ApplicationServiceRegistryBuilder service_builder;
  if (const auto reg = gChart::api::register_chart_data_service(service_builder, chart_service); !reg) {
    throw std::runtime_error("Cannot register chart.data/1 service: " + reg.error.message);
  }
  auto built_services = service_builder.build();
  if (!built_services) {
    throw std::runtime_error("Cannot build service registry: " + built_services.error.message);
  }

  ToadControllerOptions toad;
  toad.execution_mode = ToadExecutionMode::Interpreter;

  DesktopApplicationBuilder builder;
  builder.xml_entry(read_asset(assets / "shadcn-dashboard.xml"))
      .widget_registry(std::move(registry))
      .style_layer(shadcn_style_layer())
      .css_entry(read_asset(assets / "shadcn-dashboard.css"))
      .services(std::move(built_services.registry),
                {{std::string(gChart::api::kChartDataCapability)},
                 {std::string(gChart::api::kChartDataCapability)}})
      .script(read_asset(assets / "shadcn-dashboard.toad"),
              make_toad_desktop_module_factory(toad),
              "shadcn-dashboard")
      .binding_input_bool("dark", false)
      .binding_input_string("theme_label", "Dark")
      .binding_input_string("active_section", "overview")
      .binding_input_string("page_title", "Overview")
      .binding_input_string("nav_overview_current", "page")
      .binding_input_string("nav_analytics_current", "false")
      .binding_input_string("nav_regions_current", "false")
      .binding_input_string("nav_orders_current", "false")
      .binding_input_string("active_range", "30d")
      .binding_input_string("range_7d_pressed", "false")
      .binding_input_string("range_30d_pressed", "true")
      .binding_input_string("range_90d_pressed", "false")
      .binding_input_string("live_label", "Live: Off")
      .binding_input_string("live_status", "Live telemetry ready")
      .binding_input_string("mode_label", "3D Mode")
      .binding_input_string("chart_mode", "2d")
      .binding_input_string("chart_selection", "Click a bar to inspect")
      .binding_input_string("dashboard_bundle", "")
      .binding_input_string("chart_run", "initial")
      .binding_input_string("revenue_rows", "")
      .binding_input_string("channel_rows", "")
      .binding_input_string("traffic_rows", "")
      .binding_input_string("heatmap_rows", "")
      .binding_input_string("geo_rows", "")
      .binding_input_string("kpi_revenue", "$142,850")
      .binding_input_string("kpi_revenue_delta", "+18.4%")
      .binding_input_string("kpi_users", "14,320")
      .binding_input_string("kpi_users_delta", "+12.1%")
      .binding_input_string("kpi_conv", "4.82%")
      .binding_input_string("kpi_conv_delta", "+2.3%")
      .binding_input_string("kpi_aov", "$648")
      .binding_input_string("kpi_aov_delta", "+6.7%");

  GCanvasWindowHostConfig config;
  config.window.title = "Acme Cloud — shadcn/ui Dashboard";
  config.window.width = width;
  config.window.height = height;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = GCanvasWindowHostFrameMode::Adaptive;
  config.adaptive_idle_interval_seconds = .1; // Toad live data timer.

  auto built = GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    std::string message = built.error.message + " " + built.error.application_error.message;
    throw std::runtime_error(message);
  }

  auto &box = built.host->application().box();
  wire_bindings(box);
  wire_tables(box);
  return std::move(built.host);
}

} // namespace shadcn_dashboard
