#include <gUIkits/components/registry.h>
#include <gUIkits/application/application.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/presets/daisyui.h>
#include <gUIkits/render_command.h>
#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>

int main() {
  constexpr auto ui = R"(
    <ui name="DesktopExample" xmlns:on="urn:guikits:event" xmlns:attr="urn:guikits:attribute">
      <main id="content" class="daisy-ui flex flex-col gap-3 p-4" data-theme="nord">
        <button id="save" class="btn btn-primary" on:click="save_document">Save</button>
        <chart id="sales" class="card w-full" spec="sales" on:click="choose_month"
               attr:aria-label="Monthly revenue" />
      </main>
    </ui>
  )";
  const auto styles_layer = ([] {
    using namespace gUIkits;
    using namespace gUIkits::style;
    StyleLayerSpec layer;
    layer.rule({id("content")}).set("background-color", "var(--color-base-200)");
    layer.rule({id("save")}).set({{"width", "120px"}, {"box-sizing", "border-box"}});
    layer.rule({id("sales")}).set({
        {"display", "block"},
        {"box-sizing", "border-box"},
        {"height", "300px"},
        {"--chart-accent", "var(--color-primary)"},
        {"--chart-axis-color", "var(--daisy-muted)"},
    });
    return layer;
  }());
  constexpr auto controller = R"(
    function save_document(event) {
      return map {mutations: list(map {type: "set_text", target: event.target, text: "Saved"})};
    };
    function choose_month(event) {
      if (!event.item_present) { return null; };
      if (event.item_id != "jan" || event.series_id != "Retail" || event.item_value != 35) {
        throw "Unexpected chart data point";
      };
      return map {mutations: list(
        map {type: "set_attribute", target: event.target, name: "data-chart-selection", value: event.item_id},
        map {type: "set_attribute", target: event.target, name: "data-chart-option",
             value: "{\"option\":{\"series\":[{\"name\":\"Retail\",\"type\":\"bar\",\"data\":[{\"id\":\"jan\",\"name\":\"Jan\",\"value\":[0,70]}]},{\"name\":\"Wholesale\",\"type\":\"bar\",\"data\":[{\"id\":\"feb\",\"name\":\"Feb\",\"value\":[1,84]}]}]},\"notMerge\":false}"}
      )};
    };
    export("save_document"); export("choose_month");
  )";

  std::string error;
  gChart::Option parsed_sales;
  if (!gChart::parse_option(R"json({
    "title": { "text": "Revenue" },
    "legend": { "show": true },
    "xAxis": { "type": "category", "data": ["Jan", "Feb"] },
    "yAxis": { "type": "value" },
    "series": [
      { "name": "Retail", "type": "bar", "data": [{ "id": "jan", "name": "Jan", "value": [0, 35] }] },
      { "name": "Wholesale", "type": "bar", "data": [{ "id": "feb", "name": "Feb", "value": [1, 84] }] }
    ]
  })json", parsed_sales, error)) {
    std::cerr << error << '\n';
    return EXIT_FAILURE;
  }
  const auto sales = std::make_shared<gChart::Option>(std::move(parsed_sales));
  auto registry = gUIkits::components::standard_registry();
  if (const auto registration = gChart::api::register_chart_widget(
          registry, [sales](std::string_view name) { return name == "sales" ? sales : nullptr; })) {
    std::cerr << registration.message << '\n';
    return EXIT_FAILURE;
  }

  gUIkits::ToadControllerOptions script_options;
  script_options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;

  gUIkits::DesktopApplicationBuilder builder(nullptr);
  builder.widget_registry(gUIkits::components::standard_registry());
  builder.xml_entry(ui)
      .widget_registry(std::move(registry))
      .style_layer(gUIkits::daisyui_style_layer()).style_layer(styles_layer)
      .script(controller, gUIkits::make_toad_desktop_module_factory(script_options),
              "desktop-example");

  auto built = builder.build();
  if (!built) {
    std::cerr << "application build failed at stage " << static_cast<int>(built.error.stage) << ": "
              << built.error.message << '\n';
    return EXIT_FAILURE;
  }

  auto& box = built.application->box();
  auto *content = box.get_by_id("content");
  auto *save = box.get_by_id("save");
  auto *chart = box.get_by_id("sales");
  if (!content || !save || !chart || !chart->widget || !built.application->controller()) {
    std::cerr << "application did not publish the required UI/controller state\n";
    return EXIT_FAILURE;
  }

  const auto click = [&](float x, float y) {
    auto down = gUIkits::Event::mouse_down(x, y);
    auto up = gUIkits::Event::mouse_up(x, y);
    const auto pressed = built.application->dispatch_event(down);
    const auto released = pressed ? built.application->dispatch_event(up) : pressed;
    if (!released) std::cerr << released.error.message << '\n';
    return static_cast<bool>(released);
  };
  const auto render = [&] {
    box.update();
    gUIkits::RenderCommandList commands(box.renderer_capabilities());
    chart->widget->emit_render_commands(*chart, commands);
    return commands;
  };
  const auto draws_bar_with = [](const gUIkits::RenderCommandList &commands, gUIkits::Color color) {
    return std::any_of(commands.commands().begin(), commands.commands().end(), [&](const auto &command) {
      const auto *path = std::get_if<gUIkits::FillPathCommand>(&command);
      return path && path->paint.type == gUIkits::Paint::Type::Solid && path->paint.color == color;
    });
  };
  const auto find_jan = [&]() -> std::optional<gUIkits::Event> {
    for (float y = 1; y < chart->height(); y += 3) {
      for (float x = 1; x < chart->width(); x += 3) {
        auto event = gUIkits::Event::mouse_up(chart->absolute_x() + x, chart->absolute_y() + y);
        const auto item = chart->widget->activated_item(*chart, event);
        if (item && item->id == "jan") return event;
      }
    }
    return std::nullopt;
  };

  box.set_viewport(640.0f, 380.0f);
  const auto wide = render();
  const auto *theme = content->attribute("data-theme");
  const auto primary = save->computed_style().get_variable_color("--color-primary", {});
  const auto button_background = save->computed_style().background_color;
  if (!theme || *theme != "nord" || primary == gUIkits::Color{} || primary != button_background) {
    std::cerr << "The Nord theme did not style the native Save button\n";
    return EXIT_FAILURE;
  }
  content->set_attribute("data-theme", "dracula");
  const auto dark = render();
  const auto dark_primary = chart->computed_style().get_variable_color("--color-primary", {});
  if (!draws_bar_with(wide, primary) || dark_primary == primary || !draws_bar_with(dark, dark_primary)) {
    std::cerr << "The chart did not repaint its first series from the DaisyUI theme\n";
    return EXIT_FAILURE;
  }
  content->set_attribute("data-theme", "nord");
  if (!click(save->absolute_x() + 12, save->absolute_y() + 12) || save->text() != "Saved") {
    return EXIT_FAILURE;
  }
  box.set_viewport(320.0f, 380.0f);
  if (render().signature() == wide.signature()) {
    std::cerr << "Chart did not reflow after resize\n";
    return EXIT_FAILURE;
  }
  const auto january = find_jan();
  if (!january || !click(january->x, january->y)) {
    std::cerr << "Chart data point was not routed to Toad\n";
    return EXIT_FAILURE;
  }
  const auto updated = render().signature();
  const auto selected = chart->attribute("data-chart-selection");
  const auto replacement = find_jan();
  const auto item = replacement ? chart->widget->activated_item(*chart, *replacement) : std::nullopt;
  if (!selected || *selected != "jan" || !item || item->value != 70) {
    const auto* chart_error = chart->attribute("data-chart-error");
    std::cerr << "Toad chart update did not publish the replacement data (selection "
              << (selected ? *selected : "missing") << ", value "
              << (item ? std::to_string(item->value) : "missing") << ")\n";
    if (chart_error) std::cerr << *chart_error << '\n';
    return EXIT_FAILURE;
  }
  // Fail-fast: malformed data-chart-option must throw instead of silently swallowing
  chart->set_attribute("data-chart-option", "{not-json");
  bool threw_bad_json = false;
  try {
    (void)render();
  } catch (const std::exception&) {
    threw_bad_json = true;
  }
  if (!threw_bad_json) {
    std::cerr << "Invalid chart JSON should fail fast\n";
    return EXIT_FAILURE;
  }

  // Test 2: Zero-spec JS-like Toad ECharts API (setOption, merge patch, appendData,
  // dispatchAction, theme switch, multi-chart group connect, clear, and error reporting)
  {
    constexpr auto js_ui = R"(
      <ui name="ToadEChartsJsApi" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding">
        <main id="root" class="flex flex-col gap-2 p-3">
          <div class="flex gap-2">
            <button id="btn-init" on:click="init_kline">Init</button>
            <button id="btn-patch" on:click="patch_title">Patch</button>
            <button id="btn-append" on:click="append_tick">Append</button>
            <button id="btn-zoom" on:click="zoom_window">Zoom</button>
            <button id="btn-theme" on:click="switch_dark">Dark</button>
            <button id="btn-clear" on:click="clear_chart">Clear</button>
          </div>
          <chart id="kline" class="w-full" group="desk" bind:value="$kline_cmd" />
        </main>
      </ui>
    )";
    const auto js_styles_layer = ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({{"width", "100%"}, {"height", "100%"}});
      layer.rule({id("kline")}).set({{"display", "block"}, {"height", "280px"}});
      return layer;
    }());
    constexpr auto js_toad = R"toad(
      var seq = 0;

      function init_kline(event) {
        var opt = "{\"title\":{\"text\":\"AAPL\"},\"legend\":{\"show\":true},\"xAxis\":{\"type\":\"category\",\"data\":[\"D1\",\"D2\",\"D3\",\"D4\"]},\"yAxis\":{\"type\":\"value\",\"scale\":true},\"dataZoom\":[{\"type\":\"inside\",\"start\":0,\"end\":100}],\"series\":[{\"name\":\"K\",\"type\":\"candlestick\",\"data\":[[100,108,98,110],[108,104,101,111],[104,114,103,116],[114,118,112,120]]},{\"name\":\"MA5\",\"type\":\"line\",\"data\":[104,106,109,113]}]}";
        return map { mutations: list(map { type: "set_binding_string", name: "kline_cmd", value: opt }) };
      };

      function patch_title(event) {
        var patch = "{\"option\":{\"title\":{\"text\":\"AAPL Live\"}},\"notMerge\":false}";
        return map { mutations: list(map { type: "set_binding_string", name: "kline_cmd", value: patch }) };
      };

      function append_tick(event) {
        seq = seq + 1;
        var payload = "{\"append\":{\"seriesIndex\":1,\"data\":[121]},\"seq\":" + to_str(seq) + "}";
        return map { mutations: list(map { type: "set_binding_string", name: "kline_cmd", value: payload }) };
      };

      function zoom_window(event) {
        var actions = "{\"actions\":[{\"type\":\"dataZoom\",\"start\":25,\"end\":100},{\"type\":\"legendToggleSelect\",\"name\":\"MA5\"}]}";
        return map { mutations: list(map { type: "set_binding_string", name: "kline_cmd", value: actions }) };
      };

      function switch_dark(event) {
        return map { mutations: list(map { type: "set_binding_string", name: "kline_cmd", value: "{\"theme\":\"dark\"}" }) };
      };

      function clear_chart(event) {
        return map { mutations: list(map { type: "set_binding_string", name: "kline_cmd", value: "{\"clear\":true}" }) };
      };

      export("init_kline");
      export("patch_title");
      export("append_tick");
      export("zoom_window");
      export("switch_dark");
      export("clear_chart");
    )toad";

    auto reg2 = gUIkits::components::standard_registry();
    if (const auto r = gChart::api::register_chart_widget(reg2)) {
      std::cerr << "Zero-spec register_chart_widget failed: " << r.message << '\n';
      return EXIT_FAILURE;
    }

    gUIkits::DesktopApplicationBuilder b2(nullptr);
    b2.widget_registry(gUIkits::components::standard_registry());
    b2.xml_entry(js_ui)
      .widget_registry(std::move(reg2))
      .style_layer(js_styles_layer)
      .binding_input_string("kline_cmd", "")
      .script(js_toad, gUIkits::make_toad_desktop_module_factory(script_options), "toad-echarts-js");

    auto app2 = b2.build();
    if (!app2) {
      std::cerr << "JS-like Toad app build failed: " << app2.error.message << '\n';
      return EXIT_FAILURE;
    }
    auto &box2 = app2.application->box();
    box2.set_viewport(640.0f, 360.0f);
    box2.update();

    auto *kline = box2.get_by_id("kline");
    if (!kline || !kline->widget) {
      std::cerr << "Missing zero-spec <chart id='kline'/>\n";
      return EXIT_FAILURE;
    }
    auto render2 = [&]() {
      box2.update();
      gUIkits::RenderCommandList cmds(box2.renderer_capabilities());
      kline->widget->emit_render_commands(*kline, cmds);
      return cmds;
    };
    auto has_text2 = [](const gUIkits::RenderCommandList &cmds, std::string_view label) {
      return std::any_of(cmds.commands().begin(), cmds.commands().end(), [&](const auto &c) {
        const auto *t = std::get_if<gUIkits::DrawTextCommand>(&c);
        return t && t->text == label;
      });
    };
    auto press_btn = [&](const char *id) {
      auto *btn = box2.get_by_id(id);
      if (!btn) return false;
      box2.set_focus(btn);
      auto d = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
      auto u = gUIkits::Event::key_up(gUIkits::KeyCode::Enter);
      return static_cast<bool>(app2.application->dispatch_event(d)) &&
             static_cast<bool>(app2.application->dispatch_event(u));
    };

    const auto empty_sig = render2().signature();
    if (!press_btn("btn-init")) { std::cerr << "Failed btn-init\n"; return EXIT_FAILURE; }
    const auto after_init = render2();
    if (after_init.signature() == empty_sig || !has_text2(after_init, "AAPL") ||
        kline->attribute("data-chart-error") != nullptr) {
      std::cerr << "Toad setOption did not render AAPL candlestick chart\n";
      return EXIT_FAILURE;
    }

    if (!press_btn("btn-patch")) { std::cerr << "Failed btn-patch\n"; return EXIT_FAILURE; }
    const auto after_patch = render2();
    if (!has_text2(after_patch, "AAPL Live") || after_patch.signature() == after_init.signature()) {
      std::cerr << "Toad notMerge=false patch did not update title while preserving series\n";
      return EXIT_FAILURE;
    }

    if (!press_btn("btn-append")) { std::cerr << "Failed btn-append\n"; return EXIT_FAILURE; }
    const auto after_append = render2();
    if (after_append.signature() == after_patch.signature() || kline->attribute("data-chart-error") != nullptr) {
      std::cerr << "Toad appendData did not update chart geometry\n";
      return EXIT_FAILURE;
    }

    if (!press_btn("btn-zoom")) { std::cerr << "Failed btn-zoom\n"; return EXIT_FAILURE; }
    const auto after_zoom = render2();
    if (after_zoom.signature() == after_append.signature() || kline->attribute("data-chart-error") != nullptr) {
      std::cerr << "Toad dispatchAction batch (dataZoom + legendToggleSelect) did not update chart\n";
      return EXIT_FAILURE;
    }

    if (!press_btn("btn-theme")) { std::cerr << "Failed btn-theme\n"; return EXIT_FAILURE; }
    const auto after_dark = render2();
    if (after_dark.signature() == after_zoom.signature()) {
      std::cerr << "Toad data-chart-theme='dark' did not repaint with dark theme\n";
      return EXIT_FAILURE;
    }

    if (!press_btn("btn-clear")) { std::cerr << "Failed btn-clear\n"; return EXIT_FAILURE; }
    const auto after_clear = render2();
    if (has_text2(after_clear, "AAPL Live") || after_clear.signature() == after_dark.signature()) {
      std::cerr << "Toad data-chart-clear did not clear chart\n";
      return EXIT_FAILURE;
    }

    // Fail-fast: malformed option payload must throw directly
    kline->set_attribute("data-chart-option", "{not-json");
    bool threw2 = false;
    try {
      (void)render2();
    } catch (const std::exception&) {
      threw2 = true;
    }
    if (!threw2) {
      std::cerr << "Malformed data-chart-option should fail fast\n";
      return EXIT_FAILURE;
    }
  }

  // Test 3: Direct generic XML `bind:attr-data-chart-option` and `bind:attr-data-chart-theme`
  {
    constexpr auto attr_ui = R"(
      <ui name="ToadAttrChart" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding">
        <main id="root" class="flex flex-col gap-2">
          <button id="btn-go" on:click="apply_chart">Go</button>
          <chart id="attr-chart"
                 bind:attr-data-chart-option="$chart_opt"
                 bind:attr-data-chart-theme="$chart_theme" />
        </main>
      </ui>
    )";
    const auto attr_styles_layer = ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({{"width", "100%"}, {"height", "100%"}});
      layer.rule({id("attr-chart")}).set({{"display", "block"}, {"height", "260px"}});
      return layer;
    }());
    constexpr auto attr_toad = R"toad(
      function apply_chart(event) {
        return map { mutations: list(
          map { type: "set_binding_string", name: "chart_opt", value: "{\"title\":{\"text\":\"Bound Attr Chart\"},\"xAxis\":{\"type\":\"category\",\"data\":[\"A\",\"B\"]},\"yAxis\":{\"type\":\"value\",\"axisLabel\":{\"formatter\":\"{value|compact}\"}},\"series\":[{\"type\":\"bar\",\"data\":[1200,3500]}]}" },
          map { type: "set_binding_string", name: "chart_theme", value: "dark" }
        )};
      };
      export("apply_chart");
    )toad";

    auto reg3 = gUIkits::components::standard_registry();
    if (const auto r = gChart::api::register_chart_widget(reg3)) {
      std::cerr << "register_chart_widget failed: " << r.message << '\n';
      return EXIT_FAILURE;
    }
    gUIkits::DesktopApplicationBuilder b3(nullptr);
    b3.widget_registry(gUIkits::components::standard_registry());
    b3.xml_entry(attr_ui)
      .widget_registry(std::move(reg3))
      .style_layer(attr_styles_layer)
      .binding_input_string("chart_opt", "")
      .binding_input_string("chart_theme", "default")
      .script(attr_toad, gUIkits::make_toad_desktop_module_factory(script_options), "toad-attr-chart");
    auto built3 = b3.build();
    if (!built3) {
      std::cerr << "ToadAttrChart build failed: " << built3.error.message << '\n';
      return EXIT_FAILURE;
    }
    auto& box3 = built3.application->box();
    box3.set_viewport(640.0f, 360.0f);
    box3.update();
    auto* goBtn = box3.get_by_id("btn-go");
    auto* attrChart = box3.get_by_id("attr-chart");
    if (!goBtn || !attrChart || !attrChart->widget) {
      std::cerr << "Missing elements in ToadAttrChart\n";
      return EXIT_FAILURE;
    }
    box3.set_focus(goBtn);
    auto d = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
    auto u = gUIkits::Event::key_up(gUIkits::KeyCode::Enter);
    if (!built3.application->dispatch_event(d) || !built3.application->dispatch_event(u)) {
      std::cerr << "Failed to activate btn-go in ToadAttrChart\n";
      return EXIT_FAILURE;
    }
    box3.update();
    gUIkits::RenderCommandList cmds3(box3.renderer_capabilities());
    attrChart->widget->emit_render_commands(*attrChart, cmds3);
    const auto has_lbl = [&](std::string_view needle) {
      return std::any_of(cmds3.commands().begin(), cmds3.commands().end(), [&](const auto& cmd) {
        const auto* t = std::get_if<gUIkits::DrawTextCommand>(&cmd);
        return t && t->text.find(needle) != std::string::npos;
      });
    };
    const auto* theme3 = attrChart->attribute("data-chart-theme");
    if (!theme3 || *theme3 != "dark" || !has_lbl("Bound Attr Chart") || !has_lbl("K")) {
      std::cerr << "Direct XML bind:attr-data-chart-* or {value|compact} formatter did not take effect\n";
      return EXIT_FAILURE;
    }
  }

  // Test 4: XML owns chart-family structure, CSS owns layout, Toad owns
  // source/selection/actions, and the native Motion camera stays in the widget.
  {
    constexpr auto family_ui = R"xml(
      <ui name="ToadChartFamily" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding">
        <main id="family-root" class="flex flex-col gap-2">
          <div class="flex gap-2">
            <button id="family-control" on:click="control_family">Control views</button>
            <button id="family-replace" on:click="replace_diagram">Replace diagram</button>
          </div>
          <diagram id="family-diagram" kind="flowchart"
                   bind:value="$diagram_source"
                   bind:selected="$diagram_selection"
                   bind:attr-data-diagram-action="$diagram_action" />
          <infographic id="family-infographic"
                       bind:value="$infographic_source"
                       bind:selected="$infographic_selection"
                       bind:attr-data-infographic-action="$infographic_action" />
          <p id="family-status" bind:text="$family_status" />
        </main>
      </ui>
    )xml";
    const auto family_styles = ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("family-root")}).set({{"width", "100%"}, {"height", "100%"}});
      layer.rule({id("family-diagram")}).set({
          {"display", "block"}, {"height", "240px"},
          {"--spring-frequency", "24"}, {"--spring-damping", "0.86"},
      });
      layer.rule({id("family-infographic")}).set({
          {"display", "block"}, {"height", "240px"},
          {"--spring-frequency", "24"}, {"--spring-damping", "0.86"},
      });
      return layer;
    }());
    constexpr auto family_toad = R"toad(
      function control_family(event) {
        return map {mutations: list(
          map {type: "set_binding_string", name: "diagram_selection", value: "A"},
          map {type: "set_binding_string", name: "diagram_action", value: "focus:A"},
          map {type: "set_binding_string", name: "infographic_selection", value: "Revenue"},
          map {type: "set_binding_string", name: "infographic_action", value: "zoom-in"},
          map {type: "set_binding_string", name: "family_status", value: "Toad controls both native views"}
        )};
      };

      function replace_diagram(event) {
        return map {mutations: list(
          map {type: "set_binding_string", name: "diagram_source", value: "flowchart LR X[Changed] --> Y[Live]"},
          map {type: "set_binding_string", name: "diagram_selection", value: "X"},
          map {type: "set_binding_string", name: "diagram_action", value: "reset"}
        )};
      };

      export("control_family");
      export("replace_diagram");
    )toad";
    constexpr auto diagram_source = "flowchart LR A[Alpha] --> B[Beta]";
    constexpr auto infographic_source = R"info(infographic list-grid-badge-card
