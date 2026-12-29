// Backend-independent drawing interface.
#pragma once

#include <graphics/types.h>
#include <cstddef>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace gUIkits::graphics {

// Opaque handles for backend-specific objects
using CanvasHandle = void*;
using PaintHandle = void*;

// Complete frames are still recorded. This describes the subset that must be
// rasterized when the preceding frame is available. All units are device pixels.
struct FrameDamage {
    int x = 0, y = 0, width = 0, height = 0, scroll_y = 0;
    int fixed_right = 0; // Non-scrolling pixels at the right edge, e.g. a scrollbar.
};

enum class DamageResult { Direct, Baseline, Partial };

// Optional interface. Backends without a persistent surface keep end_frame().
class IncrementalRenderer {
public:
    virtual ~IncrementalRenderer() = default;
    virtual DamageResult end_frame_with_damage(const FrameDamage& damage) = 0;
};

struct RendererCapabilities {
    bool retained_mode = false;
    bool surface_recreation = false;
    bool path_drawing = true;
    bool raster_images = true;
    bool svg_images = true;
    bool rotation = true;
    bool scaling = true;
    bool shadow = false;
    bool blur = false;
    bool image_tint = false; // immediate single-pass raster multiplier
    bool isolated_layers = false; // explicit immediate group composition
    bool gaussian_layers = false; // fixed physical-pixel Gaussian5 on a subtree
    bool variable_gaussian_layers = false; // bounded logical-radius Gaussian17
    bool local_gaussian_layers = false; // explicitly selected physical tile
    bool rounded_clip = false; // transformed, intersecting rounded content mask
};

// Conservative post-transform logical support, not a layout rectangle.
// Separate edges avoid narrowing a union to origin + rounded size.
struct LocalLayerSource
{
    float left = 0, top = 0, right = 0, bottom = 0;
};

// Selected physical source and root extent, frozen for immediate replay.
// The requested output is the entire root; parent clip stays independent.
struct LocalLayerSelection
{
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    int surface_width = 0, surface_height = 0;
};

class Renderer;

// Ephemeral read-only proof and exact backend-owned paint replay.
// Consumed synchronously on the same renderer in the immediate frame;
// not a retained command or a second resource cache.
struct LocalPaintProof {
    LocalLayerSource source;
    std::function<void(Renderer&)> replay;
};

inline bool valid_image_tint(const Color& multiplier) noexcept {
    const auto unit = [](float v) { return v >= 0.0f && v <= 1.0f; };
    return unit(multiplier.r) && unit(multiplier.g) &&
           unit(multiplier.b) && unit(multiplier.a);
}

struct TextMetrics {
    float width = 0.0f;
    float height = 0.0f;
};

// ============================================================================
// Renderer Interface
// ============================================================================

class Renderer {
public:
    virtual ~Renderer() = default;

    // Frame control
    virtual void begin_frame(float width, float height, float pixel_ratio) = 0;
    virtual void end_frame() = 0;
    virtual bool requires_surface_recreation() const { return false; }
    virtual void acknowledge_surface_recreation() {}

    // Retained mode control - call before begin_frame() to enable
    virtual void set_retained_mode(bool enabled) = 0;
    bool retained_mode() const { return retained_mode_; }

    // Transform stack
    virtual void save() = 0;
    virtual void restore() = 0;
    virtual void reset() = 0;
    virtual void set_transform(const Transform& transform) = 0;
    virtual void translate(float x, float y) = 0;
    virtual void rotate(float degrees) = 0;
    virtual void scale(float sx, float sy) = 0;

    // Clipping
    virtual void clip_rect(float x, float y, float w, float h) = 0;
    virtual void clip_rounded_rect(float, float, float, float, float, bool = false) {
        throw std::logic_error("rounded clipping is unavailable on this renderer");
    }
    virtual void reset_clip() = 0;

    // Global opacity
    virtual void set_global_alpha(float alpha) = 0;

