#include <gUIkits/components/registry.h>
#include <gChart/gChart.h>
#include <gChart/chart_data_service.h>
#include <gChart/guikits_chart.h>
#include <gUIkits/application/application.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/presets/daisyui.h>
#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/service_registry.h>

#include <atomic>
#include <cmath>
#include <iostream>
#include <locale>
#include <memory>
#include <sstream>
#include <string>

namespace {

constexpr auto kUiXml = R"(
<ui name="LiveChartDemo" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding" xmlns:attr="urn:guikits:attribute">
  <main id="root" class="daisy-ui flex flex-col gap-4 p-5" data-theme="nord">
    <header class="flex flex-row items-center justify-between gap-3">
      <div class="flex flex-col gap-1">
        <h1 class="text-xl font-bold">Live Revenue Metrics (Toad + gChart)</h1>
        <p id="status" class="text-sm opacity-75" bind:text="$status_text"></p>
      </div>
      <div class="flex flex-row gap-2">
        <button id="btn-refresh" class="btn btn-primary btn-sm" on:click="refresh_now">Refresh</button>
        <button id="btn-live" class="btn btn-secondary btn-sm" on:click="toggle_live">Pause live</button>
      </div>
    </header>
    <chart id="metrics" class="card w-full" spec="metrics" motion="progress"
           bind:attr_data-motion-run="$metrics_run"
           bind:value="$metrics_rows" on:click="select_bar" attr:aria-label="Live quarterly revenue" />
    <p id="selection" class="text-sm" bind:text="$selection_text"></p>
  </main>
</ui>
)";

gUIkits::StyleLayerSpec kStyles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.keyframe("metrics-update", {
      {"motion-progress", {{0.0f, 0}, {1.0f, 1}}}
  });
  layer.rule({id("root")}).apply("w-full h-full box-border bg-[var(--color-base-200)]");
  layer.rule({id("metrics")}).apply("block box-border h-[420px]").set({
      {"motion-progress", "1"},
      {"animation", "metrics-update 380ms ease-out both"},
      {"--chart-accent", "var(--color-primary)"},
      {"--chart-axis-color", "var(--daisy-muted)"},
  });
  return layer;
}

constexpr auto kToadController = R"toad(
live_enabled = true;
initial_fetched = false;
elapsed_since_poll = 0;
in_flight = false;
fetch_count = 0;

function request_snapshot(op, req_id) {
  if (in_flight) {
    return null;
  };
  in_flight = true;
  return map {
    mutations: list(
      map {type: "set_binding_string", name: "status_text", value: "Fetching data..."}
    ),
    commands: list(
      map {
        request_id: req_id,
        capability: "chart.data/1",
        operation: op,
        payload: to_str(fetch_count)
      }
    )
  };
};

function on_mount() {
  return map {
    mutations: list(
      map {type: "set_binding_string", name: "status_text", value: "Ready — loading live data..."}
    )
  };
};

function refresh_now(event) {
  initial_fetched = true;
  elapsed_since_poll = 0;
  return request_snapshot("fetch", 2);
};

function toggle_live(event) {
  live_enabled = !live_enabled;
  elapsed_since_poll = 0;
  var label = "Resume live";
  var status = "Live polling paused";
  if (live_enabled) {
    label = "Pause live";
    status = "Live polling active (1.5s)";
  };
  return map {
    mutations: list(
      map {type: "set_text", target: event.target, text: label},
      map {type: "set_binding_string", name: "status_text", value: status}
    )
  };
};

function on_frame(delta) {
  if (!initial_fetched && !in_flight) {
    initial_fetched = true;
    return request_snapshot("fetch", 1);
  };
  if (!live_enabled || in_flight) {
    return null;
  };
  elapsed_since_poll = elapsed_since_poll + delta;
  if (elapsed_since_poll < 1.5) {
    return null;
  };
  elapsed_since_poll = 0;
  return request_snapshot("poll", 3);
};

