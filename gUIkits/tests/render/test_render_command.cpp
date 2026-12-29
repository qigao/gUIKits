#include "../../src/core/element_style_access.h"
#include <gUIkits/components/registry.h>
#include <gUIkits/detail/motion_access.h>
#include <tinytest.hpp>
#undef group

#include <gUIkits/render_command.h>
#include <gUIkits/render_manager.h>
#include <gUIkits/renderer.h>
#include <gUIkits/text_util.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/box.h>
#include <gUIkits/ui_xml.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/components/image_widget.h>
#include <gUIkits/components/table_widget.h>
#include <stdexcept>
#include <limits>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace gUIkits;

namespace {

bool approx_eq(float a, float b, float eps = 0.001f) {
  return std::fabs(a - b) <= eps;
}

struct RectCall {
  float x;
  float y;
  float width;
  float height;
  gUIkits::graphics::Color fill_color;
};

struct LineCall {
  float x1;
  float y1;
  float x2;
  float y2;
  gUIkits::graphics::Color color;
  float width;
};

struct CircleCall {
  float cx;
  float cy;
  float radius;
  gUIkits::graphics::Color fill_color;
  gUIkits::graphics::Color stroke_color;
  float stroke_width;
};

struct EllipseCall {
  float cx;
  float cy;
  float radius_x;
  float radius_y;
  gUIkits::graphics::Color fill_color;
  gUIkits::graphics::Color stroke_color;
  float stroke_width;
};

struct TextCall {
  std::string text;
  float x;
  float y;
  gUIkits::graphics::Color color;
};

struct ClipCall {
  float x;
  float y;
  float width;
  float height;
};

struct PathCall {
  std::string d;
  gUIkits::graphics::Color color;
  float width;
};

struct ImageCall {
  std::string src;
  float x;
  float y;
  float width;
  float height;
};

class RecordingRenderer final : public gUIkits::graphics::Renderer {
public:
  void begin_frame(float width, float height, float pixel_ratio) override {
    ++begin_frame_calls;
    viewport_ = {0.0f, 0.0f, width, height};
    frame_pixel_ratio = pixel_ratio;
    tx_ = 0.0f;
    ty_ = 0.0f;
    stack_.clear();
  }

  void end_frame() override { ++end_frame_calls; }
  void validate_layer_plan(float, float, float, std::size_t depth,
                           std::size_t count, std::size_t filters,
                           std::size_t variable_filters, float max_logical_blur) const override {
    if (!layer_capable || (filters && !gaussian_capable) ||
        (variable_filters && !variable_gaussian_capable))
      throw std::logic_error("no layer support");
    if (variable_filters && (max_logical_blur <= 0.0f || max_logical_blur > 8.0f))
      throw std::invalid_argument("blur radius");
    if (depth > 2 || count > 3 ||
        count + 2 * filters + 36 * variable_filters > (variable_gaussian_capable ? 40U : 5U))
      throw std::length_error("layer budget");
  }
  std::optional<gUIkits::graphics::LocalLayerSelection> select_local_gaussian_layer(
      float, float, float, float, bool, float, const gUIkits::graphics::LocalLayerSource& source) const override {
    local_sources.push_back(source);
    if (deny_local) throw std::length_error("local budget");
    if (!choose_local) return std::nullopt;
    return gUIkits::graphics::LocalLayerSelection{1,2,30,40,100,80};
  }
  void begin_local_gaussian_layer(float opacity, bool, float radius,
                                 const gUIkits::graphics::LocalLayerSelection& selection) override {
    local_begins.push_back(selection);
    variable_blurs.push_back(radius);
    layer_events.push_back(opacity);
  }
  void begin_layer(float opacity) override { layer_events.push_back(opacity); }
  void begin_gaussian_layer(float opacity) override {
    layer_events.push_back(opacity);
    ++gaussian_begins;
  }
  void begin_gaussian_layer(float opacity, float radius) override {
    layer_events.push_back(opacity);
    variable_blurs.push_back(radius);
  }
  void end_layer() override { layer_events.push_back(-1.0f); }
  void set_retained_mode(bool enabled) override { retained_mode_ = enabled; }
  void set_retained_insertion_anchor(gUIkits::graphics::PaintHandle before) override {
    insertion_anchors.push_back(before);
  }

  void save() override { stack_.push_back({tx_, ty_}); }
  void restore() override {
    tx_ = stack_.back().first;
    ty_ = stack_.back().second;
    stack_.pop_back();
  }
  void reset() override {
    tx_ = 0.0f;
    ty_ = 0.0f;
  }
  void set_transform(const gUIkits::graphics::Transform& transform) override {
    transforms.push_back(transform);
  }
  void translate(float x, float y) override {
    translations.push_back({x, y});
    tx_ += x;
    ty_ += y;
  }
  void rotate(float degrees) override { rotations.push_back(degrees); }
  void scale(float x, float y) override { scales.push_back({x, y}); }

  void clip_rect(float x, float y, float width, float height) override {
    clips.push_back({x + tx_, y + ty_, width, height});
  }
  void reset_clip() override { ++reset_clip_calls; }

  void set_global_alpha(float alpha) override { alphas.push_back(alpha); }
  void set_shadow(const gUIkits::graphics::Shadow& shadow) override {
    shadows.push_back(shadow);
  }
  void clear_shadow() override { ++clear_shadow_calls; }
  void set_blur(const gUIkits::graphics::BlurFilter& blur) override {
    blurs.push_back(blur);
  }
  void clear_blur() override { ++clear_blur_calls; }

  void fill_path(const std::string& d, const gUIkits::graphics::Paint& paint) override {
    fill_paths.push_back({d, paint.color, 0.0f});
  }
  void stroke_path(const std::string& d, const gUIkits::graphics::Paint& paint,
                   float width) override {
    stroke_paths.push_back({d, paint.color, width});
  }
  void draw_line(float x1, float y1, float x2, float y2,
                 const gUIkits::graphics::Paint& paint, float width) override {
    lines.push_back({x1 + tx_, y1 + ty_, x2 + tx_, y2 + ty_, paint.color,
                     width});
  }

