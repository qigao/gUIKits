#include <flexUI/application.h>
#include <flexUI/application_toad.h>
#include <flexUI/render_command.h>
#include <flexchart/bar/bar_parser.h>
#include <flexchart/flexui_chart.h>

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>

int main() {
  constexpr auto ui = R"(
    <ui name="DesktopExample" xmlns:on="urn:flexui:event" xmlns:attr="urn:flexui:attribute">
      <main id="content">
        <button id="save" on:click="save_document">Save</button>
        <chart id="sales" spec="sales" on:click="choose_month" attr:aria-label="Monthly revenue"/>
      </main>
    </ui>
  )";
  constexpr auto stylesheet = R"(
    #content { display: flex; flex-direction: column; padding: 16px; }
    #save { width: 120px; height: 36px; }
    #sales { display: block; width: 100%; height: 300px; --chart-accent: #2563eb; }
  )";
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
        map {type: "set_attribute", target: event.target, name: "data-chart-rows",
             value: "[{\"id\":\"jan\",\"month\":\"Jan\",\"series\":\"Retail\",\"revenue\":70}]"}
      )};
    };
    export("save_document"); export("choose_month");
  )";

  std::string error;
  const auto sales = flex::chart::bar_chart_parse_ast(R"(
    bar {
      title: "Revenue"
      x: "month"
      y: "revenue"
      color: "series"
      data {
        { "id": "jan", "month": "Jan", "series": "Retail", "revenue": 35 }
        { "id": "feb", "month": "Feb", "series": "Wholesale", "revenue": 84 }
      }
    }
  )", error);
  if (!sales) {
    std::cerr << error << '\n';
    return EXIT_FAILURE;
  }
  auto registry = flexUI::WidgetRegistry::builtins();
  if (const auto registration = flex::modules::chart::register_chart_widget(
          registry, [sales](std::string_view name) { return name == "sales" ? sales : nullptr; })) {
    std::cerr << registration.message << '\n';
    return EXIT_FAILURE;
  }

  flexUI::ToadControllerOptions script_options;
  script_options.execution_mode = flexUI::ToadExecutionMode::Interpreter;

  flexUI::DesktopApplicationBuilder builder(nullptr);
  builder.xml_entry(ui)
      .widget_registry(std::move(registry))
      .stylesheet(stylesheet)
      .script(controller, flexUI::make_toad_desktop_module_factory(script_options),
              "desktop-example");

  auto built = builder.build();
  if (!built) {
    std::cerr << "application build failed at stage " << static_cast<int>(built.error.stage) << ": "
              << built.error.message << '\n';
    return EXIT_FAILURE;
  }

  auto& box = built.application->box();
  auto *save = box.get_by_id("save");
  auto *chart = box.get_by_id("sales");
  if (!save || !chart || !chart->widget || !built.application->controller()) {
    std::cerr << "application did not publish the required UI/controller state\n";
    return EXIT_FAILURE;
  }

  const auto click = [&](float x, float y) {
    auto down = flexUI::Event::mouse_down(x, y);
    auto up = flexUI::Event::mouse_up(x, y);
    const auto pressed = built.application->dispatch_event(down);
    const auto released = pressed ? built.application->dispatch_event(up) : pressed;
    if (!released) std::cerr << released.error.message << '\n';
    return static_cast<bool>(released);
  };
  const auto render = [&] {
    box.update();
    flexUI::RenderCommandList commands(box.renderer_capabilities());
    chart->widget->emit_render_commands(*chart, commands);
    return commands.signature();
  };
  const auto find_jan = [&]() -> std::optional<flexUI::Event> {
    for (float y = 1; y < chart->height(); y += 3) {
      for (float x = 1; x < chart->width(); x += 3) {
        auto event = flexUI::Event::mouse_up(chart->absolute_x() + x, chart->absolute_y() + y);
        const auto item = chart->widget->activated_item(*chart, event);
        if (item && item->id == "jan") return event;
      }
    }
    return std::nullopt;
  };

  box.set_viewport(640.0f, 380.0f);
  const auto wide = render();
  if (!click(save->absolute_x() + 12, save->absolute_y() + 12) || save->text() != "Saved") {
    return EXIT_FAILURE;
  }
  box.set_viewport(320.0f, 380.0f);
  if (render() == wide) {
    std::cerr << "Chart did not reflow after resize\n";
    return EXIT_FAILURE;
  }
  const auto january = find_jan();
  if (!january || !click(january->x, january->y)) {
    std::cerr << "Chart data point was not routed to Toad\n";
    return EXIT_FAILURE;
  }
  const auto updated = render();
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
  chart->set_attribute("data-chart-rows", "[{}]");
  if (render() != updated || !chart->attribute("data-chart-error")) {
    std::cerr << "Invalid chart data did not preserve the current plot\n";
    return EXIT_FAILURE;
  }

  std::cout << "XML chart reflow, Toad selection and chart data replacement passed\n";
  return EXIT_SUCCESS;
}