data
  items
    - label Revenue
      value 120
    - label Accounts
      value 84
)info";

    auto family_registry = gUIkits::components::standard_registry();
    if (const auto registered = gChart::api::register_all_chart_widgets(family_registry)) {
      std::cerr << "register_all_chart_widgets failed: " << registered.message << '\n';
      return EXIT_FAILURE;
    }
    gUIkits::DesktopApplicationBuilder family_builder(nullptr);
    family_builder.xml_entry(family_ui)
        .widget_registry(std::move(family_registry))
        .style_layer(family_styles)
        .binding_input_string("diagram_source", diagram_source)
        .binding_input_string("diagram_selection", "")
        .binding_input_string("diagram_action", "")
        .binding_input_string("infographic_source", infographic_source)
        .binding_input_string("infographic_selection", "")
        .binding_input_string("infographic_action", "")
        .binding_input_string("family_status", "Ready")
        .script(family_toad, gUIkits::make_toad_desktop_module_factory(script_options),
                "toad-chart-family");
    auto family_built = family_builder.build();
    if (!family_built) {
      std::cerr << "ToadChartFamily build failed: " << family_built.error.message << '\n';
      return EXIT_FAILURE;
    }
    auto& family_box = family_built.application->box();
    family_box.set_viewport(720.0f, 560.0f);
    family_box.update();
    auto* diagram = family_box.get_by_id("family-diagram");
    auto* infographic = family_box.get_by_id("family-infographic");
    auto render_widget = [&](gUIkits::Element* element) {
      family_box.update();
      gUIkits::RenderCommandList commands(family_box.renderer_capabilities());
      element->widget->emit_render_commands(*element, commands);
      return commands;
    };
    const auto contains_text = [](const gUIkits::RenderCommandList& commands,
                                  std::string_view expected) {
      return std::any_of(commands.commands().begin(), commands.commands().end(),
                         [&](const auto& command) {
        const auto* text = std::get_if<gUIkits::DrawTextCommand>(&command);
        return text && text->text == expected;
      });
    };
    auto activate_family = [&](const char* id) {
      auto* button = family_box.get_by_id(id);
      if (!button) return false;
      family_box.set_focus(button);
      auto down = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
      auto up = gUIkits::Event::key_up(gUIkits::KeyCode::Enter);
      return static_cast<bool>(family_built.application->dispatch_event(down)) &&
             static_cast<bool>(family_built.application->dispatch_event(up));
    };

    if (!diagram || !diagram->widget || !infographic || !infographic->widget ||
        !contains_text(render_widget(diagram), "Alpha") ||
        !contains_text(render_widget(infographic), "Revenue")) {
      std::cerr << "Declarative diagram/infographic sources did not render\n";
      return EXIT_FAILURE;
    }
    if (!activate_family("family-control")) {
      std::cerr << "Failed to dispatch Toad chart-family controls\n";
      return EXIT_FAILURE;
    }
    (void)render_widget(diagram);
    (void)render_widget(infographic);
    const auto* diagram_selection = diagram->attribute("data-diagram-selection");
    const auto* infographic_selection = infographic->attribute("data-infographic-selection");
    const auto* infographic_zoom = infographic->attribute("data-infographic-zoom");
    const auto* status = family_box.get_by_id("family-status");
    if (!diagram_selection || *diagram_selection != "A" ||
        !infographic_selection || *infographic_selection != "Revenue" ||
        !infographic_zoom || std::stof(*infographic_zoom) <= 1.0f ||
        !status || status->text() != "Toad controls both native views") {
      std::cerr << "Toad selection/action bindings did not reach native chart-family widgets\n";
      return EXIT_FAILURE;
    }
    if (!activate_family("family-replace")) {
      std::cerr << "Failed to replace diagram source through Toad\n";
      return EXIT_FAILURE;
    }
    const auto replaced = render_widget(diagram);
    if (!contains_text(replaced, "Changed") || !contains_text(replaced, "Live")) {
      std::cerr << "Toad bind:value did not rebuild the native diagram\n";
      return EXIT_FAILURE;
    }
  }

  std::cout << "XML/CSS/Toad/Motion chart, diagram, and infographic controls passed\n";
  return EXIT_SUCCESS;
}
