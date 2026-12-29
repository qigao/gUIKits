#include "tinytest.hpp"
#include <cmath>
#include <string_view>

#include <charts/ui/scene_types.h>
#include <flexinfographic.h>
#include <guikits_infographic.h>
#include <infographic_component.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/core/widget.h>

using namespace flex::modules::infographic;

spec("infographic public parser") {
    it("parses brace DSL and maps templates through the descriptor registry") {
        UnifiedParser parser;
        const std::string src = R"(
// BraceDsl: every key supports arbitrary hyphenated identifiers
infographic flowchart-business-process
  data {
    title: "Flow"
    desc: "Brace <dsl> & roundtrip"
    items: [
      { label: "Start", desc: "entry", value: 3, done: true, next: "End" },
      { label: "End" },
    ]
  }
  theme {
    preset: "dark"
    palette: [ "#123456", "#abcdef" ]
  }
)";
        ParseResult res = parser.parse(src);
        check_true(res.success);
        check(res.detected_flavor == SyntaxFlavor::BraceDsl);
        check(res.infographic->template_type == TemplateType::FlowchartBusinessProcess);
        check(res.infographic->descriptor.layout == LayoutType::FlowGraph);
        check_equal(res.infographic->items.size(), 2);
        check_equal(res.infographic->items[0]->label, std::string("Start"));
        check_equal(res.infographic->items[0]->get_prop("next"), std::string("End"));
        check_true(res.infographic->items[0]->done.value_or(false));
        check_equal(res.infographic->items[0]->value.value_or(0.0), 3.0);
        check_equal(res.infographic->title.value_or(""), std::string("Flow"));
        check_equal(res.infographic->theme.palette.size(), 2);
        check_equal(res.infographic->theme.preset.value_or(""), std::string("dark"));

        // The formatter must round-trip back through the same grammar.
        const std::string formatted = UnifiedParser::format_as_brace_dsl(*res.infographic);
        ParseResult round = parser.parse(formatted);
        check_true(round.success);
        check_equal(round.infographic->items.size(), 2);
        check_equal(round.infographic->items[0]->label, std::string("Start"));
        check_equal(round.infographic->get_title(), std::string("Flow"));
        check_equal(round.infographic->theme.palette.size(), 2);
    }

    it("resolves composed template descriptors without breaking legacy lookup") {
        const auto composed = try_resolve_template("compare-binary-vs-badge-card");
        check_true(composed.has_value());
        check(composed->type == TemplateType::CustomComposed);
        check(composed->descriptor.category == TemplateCategory::Compare);
        check(composed->descriptor.layout == LayoutType::BinaryVs);

        const auto builtin = try_resolve_template("chart-pie-donut-plain-text");
        check_true(builtin.has_value());
        check(builtin->type == TemplateType::ChartPieDonutPlainText);
        check(builtin->descriptor.layout == LayoutType::Pie);
    }

    it("round-trips every builtin, historical spelling and composed descriptor") {
        FlexInfographic api;
        auto names = api.get_available_templates();
        const auto count = static_cast<std::size_t>(TemplateType::CustomComposed);
        check(names.size() == count);
        for (std::size_t n = 0; n < count; ++n) {
            const auto type = static_cast<TemplateType>(n);
            const auto canonical = canonical_template_name(type);
            check(!canonical.empty());
            check(string_to_template_type(canonical) == type);
            check(string_to_template_type(names[n]) == type);
            if (names[n] != canonical) names.push_back(canonical);
        }
        names.push_back("compare-binary-vs-badge-card");
        for (const auto& name : names) {
            check(api.validate_template_name(name));
            const auto resolved = try_resolve_template(name);
            check_true(resolved.has_value());
            std::string data = "\ndata\n  items\n    - label Strengths\n      value 3\n"
                               "    - label Weaknesses\n      value 2\n";
            if (resolved->type == TemplateType::CompareSwot ||
                resolved->descriptor.category == TemplateCategory::Quadrant) {
                data += "    - label Opportunities\n      value 1\n    - label Threats\n      value 2\n";
            }
            auto legacy = api.parse("infographic " + name + data);
            check(legacy.success, "%s", name.c_str());
            if (!legacy.success) continue;
            check(legacy.infographic->template_type == resolved->type);
            check(legacy.infographic->descriptor.layout == resolved->descriptor.layout);
            auto brace = api.parse(UnifiedParser::format_as_brace_dsl(*legacy.infographic));
            check(brace.success, "%s", name.c_str());
            if (!brace.success) continue;
            check(brace.infographic->template_type == resolved->type);
            check(brace.infographic->descriptor.layout == resolved->descriptor.layout);
            const auto svg = api.render_svg(*brace.infographic);
            check(svg.find("<svg") != std::string::npos);
            check(svg.find("Strengths") != std::string::npos, "%s", name.c_str());
        }
    }

    it("preserves nested children") {

        FlexInfographic api;
        auto result = api.parse(R"(
infographic compare-binary-horizontal-underline-text-vs
data
  items
    - label Left
      children
        - label One
          children
            - label Nested
    - label Right
      children
        - label Two
)");

        check_true(result.success);
        check_equal(result.infographic->items.size(), 2);
        check_equal(result.infographic->items[0]->children.size(), 1);
        check_equal(result.infographic->items[0]->children[0]->children.size(), 1);
        check_equal(result.infographic->items[0]->children[0]->children[0]->label,
                        "Nested");
    }

    it("rejects unknown templates and invalid numeric expressions") {
        FlexInfographic api;
        auto unknown = api.parse("infographic not-a-template\ndata\n  items\n    - label X\n");
        check_false(unknown.success);
        check(std::string_view(unknown.get_error()).find("Unknown infographic template") != std::string_view::npos);

        auto invalid_number = api.parse(
            "infographic list-grid-badge-card\ndata\n  items\n"
            "    - label X\n      value 1 +\n");
        check_false(invalid_number.success);
        check(std::string_view(invalid_number.get_error()).find("Invalid numeric expression") != std::string_view::npos);
    }

    it("builds the registered component from public props") {
        InfographicComponent::register_component();
        flex::Props props;
        props["source"] = std::string(
            "infographic list-grid-badge-card\ndata\n  items\n    - label Metric\n");
        props["width"] = 720.0f;
        props["height"] = 480.0f;
        auto node = flex::create_component_instance("Infographic", props);
        check_not_null(node.get());
        check(std::abs(node->layout_width() - 720.0f) <= 0.001f);
        check(std::abs(node->layout_height() - 480.0f) <= 0.001f);
    }

    it("builds a Box-owned utility styled interactive infographic") {
        FlexInfographic api;
        auto parsed = api.parse(
            "infographic list-grid-badge-card\n"
            "data\n"
            "  items\n"
            "    - label Revenue\n");
        check_true(parsed.success);
        parsed.infographic->set_title("Metrics");

        gUIkits::Box box(nullptr);
        InfographicViewOptions options;
        options.width = 640.0f;
        options.height = 360.0f;
        options.accessible_label = "Business metrics";
        auto result = create_guikits_infographic(
            box, *parsed.infographic, options);
        check_true(static_cast<bool>(result));
        check_equal(result.error, "");
        box.set_root(result.root);
        box.set_viewport(options.width, options.height);
        box.update();

        check_not_null(box.query_selector("[data-slot=infographic]"));
        check_not_null(box.query_selector("[data-slot=infographic-title]"));
        check(result.plot ==
              box.query_selector("[data-slot=infographic-plot]"));
        check_not_null(result.plot->widget);
        gUIkits::RenderCommandList commands(flex::RendererCapabilities{});
        result.plot->widget->emit_render_commands(*result.plot, commands);
        check_false(commands.commands().empty());
        check(result.root->computed_style().display == gUIkits::Display::Flex);
        check_true(box.missing_utility_tokens().empty());
    }

    it("does not expose a partial tree for invalid interactive dimensions") {
        UnifiedInfographic infographic;
        gUIkits::Box box(nullptr);
        InfographicViewOptions options;
        options.height = 0.0f;
        const auto result = create_guikits_infographic(
            box, infographic, options);
        check_false(static_cast<bool>(result));
        check_null(result.root);
        check_false(result.error.empty());
        check_null(box.root());
    }
}