function select_bar(event) {
  if (!event.item_present) {
    return null;
  };
  var summary = "Selected " + event.item_id + " (" + event.series_id + "): " + to_str(event.item_value);
  return map {
    mutations: list(
      map {type: "set_attribute", target: event.target, name: "data-chart-selection", value: event.item_id},
      map {type: "set_attribute", target: event.target, name: "data-chart-selection-series", value: event.series_id},
      map {type: "set_binding_string", name: "selection_text", value: summary}
    )
  };
};

function on_service_completion(value) {
  in_flight = false;
  if (value.status != "succeeded") {
    return map {
      mutations: list(
        map {type: "set_binding_string", name: "status_text", value: "Fetch failed: " + value.error_message}
      )
    };
  };
  fetch_count = fetch_count + 1;
  return map {
    mutations: list(
      map {type: "set_binding_string", name: "metrics_rows", value: value.payload},
      map {type: "set_binding_string", name: "metrics_run", value: to_str(fetch_count)},
      map {type: "set_binding_string", name: "status_text",
           value: "Updated snapshot #" + to_str(fetch_count) + " (hover or click bars)"}
    )
  };
};

export("on_mount");
export("on_frame");
export("refresh_now");
export("toggle_live");
export("select_bar");
export("on_service_completion");
)toad";

std::string make_wave_rows(int tick) {
  struct Month {
    const char* id;
    const char* label;
    const char* series;
    double base;
    double phase;
  };
  constexpr Month months[] = {
      {"q1", "Jan", "Cloud", 45.0, 0.0},
      {"q2", "Feb", "Cloud", 62.0, 0.7},
      {"q3", "Mar", "Enterprise", 54.0, 1.4},
      {"q4", "Apr", "Enterprise", 78.0, 2.1},
      {"q5", "May", "Mobile", 49.0, 2.8},
      {"q6", "Jun", "Mobile", 68.0, 3.5},
  };
  auto valFor = [&](int i) {
    const double wave = 18.0 * std::sin(static_cast<double>(tick) * 0.85 + months[i].phase);
    return std::round((months[i].base + wave) * 10.0) / 10.0;
  };
  gChart::Option opt = gChart::Option::object();
  opt["notMerge"] = false;
  gChart::Option inner = gChart::Option::object();
  inner["series"] = gChart::Option::array({
      gChart::Option{{"name", "Cloud"}, {"type", "bar"}, {"universalTransition", true}, {"data", gChart::Option::array({
          gChart::Option{{"id", "q1"}, {"name", "Jan"}, {"value", gChart::Option::array({0, valFor(0)})}},
          gChart::Option{{"id", "q2"}, {"name", "Feb"}, {"value", gChart::Option::array({1, valFor(1)})}}
      })}},
      gChart::Option{{"name", "Enterprise"}, {"type", "bar"}, {"universalTransition", true}, {"data", gChart::Option::array({
          gChart::Option{{"id", "q3"}, {"name", "Mar"}, {"value", gChart::Option::array({2, valFor(2)})}},
          gChart::Option{{"id", "q4"}, {"name", "Apr"}, {"value", gChart::Option::array({3, valFor(3)})}}
      })}},
      gChart::Option{{"name", "Mobile"}, {"type", "bar"}, {"universalTransition", true}, {"data", gChart::Option::array({
          gChart::Option{{"id", "q5"}, {"name", "May"}, {"value", gChart::Option::array({4, valFor(4)})}},
          gChart::Option{{"id", "q6"}, {"name", "Jun"}, {"value", gChart::Option::array({5, valFor(5)})}}
      })}}
  });
  opt["option"] = std::move(inner);
  return opt.dump();
}

}  // namespace

