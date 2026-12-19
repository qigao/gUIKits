#pragma once

#include <infographic/ir/scene_ir.h>

#include <ir/unified_infographic.h>

#include <charts/ui/scene_types.h>
#include <string>

namespace flex::modules::infographic {

struct InfographicComponentBuildOptions {
    bool show_background = true;
    bool show_title = true;
    GChartSceneBuilder chart_builder = nullptr;
};

class InfographicComponent {
public:
    static void register_component();
    /** @deprecated Use create_guikits_infographic for interactive UI. */
    static flex::Group* build(const UnifiedInfographic& infographic, flex::PlotScene& instance);
    /** @deprecated Use create_guikits_infographic for interactive UI. */
    static flex::Group* build(const UnifiedInfographic& infographic, flex::PlotScene& instance,
                              float width, float height);
    static flex::Group* build(const UnifiedInfographic& infographic,
                              flex::PlotScene& instance, float width,
                              float height,
                              const InfographicComponentBuildOptions& options);
};

} // namespace flex::modules::infographic
