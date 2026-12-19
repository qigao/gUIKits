#include <infographic_component.h>
#include <infographic/renderer/plot_scene_emitter.h>
#include <charts/ui/scene_types.h>

#include <algorithm>
#include <cmath>
#include <parser/unified_parser.h>
#include <core/tlog.h>

namespace flex::modules::infographic {

void InfographicComponent::register_component() {
    flex::ComponentRegistry::instance().register_component("Infographic", 
        [](const flex::Props& props) -> std::shared_ptr<flex::Node> {
            const std::string source = flex::get_prop_string(props, "source", "");
            const float width = flex::get_prop_float(props, "width", 600.0f);
            const float height = flex::get_prop_float(props, "height", 500.0f);
            if (source.empty() || !std::isfinite(width) || !std::isfinite(height) ||
                width <= 0.0f || height <= 0.0f) {
                TLOG_ERROR("Infographic component requires non-empty source and positive finite dimensions");
                return nullptr;
            }

            UnifiedParser parser;
            auto result = parser.parse(source);
            if (!result.success) {
                TLOG_ERRORF("Infographic parse error at {}:{}: {}", result.error_line,
                            result.error_column, result.get_error());
                return nullptr;
            }

            auto instance = flex::PlotScene::create(width, height);
            flex::Group* root = InfographicComponent::build(*result.infographic, *instance,
                                                             width, height);
            if (!root) return nullptr;
            return std::shared_ptr<flex::Node>(root, [instance](flex::Node*) mutable {
                instance.reset();
            });
        });
}

flex::Group* InfographicComponent::build(const UnifiedInfographic& info, flex::PlotScene& instance) {
    return build(info, instance, 600.0f, 500.0f);
}

flex::Group* InfographicComponent::build(const UnifiedInfographic& info, flex::PlotScene& instance,
                                         float width, float height) {
    return build(info, instance, width, height, {});
}

flex::Group* InfographicComponent::build(
    const UnifiedInfographic& info, flex::PlotScene& instance, float width,
    float height, const InfographicComponentBuildOptions& options) {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0)
        return nullptr;
    HeuristicTextMeasurer measurer;
    auto ir = compile_infographic_scene(info, info.get_theme(), measurer, width, options.chart_builder,
                                        options.show_title);
    ir.height = std::max(ir.height, height);
    if (!options.show_background) ir.background.a = 0;
    auto* root = emit_scene_to_plot_scene(ir, instance);
    root->set_id("infographic-root");
    return root;
}

} // namespace flex::modules::infographic
