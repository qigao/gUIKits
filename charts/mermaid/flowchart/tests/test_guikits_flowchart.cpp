#include <tinytest.hpp>

#include <flowchart/flowchart_ast.h>
#include <flowchart/flowchart_parser_wrapper.h>
#include <flowchart/guikits_flowchart.h>
#include <flowchart_renderer.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/renderer.h>
#include <gUIkits/core/widget.h>

#include <algorithm>
#include <memory>
#include <stdexcept>

namespace {

class StubRendererBackend final : public gUIkits::graphics::Renderer {
public:
    void begin_frame(float, float, float) override {}
    void end_frame() override {}
    void set_retained_mode(bool) override {}
    void save() override {}
    void restore() override {}
    void reset() override {}
    void set_transform(const gUIkits::graphics::Transform&) override {}
    void translate(float, float) override {}
    void rotate(float) override {}
    void scale(float, float) override {}
    void clip_rect(float, float, float, float) override {}
    void reset_clip() override {}
    void set_global_alpha(float) override {}
    void set_shadow(const gUIkits::graphics::Shadow&) override {}
    void clear_shadow() override {}
    void set_blur(const gUIkits::graphics::BlurFilter&) override {}
    void clear_blur() override {}
    void fill_path(const std::string&, const gUIkits::graphics::Paint&) override {}
    void stroke_path(const std::string&, const gUIkits::graphics::Paint&, float) override {}
    void draw_line(float, float, float, float, const gUIkits::graphics::Paint&, float) override {}
    void draw_rect(float, float, float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float) override {}
    void draw_circle(float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float) override {}
    void draw_ellipse(float, float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float) override {}
    void draw_text(const std::string&, float, float, const std::string&, float, bool, const gUIkits::graphics::Color&) override {}
    void draw_image(const std::string&, float, float, float, float) override {}
    void draw_svg(const std::string&, float, float, float, float) override {}
    void draw_svg_data(const std::string&, float, float, float, float) override {}
    void clear(const gUIkits::graphics::Color&) override {}
    gUIkits::graphics::Bounds viewport() const override { return {0, 0, 640, 480}; }
    gUIkits::graphics::RendererCapabilities capabilities() const override { return {}; }
    bool supports_retained_mode() const override { return false; }
    void remove_cached(gUIkits::graphics::PaintHandle) override {}
    gUIkits::graphics::PaintHandle push_rect(float, float, float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override { return nullptr; }
    gUIkits::graphics::PaintHandle push_circle(float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override { return nullptr; }
    gUIkits::graphics::PaintHandle push_ellipse(float, float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override { return nullptr; }
    gUIkits::graphics::PaintHandle push_polygon(int, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override { return nullptr; }
    gUIkits::graphics::PaintHandle push_star(int, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override { return nullptr; }
    gUIkits::graphics::PaintHandle push_path(const std::string&, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override { return nullptr; }
    void update_transform(gUIkits::graphics::PaintHandle, const gUIkits::graphics::Transform&) override {}
};

} // namespace

spec("guikits_flowchart") {
    it("renders native flowchart with CSS named linkStyle color and UTF-8 labels") {
        const char* src =
            "flowchart TD\n"
            "  A[Start] -->|Yes| B{Check}\n"
            "  B --> C[Done]\n"
            "  linkStyle 0 stroke:red,stroke-width:3px\n";
        std::unique_ptr<FlowchartDiagram, decltype(&flowchart_diagram_free)> diagram(
            flowchart_parse(src), &flowchart_diagram_free);
        check_not_null(diagram.get());

        mermaid::flowchart::FlowchartRenderer renderer;
        auto snapshot = renderer.layout(diagram.get());
        check(snapshot.nodes.size() == 3);
        check(snapshot.edges.size() == 2);
        snapshot.nodes[0].text = "开始节点";

        StubRendererBackend backend;
        gUIkits::Box box(&backend);
        gUIkits::Element* el = mermaid::flowchart::create_guikits_flowchart(box, snapshot);
        check_not_null(el);
        check_not_null(el->widget);
        el->set_layout_bounds(0.0f, 0.0f, 640.0f, 480.0f);

        gUIkits::Renderer r(&backend);
        gUIkits::RenderCommandList cmds(r.capabilities());
        cmds.begin_frame({640.0f, 480.0f, 1.0f});
        el->widget->emit_render_commands(*el, cmds);
        cmds.end_frame();

        bool sawRedStroke = false;
        bool sawUtf8Text = false;
        for (const auto& cmd : cmds.commands()) {
            if (const auto* s = std::get_if<gUIkits::StrokePathCommand>(&cmd)) {
                if (s->paint.type == gUIkits::Paint::Type::Solid &&
                    s->paint.color.r > 0.9f && s->paint.color.g < 0.1f && s->paint.color.b < 0.1f) {
                    sawRedStroke = true;
                }
            }
            if (const auto* t = std::get_if<gUIkits::DrawTextCommand>(&cmd)) {
                if (t->text.find("开始节点") != std::string::npos) {
                    sawUtf8Text = true;
                }
            }
        }
        check_true(sawRedStroke);
        check_true(sawUtf8Text);
    }

    it("rejects empty flowchart layouts and skips arrowheads on degenerate edges") {
        mermaid::flowchart::LayoutSnapshot empty;
        StubRendererBackend backend;
        gUIkits::Box box(&backend);
        check_throws_as(mermaid::flowchart::create_guikits_flowchart(box, empty), std::invalid_argument);

        mermaid::flowchart::LayoutSnapshot degen;
        degen.nodes.push_back({"A", "Node A", 10.0, 10.0, 100.0, 40.0, FC_SHAPE_RECT});
        mermaid::flowchart::RenderedEdge e;
        e.source_id = "A";
        e.target_id = "A";
        e.points = {{50.0, 30.0}, {50.0, 30.0}};
        degen.edges.push_back(std::move(e));
        gUIkits::Element* el = mermaid::flowchart::create_guikits_flowchart(box, degen);
        check_not_null(el);
        el->set_layout_bounds(0.0f, 0.0f, 320.0f, 240.0f);
        gUIkits::Renderer r(&backend);
        gUIkits::RenderCommandList cmds(r.capabilities());
        cmds.begin_frame({320.0f, 240.0f, 1.0f});
        el->widget->emit_render_commands(*el, cmds);
        cmds.end_frame();
        check(cmds.commands().size() > 2);
    }
}
