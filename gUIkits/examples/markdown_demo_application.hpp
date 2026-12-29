#pragma once

/*
 * gUIkits - Embedded Lucid Markdown editor with a live preview
 */
#include <gUIkits/components/registry.h>
#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/components/markdown_widget.h>
#include <markdown/streaming_widget.h>
#include "fonts/emoji_font.h"
#include <editor_widget.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

namespace {

namespace fs = std::filesystem;

constexpr auto demo_markdown = R"md(# gUIkits Markdown Renderer

Edit **Markdown** to update the preview.

Unicode emoji: 🇸🇬 👍🏽 👩🏽‍💻 ❤️

## Features

- **Editing** with Tree-sitter highlighting
- **Preview** rendered by `MarkdownWidget`
- **Styling** through native Tailwind

### Live chart

```gcharts
{
  "xAxis": {"type":"category", "data":["Mon","Tue","Wed","Thu","Fri"]},
  "yAxis": {"type":"value"},
  "series": [{"type":"bar", "data":[24,38,31,52,46]}]
}
```

### C example

```c
#include <stdio.h>

int main(void) {
    printf("Hello, World!\n");
    return 0;
}
```

### JSON example

```json
{
  "name": "gUIkits",
  "features": ["editing", "preview"],
  "active": true
}
```

> This is a blockquote showing support for block structures.

---

Enjoy using Markdown in your gUIkits applications!
)md";

constexpr auto demo_xml = R"(
    <ui name="Markdown Demo">
        <main id="root">
            <section class="pane">
                <div class="pane-label">Markdown source</div>
                <text-editor id="source" aria-label="Markdown source" focusable="true"/>
            </section>
            <section class="pane">
                <div class="pane-label">Live preview</div>
                <div id="preview" role="region" aria-label="Live preview" tabindex="0">
                    <markdown-stream id="markdown"/>
                </div>
            </section>
        </main>
    </ui>
)";

inline gUIkits::StyleLayerSpec demo_styles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("root")}).apply("w-full h-full bg-[#1e2227] text-[#abb2bf] flex gap-[1px]");
  layer.rule({cls("pane")}).apply("min-w-[0] min-h-[0] flex bg-[#21252b]").set({
      {"flex", "1 1 0px"},
      {"flex-direction", "column"},
  });
  layer.rule({cls("pane-label")}).apply("text-[#e1e7f3] text-[14px] shrink-0").set({
      {"padding", "10px 16px"},
      {"border-bottom", "1px solid #3e4451"},
      {"font-weight", "700"},
  });
  layer.rule({
      {id("source")},
      {id("preview")}
  }).apply("min-h-[0]").set("flex", "1");
  layer.rule({id("source")}).apply("text-[15px]").set({
      {"background", "#171a25"},
      {"--editor-keyword", "#82bfff"},
      {"--editor-type", "#d4adf2"},
      {"--editor-constant", "#f0b78b"},
      {"--editor-string", "#a3d58e"},
      {"--editor-function", "#76ced7"},
      {"--editor-comment", "#99a6be"},
      {"--editor-punctuation", "#8f9bb3"},
  });
  layer.rule({
      {id("source").state("focus-visible")},
      {id("preview").state("focus-visible")}
  }).set({
      {"outline", "2px solid #61afef"},
      {"outline-offset", "-2px"},
  });
  layer.rule({id("preview")}).apply("overflow-auto").set("padding", "16px 24px");
  layer.rule({id("root")}).max_width(840.0f).apply("flex-col");
  layer.rule({id("preview")}).max_width(840.0f).set("padding", "12px 16px");
  layer.rule({id("markdown")}).apply("w-full flex flex-col");
  layer.rule({
      {cls("md-p")},
      {cls("md-header")}
  }).apply("flex flex-row items-center flex-wrap mb-[8px] shrink-0").set("white-space", "pre-wrap");
  layer.rule({cls("h1")}).apply("text-[28px] pb-[12px] mb-[16px] text-[#61afef]").set({
      {"border-bottom", "1px solid #3e4451"},
      {"font-weight", "700"},
  });
  layer.rule({cls("h2")}).apply("text-[22px] mt-[16px] mb-[10px] text-[#98c379]").set("font-weight", "700");
  layer.rule({cls("h3")}).apply("text-[18px] mt-[12px] mb-[8px] text-[#d19a66]").set("font-weight", "700");
  layer.rule({cls("md-quote")}).apply("flex flex-col mb-[15px] bg-[#2c313a] text-[#abb2bf]").set({
      {"border-left", "4px solid #528bff"},
      {"padding", "12px 20px"},
      {"font-style", "italic"},
  });
  layer.rule({cls("md-code-block")}).apply("flex flex-col bg-[#1e1e2e] rounded-[8px] mb-[12px] text-[#cdd6f4] shrink-0").set({
      {"padding", "16px 20px 20px 20px"},
      {"border", "1px solid #45475a"},
      {"font-family", "LucidMono"},
      {"font-size", "14px"},
      {"box-shadow", "0 4px 12px rgba(0, 0, 0, 0.4)"},
  });
  layer.rule({cls("md-code-line")}).apply("flex shrink-0 h-[22px]");
  layer.rule({cls("md-chart-block")}).apply("w-full h-[280px] shrink-0").set("padding", "0px");
  layer.rule({cls("md-chart-block"), cls("md-code-line")}).apply("hidden");
  layer.rule({cls("md-chart-error")}).set("padding-top", "32px");
  layer.rule({cls("md-code-line"), tag("span")}).apply("shrink-0").set("white-space", "pre");
  layer.rule({cls("hl-keyword")}).apply("text-[#c678dd]");
  layer.rule({cls("hl-type")}).apply("text-[#e5c07b]");
  layer.rule({cls("hl-string")}).apply("text-[#98c379]");
  layer.rule({cls("hl-number")}).apply("text-[#d19a66]");
  layer.rule({cls("hl-comment")}).apply("text-[#5c6370]").set("font-style", "italic");
  layer.rule({cls("hl-preproc")}).apply("text-[#e06c75]");
  layer.rule({cls("hl-operator")}).apply("text-[#56b6c2]");
  layer.rule({cls("hl-plain")}).apply("text-[#abb2bf]");
  layer.rule({cls("md-code")}).apply("bg-[#373244] rounded-[4px] text-[#dfb9ee] shrink-0").set({
      {"padding", "2px 6px"},
      {"font-family", "LucidMono"},
  });
  layer.rule({
      {cls("md-ul")},
      {cls("md-ol")}
  }).apply("flex flex-col mb-[8px] pl-[20px] shrink-0");
  layer.rule({cls("md-li")}).apply("flex flex-col shrink-0");
  layer.rule({cls("md-hr")}).apply("h-[2px] bg-[#3e4451] shrink-0").set("margin", "25px 0");
  layer.rule({cls("md-strong")}).apply("text-[#e06c75] shrink-0").set({
      {"font-weight", "700"},
      {"margin", "0 1px"},
  });
  layer.rule({cls("md-em")}).apply("text-[#c678dd] shrink-0").set({
      {"font-style", "italic"},
      {"margin", "0 1px"},
  });
  layer.rule({
      {cls("md-p"), tag("span")},
      {cls("md-header"), tag("span")}
  }).apply("flex min-w-[0]").set("white-space", "pre-wrap");
  return layer;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<typename Run>
