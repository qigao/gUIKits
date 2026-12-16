/*
 * gUIkits - Renderer
 *
 * Adapts backend-neutral commands to the runtime renderer.
 */

#ifndef GUIKITS_RENDERER_H
#define GUIKITS_RENDERER_H

#include "graphics/renderer.h"
#include <string>

namespace gUIkits {

class RenderCommandList;
class RenderCommandCache;

// Re-export flex types for convenience
using stun::graphics::Paint;
using stun::graphics::Transform;
using stun::graphics::Bounds;

/**
 * Renderer - backend adapter
 *
 * The backend is determined by the stun::graphics::Renderer implementation passed to Box.
 * Callers emit RenderCommandList instances; replay is the only drawing path.
 */
class Renderer {
public:
  explicit Renderer(stun::graphics::Renderer* renderer)
    : flex_renderer_(renderer) {}

  stun::graphics::Bounds viewport() const { return flex_renderer_->viewport(); }
  stun::graphics::RendererCapabilities capabilities() const { return flex_renderer_->capabilities(); }
  bool requires_surface_recreation() const { return flex_renderer_->requires_surface_recreation(); }

  bool supports_rotation() const { return capabilities().rotation; }
  bool supports_scaling() const { return capabilities().scaling; }
  bool supports_raster_images() const { return capabilities().raster_images; }
  bool supports_svg_images() const { return capabilities().svg_images; }
  bool supports_shadow() const { return capabilities().shadow; }

  bool measure_text(const std::string& text, const std::string& font,
                    float size, bool bold, stun::graphics::TextMetrics& out_metrics) {
    return flex_renderer_->measure_text(
        text, font.empty() ? "Arial" : font, size, bold, out_metrics);
  }

  bool register_font(const std::string& family, const std::string& path) {
    return flex_renderer_->register_font(family, path);
  }
  void unregister_font(const std::string& family) {
    flex_renderer_->unregister_font(family);
  }

private:
  friend class RenderCommandList;
  friend class RenderCommandCache;

  void begin_frame(float width, float height, float pixel_ratio) {
    flex_renderer_->begin_frame(width, height, pixel_ratio);
  }

  void end_frame() { flex_renderer_->end_frame(); }
  void clear(const stun::graphics::Color& color) { flex_renderer_->clear(color); }
  void set_retained_mode(bool enabled) { flex_renderer_->set_retained_mode(enabled); }
  bool supports_retained_mode() const { return flex_renderer_->supports_retained_mode(); }
  void set_retained_insertion_anchor(stun::graphics::PaintHandle before) {
    flex_renderer_->set_retained_insertion_anchor(before);
  }