int main(int argc, char** argv) {
  const bool smoke_only = (argc > 1 && std::string_view(argv[1]) == "--smoke");
  std::string parse_error;
  gChart::Option parsed_spec;
  if (!gChart::parse_option(R"json({
    "title": { "text": "Monthly Revenue ($k)" },
    "legend": { "show": true },
    "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
    "yAxis": { "type": "value" },
    "series": [
      { "name": "Cloud", "type": "bar", "data": [
        { "id": "q1", "name": "Jan", "value": [0, 45] },
        { "id": "q2", "name": "Feb", "value": [1, 62] }
      ]},
      { "name": "Enterprise", "type": "bar", "data": [
        { "id": "q3", "name": "Mar", "value": [2, 54] },
        { "id": "q4", "name": "Apr", "value": [3, 78] }
      ]},
      { "name": "Mobile", "type": "bar", "data": [
        { "id": "q5", "name": "May", "value": [4, 49] },
        { "id": "q6", "name": "Jun", "value": [5, 68] }
      ]}
    ]
  })json", parsed_spec, parse_error)) {
    std::cerr << "Failed to parse chart spec: " << parse_error << '\n';
    return 1;
  }
  const auto spec = std::make_shared<gChart::Option>(std::move(parsed_spec));

  auto widgets = gUIkits::components::standard_registry();
  if (const auto err = gChart::api::register_chart_widget(
          widgets, [spec](std::string_view name) { return name == "metrics" ? spec : nullptr; })) {
    std::cerr << "Failed to register chart widget: " << err.message << '\n';
    return 1;
  }

  std::atomic<int> tick{0};
  auto chart_service = std::make_shared<gChart::api::ChartDataService>(
      [&tick](std::string_view, std::string_view, const std::function<bool()>&) {
        const int next = tick.fetch_add(1) + 1;
        return gChart::api::ChartDataResponse::success(make_wave_rows(next));
      });

  gUIkits::ApplicationServiceRegistryBuilder service_builder;
  if (const auto reg = gChart::api::register_chart_data_service(service_builder, chart_service);
      !reg) {
    std::cerr << "Failed to register chart.data/1 service: " << reg.error.message << '\n';
    return 1;
  }
  auto built_services = service_builder.build();
  if (!built_services) {
    std::cerr << "Failed to build service registry: " << built_services.error.message << '\n';
    return 1;
  }

  gUIkits::ToadControllerOptions toad_options;
  toad_options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;

  gUIkits::DesktopApplicationBuilder builder;
  builder.xml_entry(kUiXml)
      .widget_registry(std::move(widgets))
      .style_layer(gUIkits::daisyui_style_layer()).style_layer(kStyles_layer())
      .binding_input_string("status_text", "Starting...")
      .binding_input_string("metrics_rows", "")
      .binding_input_string("metrics_run", "initial")
      .binding_input_string("selection_text", "Hover or click a bar to inspect it")
      .services(std::move(built_services.registry),
                {{std::string(gChart::api::kChartDataCapability)},
                 {std::string(gChart::api::kChartDataCapability)}})
      .script(kToadController, gUIkits::make_toad_desktop_module_factory(toad_options),
              "live-chart-demo");

  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits Live Chart Demo (Toad + gChart)";
  config.window.width = 960;
  config.window.height = 600;
  config.window.visible = !smoke_only;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Adaptive;
  config.adaptive_idle_interval_seconds = .1; // Toad live data timer.

  auto host = gUIkits::GCanvasWindowHost::create(config, std::move(builder));
  if (!host) {
    std::cerr << "Failed to create host: " << host.error.message;
    if (!host.error.application_error.message.empty()) {
      std::cerr << " | app: " << host.error.application_error.message;
    }
    if (!host.error.application_error.ui_error.message.empty()) {
      std::cerr << " | ui: " << host.error.application_error.ui_error.message;
    }
    if (!host.error.application_error.script_error.message.empty()) {
      std::cerr << " | script: " << host.error.application_error.script_error.message;
    }
    if (!host.error.application_error.controller_error.message.empty()) {
      std::cerr << " | controller: " << host.error.application_error.controller_error.message;
    }
    std::cerr << '\n';
    return 1;
  }
  if (smoke_only) {
    for (int i = 0; i < 4; ++i) {
      const auto stepped = host.host->pump_once(0.016);
      if (!stepped) {
        std::cerr << "Smoke pump failed: " << stepped.error.message << '\n';
        chart_service->stop();
        return 1;
      }
    }
    (void)host.host->request_close();
    (void)host.host->pump_once(0.0);
    chart_service->stop();
    std::cout << "guikits_live_chart_demo smoke PASS\n";
    return 0;
  }
  const auto run_result = host.host->run();
  chart_service->stop();
  if (!run_result) {
    std::cerr << "Host run failed: " << run_result.error.message << '\n';
    return 1;
  }
  return 0;
}
