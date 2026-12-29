/*
 * gUIkits - ImageWidget
 *
 * Display images - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_IMAGE_WIDGET_H
#define GUIKITS_IMAGE_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/group.h>
#include <gUIkits/shapes.h>
#include <string>
#include <functional>

namespace gUIkits {

/**
 * ImageWidget - Image display widget
 *
 * Emits image commands for the backend adapter to load and render.
 *
 * CSS variables:
 *   --object-fit: "contain" | "cover" | "fill" | "none"
 *   --object-position: CSS object-position keywords and edge offsets
 */
class GUIKITS_API ImageWidget : public Widget {
public:
  explicit ImageWidget(const std::string& src = "");

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  void update(float delta_ms, Element& elem) override;
  const char* type_name() const override { return "ImageWidget"; }
  bool supports_raster_tint() const override { return has_raster_source(); }

  // Image source
  const std::string& src() const { return src_; }
  void set_src(const std::string& src);
  // The current tint profile admits the same raster source branch used by drawing.
  bool has_raster_source() const noexcept;

  // Image dimensions (original)
  float natural_width() const { return natural_width_; }
  float natural_height() const { return natural_height_; }
  void set_natural_size(float width, float height) {
    natural_width_ = width;
    natural_height_ = height;
  }

  // Load state
  bool is_loaded() const { return loaded_; }
  bool has_error() const { return error_; }

  // Callbacks
  using LoadCallback = std::function<void(bool success)>;
  void set_load_callback(LoadCallback cb) { on_load_ = std::move(cb); }

private:
  std::string src_;
  float natural_width_ = 0;
  float natural_height_ = 0;
  bool loaded_ = false;
  bool error_ = false;
  LoadCallback on_load_;
};

} // namespace gUIkits

#endif // GUIKITS_IMAGE_WIDGET_H