void with_application(const fs::path& executable, bool visible, Run run) {
    auto registry = gUIkits::components::standard_registry();
    if (const auto error = registry.register_widget("markdown-stream", [](const auto&) {
            return std::make_unique<markdown::StreamingWidget>();
        }, gUIkits::UiContentModel::Empty))
        throw std::runtime_error(error.message);
    if (const auto error = lucid::register_editor_widget(registry))
        throw std::runtime_error(error.message);
    gUIkits::DesktopApplicationBuilder builder(nullptr);
    builder.widget_registry(std::move(registry)).xml_entry(demo_xml).style_layer(demo_styles_layer());

    gUIkits::GCanvasWindowHostConfig config;
    config.window.title = "gUIkits Markdown Demo";
    config.window.width = 1180;
    config.window.height = 740;
    config.window.visible = visible;
    config.window.backend = gcanvas::Backend::Vulkan;
    // Advance Lucid's background highlighting results and caret blink while idle.
    config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Continuous;
    auto result = gUIkits::GCanvasWindowHost::create(config, std::move(builder));
    if (!result) throw std::runtime_error(result.error.message + " " +
        result.error.application_error.message + " " + result.error.application_error.ui_error.message);

    auto& host = *result.host;
    auto& box = host.application().box();
    const auto font = fs::absolute(executable).parent_path() / "markdown_demo_assets" / "SourceCodePro-Regular.ttf";
    require(lucid::register_editor_font(box, font), "Could not load the Markdown demo font");
    example_fonts::load_emoji(box, fs::absolute(executable).parent_path());
    auto* source = box.get_by_id("source");
    auto* preview = box.get_by_id("markdown");
    auto* editor = source ? source->widget_as<lucid::EditorWidget>() : nullptr;
    auto* markdown = preview ? preview->widget_as<gUIkits::MarkdownWidget>() : nullptr;
    require(editor && markdown, "Could not mount the editor and preview widgets");

    auto document = std::make_shared<lucid::Document>(box.clipboard_port(), fs::path{},
        demo_markdown, "markdown");
    markdown->set_markdown(document->state.join());
    document->events.subscribeDidEdit([markdown, &state = document->state](const EditorEvents::DidEdit&) {
        markdown->set_markdown(state.join());
    });
    editor->set_document(document);
    box.set_focus(source);
    run(host, *document, *source, *preview);
}

} // namespace
