/*
 * gUIkits - Renderer
 *
 * Adapts backend-neutral commands to the runtime renderer.
 */

#ifndef GUIKITS_RENDERER_H
#define GUIKITS_RENDERER_H

#include <gUIkits/export.h>

#include "graphics/renderer.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gUIkits {

class GUIKITS_API RenderCommandList;
class GUIKITS_API RenderCommandCache;

// Re-export flex types for convenience
using gUIkits::graphics::Paint;
using gUIkits::graphics::Transform;
using gUIkits::graphics::Bounds;

/**
 * Renderer - backend adapter
 *
 * The backend is determined by the gUIkits::graphics::Renderer implementation passed to Box.
 * Callers emit RenderCommandList instances; replay is the only drawing path.
 */
class Renderer {
public:
  explicit Renderer(gUIkits::graphics::Renderer* renderer)
    : flex_renderer_(renderer) {}

  gUIkits::graphics::Bounds viewport() const { return flex_renderer_->viewport(); }
  gUIkits::graphics::RendererCapabilities capabilities() const { return flex_renderer_->capabilities(); }
  bool requires_surface_recreation() const { return flex_renderer_->requires_surface_recreation(); }
  graphics::IncrementalRenderer* incremental() const {
    return dynamic_cast<graphics::IncrementalRenderer*>(flex_renderer_);
  }

  bool supports_rotation() const { return capabilities().rotation; }
  bool supports_scaling() const { return capabilities().scaling; }
  bool supports_raster_images() const { return capabilities().raster_images; }
  bool supports_svg_images() const { return capabilities().svg_images; }
  bool supports_shadow() const { return capabilities().shadow; }

  bool measure_text(const std::string& text, const std::string& font,
                    float size, bool bold, gUIkits::graphics::TextMetrics& out_metrics) {
    std::string glyphs;
    return flex_renderer_->measure_text(
        font_text(text,font,glyphs), font.empty() ? "Arial" : font, size, bold, out_metrics);
  }

  GUIKITS_API bool register_emoji_font(const std::string& path, std::string_view sequences);
  bool register_font(const std::string& family, const std::string& path) {
    if (!flex_renderer_->register_font(family, path)) return false;
    if (emoji_ && family == emoji_->family) emoji_.reset();
    ++font_revision_;
    return true;
  }
  void unregister_font(const std::string& family) {
    flex_renderer_->unregister_font(family);
    if (emoji_ && family == emoji_->family) emoji_.reset();
    ++font_revision_;
  }

private:
  friend class RenderCommandList;
  friend class RenderCommandCache;

  void begin_frame(float width, float height, float pixel_ratio) {
    flex_renderer_->begin_frame(width, height, pixel_ratio);
  }

  void end_frame() { flex_renderer_->end_frame(); }
  void clear(const gUIkits::graphics::Color& color) { flex_renderer_->clear(color); }
  void set_retained_mode(bool enabled) { flex_renderer_->set_retained_mode(enabled); }
  bool supports_retained_mode() const { return flex_renderer_->supports_retained_mode(); }
  void set_retained_insertion_anchor(gUIkits::graphics::PaintHandle before) {
    flex_renderer_->set_retained_insertion_anchor(before);
  }

  void save() { flex_renderer_->save(); }
  void restore() { flex_renderer_->restore(); }
  void set_transform(const gUIkits::graphics::Transform& transform) {
    flex_renderer_->set_transform(transform);
  }
  
  void translate(float x, float y) { flex_renderer_->translate(x, y); }
  void rotate(float degrees) { flex_renderer_->rotate(degrees); }
  void scale(float sx, float sy) { flex_renderer_->scale(sx, sy); }
  
