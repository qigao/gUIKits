#pragma once

#include <infographic/ir/scene_ir.h>

#include <charts/ui/scene_types.h>

namespace flex::modules::infographic {

// Lowers a platform-independent InfographicSceneIR into an interactive flex::PlotScene
// subtree: absolute-positioned shapes, wrapped text lines, embedded SVG fragments and
// hover highlight regions. The returned group is owned by the PlotScene arena.
flex::Group* emit_scene_to_plot_scene(const InfographicSceneIR& scene,
                                      flex::PlotScene& instance);

} // namespace flex::modules::infographic
