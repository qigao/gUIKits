/*
 * gUIkits - RenderCommand
 *
 * Backend-neutral drawing commands emitted after style and layout.
 */

#ifndef GUIKITS_RENDER_COMMAND_H
#define GUIKITS_RENDER_COMMAND_H

#include <gUIkits/export.h>

#include "render_frame.h"
#include <graphics/renderer.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gUIkits {

class Renderer;
class GUIKITS_API RenderCommandCache;
using gUIkits::graphics::Paint;
using gUIkits::graphics::PaintHandle;
using gUIkits::graphics::Transform;

struct BeginFrameCommand {
  RenderViewport viewport;
};

struct EndFrameCommand {};

struct ClearCommand {
  Color color;
};

struct SaveCommand {};
struct RestoreCommand {};

struct SetTransformCommand {
  Transform transform;
};

struct TranslateCommand {
  float x = 0.0f;
  float y = 0.0f;
};

struct RotateCommand {
  float degrees = 0.0f;
};

struct ScaleCommand {
  float x = 1.0f;
  float y = 1.0f;
};

struct SetGlobalAlphaCommand {
  float alpha = 1.0f;
};

struct BeginLayerCommand {
  float opacity = 1.0f;
  bool gaussian5 = false;
  float logical_blur_radius = 0.0f;
};
struct EndLayerCommand {};

struct SetShadowCommand {
  gUIkits::graphics::Shadow shadow;
};

struct ClearShadowCommand {};

struct SetBlurCommand {
  gUIkits::graphics::BlurFilter blur;
};

struct ClearBlurCommand {};

struct ClipRectCommand {
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
  float radius = 0.0f;
  bool continuous = false;
};

struct ResetClipCommand {};

struct FillPathCommand {
  std::string d;
  Paint paint = Paint::none();
};

struct StrokePathCommand {
  std::string d;
  Paint paint = Paint::none();
  float width = 0.0f;
};

struct DrawRectCommand {
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
  float radius = 0.0f;
  Paint fill = Paint::none();
  Paint stroke = Paint::none();
  float stroke_width = 0.0f;
};

struct DrawLineCommand {
  float x1 = 0.0f;
  float y1 = 0.0f;
  float x2 = 0.0f;
  float y2 = 0.0f;
  Paint paint = Paint::none();
  float width = 0.0f;
};

struct DrawCircleCommand {
  float cx = 0.0f;
  float cy = 0.0f;
  float radius = 0.0f;
  Paint fill = Paint::none();
  Paint stroke = Paint::none();
  float stroke_width = 0.0f;
};

struct DrawEllipseCommand {
  float cx = 0.0f;
  float cy = 0.0f;
  float radius_x = 0.0f;
  float radius_y = 0.0f;
  Paint fill = Paint::none();
  Paint stroke = Paint::none();
  float stroke_width = 0.0f;
};

struct DrawTextCommand {
  std::string text;
  float x = 0.0f;
  float y = 0.0f;
  std::string font;
  float size = 0.0f;
  bool bold = false;
  Color color{};
};

struct DrawImageCommand {
  std::string src;
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
  std::optional<Color> tint{};
};

struct DrawSvgCommand {
  std::string src;
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
};

struct DrawSvgDataCommand {
  std::string data;
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
};

using RenderCommand =
    std::variant<BeginFrameCommand, EndFrameCommand, ClearCommand, SaveCommand,
                 RestoreCommand, SetTransformCommand, TranslateCommand, RotateCommand, ScaleCommand,
                 SetGlobalAlphaCommand, SetShadowCommand, ClearShadowCommand,
                 SetBlurCommand, ClearBlurCommand, ClipRectCommand,
                 ResetClipCommand, FillPathCommand, StrokePathCommand,
                 DrawRectCommand, DrawLineCommand, DrawCircleCommand, DrawEllipseCommand, DrawTextCommand,
                 DrawImageCommand, DrawSvgCommand, DrawSvgDataCommand,
                 BeginLayerCommand, EndLayerCommand>;

enum class RenderValidationScope { Commands, CompleteFrame };

struct RenderValidationLimits {
  std::size_t max_commands = 65536;
  std::size_t max_payload_bytes = 8 * 1024 * 1024;
  std::size_t max_string_bytes = 1024 * 1024;
  std::size_t max_gradient_stops = 256;
  std::size_t max_state_depth = 256;
};

class GUIKITS_API RenderCommandList {
public:
  RenderCommandList() = delete;
  explicit RenderCommandList(const gUIkits::graphics::RendererCapabilities& capabilities);
  RenderCommandList(const gUIkits::graphics::RendererCapabilities& capabilities,
                    const Transform& transform_prefix);