  void set_global_alpha(float alpha) { flex_renderer_->set_global_alpha(alpha); }
  void validate_layer_plan(float width, float height, float pixel_ratio,
                           std::size_t depth, std::size_t count,
                           std::size_t filters = 0, std::size_t variable_filters = 0,
                           float max_logical_blur = 0.0f) const {
    flex_renderer_->validate_layer_plan(width, height, pixel_ratio, depth, count,
                                        filters, variable_filters, max_logical_blur);
  }
  void begin_layer(float opacity) { flex_renderer_->begin_layer(opacity); }
  void begin_gaussian_layer(float opacity) { flex_renderer_->begin_gaussian_layer(opacity); }
  void begin_gaussian_layer(float opacity, float radius) {
    flex_renderer_->begin_gaussian_layer(opacity, radius);
  }
  std::optional<gUIkits::graphics::LocalLayerSelection> select_local_gaussian_layer(
      float width, float height, float pixel_ratio, float opacity, bool gaussian5,
      float radius, const gUIkits::graphics::LocalLayerSource& source) const {
    return flex_renderer_->select_local_gaussian_layer(width,height,pixel_ratio,opacity,
                                                        gaussian5,radius,source);
  }
  void begin_local_gaussian_layer(float opacity, bool gaussian5, float radius,
                                 const gUIkits::graphics::LocalLayerSelection& selection) {
    flex_renderer_->begin_local_gaussian_layer(opacity,gaussian5,radius,selection);
  }
  void end_layer() { flex_renderer_->end_layer(); }
  void set_shadow(const gUIkits::graphics::Shadow& shadow) { flex_renderer_->set_shadow(shadow); }
  void clear_shadow() { flex_renderer_->clear_shadow(); }
  void set_blur(const gUIkits::graphics::BlurFilter& blur) { flex_renderer_->set_blur(blur); }
  void clear_blur() { flex_renderer_->clear_blur(); }

  void fill_path(const std::string& d, const gUIkits::graphics::Paint& paint) {
    flex_renderer_->fill_path(d, paint);
  }

  void stroke_path(const std::string& d, const gUIkits::graphics::Paint& paint, float width) {
    flex_renderer_->stroke_path(d, paint, width);
  }
  
  void draw_rect(float x, float y, float w, float h, float r,
                 const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint& stroke, float stroke_width) {
    flex_renderer_->draw_rect(x, y, w, h, r, fill, stroke, stroke_width);
  }

  void draw_line(float x1, float y1, float x2, float y2,
                 const gUIkits::graphics::Paint& paint, float width) {
    flex_renderer_->draw_line(x1, y1, x2, y2, paint, width);
  }

  void draw_circle(float cx, float cy, float radius,
                   const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint& stroke,
                   float stroke_width) {
    flex_renderer_->draw_circle(cx, cy, radius, fill, stroke, stroke_width);
  }

