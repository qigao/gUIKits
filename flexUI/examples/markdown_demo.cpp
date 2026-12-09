/*
 * flexUI - Embedded NED Markdown editor with a live preview
 */
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/widgets/markdown_widget.h>
#include <ned_embed.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

namespace {

namespace fs = std::filesystem;

constexpr auto demo_markdown = R"md(# flexUI Markdown Renderer

Edit **Markdown** to update the preview.

## Features

- **Editing** with Tree-sitter highlighting
- **Preview** rendered by `MarkdownWidget`
- **Styling** through FlexUI CSS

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
  "name": "flexUI",
  "features": ["editing", "preview"],
  "active": true
}
```

> This is a blockquote showing support for block structures.

---

Enjoy using Markdown in your FlexUI applications!
)md";

constexpr auto demo_xml = R"(
    <ui name="Markdown Demo">
        <main id="root">
            <section class="pane">
                <div class="pane-label">Markdown source</div>
                <ned-editor id="source" aria-label="Markdown source" focusable="true"/>
            </section>
            <section class="pane">
                <div class="pane-label">Live preview</div>
                <div id="preview" role="region" aria-label="Live preview" tabindex="0">
                    <markdown id="markdown"/>
                </div>
            </section>
        </main>
    </ui>
)";

constexpr auto demo_css = R"(
    #root {
        width: 100%;
        height: 100%;
        background-color: #1e2227;
        color: #abb2bf;
        display: flex;
        gap: 1px;
    }

    .pane {
        flex: 1 1 0px;
        min-width: 0;
        min-height: 0;
        display: flex;
        flex-direction: column;
        background-color: #21252b;
    }

    .pane-label {
        padding: 10px 16px;
        border-bottom: 1px solid #3e4451;
        color: #e1e7f3;
        font-size: 14px;
        font-weight: 700;
        flex-shrink: 0;
    }

    #source, #preview { flex: 1; min-height: 0; }
    #source {
        background: #171a25;
        font-size: 15px;
        --ned-keyword: #82bfff;
        --ned-type: #d4adf2;
        --ned-constant: #f0b78b;
        --ned-string: #a3d58e;
        --ned-function: #76ced7;
        --ned-comment: #99a6be;
        --ned-punctuation: #8f9bb3;
    }
    #source:focus-visible, #preview:focus-visible {
        outline: 2px solid #61afef;
        outline-offset: -2px;
    }
    #preview { overflow: auto; padding: 16px 24px; }

    @media (max-width: 840px) {
        #root { flex-direction: column; }
        #preview { padding: 12px 16px; }
    }

    #markdown {
        width: 100%;
        display: flex;
        flex-direction: column;
    }

    .md-p, .md-header {
        display: flex;
        flex-direction: row;
        align-items: center;
        flex-wrap: wrap;
        margin-bottom: 8px;
        flex-shrink: 0;
        white-space: pre-wrap;
    }

    .h1 {
        font-size: 28px;
        border-bottom: 1px solid #3e4451;
        padding-bottom: 12px;
        margin-bottom: 16px;
        font-weight: 700;
        color: #61afef;
    }
    .h2 {
        font-size: 22px;
        margin-top: 16px;
        margin-bottom: 10px;
        font-weight: 700;
        color: #98c379;
    }
    .h3 {
        font-size: 18px;
        margin-top: 12px;
        margin-bottom: 8px;
        font-weight: 700;
        color: #d19a66;
    }

    .md-quote {
        display: flex;
        flex-direction: column;
        border-left: 4px solid #528bff;
        padding: 12px 20px;
        margin-bottom: 15px;
        font-style: italic;
        background-color: #2c313a;
        color: #abb2bf;
    }

    .md-code-block {
        display: flex;
        flex-direction: column;
        background-color: #1e1e2e;
        padding: 16px 20px 20px 20px;
        border-radius: 8px;
        margin-bottom: 12px;
        border: 1px solid #45475a;
        color: #cdd6f4;
        font-family: NedMono;
        font-size: 14px;
        flex-shrink: 0;
        box-shadow: 0 4px 12px rgba(0, 0, 0, 0.4);
    }

    .md-code-line {
        display: flex;
        flex-shrink: 0;
        height: 22px;
    }

    .md-code-line span { flex-shrink: 0; white-space: pre; }

    /* One Dark Pro syntax highlighting */
    .hl-keyword { color: #c678dd; }
    .hl-type { color: #e5c07b; }
    .hl-string { color: #98c379; }
    .hl-number { color: #d19a66; }
    .hl-comment { color: #5c6370; font-style: italic; }
    .hl-preproc { color: #e06c75; }
    .hl-operator { color: #56b6c2; }
    .hl-plain { color: #abb2bf; }

    .md-code {
        background-color: #373244;
        padding: 2px 6px;
        border-radius: 4px;
        color: #dfb9ee;
        font-family: NedMono;
        flex-shrink: 0;
    }

    .md-ul, .md-ol {
        display: flex;
        flex-direction: column;
        margin-bottom: 8px;
        padding-left: 20px;
        flex-shrink: 0;
    }

    .md-li {
        display: flex;
        flex-direction: column;
        flex-shrink: 0;
    }

    .md-hr {
        height: 2px;
        background-color: #3e4451;
        margin: 25px 0;
        flex-shrink: 0;
    }

    .md-strong {
        color: #e06c75;
        font-weight: 700;
        margin: 0 1px;
        flex-shrink: 0;
    }

    .md-em {
        font-style: italic;
        color: #c678dd;
        margin: 0 1px;
        flex-shrink: 0;
    }
    
    .md-p span, .md-header span {
        display: flex;
        min-width: 0;
        white-space: pre-wrap;
    }
)";

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void smoke_test(flexUI::GCanvasWindowHost& host, const ned::Document& document,
                const flexUI::Element& source, const flexUI::Element& preview) {
    auto frame = [&] {
        auto result = host.pump_once(0);
        if (!result) throw std::runtime_error(result.error.message);
    };
    frame();
    require(source.width() > 200 && source.height() > 200 && preview.width() > 200,
            "Source and preview did not get usable viewports");
    const auto* scroller = preview.parent_elem();
    require(scroller && scroller->can_scroll_y(), "Preview content cannot scroll");

    auto has_syntax = [&](int row, ThemeSlot slot) {
        const auto& spans = document.highlight.spansForLine(row);
        return std::any_of(spans.begin(), spans.end(),
                           [slot](const auto& span) { return span.slot == slot; });
    };
    auto highlighted = [&] {
        return has_syntax(0, ThemeSlot::Keyword) && has_syntax(2, ThemeSlot::Constant);
    };
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!highlighted() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        frame();
    }
    require(highlighted(), "NED did not highlight the Markdown heading and inline emphasis");

    auto input = [&](flexUI::Event event) {
        require(static_cast<bool>(host.application().dispatch_event(event)) && event.handled,
                "Markdown demo did not handle input");
    };
    auto heading_is = [&](std::string_view title) {
        return preview.child_count() > 0 && preview.child_at(0)->text() == title;
    };
    require(heading_is("flexUI Markdown Renderer"), "Initial Markdown preview did not render");
    input(flexUI::Event::key_down(flexUI::KeyCode::End));
    input(flexUI::Event::text_input(" (edited)"));
    frame();
    require(heading_is("flexUI Markdown Renderer (edited)"), "Preview did not reflect the edit");
#ifdef __APPLE__
    constexpr auto shortcut_mod = flexUI::KeyMod::Super;
#else
    constexpr auto shortcut_mod = flexUI::KeyMod::Control;
#endif
    input(flexUI::Event::key_down(flexUI::KeyCode::Z, static_cast<int>(shortcut_mod)));
    frame();
    require(heading_is("flexUI Markdown Renderer"), "Preview did not reflect undo");

    input(flexUI::Event::key_down(flexUI::KeyCode::Tab));
    require(host.application().box().focused_element() == scroller,
            "Tab did not focus the live preview");
    input(flexUI::Event::key_down(flexUI::KeyCode::PageDown));
    require(scroller->scroll_y() > 0, "Page Down did not scroll the live preview");

    require(static_cast<bool>(host.request_close()), "Could not close the smoke window");
    frame();
    std::cout << "Markdown highlighting, live preview, undo, and keyboard scrolling passed\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
        auto registry = flexUI::WidgetRegistry::builtins();
        if (const auto error = ned::register_editor_widget(registry))
            throw std::runtime_error(error.message);
        flexUI::DesktopApplicationBuilder builder(nullptr);
        builder.widget_registry(std::move(registry)).xml_entry(demo_xml).stylesheet(demo_css);

        flexUI::GCanvasWindowHostConfig config;
        config.window.title = "FlexUI Markdown Demo";
        config.window.width = 1180;
        config.window.height = 740;
        config.window.visible = !smoke;
        config.window.backend = gcanvas::Backend::OpenGL;
        // Advance NED's background highlighting results and caret blink while idle.
        config.frame_mode = flexUI::GCanvasWindowHostFrameMode::Continuous;
        auto result = flexUI::GCanvasWindowHost::create(config, std::move(builder));
        if (!result) throw std::runtime_error(result.error.message + " " +
            result.error.application_error.message + " " + result.error.application_error.ui_error.message);

        auto& host = *result.host;
        auto& box = host.application().box();
        const auto font = fs::absolute(argv[0]).parent_path() / "markdown_demo_assets" / "SourceCodePro-Regular.ttf";
        require(ned::register_editor_font(box, font), "Could not load the Markdown demo font");
        auto* source = box.get_by_id("source");
        auto* preview = box.get_by_id("markdown");
        auto* editor = source ? source->widget_as<ned::EditorWidget>() : nullptr;
        auto* markdown = preview ? preview->widget_as<flexUI::MarkdownWidget>() : nullptr;
        require(editor && markdown, "Could not mount the editor and preview widgets");

        auto document = std::make_shared<ned::Document>(box.clipboard_port(), fs::path{},
            demo_markdown, "markdown");
        markdown->set_markdown(document->state.join());
        document->events.subscribeDidEdit([markdown, &state = document->state](const EditorEvents::DidEdit&) {
            markdown->set_markdown(state.join());
        });
        editor->set_document(document);
        box.set_focus(source);

        if (smoke) {
            smoke_test(host, *document, *source, *preview);
        } else if (const auto run = host.run(); !run) {
            throw std::runtime_error(run.error.message);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Markdown demo: " << error.what() << '\n';
        return 1;
    }
}
