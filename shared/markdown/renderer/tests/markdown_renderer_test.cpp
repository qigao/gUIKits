#include <markdown/renderer.h>
#include <markdown/streaming_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/components/markdown_widget.h>

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void streaming_preview() {
  gUIkits::Box box(nullptr);
  box.set_viewport(640, 800);
  gUIkits::StyleLayerSpec styles;
  using namespace gUIkits::style;
  styles.rule({cls("md-chart-block")}).set({{"width", "600px"}, {"height", "280px"}});
  styles.rule({cls("md-chart-block"), cls("md-code-line")}).apply("hidden");
  box.load_style_layer(styles);
  auto* host = box.create_widget<markdown::StreamingWidget>("div", "stream");
  box.set_root(host);
  auto& widget = *host->widget_as<markdown::StreamingWidget>();
  auto frame = [&](float ms = 0) {
    box.update_time(ms);
    box.update();
  };
  auto append = [&](std::string_view bytes) {
    require(widget.append_markdown(bytes) == gUIkits::MarkdownAppendStatus::Appended, "Append failed");
    frame();
  };
  auto expect = [&](const std::string& state, const std::string& change = "") {
    require(host->child_count() > 0, "Missing chart fence");
    auto* fence = host->child_at(0);
    auto* value = fence->attribute("data-chart-state");
    if (!value || *value != state)
      throw std::runtime_error("Expected " + state + ", got " + (value ? *value : "none") +
                               " for " + widget.markdown());
    auto* operation = fence->attribute("data-chart-update");
    if (!change.empty() && (!operation || *operation != change))
      throw std::runtime_error("Expected " + change + ", got " + (operation ? *operation : "none"));
    require(bool(fence->class_names().count("md-chart-error")) == (state == "error"), "Stale error class");
    require(bool(fence->class_names().count("md-chart-pending")) == (state == "pending"), "Stale pending class");
    require(bool(fence->class_names().count("md-chart-block")) == (state != "error"), "Wrong source visibility");
  };
  auto paint = [&]() {
    gUIkits::RenderCommandList commands(box.renderer_capabilities());
    widget.emit_render_commands(*host, commands);
    return commands.commands().size();
  };

  append("~~~gCharts\n");
  expect("pending");
  auto placeholder = paint();
  require(placeholder > 0 && !box.needs_widget_frame(), "Pending preview spins or has no placeholder");
  append(R"({"xAxis":{"type":"category","data":["A","B","C"]},"yAxis":{"type":"value"},"series":[{"type":"bar","data":[1)");
  expect("pending");
  append("2,3");
  expect("ready", "created");
  require(paint() > placeholder && box.needs_widget_frame(), "First valid data didn't animate");
  append("4");
  expect("ready", "cached");
  append(",5");
  expect("updating", "appended");
  frame(80);
  require(paint() > placeholder && box.needs_widget_frame(), "Missing intermediate animation");
  append("6]}]}");
  expect("updating", "appended");
  append("\n~~~\n");
  expect("completed", "cached");
  append("\nAfter chart 👩🏽‍💻");
  expect("completed", "cached");
  widget.finish_stream();
  frame(500);
  require(!box.needs_widget_frame(), "Finished chart keeps animating");

  widget.begin_stream();
  append("~~~charts\n{\"series\":[{\"type\":\"bar\",\"data\":[1,");
  expect("ready");
  widget.finish_stream();
  frame();
  expect("error");
  require(host->child_at(0)->attribute("title") && host->child_at(0)->child_count(),
          "Final invalid JSON lost its diagnostic or source");
  widget.begin_stream();
  append("~~~echarts\n{incomplete\n~~~\n");
  expect("error");
  widget.begin_stream();
  append("~~~~gchart\n{\"series\":[{\n~~~\n");
  expect("pending");
  append("~~~~\n");
  expect("error");
  widget.begin_stream();
  gUIkits::motion::set_reduced_motion(box, true);
  append(R"md(~~~gcharts
{"series":[{"type":"scatter","data":[[1,2],{"name":"x,]}\"","value":[2,3]},[3,)md");
  expect("ready");
  append("4]]}]}");
  expect("updating", "appended");
  widget.finish_stream();
  frame();
  expect("completed");
  require(paint() > placeholder && !box.needs_widget_frame(), "Reduced motion still requests animation");
  widget.begin_stream();
  append("~~~charts\n" + std::string(65537, 'x'));
  expect("error");
  widget.begin_stream();
  append("~~~mermaid\nflowchart LR\nA[构建] --> B");
  expect("pending");
  append("\nB --");
  expect("ready","created");
  const auto first_edge = paint();
  require(first_edge > placeholder, "Missing the first complete edge");
  append("> C");
  expect("ready","cached");
  require(paint() == first_edge, "Partial node changed the diagram");
  append("\n");
  expect("updating","replaced");
  require(paint() > first_edge, "Missing the second complete edge");
  append("~~~\n");
  expect("completed","created");

  widget.begin_stream();
  append("~~~mermaid\nflowchart TD\nA((Receiving data)) -->|Continue| B{Review required?}\n");
  expect("ready","created");
  auto check_shapes = [&] {
    gUIkits::RenderCommandList drawing(box.renderer_capabilities());
    widget.emit_render_commands(*host,drawing);
    const gUIkits::DrawCircleCommand* circle = nullptr;
    const gUIkits::DrawTextCommand* label = nullptr;
    const gUIkits::DrawTextCommand* edge = nullptr;
    const gUIkits::DrawTextCommand* decision = nullptr;
    for (const auto& command : drawing.commands()) {
      if (const auto* shape = std::get_if<gUIkits::DrawCircleCommand>(&command)) circle = shape;
      if (const auto* text = std::get_if<gUIkits::DrawTextCommand>(&command)) {
        if (text->text == "Receiving data") label = text;
        if (text->text == "Continue") edge = text;
        if (text->text == "Review required?") decision = text;
      }
    }
    require(circle && label && edge && decision, "Missing native flowchart shapes or captions");
    require(label->x > circle->cx - circle->radius + 4, "Text extends past the circle");
    require(edge->y > circle->cy + circle->radius && edge->y + edge->size < decision->y - decision->size,
            "Branch label must sit between nodes");
  };
  check_shapes();
  append("~~~\n");
  expect("completed","created");
  check_shapes();

  widget.begin_stream();
  append("~~~graphviz\ndigraph G {\nA -> B;\n");
  expect("ready","created");
  const auto graph = paint();
  append("B ->\n");
  expect("ready","cached");
  require(paint() == graph, "Incomplete statement cleared the last valid diagram");
  append("~~~\n");
  expect("error");
  widget.begin_stream();
  append("~~~dot\ndigraph G {\nA -> B;\n");
  expect("ready","created");
  append("~~~\n");
  expect("error"); // The preview's synthetic closing brace is never committed.
  for (const std::string body : {
      "mermaid\nflowchart LR\nA --> B",
      "dot\ndigraph G { A -> B; }",
      "info\ninfographic list-grid-badge-card\ndata\n  items\n    - label Revenue\n      value 120"}) {
    widget.begin_stream();
    append("~~~" + body);
    if (body.find("info\n") == 0) expect("ready","created");
    else expect("pending");
    append("\n~~~\n");
    expect("completed", "created");
    require(paint() > placeholder, "Missing diagram commands");
    append("\nNext");
    expect("completed", "cached");
  }
}
}

int main() try {
  streaming_preview();
  gUIkits::Box box(nullptr);
  box.set_viewport(640, 800);
  box.load_style_layer(([] {
    using namespace gUIkits;
    using namespace gUIkits::style;
    StyleLayerSpec layer;
    layer.rule({cls("md-img-loaded")}).set({
        {"width", "64px"},
        {"height", "32px"},
    });
    layer.rule({cls("md-chart-block")}).set({
        {"width", "600px"},
        {"height", "280px"},
    });
    return layer;
  }()));
  auto* host = box.create_widget<gUIkits::MarkdownWidget>("div", "preview", R"md(![Logo](logo.png)

```gCharts
{"xAxis":{"type":"category","data":["A"]},"yAxis":{"type":"value"},"series":[{"type":"scatter","data":[{"value":[0,34],"image":"logo.png"}]}]}
```

```text
Just text
```
)md");
  box.set_root(host);
  auto& widget = *host->widget_as<gUIkits::MarkdownWidget>();
  widget.update(0, *host);
  markdown::Renderer renderer;
  int reads = 0;
  auto load = [&](std::string_view path) {
    require(path == "logo.png", "Unexpected image path");
    ++reads;
    return markdown::Image{"assets/logo.png", {}, 64, 32};
  };
  renderer.rebuild(*host, load);
  box.update();
  require(host->child_count() == 3, "Markdown structure changed");
  require(host->child_at(1)->class_names().count("md-chart-block"), "Image series failed");
  require(!host->child_at(2)->class_names().count("md-chart-block"), "Text treated as chart");
  require(renderer.loaded_image_count() == 1 && reads == 1, "Image was not shared");
  gUIkits::RenderCommandList commands(box.renderer_capabilities());
  renderer.paint(*host, commands);
  const auto images = std::count_if(commands.commands().begin(), commands.commands().end(),
    [](const auto& cmd) {
      const auto* image = std::get_if<gUIkits::DrawImageCommand>(&cmd);
      return image && image->src == "assets/logo.png";
    });
  require(images >= 2, "Both Markdown and chart must emit image commands");
  renderer.detach();
  widget.append_markdown("\nMore text");
  widget.update(0, *host);
  renderer.rebuild(*host);
  require(host->child_at(1)->class_names().count("md-chart-error"),
          "Reused an image-dependent chart without a loader");
  renderer.rebuild(*host, load);
  require(host->child_at(1)->class_names().count("md-chart-block"), "Chart did not recover");
  const int loaded_reads = reads;
  renderer.detach();
  widget.set_markdown("![Logo](logo.png)");
  widget.update(0, *host);
  renderer.rebuild(*host, load);
  require(reads == loaded_reads, "Reprojection reloaded the same image");
  renderer.detach();
  std::string repeated;
  for (int i = 0; i < 65; ++i) repeated += "![Logo](logo.png)\n\n";
  widget.set_markdown(repeated);
  widget.update(0, *host);
  renderer.rebuild(*host, load);
  require(renderer.loaded_image_count() == 65 && reads == loaded_reads,
          "Image cache limit counted repeated references");
  renderer.detach();
  widget.set_markdown(R"md(```charts
{"series":[{"type":"line","data":[1,2]}]}
```

```info
infographic list-grid-badge-card
data
  items
    - label Revenue
      value 120
```
)md");
  widget.update(0, *host);
  renderer.rebuild(*host);
  require(host->child_count() == 2 && host->child_at(0)->class_names().count("md-chart-block") &&
          host->child_at(1)->class_names().count("md-chart-block"), "Chart or infographic alias failed");
  require(!host->child_at(0)->class_names().count("md-diagram-block") &&
          !host->child_at(0)->custom_property("--md-diagram-ratio") &&
          host->child_at(1)->class_names().count("md-diagram-block") &&
          host->child_at(1)->custom_property("--md-diagram-ratio") &&
          host->child_at(1)->custom_property("--md-diagram-max-h"),
          "Only diagram fences supply recording dimensions");
  renderer.detach();
  widget.set_markdown("![Remote](https://example.com/image.png)");
  widget.update(0, *host);
  renderer.rebuild(*host);
  require(renderer.loaded_image_count() == 0, "Document requested an unapproved asset");
  return 0;
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 1;
}
