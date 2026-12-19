#include <flexinfographic.h>
#include <infographic_component.h>
#include <layout_renderer.h>
#include <renderer/template_renderer.h>
#include <render_helpers.h>
#include <charts/ui/plot_scene.h>

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace flex::modules::infographic;

static void check_or_throw(bool ok, const std::string& msg) {
    if (!ok) throw std::runtime_error(msg);
}

int main() {
    FlexInfographic engine;

    // 1. All major infographic layouts + Donut & VS Compare renderers + UTF-8 + numeric hex palette + theme hand-drawn
    const std::vector<std::string> templates = {
        "list-grid-badge-card",
        "sequence-timeline-simple",
        "sequence-roadmap-vertical-simple",
        "sequence-zigzag-steps-underline-text",
        "sequence-circular-simple",
        "sequence-funnel-simple",
        "compare-swot",
        "compare-binary-horizontal-underline-text-vs",
        "chart-pie-plain-text",
        "chart-pie-donut-plain-text",
        "chart-bar-plain-text",
        "hierarchy-tree-tech-style-capsule-item"
    };

    for (const auto& tmpl : templates) {
        const std::string items_block =
            (tmpl == "compare-binary-horizontal-underline-text-vs")
                ? "    - label \"Option A\"\n"
                  "      value 60\n"
                  "      desc \"第一项\"\n"
                  "    - label \"Option B\"\n"
                  "      value 40\n"
                  "      desc \"第二项\"\n"
                : "    - label \"Strengths\"\n"
                  "      value 40\n"
                  "      desc \"第一项\"\n"
                  "      time \"Q1\"\n"
                  "    - label \"Weaknesses\"\n"
                  "      value 30\n"
                  "      desc \"第二项\"\n"
                  "      time \"Q2\"\n"
                  "    - label \"Opportunities\"\n"
                  "      value 20\n"
                  "      desc \"第三项\"\n"
                  "      time \"Q3\"\n"
                  "    - label \"Threats\"\n"
                  "      value 10\n"
                  "      desc \"第四项\"\n"
                  "      time \"Q4\"\n";
        const std::string dsl =
            "infographic " + tmpl + "\n"
            "data\n"
            "  title \"测试标题\"\n"
            "  desc \"Sub <title> & info\"\n"
            "  items\n" + items_block +
            "theme\n"
            "  palette\n"
            "    - #123456\n"
            "    - #000000\n"
            "    - #abcdef\n";

        auto parsed = engine.parse(dsl);
        check_or_throw(parsed.success && parsed.infographic,
                       "Parse failed for " + tmpl + ": " + parsed.get_error());
        check_or_throw(parsed.infographic->theme.palette.size() == 3, "palette size mismatch for " + tmpl);
        check_or_throw(parsed.infographic->theme.palette[0] == "#123456", "palette[0] mismatch");
        check_or_throw(parsed.infographic->theme.palette[1] == "#000000", "palette[1] mismatch");

        const std::string svg = engine.render_svg(*parsed.infographic);
        check_or_throw(svg.find("<svg") != std::string::npos, "missing <svg for " + tmpl);
        check_or_throw(svg.find("测试标题") != std::string::npos, "missing UTF-8 title for " + tmpl);
        check_or_throw(svg.find("&lt;title&gt; &amp; info") != std::string::npos, "missing XML escaping for " + tmpl);

        auto scene = flex::PlotScene::create(640.0f, 480.0f);
        auto* root = InfographicComponent::build(*parsed.infographic, *scene, 640.0f, 480.0f);
        check_or_throw(root != nullptr && !root->children().empty(), "empty scene for " + tmpl);
    }

    // 2. theme hand-drawn preset works
    {
        const std::string dsl =
            "infographic list-grid-badge-card\n"
            "data\n"
            "  items\n"
            "    - label Sketch\n"
            "theme hand-drawn\n";
        auto parsed = engine.parse(dsl);
        check_or_throw(parsed.success && parsed.infographic, "theme hand-drawn failed: " + parsed.get_error());
        check_or_throw(parsed.infographic->theme.stylize.value_or("") == "rough", "hand-drawn stylize mismatch");
    }

    // 3. Single 100% pie/donut slice renders cleanly without degenerate arc collapse
    for (const char* tmpl : {"chart-pie-plain-text", "chart-pie-donut-plain-text"}) {
        const std::string dsl =
            std::string("infographic ") + tmpl + "\n"
            "data\n"
            "  items\n"
            "    - label Solo\n"
            "      value 100\n";
        auto parsed = engine.parse(dsl);
        check_or_throw(parsed.success && parsed.infographic, std::string("single-slice parse failed: ") + tmpl);
        const std::string svg = engine.render_svg(*parsed.infographic);
        check_or_throw(svg.find("<svg") != std::string::npos, "single-slice svg failed");
        auto scene = flex::PlotScene::create(500.0f, 400.0f);
        auto* root = InfographicComponent::build(*parsed.infographic, *scene, 500.0f, 400.0f);
        check_or_throw(root != nullptr && !root->children().empty(), "single-slice scene failed");
    }

    // 4. Empty items and narrow viewports must not crash or divide by zero
    for (const char* tmpl : {"list-grid-badge-card", "sequence-roadmap-vertical-simple",
                             "sequence-timeline-simple", "sequence-funnel-simple",
                             "chart-bar-plain-text", "compare-swot"}) {
        UnifiedInfographic empty;
        empty.template_type = string_to_template_type(tmpl);
        empty.category = get_template_category(empty.template_type);
        const std::string svg = engine.render_svg(empty);
        check_or_throw(svg.find("<svg") != std::string::npos, std::string("empty svg failed: ") + tmpl);
        auto scene = flex::PlotScene::create(120.0f, 120.0f);
        auto* root = InfographicComponent::build(empty, *scene, 120.0f, 120.0f);
        check_or_throw(root != nullptr, std::string("empty scene failed: ") + tmpl);
    }

    // 5. Invalid hex colors and invalid DSL must throw.
    bool threw = false;
    try { (void)to_color("#xyz"); } catch (const std::invalid_argument&) { threw = true; }
    check_or_throw(threw, "invalid hex color must throw");

    threw = false;
    try { (void)engine.infographic_to_svg("not valid dsl"); } catch (const std::invalid_argument&) { threw = true; }
    check_or_throw(threw, "invalid DSL must throw");

    // Direct callers of the older renderer APIs still need working output.
    for (const char* name : {"chart-pie-donut-plain-text",
                            "compare-binary-horizontal-underline-text-vs"}) {
        auto parsed = engine.parse(quick_infographic(name, {"First", "Second"}, {60, 40}));
        check_or_throw(parsed.success, parsed.get_error());
        const auto& model = *parsed.infographic;
        auto svg_renderer = RendererFactory::create(model.template_type);
        check_or_throw(svg_renderer != nullptr, "missing SVG renderer");
        const auto svg = svg_renderer->render(model);
        check_or_throw(svg.find("First") != std::string::npos &&
                       svg.find("Second") != std::string::npos, "missing SVG labels");

        flex::PlotScene scene(640, 480);
        auto* root = scene.scene()->root();
        auto layout = create_layout_engine(model.template_type)->compute(model, 640, 480, {});
        LayoutRenderContext ctx{*scene.object_allocator(), root, 640, 480, &scene, &layout};
        auto renderer = LayoutRendererFactory::create(model.template_type);
        check_or_throw(renderer != nullptr, "missing scene renderer");
        renderer->render(model, ctx);
        check_or_throw(!root->children().empty(), "missing scene geometry");
    }

    std::cout << "Infographic layouts & regression tests PASSED!\n";
    return 0;
}
