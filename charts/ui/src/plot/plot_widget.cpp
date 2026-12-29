#include <charts/ui/plot_widget.h>

#include <charts/ui/plot_scene.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/render_command.h>
#include <gUIkits/core/widget.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace charts::ui {
namespace {

class CommandListRenderer final : public gUIkits::graphics::Renderer {
 public:
  CommandListRenderer(gUIkits::RenderCommandList& commands, float width,
                      float height, const gUIkits::graphics::Transform& base_transform)
      : commands_(commands),
        viewport_{0.0f, 0.0f, width, height},
        base_transform_(base_transform) {}

  void begin_frame(float, float, float) override {}
  void end_frame() override {}
  void set_retained_mode(bool enabled) override { retained_mode_ = enabled; }
  void save() override { commands_.save(); }
  void restore() override { commands_.restore(); }
  void reset() override { commands_.set_transform(base_transform_); }
  void set_transform(const gUIkits::graphics::Transform& transform) override {
    commands_.set_transform(transform);
  }
  void translate(float x, float y) override { commands_.translate(x, y); }
  void rotate(float degrees) override { commands_.rotate(degrees); }
  void scale(float sx, float sy) override {
    constexpr float min_scale = 1e-4f;
    if (std::abs(sx) < min_scale) sx = sx < 0.0f ? -min_scale : min_scale;
    if (std::abs(sy) < min_scale) sy = sy < 0.0f ? -min_scale : min_scale;
    commands_.scale(sx, sy);
  }
  void clip_rect(float x, float y, float width, float height) override {
    commands_.clip_rect(x, y, width, height);
  }
  void reset_clip() override { commands_.reset_clip(); }
  void set_global_alpha(float alpha) override {
    commands_.set_global_alpha(alpha);
  }
  void set_shadow(const gUIkits::graphics::Shadow& shadow) override {
    commands_.set_shadow(shadow);
  }
  void clear_shadow() override { commands_.clear_shadow(); }
  void set_blur(const gUIkits::graphics::BlurFilter& blur) override {
    commands_.set_blur(blur);
  }
  void clear_blur() override { commands_.clear_blur(); }
  void fill_path(const std::string& path, const gUIkits::graphics::Paint& paint) override {
    commands_.fill_path(path, paint);
  }
  void stroke_path(const std::string& path, const gUIkits::graphics::Paint& paint,
                   float width) override {
    commands_.stroke_path(path, paint, width);
  }
  void draw_line(float x1, float y1, float x2, float y2,
                 const gUIkits::graphics::Paint& paint, float width) override {
    commands_.draw_line(x1, y1, x2, y2, paint, width);
  }
  void draw_rect(float x, float y, float width, float height, float radius,
                 const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint& stroke,
                 float stroke_width) override {
    commands_.draw_rect(x, y, width, height, radius, fill, stroke,
                        stroke_width);
  }
  void draw_circle(float x, float y, float radius, const gUIkits::graphics::Paint& fill,
                   const gUIkits::graphics::Paint& stroke, float stroke_width) override {
    commands_.draw_circle(x, y, radius, fill, stroke, stroke_width);
  }
  void draw_ellipse(float x, float y, float radius_x, float radius_y,
                    const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint& stroke,
                    float stroke_width) override {
    commands_.draw_ellipse(x, y, radius_x, radius_y, fill, stroke,
                           stroke_width);
  }
  void draw_text(const std::string& value, float x, float y,
                 const std::string& font, float size, bool bold,
                 const gUIkits::graphics::Color& color) override {
    commands_.draw_text(value, x, y, font, size, bold, color);
  }
  void draw_image(const std::string& source, float x, float y, float width,
                  float height) override {
    commands_.draw_image(source, x, y, width, height);
  }
  void draw_svg(const std::string& source, float x, float y, float width,
                float height) override {
    commands_.draw_svg(source, x, y, width, height);
  }
  void draw_svg_data(const std::string& data, float x, float y, float width,
                     float height) override {
    commands_.draw_svg_data(data, x, y, width, height);
  }
  void clear(const gUIkits::graphics::Color&) override {}
  gUIkits::graphics::Bounds viewport() const override { return viewport_; }
  gUIkits::graphics::RendererCapabilities capabilities() const override { return {}; }
  bool supports_retained_mode() const override { return false; }
  void remove_cached(gUIkits::graphics::PaintHandle) override {}
  gUIkits::graphics::PaintHandle push_rect(float, float, float, float, float,
                              const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                              const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_circle(float, float, float, const gUIkits::graphics::Paint&,
                                const gUIkits::graphics::Paint&, float,
                                const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_ellipse(float, float, float, float,
                                 const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                                 const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_polygon(int, float, const gUIkits::graphics::Paint&,
                                 const gUIkits::graphics::Paint&, float,
                                 const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_star(int, float, float, const gUIkits::graphics::Paint&,
                              const gUIkits::graphics::Paint&, float,
                              const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_path(const std::string&, const gUIkits::graphics::Paint&,
                              const gUIkits::graphics::Paint&, float,
                              const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  void update_transform(gUIkits::graphics::PaintHandle,
                        const gUIkits::graphics::Transform&) override {}

 private:
  gUIkits::RenderCommandList& commands_;
  gUIkits::graphics::Bounds viewport_;
  gUIkits::graphics::Transform base_transform_;
};

class PlotWidget final : public gUIkits::Widget {
 public:
  PlotWidget(std::shared_ptr<PlotScene> instance,
                     gUIkits::tree::Group* plot, float width, float height,
                     bool perform_layout)
      : instance_(std::move(instance)), width_(width), height_(height) {
    if (!instance_ || !plot) {
      throw std::invalid_argument("Plot requires an PlotScene and Group");
    }
    if (!std::isfinite(width_) || !std::isfinite(height_) || width_ <= 0.0f ||
        height_ <= 0.0f) {
      throw std::invalid_argument("Plot dimensions must be finite and positive");
    }
    plot->set_layout_size(instance_->scene()->width(), instance_->scene()->height());
    instance_->scene()->root()->add_child(plot);
    if (perform_layout) {
      instance_->scene()->root()->perform_layout();
    }
  }

  void emit_render_commands(const gUIkits::Element& element,
                            gUIkits::RenderCommandList& commands) override {
    if (element.width() <= 0.0f || element.height() <= 0.0f) return;
    const float canvas_width = instance_->scene()->width();
    const float canvas_height = instance_->scene()->height();
    if (!std::isfinite(canvas_width) || !std::isfinite(canvas_height) ||
        canvas_width <= 0.0f || canvas_height <= 0.0f) {
      return;
    }
    const auto scale = (std::min)(element.width() / canvas_width, element.height() / canvas_height);
    const float tx = (element.width() - canvas_width * scale) / 2.0f;
    const float ty = (element.height() - canvas_height * scale) / 2.0f;
    const auto base_transform =
        gUIkits::graphics::make_translation(tx, ty) * gUIkits::graphics::make_scale(scale, scale);
    commands.save();
    commands.clip_rect(0.0f, 0.0f, element.width(), element.height());
    commands.translate(tx, ty);
    commands.scale(scale, scale);
    CommandListRenderer renderer(commands, canvas_width, canvas_height, base_transform);
    instance_->render(renderer);
    commands.restore();
  }

  bool needs_frame_update(const gUIkits::Element&) const override {
    return instance_ && instance_->has_active_transitions();
  }

  void update(float delta_ms, gUIkits::Element& element) override {
    if (!instance_ || !std::isfinite(delta_ms) || delta_ms <= 0.0f) return;
    if (!instance_->has_active_transitions()) return;
    if (gUIkits::motion::prefers_reduced_motion(element)) {
      instance_->advance(1e6f);
    } else {
      instance_->advance(delta_ms / 1000.0f);
    }
    element.mark_paint_dirty();
  }

  bool measure_intrinsic_size(const gUIkits::Element&, float, float,
                              float& out_width,
                              float& out_height) const override {
    out_width = width_;
    out_height = height_;
    return true;
  }

  const char* type_name() const override { return "PlotWidget"; }

 private:
  std::shared_ptr<PlotScene> instance_;
  float width_;
  float height_;
};

}  // namespace

std::unique_ptr<gUIkits::Widget> create_plot_widget(
    std::shared_ptr<PlotScene> instance, gUIkits::tree::Group* plot, float width,
    float height, bool perform_layout) {
  return std::make_unique<PlotWidget>(std::move(instance), plot, width,
                                              height, perform_layout);
}

}  // namespace charts::ui
