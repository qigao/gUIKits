#include <flexinfographic.h>
#include <infographic/ir/scene_ir.h>
#include <infographic/layout/text_measurer.h>
#include <infographic/renderer/plot_scene_emitter.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <cstdlib>
#include <sstream>

namespace flex::modules::infographic {

namespace {

// Field-wise theme merge: an override only replaces the fields it actually sets.
Theme resolve_effective_theme(const Theme& model_theme, const Theme& override_theme,
                              bool has_override) {
    if (!has_override) return model_theme;
    Theme merged = model_theme;
    if (!override_theme.palette.empty()) merged.palette = override_theme.palette;
    if (override_theme.preset)           merged.preset  = override_theme.preset;
    if (override_theme.stylize)          merged.stylize = override_theme.stylize;
    for (const auto& [key, value] : override_theme.custom_properties) {
        merged.custom_properties[key] = value;
    }
    return merged;
}

float requested_canvas_width(const UnifiedInfographic& model) {
    const auto width = model.get_prop("_requested_width");
    const float parsed = std::strtof(width.c_str(), nullptr);
    return std::isfinite(parsed) && parsed >= 240.0f ? parsed : 840.0f;
}

} // namespace

static InfographicSceneIR layout_scene(const UnifiedInfographic& infographic,
                                       const Theme& effective_theme,
                                       const TextMeasurer& measurer,
                                       float requested_width,
                                       GChartSceneBuilder builder, bool show_title) {
    const TemplateDescriptor desc = (infographic.template_type == TemplateType::CustomComposed)
        ? infographic.descriptor
        : get_template_descriptor(infographic.template_type);

    switch (desc.layout) {
        case LayoutType::Tree:
        case LayoutType::BilateralTree:
        case LayoutType::FlowGraph:
            return build_glayout_topology_scene(infographic, desc, effective_theme, measurer,
                                                requested_width, show_title);
        case LayoutType::Pie:
        case LayoutType::Bar:
        case LayoutType::Line:
        case LayoutType::GeoMap:
            if (builder) return builder(infographic, desc, effective_theme, measurer, requested_width, show_title);
            [[fallthrough]];
        case LayoutType::Funnel:
        case LayoutType::Pyramid:
        case LayoutType::Circular:
        case LayoutType::Sector:
        case LayoutType::Wordcloud:
            return build_proportional_scene(infographic, desc, effective_theme, measurer, requested_width, show_title);
        default:
            return build_track_infographic_scene(infographic, desc, effective_theme, measurer,
                                                 requested_width, show_title);
    }
}

InfographicSceneIR compile_infographic_scene(const UnifiedInfographic& model, const Theme& theme,
                                             const TextMeasurer& measurer, float width,
                                             GChartSceneBuilder builder, bool show_title) {
    if (!std::isfinite(width) || width <= 0) throw std::invalid_argument("Invalid infographic width");
    const auto validate_items = [](const auto& self, const auto& items) -> void {
        for (const auto& item : items) {
            if (!item || (item->value && !std::isfinite(*item->value)))
                throw std::invalid_argument("Invalid infographic item");
            self(self, item->children);
        }
    };
    validate_items(validate_items, model.items);
    auto scene = layout_scene(model, theme, measurer, width, builder, show_title);
    apply_theme_stylizer_pass(scene, theme);
    return scene;
}

FlexInfographic::FlexInfographic() : FlexInfographic(nullptr) {}

FlexInfographic::FlexInfographic(GChartSceneBuilder builder)
    : parser_(std::make_unique<UnifiedParser>()),
      current_theme_(Theme::default_theme()), chart_builder_(builder) {}

FlexInfographic::~FlexInfographic() = default;

// ========== 核心 API ==========

ParseResult FlexInfographic::parse(const std::string& infographic_text) {
    return parser_->parse(infographic_text);
}

std::string FlexInfographic::infographic_to_svg(const std::string& infographic_text) {
    auto result = parse(infographic_text);
    if (!result.success) {
        throw std::invalid_argument("Infographic parse error: " + result.get_error());
    }
    return render_svg(*result.infographic);
}

std::string FlexInfographic::render_svg(const UnifiedInfographic& infographic) {
    const Theme theme = resolve_effective_theme(
        infographic.get_theme(), current_theme_, has_theme_override_);
    HeuristicTextMeasurer headless_measurer;
    InfographicSceneIR scene = compile_infographic_scene(
        infographic, theme, headless_measurer, requested_canvas_width(infographic), chart_builder_);
    return emit_scene_to_svg(scene);
}

flex::Group* FlexInfographic::to_flex(const UnifiedInfographic& infographic, flex::PlotScene& instance) {
    const Theme theme = resolve_effective_theme(
        infographic.get_theme(), current_theme_, has_theme_override_);
    HeuristicTextMeasurer measurer;
    auto scene = compile_infographic_scene(infographic, theme, measurer,
                                            requested_canvas_width(infographic), chart_builder_);
    return emit_scene_to_plot_scene(scene, instance);
}

flex::Group* FlexInfographic::to_flex(std::string_view source, flex::PlotScene& instance) {
    auto result = parse(std::string(source));
    if (!result.success) return nullptr;
    return to_flex(*result.infographic, instance);
}

// ========== 主题管理 ==========

void FlexInfographic::set_theme(const Theme& theme) {
    current_theme_ = theme;
    has_theme_override_ = true;
}

const Theme& FlexInfographic::get_theme() const {
    return current_theme_;
}

// ========== 模板信息 ==========

std::vector<std::string> FlexInfographic::get_available_templates() {
    // Every builtin TemplateType except the CustomComposed sentinel is resolvable by name.
    std::vector<std::string> names;
    names.reserve(static_cast<std::size_t>(TemplateType::CustomComposed));
    for (std::size_t i = 0; i < static_cast<std::size_t>(TemplateType::CustomComposed); ++i) {
        names.push_back(template_type_to_string(static_cast<TemplateType>(i)));
    }
    return names;
}

std::vector<std::string> FlexInfographic::get_templates_by_category(TemplateCategory category) {
    auto all = get_available_templates();
    std::vector<std::string> result;

    for (const auto& name : all) {
        if (get_template_category(string_to_template_type(name)) == category) {
            result.push_back(name);
        }
    }
    return result;
}

std::string FlexInfographic::get_template_description(TemplateType type) {
    switch (type) {
        case TemplateType::ListGridBadgeCard:
            return "Grid cards with badges - Best for KPI cards, metrics";
        case TemplateType::SequenceTimelineSimple:
            return "Simple timeline - Best for history, milestones";
        case TemplateType::CompareSwot:
            return "SWOT analysis (4 quadrants) - Best for strategic analysis";
        case TemplateType::ChartPieDonutPlainText:
            return "Donut chart - Best for distribution";
        case TemplateType::CustomComposed:
            return "Custom composition";
        default: {
            auto name = canonical_template_name(type);
            std::replace(name.begin(), name.end(), '-', ' ');
            return name;
        }
    }
}

bool FlexInfographic::validate_template_name(const std::string& template_name) {
    return try_resolve_template(template_name).has_value();
}

std::string FlexInfographic::get_template_requirements(TemplateType type) {
    switch (type) {
        case TemplateType::CompareSwot:
            return "Requires exactly 4 items: Strengths, Weaknesses, Opportunities, Threats";
        case TemplateType::CompareBinaryHorizontalUnderlineTextVs:
        case TemplateType::CompareBinaryHorizontalSimpleFold:
        case TemplateType::CompareBinaryHorizontalBadgeCardArrow:
        case TemplateType::CompareHierarchyLeftRightCircleNodePillBadge:
            return "Requires exactly 2 root items";
        case TemplateType::QuadrantQuarterSimpleCard:
        case TemplateType::QuadrantQuarterCircular:
        case TemplateType::QuadrantSimpleIllus:
            return "Requires exactly 4 items";
        default:
            return "Supports 1-8 items";
    }
}

// ========== 便利函数 ==========

std::string quick_infographic(const std::string& template_name,
                             const std::vector<std::string>& labels,
                             const std::vector<double>& values) {
    std::ostringstream ss;
    ss << "infographic " << template_name << "\ndata\n  items\n";

    for (size_t i = 0; i < labels.size(); ++i) {
        ss << "    - label " << labels[i] << "\n";
        if (i < values.size()) {
            ss << "      value " << values[i] << "\n";
        }
    }
    return ss.str();
}

std::string create_kpi_dashboard(const std::vector<std::pair<std::string, std::string>>& kpis) {
    std::ostringstream ss;
    ss << "infographic list-grid-badge-card\ndata\n  title Key Performance Indicators\n  items\n";

    for (const auto& kpi : kpis) {
        ss << "    - label " << kpi.first << "\n      desc " << kpi.second << "\n";
    }
    return ss.str();
}

std::string create_timeline(const std::vector<std::pair<std::string, std::string>>& events) {
    std::ostringstream ss;
    ss << "infographic sequence-timeline-simple\ndata\n  title Timeline\n  items\n";

    for (const auto& event : events) {
        ss << "    - label " << event.first << "\n      desc " << event.second << "\n";
    }
    return ss.str();
}

std::string create_comparison(const std::string& title,
                             const std::string& option_a, const std::vector<std::string>& features_a,
                             const std::string& option_b, const std::vector<std::string>& features_b) {
    std::ostringstream ss;
    ss << "infographic compare-binary-horizontal-underline-text-vs\ndata\n  title " << title << "\n  items\n";

    ss << "    - label " << option_a << "\n      children\n";
    for (const auto& f : features_a) ss << "        - label " << f << "\n";

    ss << "    - label " << option_b << "\n      children\n";
    for (const auto& f : features_b) ss << "        - label " << f << "\n";

    return ss.str();
}

std::string create_swot_analysis(const std::vector<std::string>& strengths,
                                const std::vector<std::string>& weaknesses,
                                const std::vector<std::string>& opportunities,
                                const std::vector<std::string>& threats) {
    std::ostringstream ss;
    ss << "infographic compare-swot\ndata\n  title SWOT Analysis\n  items\n";

    auto add_section = [&ss](const std::string& label, const std::vector<std::string>& items) {
        ss << "    - label " << label << "\n      children\n";
        for (const auto& item : items) ss << "        - label " << item << "\n";
    };

    add_section("Strengths", strengths);
    add_section("Weaknesses", weaknesses);
    add_section("Opportunities", opportunities);
    add_section("Threats", threats);

    return ss.str();
}

} // namespace flex::modules::infographic