  void draw_ellipse(float cx, float cy, float rx, float ry,
                    const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint& stroke,
                    float stroke_width) {
    flex_renderer_->draw_ellipse(cx, cy, rx, ry, fill, stroke, stroke_width);
  }
  
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_text(
      const std::string& text, float x, float y, const std::string& font,
      float size, bool bold, const gUIkits::graphics::Transform& transform,const gUIkits::graphics::Color& color,
      float alpha,const gUIkits::graphics::Shadow& shadow,const gUIkits::graphics::BlurFilter& blur) const {
    std::string glyphs;
    return flex_renderer_->prepare_local_text(font_text(text,font,glyphs),x,y,font.empty() ? "Arial" : font,
                                               size,bold,transform,color,alpha,shadow,blur);
  }
  std::size_t local_path_quad_budget() const {
    return flex_renderer_->local_path_quad_budget();
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_path(
      const std::string& data,const gUIkits::graphics::Paint& paint,float width,
      const gUIkits::graphics::Transform& transform,float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_path(data,paint,width,transform,alpha,remaining_quads);
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_rect(
      float x,float y,float w,float h,float radius,const gUIkits::graphics::Paint& fill,
      const gUIkits::graphics::Paint& stroke,float stroke_width,const gUIkits::graphics::Transform& transform,
      float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_rect(x,y,w,h,radius,fill,stroke,stroke_width,
                                               transform,alpha,remaining_quads);
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_round_shape(
      float cx,float cy,float rx,std::optional<float> ry,const gUIkits::graphics::Paint& fill,
      const gUIkits::graphics::Paint& stroke,float width,const gUIkits::graphics::Transform& transform,
      float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_round_shape(cx,cy,rx,ry,fill,stroke,width,
                                                      transform,alpha,remaining_quads);
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_line(
      float x1,float y1,float x2,float y2,const gUIkits::graphics::Paint& paint,float width,
      const gUIkits::graphics::Transform& transform,float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_line(x1,y1,x2,y2,paint,width,
                                               transform,alpha,remaining_quads);
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_image(
      const std::string& src,float x,float y,float w,float h,
      const std::optional<gUIkits::graphics::Color>& tint,const gUIkits::graphics::Transform& transform,float alpha,
      const gUIkits::graphics::Shadow& shadow,const gUIkits::graphics::BlurFilter& blur) const {
    return flex_renderer_->prepare_local_image(src,x,y,w,h,tint,transform,alpha,shadow,blur);
  }
  void replay_local_paint(const gUIkits::graphics::LocalPaintProof& proof) {
    proof.replay(*flex_renderer_);
  }

  void draw_text(const std::string& text, float x, float y,
                 const std::string& font, float size, bool bold, const gUIkits::graphics::Color& col) {
    std::string glyphs;
    flex_renderer_->draw_text(font_text(text,font,glyphs), x, y, font.empty() ? "Arial" : font, size, bold, col);
  }

  void draw_image(const std::string& src, float x, float y, float w, float h) {
    flex_renderer_->draw_image(src, x, y, w, h);
  }

  void draw_image_tinted(const std::string& src, float x, float y, float w,
                         float h, const gUIkits::graphics::Color& multiplier) {
    flex_renderer_->draw_image_tinted(src, x, y, w, h, multiplier);
  }

  void draw_svg(const std::string& src, float x, float y, float w, float h) {
    flex_renderer_->draw_svg(src, x, y, w, h);
  }

  void draw_svg_data(const std::string& data, float x, float y, float w,
                     float h) {
    flex_renderer_->draw_svg_data(data, x, y, w, h);
  }

  void clip_rect(float x, float y, float w, float h) {
    flex_renderer_->clip_rect(x, y, w, h);
  }
  void clip_rounded_rect(float x, float y, float w, float h, float r, bool continuous) {
    flex_renderer_->clip_rounded_rect(x, y, w, h, r, continuous);
  }

  void reset_clip() { flex_renderer_->reset_clip(); }

  void remove_cached(gUIkits::graphics::PaintHandle paint) {
    flex_renderer_->remove_cached(paint);
  }

  gUIkits::graphics::PaintHandle push_rect(float x, float y, float w, float h, float r,
                              const gUIkits::graphics::Paint& fill,
                              const gUIkits::graphics::Paint& stroke, float stroke_width,
                              const gUIkits::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_rect(x, y, w, h, r, fill, stroke,
                                     stroke_width, transform, alpha);
  }

  gUIkits::graphics::PaintHandle push_circle(float cx, float cy, float r,
                                const gUIkits::graphics::Paint& fill,
                                const gUIkits::graphics::Paint& stroke, float stroke_width,
                                const gUIkits::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_circle(cx, cy, r, fill, stroke, stroke_width,
                                       transform, alpha);
  }

  gUIkits::graphics::PaintHandle push_ellipse(float cx, float cy, float rx, float ry,
                                 const gUIkits::graphics::Paint& fill,
                                 const gUIkits::graphics::Paint& stroke, float stroke_width,
                                 const gUIkits::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_ellipse(cx, cy, rx, ry, fill, stroke,
                                        stroke_width, transform, alpha);
  }

  gUIkits::graphics::PaintHandle push_path(const std::string& d, const gUIkits::graphics::Paint& fill,
                              const gUIkits::graphics::Paint& stroke, float stroke_width,
                              const gUIkits::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_path(d, fill, stroke, stroke_width, transform,
                                     alpha);
  }

  gUIkits::graphics::PaintHandle push_text(const std::string& text,
                              const std::string& font, float size, bool bold,
                              const gUIkits::graphics::Color& color,
                              const gUIkits::graphics::Transform& transform, float alpha) {
    std::string glyphs;
    return flex_renderer_->push_text(font_text(text,font,glyphs), font.empty() ? "Arial" : font, size,
                                     bold, color, transform, alpha);
  }

  gUIkits::graphics::PaintHandle push_image(const std::string& src, float w, float h,
                               const gUIkits::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_image(src, w, h, transform, alpha);
  }

  gUIkits::graphics::PaintHandle push_svg(const std::string& src, float w, float h,
                             const gUIkits::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_svg(src, w, h, transform, alpha);
  }

  gUIkits::graphics::PaintHandle push_svg_data(const std::string& data, float w, float h,
                                  const gUIkits::graphics::Transform& transform,
                                  float alpha) {
    return flex_renderer_->push_svg_data(data, w, h, transform, alpha);
  }

  void update_transform(gUIkits::graphics::PaintHandle paint,
                        const gUIkits::graphics::Transform& transform) {
    flex_renderer_->update_transform(paint, transform);
  }

private:
  gUIkits::graphics::Renderer* flex_renderer_;
  std::uint64_t font_revision_ = 0;
  struct EmojiMapping {
    std::string family;
    std::unordered_map<std::string, std::string> aliases;
    GUIKITS_API const std::string& map(const std::string& text, std::string& storage) const;
  };
  std::shared_ptr<const EmojiMapping> emoji_;
  const std::string& font_text(const std::string& text, const std::string& font, std::string& storage) const {
    if (!emoji_ || font != emoji_->family) return text;
    return emoji_->map(text, storage);
  }
};

} // namespace gUIkits

#endif // GUIKITS_RENDERER_H
