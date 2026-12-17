#include <markdown/renderer.h>
#include <gUIkits/box.h>
#include <gUIkits/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/widgets/markdown_widget.h>

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}
}

int main() try {
  gUIkits::Box box(nullptr);
  box.set_viewport(640, 800);
  box.load_css(".md-img-loaded { width: 64px; height: 32px; } "
               ".md-chart-block { width: 600px; height: 280px; }");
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
  widget.set_markdown("![Logo](logo.png)");
  widget.update(0, *host);
  renderer.rebuild(*host, load);
  require(reads == 1, "Reprojection reloaded the same image");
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
