#include "markdown_demo_application.hpp"

namespace {

void verify_markdown(gUIkits::GCanvasWindowHost& host, const lucid::Document& document,
                const gUIkits::Element& source, const gUIkits::Element& preview) {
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
    require(highlighted(), "Lucid did not highlight the Markdown heading and inline emphasis");

    auto input = [&](gUIkits::Event event) {
        require(static_cast<bool>(host.application().dispatch_event(event)) && event.handled,
                "Markdown demo did not handle input");
    };
    auto heading_is = [&](std::string_view title) {
        return preview.child_count() > 0 && preview.child_at(0)->text() == title;
    };
    require(heading_is("gUIkits Markdown Renderer"), "Initial Markdown preview did not render");
    bool chart_found = false;
    preview.for_each_child([&](const auto* child) {
        const auto* state = child->attribute("data-chart-state");
        if (state && *state == "completed" && child->height() > 0) chart_found = true;
    });
    require(chart_found, "The live chart did not render in the preview");
    input(gUIkits::Event::key_down(gUIkits::KeyCode::End));
    input(gUIkits::Event::text_input(" (edited)"));
    frame();
    require(heading_is("gUIkits Markdown Renderer (edited)"), "Preview did not reflect the edit");
#ifdef __APPLE__
    constexpr auto shortcut_mod = gUIkits::KeyMod::Super;
#else
    constexpr auto shortcut_mod = gUIkits::KeyMod::Control;
#endif
    input(gUIkits::Event::key_down(gUIkits::KeyCode::Z, static_cast<int>(shortcut_mod)));
    frame();
    require(heading_is("gUIkits Markdown Renderer"), "Preview did not reflect undo");

    input(gUIkits::Event::key_down(gUIkits::KeyCode::Tab));
    require(host.application().box().focused_element() == scroller,
            "Tab did not focus the live preview");
    input(gUIkits::Event::key_down(gUIkits::KeyCode::PageDown));
    require(scroller->scroll_y() > 0, "Page Down did not scroll the live preview");

    auto* stream = host.application().box().get_by_id("markdown")->widget_as<markdown::StreamingWidget>();
    require(stream != nullptr, "Preview is missing stream support");
    stream->begin_stream();
    auto receive = [&](std::string_view bytes, std::string_view expected) {
        require(stream->append_markdown(bytes) == gUIkits::MarkdownAppendStatus::Appended,
                "Preview rejected a chart chunk");
        frame();
        const auto* chart = preview.child_at(0);
        const auto* state = chart ? chart->attribute("data-chart-state") : nullptr;
        require(state && *state == expected, "Unexpected chart state on the desktop renderer");
    };
    receive("```gcharts\n{\"series\":[{\"type\":\"bar\",\"data\":[", "pending");
    receive("10,", "ready");
    receive("20,", "updating");
    receive("30]}]}\n```\n", "completed");
    stream->finish_stream();
    frame();

    require(static_cast<bool>(host.request_close()), "Could not close the test window");
    frame();
    std::cout << "Markdown highlighting, preview, undo, scrolling and streaming charts passed\n";
}

} // namespace

int main(int, char** argv) {
    try {
        with_application(argv[0], false, verify_markdown);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Markdown demo tests: " << error.what() << '\n';
        return 1;
    }
}