    // Explicit group opacity is distinct from per-draw global alpha.
    // Preflight is read-only and checks the admitted full-frame recording
    // profile/budgets; actual resource preparation can still fail.
    virtual void validate_layer_plan(float, float, float, std::size_t, std::size_t,
                                     std::size_t = 0, std::size_t = 0,
                                     float = 0.0f) const {
        throw std::logic_error("renderer does not support isolated layers");
    }
    virtual void begin_layer(float) {
        throw std::logic_error("renderer does not support isolated layers");
    }
    virtual void begin_gaussian_layer(float) {
        throw std::logic_error("renderer does not support Gaussian5 layers");
    }
    // Logical radius, admitted against the selected surface before replay.
    virtual void begin_gaussian_layer(float, float) {
        throw std::logic_error("renderer does not support variable Gaussian layers");
    }
    // Read-only selection for a complete, single-filter frame. Null means
    // the explicit full-target profile was chosen, not a retry after failure.
    virtual std::optional<LocalLayerSelection> select_local_gaussian_layer(
        float, float, float, float, bool, float, const LocalLayerSource&) const {
        return std::nullopt;
    }
    virtual void begin_local_gaussian_layer(float, bool, float, const LocalLayerSelection&) {
        throw std::logic_error("renderer does not support local Gaussian layers");
    }
    virtual void end_layer() {
        throw std::logic_error("renderer does not support isolated layers");
    }

    // Effects
    virtual void set_shadow(const Shadow& shadow) = 0;
    virtual void clear_shadow() = 0;
    virtual void set_blur(const BlurFilter& blur) = 0;
    virtual void clear_blur() = 0;

    // Core drawing (immediate mode)
    virtual void fill_path(const std::string& d, const Paint& paint) = 0;
    virtual void stroke_path(const std::string& d, const Paint& paint, float width) = 0;
    virtual void draw_line(float x1, float y1, float x2, float y2, const Paint& paint, float width) = 0;

    // Optimized primitives (immediate mode)
    virtual void draw_rect(float x, float y, float w, float h, float r,
                          const Paint& fill, const Paint& stroke, float stroke_width) = 0;
    virtual void draw_circle(float cx, float cy, float r,
                            const Paint& fill, const Paint& stroke, float stroke_width) = 0;
    virtual void draw_ellipse(float cx, float cy, float rx, float ry,
                             const Paint& fill, const Paint& stroke, float stroke_width) = 0;

    // Text rendering
    virtual void draw_text(const std::string& text, float x, float y,
                          const std::string& font_family, float font_size,
                          bool bold, const Color& color) = 0;

    // A backend may prove ordinary text coverage and freeze the resolved
    // font, placement and surface metrics without loading or queuing paint.
    // Null means this text is not admitted to the local profile.
    virtual std::optional<LocalPaintProof> prepare_local_text(
        const std::string&, float, float, const std::string&, float, bool,
        const Transform&, const Color&, float, const Shadow&, const BlurFilter&) const {
        return std::nullopt;
    }
    // Frame-local aggregate preparation budget, separate from GPU layer
    // admission. Only backends that can prepare real path geometry opt in.
    virtual std::size_t local_path_quad_budget() const { return 0U; }
    virtual std::optional<LocalPaintProof> prepare_local_path(
        const std::string&, const Paint&, float, const Transform&, float,
        std::size_t&) const {
        return std::nullopt;
    }

    // Actual native primitive coverage without image loading or GPU recording.
    virtual std::optional<LocalPaintProof> prepare_local_rect(
        float, float, float, float, float, const Paint&, const Paint&, float,
        const Transform&, float, std::size_t&) const { return std::nullopt; }
    // An absent radius_y selects the existing circle draw; a present value
    // selects the ellipse draw, including its nonuniform analytic profile.
    virtual std::optional<LocalPaintProof> prepare_local_round_shape(
        float, float, float, std::optional<float>, const Paint&, const Paint&, float,
        const Transform&, float, std::size_t&) const { return std::nullopt; }
    virtual std::optional<LocalPaintProof> prepare_local_line(
        float, float, float, float, const Paint&, float,
        const Transform&, float, std::size_t&) const { return std::nullopt; }
    virtual std::optional<LocalPaintProof> prepare_local_image(
        const std::string&, float, float, float, float,
        const std::optional<Color>&, const Transform&, float,
        const Shadow&, const BlurFilter&) const { return std::nullopt; }

    // Explicit optional real-metrics capability. Returning false means this
    // backend does not provide text measurement; out_metrics remains unchanged.
    virtual bool measure_text(const std::string& text,
                              const std::string& font_family, float font_size,
                              bool bold, TextMetrics& out_metrics) {
        (void)text;
        (void)font_family;
        (void)font_size;
        (void)bold;
        (void)out_metrics;
        return false;
    }