  void save() { flex_renderer_->save(); }
  void restore() { flex_renderer_->restore(); }
  void set_transform(const stun::graphics::Transform& transform) {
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
  std::optional<stun::graphics::LocalLayerSelection> select_local_gaussian_layer(
      float width, float height, float pixel_ratio, float opacity, bool gaussian5,
      float radius, const stun::graphics::LocalLayerSource& source) const {
    return flex_renderer_->select_local_gaussian_layer(width,height,pixel_ratio,opacity,
                                                        gaussian5,radius,source);
  }
  void begin_local_gaussian_layer(float opacity, bool gaussian5, float radius,
                                 const stun::graphics::LocalLayerSelection& selection) {
    flex_renderer_->begin_local_gaussian_layer(opacity,gaussian5,radius,selection);
  }
  void end_layer() { flex_renderer_->end_layer(); }
  void set_shadow(const stun::graphics::Shadow& shadow) { flex_renderer_->set_shadow(shadow); }
  void clear_shadow() { flex_renderer_->clear_shadow(); }
  void set_blur(const stun::graphics::BlurFilter& blur) { flex_renderer_->set_blur(blur); }
  void clear_blur() { flex_renderer_->clear_blur(); }

  void fill_path(const std::string& d, const stun::graphics::Paint& paint) {
    flex_renderer_->fill_path(d, paint);
  }

  void stroke_path(const std::string& d, const stun::graphics::Paint& paint, float width) {
    flex_renderer_->stroke_path(d, paint, width);
  }
  
  void draw_rect(float x, float y, float w, float h, float r,
                 const stun::graphics::Paint& fill, const stun::graphics::Paint& stroke, float stroke_width) {
    flex_renderer_->draw_rect(x, y, w, h, r, fill, stroke, stroke_width);
  }

  void draw_line(float x1, float y1, float x2, float y2,
                 const stun::graphics::Paint& paint, float width) {
    flex_renderer_->draw_line(x1, y1, x2, y2, paint, width);
  }

  void draw_circle(float cx, float cy, float radius,
                   const stun::graphics::Paint& fill, const stun::graphics::Paint& stroke,
                   float stroke_width) {
    flex_renderer_->draw_circle(cx, cy, radius, fill, stroke, stroke_width);
  }

  void draw_ellipse(float cx, float cy, float rx, float ry,
                    const stun::graphics::Paint& fill, const stun::graphics::Paint& stroke,
                    float stroke_width) {
    flex_renderer_->draw_ellipse(cx, cy, rx, ry, fill, stroke, stroke_width);
  }
  
  std::optional<stun::graphics::LocalPaintProof> prepare_local_text(
      const std::string& text, float x, float y, const std::string& font,
      float size, bool bold, const stun::graphics::Transform& transform,const stun::graphics::Color& color,
      float alpha,const stun::graphics::Shadow& shadow,const stun::graphics::BlurFilter& blur) const {
    return flex_renderer_->prepare_local_text(text,x,y,font.empty() ? "Arial" : font,
                                               size,bold,transform,color,alpha,shadow,blur);
  }
  std::size_t local_path_quad_budget() const {
    return flex_renderer_->local_path_quad_budget();
  }
  std::optional<stun::graphics::LocalPaintProof> prepare_local_path(
      const std::string& data,const stun::graphics::Paint& paint,float width,
      const stun::graphics::Transform& transform,float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_path(data,paint,width,transform,alpha,remaining_quads);
  }
  std::optional<stun::graphics::LocalPaintProof> prepare_local_rect(
      float x,float y,float w,float h,float radius,const stun::graphics::Paint& fill,
      const stun::graphics::Paint& stroke,float stroke_width,const stun::graphics::Transform& transform,
      float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_rect(x,y,w,h,radius,fill,stroke,stroke_width,
                                               transform,alpha,remaining_quads);
  }
  std::optional<stun::graphics::LocalPaintProof> prepare_local_round_shape(
      float cx,float cy,float rx,std::optional<float> ry,const stun::graphics::Paint& fill,
      const stun::graphics::Paint& stroke,float width,const stun::graphics::Transform& transform,
      float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_round_shape(cx,cy,rx,ry,fill,stroke,width,
                                                      transform,alpha,remaining_quads);
  }
  std::optional<stun::graphics::LocalPaintProof> prepare_local_line(
      float x1,float y1,float x2,float y2,const stun::graphics::Paint& paint,float width,
      const stun::graphics::Transform& transform,float alpha,std::size_t& remaining_quads) const {
    return flex_renderer_->prepare_local_line(x1,y1,x2,y2,paint,width,
                                               transform,alpha,remaining_quads);
  }
  std::optional<stun::graphics::LocalPaintProof> prepare_local_image(
      const std::string& src,float x,float y,float w,float h,
      const std::optional<stun::graphics::Color>& tint,const stun::graphics::Transform& transform,float alpha,
      const stun::graphics::Shadow& shadow,const stun::graphics::BlurFilter& blur) const {
    return flex_renderer_->prepare_local_image(src,x,y,w,h,tint,transform,alpha,shadow,blur);
  }
  void replay_local_paint(const stun::graphics::LocalPaintProof& proof) {
    proof.replay(*flex_renderer_);
  }

  void draw_text(const std::string& text, float x, float y,
                 const std::string& font, float size, bool bold, const stun::graphics::Color& col) {
    flex_renderer_->draw_text(text, x, y, font.empty() ? "Arial" : font, size, bold, col);
  }

  void draw_image(const std::string& src, float x, float y, float w, float h) {
    flex_renderer_->draw_image(src, x, y, w, h);
  }

  void draw_image_tinted(const std::string& src, float x, float y, float w,
                         float h, const stun::graphics::Color& multiplier) {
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

  void reset_clip() { flex_renderer_->reset_clip(); }

  void remove_cached(stun::graphics::PaintHandle paint) {
    flex_renderer_->remove_cached(paint);
  }

  stun::graphics::PaintHandle push_rect(float x, float y, float w, float h, float r,
                              const stun::graphics::Paint& fill,
                              const stun::graphics::Paint& stroke, float stroke_width,
                              const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_rect(x, y, w, h, r, fill, stroke,
                                     stroke_width, transform, alpha);
  }

  stun::graphics::PaintHandle push_circle(float cx, float cy, float r,
                                const stun::graphics::Paint& fill,
                                const stun::graphics::Paint& stroke, float stroke_width,
                                const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_circle(cx, cy, r, fill, stroke, stroke_width,
                                       transform, alpha);
  }

  stun::graphics::PaintHandle push_ellipse(float cx, float cy, float rx, float ry,
                                 const stun::graphics::Paint& fill,
                                 const stun::graphics::Paint& stroke, float stroke_width,
                                 const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_ellipse(cx, cy, rx, ry, fill, stroke,
                                        stroke_width, transform, alpha);
  }

  stun::graphics::PaintHandle push_path(const std::string& d, const stun::graphics::Paint& fill,
                              const stun::graphics::Paint& stroke, float stroke_width,
                              const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_path(d, fill, stroke, stroke_width, transform,
                                     alpha);
  }

  stun::graphics::PaintHandle push_text(const std::string& text,
                              const std::string& font, float size, bool bold,
                              const stun::graphics::Color& color,
                              const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_text(text, font.empty() ? "Arial" : font, size,
                                     bold, color, transform, alpha);
  }

  stun::graphics::PaintHandle push_image(const std::string& src, float w, float h,
                               const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_image(src, w, h, transform, alpha);
  }

  stun::graphics::PaintHandle push_svg(const std::string& src, float w, float h,
                             const stun::graphics::Transform& transform, float alpha) {
    return flex_renderer_->push_svg(src, w, h, transform, alpha);
  }

  stun::graphics::PaintHandle push_svg_data(const std::string& data, float w, float h,
                                  const stun::graphics::Transform& transform,
                                  float alpha) {
    return flex_renderer_->push_svg_data(data, w, h, transform, alpha);
  }

  void update_transform(stun::graphics::PaintHandle paint,
                        const stun::graphics::Transform& transform) {
    flex_renderer_->update_transform(paint, transform);
  }

private:
  stun::graphics::Renderer* flex_renderer_;
};

} // namespace gUIkits

#endif // GUIKITS_RENDERER_H
