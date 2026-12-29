#include <gUIkits/components/registry.h>
#include <gChart/gChart.h>
#include <gChart/chart_data_service.h>
#include <gChart/guikits_chart.h>
#include <gUIkits/application/application.h>
#include <gUIkits/application_service_dispatcher.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/presets/daisyui.h>
#include <gUIkits/render_command.h>
#include <gUIkits/service_registry.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace {

#define REQUIRE(cond, msg)                                                      \
  do {                                                                          \
    if (!(cond)) {                                                              \
      std::cerr << __FILE__ << ":" << __LINE__ << " FAILED: " << (msg) << '\n'; \
      return false;                                                             \
    }                                                                           \
  } while (false)

bool test_dynamic_toad_fetch_morph_and_hover(bool motion_driven) {
  const std::string ui = std::string(R"(
    <ui name="DynamicChartTest" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding">
      <main id="content" class="daisy-ui flex flex-col gap-3 p-4" data-theme="nord">
        <button id="refresh" class="btn btn-primary" on:click="refresh_data">Refresh</button>
        <button id="fail" class="btn" on:click="trigger_failure">Fail</button>
        <chart id="sales" class="card w-full" spec="sales" bind:value="$sales_rows" )") +
        (motion_driven ? R"(motion="progress" bind:attr_data-motion-run="$sales_run"
                        bind:attr_data-motion-state="$playback" bind:attr_data-motion-seek="$seek"
                        bind:attr_data-motion-rate="$rate")" : R"(animate="true" duration="300")") + R"( />
        <p id="status" bind:text="$status_text"></p>
      </main>
    </ui>
  )";
  const auto styles_layer = ([motion_driven] {
    using namespace gUIkits;
    using namespace gUIkits::style;
    StyleLayerSpec layer;
    if (motion_driven) {
      layer.keyframe("sales-update", {
          {"motion-progress", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("sales")}).set({
          {"motion-progress", "1"}, {"animation", "sales-update 300ms linear both"}
      });
    }
    layer.rule({id("content")}).set("background-color", "var(--color-base-200)");
    layer.rule({id("refresh")}).set({{"width", "120px"}, {"box-sizing", "border-box"}});
    layer.rule({id("fail")}).set({{"width", "120px"}, {"box-sizing", "border-box"}});
    layer.rule({id("sales")}).set({
        {"display", "block"},
        {"box-sizing", "border-box"},
        {"height", "300px"},
        {"--chart-accent", "var(--color-primary)"},
        {"--chart-axis-color", "var(--daisy-muted)"},
    });
    return layer;
  }());
  constexpr auto controller = R"toad(
    elapsed = 0;
    poll_sent = false;
    chart_generation = 1;

    function refresh_data(event) {
      chart_generation = event.target.generation;
      return map {
        commands: list(map {
          request_id: 1,
          capability: "chart.data/1",
          operation: "fetch",
          payload: "q2"
        })
      };
    };

    function trigger_failure(event) {
      chart_generation = event.target.generation;
      return map {
        commands: list(map {
          request_id: 3,
          capability: "chart.data/1",
          operation: "fetch",
          payload: "fail"
        })
      };
    };

    function on_frame(delta) {
      if (poll_sent) { return null; };
      elapsed = elapsed + delta;
      if (elapsed < 1.0) { return null; };
      poll_sent = true;
      return map {
        commands: list(map {
          request_id: 2,
          capability: "chart.data/1",
          operation: "poll",
          payload: "q3"
        })
      };
    };

    function on_service_completion(value) {
      if (value.status != "succeeded") {
        return map {
          mutations: list(
            map {type: "set_binding_string", name: "status_text", value: "err:" + value.error_code}
          )
        };
      };
      return map {
        mutations: list(
          map {type: "set_binding_string", name: "sales_rows", value: value.payload},
          map {type: "set_binding_string", name: "sales_run", value: to_str(value.request_id)},
          map {type: "set_binding_string", name: "status_text", value: "ok:" + to_str(value.request_id)}
        )
      };
    };

    export("refresh_data");
    export("trigger_failure");
    export("on_frame");
    export("on_service_completion");
  )toad";

  std::string error;
  gChart::Option parsed_sales;
  REQUIRE(gChart::parse_option(R"json({
    "title": { "text": "Revenue" },
    "legend": { "show": true },
    "xAxis": { "type": "category", "data": ["Jan", "Feb"] },
    "yAxis": { "type": "value" },
    "series": [
      { "name": "Retail", "type": "bar", "data": [{ "id": "jan", "name": "Jan", "value": [0, 20] }] },
      { "name": "Wholesale", "type": "bar", "data": [{ "id": "feb", "name": "Feb", "value": [1, 80] }] }
    ]
  })json", parsed_sales, error), error);
  const auto sales = std::make_shared<gChart::Option>(std::move(parsed_sales));

  auto widgets = gUIkits::components::standard_registry();
  REQUIRE(!gChart::api::register_chart_widget(
              widgets, [sales](std::string_view name) { return name == "sales" ? sales : nullptr; }),
          "register_chart_widget");

  std::atomic<int> provider_calls{0};
  auto service = std::make_shared<gChart::api::ChartDataService>(
      [&provider_calls](std::string_view op, std::string_view payload,
                        const std::function<bool()>&) -> gChart::api::ChartDataResponse {
        provider_calls.fetch_add(1);
        if (payload == "fail") {
          return gChart::api::ChartDataResponse::failure("upstream_down", "simulated failure");
        }
        if (op == "poll" || payload == "q3") {
          return gChart::api::ChartDataResponse::success(
              R"({"option":{"series":[{"name":"Retail","type":"bar","data":[{"id":"jan","name":"Jan","value":[0,95]}]},{"name":"Wholesale","type":"bar","data":[{"id":"feb","name":"Feb","value":[1,40]}]}]},"notMerge":false})");
        }
        return gChart::api::ChartDataResponse::success(
            R"({"option":{"series":[{"name":"Retail","type":"bar","data":[{"id":"jan","name":"Jan","value":[0,90]}]},{"name":"Wholesale","type":"bar","data":[{"id":"feb","name":"Feb","value":[1,30]}]}]},"notMerge":false})");
      });

  gUIkits::ApplicationServiceRegistryBuilder service_builder;
  REQUIRE(static_cast<bool>(gChart::api::register_chart_data_service(service_builder, service)),
          "register_chart_data_service");
  auto built_services = service_builder.build();
  REQUIRE(static_cast<bool>(built_services), built_services.error.message);

  gUIkits::ToadControllerOptions script_options;
  script_options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;

  gUIkits::DesktopApplicationBuilder builder(nullptr);
  builder.widget_registry(gUIkits::components::standard_registry());
  builder.xml_entry(ui)
      .widget_registry(std::move(widgets))
      .style_layer(gUIkits::daisyui_style_layer()).style_layer(styles_layer)
      .binding_input_string("status_text", "init")
      .binding_input_string("sales_rows", "")
      .binding_input_string("sales_run", "initial")
      .binding_input_string("playback", "running")
      .binding_input_string("seek", "")
      .binding_input_string("rate", "1")
      .services(std::move(built_services.registry),
                {{std::string(gChart::api::kChartDataCapability)},
                 {std::string(gChart::api::kChartDataCapability)}})
      .script(controller, gUIkits::make_toad_desktop_module_factory(script_options),
              "dynamic-chart-test");

  auto built = builder.build();
  REQUIRE(static_cast<bool>(built), built.error.message);
  auto& app = *built.application;
  auto& box = app.box();
  auto* refresh_btn = box.get_by_id("refresh");
  auto* fail_btn = box.get_by_id("fail");
  auto* chart = box.get_by_id("sales");
  auto* status = box.get_by_id("status");
  REQUIRE(refresh_btn && fail_btn && chart && chart->widget && status, "required elements");

  auto dispatcher_result = gUIkits::ApplicationServiceDispatcher::create(app);
  REQUIRE(static_cast<bool>(dispatcher_result), dispatcher_result.error.message);
  auto& dispatcher = *dispatcher_result.dispatcher;

  const auto render = [&] {
    box.update();
    gUIkits::RenderCommandList commands(box.renderer_capabilities());
    chart->widget->emit_render_commands(*chart, commands);
    return commands;
  };
  const auto click = [&](gUIkits::Element* target) {
    auto down = gUIkits::Event::mouse_down(target->absolute_x() + 10.0f, target->absolute_y() + 10.0f);
    auto up = gUIkits::Event::mouse_up(target->absolute_x() + 10.0f, target->absolute_y() + 10.0f);
    const auto d = app.dispatch_event(down);
    if (!d) {
      std::cerr << "mouse_down error: " << d.error.message << " | " << d.error.controller_error.message << " | " << d.error.script_error.message << '\n';
      return false;
    }
    const auto u = app.dispatch_event(up);
    if (!u) {
      std::cerr << "mouse_up error: " << u.error.message << " | " << u.error.controller_error.message << " | " << u.error.script_error.message << '\n';
      return false;
    }
    return true;
  };
  const auto pump_until_completion = [&]() -> bool {
    const auto pumped = dispatcher.pump();
    if (!pumped) {
      std::cerr << "dispatcher.pump error: " << pumped.error.message << '\n';
      return false;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline) {
      const auto dispatched = app.try_dispatch_service_completion();
      if (dispatched.error) {
        std::cerr << "completion dispatch error: " << dispatched.error.message
                  << " | " << dispatched.error.controller_error.message
                  << " | " << dispatched.error.script_error.message << '\n';
        return false;
      }
      if (dispatched.status == gUIkits::ApplicationServicePollStatus::Ready) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    std::cerr << "timed out waiting for completion\n";
    return false;
  };

  box.set_viewport(640.0f, 420.0f);
  const auto frame_start = render();

  // 1. One clock schedules the entrance. CSS tracks belong to the Box.
  const auto moving = [&] {
    return motion_driven ? box.needs_animation_frame() && !chart->widget->needs_frame_update(*chart)
                         : chart->widget->needs_frame_update(*chart);
  };
  const auto sample = [&] { return chart->widget->motion_progress().value_or(-1.0f); };
  REQUIRE(moving(), "entrance animation should request frames from its owner");
  box.update_time(250.0f);
  const auto frame_entrance_mid = render();
  REQUIRE(frame_entrance_mid.signature() != frame_start.signature(),
          "entrance animation should change render commands over time");
  box.update_time(1200.0f);
  const auto frame_settled = render();
  REQUIRE(!chart->widget->needs_frame_update(*chart),
          "entrance animation should settle and stop requesting frames");

  // 2. Click Refresh -> Toad emits chart.data/1 fetch -> async worker completes -> smooth morph.
  REQUIRE(click(refresh_btn), "clicking refresh dispatches Toad command");
  REQUIRE(pump_until_completion(), "chart.data/1 fetch completes asynchronously");
  const auto morph_frame_0 = render();
  REQUIRE(status->text() == "ok:1", "on_service_completion updated status binding");
  REQUIRE(moving(),
          "data-chart-option replacement starts smooth morph animation");
  if (motion_driven) REQUIRE(sample() == 0.0f, "Toad completion restarts the Motion group");
  box.update_time(150.0f);
  const auto morph_frame_mid = render();
  REQUIRE(moving(),
          "morph remains active at 150ms of 300ms");
  if (motion_driven) REQUIRE(std::abs(sample() - 0.5f) < 0.001f, "CSS easing is applied exactly once");
  REQUIRE(morph_frame_mid.signature() != morph_frame_0.signature(),
          "intermediate morph frame differs from initial frame");
  box.update_time(200.0f);
  const auto morph_frame_end = render();
  REQUIRE(!chart->widget->needs_frame_update(*chart),
          "morph settles cleanly at end of duration");
  REQUIRE(morph_frame_end.signature() != morph_frame_mid.signature(),
          "final morphed frame differs from midpoint");
  REQUIRE(morph_frame_end.signature() != frame_settled.signature(),
          "final morphed frame reflects new data");

  // 3. Toad on_frame periodic poll triggers another chart.data/1 update.
  REQUIRE(static_cast<bool>(app.frame(0.5)), "first half-second frame tick");
  REQUIRE(dispatcher.pump().submitted == 0, "poll waits until 1.0s interval");
  REQUIRE(static_cast<bool>(app.frame(0.6)), "second frame tick crosses 1.0s interval");
  REQUIRE(pump_until_completion(), "on_frame poll completes asynchronously");
  box.update();
  REQUIRE(status->text() == "ok:2", "poll completion updated status");
  box.update_time(400.0f);
  const auto poll_frame_end = render();
  REQUIRE(!chart->widget->needs_frame_update(*chart), "poll morph settles");
  REQUIRE(sample() == 1.0f, "poll reaches the final sample");

  // 4. Interactive hover highlights mark, sets data-chart-hover, and draws tooltip pill.
  std::optional<gUIkits::Event> jan_hit;
  for (float y = 2.0f; y < chart->height() && !jan_hit; y += 3.0f) {
    for (float x = 2.0f; x < chart->width() && !jan_hit; x += 3.0f) {
      auto probe = gUIkits::Event::mouse_move(chart->absolute_x() + x, chart->absolute_y() + y);
      const auto item = chart->widget->activated_item(*chart, probe);
      if (item && item->id == "jan") {
        jan_hit = probe;
      }
    }
  }
  REQUIRE(jan_hit.has_value(), "located jan bar for hover hit-test");
  REQUIRE(static_cast<bool>(app.dispatch_event(*jan_hit)), "dispatched hover mouse_move");
  const auto* hovered_id = chart->attribute("data-chart-hover");
  const auto* hovered_val = chart->attribute("data-chart-hover-value");
  REQUIRE(hovered_id && *hovered_id == "jan", "data-chart-hover set to hovered bar id");
  REQUIRE(hovered_val && *hovered_val == "95", "data-chart-hover-value reflects polled value 95");

  const auto hovered_commands = render();
  float title_y = -1.0f;
  float legend_y = -1.0f;
  float tooltip_pill_y = -1.0f;
  float tooltip_pill_h = 0.0f;
  float tooltip_text_y = -1.0f;
  std::vector<float> y_stack{0.0f};
  for (const auto& cmd : hovered_commands.commands()) {
    if (std::holds_alternative<gUIkits::SaveCommand>(cmd)) {
      y_stack.push_back(y_stack.back());
    } else if (std::holds_alternative<gUIkits::RestoreCommand>(cmd)) {
      if (y_stack.size() > 1) y_stack.pop_back();
    } else if (const auto* tr = std::get_if<gUIkits::TranslateCommand>(&cmd)) {
      y_stack.back() += tr->y;
    } else if (const auto* text = std::get_if<gUIkits::DrawTextCommand>(&cmd)) {
      const float wy = y_stack.back() + text->y;
      if (text->text == "Revenue") title_y = wy;
      if (text->text == "Retail") legend_y = wy;
      if (text->text.find("jan (Retail): 95") != std::string::npos) {
        tooltip_text_y = wy;
      }
    } else if (const auto* rect = std::get_if<gUIkits::DrawRectCommand>(&cmd)) {
      if (std::abs(rect->height - 24.0f) < 0.1f && std::abs(rect->radius - 6.0f) < 0.1f) {
        tooltip_pill_y = y_stack.back() + rect->y;
        tooltip_pill_h = rect->height;
      }
    }
  }
  REQUIRE(title_y >= 0.0f && legend_y >= 0.0f, "chart renders both title and legend");
  REQUIRE(legend_y >= title_y + 24.0f,
          "legend must sit cleanly below title without overlapping");
  REQUIRE(tooltip_text_y >= 0.0f && tooltip_pill_y >= 0.0f,
          "hover renders floating tooltip pill and text command");
  REQUIRE(tooltip_text_y >= tooltip_pill_y &&
              tooltip_text_y + 12.0f <= tooltip_pill_y + tooltip_pill_h,
          "hover tooltip text stays vertically centered inside its pill");

  gUIkits::Event leave;
  leave.type = gUIkits::EventType::MouseLeave;
  chart->widget->handle_event(leave, *chart);
  REQUIRE(chart->attribute("data-chart-hover") == nullptr, "mouse_leave clears hover attribute");
  REQUIRE(render().signature() == poll_frame_end.signature(),
          "mouse_leave restores clean unhovered render commands");

  // 5. Provider failure is surfaced cleanly to Toad without breaking active chart.
  REQUIRE(click(fail_btn), "clicking fail dispatches failing fetch");
  REQUIRE(pump_until_completion(), "failing chart.data/1 request completes with error status");
  box.update();
  REQUIRE(status->text() == "err:upstream_down", "Toad received structured provider error code");
  REQUIRE(provider_calls.load() == 3, "provider ran 3 times (fetch, poll, fail)");

  if (motion_driven) {
    auto& inputs = box.bindings().inputs();
    REQUIRE(inputs.string("sales_run") == "2", "a failed request leaves the current plot in place");
    inputs.set_string("sales_run", "scrub");
    inputs.set_string("playback", "paused");
    inputs.set_string("seek", "75");
    const auto held = render();
    REQUIRE(std::abs(sample() - 0.25f) < 0.001f, "seek samples a paused plot");
    box.update_time(400);
    REQUIRE(render().signature() == held.signature(), "a paused chart holds its geometry");
    REQUIRE(!chart->widget->needs_frame_update(*chart), "paused chart has no local animation loop");
    inputs.set_string("playback", "running");
    inputs.set_string("rate", "2");
    render();
    box.update_time(75);
    render();
    REQUIRE(std::abs(sample() - 0.75f) < 0.001f, "resume at twice the speed");
    gUIkits::motion::set_reduced_motion(box, true);
    render();
    REQUIRE(sample() == 1.0f && !chart->widget->needs_frame_update(*chart),
            "reduced motion presents the final chart immediately");
  }

  service->stop();
  return true;
}

}  // namespace

int main() {
  if (!test_dynamic_toad_fetch_morph_and_hover(false) ||
      !test_dynamic_toad_fetch_morph_and_hover(true)) return EXIT_FAILURE;
  std::cout << "Dynamic Toad chart.data/1 retrieval, eased morphing, and hover tooltip passed\n";
  return EXIT_SUCCESS;
}
