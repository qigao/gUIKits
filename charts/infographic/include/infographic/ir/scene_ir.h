#pragma once

#include <infographic/ir/unified_infographic.h>
#include <infographic/layout/text_measurer.h>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gcanvas { class Image; }

namespace flex::modules::infographic {

struct ColorRGBA {
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
    static ColorRGBA from_hex(std::string_view hex, float alpha_mul = 1.0f) noexcept;
};

struct GradientStop {
    float offset = 0.0f;
    ColorRGBA color{};
};

struct SolidFill { ColorRGBA color{}; };

struct LinearGradientFill {
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 1.0f;
    std::vector<GradientStop> stops;
};

struct RadialGradientFill {
    float cx = 0.0f, cy = 0.0f, radius = 1.0f;
    std::vector<GradientStop> stops;
};

using PaintSpec = std::variant<std::monostate, SolidFill, LinearGradientFill, RadialGradientFill>;

struct StrokeSpec {
    ColorRGBA color{};
    float width = 1.0f;
    std::vector<float> dash_array;
    bool round_cap = true;
    bool round_join = true;
};

struct DropShadowSpec {
    float offset_x = 0.0f;
    float offset_y = 4.0f;
    float blur_radius = 12.0f;
    ColorRGBA color{0.0f, 0.0f, 0.0f, 0.10f};
};

enum class PathVerb : uint8_t { MoveTo, LineTo, QuadTo, CubicTo, Close };

struct PathCmd {
    PathVerb verb = PathVerb::MoveTo;
    std::array<float, 6> pts{};
};

struct Path2D {
    std::vector<PathCmd> cmds;
    void move_to(float x, float y) { cmds.push_back({PathVerb::MoveTo, {x, y}}); }
    void line_to(float x, float y) { cmds.push_back({PathVerb::LineTo, {x, y}}); }
    void quad_to(float cx, float cy, float x, float y) { cmds.push_back({PathVerb::QuadTo, {cx, cy, x, y}}); }
    void cubic_to(float c1x, float c1y, float c2x, float c2y, float x, float y) {
        cmds.push_back({PathVerb::CubicTo, {c1x, c1y, c2x, c2y, x, y}});
    }
    void close() { cmds.push_back({PathVerb::Close, {}}); }
};

enum class MarkerKind : uint8_t { None = 0, ArrowHead, CircleDot };
enum class SceneTextAlign : uint8_t { Left = 0, Center, Right };

struct SceneRect {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    std::array<float, 4> radii{0.0f, 0.0f, 0.0f, 0.0f};
    PaintSpec fill;
    std::optional<StrokeSpec> stroke;
    std::optional<DropShadowSpec> shadow;
    bool allow_rough_stylize = true;
};

struct ScenePath {
    Path2D path;
    PaintSpec fill;
    std::optional<StrokeSpec> stroke;
    MarkerKind marker_end = MarkerKind::None;
    bool allow_rough_stylize = true;
};

struct SceneText {
    float x = 0.0f;
    float y = 0.0f;
    WrappedTextBlock block;
    TextStyle style;
    ColorRGBA color{};
    SceneTextAlign align = SceneTextAlign::Left;
};

// Optional embedded SVG payload for fast-path gChart delegation before full ZRender element lowering
struct EmbeddedSvgFragment {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::string raw_svg;
};

using SceneNode = std::variant<SceneRect, ScenePath, SceneText, EmbeddedSvgFragment>;

struct HitRegion {
    std::size_t item_index = 0;
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    std::string label;
    std::string value_formatted;
};

struct InfographicSceneIR {
    float width = 840.0f;
    float height = 600.0f;
    ColorRGBA background{1.0f, 1.0f, 1.0f, 1.0f};
    uint64_t deterministic_seed = 0x517CC1B727220A95ULL;

    std::vector<SceneNode> nodes;
    std::vector<HitRegion> hit_regions;
};

// Cross-module pipeline interfaces
float emit_scene_title_header(InfographicSceneIR& scene,
                              const UnifiedInfographic& model,
                              const Theme& theme,
                              const TextMeasurer& measurer,
                              float canvas_width, bool show_title = true);

InfographicSceneIR build_track_infographic_scene(const UnifiedInfographic& model,
                                                 const TemplateDescriptor& desc,
                                                 const Theme& theme,
                                                 const TextMeasurer& measurer,
                                                 float requested_width, bool show_title = true);

InfographicSceneIR build_glayout_topology_scene(const UnifiedInfographic& model,
                                                const TemplateDescriptor& desc,
                                                const Theme& theme,
                                                const TextMeasurer& measurer,
                                                float requested_width, bool show_title = true);

InfographicSceneIR build_gchart_delegated_scene(const UnifiedInfographic& model,
                                                const TemplateDescriptor& desc,
                                                const Theme& theme,
                                                const TextMeasurer& measurer,
                                                float requested_width, bool show_title = true);

void apply_theme_stylizer_pass(InfographicSceneIR& scene, const Theme& theme);
std::string emit_scene_to_svg(const InfographicSceneIR& scene);

// A builder belongs to its caller. Static libraries and DLLs never share a registry.
using GChartSceneBuilder = InfographicSceneIR (*)(const UnifiedInfographic& model,
                                                  const TemplateDescriptor& desc,
                                                  const Theme& theme,
                                                  const TextMeasurer& measurer,
                                                  float requested_width, bool show_title);

InfographicSceneIR compile_infographic_scene(const UnifiedInfographic& model,
                                             const Theme& theme,
                                             const TextMeasurer& measurer,
                                             float width,
                                             GChartSceneBuilder chart_builder = nullptr, bool show_title = true);
InfographicSceneIR build_proportional_scene(const UnifiedInfographic& model,
                                            const TemplateDescriptor& desc,
                                            const Theme& theme,
                                            const TextMeasurer& measurer,
                                            float width, bool show_title = true);
// Keep this cache with the Context. Images are owned by that Context.
struct SceneImageCache {
    gcanvas::Context* owner = nullptr;
    std::unordered_map<std::string, gcanvas::Image*> images;
};

void render_scene_to_gcanvas(const InfographicSceneIR&, gcanvas::Context&,
                             gcanvas::Font& regular, gcanvas::Font& bold,
                             SceneImageCache& cache);

} // namespace flex::modules::infographic