  void draw_rect(float x, float y, float width, float height, float,
                 const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint&, float) override {
    rects.push_back({x + tx_, y + ty_, width, height, fill.color});
  }
  void draw_circle(float cx, float cy, float radius, const gUIkits::graphics::Paint& fill,
                   const gUIkits::graphics::Paint& stroke, float stroke_width) override {
    circles.push_back({cx + tx_, cy + ty_, radius, fill.color, stroke.color,
                       stroke_width});
  }
  void draw_ellipse(float cx, float cy, float radius_x, float radius_y,
                    const gUIkits::graphics::Paint& fill, const gUIkits::graphics::Paint& stroke,
                    float stroke_width) override {
    ellipses.push_back({cx + tx_, cy + ty_, radius_x, radius_y, fill.color,
                        stroke.color, stroke_width});
  }
  void draw_text(const std::string& text, float x, float y, const std::string&,
                 float, bool, const gUIkits::graphics::Color& color) override {
    texts.push_back({text, x + tx_, y + ty_, color});
  }
  bool register_font(const std::string&, const std::string& file) override {
    return file == "emoji.ttf";
  }
  bool measure_text(const std::string& text, const std::string&, float, bool,
                    gUIkits::graphics::TextMetrics& out) override {
    if (!measure_glyphs) return false;
    measured_text = text;
    out = {static_cast<float>(utf8_scalar_count(text)),1};
    return true;
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_text(
      const std::string& text,float x,float y,const std::string&,float,bool,
      const gUIkits::graphics::Transform& transform,const gUIkits::graphics::Color& color,float,
      const gUIkits::graphics::Shadow& shadow,const gUIkits::graphics::BlurFilter& blur) const override {
    if (!prove_text || ((!shadow.is_none() || !blur.is_none()) && !prove_effects))
      return std::nullopt;
    effect_shadows.push_back(shadow);
    effect_blurs.push_back(blur);
    ++text_proofs;
    const auto origin=transform*gUIkits::graphics::Vec2{x,y};
    const auto edges=proof_rect(transform,x,y,12,8);
    proof_transforms.push_back(transform);
    const float left=origin.x, top=origin.y;
    return gUIkits::graphics::LocalPaintProof{edges,
      [text,left,top,this,color](gUIkits::graphics::Renderer& target) {
        if (&target!=this) throw std::logic_error("wrong text proof owner");
        auto& renderer = static_cast<RecordingRenderer&>(target);
        ++renderer.prepared_text_draws;
        renderer.texts.push_back({text,left,top,color});
      }};
  }
  std::size_t local_path_quad_budget() const override {
    return prove_path ? 12U : 0U;
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_path(
      const std::string& data,const gUIkits::graphics::Paint& paint,float width,
      const gUIkits::graphics::Transform& transform,float alpha,std::size_t& budget) const override {
    if (!prove_path) return std::nullopt;
    // Only the explicit square fixture below is supported by this recorder.
    if (data!="M0 0 L4 0 L4 4 L0 4 Z") return std::nullopt;
    if (budget<3U) throw std::length_error("fixture path budget");
    budget-=3U;
    proof_transforms.push_back(transform);
    path_proof_alphas.push_back(alpha);
    const auto edges=proof_rect(transform,0,0,4,4);
    return gUIkits::graphics::LocalPaintProof{edges,[this,data,paint,width](gUIkits::graphics::Renderer& target) {
      if (&target!=this) throw std::logic_error("wrong path proof owner");
      auto& renderer=static_cast<RecordingRenderer&>(target);
      ++renderer.prepared_path_draws;
      if (width>0) renderer.stroke_path(data,paint,width);
      else renderer.fill_path(data,paint);
    }};
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_rect(
      float x,float y,float w,float h,float radius,const gUIkits::graphics::Paint& fill,
      const gUIkits::graphics::Paint& stroke,float stroke_width,const gUIkits::graphics::Transform& transform,
      float,std::size_t&) const override {
    if ((!prove_affine_primitives && !gUIkits::graphics::is_translation_only(transform)) ||
        fill.type!=gUIkits::graphics::Paint::Type::Solid || stroke.type!=gUIkits::graphics::Paint::Type::None ||
        !std::isfinite(radius) || radius<0 || radius>(std::min)(w,h) ||
        !std::isfinite(w) || !std::isfinite(h) || w<=0 || h<=0)
      return std::nullopt;
    return gUIkits::graphics::LocalPaintProof{proof_rect(transform,x,y,w,h),
      [this,x,y,w,h,radius,fill,stroke,stroke_width](gUIkits::graphics::Renderer& target) {
        if (&target!=this) throw std::logic_error("wrong rectangle proof owner");
        auto& renderer=static_cast<RecordingRenderer&>(target);
        ++renderer.prepared_rect_draws;
        renderer.draw_rect(x,y,w,h,radius,fill,stroke,stroke_width);
      }};
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_round_shape(
      float cx,float cy,float rx,std::optional<float> ry,const gUIkits::graphics::Paint& fill,
      const gUIkits::graphics::Paint& stroke,float width,const gUIkits::graphics::Transform& transform,
      float,std::size_t&) const override {
    if (!prove_affine_primitives) return std::nullopt;
    const float radius_y=ry.value_or(rx);
    return gUIkits::graphics::LocalPaintProof{proof_rect(transform,cx-rx,cy-radius_y,rx*2,radius_y*2),
      [this,cx,cy,rx,ry,fill,stroke,width](gUIkits::graphics::Renderer& target) {
        if (&target!=this) throw std::logic_error("wrong round proof owner");
        auto& renderer=static_cast<RecordingRenderer&>(target);
        ++renderer.prepared_round_draws;
        if (ry) renderer.draw_ellipse(cx,cy,rx,*ry,fill,stroke,width);
        else renderer.draw_circle(cx,cy,rx,fill,stroke,width);
      }};
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_line(
      float x1,float y1,float x2,float y2,const gUIkits::graphics::Paint& paint,float width,
      const gUIkits::graphics::Transform& transform,float,std::size_t& budget) const override {
    if (!prove_affine_primitives || y1!=y2 || x2<=x1) return std::nullopt;
    if (budget<3U) throw std::length_error("fixture line budget");
    budget-=3U;
    const float r=width*.5f;
    return gUIkits::graphics::LocalPaintProof{proof_rect(transform,x1-r,y1-r,x2-x1+width,width),
      [this,x1,y1,x2,y2,paint,width](gUIkits::graphics::Renderer& target) {
        if (&target!=this) throw std::logic_error("wrong line proof owner");
        auto& renderer=static_cast<RecordingRenderer&>(target);
        ++renderer.prepared_line_draws;
        renderer.draw_line(x1,y1,x2,y2,paint,width);
      }};
  }
  std::optional<gUIkits::graphics::LocalPaintProof> prepare_local_image(
      const std::string& src,float x,float y,float w,float h,
      const std::optional<gUIkits::graphics::Color>& tint,const gUIkits::graphics::Transform& transform,float,
      const gUIkits::graphics::Shadow& shadow,const gUIkits::graphics::BlurFilter& blur) const override {
    if ((!shadow.is_none() || !blur.is_none()) && !prove_effects) return std::nullopt;
    if ((!prove_affine_primitives && !gUIkits::graphics::is_translation_only(transform)) ||
        (tint && (!prove_tint || !gUIkits::graphics::valid_image_tint(*tint))) ||
        src.empty() || !std::isfinite(w) || !std::isfinite(h) || w<=0 || h<=0)
      return std::nullopt;
    return gUIkits::graphics::LocalPaintProof{proof_rect(transform,x,y,w,h),
      [this,src,x,y,w,h,tint](gUIkits::graphics::Renderer& target) {
        if (&target!=this) throw std::logic_error("wrong image proof owner");
        auto& renderer=static_cast<RecordingRenderer&>(target);
        ++renderer.prepared_image_draws;
        if (tint) renderer.draw_image_tinted(src,x,y,w,h,*tint);
        else renderer.draw_image(src,x,y,w,h);
      }};
  }
  void draw_image(const std::string& src, float x, float y, float width,
                  float height) override {
    images.push_back({src, x + tx_, y + ty_, width, height});
  }
  void draw_image_tinted(const std::string& src, float x, float y,
                         float width, float height,
                         const gUIkits::graphics::Color& multiplier) override {
    images.push_back({src, x + tx_, y + ty_, width, height});
    image_tints.push_back(multiplier);
  }
  void draw_svg(const std::string& src, float x, float y, float width,
                float height) override {
    svgs.push_back({src, x + tx_, y + ty_, width, height});
  }
  void draw_svg_data(const std::string& data, float x, float y, float width,
                     float height) override {
    svg_data.push_back({data, x + tx_, y + ty_, width, height});
  }

  void clear(const gUIkits::graphics::Color& color) override {
    ++clear_calls;
    clear_color = color;
    if (after_clear) after_clear();
  }
  gUIkits::graphics::Bounds viewport() const override { return viewport_; }
  gUIkits::graphics::RendererCapabilities capabilities() const override {
    gUIkits::graphics::RendererCapabilities caps;
    caps.retained_mode = retained_capable;
    caps.shadow = effects_capable;
    caps.blur = effects_capable;
    caps.image_tint = tint_capable;
    caps.path_drawing = extended_draws_capable;
    caps.raster_images = extended_draws_capable;
    caps.svg_images = extended_draws_capable;
    caps.rotation = extended_draws_capable;
    caps.scaling = extended_draws_capable;
    caps.isolated_layers = layer_capable;
    caps.gaussian_layers = gaussian_capable;
    caps.variable_gaussian_layers = variable_gaussian_capable;
    caps.local_gaussian_layers = local_capable;
    return caps;
  }

  bool supports_retained_mode() const override { return retained_mode_; }
  void remove_cached(gUIkits::graphics::PaintHandle paint) override {
    removed_handles.push_back(paint);
  }
  gUIkits::graphics::PaintHandle push_rect(float, float, float, float, float,
                              const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                              const gUIkits::graphics::Transform&, float) override {
    return record_push();
  }
  gUIkits::graphics::PaintHandle push_circle(float, float, float, const gUIkits::graphics::Paint&,
                                const gUIkits::graphics::Paint&, float,
                                const gUIkits::graphics::Transform&, float) override {
    return record_push();
  }
  gUIkits::graphics::PaintHandle push_ellipse(float, float, float, float,
                                 const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                                 const gUIkits::graphics::Transform&, float) override {
    return record_push();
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
    return record_push();
  }
  gUIkits::graphics::PaintHandle push_text(const std::string& text, const std::string&, float,
                              bool, const gUIkits::graphics::Color&,
                              const gUIkits::graphics::Transform&, float) override {
    retained_text = text;
    return record_push();
  }
  gUIkits::graphics::PaintHandle push_image(const std::string&, float, float,
                               const gUIkits::graphics::Transform&, float) override {
    return record_push();
  }
  gUIkits::graphics::PaintHandle push_svg(const std::string&, float, float,
                             const gUIkits::graphics::Transform&, float) override {
    return record_push();
  }
  gUIkits::graphics::PaintHandle push_svg_data(const std::string&, float, float,
                                  const gUIkits::graphics::Transform&, float) override {
    return record_push();
  }
  void update_transform(gUIkits::graphics::PaintHandle paint,
                        const gUIkits::graphics::Transform& transform) override {
    updated_handles.push_back(paint);
    updated_transforms.push_back(transform);
  }

  std::string measured_text, retained_text;
  bool measure_glyphs = false;
  bool retained_capable = false;
  bool extended_draws_capable = true;
  bool effects_capable = true;
  bool tint_capable = false;
  bool layer_capable = false;
  bool gaussian_capable = false;
  bool variable_gaussian_capable = false;
  bool local_capable = false, choose_local = true, deny_local = false;
  bool prove_text = false, prove_path = false, prove_affine_primitives = false;
  bool prove_tint = false, prove_effects = false;
  mutable std::vector<gUIkits::graphics::Shadow> effect_shadows;
  mutable std::vector<gUIkits::graphics::BlurFilter> effect_blurs;
  int prepared_rect_draws = 0, prepared_image_draws = 0;
  int prepared_round_draws = 0, prepared_line_draws = 0;
  mutable int text_proofs = 0;
  int prepared_text_draws = 0, prepared_path_draws = 0;
  mutable std::vector<gUIkits::graphics::Transform> proof_transforms;
  mutable std::vector<float> path_proof_alphas;
  mutable std::vector<gUIkits::graphics::LocalLayerSource> local_sources;
  std::vector<gUIkits::graphics::LocalLayerSelection> local_begins;
  std::vector<float> variable_blurs;
  std::size_t gaussian_begins = 0;
  std::vector<float> layer_events;
  std::vector<gUIkits::graphics::Color> image_tints;
  int begin_frame_calls = 0;
  int clear_calls = 0;
  std::function<void()> after_clear;
  int end_frame_calls = 0;
  int reset_clip_calls = 0;
  int clear_shadow_calls = 0;
  int clear_blur_calls = 0;
  float frame_pixel_ratio = 0.0f;
  gUIkits::graphics::Color clear_color{};
  std::vector<std::pair<float, float>> translations;
  std::vector<float> rotations;
  std::vector<std::pair<float, float>> scales;
  std::vector<gUIkits::graphics::Transform> transforms;
  std::vector<float> alphas;
  std::vector<gUIkits::graphics::Shadow> shadows;
  std::vector<gUIkits::graphics::BlurFilter> blurs;
  std::vector<ClipCall> clips;
  std::vector<PathCall> fill_paths;
  std::vector<PathCall> stroke_paths;
  std::vector<RectCall> rects;
  std::vector<LineCall> lines;
  std::vector<CircleCall> circles;
  std::vector<EllipseCall> ellipses;
  std::vector<TextCall> texts;
  std::vector<ImageCall> images;
  std::vector<ImageCall> svgs;
  std::vector<ImageCall> svg_data;
  std::vector<gUIkits::graphics::PaintHandle> pushed_handles;
  std::vector<gUIkits::graphics::PaintHandle> removed_handles;
  std::vector<gUIkits::graphics::PaintHandle> updated_handles;
  std::vector<gUIkits::graphics::PaintHandle> insertion_anchors;
  std::vector<gUIkits::graphics::Transform> updated_transforms;

private:
  static gUIkits::graphics::LocalLayerSource proof_rect(const gUIkits::graphics::Transform& transform,
                                           float x,float y,float w,float h) {
    const auto a=transform*gUIkits::graphics::Vec2{x,y};
    gUIkits::graphics::LocalLayerSource edges{a.x,a.y,a.x,a.y};
    for (const auto p : {gUIkits::graphics::Vec2{x+w,y},gUIkits::graphics::Vec2{x,y+h},gUIkits::graphics::Vec2{x+w,y+h}}) {
      const auto q=transform*p;
      edges.left=(std::min)(edges.left,q.x);
      edges.top=(std::min)(edges.top,q.y);
      edges.right=(std::max)(edges.right,q.x);
      edges.bottom=(std::max)(edges.bottom,q.y);
    }
    return edges;
  }
  gUIkits::graphics::PaintHandle record_push() {
    auto handle = reinterpret_cast<gUIkits::graphics::PaintHandle>(next_handle_++);
    pushed_handles.push_back(handle);
    return handle;
  }

  float tx_ = 0.0f;
  float ty_ = 0.0f;
  uintptr_t next_handle_ = 1;
  gUIkits::graphics::Bounds viewport_{0.0f, 0.0f, 0.0f, 0.0f};
  std::vector<std::pair<float, float>> stack_;
};

void require_color(const gUIkits::graphics::Color& color, float r, float g, float b,
                   float a = 1.0f) {
  check(approx_eq(color.r, r));
  check(approx_eq(color.g, g));
  check(approx_eq(color.b, b));
  check(approx_eq(color.a, a));
}

} // namespace

spec("RenderCommandList replays backend-neutral commands") {
  it("maps opt-in emoji at measurement and replay only, with the same glyphs on every path") {
    RecordingRenderer backend;
    backend.measure_glyphs = backend.retained_capable = true;
    backend.layer_capable = backend.variable_gaussian_capable = backend.local_capable = backend.prove_text = true;
    Renderer renderer(&backend);
    const std::string table = "🇸🇬\t\ue001\r\n👍🏽\t\ue002\n👩🏽‍💻\t\U000f0003\n🏳‍🌈\t\ue004\n1⃣\t\ue005";
    const std::string text = "🇸🇬👍🏽👩🏽‍💻🏳️‍🌈1️⃣❤️🎉";
    const std::string glyphs = "\ue001\ue002\U000f0003\ue004\ue005❤🎉";
    const std::string family = get_emoji_font_name();
    gUIkits::graphics::TextMetrics measured{};
    check(renderer.register_emoji_font("emoji.ttf",table));
    check(!renderer.register_emoji_font("emoji.ttf",table + "\n🇸🇬\t\ue099"));
    check(!renderer.register_emoji_font("emoji.ttf","🇸🇬🎉\t\ue005"));
    check(!renderer.register_emoji_font("emoji.ttf","👩🏽‍💻\tA"));
    check(!renderer.register_emoji_font("emoji.ttf","abc"));
    check(!renderer.register_emoji_font("emoji.ttf","\xff\t\ue001"));
    check(!renderer.register_font(family,"missing.ttf"));
    check(renderer.measure_text(text,family,14,false,measured));
    check_equal(measured.width,7.f);
    check_equal(backend.measured_text,glyphs);
    check(renderer.measure_text(text,"regular",14,false,measured));
    check_equal(backend.measured_text,text);
    const std::string unsupported = "👩‍🚀👍🏽‍💻✈︎";
    check(renderer.measure_text(unsupported,family,14,false,measured));
    check_equal(backend.measured_text,unsupported);
    RenderCommandList frame(renderer.capabilities());
    frame.begin_frame({160,80,1});
    frame.draw_text(text,2,22,family,14,false,{1,1,1,1});
    frame.draw_rect(0,40,12,12,0,Paint::solid({1,1,1,1}),Paint::none(),0);
    frame.end_frame();
    frame.replay(renderer);
    check_equal(backend.texts.back().text,glyphs);
    check_equal(std::get<DrawTextCommand>(frame.commands().at(1)).text,text);
    RenderCommandCache cache;
    frame.replay_retained(renderer,cache);
    check_equal(backend.retained_text,glyphs);
    frame.replay_retained(renderer,cache);
    check_equal(backend.pushed_handles.size(),std::size_t{2});
    check(renderer.register_font(family,"emoji.ttf"));
    frame.replay_retained(renderer,cache);
    check_equal(backend.retained_text,text);
    check_equal(backend.pushed_handles.size(),std::size_t{3});
    check_equal(backend.removed_handles.size(),std::size_t{1});
    check(renderer.register_emoji_font("emoji.ttf",table));
    frame.replay_retained(renderer,cache);
    check_equal(backend.retained_text,glyphs);
    check_equal(backend.pushed_handles.size(),std::size_t{4});
    backend.retained_capable = false;
    RenderCommandList local(renderer.capabilities());
    local.begin_frame({160,80,1});
    local.begin_layer(.75f,false,2.f);
    local.draw_text(text,2,22,family,14,false,{1,1,1,1});
    local.end_layer();
    local.end_frame();
    local.replay(renderer);
    check_equal(backend.prepared_text_draws,1);
    check_equal(backend.texts.back().text,glyphs);
    check(renderer.register_font(family,"emoji.ttf"));
    frame.replay(renderer);
    check_equal(backend.texts.back().text,text);
    check(renderer.register_emoji_font("emoji.ttf",table));
    renderer.unregister_font(family);
    frame.replay(renderer);
    check_equal(backend.texts.back().text,text);
  }

  it("checks complete frame structure before mutating either replay backend") {
    RecordingRenderer backend;
    backend.retained_capable = true;
    Renderer renderer(&backend);
    RenderCommandCache cache;

    const auto reject = [&](const RenderCommandList& frame) {
      check_throws_as(frame.replay(renderer), std::logic_error);
      check_throws_as(frame.replay_retained(renderer, cache), std::logic_error);
      check_equal(backend.begin_frame_calls, 0);
      check_equal(backend.clear_calls, 0);
      check_false(backend.supports_retained_mode());
      check(cache.empty());
    };

    RenderCommandList frame(renderer.capabilities());
    frame.begin_frame({32, 32, 1});
    frame.clear({0, 0, 0, 1});

    auto extra_frame_boundary = frame;
    extra_frame_boundary.begin_frame({32, 32, 1});
    extra_frame_boundary.end_frame();
    reject(extra_frame_boundary);

    auto unbalanced = frame;
    unbalanced.save();
    unbalanced.end_frame();
    reject(unbalanced);

    auto empty_restore = frame;
    empty_restore.append({RestoreCommand{}, EndFrameCommand{}});
    reject(empty_restore);

    check_throws_as(frame.validate_snapshot(RenderValidationScope::CompleteFrame),
                    std::logic_error);

    // Recording and replay can split save and restore between fragments.
    RenderCommandList enter(renderer.capabilities());
    RenderCommandList leave(renderer.capabilities());
    enter.save();
    leave.append({RestoreCommand{}});
    enter.validate_snapshot();
    leave.validate_snapshot();
    enter.replay(renderer);
    leave.replay(renderer);

    frame.end_frame();
    frame.validate_snapshot(RenderValidationScope::CompleteFrame);
    frame.replay(renderer);
    check_equal(backend.begin_frame_calls, 1);
    check_equal(backend.clear_calls, 1);
  }

  it("bounds recorded command payload including inactive gradient storage") {
    RecordingRenderer backend;
    Renderer renderer(&backend);
    RenderCommandCache cache;
    RenderCommandList frame(renderer.capabilities());
    frame.begin_frame({32, 32, 1});

    auto paint = Paint::solid({1, 1, 1, 1});
    paint.radial.stops.resize(2);
    frame.draw_rect(1, 2, 8, 9, 0, paint, Paint::none(), 0);
    frame.draw_text("hello", 0, 0, "font", 10, false, {1, 1, 1, 1});
    frame.end_frame();

    RenderValidationLimits limits;
    limits.max_commands = frame.commands().size();
    limits.max_payload_bytes = 2 * sizeof(gUIkits::graphics::ColorStop) + 9;
    limits.max_string_bytes = 5;
    limits.max_gradient_stops = 2;
    frame.validate_snapshot(RenderValidationScope::CompleteFrame, limits);

    auto too_small = limits;
    --too_small.max_commands;
    check_throws_as(frame.validate_snapshot(RenderValidationScope::CompleteFrame, too_small),
                    std::length_error);
    too_small = limits;
    --too_small.max_payload_bytes;
    check_throws_as(frame.validate_snapshot(RenderValidationScope::CompleteFrame, too_small),
                    std::length_error);
    check_throws_as(frame.replay(renderer, too_small), std::length_error);
    check_throws_as(frame.replay_retained(renderer, cache, too_small), std::length_error);
    check_equal(backend.begin_frame_calls, 0);
    check_false(backend.supports_retained_mode());
    too_small = limits;
    --too_small.max_string_bytes;
    check_throws_as(frame.validate_snapshot(RenderValidationScope::CompleteFrame, too_small),
                    std::length_error);
    too_small = limits;
    --too_small.max_gradient_stops;
    check_throws_as(frame.validate_snapshot(RenderValidationScope::CompleteFrame, too_small),
                    std::length_error);

    RenderCommandList deep(renderer.capabilities());
    deep.save();
    deep.save();
    limits.max_state_depth = 1;
    check_throws_as(deep.validate_snapshot(RenderValidationScope::Commands, limits),
                    std::length_error);

    RenderCommandList oversized(renderer.capabilities());
    oversized.begin_frame({32, 32, 1});
    oversized.clear({0, 0, 0, 1});
    const RenderValidationLimits defaults;
    oversized.draw_text(std::string(defaults.max_string_bytes + 1, 'x'),
                        0, 0, "font", 10, false, {1, 1, 1, 1});
    oversized.end_frame();
    check_throws_as(oversized.replay(renderer), std::length_error);
    check_throws_as(oversized.replay_retained(renderer, cache), std::length_error);
    check_equal(backend.begin_frame_calls, 0);
    check_equal(backend.clear_calls, 0);
    check(cache.empty());
  }

  it("skips empty raw draws and removes their retained handles without reordering visible draws") {
    RecordingRenderer backend;
    backend.retained_capable = true;
    Renderer renderer(&backend);
    RenderCommandCache cache;
    const auto color = Paint::solid({1, 1, 1, 1});

    const auto make_frame = [&](float middle_width, const Paint& first) {
      RenderCommandList commands(renderer.capabilities());
      commands.begin_frame({32, 32, 1});
      commands.append({
          DrawRectCommand{1, 0, 4, 4, 0, first, Paint::none(), 0},
          DrawRectCommand{6, 0, middle_width, 4, 0, color, Paint::none(), 0},
          DrawRectCommand{11, 0, 4, 4, 0, color, Paint::none(), 0},
      });
      commands.end_frame();
      return commands;
    };

    make_frame(4, color).replay_retained(renderer, cache);
    check_equal(backend.pushed_handles.size(), std::size_t{3});
    const auto first = backend.pushed_handles[0];
    const auto middle = backend.pushed_handles[1];
    const auto last = backend.pushed_handles[2];

    backend.insertion_anchors.clear();
    const auto changed = make_frame(0, Paint::solid({1, 0, 0, 1}));
    changed.replay_retained(renderer, cache);
    check_equal(backend.removed_handles.size(), std::size_t{2});
    check_equal(backend.removed_handles[0], middle);
    check_equal(backend.removed_handles[1], first);
    check_equal(backend.pushed_handles.size(), std::size_t{4});
    check_equal(backend.insertion_anchors.size(), std::size_t{1});
    check_equal(backend.insertion_anchors.front(), last);

    backend.rects.clear();
    changed.replay(renderer);
    check_equal(backend.rects.size(), std::size_t{2});
  }

  it("rebuilds cached table decorations when path support changes") {
    RecordingRenderer backend;
    Renderer renderer(&backend);
    Box box(nullptr);
    auto* host = box.create_widget<gUIkits::TableWidget>("table", "table");
    box.set_root(host);
    host->set_layout_bounds(0, 0, 150, 100);
    auto* table = static_cast<gUIkits::TableWidget*>(host->widget);
    table->add_column("Column");
    table->add_row({"Value"});

    const auto render = [&] {
      RenderCommandList commands(renderer.capabilities());
      commands.begin_frame({150, 100, 1});
      table->emit_render_commands(*host, commands);
      commands.end_frame();
      backend.stroke_paths.clear();
      backend.texts.clear();
      commands.replay(renderer);
    };

    render();
    check(!backend.stroke_paths.empty());
    backend.extended_draws_capable = false;
    render();
    check(backend.stroke_paths.empty());
    check(!backend.texts.empty());
    backend.extended_draws_capable = true;
    render();
    check(!backend.stroke_paths.empty());
  }

  it("keeps the table header inside its bounds when there is no room for rows") {
    Box box(nullptr);
    auto* host = box.create_widget<gUIkits::TableWidget>("table", "table");
    box.set_root(host);
    auto* table = host->widget_as<gUIkits::TableWidget>();
    table->add_column("Column");
    table->add_row({"Value"});

    for (const auto& [height, expected_clips] : {
             std::pair{0.0f, std::size_t{0}}, std::pair{24.0f, std::size_t{1}},
             std::pair{100.0f, std::size_t{2}}}) {
      host->set_layout_bounds(0, 0, 150, height);
      RenderCommandList commands(box.renderer_capabilities());
      table->emit_render_commands(*host, commands);
      check_nothrow(commands.validate_snapshot());

      std::size_t clip_count = 0;
      for (const auto& command : commands.commands()) {
        if (const auto* clip = std::get_if<ClipRectCommand>(&command)) {
          ++clip_count;
          check_less_equal(clip->y + clip->height, height);
        }
      }
      check_equal(clip_count, expected_clips);
    }
  }

  it("rejects unsupported explicit draws against the live renderer before clearing") {
    RecordingRenderer backend;
    backend.retained_capable = true;
    Renderer renderer(&backend);
    RenderCommandCache cache;

    // A frame recorded for one backend can be replayed on another.
    const auto recording_caps = renderer.capabilities();
    backend.extended_draws_capable = false;
    const auto solid = Paint::solid({1, 1, 1, 1});
    const std::vector<RenderCommand> unsupported{
        FillPathCommand{"M0,0 L0,1 L1,1 Z", solid},
        StrokePathCommand{"M0,0 L0,1", solid, 1},
        DrawImageCommand{"image.png", 0, 0, 1, 1},
        DrawSvgCommand{"image.svg", 0, 0, 1, 1},
        DrawSvgDataCommand{"<svg/>", 0, 0, 1, 1},
        RotateCommand{10},
        ScaleCommand{2, 1},
        SetTransformCommand{gUIkits::graphics::make_scale(2, 1)},
    };
    for (const auto& command : unsupported) {
      RenderCommandList frame(recording_caps);
      frame.begin_frame({32, 32, 1});
      frame.clear({0, 0, 0, 1});
      frame.append({command});
      frame.end_frame();
      check_throws_as(frame.replay(renderer), std::logic_error);
      check_throws_as(frame.replay_retained(renderer, cache), std::logic_error);
    }
    check_equal(backend.begin_frame_calls, 0);
    check_equal(backend.clear_calls, 0);
    check_false(backend.supports_retained_mode());
    check(cache.empty());

    RenderCommandList compatible(recording_caps);
    compatible.begin_frame({32, 32, 1});
    compatible.set_transform(gUIkits::graphics::make_translation(2, 3));
    compatible.append({DrawImageCommand{"image.png", 0, 0, 0, 1},
                       StrokePathCommand{"M0,0 L1,1", solid, 0}});
    compatible.end_frame();
    compatible.replay(renderer);
    check_equal(backend.begin_frame_calls, 1);
    check(backend.images.empty());
    check(backend.stroke_paths.empty());
  }

  it("checks rounded masking independently of rectangular clips") {
    RecordingRenderer backend;
    Renderer renderer(&backend);
    auto caps = renderer.capabilities();
    RenderCommandList list(caps);
    list.clip_rounded_rect(0, 0, 60, 40, 12, true);
    check_throws_as(list.replay(renderer), std::logic_error);
    check_equal(backend.begin_frame_calls, 0);
    caps.rounded_clip = true;
    list.validate_backend_commands(caps);
  }

  it("rejects invalid recorded geometry and paint before backend mutation") {
    RecordingRenderer backend;
    backend.retained_capable = true;
    Renderer renderer(&backend);
    RenderCommandCache cache;
    const float invalid = std::numeric_limits<float>::quiet_NaN();
    const float largest = std::numeric_limits<float>::max();
    const auto solid = Paint::solid({1, 1, 1, 1});
    gUIkits::graphics::LinearGradient gradient;
    gradient.add_stop(invalid, {1, 1, 1, 1});
    auto projective = gUIkits::graphics::make_identity();
    projective.data[6] = 0.5f;

    const std::vector<RenderCommand> rejected{
        ClearCommand{{1, 1, 1, invalid}},
        SetTransformCommand{projective},
        ScaleCommand{1, invalid},
        ClipRectCommand{0, 0, -1, 1},
        ClipRectCommand{0, 0, 10, 10, -1, true},
        FillPathCommand{"M0,0 L0,1", Paint(gradient)},
        StrokePathCommand{"M0,0 L0,1", solid, invalid},
        DrawRectCommand{largest, 0, largest, 1, 0, solid, Paint::none(), 0},
        DrawLineCommand{-largest, 0, largest, 0, solid, 1},
        DrawCircleCommand{0, 0, -1, solid, Paint::none(), 0},
        DrawEllipseCommand{0, 0, 1, invalid, solid, Paint::none(), 0},
        DrawTextCommand{"text", 0, 0, "font", -1, false, {1, 1, 1, 1}},
        DrawImageCommand{"image", 0, 0, 1, invalid},
        DrawSvgCommand{"image.svg", 0, 0, -1, 1},
        DrawSvgDataCommand{"<svg/>", 0, 0, invalid, 1},
    };
    for (const auto& command : rejected) {
      RenderCommandList frame(renderer.capabilities());
      frame.begin_frame({32, 32, 1});
      frame.clear({0, 0, 0, 1});
      frame.append({command});
      frame.end_frame();
      check_throws_as(frame.replay(renderer), std::invalid_argument);
      check_throws_as(frame.replay_retained(renderer, cache), std::invalid_argument);
    }

    RenderCommandList viewport(renderer.capabilities());
    viewport.begin_frame({largest, 32, 2});
    viewport.end_frame();
    check_throws_as(viewport.replay(renderer), std::invalid_argument);
    check_equal(backend.begin_frame_calls, 0);
    check_equal(backend.clear_calls, 0);
    check_false(backend.supports_retained_mode());
    check(cache.empty());

    RenderCommandList accepted(renderer.capabilities());
    accepted.begin_frame({32, 32, 1});
    accepted.scale(-1, 1);
    // The backend keeps its own conventions for empty gradients and finite colors.
    accepted.draw_rect(-2, 0, 8, 8, 0, Paint(gUIkits::graphics::LinearGradient{}),
                       Paint::none(), 0);
    accepted.end_frame();
    accepted.replay(renderer);
    check_equal(backend.begin_frame_calls, 1);
  }

  it("rejects invalid or unsupported shadow and blur before replay mutates the backend") {
    RecordingRenderer backend;
    Renderer renderer(&backend);
    RenderCommandCache cache;

    const auto check_rejected = [&](const RenderCommandList& frame, bool invalid) {
      if (invalid) {
        check_throws_as(frame.replay(renderer), std::invalid_argument);
        check_throws_as(frame.replay_retained(renderer, cache), std::invalid_argument);
      } else {
        check_throws_as(frame.replay(renderer), std::logic_error);
        check_throws_as(frame.replay_retained(renderer, cache), std::logic_error);
      }
      check_equal(backend.begin_frame_calls, 0);
      check_equal(backend.clear_calls, 0);
      check_false(backend.supports_retained_mode());
      check(cache.empty());
    };

    RenderCommandList frame(renderer.capabilities());
    frame.begin_frame({32.0f, 32.0f, 1.0f});
    frame.clear(gUIkits::graphics::Color{0, 0, 0, 1});

    auto invalid_shadow = frame;
    gUIkits::graphics::Shadow shadow = gUIkits::graphics::Shadow::drop(1, 2, 3, {0, 0, 0, 1});
    shadow.spread = std::numeric_limits<float>::infinity();
    invalid_shadow.set_shadow(shadow);
    invalid_shadow.end_frame();
    check_rejected(invalid_shadow, true);

    auto invalid_blur = frame;
    invalid_blur.set_blur(gUIkits::graphics::BlurFilter{-1.0f});
    invalid_blur.end_frame();
    check_rejected(invalid_blur, true);

    backend.effects_capable = false;
    auto unsupported_shadow = frame;
    unsupported_shadow.set_shadow(gUIkits::graphics::Shadow::drop(1, 2, 3, {0, 0, 0, 1}));
    unsupported_shadow.end_frame();
    check_rejected(unsupported_shadow, false);

    auto unsupported_blur = frame;
    unsupported_blur.set_blur(gUIkits::graphics::BlurFilter{2.0f});
    unsupported_blur.end_frame();
    check_rejected(unsupported_blur, false);

    frame.set_shadow(gUIkits::graphics::Shadow::drop(1, 2, 3, {0, 0, 0, 0}));
    frame.set_blur(gUIkits::graphics::BlurFilter{0.0f});
    frame.end_frame();
    frame.replay(renderer);
    check_equal(backend.begin_frame_calls, 1);
    check_equal(backend.clear_calls, 1);
  }

  it("rejects a widget effect before clearing a complete frame and can render again") {
    class EffectWidget final : public gUIkits::Widget {
     public:
      const char* type_name() const override { return "effect-test"; }

      void emit_render_commands(const Element&, RenderCommandList& commands) override {
        if (invalid) commands.set_blur(gUIkits::graphics::BlurFilter{-1.0f});
        if (extra_boundary) commands.end_frame();
      }

      bool invalid = true;
      bool extra_boundary = false;
    };

    RecordingRenderer backend;
    Renderer renderer(&backend);
    RenderManager manager(&renderer);
    Box box(nullptr);
    auto* root = box.create_widget<EffectWidget>("div", "effect");
    box.set_root(root);
    root->set_layout_bounds(0, 0, 32, 32);
    const RenderFrame frame{root, {32, 32, 1}, {0, 0, 0, 1}};
    root->mark_dirty(gUIkits::layout::DirtyFlags::Visual);
    auto diagnostic = manager.build_frame_commands(frame, renderer.capabilities());
    check(!diagnostic.commands().empty());
    check(root->is_dirty(gUIkits::layout::DirtyFlags::Visual));

    check_throws_as(manager.render_frame(frame), std::invalid_argument);
    check(root->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    check_equal(backend.begin_frame_calls, 0);
    check_equal(backend.clear_calls, 0);

    auto* widget = static_cast<EffectWidget*>(root->widget);
    widget->invalid = false;
    widget->extra_boundary = true;
    check_throws_as(manager.render_frame(frame), std::logic_error);
    check(root->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    check_equal(backend.begin_frame_calls, 0);
    check_equal(backend.clear_calls, 0);

    widget->extra_boundary = false;
    manager.render_tree(root);
    manager.render_frame(frame);
    check_equal(backend.begin_frame_calls, 1);
    check_equal(backend.clear_calls, 1);
    check_false(root->is_dirty(gUIkits::layout::DirtyFlags::Visual));
  }

  it("preserves later dirty flags and skips destroyed elements during visual rollback") {
    RecordingRenderer backend;
    Renderer renderer(&backend);
    RenderManager manager(&renderer);
    Element root;
    auto child = std::make_unique<Element>();
    root.set_layout_bounds(0, 0, 32, 32);
    child->set_layout_bounds(0, 0, 8, 8);
    check_equal(root.append(child.get()), child.get());
    const RenderFrame frame{&root, {32, 32, 1}, {0, 0, 0, 1}};

    backend.after_clear = [&] { child->mark_dirty(gUIkits::layout::DirtyFlags::Visual); };
    manager.render_frame(frame);
    check(child->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    check_false(root.is_dirty(gUIkits::layout::DirtyFlags::Visual));

    bool removed = false;
    root.mark_dirty(gUIkits::layout::DirtyFlags::Visual);
    backend.after_clear = [&] {
      removed = root.remove(child.get());
      if (removed) child.reset();
      throw std::runtime_error("backend clear failed");
    };
    check_throws_as(manager.render_frame(frame), std::runtime_error);
    check(removed);
    check_null(child.get());
    check(root.is_dirty(gUIkits::layout::DirtyFlags::Visual));
  }

  it("preflights isolated layers and preserves explicit nested command order") {
    RecordingRenderer backend;
    backend.layer_capable = true;
    backend.tint_capable = true;
    Renderer renderer(&backend);
    const auto caps = renderer.capabilities();

    const auto make_frame = [&](float opacity) {
      RenderCommandList frame(caps);
      frame.begin_frame({100, 80, 1});
      frame.clear({0, 0, 0, 1});
      frame.save();
      frame.begin_layer(opacity);
      frame.begin_layer(0.25f);
      frame.draw_rect(2, 2, 10, 10, 0, Paint::solid(Color{1, 0, 0, 1}),
                      Paint::none(), 0);
      frame.end_layer();
      frame.end_layer();
      frame.restore();
      frame.end_frame();
      return frame;
    };
    auto frame = make_frame(0.5f);
    check_true(frame.has_layers());
    check_true(frame.signature() != make_frame(0.75f).signature());
    frame.replay(renderer);
    check_equal(backend.layer_events.size(), std::size_t(4));
    check_equal(backend.layer_events[0], 0.5f);
    check_equal(backend.layer_events[1], 0.25f);
    check_equal(backend.layer_events[2], -1.0f);
    check_equal(backend.layer_events[3], -1.0f);

    RecordingRenderer denied;
    Renderer unsupported(&denied);
    check_throws_as(frame.replay(unsupported), std::logic_error);
    check_equal(denied.begin_frame_calls, 0);
    RenderCommandCache cache;
    check_throws_as(frame.replay_retained(renderer, cache), std::logic_error);
    check_true(cache.empty());
    const int before = backend.begin_frame_calls;

    RenderCommandList fragment(caps);
    fragment.begin_layer(0.5f);
    fragment.end_layer();
    check_throws_as(fragment.replay(renderer), std::logic_error);

    RenderCommandList bad(caps);
    bad.begin_frame({100, 80, 1});
    bad.begin_layer(0.5f);
    bad.restore();
    bad.end_layer();
    bad.end_frame();
    check_throws_as(bad.replay(renderer), std::logic_error);

    RenderCommandList deep(caps);
    deep.begin_frame({100, 80, 1});
    for (int i = 0; i < 3; ++i) deep.begin_layer(0.5f);
    for (int i = 0; i < 3; ++i) deep.end_layer();
    deep.end_frame();
    check_throws_as(deep.replay(renderer), std::length_error);

    RenderCommandList invalid(caps);
    invalid.begin_frame({100, 80, 1});
    invalid.append(std::vector<RenderCommand>{
        BeginLayerCommand{std::numeric_limits<float>::quiet_NaN()}, EndLayerCommand{}});
    invalid.end_frame();
    check_throws_as(invalid.replay(renderer), std::invalid_argument);

    RenderCommandList clear_inside(caps);
    clear_inside.begin_frame({100, 80, 1});
    clear_inside.begin_layer(1);
    clear_inside.clear({0, 0, 0, 1});
    clear_inside.end_layer();
    clear_inside.end_frame();
    check_throws_as(clear_inside.replay(renderer), std::logic_error);
    check_equal(backend.begin_frame_calls, before);
  }

  it("admits one filtered subtree scope and checks additional work before replay") {
    RecordingRenderer backend;
    backend.layer_capable = true;
    backend.gaussian_capable = true;
    Renderer renderer(&backend);
    const auto caps = renderer.capabilities();
    const auto make = [&](bool filter) {
      RenderCommandList list(caps);
      list.begin_frame({100,80,1});
      list.begin_layer(0.5f, filter);
      list.end_layer();
      list.end_frame();
      return list;
    };
    auto filtered = make(true);
    check_true(filtered.signature() != make(false).signature());
    filtered.replay(renderer);
    check_equal(backend.gaussian_begins, std::size_t{1});
    const auto before = backend.begin_frame_calls;
    backend.gaussian_capable = false;
    check_throws_as(filtered.replay(renderer), std::logic_error);
    check_equal(backend.begin_frame_calls, before);
    backend.gaussian_capable = true;
    RenderCommandList over(caps);
    over.begin_frame({100,80,1});
    for (int i = 0; i < 2; ++i) {
      over.begin_layer(1.0f, true);
      over.end_layer();
    }
    over.end_frame();
    check_throws_as(over.replay(renderer), std::length_error);
    check_equal(backend.begin_frame_calls, before);
  }

  it("selects a local Gaussian only from proven captured rectangle bounds") {
    RecordingRenderer backend;
    backend.layer_capable = backend.variable_gaussian_capable = backend.local_capable = true;
    Renderer renderer(&backend);
    const auto make = [&](int kind) {
      RenderCommandList list(renderer.capabilities());
      list.begin_frame({100,80,1});
      list.draw_rect(0,0,100,80,0,Paint::solid(Color{1,1,1,1}),Paint::none(),0);
      list.set_transform(gUIkits::graphics::make_translation(10,20));
      list.clip_rect(70,70,2,2); // parent clip does not bound the source
      list.begin_layer(.75f, false, 2.0f);
      list.save();
      list.translate(3,4);
      list.draw_rect(1,2,5,6,0,Paint::solid(Color{1,0,0,1}),Paint::none(),0);
      list.restore();
      list.draw_rect(-2,-3,4,5,0,Paint::solid(Color{0,0,1,1}),Paint::none(),0);
      if (kind == 1) list.draw_text("unbounded glyph",0,0,"",12,false,Color{1,1,1,1});
      if (kind == 2) {
        list.scale(2,2);
        list.draw_rect(1,1,4,4,0,Paint::solid(Color{1,1,1,1}),Paint::none(),0);
      }
      if (kind == 3)
        list.draw_rect(1,1,4,4,0,Paint::solid(Color{1,1,1,1}),Paint::solid(Color{1,0,0,1}),2);
      list.end_layer();
      if (kind == 4) { list.begin_layer(1.0f); list.end_layer(); }
      list.end_frame();
      return list;
    };
    auto frame = make(0);
    const auto selected = frame.validate_layers(renderer);
    check_true(selected.has_value());
    check_equal(backend.local_sources.size(),std::size_t{1});
    const auto source = backend.local_sources.back();
    check_equal(source.left,8.0f);
    check_equal(source.top,17.0f);
    check_equal(source.right,19.0f);
    check_equal(source.bottom,32.0f);
    check_equal(backend.begin_frame_calls,0);
    frame.replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.local_begins.back().x1,30);
    const auto before = backend.local_sources.size();
    for (int kind=1; kind<=4; ++kind) {
      auto full = make(kind);
      check_false(full.validate_layers(renderer).has_value());
    }
    check_equal(backend.local_sources.size(),before);
    backend.choose_local = false;
    check_false(frame.validate_layers(renderer).has_value());
    backend.choose_local = true;
    backend.deny_local = true;
    const auto frames = backend.begin_frame_calls;
    check_throws_as(frame.replay(renderer),std::length_error);
    check_equal(backend.begin_frame_calls,frames);
    check_equal(backend.local_begins.size(),std::size_t{1});
  }

  it("unions prepared glyph bounds and replays only captured text proofs") {
    RecordingRenderer backend;
    backend.layer_capable = backend.variable_gaussian_capable = backend.local_capable = true;
    backend.prove_text = true;
    Renderer renderer(&backend);
    const auto make = [&](bool unproven) {
      RenderCommandList frame(renderer.capabilities());
      frame.begin_frame({100,80,1});
      frame.draw_text("root",0,0,"ui",12,false,Color{1,1,1,1});
      frame.set_transform(gUIkits::graphics::make_translation(8,10));
      frame.begin_layer(.75f,false,2.0f);
      frame.draw_rect(0,0,4,5,0,Paint::solid(Color{1,0,0,1}),Paint::none(),0);
      frame.save();
      frame.translate(4,6);
      frame.draw_text("captured",1,2,"ui",12,false,Color{1,1,1,1});
      frame.restore();
      if (unproven) frame.fill_path("M 0 0 L 2 0 L 2 2 Z",Paint::solid(Color{1,1,1,1}));
      frame.end_layer();
      frame.end_frame();
      return frame;
    };
    const auto frame = make(false);
    frame.replay(renderer);
    check_equal(backend.text_proofs,1);
    check_equal(backend.prepared_text_draws,1);
    check_equal(backend.texts.size(),std::size_t{2});
    check_equal(backend.texts.back().x,13.0f);
    check_equal(backend.texts.back().y,18.0f);
    check_equal(backend.local_sources.size(),std::size_t{1});
    const auto bounds = backend.local_sources.back();
    check_equal(bounds.left,8.0f);
    check_equal(bounds.top,10.0f);
    check_equal(bounds.right,25.0f);
    check_equal(bounds.bottom,26.0f);
    make(true).replay(renderer);
    check_equal(backend.text_proofs,2);
    check_equal(backend.prepared_text_draws,1);
    backend.choose_local = false;
    frame.replay(renderer);
    check_equal(backend.text_proofs,3);
    check_equal(backend.prepared_text_draws,1);
    backend.choose_local = true;
    backend.deny_local = true;
    const auto before = backend.begin_frame_calls;
    check_throws_as(frame.replay(renderer),std::length_error);
    check_equal(backend.begin_frame_calls,before);
    check_equal(backend.prepared_text_draws,1);
  }

  it("proves rounded fills and default image quads without loading images") {
    RecordingRenderer backend;
    backend.layer_capable = backend.variable_gaussian_capable = backend.local_capable = true;
    backend.tint_capable = true;
    Renderer renderer(&backend);
    const auto make = [&](int kind) {
      RenderCommandList list(renderer.capabilities());
      list.begin_frame({100,80,1});
      list.draw_image("root.ppm",0,0,100,80);
      list.set_transform(gUIkits::graphics::make_translation(10,20));
      list.begin_layer(.75f,false,2.0f);
      if (kind != 1)
        list.draw_rect(2,3,8,6,2,Paint::solid(Color{1,0,0,1}),Paint::none(),0);
      if (kind != 2) {
        list.save();
        list.translate(-3,4);
        list.draw_image("not-loaded-in-preflight.ppm",1,2,16,9);
        list.restore();
      }
      if (kind == 3)
        list.draw_image_tinted("tint.ppm",2,3,8,6,Color{1,0,0,1});
      if (kind == 4) {
        // Perspective is not admitted by the affine renderer.
        auto m=gUIkits::graphics::make_translation(10,20);
        m.data[6]=.25f;
        list.set_transform(m);
        list.draw_image("perspective.ppm",1,2,16,9);
      }
      if (kind == 5)
        list.fill_path("M 0 0 L 8 0 L 8 8 Z",Paint::solid(Color{1,1,1,1}));
      if (kind == 6)
        list.draw_rect(2,3,8,6,100,Paint::solid(Color{1,0,0,1}),Paint::none(),0);
      if (kind == 7)
        list.draw_svg("vector.svg",2,3,8,6);
      list.end_layer();
      list.end_frame();
      return list;
    };
    for (int kind=0; kind<=2; ++kind) {
      const auto frame = make(kind);
      check_true(frame.validate_layers(renderer).has_value());
      const auto source = backend.local_sources.back();
      check_equal(source.left,kind == 2 ? 12.0f : 8.0f);
      check_equal(source.top,kind == 1 ? 26.0f : 23.0f);
      check_equal(source.right,kind == 2 ? 20.0f : 24.0f);
      check_equal(source.bottom,kind == 2 ? 29.0f : 35.0f);
    }
    const auto before = backend.local_sources.size();
    for (int kind=3; kind<=7; ++kind)
      check_false(make(kind).validate_layers(renderer).has_value());
    check_equal(backend.local_sources.size(),before);
    check_equal(backend.begin_frame_calls,0);
    check_true(backend.images.empty());
    make(0).replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.images.size(),std::size_t{2});
  }

  it("admits rounded image and frozen text in one captured source union") {
    RecordingRenderer backend;
    backend.layer_capable = backend.variable_gaussian_capable = backend.local_capable = true;
    backend.tint_capable = true;
    backend.prove_text = true;
    Renderer renderer(&backend);
    const auto make = [&](bool unsupported) {
      RenderCommandList list(renderer.capabilities());
      list.begin_frame({100,80,1});
      list.draw_image("root.ppm",0,0,100,80);
      list.begin_layer(.75f,false,2.0f);
      list.set_transform(gUIkits::graphics::make_translation(10,20));
      list.draw_rect(2,3,8,6,2,Paint::solid(Color{1,0,0,1}),Paint::none(),0);
      list.save();
      list.translate(-3,4);
      list.draw_image("child.ppm",1,2,16,9);
      list.draw_text("glyph",18,4,"ui",12,false,Color{1,1,1,1});
      list.restore();
      if (unsupported)
        list.draw_image_tinted("tint.ppm",2,3,8,6,Color{1,0,0,1});
      list.end_layer();
      list.end_frame();
      return list;
    };
    const auto commands = make(false);
    commands.replay(renderer);
    check_equal(backend.local_sources.size(),std::size_t{1});
    const auto bounds=backend.local_sources.back();
    check_equal(bounds.left,8.0f);
    check_equal(bounds.top,23.0f);
    check_equal(bounds.right,37.0f);
    check_equal(bounds.bottom,36.0f);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.text_proofs,1);
    check_equal(backend.prepared_text_draws,1);
    check_equal(backend.images.size(),std::size_t{2});
    check_equal(backend.texts.size(),std::size_t{1});
    check_equal(backend.texts.back().x,25.0f);
    check_equal(backend.texts.back().y,28.0f);
    make(true).replay(renderer);
    check_equal(backend.local_sources.size(),std::size_t{1});
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.text_proofs,2);
    check_equal(backend.prepared_text_draws,1);
    backend.prove_tint=true;
    make(true).replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{2});
    check_equal(backend.prepared_image_draws,3);
    check_equal(backend.prepared_text_draws,2);
    check_equal(backend.image_tints.back().r,1.0f);
    check_equal(backend.image_tints.back().g,0.0f);
  }

  it("passes the composed affine matrix to prepared paints and restores analytic bounds") {
    RecordingRenderer backend;
    backend.layer_capable=backend.variable_gaussian_capable=backend.local_capable=true;
    backend.prove_text=backend.prove_path=true;
    Renderer renderer(&backend);
    const auto make=[&](bool transformed_rect) {
      RenderCommandList list(renderer.capabilities());
      list.begin_frame({100,80,1});
      list.set_transform(gUIkits::graphics::make_translation(30,20));
      list.set_global_alpha(.8f);
      list.begin_layer(.75f,false,2.0f);
      list.save();
      list.rotate(90);
      list.scale(2,.5f);
      list.translate(3,4);
      list.set_global_alpha(.5f);
      list.fill_path("M0 0 L4 0 L4 4 L0 4 Z",Paint::solid(Color{1,0,0,1}));
      list.draw_text("glyph",0,0,"ui",12,false,Color{1,1,1,1});
      if (transformed_rect) {
        list.draw_rect(0,0,4,4,0,Paint::solid(Color{1,1,1,1}),Paint::none(),0);
        list.draw_image("affine.ppm",1,16,4,4);
        const auto solid=Paint::solid(Color{1,1,1,1});
        list.draw_circle(8,8,2,solid,Paint::none(),0);
        list.draw_ellipse(4,22,2,2,solid,Paint::none(),0);
        list.draw_line(2,8,13,8,solid,2);
      }
      list.restore();
      list.draw_rect(0,0,4,4,0,Paint::solid(Color{1,1,1,1}),Paint::none(),0);
      list.end_layer();
      list.end_frame();
      return list;
    };
    make(false).replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.proof_transforms.size(),std::size_t{2});
    for (const auto& m : backend.proof_transforms) {
      // Independent 90-degree mapping: (x,y) -> (28-.5y,26+2x).
      check_true(approx_eq(m.data[0],0));
      check_true(approx_eq(m.data[1],-.5f));
      check_true(approx_eq(m.data[2],28));
      check_true(approx_eq(m.data[3],2));
      check_true(approx_eq(m.data[4],0));
      check_true(approx_eq(m.data[5],26));
    }
    check_equal(backend.path_proof_alphas.size(),std::size_t{1});
    check_true(approx_eq(backend.path_proof_alphas.front(),.4f));
    const auto source=backend.local_sources.back();
    check_true(approx_eq(source.left,24));
    check_true(approx_eq(source.top,20));
    check_true(approx_eq(source.right,34));
    check_true(approx_eq(source.bottom,50));
    check_equal(backend.prepared_path_draws,1);
    check_equal(backend.prepared_text_draws,1);
    // Renderer capability, not a speculative planner formula, decides.
    make(true).replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.prepared_path_draws,1);
    check_equal(backend.prepared_text_draws,1);
    backend.prove_affine_primitives=true;
    make(true).replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{2});
    check_equal(backend.prepared_path_draws,2);
    check_equal(backend.prepared_text_draws,2);
    check_equal(backend.prepared_rect_draws,3);
    check_equal(backend.prepared_image_draws,1);
    check_equal(backend.prepared_round_draws,2);
    check_equal(backend.prepared_line_draws,1);
    const auto mixed=backend.local_sources.back();
    // Ellipse box contributes x=16; the horizontal capped line reaches y=54.
    check_true(approx_eq(mixed.left,16));
    check_true(approx_eq(mixed.top,20));
    check_true(approx_eq(mixed.right,34));
    check_true(approx_eq(mixed.bottom,54));
  }