  void begin_frame(const RenderViewport& viewport);
  void end_frame();
  void clear(const Color& color);
  void save();
  void restore();
  void set_transform(const Transform& transform);
  void translate(float x, float y);
  void rotate(float degrees);
  void scale(float x, float y);
  void set_global_alpha(float alpha);
  void begin_layer(float opacity, bool gaussian5 = false, float logical_blur_radius = 0.0f);
  void end_layer();
  // Isolated-layer lists must replay as one complete immediate frame.
  // Validation includes appended/cached command fragments and runs before
  // any backend frame or retained-cache mutation.
  bool has_layers() const;
  // A nonempty return freezes the selected physical local source for the
  // only layer. All other frames use the existing full-target profile.
  std::optional<gUIkits::graphics::LocalLayerSelection> validate_layers(Renderer& renderer) const;
  void set_shadow(const gUIkits::graphics::Shadow& shadow);
  void clear_shadow();
  void set_blur(const gUIkits::graphics::BlurFilter& blur);
  void clear_blur();
  void clip_rect(float x, float y, float width, float height);
  // Intersect the current clip with a circular or continuous (superellipse)
  // corner contour. Draw exterior shadows before installing the clip.
  void clip_rounded_rect(float x, float y, float width, float height,
                         float radius, bool continuous = false);
  void reset_clip();
  void push_transform_prefix(const Transform& transform);
  void pop_transform_prefix();
  void fill_path(std::string d, const Paint& paint);
  void stroke_path(std::string d, const Paint& paint, float width);
  void draw_rect(float x, float y, float width, float height, float radius,
                 const Paint& fill, const Paint& stroke, float stroke_width);
  void draw_line(float x1, float y1, float x2, float y2, const Paint& paint,
                 float width);
  void draw_circle(float cx, float cy, float radius, const Paint& fill,
                   const Paint& stroke, float stroke_width);
  void draw_ellipse(float cx, float cy, float radius_x, float radius_y,
                    const Paint& fill, const Paint& stroke, float stroke_width);
  void draw_text(std::string text, float x, float y, std::string font,
                 float size, bool bold, const Color& color);
  void draw_image(std::string src, float x, float y, float width,
                  float height);
  void draw_image_tinted(std::string src, float x, float y, float width,
                         float height, const Color& multiplier);
  // Checks recorded structure, payload limits, and backend-independent values.
  // A fragment can borrow the calling frame's state.
  void validate_snapshot(
      RenderValidationScope scope = RenderValidationScope::Commands,
      const RenderValidationLimits& limits = {}) const;
  void validate_backend_commands(const gUIkits::graphics::RendererCapabilities& capabilities) const;
  void validate_shadow_and_blur(const gUIkits::graphics::RendererCapabilities& capabilities) const;
  void validate_image_tints(const gUIkits::graphics::RendererCapabilities& capabilities) const;
  void draw_svg(std::string src, float x, float y, float width, float height);
  void draw_svg_data(std::string data, float x, float y, float width,
                     float height);

  void replay(Renderer& renderer) const;
  void replay(Renderer& renderer, const RenderValidationLimits& limits) const;
  void replay_retained(Renderer& renderer, RenderCommandCache& cache) const;
  void replay_retained(Renderer& renderer, RenderCommandCache& cache,
                       const RenderValidationLimits& limits) const;
  uint64_t signature() const;
  void reset();
  void reserve(size_t capacity);
  void append(const RenderCommandList& other);
  void append(const std::vector<RenderCommand>& commands);
  void append_with_transform_prefix(const std::vector<RenderCommand>& commands);

  const gUIkits::graphics::RendererCapabilities& capabilities() const { return capabilities_; }
  const std::vector<RenderCommand>& commands() const { return commands_; }

private:
  struct LayerReplayPlan {
    std::optional<gUIkits::graphics::LocalLayerSelection> selection;
    std::vector<std::pair<std::size_t,gUIkits::graphics::LocalPaintProof>> prepared;
  };
  LayerReplayPlan prepare_layers(Renderer& renderer) const;
  void add(RenderCommand command);

  gUIkits::graphics::RendererCapabilities capabilities_{};
  Transform base_transform_prefix_{};
  Transform transform_prefix_{};
  std::vector<Transform> transform_prefix_stack_;
  std::vector<RenderCommand> commands_;
};

class GUIKITS_API RenderCommandCache {
public:
  ~RenderCommandCache() = default;
  void clear(Renderer& renderer);
  bool empty() const { return entries_.empty(); }

private:
  friend class RenderCommandList;

  struct Entry {
    PaintHandle handle = nullptr;
    uint64_t content_signature = 0;
    Transform transform{};
    bool retained = false;
  };

  std::vector<Entry> entries_;
  std::vector<Entry> pending_entries_;
};

} // namespace gUIkits

#endif // GUIKITS_RENDER_COMMAND_H
