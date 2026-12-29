#include "tinytest.hpp"

#include <charts/ui/scene_types.h>
#include <flexinfographic.h>
#include <infographic/ir/scene_ir.h>
#include <infographic/layout/text_measurer.h>
#include <infographic/renderer/plot_scene_emitter.h>

#include <cstddef>
#include <string>

using namespace flex::modules::infographic;

namespace {

int g_builder_calls = 0;

InfographicSceneIR count_chart_builds(const UnifiedInfographic& model,
                                      const TemplateDescriptor& desc,
                                      const Theme& theme, const TextMeasurer& measurer,
                                      float width, bool show_title) {
    ++g_builder_calls;
    return build_proportional_scene(model, desc, theme, measurer, width, show_title);
}

std::size_t count_occurrences(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    for (std::size_t pos = text.find(needle); pos != std::string::npos;
         pos = text.find(needle, pos + needle.size())) {
        ++count;
    }
    return count;
}

} // namespace

spec("infographic scene emitters") {
    it("routes chart templates through an explicitly supplied scene builder") {
        g_builder_calls = 0;

        FlexInfographic engine(&count_chart_builds);
        auto parsed = engine.parse(
            "infographic chart-pie-plain-text\n"
            "data\n"
            "  title Pie\n"
            "  items\n"
            "    - label Alpha\n"
            "      value 3\n"
            "    - label Beta\n"
            "      value 1\n");
        check_true(parsed.success);

        const std::string svg = engine.render_svg(*parsed.infographic);
        check(g_builder_calls == 1);
        check(svg.find("<svg") != std::string::npos);
        check(count_occurrences(svg, "<path") >= 2);
        check(svg.find("Pie") != std::string::npos);
        auto instance = flex::PlotScene::create(840, 600);
        auto* root = engine.to_flex(*parsed.infographic, *instance);
        check(root && !root->children().empty());
        check(g_builder_calls == 2);
    }

    it("does not consult the chart builder for non-chart templates") {
        g_builder_calls = 0;

        FlexInfographic engine(&count_chart_builds);
        auto parsed = engine.parse(
            "infographic list-grid-badge-card\n"
            "data\n"
            "  title Metrics\n"
            "  items\n"
            "    - label Revenue\n"
            "      desc 12.8M\n");
        check_true(parsed.success);
        const std::string svg = engine.render_svg(*parsed.infographic);
        check(g_builder_calls == 0);
        check(svg.find("<svg") != std::string::npos);
        check(svg.find("Metrics") != std::string::npos);
        check(count_occurrences(svg, "<svg") == 1);

    }

    it("retains nested comparison content and standalone chart geometry") {
        FlexInfographic engine;
        const auto swot = engine.infographic_to_svg(create_swot_analysis(
            {"Fast"}, {"Fragile"}, {"Growth"}, {"Delays"}));
        for (const char* text : {"Fast", "Fragile", "Growth", "Delays"})
            check(swot.find(text) != std::string::npos);
        auto chart = engine.parse(quick_infographic(
            "chart-pie-donut-plain-text", {"Alpha", "Beta"}, {23, 77}));
        check_true(chart.success);
        const auto svg = engine.render_svg(*chart.infographic);
        check(count_occurrences(svg, "<path") >= 2);
        check(svg.find("23") != std::string::npos);
        auto instance = flex::PlotScene::create(840, 600);
        auto* root = engine.to_flex(*chart.infographic, *instance);
        check_not_null(root);
        check(root->layout_width() == 840);
    }

    it("keeps the scene's text origin for each alignment") {
        InfographicSceneIR ir;
        ir.background.a = 0;
        for (auto align : {SceneTextAlign::Left, SceneTextAlign::Center, SceneTextAlign::Right}) {
            SceneText label;
            label.x = 120;
            label.y = 30;
            label.block.lines.emplace_back("接口测试");
            label.align = align;
            ir.nodes.emplace_back(label);
        }
        auto instance = flex::PlotScene::create(ir.width, ir.height);
        auto* root = emit_scene_to_plot_scene(ir, *instance);
        check_not_null(root);
        check(root->children().size() == 3);
        const flex::TextAlign alignments[]{flex::TextAlign::Left, flex::TextAlign::Center, flex::TextAlign::Right};
        for (std::size_t i = 0; i < 3; ++i) {
            const auto* label = dynamic_cast<const flex::Text*>(root->children().at(i));
            check_not_null(label);
            check(label->anchor() == flex::Anchor::TopLeft);
            check(label->text_align() == alignments[i]);
        }
    }

    it("lowers InfographicSceneIR into a positioned flex::PlotScene tree") {
        UnifiedInfographic model;
        model.template_type = TemplateType::ListGridBadgeCard;
        model.set_title("Metrics");
        model.add_item(DataItem::create_with_desc("Revenue", "12.8M"));
        model.add_item(DataItem::create_with_desc("Users", "45K"));

        HeuristicTextMeasurer measurer;
        const TemplateDescriptor desc = get_template_descriptor(model.template_type);
        const InfographicSceneIR ir = build_track_infographic_scene(
            model, desc, Theme::default_theme(), measurer, 640.0f);
        check(!ir.nodes.empty());
        check(!ir.hit_regions.empty());

        auto instance = flex::PlotScene::create(640.0f, 480.0f);
        flex::Group* root = emit_scene_to_plot_scene(ir, *instance);
        check_not_null(root);
        check(!root->children().empty());
    }
}