  it("passes captured sampled effect values and restores them for later paints") {
    RecordingRenderer backend;
    backend.layer_capable=backend.variable_gaussian_capable=backend.local_capable=true;
    backend.prove_text=true;
    backend.prove_effects=true;
    Renderer renderer(&backend);
    RenderCommandList list(renderer.capabilities());
    list.begin_frame({100,80,1});
    list.begin_layer(.75f,false,2);
    list.save();
    auto shadow=gUIkits::graphics::Shadow::drop(3,4,2,Color{1,0,0,.7f});
    shadow.spread=-1;
    list.set_shadow(shadow);
    list.set_blur(gUIkits::graphics::BlurFilter(3));
    list.draw_text("shadow",12,12,"ui",12,false,Color{1,1,1,1});
    list.restore();
    list.draw_text("plain",20,20,"ui",12,false,Color{1,1,1,1});
    list.end_layer();
    list.end_frame();
    list.replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.prepared_text_draws,2);
    check_equal(backend.effect_shadows.size(),std::size_t{2});
    check_equal(backend.effect_shadows[0].offset_x,3.0f);
    check_equal(backend.effect_shadows[0].spread,-1.0f);
    check_equal(backend.effect_blurs[0].radius,3.0f);
    check_true(backend.effect_shadows[1].is_none());
    check_true(backend.effect_blurs[1].is_none());
    backend.prove_effects=false;
    list.replay(renderer);
    check_equal(backend.local_begins.size(),std::size_t{1});
    check_equal(backend.prepared_text_draws,2);
  }

  it("preflights and snapshots variable group blur") {
    RecordingRenderer backend;
    backend.layer_capable = backend.gaussian_capable = backend.variable_gaussian_capable = true;
    Renderer renderer(&backend);
    const auto caps = renderer.capabilities();
    const auto make = [&](float radius, std::size_t count) {
      RenderCommandList list(caps);
      list.begin_frame({100,80,1});
      for (std::size_t i = 0; i < count; ++i) {
        list.begin_layer(0.5f, false, radius);
        list.end_layer();
      }
      list.end_frame();
      return list;
    };
    auto filtered = make(2.5f, 1);
    check_true(filtered.signature() != make(4.0f, 1).signature());
    filtered.replay(renderer);
    check_equal(backend.variable_blurs.size(), std::size_t{1});
    check_equal(backend.variable_blurs.back(), 2.5f);
    const auto before = backend.begin_frame_calls;
    auto over = make(1.0f, 2);
    check_throws_as(over.replay(renderer), std::length_error);
    check_equal(backend.begin_frame_calls, before);
    backend.variable_gaussian_capable = false;
    check_throws_as(filtered.replay(renderer), std::logic_error);
    check_equal(backend.begin_frame_calls, before);
    RenderCommandList invalid(caps);
    check_throws_as(invalid.begin_layer(1.0f, true, 2.0f), std::invalid_argument);
    check_throws_as(invalid.begin_layer(1.0f, false, 9.0f), std::invalid_argument);
  }

  it("mounts conditional Gaussian5 and shares the opacity scope with Binding") {
    RecordingRenderer backend;
    backend.layer_capable = true;
    backend.gaussian_capable = true;
    Box box(&backend);
    box.set_viewport(100,80);
    const auto program = compile_ui_xml(R"xml(
      <ui name="GaussianGroup">
        <div id="root">
          <div id="group" native-paint="group-gaussian5-off hover:group-gaussian5-on group-opacity-50">
            <div id="child"/>
          </div>
        </div>
      </ui>
    )xml");
    check_true(bool(program));
    if (!program) return;
    const auto registry = gUIkits::components::standard_registry();
    RecordingRenderer denied;
    denied.layer_capable = true;
    Box rejected(&denied);
    const auto refused = UiDocumentInstantiator::instantiate(rejected, *program.program, registry);
    check_false(bool(refused));
    check(refused.error.code == UiDocumentErrorCode::UnsupportedNativePaintTarget);
    check_null(rejected.root());
    check_equal(rejected.owned_element_count(), std::size_t{0});

    const auto mounted = UiDocumentInstantiator::instantiate(box, *program.program, registry);
    check_true(bool(mounted));
    if (!mounted) return;
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100px"},
          {"height", "80px"},
      });
      layer.rule({id("group")}).set({
          {"width", "60px"},
          {"height", "40px"},
          {"background-color", "#ffffff"},
      });
      layer.rule({id("child")}).set({
          {"width", "20px"},
          {"height", "20px"},
          {"background-color", "#ff0000"},
      });
      return layer;
    }()));
    auto* group = box.get_by_id("group");
    auto* child = box.get_by_id("child");
    check_not_null(group);
    check_not_null(child);
    Renderer facade(&backend);
    RenderManager manager(&facade);
    const auto snapshot = [&] {
      return manager.build_frame_commands({box.root(), {100,80,1}, {0,0,0,1}},
                                          backend.capabilities());
    };
    const auto verify = [&](bool gaussian) {
      const auto frame = snapshot();
      std::size_t count = 0;
      for (const auto& command : frame.commands()) {
        if (const auto* layer = std::get_if<BeginLayerCommand>(&command)) {
          ++count;
          check_equal(layer->gaussian5, gaussian);
          check_within(layer->opacity, 0.5f, 0.0001f);
        }
      }
      check_equal(count, std::size_t{1});
      return frame.signature();
    };
    box.update();
    check_within(group->computed_style().group_gaussian5, 0.0f, 0.0001f);
    const auto idle = verify(false);
    group->set_hover(true);
    box.update();
    check_within(group->computed_style().group_gaussian5, 1.0f, 0.0001f);
    check_within(child->computed_style().group_gaussian5, 0.0f, 0.0001f);
    check_true(verify(true) != idle);
    auto& runtime = box.bindings();
    runtime.inputs().set_number("enable", 0.0);
    const auto binding = runtime.targets().bind_style_number(*group, "group-gaussian5", "enable");
    box.update();
    check_within(group->computed_style().group_gaussian5, 0.0f, 0.0001f);
    verify(false);
    runtime.inputs().set_number("enable", 1.0);
    box.update();
    verify(true);
    check_true(runtime.targets().unbind(binding.id));
    group->set_hover(false);
    box.update();
    verify(false);
  }

  it("mounts variable group blur and shares the opacity scope with Binding") {
    RecordingRenderer backend;
    backend.layer_capable = true;
    backend.variable_gaussian_capable = true;
    Box box(&backend);
    box.set_viewport(100,80);
    const auto program = compile_ui_xml(R"xml(
      <ui name="VariableGroup">
        <div id="root">
          <div id="group" native-paint="group-blur-0 hover:group-blur-[2.5] group-opacity-50">
            <div id="child"/>
          </div>
        </div>
      </ui>
    )xml");
    check_true(bool(program));
    if (!program) return;
    const auto registry = gUIkits::components::standard_registry();
    RecordingRenderer denied;
    denied.layer_capable = true;
    Box rejected(&denied);
    const auto refused = UiDocumentInstantiator::instantiate(rejected, *program.program, registry);
    check_false(bool(refused));
    check(refused.error.code == UiDocumentErrorCode::UnsupportedNativePaintTarget);
    check_null(rejected.root());
    check_equal(rejected.owned_element_count(), std::size_t{0});

    const auto mounted = UiDocumentInstantiator::instantiate(box, *program.program, registry);
    check_true(bool(mounted));
    if (!mounted) return;
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100px"},
          {"height", "80px"},
      });
      layer.rule({id("group")}).set({
          {"width", "60px"},
          {"height", "40px"},
          {"background-color", "#ffffff"},
      });
      layer.rule({id("child")}).set({
          {"width", "20px"},
          {"height", "20px"},
          {"background-color", "#ff0000"},
      });
      return layer;
    }()));
    auto* group = box.get_by_id("group");
    auto* child = box.get_by_id("child");
    check_not_null(group);
    check_not_null(child);
    Renderer facade(&backend);
    RenderManager manager(&facade);
    const auto snapshot = [&] {
      return manager.build_frame_commands({box.root(), {100,80,1}, {0,0,0,1}},
                                          backend.capabilities());
    };
    const auto verify = [&](float radius) {
      const auto frame = snapshot();
      std::size_t count = 0;
      for (const auto& command : frame.commands()) {
        if (const auto* layer = std::get_if<BeginLayerCommand>(&command)) {
          ++count;
          check_equal(layer->logical_blur_radius, radius);
          check_false(layer->gaussian5);
          check_within(layer->opacity, 0.5f, 0.0001f);
        }
      }
      check_equal(count, std::size_t{1});
      return frame.signature();
    };
    box.update();
    check_within(group->computed_style().group_blur, 0.0f, 0.0001f);
    const auto idle = verify(0.0f);
    group->set_hover(true);
    box.update();
    check_within(group->computed_style().group_blur, 2.5f, 0.0001f);
    check_within(child->computed_style().group_blur, 0.0f, 0.0001f);
    check_true(verify(2.5f) != idle);
    auto& runtime = box.bindings();
    runtime.inputs().set_number("enable", 0.0);
    const auto binding = runtime.targets().bind_style_number(*group, "group-blur", "enable");
    box.update();
    check_within(group->computed_style().group_blur, 0.0f, 0.0001f);
    verify(0.0f);
    runtime.inputs().set_number("enable", 2.5);
    box.update();
    verify(2.5f);
    check_true(runtime.targets().unbind(binding.id));
    group->set_hover(false);
    box.update();
    verify(0.0f);
  }

  it("captures a mounted native subtree with typed group opacity and binding") {
    RecordingRenderer backend;
    backend.layer_capable = true;
    Box box(&backend);
    box.set_viewport(100, 80);
    const auto program = compile_ui_xml(R"xml(
      <ui name="NativeGroup">
        <div id="root">
          <div id="group" native-paint="group-opacity-50 hover:group-opacity-75">
            <div id="red"/><div id="blue" native-paint="group-opacity-25"/>
          </div>
          <div id="sibling"/>
        </div>
      </ui>
    )xml");
    check_true(bool(program));
    if (!program) return;
    const auto registry = gUIkits::components::standard_registry();

    RecordingRenderer unavailable;
    Box rejected_box(&unavailable);
    const auto denied = UiDocumentInstantiator::instantiate(rejected_box, *program.program, registry);
    check_false(bool(denied));
    check(denied.error.code == UiDocumentErrorCode::UnsupportedNativePaintTarget);
    check_null(rejected_box.root());
    check_equal(rejected_box.owned_element_count(), std::size_t{0});

    const auto mounted = UiDocumentInstantiator::instantiate(box, *program.program, registry);
    check_true(bool(mounted));
    if (!mounted) return;
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100px"},
          {"height", "80px"},
      });
      layer.rule({id("group")}).set({
          {"width", "60px"},
          {"height", "40px"},
          {"background-color", "#222222"},
      });
      layer.rule({id("red")}).set({
          {"width", "30px"},
          {"height", "15px"},
          {"background-color", "#ff0000"},
      });
      layer.rule({id("blue")}).set({
          {"width", "30px"},
          {"height", "15px"},
          {"background-color", "#0000ff"},
      });
      layer.rule({id("sibling")}).set({
          {"width", "20px"},
          {"height", "10px"},
          {"background-color", "#00ff00"},
      });
      return layer;
    }()));
    auto* group_element = box.get_by_id("group");
    auto* red = box.get_by_id("red");
    check_not_null(group_element);
    check_not_null(red);
    box.update();
    check_within(group_element->computed_style().group_opacity, 0.5f, 0.0001f);
    check_within(red->computed_style().group_opacity, 1.0f, 0.0001f);
    check_within(group_element->computed_style().opacity, 1.0f, 0.0001f);
    const auto width = group_element->width();
    check_true(width > 0);

    Renderer facade(&backend);
    RenderManager manager(&facade);
    const auto snapshot = [&] {
      return manager.build_frame_commands({box.root(), {100, 80, 1}, {0,0,0,1}},
                                          backend.capabilities());
    };
    const auto initial = snapshot();
    std::vector<float> groups;
    std::size_t depth = 0;
    bool red_inside = false, blue_inside = false, sibling_outside = false;
    for (const auto& command : initial.commands()) {
      if (const auto* begin = std::get_if<BeginLayerCommand>(&command)) {
        groups.push_back(begin->opacity); ++depth;
      } else if (std::holds_alternative<EndLayerCommand>(command)) {
        check_true(depth > 0); if (depth) --depth;
      } else if (const auto* rect = std::get_if<DrawRectCommand>(&command)) {
        if (rect->fill.type != Paint::Type::Solid) continue;
        const auto c = rect->fill.color;
        if (c.r == 1 && c.g == 0 && c.b == 0) red_inside |= depth == 1;
        if (c.b == 1 && c.r == 0 && c.g == 0) blue_inside |= depth == 2;
        if (c.g == 1 && c.r == 0 && c.b == 0) sibling_outside |= depth == 0;
      } else if (const auto* alpha = std::get_if<SetGlobalAlphaCommand>(&command)) {
        check_within(alpha->alpha, 1.0f, 0.0001f);
      }
    }
    check_equal(groups.size(), std::size_t{2});
    if (groups.size() == 2) {
      check_within(groups[0], 0.5f, 0.0001f);
      check_within(groups[1], 0.25f, 0.0001f);
    }
    check_true(red_inside && blue_inside && sibling_outside);
    check_equal(depth, std::size_t{0});
    group_element->set_hover(true);
    box.update();
    check_within(group_element->computed_style().group_opacity, 0.75f, 0.0001f);
    check_true(initial.signature() != snapshot().signature());
    check_equal(group_element->width(), width);

    auto& runtime = box.bindings();
    runtime.inputs().set_number("amount", 0.375);
    const auto binding = runtime.targets().bind_style_number(*group_element, "group-opacity", "amount");
    box.update();
    check_within(group_element->computed_style().group_opacity, 0.375f, 0.0001f);
    runtime.inputs().set_number("amount", 1.0);
    box.update();
    check_within(group_element->computed_style().group_opacity, 1.0f, 0.0001f);
    const auto identity = snapshot();
    const auto layer_count = std::count_if(identity.commands().begin(), identity.commands().end(),
        [](const auto& cmd) { return std::holds_alternative<BeginLayerCommand>(cmd); });
    check_equal(layer_count, std::ptrdiff_t{1});
    check_true(runtime.targets().unbind(binding.id));
    box.update();
    check_within(group_element->computed_style().group_opacity, 0.75f, 0.0001f);
  }

  it("mounts a compiled XML native effect and reevaluates real Box hover") {
    RecordingRenderer backend;
    backend.tint_capable = true;
    Box box(&backend);
    box.set_viewport(100.0f, 80.0f);
    const auto program = compile_ui_xml(R"xml(
      <ui name="NativeImage"><image id="preview" src="fixture.png"
          native-paint="image-tint-strength-50 hover:image-tint-strength-100 image-tint-color-[#00ff00]"/></ui>
    )xml");
    check_true(bool(program));
    if (!program) return;
    const auto registry = gUIkits::components::standard_registry();
    const auto mounted = UiDocumentInstantiator::instantiate(box, *program.program, registry);
    check_true(bool(mounted));
    if (!mounted) return;
    auto* preview = box.get_by_id("preview");
    check_not_null(preview);
    check_not_null(preview->native_paint_program());
    check_null(preview->attribute("native-paint"));
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("preview")}).set({
          {"width", "32px"},
          {"height", "16px"},
      });
      return layer;
    }()));
    box.update();
    check_within(preview->computed_style().image_tint_strength, 0.5f, 0.0001f);
    check_false(backend.image_tints.empty());
    require_color(backend.image_tints.back(), 0.5f, 1.0f, 0.5f, 1.0f);
    const auto width = preview->width();
    const auto height = preview->height();

    preview->set_hover(true);
    box.update();
    check_within(preview->computed_style().image_tint_strength, 1.0f, 0.0001f);
    require_color(backend.image_tints.back(), 0.0f, 1.0f, 0.0f, 1.0f);
    check_equal(preview->width(), width);
    check_equal(preview->height(), height);

    auto media = box.media_environment();
    media.hover_available = false;
    box.set_media_environment(media);
    box.update();
    check_within(preview->computed_style().image_tint_strength, 0.5f, 0.0001f);
    require_color(backend.image_tints.back(), 0.5f, 1.0f, 0.5f, 1.0f);

    media.hover_available = true;
    box.set_media_environment(media);
    preview->set_hover(false);
    box.update();
    check_within(preview->computed_style().image_tint_strength, 0.5f, 0.0001f);

    // Existing typed overrides have precedence over immutable native rules.
    const auto* strength = find_registered_style_property("image-tint-strength");
    check_true(preview->set_registered_style_number(*strength, 0.25));
    preview->set_hover(true);
    box.update();
    check_within(preview->computed_style().image_tint_strength, 0.25f, 0.0001f);
    require_color(backend.image_tints.back(), 0.75f, 1.0f, 0.75f, 1.0f);
  }

  it("submits the exact final tint when a time step crosses transition completion") {
    RecordingRenderer backend;
    backend.tint_capable = true;
    Box box(&backend);
    box.set_viewport(100, 80);
    const auto compiled = compile_ui_xml(R"xml(
      <ui name="Transition"><image id="preview" src="fixture.png"
          native-paint="image-tint-strength-25 hover:image-tint-strength-100 image-tint-color-[#00ff00]"/></ui>
    )xml");
    check_true(bool(compiled));
    if (!compiled) return;
    const auto registry = gUIkits::components::standard_registry();
    const auto mounted = UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check_true(bool(mounted));
    if (!mounted) return;
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("preview")}).set({
          {"width", "32px"},
          {"height", "16px"},
          {"transition", "image-tint-strength 100ms linear"},
      });
      return layer;
    }()));
    auto* image = box.get_by_id("preview");
    box.update();
    check_false(backend.image_tints.empty());
    require_color(backend.image_tints.back(), 0.75f, 1.0f, 0.75f);
    image->set_hover(true);
    box.update();
    box.update_time(50.0f);
    box.update();
    require_color(backend.image_tints.back(), 0.375f, 1.0f, 0.375f);
    const auto before = backend.image_tints.size();
    // No event, style change or another active track requests this frame.
    box.update_time(75.0f);
    box.update();
    check_greater(backend.image_tints.size(), before);
    require_color(backend.image_tints.back(), 0.0f, 1.0f, 0.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_any_active());

    image->set_hover(false);
    box.update();
    box.update_time(50.0f);
    box.update();
    require_color(backend.image_tints.back(), 0.375f, 1.0f, 0.375f);
    const auto reverse_before = backend.image_tints.size();
    box.update_time(75.0f);
    box.update();
    check_greater(backend.image_tints.size(), reverse_before);
    require_color(backend.image_tints.back(), 0.75f, 1.0f, 0.75f);
  }

  it("rejects native XML effect sources and capabilities before publication") {
    const auto registry = gUIkits::components::standard_registry();
    for (const auto* src : {"fixture.SVG", ""}) {
      RecordingRenderer backend;
      backend.tint_capable = true;
      Box box(&backend);
      const std::string xml = std::string("<ui name=\"Bad\"><image id=\"preview\" src=\"") +
          src + "\" native-paint=\"image-tint-strength-0\"/></ui>";
      const auto program = compile_ui_xml(xml);
      check_true(bool(program));
      if (!program) return;
      const auto result = UiDocumentInstantiator::instantiate(box, *program.program, registry);
      check_false(bool(result));
      check(result.error.code == UiDocumentErrorCode::UnsupportedNativePaintTarget);
      check_null(box.root());
      check_null(box.get_by_id("preview"));
      check_equal(box.owned_element_count(), std::size_t{0});
      check_equal(backend.begin_frame_calls, 0);
    }

    RecordingRenderer backend;
    Box box(&backend);
    const auto program = compile_ui_xml(R"xml(
      <ui name="Denied"><image id="preview" src="fixture.png"
      native-paint="image-tint-strength-0 hover:image-tint-strength-100"/></ui>
    )xml");
    check_true(bool(program));
    if (!program) return;
    const auto denied = UiDocumentInstantiator::instantiate(box, *program.program, registry);
    check_false(bool(denied));
    check(denied.error.code == UiDocumentErrorCode::UnsupportedNativePaintTarget);
    check_null(box.root());
    check_equal(box.owned_element_count(), std::size_t{0});
  }


  it("snapshots native ImageWidget tint and rejects unsupported replay") {
    RecordingRenderer backend;
    backend.tint_capable = true;
    Renderer renderer(&backend);
    Element element;
    element.set_layout_bounds(0.0f, 0.0f, 32.0f, 16.0f);
    ImageWidget image("fixture.png");
    auto& style = gUIkits::detail::ElementStyleAccess::edit(element);
    style.image_tint_strength = 0.5f;
    style.image_tint_color = {1.0f, 0.0f, 0.0f, 0.5f};
    RenderCommandList first(renderer.capabilities());
    first.begin_frame({100.0f, 100.0f, 1.0f});
    image.emit_render_commands(element, first);
    first.end_frame();
    style.image_tint_color = {0.0f, 1.0f, 0.0f, 1.0f};
    RenderCommandList second(renderer.capabilities());
    second.begin_frame({100.0f, 100.0f, 1.0f});
    image.emit_render_commands(element, second);
    second.end_frame();
    check(first.signature() != second.signature());
    first.replay(renderer);
    second.replay(renderer);
    check_equal(backend.image_tints.size(), std::size_t(2));
    require_color(backend.image_tints[0], 1.0f, 0.5f, 0.5f, 0.75f);
    require_color(backend.image_tints[1], 0.5f, 1.0f, 0.5f, 1.0f);

    RecordingRenderer unsupported;
    Renderer rejected(&unsupported);
    check_throws_as(first.replay(rejected), std::logic_error);
    check_equal(unsupported.begin_frame_calls, 0);
    RenderCommandList denied(rejected.capabilities());
    check_throws_as(image.emit_render_commands(element, denied), std::logic_error);
    check_true(denied.commands().empty());

    RenderCommandCache cache;
    check_throws_as(first.replay_retained(renderer, cache), std::logic_error);
    check_true(cache.empty());
    check_throws_as(second.draw_image_tinted("fixture.png", 0, 0, 1, 1,
        (Color{0, 0, std::numeric_limits<float>::quiet_NaN(), 1})), std::invalid_argument);

    RenderCommandList incompatible(renderer.capabilities());
    incompatible.begin_frame({100.0f, 100.0f, 1.0f});
    incompatible.set_blur(gUIkits::graphics::BlurFilter(2.0f));
    image.emit_render_commands(element, incompatible);
    incompatible.end_frame();
    const int before = backend.begin_frame_calls;
    check_throws_as(incompatible.replay(renderer), std::logic_error);
    check_equal(backend.begin_frame_calls, before);

    ImageWidget svg("fixture.svg");
    RenderCommandList svg_commands(renderer.capabilities());
    check_throws_as(svg.emit_render_commands(element, svg_commands), std::logic_error);
    check_true(svg_commands.commands().empty());
  }


  it("forwards frame state and primitive commands to the renderer") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList commands(renderer.capabilities());
    commands.begin_frame(RenderViewport{160.0f, 90.0f, 1.5f});
    commands.clear(gUIkits::graphics::Color{0.2f, 0.3f, 0.4f, 1.0f});
    commands.save();
    commands.set_transform(gUIkits::graphics::make_translation(2.0f, 3.0f));
    commands.translate(8.0f, 6.0f);
    commands.rotate(15.0f);
    commands.scale(2.0f, 3.0f);
    commands.set_global_alpha(0.75f);
    commands.clip_rect(0.0f, 0.0f, 40.0f, 30.0f);
    commands.reset_clip();
    commands.fill_path("M0 0 L4 0 Z",
                       Paint::solid(gUIkits::graphics::Color{0.3f, 0.4f, 0.5f, 1.0f}));
    commands.stroke_path("M1 1 L5 1",
                         Paint::solid(gUIkits::graphics::Color{0.4f, 0.5f, 0.6f, 1.0f}),
                         1.5f);
    gUIkits::graphics::Shadow shadow;
    shadow.offset_x = 1.0f;
    shadow.offset_y = 2.0f;
    shadow.blur = 3.0f;
    shadow.color = gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 0.5f};
    commands.set_shadow(shadow);
    commands.clear_shadow();
    commands.set_blur(gUIkits::graphics::BlurFilter(4.0f));
    commands.clear_blur();
    commands.draw_rect(1.0f, 2.0f, 20.0f, 10.0f, 3.0f,
                       Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                       Paint::none(), 0.0f);
    commands.draw_line(0.0f, 1.0f, 12.0f, 1.0f,
                       Paint::solid(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f}),
                       2.0f);
    commands.draw_circle(6.0f, 7.0f, 3.0f,
                         Paint::solid(gUIkits::graphics::Color{0.2f, 0.3f, 0.4f, 1.0f}),
                         Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                         1.25f);
    commands.draw_ellipse(7.0f, 8.0f, 4.0f, 2.0f,
                          Paint::solid(gUIkits::graphics::Color{0.3f, 0.4f, 0.5f, 1.0f}),
                          Paint::solid(gUIkits::graphics::Color{0.6f, 0.7f, 0.8f, 1.0f}),
                          1.5f);
    commands.draw_text("ok", 4.0f, 5.0f, "Arial", 12.0f, false,
                       gUIkits::graphics::Color{0.8f, 0.9f, 1.0f, 1.0f});
    commands.draw_image("image.png", 2.0f, 3.0f, 16.0f, 12.0f);
    commands.draw_svg("icon.svg", 3.0f, 4.0f, 10.0f, 8.0f);
    commands.draw_svg_data("<svg/>", 4.0f, 5.0f, 6.0f, 7.0f);
    commands.restore();
    commands.end_frame();

    commands.replay(renderer);

    check(commands.commands().size() == 26);
    check(backend.begin_frame_calls == 1);
    check(backend.clear_calls == 1);
    check(backend.end_frame_calls == 1);
    check(approx_eq(backend.frame_pixel_ratio, 1.5f));
    require_color(backend.clear_color, 0.2f, 0.3f, 0.4f);

    check(backend.clips.size() == 1);
    check(approx_eq(backend.clips[0].x, 8.0f));
    check(approx_eq(backend.clips[0].y, 6.0f));
    check(backend.reset_clip_calls == 1);

    check(backend.rotations.size() == 1);
    check(approx_eq(backend.rotations[0], 15.0f));
    check(backend.scales.size() == 1);
    check(approx_eq(backend.scales[0].first, 2.0f));
    check(approx_eq(backend.scales[0].second, 3.0f));
    check(backend.transforms.size() == 1);
    check(approx_eq(gUIkits::graphics::tx(backend.transforms[0]), 2.0f));
    check(approx_eq(gUIkits::graphics::ty(backend.transforms[0]), 3.0f));
    check(backend.alphas.size() == 1);
    check(approx_eq(backend.alphas[0], 0.75f));

    check(backend.fill_paths.size() == 1);
    check(backend.fill_paths[0].d == "M0 0 L4 0 Z");
    require_color(backend.fill_paths[0].color, 0.3f, 0.4f, 0.5f);
    check(backend.stroke_paths.size() == 1);
    check(backend.stroke_paths[0].d == "M1 1 L5 1");
    check(approx_eq(backend.stroke_paths[0].width, 1.5f));
    require_color(backend.stroke_paths[0].color, 0.4f, 0.5f, 0.6f);

    check(backend.shadows.size() == 1);
    check(approx_eq(backend.shadows[0].offset_x, 1.0f));
    check(approx_eq(backend.shadows[0].offset_y, 2.0f));
    check(approx_eq(backend.shadows[0].blur, 3.0f));
    check(backend.clear_shadow_calls == 1);
    check(backend.blurs.size() == 1);
    check(approx_eq(backend.blurs[0].radius, 4.0f));
    check(backend.clear_blur_calls == 1);

    check(backend.rects.size() == 1);
    check(approx_eq(backend.rects[0].x, 9.0f));
    check(approx_eq(backend.rects[0].y, 8.0f));
    require_color(backend.rects[0].fill_color, 0.5f, 0.6f, 0.7f);

    check(backend.lines.size() == 1);
    check(approx_eq(backend.lines[0].x1, 8.0f));
    check(approx_eq(backend.lines[0].y1, 7.0f));
    check(approx_eq(backend.lines[0].x2, 20.0f));
    check(approx_eq(backend.lines[0].y2, 7.0f));
    check(approx_eq(backend.lines[0].width, 2.0f));
    require_color(backend.lines[0].color, 0.1f, 0.2f, 0.3f);

    check(backend.circles.size() == 1);
    check(approx_eq(backend.circles[0].cx, 14.0f));
    check(approx_eq(backend.circles[0].cy, 13.0f));
    check(approx_eq(backend.circles[0].radius, 3.0f));
    check(approx_eq(backend.circles[0].stroke_width, 1.25f));
    require_color(backend.circles[0].fill_color, 0.2f, 0.3f, 0.4f);
    require_color(backend.circles[0].stroke_color, 0.5f, 0.6f, 0.7f);

    check(backend.ellipses.size() == 1);
    check(approx_eq(backend.ellipses[0].cx, 15.0f));
    check(approx_eq(backend.ellipses[0].cy, 14.0f));
    check(approx_eq(backend.ellipses[0].radius_x, 4.0f));
    check(approx_eq(backend.ellipses[0].radius_y, 2.0f));
    check(approx_eq(backend.ellipses[0].stroke_width, 1.5f));
    require_color(backend.ellipses[0].fill_color, 0.3f, 0.4f, 0.5f);
    require_color(backend.ellipses[0].stroke_color, 0.6f, 0.7f, 0.8f);

    check(backend.texts.size() == 1);
    check(backend.texts[0].text == "ok");
    check(approx_eq(backend.texts[0].x, 12.0f));
    check(approx_eq(backend.texts[0].y, 11.0f));
    require_color(backend.texts[0].color, 0.8f, 0.9f, 1.0f);

    check(backend.images.size() == 1);
    check(backend.images[0].src == "image.png");
    check(approx_eq(backend.images[0].x, 10.0f));
    check(approx_eq(backend.images[0].y, 9.0f));
    check(backend.svgs.size() == 1);
    check(backend.svgs[0].src == "icon.svg");
    check(approx_eq(backend.svgs[0].x, 11.0f));
    check(approx_eq(backend.svgs[0].y, 10.0f));
    check(backend.svg_data.size() == 1);
    check(backend.svg_data[0].src == "<svg/>");
    check(approx_eq(backend.svg_data[0].x, 12.0f));
    check(approx_eq(backend.svg_data[0].y, 11.0f));
  }

  it("drops no-op transform state commands") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList commands(renderer.capabilities());
    commands.translate(0.0f, 0.0f);
    commands.rotate(0.0f);
    commands.scale(1.0f, 1.0f);
    commands.draw_rect(0.0f, 0.0f, 8.0f, 8.0f, 0.0f,
                       Paint::solid(gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f}),
                       Paint::none(), 0.0f);

    commands.replay(renderer);

    check(commands.commands().size() == 1);
    check(backend.translations.empty());
    check(backend.rotations.empty());
    check(backend.scales.empty());
    check(backend.rects.size() == 1);
  }

  it("drops invisible and degenerate drawing commands before replay") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList commands(renderer.capabilities());
    commands.fill_path("", Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}));
    commands.fill_path("M0 0 L1 1", Paint::none());
    commands.fill_path("M0 0 L1 1",
                       Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 0.0f}));
    commands.stroke_path("M0 0 L1 1",
                         Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                         0.0f);
    commands.draw_rect(0.0f, 0.0f, 0.0f, 10.0f, 0.0f,
                       Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                       Paint::none(), 0.0f);
    commands.draw_rect(0.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                       Paint::none(), Paint::none(), 0.0f);
    commands.draw_line(1.0f, 1.0f, 1.0f, 1.0f,
                       Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                       1.0f);
    commands.draw_circle(0.0f, 0.0f, 0.0f,
                         Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                         Paint::none(), 0.0f);
    commands.draw_ellipse(0.0f, 0.0f, 4.0f, 0.0f,
                          Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                          Paint::none(), 0.0f);
    commands.draw_text("", 0.0f, 0.0f, "Arial", 12.0f, false,
                       gUIkits::graphics::Color{1.0f, 1.0f, 1.0f, 1.0f});
    commands.draw_text("hidden", 0.0f, 0.0f, "Arial", 12.0f, false,
                       gUIkits::graphics::Color{1.0f, 1.0f, 1.0f, 0.0f});
    commands.draw_image("", 0.0f, 0.0f, 10.0f, 10.0f);
    commands.draw_svg("icon.svg", 0.0f, 0.0f, 0.0f, 10.0f);
    commands.draw_svg_data("<svg/>", 0.0f, 0.0f, 10.0f, 0.0f);

    commands.draw_rect(0.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                       Paint::solid(gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f}),
                       Paint::none(), 0.0f);
    commands.draw_text("ok", 0.0f, 0.0f, "Arial", 12.0f, false,
                       gUIkits::graphics::Color{1.0f, 1.0f, 1.0f, 1.0f});

    commands.replay(renderer);

    check(commands.commands().size() == 2);
    check(backend.rects.size() == 1);
    check(backend.texts.size() == 1);
    check(backend.fill_paths.empty());
    check(backend.stroke_paths.empty());
    check(backend.lines.empty());
    check(backend.circles.empty());
    check(backend.ellipses.empty());
    check(backend.images.empty());
    check(backend.svgs.empty());
    check(backend.svg_data.empty());
  }

  it("composes set_transform with a command-list transform prefix") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList commands(
        gUIkits::graphics::RendererCapabilities{},
        gUIkits::graphics::make_translation(20.0f, 30.0f));
    commands.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    commands.save();
    commands.translate(5.0f, 6.0f);
    commands.set_transform(gUIkits::graphics::make_translation(2.0f, 3.0f));
    commands.draw_rect(1.0f, 2.0f, 10.0f, 8.0f, 0.0f,
                       Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                       Paint::none(), 0.0f);
    commands.restore();
    commands.end_frame();

    commands.replay(renderer);

    check(backend.transforms.size() == 1);
    check(approx_eq(gUIkits::graphics::tx(backend.transforms[0]), 22.0f));
    check(approx_eq(gUIkits::graphics::ty(backend.transforms[0]), 33.0f));
    check(backend.rects.size() == 1);
    check(approx_eq(backend.rects[0].x, 6.0f));
    check(approx_eq(backend.rects[0].y, 8.0f));
  }

  it("scopes nested transform prefixes for embedded command emitters") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{},
                               gUIkits::graphics::make_translation(10.0f, 20.0f));
    commands.push_transform_prefix(gUIkits::graphics::make_translation(3.0f, 4.0f));
    commands.set_transform(gUIkits::graphics::make_translation(1.0f, 2.0f));
    commands.pop_transform_prefix();
    commands.set_transform(gUIkits::graphics::make_translation(5.0f, 6.0f));

    commands.replay(renderer);

    check(backend.transforms.size() == 2);
    if (backend.transforms.size() == 2) {
      check(approx_eq(gUIkits::graphics::tx(backend.transforms[0]), 14.0f));
      check(approx_eq(gUIkits::graphics::ty(backend.transforms[0]), 26.0f));
      check(approx_eq(gUIkits::graphics::tx(backend.transforms[1]), 15.0f));
      check(approx_eq(gUIkits::graphics::ty(backend.transforms[1]), 26.0f));
    }
  }

  it("can be reset and reused") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{},
                               gUIkits::graphics::make_translation(7.0f, 8.0f));
    commands.clear(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f});
    commands.push_transform_prefix(gUIkits::graphics::make_translation(30.0f, 40.0f));
    check(commands.commands().size() == 1);

    commands.reset();
    check(commands.commands().empty());

    commands.set_transform(gUIkits::graphics::make_translation(1.0f, 2.0f));
    commands.end_frame();
    check(commands.commands().size() == 2);
    commands.replay(renderer);

    check(backend.transforms.size() == 1);
    if (backend.transforms.size() == 1) {
      check(approx_eq(gUIkits::graphics::tx(backend.transforms[0]), 8.0f));
      check(approx_eq(gUIkits::graphics::ty(backend.transforms[0]), 10.0f));
    }
  }

  it("produces stable signatures for identical command streams") {
    RecordingRenderer backend;
    Renderer renderer(&backend);

    RenderCommandList first(renderer.capabilities());
    first.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    first.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    first.draw_rect(1.0f, 2.0f, 20.0f, 10.0f, 3.0f,
                    Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                    Paint::none(), 0.0f);
    first.end_frame();

    RenderCommandList second(renderer.capabilities());
    second.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    second.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    second.draw_rect(1.0f, 2.0f, 20.0f, 10.0f, 3.0f,
                     Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                     Paint::none(), 0.0f);
    second.end_frame();

    RenderCommandList changed(renderer.capabilities());
    changed.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    changed.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    changed.draw_rect(1.0f, 2.0f, 21.0f, 10.0f, 3.0f,
                      Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                      Paint::none(), 0.0f);
    changed.end_frame();

    check(first.signature() == second.signature());
    check(first.signature() != changed.signature());
  }

  it("reuses retained command handles across identical content") {
    RecordingRenderer backend;
    backend.retained_capable = true;
    Renderer renderer(&backend);
    RenderCommandCache cache;

    RenderCommandList first(renderer.capabilities());
    first.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    first.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    first.set_transform(gUIkits::graphics::make_translation(0.0f, 0.0f));
    first.draw_rect(1.0f, 2.0f, 20.0f, 10.0f, 3.0f,
                    Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                    Paint::none(), 0.0f);
    first.draw_text("ok", 4.0f, 5.0f, "Arial", 12.0f, false,
                    gUIkits::graphics::Color{0.8f, 0.9f, 1.0f, 1.0f});
    first.end_frame();
    first.replay_retained(renderer, cache);

    check(backend.pushed_handles.size() == 2);
    check(backend.updated_handles.empty());
    check(backend.removed_handles.empty());

    first.replay_retained(renderer, cache);

    check(backend.pushed_handles.size() == 2);
    check(backend.updated_handles.empty());
    check(backend.removed_handles.empty());

    RenderCommandList moved(renderer.capabilities());
    moved.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    moved.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    moved.set_transform(gUIkits::graphics::make_translation(10.0f, 0.0f));
    moved.draw_rect(1.0f, 2.0f, 20.0f, 10.0f, 3.0f,
                    Paint::solid(gUIkits::graphics::Color{0.5f, 0.6f, 0.7f, 1.0f}),
                    Paint::none(), 0.0f);
    moved.draw_text("ok", 4.0f, 5.0f, "Arial", 12.0f, false,
                    gUIkits::graphics::Color{0.8f, 0.9f, 1.0f, 1.0f});
    moved.end_frame();
    moved.replay_retained(renderer, cache);

    check(backend.pushed_handles.size() == 2);
    check(backend.updated_handles.size() == 2);
    check(backend.removed_handles.empty());
    if (backend.updated_transforms.size() == 2) {
      check(approx_eq(gUIkits::graphics::tx(backend.updated_transforms[0]), 10.0f));
      check(approx_eq(gUIkits::graphics::tx(backend.updated_transforms[1]), 14.0f));
    }
  }

  it("rebuilds only the changed retained slot when command count is stable") {
    RecordingRenderer backend;
    backend.retained_capable = true;
    Renderer renderer(&backend);
    RenderCommandCache cache;

    RenderCommandList first(renderer.capabilities());
    first.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    first.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    first.draw_rect(0.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                    Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                    Paint::none(), 0.0f);
    first.draw_rect(20.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                    Paint::solid(gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f}),
                    Paint::none(), 0.0f);
    first.draw_rect(40.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                    Paint::solid(gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f}),
                    Paint::none(), 0.0f);
    first.end_frame();
    first.replay_retained(renderer, cache);

    check(backend.pushed_handles.size() == 3);
    if (backend.pushed_handles.size() != 3) {
      return;
    }
    const auto first_handle = backend.pushed_handles[0];
    const auto changed_handle = backend.pushed_handles[1];
    const auto suffix_handle = backend.pushed_handles[2];

    RenderCommandList changed(renderer.capabilities());
    changed.begin_frame(RenderViewport{160.0f, 90.0f, 1.0f});
    changed.clear(gUIkits::graphics::Color{0.1f, 0.2f, 0.3f, 1.0f});
    changed.draw_rect(0.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                      Paint::solid(gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}),
                      Paint::none(), 0.0f);
    changed.draw_rect(20.0f, 0.0f, 12.0f, 10.0f, 0.0f,
                      Paint::solid(gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f}),
                      Paint::none(), 0.0f);
    changed.draw_rect(40.0f, 0.0f, 10.0f, 10.0f, 0.0f,
                      Paint::solid(gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f}),
                      Paint::none(), 0.0f);
    changed.end_frame();
    changed.replay_retained(renderer, cache);

    check(backend.pushed_handles.size() == 4);
    check(backend.removed_handles.size() == 1);
    check(backend.updated_handles.empty());
    if (backend.removed_handles.size() == 1) {
      check(backend.removed_handles[0] == changed_handle);
    }
    check(backend.insertion_anchors.size() == 1);
    if (backend.insertion_anchors.size() == 1) {
      check(backend.insertion_anchors[0] == suffix_handle);
    }
    check(std::find(backend.removed_handles.begin(),
                    backend.removed_handles.end(),
                    first_handle) == backend.removed_handles.end());
    check(std::find(backend.removed_handles.begin(),
                    backend.removed_handles.end(),
                    suffix_handle) == backend.removed_handles.end());
  }
}