    // Optional asset facade. Backends that support runtime font registration
    // override these methods; custom renderers remain source-compatible.
    virtual bool register_font(const std::string& family,
                               const std::string& path) {
        (void)family;
        (void)path;
        return false;
    }
    virtual void unregister_font(const std::string& family) {
        (void)family;
    }

    // Image rendering
    virtual void draw_image(const std::string& src, float x, float y, float width, float height) = 0;

    // Explicit effect; unsupported renderers must not silently draw the source.
    virtual void draw_image_tinted(const std::string&, float, float, float, float,
                                   const Color&) {
        throw std::logic_error("renderer does not support raster image tint");
    }

    // SVG rendering
    virtual void draw_svg(const std::string& src, float x, float y, float width, float height) = 0;
    virtual void draw_svg_data(const std::string& data, float x, float y, float width, float height) = 0;

    // Clear
    virtual void clear(const Color& color) = 0;

    // Viewport query (for culling)
    virtual Bounds viewport() const = 0;

    // Renderer feature matrix for backend-aware host/widget decisions.
    virtual RendererCapabilities capabilities() const {
        RendererCapabilities caps;
        caps.retained_mode = supports_retained_mode();
        return caps;
    }

    // -------------------------------------------
    // Retained Mode API (optional optimization)
    // -------------------------------------------
    // Usage:
    //   renderer->set_retained_mode(true);  // Enable once at startup
    //   // ... in render loop:
    //   renderer->begin_frame(w, h, 1.0f);  // Respects retained_mode setting
    //   instance->render(*renderer);
    //   renderer->end_frame();

    virtual bool supports_retained_mode() const = 0;
    virtual void set_retained_insertion_anchor(PaintHandle before) {
        (void)before;
    }
    virtual void remove_cached(PaintHandle paint) = 0;

    // Push cached objects (returns opaque handle)
    virtual PaintHandle push_rect(float x, float y, float w, float h, float r,
                                  const Paint& fill, const Paint& stroke, float stroke_width,
                                  const Transform& transform, float alpha) = 0;
    virtual PaintHandle push_circle(float cx, float cy, float r,
                                   const Paint& fill, const Paint& stroke, float stroke_width,
                                   const Transform& transform, float alpha) = 0;
    virtual PaintHandle push_ellipse(float cx, float cy, float rx, float ry,
                                    const Paint& fill, const Paint& stroke, float stroke_width,
                                    const Transform& transform, float alpha) = 0;
    virtual PaintHandle push_polygon(int sides, float radius,
                                    const Paint& fill, const Paint& stroke, float stroke_width,
                                    const Transform& transform, float alpha) = 0;
    virtual PaintHandle push_star(int points, float outer_radius, float inner_radius,
                                  const Paint& fill, const Paint& stroke, float stroke_width,
                                  const Transform& transform, float alpha) = 0;
    virtual PaintHandle push_path(const std::string& d,
                                 const Paint& fill, const Paint& stroke, float stroke_width,
                                 const Transform& transform, float alpha) = 0;
    virtual PaintHandle push_text(const std::string& text, const std::string& font_family,
                                  float font_size, bool bold, const Color& color,
                                  const Transform& transform, float alpha) {
        (void)text;
        (void)font_family;
        (void)font_size;
        (void)bold;
        (void)color;
        (void)transform;
        (void)alpha;
        return nullptr;
    }
    virtual PaintHandle push_image(const std::string& src, float width, float height,
                                   const Transform& transform, float alpha) {
        (void)src;
        (void)width;
        (void)height;
        (void)transform;
        (void)alpha;
        return nullptr;
    }
    virtual PaintHandle push_svg(const std::string& src, float width, float height,
                                 const Transform& transform, float alpha) {
        (void)src;
        (void)width;
        (void)height;
        (void)transform;
        (void)alpha;
        return nullptr;
    }
    virtual PaintHandle push_svg_data(const std::string& data, float width, float height,
                                      const Transform& transform, float alpha) {
        (void)data;
        (void)width;
        (void)height;
        (void)transform;
        (void)alpha;
        return nullptr;
    }

    // Update cached object transform
    virtual void update_transform(PaintHandle paint, const Transform& transform) = 0;

protected:
    bool retained_mode_ = false;
};

} // namespace gUIkits::graphics
