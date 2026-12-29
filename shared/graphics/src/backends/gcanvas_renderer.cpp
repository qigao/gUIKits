#include <graphics/gcanvas.h>
#include <graphics/detail/grapheme.h>
#include <graphics/render_value_validation.h>
#include "font_family.h"

#include <gcanvas/context.hpp>
#include <gcanvas/svg.hpp>

#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && __has_include(<gcanvas/backends/vulkan_damage.hpp>)
  #include <gcanvas/backends/vulkan_damage.hpp>
  #define GUIKITS_VULKAN_FRAME_DAMAGE 1
#endif

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
  #include <gcanvas/shader_assets.hpp>
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gUIkits::graphics::gcanvas {
namespace {

constexpr float kTransformEpsilon = 1.0e-5f;
constexpr std::size_t kMaxClipVertices = 64U;

float clamp01(float value) { return (std::max)(0.0f, (std::min)(1.0f, value)); }

::gcanvas::color to_color(const Color &color, float alpha) {
  return ::gcanvas::color(clamp01(color.r), clamp01(color.g), clamp01(color.b),
                          clamp01(color.a * alpha));
}

::gcanvas::Transform to_transform(const Transform &transform) {
  return ::gcanvas::Transform{transform.data[0], transform.data[3], transform.data[1],
                              transform.data[4], transform.data[2], transform.data[5]};
}

std::vector<::gcanvas::ColorStop> to_stops(const std::vector<ColorStop> &stops, float alpha) {
  std::vector<::gcanvas::ColorStop> result;
  result.reserve(stops.size());
  for (const ColorStop &stop : stops) {
    result.push_back({stop.offset, to_color(stop.color, alpha)});
  }
  return result;
}

::gcanvas::Paint to_paint(const Paint &paint, float alpha) {
  switch (paint.type) {
  case Paint::Type::None:
    return ::gcanvas::Paint::none();
  case Paint::Type::Solid:
    return ::gcanvas::Paint::solid(to_color(paint.color, alpha));
  case Paint::Type::Linear:
    return ::gcanvas::Paint::linear_gradient(paint.linear.x1 * 100.0f, paint.linear.y1 * 100.0f,
                                             paint.linear.x2 * 100.0f, paint.linear.y2 * 100.0f,
                                             to_stops(paint.linear.stops, alpha));
  case Paint::Type::Radial:
    return ::gcanvas::Paint::radial_gradient(paint.radial.cx * 100.0f, paint.radial.cy * 100.0f,
                                             0.0f, paint.radial.radius * 100.0f,
                                             to_stops(paint.radial.stops, alpha));
  }
  throw std::logic_error("invalid Flex paint type");
}

bool nearly_equal(float lhs, float rhs) { return std::fabs(lhs - rhs) <= kTransformEpsilon; }

bool axis_aligned(const Transform &transform) {
  return nearly_equal(transform.data[1], 0.0f) && nearly_equal(transform.data[3], 0.0f) &&
         nearly_equal(transform.data[6], 0.0f) && nearly_equal(transform.data[7], 0.0f) &&
         nearly_equal(transform.data[8], 1.0f);
}

bool has_uniform_scale(const Transform &transform) {
  return axis_aligned(transform) &&
         nearly_equal(std::fabs(transform.data[0]), std::fabs(transform.data[4]));
}

::gcanvas::Path rectangle_path(float x, float y, float w, float h, float radius) {
  ::gcanvas::Path path;
  if (radius > 0.0f)
    path.rounded_rect(x, y, w, h, radius);
  else
    path.rect(x, y, w, h);
  return path;
}

::gcanvas::Path ellipse_path(float cx, float cy, float rx, float ry) {
  ::gcanvas::Path path;
  path.ellipse(cx, cy, rx, ry);
  return path;
}

::gcanvas::Path segment_path(float x1, float y1, float x2, float y2) {
  ::gcanvas::Path path;
  path.move_to(x1, y1).line_to(x2, y2);
  return path;
}

double cross_d(const Vec2 &first, const Vec2 &second, const Vec2 &point) {
  return (static_cast<double>(second.x) - static_cast<double>(first.x)) *
             (static_cast<double>(point.y) - static_cast<double>(first.y)) -
         (static_cast<double>(second.y) - static_cast<double>(first.y)) *
             (static_cast<double>(point.x) - static_cast<double>(first.x));
}

double signed_area_d(const std::vector<Vec2> &polygon) {
  double twice_area = 0.0;
  for (std::size_t index = 0; index < polygon.size(); ++index) {
    const Vec2 &current = polygon[index];
    const Vec2 &next = polygon[(index + 1U) % polygon.size()];
    twice_area += static_cast<double>(current.x) * static_cast<double>(next.y) -
                  static_cast<double>(current.y) * static_cast<double>(next.x);
  }
  return twice_area * 0.5;
}

float signed_area(const std::vector<Vec2> &polygon) {
  return static_cast<float>(signed_area_d(polygon));
}

bool try_extract_axis_aligned_rect(const std::vector<Vec2> &polygon, float &left, float &top,
                                   float &right, float &bottom) {
  if (polygon.size() < 3U) {
    return false;
  }
  left = polygon.front().x;
  top = polygon.front().y;
  right = left;
  bottom = top;
  for (std::size_t index = 0; index < polygon.size(); ++index) {
    const Vec2 &current = polygon[index];
    const Vec2 &next = polygon[(index + 1U) % polygon.size()];
    if (!nearly_equal(current.x, next.x) && !nearly_equal(current.y, next.y)) {
      return false;
    }
    left = (std::min)(left, current.x);
    top = (std::min)(top, current.y);
    right = (std::max)(right, current.x);
    bottom = (std::max)(bottom, current.y);
  }
  return (right - left) > kTransformEpsilon && (bottom - top) > kTransformEpsilon;
}

std::vector<Vec2> sanitize_convex_polygon(std::vector<Vec2> polygon) {
  constexpr double kVertexMergeEps = 1.0e-3;
  // 1. Remove consecutive duplicate / near-duplicate vertices
  auto dedup = [&]() {
    std::vector<Vec2> cleaned;
    cleaned.reserve(polygon.size());
    for (const Vec2 &pt : polygon) {
      if (!std::isfinite(pt.x) || !std::isfinite(pt.y)) {
        continue;
      }
      if (!cleaned.empty() &&
          std::hypot(static_cast<double>(pt.x) - static_cast<double>(cleaned.back().x),
                     static_cast<double>(pt.y) - static_cast<double>(cleaned.back().y)) <=
              kVertexMergeEps) {
        continue;
      }
      cleaned.push_back(pt);
    }
    while (cleaned.size() >= 2U &&
           std::hypot(static_cast<double>(cleaned.front().x) - static_cast<double>(cleaned.back().x),
                      static_cast<double>(cleaned.front().y) - static_cast<double>(cleaned.back().y)) <=
               kVertexMergeEps) {
      cleaned.pop_back();
    }
    polygon.swap(cleaned);
  };

  dedup();
  if (polygon.size() < 3U) {
    return {};
  }
  const double area = signed_area_d(polygon);
  if (!std::isfinite(area) || std::fabs(area) <= 1.0e-3) {
    return {};
  }
  if (area < 0.0) {
    std::reverse(polygon.begin(), polygon.end());
  }

  // 2. Iteratively remove collinear or floating-point-jitter reflex vertices so
  // every consecutive triple has a strictly positive float cross product.
  bool changed = true;
  while (changed && polygon.size() >= 3U) {
    changed = false;
    std::vector<Vec2> next_poly;
    next_poly.reserve(polygon.size());
    const std::size_t n = polygon.size();
    for (std::size_t i = 0; i < n; ++i) {
      const Vec2 &prev = polygon[(i + n - 1U) % n];
      const Vec2 &cur = polygon[i];
      const Vec2 &next = polygon[(i + 1U) % n];
      const double e1 = std::hypot(static_cast<double>(cur.x) - static_cast<double>(prev.x),
                                   static_cast<double>(cur.y) - static_cast<double>(prev.y));
      const double e2 = std::hypot(static_cast<double>(next.x) - static_cast<double>(cur.x),
                                   static_cast<double>(next.y) - static_cast<double>(cur.y));
      const double turn_d = cross_d(prev, cur, next);
      const float turn_f = (cur.x - prev.x) * (next.y - cur.y) - (cur.y - prev.y) * (next.x - cur.x);
      const double eps = (std::max)(1.0e-4, e1 * e2 * 1.0e-5);
      if (e1 <= kVertexMergeEps || e2 <= kVertexMergeEps || turn_d <= eps || turn_f <= 0.0f) {
        changed = true;
        continue;
      }
      next_poly.push_back(cur);
    }
    polygon.swap(next_poly);
    if (changed) {
      dedup();
    }
  }
  if (polygon.size() < 3U || std::fabs(signed_area_d(polygon)) <= 1.0e-3) {
    return {};
  }
  return polygon;
}

Vec2 line_intersection(const Vec2 &start, const Vec2 &end, const Vec2 &clip_start,
                       const Vec2 &clip_end) {
  const double start_distance = cross_d(clip_start, clip_end, start);
  const double end_distance = cross_d(clip_start, clip_end, end);
  const double denominator = start_distance - end_distance;
  if (std::fabs(denominator) <= 1.0e-12) {
    return end;
  }
  const double amount = std::clamp(start_distance / denominator, 0.0, 1.0);
  return {static_cast<float>(static_cast<double>(start.x) +
                             (static_cast<double>(end.x) - static_cast<double>(start.x)) * amount),
          static_cast<float>(static_cast<double>(start.y) +
                             (static_cast<double>(end.y) - static_cast<double>(start.y)) * amount)};
}

// Sutherland-Hodgman intersection with bounded transient storage.
std::vector<Vec2> intersect_with_convex_polygon(const std::vector<Vec2> &subject,
                                             const std::vector<Vec2> &clip) {
  if (subject.empty() || clip.size() < 3U) {
    return {};
  }
  // Exact fast path when both polygons are axis-aligned rectangles:
  // avoids floating-point micro-slivers on coincident / DPI-scaled nested clip rects.
  float l1 = 0.0f, t1 = 0.0f, r1 = 0.0f, b1 = 0.0f;
  float l2 = 0.0f, t2 = 0.0f, r2 = 0.0f, b2 = 0.0f;
  if (try_extract_axis_aligned_rect(subject, l1, t1, r1, b1) &&
      try_extract_axis_aligned_rect(clip, l2, t2, r2, b2)) {
    const float l = (std::max)(l1, l2);
    const float t = (std::max)(t1, t2);
    const float r = (std::min)(r1, r2);
    const float b = (std::min)(b1, b2);
    if (r - l <= kTransformEpsilon || b - t <= kTransformEpsilon) {
      return {};
    }
    return {{l, t}, {r, t}, {r, b}, {l, b}};
  }

  const double orientation = signed_area_d(clip);
  if (!std::isfinite(orientation) || std::fabs(orientation) <= 1.0e-6) {
    return {};
  }
  const double orient_sign = orientation >= 0.0 ? 1.0 : -1.0;

  std::vector<Vec2> input = subject;
  std::vector<Vec2> output;
  input.reserve(kMaxClipVertices);
  output.reserve(kMaxClipVertices);
  for (std::size_t edge = 0; edge < clip.size(); ++edge) {
    output.clear();
    if (input.empty()) {
      break;
    }
    const Vec2 &clip_start = clip[edge];
    const Vec2 &clip_end = clip[(edge + 1U) % clip.size()];
    const double edge_len = std::hypot(static_cast<double>(clip_end.x) - static_cast<double>(clip_start.x),
                                       static_cast<double>(clip_end.y) - static_cast<double>(clip_start.y));
    if (edge_len <= 1.0e-7) {
      continue;
    }
    const double dist_eps = 1.0e-4 * edge_len;
    Vec2 start = input.back();
    bool start_inside = cross_d(clip_start, clip_end, start) * orient_sign >= -dist_eps;
    for (const Vec2 &end : input) {
      const bool end_inside = cross_d(clip_start, clip_end, end) * orient_sign >= -dist_eps;
      if (start_inside != end_inside) {
        output.push_back(line_intersection(start, end, clip_start, clip_end));
      }
      if (end_inside) {
        output.push_back(end);
      }
      if (output.size() > kMaxClipVertices) {
        throw std::length_error("gCanvas renderer clip vertex limit reached");
      }
      start = end;
      start_inside = end_inside;
    }
    input.swap(output);
  }
  return sanitize_convex_polygon(std::move(input));
}

[[noreturn]] void unsupported(const char *operation) {
  throw std::logic_error(std::string("gCanvas renderer does not support ") + operation);
}

class GCanvasRenderer final : public Renderer, public IncrementalRenderer {
public:
  explicit GCanvasRenderer(::gcanvas::Context &context) : context_(context) {}

  std::array<Color, 9> image_palette(const std::string &src) {
    if (frame_active_)
      throw std::logic_error("image palette requires an idle renderer");
    if (src.empty())
      throw std::invalid_argument("image palette requires a source");
    const auto &image = raster_image(src);
    const auto &pixels = image.pixels();
    const int w = image.get_width(), h = image.get_height();
    if (w <= 0 || h <= 0 || image.get_channels() != 4 ||
        pixels.size() / 4 / static_cast<std::size_t>(w) != static_cast<std::size_t>(h))
      throw std::logic_error("image palette requires retained RGBA pixels");

    // Bound sampling work even for large photographs. Extend subpixel cells
    // to the nearest pixel so one- and two-pixel sources remain defined.
    std::array<Color, 9> result{};
    for (int i = 0; i < 9; ++i) {
      const int col = i % 3, row = i / 3;
      const int nx = std::clamp(w / 3, 1, 32), ny = std::clamp(h / 3, 1, 32);
      unsigned r = 0, g = 0, b = 0, a = 0;
      for (int y = 0; y < ny; ++y) {
        const int iy = int((row + (y + .5) / ny) * h / 3);
        for (int x = 0; x < nx; ++x) {
          const int ix = int((col + (x + .5) / nx) * w / 3);
          const auto *p = pixels.data() + (static_cast<std::size_t>(iy) * w + ix) * 4;
          r += p[0] * p[3];
          g += p[1] * p[3];
          b += p[2] * p[3];
          a += p[3];
        }
      }
      const float scale = a ? 1.f / (255.f * a) : 0.f;
      result[i] = {r * scale, g * scale, b * scale, a / (255.f * nx * ny)};
    }
    return result;
  }

  void update_rgba_image(const std::string &name, int width, int height, const std::uint8_t *pixels,
                         std::size_t bytes) {
    if (frame_active_ || name.empty() || width <= 0 || height <= 0 || pixels == nullptr) {
      throw std::invalid_argument("Invalid gCanvas RGBA image upload");
    }
    auto found = images_.find(name);
    if (found == images_.end()) {
      auto &image = context_.create_image(width, height, 4, pixels, bytes);
      images_.emplace(name, &image);
      return;
    }
    auto &image = *found->second;
    if (image.get_width() != width || image.get_height() != height || image.get_channels() != 4) {
      throw std::invalid_argument("gCanvas RGBA image dimensions changed");
    }
    image.update_data(pixels, bytes);
  }

  void begin_frame(float width, float height, float pixel_ratio) override {
    if (frame_active_) {
      throw std::logic_error("gCanvas renderer frame is already active");
    }
    if (!std::isfinite(width) || !std::isfinite(height) || !std::isfinite(pixel_ratio) ||
        width <= 0.0f || height <= 0.0f || pixel_ratio <= 0.0f) {
      throw std::invalid_argument("gCanvas renderer frame dimensions must be positive");
    }
    if (!nearly_equal(width, static_cast<float>(context_.metrics().width)) ||
               !nearly_equal(height, static_cast<float>(context_.metrics().height))) {
      throw std::invalid_argument(
          "Flex frame dimensions must match the borrowed gCanvas logical metrics");
    }

    width_ = width;
    height_ = height;
    state_ = State{};
    state_stack_.clear();
    layer_floors_.clear();
    context_.remove_rect_mask();
    frame_active_ = true;
  }

  void end_frame() override { finish_frame(nullptr); }

  DamageResult end_frame_with_damage(const FrameDamage& damage) override {
    return finish_frame(&damage);
  }

  DamageResult finish_frame(const FrameDamage* damage) {
    require_frame();
    if (!layer_floors_.empty())
      throw std::logic_error("cannot submit an unbalanced gCanvas layer scope");
    context_.remove_rect_mask();
#if defined(GUIKITS_VULKAN_FRAME_DAMAGE)
    if (damage) {
      using Outcome = ::gcanvas::vulkan::DamageResult;
      ::gcanvas::vulkan::FrameDamage patch{damage->x, damage->y, damage->width, damage->height, damage->scroll_y};
#if defined(GCANVAS_VULKAN_DAMAGE_FIXED_RIGHT)
      patch.fixed_right = damage->fixed_right;
#else
      if (damage->fixed_right) patch.scroll_y = 0;
#endif
      const auto outcome = ::gcanvas::vulkan::draw_incremental_frame(context_, patch);
      frame_active_ = false;
      if (outcome == Outcome::Partial) return DamageResult::Partial;
      if (outcome == Outcome::Baseline) return DamageResult::Baseline;
      return DamageResult::Direct;
    }
#else
    (void)damage;
#endif
    context_.draw_frame();
    frame_active_ = false;
    return DamageResult::Direct;
  }

  void set_retained_mode(bool enabled) override {
    if (enabled) {
      unsupported("retained mode");
    }
    retained_mode_ = false;
  }

  void save() override {
    require_frame();
    state_stack_.push_back(state_);
  }

  void restore() override {
    require_frame();
    if (state_stack_.empty() ||
        (!layer_floors_.empty() && state_stack_.size() == layer_floors_.back())) {
      throw std::logic_error("gCanvas renderer state stack underflow across layer boundary");
    }
    const auto &saved = state_stack_.back();
    const bool clip_changed = state_.clip_active != saved.clip_active ||
                              !same_clip(state_.clip, saved.clip);
    state_ = std::move(state_stack_.back());
    state_stack_.pop_back();
    if (clip_changed)
      apply_clip();
  }

  void reset() override {
    require_frame();
    state_ = State{};
    apply_clip();
  }

  void set_transform(const Transform &transform) override {
    require_frame();
    if (!nearly_equal(transform.data[6], 0.0f) || !nearly_equal(transform.data[7], 0.0f) ||
        !nearly_equal(transform.data[8], 1.0f)) {
      throw std::invalid_argument("gCanvas renderer requires an affine transform");
    }
    state_.transform = transform;
  }

  void translate(float x, float y) override {
    require_frame();
    state_.transform = state_.transform * make_translation(x, y);
  }

  void rotate(float degrees) override {
    require_frame();
    if (!std::isfinite(degrees)) {
      throw std::invalid_argument("gCanvas renderer rotation must be finite");
    }
    state_.transform = state_.transform * create_transform(0, 0, degrees, 1, 1);
  }

  void scale(float sx, float sy) override {
    require_frame();
    if (!std::isfinite(sx) || !std::isfinite(sy) || nearly_equal(sx, 0.0f) ||
        nearly_equal(sy, 0.0f)) {
      throw std::invalid_argument("gCanvas renderer scale must be finite and non-zero");
    }
    state_.transform = state_.transform * make_scale(sx, sy);
  }

  void clip_rect(float x, float y, float w, float h) override {
    require_frame();
    require_non_negative_size(w, h, "clip rectangle");
    if (!std::isfinite(x) || !std::isfinite(y)) {
      throw std::invalid_argument("gCanvas clip rectangle position must be finite");
    }
    auto clip = transformed_clip_quad(x, y, w, h);
    if (state_.clip_active) {
      clip = intersect_with_convex_polygon(state_.clip, clip);
    } else {
      float l = 0.0f, t = 0.0f, r = 0.0f, b = 0.0f;
      if (try_extract_axis_aligned_rect(clip, l, t, r, b)) {
        clip = {{l, t}, {r, t}, {r, b}, {l, b}};
      } else {
        clip = sanitize_convex_polygon(std::move(clip));
      }
    }
    set_clip(std::move(clip));
  }

  void clip_rounded_rect(float x, float y, float w, float h, float radius,
                         bool continuous) override {
    require_frame();
    require_non_negative_size(w, h, "rounded clip");
    if (!std::isfinite(radius) || radius < 0 || !std::isfinite(x) || !std::isfinite(y))
      throw std::invalid_argument("invalid rounded clip geometry");
    const float r = (std::min)({radius, w * .5f, h * .5f});
    if (r == 0) return clip_rect(x, y, w, h);

    // Sample a quadrant once and rotate it. For the continuous contour
    // x^3 + y^3 = 1 gives zero curvature where each arc meets a straight edge.
    constexpr int steps = 10;
    std::vector<Vec2> contour(4 * (steps + 1));
    for (int i = 0; i <= steps; ++i) {
      const double theta = 1.5707963267948966 * i / steps;
      auto component = [&](double v) {
        return r * static_cast<float>(continuous ? std::cbrt(v * v) : v);
      };
      const float a = component(std::cos(theta)), b = component(std::sin(theta));
      const Vec2 points[] = {{x+w-r+a, y+h-r+b}, {x+r-b, y+h-r+a},
                             {x+r-a, y+r-b}, {x+w-r+b, y+r-a}};
      for (int j = 0; j < 4; ++j) {
        const auto p = state_.transform * points[j];
        if (!std::isfinite(p.x) || !std::isfinite(p.y))
          throw std::invalid_argument("rounded clip transform overflow");
        contour[j * (steps + 1) + i] = p;
      }
    }
    contour = sanitize_convex_polygon(std::move(contour));
    if (state_.clip_active)
      contour = intersect_with_convex_polygon(state_.clip, contour);
    set_clip(std::move(contour));
  }

  void reset_clip() override {
    require_frame();
    state_.clip.clear();
    state_.clip_active = false;
    apply_clip();
  }

  void set_global_alpha(float alpha) override {
    require_frame();
    if (!std::isfinite(alpha)) {
      throw std::invalid_argument("gCanvas renderer alpha must be finite");
    }
    const float base = state_stack_.empty() ? 1.0f : state_stack_.back().alpha;
    state_.alpha = clamp01(base * alpha);
  }

  struct PhysicalGaussian {
    int radius;
    double sigma;
  };

  // Post-transform surface pixels, not Element-local transform scale.
  PhysicalGaussian physical_gaussian(float logical_radius) const {
    if (!std::isfinite(logical_radius) || logical_radius <= 0.0f || logical_radius > 8.0f)
      throw std::invalid_argument("group blur logical radius outside (0,8]");
    const auto &m = context_.metrics();
    if (m.scale_x != m.scale_y)
      throw std::invalid_argument("isotropic group blur requires uniform surface scale");
    const double scale = static_cast<double>(m.scale_x) * static_cast<double>(m.dpi_scale);
    const double physical = static_cast<double>(logical_radius) * scale;
    if (!std::isfinite(physical) || physical <= 0.0 || physical > 8.0)
      throw std::invalid_argument("group blur physical radius outside (0,8]");
    return {static_cast<int>(std::ceil(physical)), (std::max)(0.25, physical * 0.5)};
  }

  void validate_layer_plan(float width, float height, float pixel_ratio, std::size_t depth,
                           std::size_t count, std::size_t filters, std::size_t variable_filters,
                           float max_logical_blur) const override {
    const auto limits = context_.layer_limits();
    if (filters != 0 && !capabilities().gaussian_layers)
      unsupported("Gaussian5 layers");
    if (variable_filters != 0 && !capabilities().variable_gaussian_layers)
      unsupported("variable Gaussian layers");
    if (!capabilities().isolated_layers)
      unsupported("isolated layers");
    if (!std::isfinite(width) || !std::isfinite(height) || !std::isfinite(pixel_ratio) ||
        width <= 0.0f || height <= 0.0f || pixel_ratio <= 0.0f || depth == 0 || count < depth ||
        filters > count || variable_filters > count - filters ||
        (variable_filters == 0 && max_logical_blur != 0.0f))
      throw std::invalid_argument("invalid isolated layer frame plan");
    if (variable_filters != 0)
      static_cast<void>(physical_gaussian(max_logical_blur));
    if (depth > limits.max_depth || count > limits.max_count)
      throw std::length_error("isolated layer depth/count budget exceeded");
    int w = context_.get_width(), h = context_.get_height();
    if (!nearly_equal(width, static_cast<float>(context_.metrics().width)) ||
               !nearly_equal(height, static_cast<float>(context_.metrics().height))) {
      throw std::invalid_argument("isolated layer plan must match borrowed logical metrics");
    }
    if (w <= 0 || h <= 0)
      throw std::logic_error("isolated layer requires a nonempty physical target");
    const auto sw = static_cast<std::size_t>(w), sh = static_cast<std::size_t>(h);
    if (sw > limits.max_pixels / sh)
      throw std::length_error("isolated layer target pixel budget exceeded");
    const auto pixels = sw * sh;
    // A proposed owned GL extent change retires the old pool.
    const bool same_extent = w == context_.get_width() && h == context_.get_height();
    const auto retained_depth = same_extent ? limits.retained_depth : 0U;
    const auto scratch =
        (filters != 0 || variable_filters != 0 || (same_extent && limits.retained_scratch != 0))
            ? 1U
            : 0U;
    const auto targets = (std::max)(depth, retained_depth) + scratch;
    const auto work = limits.max_work_pixels / pixels;
    if (targets > limits.max_pixels / pixels / limits.frame_slots || count > work ||
        filters > (work - count) / 2U || variable_filters > (work - count - 2U * filters) / 36U)
      throw std::length_error("isolated layer aggregate/work pixel budget exceeded");
  }

  std::optional<LocalLayerSelection>
  select_local_gaussian_layer(float width, float height, float pixel_ratio, float opacity,
                              bool gaussian5, float radius,
                              const LocalLayerSource &source) const override {
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    const auto projection = local_projection();
    if (!projection)
      return std::nullopt;
    const auto &m = projection->metrics;
    if (!std::isfinite(width) || !std::isfinite(height) || !std::isfinite(pixel_ratio) ||
        width <= 0 || height <= 0 || pixel_ratio <= 0 ||
        !nearly_equal(width, static_cast<float>(m.width)) ||
        !nearly_equal(height, static_cast<float>(m.height)))
      throw std::invalid_argument("Local effect frame must match borrowed logical metrics");
    const int w = projection->w, h = projection->h;
    const float scale = projection->scale;
    const double left = static_cast<double>(source.left) * scale;
    const double top = static_cast<double>(source.top) * scale;
    const double right = static_cast<double>(source.right) * scale;
    const double bottom = static_cast<double>(source.bottom) * scale;
    for (const auto v : {left, top, right, bottom})
      if (!std::isfinite(v) || std::fabs(v) > 65536.0)
        return std::nullopt;
    if (!(left < right && top < bottom))
      return std::nullopt;
    // Outward rounding plus two physical guard pixels bounds binary32
    // rectangle normalization and raster edge coverage in this domain.
    const ::gcanvas::LayerPixelRect physical{
        static_cast<int>(std::floor(left)) - 2, static_cast<int>(std::floor(top)) - 2,
        static_cast<int>(std::ceil(right)) + 2, static_cast<int>(std::ceil(bottom)) + 2};
    const auto stage = gaussian_stage(gaussian5, radius, pixel_ratio);
    if (!context_.select_local_effect_layer(opacity, &stage, 1U, physical, {0, 0, w, h}))
      return std::nullopt;
    return LocalLayerSelection{physical.x0, physical.y0, physical.x1, physical.y1, w, h};
#else
    static_cast<void>(width);
    static_cast<void>(height);
    static_cast<void>(pixel_ratio);
    static_cast<void>(opacity);
    static_cast<void>(gaussian5);
    static_cast<void>(radius);
    static_cast<void>(source);
    return std::nullopt;
#endif
  }

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
  ::gcanvas::LayerEffectStage gaussian_stage(bool gaussian5, float radius,
                                             float pixel_ratio) const {
    if (gaussian5 && radius == 0.0f)
      return {::gcanvas::LayerFilterAbi::Gaussian5, &::gcanvas::shader::gaussian5_asset()};
    if (!gaussian5 && radius > 0.0f) {
      const auto p = physical_gaussian(radius);
      return {::gcanvas::LayerFilterAbi::Gaussian17, &::gcanvas::shader::gaussian17_asset(),
              p.radius, p.sigma};
    }
    throw std::invalid_argument("Local effect requires exactly one Gaussian filter");
  }
#endif

  void begin_local_gaussian_layer(float opacity, bool gaussian5, float radius,
                                  const LocalLayerSelection &selection) override {
    require_frame();
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    if (!capabilities().local_gaussian_layers || selection.surface_width != context_.get_width() ||
        selection.surface_height != context_.get_height())
      throw std::logic_error("Selected local effect surface changed before replay");
    const auto stage = gaussian_stage(gaussian5, radius, context_.metrics().dpi_scale);
    begin_layer_scope(opacity, false, {0, 0.0}, &selection, &stage);
#else
    static_cast<void>(opacity);
    static_cast<void>(gaussian5);
    static_cast<void>(radius);
    static_cast<void>(selection);
    unsupported("local Gaussian layers");
#endif
  }

  void begin_layer(float opacity) override { begin_layer_scope(opacity, false); }

  void begin_gaussian_layer(float opacity) override {
    if (!capabilities().gaussian_layers)
      unsupported("Gaussian5 layers");
    begin_layer_scope(opacity, true);
  }

  void begin_gaussian_layer(float opacity, float logical_radius) override {
    if (!capabilities().variable_gaussian_layers)
      unsupported("variable Gaussian layers");
    require_frame();
    const auto physical = physical_gaussian(logical_radius);
    begin_layer_scope(opacity, false, physical);
  }

  void begin_layer_scope(float opacity, bool gaussian, PhysicalGaussian variable = {0, 0.0}
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
                         ,
                         const LocalLayerSelection *selection = nullptr,
                         const ::gcanvas::LayerEffectStage *stage = nullptr
#endif
  ) {
    require_frame();
    if (!capabilities().isolated_layers)
      unsupported("isolated layers");
    // Allocate/copy state before recording native begin. The sentinel makes
    // the parent state inaccessible to ordinary child restores.
    State saved = state_;
    state_stack_.reserve(state_stack_.size() + 1U);
    layer_floors_.reserve(layer_floors_.size() + 1U);
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    if (selection)
      context_.begin_local_effect_layer(
          opacity, stage, 1U, {selection->x0, selection->y0, selection->x1, selection->y1},
          {0, 0, selection->surface_width, selection->surface_height});
    else if (variable.radius != 0)
      context_.begin_gaussian_layer(opacity, ::gcanvas::shader::gaussian17_asset(), variable.radius,
                                    variable.sigma);
    else if (gaussian)
      context_.begin_gaussian_layer(opacity, ::gcanvas::shader::gaussian5_asset());
    else
#else
    if (gaussian || variable.radius != 0)
      unsupported("Gaussian layers");
#endif
      context_.begin_layer(opacity);
    state_stack_.push_back(std::move(saved));
    layer_floors_.push_back(state_stack_.size());
    state_.clip.clear();
    state_.clip_active = false;
  }

  void end_layer() override {
    require_frame();
    if (layer_floors_.empty() || state_stack_.size() != layer_floors_.back())
      throw std::logic_error("unbalanced gCanvas layer state");
    context_.end_layer();
    state_ = std::move(state_stack_.back());
    state_stack_.pop_back();
    layer_floors_.pop_back();
    // Native composition already restores the parent clip. Do not enqueue
    // a duplicate clip or multiply the group opacity into individual paints.
  }

  void set_shadow(const Shadow &shadow) override {
    require_frame();
    if (!render_values::valid_shadow(shadow)) {
      throw std::invalid_argument(
          "gCanvas renderer shadow values must be finite with non-negative blur");
    }
    state_.shadow = shadow;
  }

  void clear_shadow() override {
    require_frame();
    state_.shadow = Shadow{};
  }

  void set_blur(const BlurFilter &blur) override {
    require_frame();
    if (!render_values::valid_blur(blur)) {
      throw std::invalid_argument("gCanvas renderer blur radius must be finite and non-negative");
    }
    state_.blur = blur;
  }

  void clear_blur() override {
    require_frame();
    state_.blur = BlurFilter{};
  }

  void fill_path(const std::string &data, const Paint &paint) override {
    require_frame();
    if (paint.type == Paint::Type::None || data.empty()) {
      return;
    }
    const ::gcanvas::Path path = ::gcanvas::Path::from_svg(data);
    validate_sampled_shadow();
    draw_sampled_path_outer_shadow(path, 0.0f);
    draw_path_content(path, paint, 0.0f);
    draw_sampled_path_inset_shadow(path, 0.0f);
  }

  void stroke_path(const std::string &data, const Paint &paint, float width) override {
    require_frame();
    if (paint.type == Paint::Type::None || data.empty() || width <= 0.0f) {
      return;
    }
    const ::gcanvas::Path path = ::gcanvas::Path::from_svg(data);
    validate_sampled_shadow();
    draw_sampled_path_outer_shadow(path, width);
    draw_path_content(path, paint, width);
    draw_sampled_path_inset_shadow(path, width);
  }

  void draw_line(float x1, float y1, float x2, float y2, const Paint &paint, float width) override {
    require_frame();
    if (paint.type == Paint::Type::None || width <= 0.0f) {
      return;
    }
    const auto path = segment_path(x1, y1, x2, y2);
    validate_sampled_shadow();
    draw_sampled_path_outer_shadow(path, width);
    draw_path_content(path, paint, width);
    draw_sampled_path_inset_shadow(path, width);
  }

  void draw_rect(float x, float y, float w, float h, float radius, const Paint &fill,
                 const Paint &stroke, float stroke_width) override {
    require_frame();
    require_non_negative_size(w, h, "rectangle");
    if (!std::isfinite(radius) || radius < 0.0f) {
      throw std::invalid_argument("gCanvas rectangle radius must be finite and non-negative");
    }
    const bool analytic_outer = has_shadow() && !state_.shadow.inset &&
                                axis_aligned(state_.transform) &&
                                has_uniform_scale(state_.transform);
    if (analytic_outer) {
      draw_rect_shadow(x, y, w, h, radius, fill, stroke, stroke_width);
    }
    if (shape_requires_path(fill, stroke, state_.transform, true) || has_blur() ||
        (has_shadow() && state_.shadow.inset && fill.type == Paint::Type::None)) {
      const auto path = rectangle_path(x, y, w, h, radius);
      if (state_.shadow.inset &&
          (fill.type == Paint::Type::None || !axis_aligned(state_.transform) ||
           !has_uniform_scale(state_.transform))) {
        validate_sampled_shadow();
      }
      if (has_shadow() && !state_.shadow.inset && !analytic_outer) {
        draw_sampled_path_outer_shadow(path, fill.type != Paint::Type::None ? 0.0f : stroke_width);
      }
      if (fill.type != Paint::Type::None) {
        draw_path_content(path, fill, 0.0f);
      }
      if (stroke.type != Paint::Type::None && stroke_width > 0.0f) {
        draw_path_content(path, stroke, stroke_width);
      }
      if (state_.shadow.inset) {
        if (fill.type != Paint::Type::None && axis_aligned(state_.transform) &&
            has_uniform_scale(state_.transform)) {
          draw_rect_shadow(x, y, w, h, radius, fill, stroke, stroke_width);
        } else {
          draw_sampled_path_inset_shadow(path,
                                         fill.type != Paint::Type::None ? 0.0f : stroke_width);
        }
      }
      return;
    }
    const Bounds bounds = transformed_rect(x, y, w, h, state_.transform);
    const float scale = stroke_scale();
    const float transformed_radius = (std::max)(0.0f, radius * scale);

    if (prepare_paint(fill, false)) {
      if (transformed_radius > 0.0f) {
        context_.fill_rounded_rect(bounds.x, bounds.y, bounds.width, bounds.height,
                                   transformed_radius);
      } else {
        context_.fill_rect(bounds.x, bounds.y, bounds.width, bounds.height);
      }
    }
    if (stroke_width > 0.0f && prepare_paint(stroke, true)) {
      context_.set_line_width(stroke_width * scale);
      if (transformed_radius > 0.0f) {
        context_.stroke_rounded_rect(bounds.x, bounds.y, bounds.width, bounds.height,
                                     transformed_radius);
      } else {
        context_.stroke_rect(bounds.x, bounds.y, bounds.width, bounds.height);
      }
    }
    if (state_.shadow.inset) {
      draw_rect_shadow(x, y, w, h, radius, fill, stroke, stroke_width);
    }
  }

  void draw_circle(float cx, float cy, float radius, const Paint &fill, const Paint &stroke,
                   float stroke_width) override {
    require_frame();
    if (!std::isfinite(radius) || radius < 0.0f) {
      throw std::invalid_argument("gCanvas circle radius must be non-negative");
    }
    const bool analytic_outer = has_shadow() && !state_.shadow.inset &&
                                axis_aligned(state_.transform) &&
                                has_uniform_scale(state_.transform);
    if (analytic_outer) {
      draw_circle_shadow(cx, cy, radius, fill, stroke, stroke_width);
    }
    if (shape_requires_path(fill, stroke, state_.transform, true) || has_blur() ||
        (has_shadow() && state_.shadow.inset && fill.type == Paint::Type::None)) {
      const auto path = ellipse_path(cx, cy, radius, radius);
      if (state_.shadow.inset &&
          (fill.type == Paint::Type::None || !axis_aligned(state_.transform) ||
           !has_uniform_scale(state_.transform))) {
        validate_sampled_shadow();
      }
      if (has_shadow() && !state_.shadow.inset && !analytic_outer) {
        draw_sampled_path_outer_shadow(path, fill.type != Paint::Type::None ? 0.0f : stroke_width);
      }
      if (fill.type != Paint::Type::None) {
        draw_path_content(path, fill, 0.0f);
      }
      if (stroke.type != Paint::Type::None && stroke_width > 0.0f) {
        draw_path_content(path, stroke, stroke_width);
      }
      if (state_.shadow.inset) {
        if (fill.type != Paint::Type::None && axis_aligned(state_.transform) &&
            has_uniform_scale(state_.transform)) {
          draw_circle_shadow(cx, cy, radius, fill, stroke, stroke_width);
        } else {
          draw_sampled_path_inset_shadow(path,
                                         fill.type != Paint::Type::None ? 0.0f : stroke_width);
        }
      }
      return;
    }
    const Vec2 center = state_.transform * Vec2{cx, cy};
    const float scale = std::fabs(state_.transform.data[0]);
    const float transformed_radius = radius * scale;
    if (prepare_paint(fill, false)) {
      context_.fill_circle(center.x, center.y, transformed_radius);
    }
    if (stroke_width > 0.0f && prepare_paint(stroke, true)) {
      context_.set_line_width(stroke_width * scale);
      context_.stroke_circle(center.x, center.y, transformed_radius);
    }
    if (state_.shadow.inset) {
      draw_circle_shadow(cx, cy, radius, fill, stroke, stroke_width);
    }
  }

  void draw_ellipse(float cx, float cy, float rx, float ry, const Paint &fill, const Paint &stroke,
                    float stroke_width) override {
    require_frame();
    if (!std::isfinite(rx) || !std::isfinite(ry) || rx < 0.0f || ry < 0.0f) {
      throw std::invalid_argument("gCanvas ellipse radii must be finite and non-negative");
    }
    if (rx == 0.0f || ry == 0.0f) {
      return;
    }
    const bool analytic =
        !has_shadow() && !has_blur() && !shape_requires_path(fill, stroke, state_.transform, false);
    if (analytic) {
      const Vec2 center = state_.transform * Vec2{cx, cy};
      const float transformed_rx = rx * std::fabs(state_.transform.data[0]);
      const float transformed_ry = ry * std::fabs(state_.transform.data[4]);
      if (prepare_paint(fill, false)) {
        context_.fill_ellipse(center.x, center.y, transformed_rx, transformed_ry);
      }
      if (stroke_width > 0.0f && prepare_paint(stroke, true)) {
        const float scale =
            (std::max)(std::fabs(state_.transform.data[0]), std::fabs(state_.transform.data[4]));
        context_.set_line_width(stroke_width * scale);
        context_.stroke_ellipse(center.x, center.y, transformed_rx, transformed_ry);
      }
      return;
    }
    const auto path = ellipse_path(cx, cy, rx, ry);
    const bool inset_shadow = has_shadow() && state_.shadow.inset;
    if (inset_shadow && (fill.type == Paint::Type::None || !axis_aligned(state_.transform))) {
      validate_sampled_shadow();
    }
    if (!inset_shadow)
      draw_sampled_path_outer_shadow(path, fill.type != Paint::Type::None ? 0.0f : stroke_width);
    if (fill.type != Paint::Type::None) {
      draw_path_content(path, fill, 0.0f);
    }
    if (stroke.type != Paint::Type::None && stroke_width > 0.0f) {
      draw_path_content(path, stroke, stroke_width);
    }
    if (inset_shadow) {
      if (fill.type != Paint::Type::None && axis_aligned(state_.transform)) {
        const Vec2 center = state_.transform * Vec2{cx, cy};
        const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
        const float scale = shadow_effect_scale(state_.transform);
        context_.set_fill_color(to_color(state_.shadow.color, state_.alpha));
        context_.draw_ellipse_inset_shadow(
            center.x, center.y, rx * std::fabs(state_.transform.data[0]),
            ry * std::fabs(state_.transform.data[4]), offset.x, offset.y,
            state_.shadow.blur * scale, state_.shadow.spread * scale);
      } else {
        draw_sampled_path_inset_shadow(path, fill.type != Paint::Type::None ? 0.0f : stroke_width);
      }
    }
  }

  void draw_text(const std::string &text, float x, float y, const std::string &font_family,
                 float font_size, bool bold, const Color &color) override {
    require_frame();
    if (text.empty()) {
      return;
    }
    if (!std::isfinite(font_size) || font_size <= 0.0f) {
      throw std::invalid_argument("gCanvas font size must be positive");
    }
    if (static_cast<double>(font_size) > static_cast<double>((std::numeric_limits<int>::max)())) {
      throw std::length_error("gCanvas font size exceeds the context limit");
    }
    const int selected_size = (std::max)(1, static_cast<int>(std::lround(font_size)));
    const auto chain = resolve_font_chain(font_family, bold);
    const auto runs = segment_text_runs(text, chain);
    if (runs.size() == 1U) {
      draw_text_with_face(runs[0].text, x, y, *runs[0].face, selected_size, color);
      return;
    }
    float cursor_x = x;
    for (const auto &run : runs) {
      draw_text_with_face(run.text, cursor_x, y, *run.face, selected_size, color);
      cursor_x += context_.measure_text(run.text, *run.face, selected_size).get_x();
    }
  }

  std::optional<LocalPaintProof>
  prepare_local_text(const std::string &text, float x, float y, const std::string &font_family,
                     float font_size, bool bold, const Transform &transform, const Color &color,
                     float alpha, const Shadow &shadow, const BlurFilter &blur) const override {
    // The existing automatic local profile uses a borrowed uniform surface.
    // Query its published metrics and the same registered face as draw_text.
    const auto projection = local_projection();
    if (!projection)
      return std::nullopt;
    if (!std::isfinite(font_size) || font_size <= 0)
      throw std::invalid_argument("gCanvas font size must be positive");
    if (static_cast<double>(font_size) > static_cast<double>((std::numeric_limits<int>::max)()))
      throw std::length_error("gCanvas font size exceeds the context limit");
    const auto chain = resolve_font_chain(font_family, bold);
    const auto runs = segment_text_runs(text, chain);
    if (runs.size() != 1U)
      return std::nullopt;
    auto *face = runs[0].face;
    const int size = (std::max)(1, static_cast<int>(std::lround(font_size)));
    const float gy = gcanvas_em_top_y(y, size);
    const auto physical = sampled_quad_bounds(
        transform, alpha, shadow, blur, color, [&](const ::gcanvas::Transform &sample) {
          return context_.text_quad_bounds(text, *face, size, x, gy, sample);
        });
    if (physical.empty())
      return std::nullopt;
    return LocalPaintProof{logical_source(physical, projection->scale),
                           [this, face, size, text, x, y, transform, projection = *projection,
                            color, alpha, shadow, blur](Renderer &target) {
                             auto &renderer = require_local_replay(target, transform, projection,
                                                                   alpha, shadow, blur);
                             // Keep the resolved Context-owned face even after an alias change.
                             renderer.draw_text_with_face(text, x, y, *face, size, color);
                           }};
  }

  std::size_t local_path_quad_budget() const override {
    return capabilities().local_gaussian_layers ? context_.prepared_path_quad_budget() : 0U;
  }

  std::optional<LocalPaintProof> prepare_local_path(const std::string &data, const Paint &paint,
                                                    float width, const Transform &transform,
                                                    float alpha,
                                                    std::size_t &remaining_quads) const override {
    const auto projection = local_projection();
    if (!projection || paint.type == Paint::Type::None || data.empty())
      return std::nullopt;
    if (!std::isfinite(width) || width < 0)
      throw std::invalid_argument("Prepared path width must be finite and non-negative");
    return prepare_path_proof(::gcanvas::Path::from_svg(data), width == 0 ? paint : Paint::none(),
                              width > 0 ? paint : Paint::none(), width, transform, alpha,
                              remaining_quads, *projection);
  }

  std::optional<LocalPaintProof> prepare_local_rect(float x, float y, float w, float h,
                                                    float radius, const Paint &fill,
                                                    const Paint &stroke, float stroke_width,
                                                    const Transform &transform, float alpha,
                                                    std::size_t &remaining_quads) const override {
    const auto projection = local_projection();
    if (!projection ||
        (fill.type == Paint::Type::None &&
         (stroke.type == Paint::Type::None || stroke_width <= 0)) ||
        !std::isfinite(stroke_width) || !std::isfinite(radius) || radius < 0 ||
        radius > (std::min)(w, h) || !std::isfinite(w) || !std::isfinite(h) || w <= 0 || h <= 0)
      return std::nullopt;
    if (shape_requires_path(fill, stroke, transform, true))
      return prepare_path_proof(rectangle_path(x, y, w, h, radius), fill, stroke, stroke_width,
                                transform, alpha, remaining_quads, *projection);
    const auto bounds = transformed_rect(x, y, w, h, transform);
    const auto physical =
        context_.rect_quad_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
    if (physical.empty())
      return std::nullopt;
    return LocalPaintProof{logical_source(physical, projection->scale),
                           [this, x, y, w, h, radius, fill, stroke, stroke_width, transform, alpha,
                            projection = *projection](Renderer &target) {
                             auto &renderer = require_local_replay(target, transform, projection,
                                                                   alpha, Shadow{}, BlurFilter{});
                             renderer.draw_rect(x, y, w, h, radius, fill, stroke, stroke_width);
                           }};
  }

  std::optional<LocalPaintProof>
  prepare_local_round_shape(float cx, float cy, float rx, std::optional<float> ry,
                            const Paint &fill, const Paint &stroke, float width,
                            const Transform &transform, float alpha,
                            std::size_t &remaining_quads) const override {
    const auto projection = local_projection();
    const float radius_y = ry.value_or(rx);
    if (!projection || !std::isfinite(rx) || !std::isfinite(radius_y) || rx <= 0 || radius_y <= 0 ||
        !std::isfinite(width) ||
        (fill.type == Paint::Type::None && (stroke.type == Paint::Type::None || width <= 0)))
      return std::nullopt;
    if (shape_requires_path(fill, stroke, transform, !ry))
      return prepare_path_proof(ellipse_path(cx, cy, rx, radius_y), fill, stroke, width, transform,
                                alpha, remaining_quads, *projection);
    const Vec2 center = transform * Vec2{cx, cy};
    const float transformed_rx = rx * std::fabs(transform.data[0]);
    // The existing circle uses its uniform x scale for both radii.
    const float transformed_ry = ry ? radius_y * std::fabs(transform.data[4]) : transformed_rx;
    const auto physical =
        context_.ellipse_quad_bounds(center.x, center.y, transformed_rx, transformed_ry);
    if (physical.empty())
      return std::nullopt;
    return LocalPaintProof{logical_source(physical, projection->scale),
                           [this, cx, cy, rx, ry, fill, stroke, width, transform, alpha,
                            projection = *projection](Renderer &target) {
                             auto &renderer = require_local_replay(target, transform, projection,
                                                                   alpha, Shadow{}, BlurFilter{});
                             if (ry)
                               renderer.draw_ellipse(cx, cy, rx, *ry, fill, stroke, width);
                             else
                               renderer.draw_circle(cx, cy, rx, fill, stroke, width);
                           }};
  }

  std::optional<LocalPaintProof> prepare_local_line(float x1, float y1, float x2, float y2,
                                                    const Paint &paint, float width,
                                                    const Transform &transform, float alpha,
                                                    std::size_t &remaining_quads) const override {
    const auto projection = local_projection();
    if (!projection || paint.type == Paint::Type::None || width <= 0)
      return std::nullopt;
    if (!std::isfinite(width))
      throw std::invalid_argument("Prepared line width must be finite");
    return prepare_path_proof(segment_path(x1, y1, x2, y2), Paint::none(), paint, width, transform,
                              alpha, remaining_quads, *projection);
  }

  std::optional<LocalPaintProof>
  prepare_local_image(const std::string &src, float x, float y, float w, float h,
                      const std::optional<Color> &tint, const Transform &transform, float alpha,
                      const Shadow &shadow, const BlurFilter &blur) const override {
    const auto projection = local_projection();
    if (!projection || src.empty() || !std::isfinite(w) || !std::isfinite(h) || w <= 0 || h <= 0 ||
        (tint && (!capabilities().image_tint || !valid_image_tint(*tint) || shadow_active(shadow) ||
                  !blur.is_none())))
      return std::nullopt;
    const auto physical = sampled_quad_bounds(
        transform, alpha, shadow, blur, Color::White, [&](const ::gcanvas::Transform &sample) {
          return context_.image_quad_bounds(x, y, w, h, sample);
        });
    if (physical.empty())
      return std::nullopt;
    // Both default and the fixed color-matrix tint Material emit the same
    // image quad. Arbitrary custom Material geometry is not admitted.
    return LocalPaintProof{logical_source(physical, projection->scale),
                           [this, src, x, y, w, h, tint, transform, alpha, shadow, blur,
                            projection = *projection](Renderer &target) {
                             auto &renderer = require_local_replay(target, transform, projection,
                                                                   alpha, shadow, blur);
                             if (tint)
                               renderer.draw_image_tinted(src, x, y, w, h, *tint);
                             else
                               renderer.draw_image(src, x, y, w, h);
                           }};
  }

  bool measure_text(const std::string &text, const std::string &font_family, float font_size,
                    bool bold, TextMetrics &out_metrics) override {
    if (!std::isfinite(font_size) || font_size <= 0.0f) {
      throw std::invalid_argument("gCanvas font size must be positive");
    }
    if (static_cast<double>(font_size) > static_cast<double>((std::numeric_limits<int>::max)())) {
      throw std::length_error("gCanvas font size exceeds the context limit");
    }

    const int selected_size = (std::max)(1, static_cast<int>(std::lround(font_size)));
    const auto chain = resolve_font_chain(font_family, bold);
    const auto runs = segment_text_runs(text, chain);
    if (runs.size() == 1U) {
      const ::gcanvas::vec2 dimensions =
          context_.measure_text(runs[0].text, *runs[0].face, selected_size);
      out_metrics = TextMetrics{dimensions.get_x(), dimensions.get_y()};
      return true;
    }
    float total_w = 0.0f;
    float max_h = 0.0f;
    for (const auto &run : runs) {
      const ::gcanvas::vec2 dim = context_.measure_text(run.text, *run.face, selected_size);
      total_w += dim.get_x();
      max_h = (std::max)(max_h, dim.get_y());
    }
    out_metrics = TextMetrics{total_w, max_h};
    return true;
  }

  bool register_font(const std::string &family, const std::string &path) override {
    if (family.empty() || path.empty()) {
      return false;
    }
    ::gcanvas::Font &font = context_.create_font(path);
    fonts_.insert_or_assign(family, &font);
    return true;
  }

  bool register_font_data(const std::string &family, const unsigned char *data, std::size_t size) {
    if (family.empty() || !data || !size) return false;
    auto &font = context_.create_font(data, size);
    fonts_.insert_or_assign(family, &font);
    return true;
  }

  void unregister_font(const std::string &family) override { fonts_.erase(family); }

  void draw_image(const std::string &src, float x, float y, float width, float height) override {
    require_frame();
    if (src.empty()) {
      throw std::invalid_argument("gCanvas image source must not be empty");
    }
    require_non_negative_size(width, height, "image");
    validate_sampled_shadow();
    auto &image = raster_image(src);
    if (has_shadow() && !state_.shadow.inset) {
      prepare_sampled_shadow();
      context_.draw_image_shadow(x, y, width, height, image,
                                 state_.shadow.blur * shadow_effect_scale(state_.transform),
                                 sampled_shadow_spread(), shadow_transform());
    }
    context_.set_fill_color(to_color(Color::White, state_.alpha));
    if (has_blur()) {
      context_.draw_image_blur(x, y, width, height, image,
                               transformed_blur_radius(state_.transform, state_.blur),
                               to_transform(state_.transform));
    } else {
      context_.draw_image(x, y, width, height, image, to_transform(state_.transform),
                          true);
    }
    if (has_shadow() && state_.shadow.inset) {
      prepare_sampled_shadow();
      const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
      context_.draw_image_inset_shadow(x, y, width, height, image, offset.x, offset.y,
                                       state_.shadow.blur * shadow_effect_scale(state_.transform),
                                       sampled_shadow_spread(), to_transform(state_.transform));
    }
  }

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
  void draw_image_tinted(const std::string &src, float x, float y, float width, float height,
                         const Color &multiplier) override {
    require_frame();
    if (src.empty() || !valid_image_tint(multiplier)) {
      throw std::invalid_argument("gCanvas invalid raster image tint input");
    }
    require_non_negative_size(width, height, "tinted image");
    if (has_shadow() || has_blur()) {
      unsupported("image tint with sampled shadow or blur");
    }
    if (width == 0.0f || height == 0.0f)
      return;
    auto found = images_.find(src);
    if (found == images_.end()) {
      auto &image = context_.create_image(src);
      found = images_.emplace(src, &image).first;
    }
#if defined(__APPLE__) && __has_include(<gcanvas/backends/metal.hpp>)
    if (context_.backend() == ::gcanvas::Backend::Metal) {
      context_.set_fill_color(to_color(multiplier, state_.alpha));
      context_.draw_image(x, y, width, height, *found->second, to_transform(state_.transform), true);
      return;
    }
#endif
    if (!image_tint_material_) {
      auto &shader = context_.create_shader(::gcanvas::shader::color_matrix_asset());
      image_tint_material_ = &context_.create_material(shader);
    }
    ::gcanvas::generated::ColorMatrixParams parameters{};
    parameters.matrix[0] = multiplier.r;
    parameters.matrix[5] = multiplier.g;
    parameters.matrix[10] = multiplier.b;
    // Custom material draws do not consume the fill color.
    parameters.matrix[15] = multiplier.a * state_.alpha;
    image_tint_material_->set_parameters(*::gcanvas::generated::ColorMatrixParams_data(),
                                         &parameters, sizeof(parameters));
    context_.draw_image(x, y, width, height, *found->second, *image_tint_material_,
                        to_transform(state_.transform));
  }
#endif

  void draw_svg(const std::string &src, float x, float y, float width, float height) override {
    require_frame();
    if (src.empty()) {
      throw std::invalid_argument("gCanvas SVG source must not be empty");
    }
    draw_svg_impl("file:" + src, x, y, width, height,
                  [&src] { return ::gcanvas::SvgDocument::load_file(src); });
  }

  void draw_svg_data(const std::string &data, float x, float y, float width,
                     float height) override {
    require_frame();
    if (data.empty()) {
      throw std::invalid_argument("gCanvas inline SVG data must not be empty");
    }
    const std::string key = "data:" + std::to_string(std::hash<std::string>{}(data)) + ":" +
                            std::to_string(data.size());
    draw_svg_impl(key, x, y, width, height,
                  [&data] { return ::gcanvas::SvgDocument::load_data(data); });
  }

  void clear(const Color &color) override {
    require_frame();
    if (!layer_floors_.empty())
      throw std::logic_error("root clear is not valid inside an isolated layer");
    context_.set_clear_color(to_color(color, 1.0f));
  }

  Bounds viewport() const override { return Bounds{0.0f, 0.0f, width_, height_}; }

  RendererCapabilities capabilities() const override {
    RendererCapabilities caps;
    caps.retained_mode = false;
    caps.surface_recreation = false;
    caps.path_drawing = true;
    caps.raster_images = true;
    caps.svg_images = true;
    caps.rotation = true;
    caps.scaling = true;
    caps.shadow = true;
    caps.blur = true;
    caps.rounded_clip = true;
    const auto limits = context_.layer_limits();
    caps.isolated_layers = limits.max_depth != 0 && limits.max_count != 0 &&
                           limits.max_pixels != 0 && limits.max_work_pixels != 0;
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    caps.image_tint = true;
    caps.gaussian_layers = caps.isolated_layers && limits.gaussian5;
    caps.variable_gaussian_layers = caps.isolated_layers && limits.gaussian17;
    caps.local_gaussian_layers =
        caps.isolated_layers && limits.local_effect_layers;
#endif
    return caps;
  }

  bool supports_retained_mode() const override { return false; }

  void remove_cached(PaintHandle) override { unsupported("cached paint removal"); }

  PaintHandle push_rect(float, float, float, float, float, const Paint &, const Paint &, float,
                        const Transform &, float) override {
    unsupported("retained rectangles");
  }

  PaintHandle push_circle(float, float, float, const Paint &, const Paint &, float,
                          const Transform &, float) override {
    unsupported("retained circles");
  }

  PaintHandle push_ellipse(float, float, float, float, const Paint &, const Paint &, float,
                           const Transform &, float) override {
    unsupported("retained ellipses");
  }

  PaintHandle push_polygon(int, float, const Paint &, const Paint &, float, const Transform &,
                           float) override {
    unsupported("retained polygons");
  }

  PaintHandle push_star(int, float, float, const Paint &, const Paint &, float, const Transform &,
                        float) override {
    unsupported("retained stars");
  }

  PaintHandle push_path(const std::string &, const Paint &, const Paint &, float, const Transform &,
                        float) override {
    unsupported("retained paths");
  }

  PaintHandle push_text(const std::string &, const std::string &, float, bool, const Color &,
                        const Transform &, float) override {
    unsupported("retained text");
  }

  PaintHandle push_image(const std::string &, float, float, const Transform &, float) override {
    unsupported("retained images");
  }

  PaintHandle push_svg(const std::string &, float, float, const Transform &, float) override {
    unsupported("retained SVG images");
  }

  PaintHandle push_svg_data(const std::string &, float, float, const Transform &, float) override {
    unsupported("retained inline SVG images");
  }

  void update_transform(PaintHandle, const Transform &) override {
    unsupported("cached transform updates");
  }

private:
  struct LocalProjection {
    ::gcanvas::CanvasMetrics metrics;
    int w, h;
    float scale;
  };

  std::optional<LocalProjection> local_projection() const {
    const auto m = context_.metrics();
    const int w = context_.get_width(), h = context_.get_height();
    const float scale = m.scale_x * m.dpi_scale;
    if (!capabilities().local_gaussian_layers || m.offset_x != 0 ||
        m.offset_y != 0 || m.scale_x != m.scale_y || !std::isfinite(scale) || scale <= 0 ||
        w <= 0 || h <= 0 || w > 32768 || h > 32768)
      return std::nullopt;
    return LocalProjection{m, w, h, scale};
  }

  GCanvasRenderer &require_local_replay(Renderer &target, const Transform &transform,
                                        const LocalProjection &projection, float alpha,
                                        const Shadow &shadow, const BlurFilter &blur) const {
    if (&target != this)
      throw std::logic_error("Paint proof belongs to another renderer");
    auto &renderer = static_cast<GCanvasRenderer &>(target);
    renderer.require_frame();
    const auto &m = projection.metrics;
    const auto &now = renderer.context_.metrics();
    const auto &state = renderer.state_;
    const auto &actual = state.shadow;
    if (state.transform != transform || state.alpha != alpha || state.blur.radius != blur.radius ||
        actual.offset_x != shadow.offset_x || actual.offset_y != shadow.offset_y ||
        actual.blur != shadow.blur || actual.spread != shadow.spread ||
        !(actual.color == shadow.color) || actual.inset != shadow.inset ||
        renderer.context_.get_width() != projection.w ||
        renderer.context_.get_height() != projection.h || now.width != m.width ||
        now.height != m.height || now.scale_x != m.scale_x || now.scale_y != m.scale_y ||
        now.offset_x != m.offset_x || now.offset_y != m.offset_y || now.dpi_scale != m.dpi_scale)
      throw std::logic_error("Prepared paint state or surface changed");
    return renderer;
  }

  std::optional<LocalPaintProof> prepare_path_proof(const ::gcanvas::Path &path, const Paint &fill,
                                                    const Paint &stroke, float width,
                                                    const Transform &transform, float alpha,
                                                    std::size_t &remaining_quads,
                                                    const LocalProjection &projection) const {
    using Prepared = ::gcanvas::Context::PreparedPath;
    std::optional<Prepared> filled, outlined;
    ::gcanvas::LayerPixelRect physical{};
    const auto prepare = [&](const Paint &paint, float line_width,
                             std::optional<Prepared> &target) {
      target = context_.prepare_path(path, to_paint(paint, alpha), line_width,
                                     to_transform(transform), remaining_quads);
      const auto b = target->bounds();
      if (b.empty())
        return;
      if (physical.empty())
        physical = b;
      else
        physical = {(std::min)(physical.x0, b.x0), (std::min)(physical.y0, b.y0),
                    (std::max)(physical.x1, b.x1), (std::max)(physical.y1, b.y1)};
    };
    if (fill.type != Paint::Type::None)
      prepare(fill, 0.0f, filled);
    if (stroke.type != Paint::Type::None && width > 0)
      prepare(stroke, width, outlined);
    if (physical.empty())
      return std::nullopt;
    // Preserve two real stencil/paint operations and their order, not a
    // single expanded approximate mesh. Both charge the same plan budget.
    return LocalPaintProof{logical_source(physical, projection.scale),
                           [this, filled, outlined, transform, alpha](Renderer &target) {
                             if (&target != this)
                               throw std::logic_error("Path proof belongs to another renderer");
                             auto &renderer = static_cast<GCanvasRenderer &>(target);
                             renderer.require_frame();
                             if (renderer.state_.transform != transform ||
                                 renderer.state_.alpha != alpha || renderer.has_shadow() ||
                                 renderer.has_blur())
                               throw std::logic_error("Prepared path state changed before replay");
                             if (filled)
                               renderer.context_.submit_prepared_path(*filled);
                             if (outlined)
                               renderer.context_.submit_prepared_path(*outlined);
                           }};
  }

  static LocalLayerSource logical_source(::gcanvas::LayerPixelRect physical, float scale) {
    // Outward logical conversion preserves the native physical proof;
    // the common final selector applies its usual outward physical guard.
    const auto outward = [scale](int p, float direction) {
      return std::nextafter(static_cast<float>(static_cast<double>(p) / scale), direction);
    };
    const float inf = std::numeric_limits<float>::infinity();
    return {outward(physical.x0, -inf), outward(physical.y0, -inf), outward(physical.x1, inf),
            outward(physical.y1, inf)};
  }

  struct State {
    Transform transform;
    float alpha = 1.0f;
    Shadow shadow;
    BlurFilter blur;
    std::vector<Vec2> clip;
    bool clip_active = false;
  };

  void require_frame() const {
    if (!frame_active_) {
      throw std::logic_error("gCanvas renderer operation requires an active frame");
    }
  }

  static void require_axis_aligned(const Transform &transform) {
    if (!axis_aligned(transform)) {
      unsupported("rotated or sheared transforms");
    }
  }

  static void require_non_negative_size(float width, float height, const char *operation) {
    if (!std::isfinite(width) || !std::isfinite(height) || width < 0.0f || height < 0.0f) {
      throw std::invalid_argument(std::string("gCanvas ") + operation +
                                  " size must be finite and non-negative");
    }
  }

  static Bounds transformed_rect(float x, float y, float width, float height,
                                 const Transform &transform) {
    require_axis_aligned(transform);
    const Vec2 first = transform * Vec2{x, y};
    const Vec2 second = transform * Vec2{x + width, y + height};
    return Bounds{(std::min)(first.x, second.x), (std::min)(first.y, second.y),
                  std::fabs(second.x - first.x), std::fabs(second.y - first.y)};
  }

  std::vector<Vec2> transformed_clip_quad(float x, float y, float width, float height) const {
    const float right = x + width;
    const float bottom = y + height;
    if (!std::isfinite(right) || !std::isfinite(bottom)) {
      throw std::invalid_argument("gCanvas clip rectangle bounds overflow");
    }
    std::vector<Vec2> result = {state_.transform * Vec2{x, y}, state_.transform * Vec2{right, y},
                                state_.transform * Vec2{right, bottom},
                                state_.transform * Vec2{x, bottom}};
    for (const Vec2 &point : result) {
      if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        throw std::invalid_argument("gCanvas clip transform overflow");
      }
    }
    if (width == 0.0f || height == 0.0f || nearly_equal(signed_area(result), 0.0f)) {
      result.clear();
    }
    return result;
  }

  float stroke_scale() const {
    require_axis_aligned(state_.transform);
    return (std::min)(std::fabs(state_.transform.data[0]), std::fabs(state_.transform.data[4]));
  }

  static bool shape_requires_path(const Paint &fill, const Paint &stroke,
                                  const Transform &transform, bool uniform) {
    const auto gradient = [](const Paint &paint) {
      return paint.type != Paint::Type::None && paint.type != Paint::Type::Solid;
    };
    return gradient(fill) || gradient(stroke) ||
           !(uniform ? has_uniform_scale(transform) : axis_aligned(transform));
  }

  bool prepare_paint(const Paint &paint, bool stroke) {
    if (paint.type == Paint::Type::None) {
      return false;
    }
    if (paint.type != Paint::Type::Solid) {
      unsupported("gradient paints");
    }
    if (stroke) {
      context_.set_stroke_color(to_color(paint.color, state_.alpha));
    } else {
      context_.set_fill_color(to_color(paint.color, state_.alpha));
    }
    return true;
  }

  static bool shadow_active(const Shadow &shadow) {
    return !shadow.is_none() && shadow.color.a > 0.0f;
  }

  bool has_shadow() const { return shadow_active(state_.shadow); }

  bool has_blur() const { return !state_.blur.is_none(); }

  static float transformed_blur_radius(const Transform &transform, const BlurFilter &blur) {
    const float radius = blur.radius * shadow_effect_scale(transform);
    if (!std::isfinite(radius)) {
      throw std::invalid_argument("gCanvas transformed blur radius must remain finite");
    }
    return radius;
  }

  // gCanvas positions the baseline at `y + 1.0 * font_size` (LOADED_HEIGHT),
  // whereas Flex/gUIkits position text by an em-box top `y` whose visual center
  // sits at `y + 0.5 * font_size` (baseline ~0.85 * font_size, leaving ~0.15
  // for descenders). Applying a single uniform offset across all fallback runs
  // preserves one shared baseline for mixed Latin + CJK text and keeps local
  // layer proofs identical to direct draws.
  static float gcanvas_em_top_y(float y, int size) noexcept {
    return y - 0.15f * static_cast<float>(size);
  }

  void draw_text_with_face(const std::string &text, float x, float y, ::gcanvas::Font &face,
                           int size, const Color &color) {
    validate_sampled_shadow();
    const float gy = gcanvas_em_top_y(y, size);
    context_.set_font(face);
    context_.set_font_size(size);
    if (has_shadow() && !state_.shadow.inset) {
      prepare_sampled_shadow();
      context_.draw_text_shadow(x, gy, text,
                                state_.shadow.blur * shadow_effect_scale(state_.transform),
                                sampled_shadow_spread(), shadow_transform());
    }
    context_.set_fill_color(to_color(color, state_.alpha));
    if (has_blur()) {
      context_.draw_text_blur(x, gy, text, transformed_blur_radius(state_.transform, state_.blur),
                              to_transform(state_.transform));
    } else {
      context_.draw_text(x, gy, text, to_transform(state_.transform));
    }
    if (has_shadow() && state_.shadow.inset) {
      prepare_sampled_shadow();
      const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
      context_.draw_text_inset_shadow(x, gy, text, offset.x, offset.y,
                                      state_.shadow.blur * shadow_effect_scale(state_.transform),
                                      sampled_shadow_spread(), to_transform(state_.transform));
    }
  }

  ::gcanvas::LayerPixelRect sampled_quad_bounds(
      const Transform &transform, float alpha, const Shadow &shadow, const BlurFilter &blur,
      const Color &color,
      const std::function<::gcanvas::LayerPixelRect(const ::gcanvas::Transform &)> &bounds) const {
    std::optional<::gcanvas::Context::SampledQuadShadow> native_shadow;
    if (shadow_active(shadow)) {
      const float scale = shadow_effect_scale(transform);
      const auto offset = transformed_shadow_offset(transform, shadow);
      native_shadow = ::gcanvas::Context::SampledQuadShadow{offset.x,
                                                            offset.y,
                                                            shadow.blur * scale,
                                                            shadow.spread * scale,
                                                            to_color(shadow.color, alpha).af(),
                                                            shadow.inset};
    }
    return context_.sampled_quad_bounds(
        to_transform(transform), blur.is_none() ? 0.0f : transformed_blur_radius(transform, blur),
        to_color(color, alpha).af(), native_shadow, bounds);
  }

  void draw_path_content(const ::gcanvas::Path &path, const Paint &paint, float line_width) {
    const ::gcanvas::Paint source = to_paint(paint, state_.alpha);
    const ::gcanvas::Transform transform = to_transform(state_.transform);
    if (has_blur()) {
      context_.draw_path_blur(path, source, line_width,
                              transformed_blur_radius(state_.transform, state_.blur), transform);
    } else if (line_width > 0.0f) {
      context_.stroke_path(path, source, line_width, transform);
    } else {
      context_.fill_path(path, source, transform);
    }
  }

  float shadow_scale() const {
    if (!has_uniform_scale(state_.transform)) {
      unsupported("primitive shadows with rotated, sheared, or non-uniform transforms");
    }
    return std::fabs(state_.transform.data[0]);
  }

  static float shadow_effect_scale(const Transform &transform) {
    const float x_scale = std::hypot(transform.data[0], transform.data[3]);
    const float y_scale = std::hypot(transform.data[1], transform.data[4]);
    const float scale = (std::max)(x_scale, y_scale);
    if (!std::isfinite(scale)) {
      throw std::invalid_argument("gCanvas shadow transform scale must be finite");
    }
    return scale;
  }

  static Vec2 transformed_shadow_offset(const Transform &transform, const Shadow &shadow) {
    return Vec2{transform.data[0] * shadow.offset_x + transform.data[1] * shadow.offset_y,
                transform.data[3] * shadow.offset_x + transform.data[4] * shadow.offset_y};
  }

  float sampled_shadow_spread() const {
    return state_.shadow.spread * shadow_effect_scale(state_.transform);
  }

  void validate_sampled_shadow() const {
    if (has_shadow()) {
      const float scale = shadow_effect_scale(state_.transform);
      const float blur = state_.shadow.blur * scale;
      const float spread = state_.shadow.spread * scale;
      const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
      if (!std::isfinite(blur) || !std::isfinite(spread) || !std::isfinite(offset.x) ||
          !std::isfinite(offset.y)) {
        throw std::invalid_argument("gCanvas transformed shadow values must remain finite");
      }
    }
  }

  ::gcanvas::Transform shadow_transform() const {
    ::gcanvas::Transform transform = to_transform(state_.transform);
    const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
    transform.e += offset.x;
    transform.f += offset.y;
    return transform;
  }

  void prepare_sampled_shadow() {
    context_.set_fill_color(to_color(state_.shadow.color, state_.alpha));
  }

  void draw_sampled_path_outer_shadow(const ::gcanvas::Path &path, float line_width) {
    if (!has_shadow() || state_.shadow.inset) {
      return;
    }
    prepare_sampled_shadow();
    context_.draw_path_shadow(path, line_width,
                              state_.shadow.blur * shadow_effect_scale(state_.transform),
                              sampled_shadow_spread(), shadow_transform());
  }

  void draw_sampled_path_inset_shadow(const ::gcanvas::Path &path, float line_width) {
    if (!has_shadow() || !state_.shadow.inset) {
      return;
    }
    prepare_sampled_shadow();
    const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
    context_.draw_path_inset_shadow(path, line_width, offset.x, offset.y,
                                    state_.shadow.blur * shadow_effect_scale(state_.transform),
                                    sampled_shadow_spread(), to_transform(state_.transform));
  }

  static bool has_visible_geometry(const Paint &fill, const Paint &stroke, float stroke_width) {
    return fill.type != Paint::Type::None ||
           (stroke.type != Paint::Type::None && stroke_width > 0.0f);
  }

  void draw_rect_shadow(float x, float y, float width, float height, float radius,
                        const Paint &fill, const Paint &stroke, float stroke_width) {
    if (!has_shadow() || !has_visible_geometry(fill, stroke, stroke_width) || width == 0.0f ||
        height == 0.0f) {
      return;
    }
    const float scale = shadow_scale();
    const Bounds bounds = transformed_rect(x, y, width, height, state_.transform);
    const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
    if (state_.shadow.inset) {
      if (fill.type == Paint::Type::None) {
        unsupported("inset shadows for stroke-only rectangles");
      }
      context_.set_fill_color(to_color(state_.shadow.color, state_.alpha));
      if (radius > 0.0f) {
        context_.draw_rounded_rect_inset_shadow(
            bounds.x, bounds.y, bounds.width, bounds.height, radius * scale, offset.x, offset.y,
            state_.shadow.blur * scale, state_.shadow.spread * scale);
      } else {
        context_.draw_rect_inset_shadow(bounds.x, bounds.y, bounds.width, bounds.height, offset.x,
                                        offset.y, state_.shadow.blur * scale,
                                        state_.shadow.spread * scale);
      }
      return;
    }
    const float stroke_outset = stroke.type != Paint::Type::None && stroke_width > 0.0f
                                    ? stroke_width * scale * 0.5f
                                    : 0.0f;
    const float spread = state_.shadow.spread * scale + stroke_outset;
    const float shadow_width = bounds.width + spread * 2.0f;
    const float shadow_height = bounds.height + spread * 2.0f;
    if (shadow_width <= 0.0f || shadow_height <= 0.0f) {
      return;
    }

    context_.set_fill_color(to_color(state_.shadow.color, state_.alpha));
    const float shadow_x = bounds.x + offset.x - spread;
    const float shadow_y = bounds.y + offset.y - spread;
    const float shadow_radius = (std::max)(0.0f, radius * scale + spread);
    const float blur = state_.shadow.blur * scale;
    if (shadow_radius > 0.0f) {
      context_.draw_rounded_rect_shadow(shadow_x, shadow_y, shadow_width, shadow_height,
                                        shadow_radius, blur);
    } else {
      context_.draw_rect_shadow(shadow_x, shadow_y, shadow_width, shadow_height, blur);
    }
  }

  void draw_circle_shadow(float cx, float cy, float radius, const Paint &fill, const Paint &stroke,
                          float stroke_width) {
    if (!has_shadow() || !has_visible_geometry(fill, stroke, stroke_width) || radius == 0.0f) {
      return;
    }
    const float scale = shadow_scale();
    const Vec2 center = state_.transform * Vec2{cx, cy};
    const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
    if (state_.shadow.inset) {
      if (fill.type == Paint::Type::None) {
        unsupported("inset shadows for stroke-only circles");
      }
      context_.set_fill_color(to_color(state_.shadow.color, state_.alpha));
      context_.draw_circle_inset_shadow(center.x, center.y, radius * scale, offset.x, offset.y,
                                        state_.shadow.blur * scale, state_.shadow.spread * scale);
      return;
    }
    const float stroke_outset = stroke.type != Paint::Type::None && stroke_width > 0.0f
                                    ? stroke_width * scale * 0.5f
                                    : 0.0f;
    const float shadow_radius = radius * scale + state_.shadow.spread * scale + stroke_outset;
    if (shadow_radius <= 0.0f) {
      return;
    }
    context_.set_fill_color(to_color(state_.shadow.color, state_.alpha));
    context_.draw_circle_shadow(center.x + offset.x, center.y + offset.y, shadow_radius,
                                state_.shadow.blur * scale);
  }

  // Clips are already in canvas coordinates. Paint and transform changes
  // cannot move a saved clip. Even a tiny edge change can cross a pixel.
  static bool same_clip(const std::vector<Vec2> &a, const std::vector<Vec2> &b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](Vec2 x, Vec2 y) { return x.x == y.x && x.y == y.y; });
  }

  void set_clip(std::vector<Vec2> clip) {
    if (state_.clip_active && same_clip(state_.clip, clip))
      return;
    state_.clip = std::move(clip);
    state_.clip_active = true;
    apply_clip();
  }

  void apply_rect_clip(float left, float top, float right, float bottom) {
    if (context_.backend() == ::gcanvas::Backend::Vulkan) {
      const auto &m = context_.metrics();
      const double sx = static_cast<double>(m.scale_x) * m.dpi_scale;
      const double sy = static_cast<double>(m.scale_y) * m.dpi_scale;
      const double x0 = (left + m.offset_x) * sx, x1 = (right + m.offset_x) * sx;
      const double y0 = (top + m.offset_y) * sy, y1 = (bottom + m.offset_y) * sy;
      // Only the root target has the context's physical extent. Keep the
      // logical clip in state_ for later intersections and save/restore.
      if (layer_floors_.empty() && sx > 0 && sy > 0) {
        const int width = context_.get_width(), height = context_.get_height();
        if (x1 <= 0 || y1 <= 0 || x0 >= width || y0 >= height)
          return context_.set_rect_mask(0, 0, 0, 0);
        if (x0 <= 0 && y0 <= 0 && x1 >= width && y1 >= height)
          return context_.remove_rect_mask();
      }
      // Vulkan scissors round outwards. Use the same coverage as a painted
      // quad for projected sub-viewports and edges between physical pixels.
      if (m.offset_x != 0 || m.offset_y != 0 ||
          x0 != std::floor(x0) || x1 != std::floor(x1) ||
          y0 != std::floor(y0) || y1 != std::floor(y1)) {
        context_.set_convex_mask({{left, top}, {right, top}, {right, bottom}, {left, bottom}});
        return;
      }
    }
    context_.set_rect_mask(left, top, right - left, bottom - top);
  }

  void apply_clip() {
    if (!state_.clip_active) {
      context_.remove_rect_mask();
      return;
    }
    if (state_.clip.empty()) {
      context_.set_rect_mask(0, 0, 0, 0);
      return;
    }

    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
    if (try_extract_axis_aligned_rect(state_.clip, left, top, right, bottom)) {
      apply_rect_clip(left, top, right, bottom);
      return;
    }

    const std::vector<Vec2> clean = sanitize_convex_polygon(state_.clip);
    if (clean.size() < 3U) {
      context_.set_rect_mask(0, 0, 0, 0);
      return;
    }

    std::vector<::gcanvas::vec2> vertices;
    vertices.reserve(clean.size());
    for (const Vec2 &point : clean) {
      vertices.emplace_back(point.x, point.y);
    }
    context_.set_convex_mask(vertices);
  }

  struct FontRun {
    ::gcanvas::Font *face = nullptr;
    std::string text;
  };

  std::vector<::gcanvas::Font *> resolve_font_chain(const std::string &family, bool bold) const {
    std::vector<::gcanvas::Font *> chain;
    const auto push_unique = [&](::gcanvas::Font *f) {
      if (!f)
        return;
      for (const auto *existing : chain) {
        if (existing == f)
          return;
      }
      chain.push_back(f);
    };
    const auto find_font = [this](const std::string &name) -> ::gcanvas::Font * {
      const auto found = fonts_.find(name);
      return found == fonts_.end() ? nullptr : found->second;
    };
    const auto try_family = [&](const std::string &token) {
      if (token.empty())
        return;
      if (bold) {
        push_unique(find_font(token + "-bold"));
      }
      push_unique(find_font(token));
    };

    std::string_view stack(family);
    while (!stack.empty()) {
      try_family(next_font_family(stack));
    }

    // Standard fallback chain: sans-serif -> CJK -> default embedded font
    try_family("sans-serif");
    try_family("cjk");
    push_unique(&context_.get_default_font());
    return chain;
  }

  static std::vector<FontRun> segment_text_runs(const std::string &text,
                                                const std::vector<::gcanvas::Font *> &chain) {
    if (text.empty() || chain.size() <= 1U) {
      return {{chain.front(), text}};
    }
    bool ascii_only = true;
    for (unsigned char ch : text) {
      if (ch >= 0x80) {
        ascii_only = false;
        break;
      }
    }
    if (ascii_only) {
      return {{chain.front(), text}};
    }

    std::vector<FontRun> runs;
    std::size_t idx = 0;
    while (idx < text.size()) {
      const std::size_t cp_start = idx;
      // Select one face per complete cluster. Modifiers, variation selectors
      // and ZWJ components must reach the same shaper as the base glyph.
      vstr cluster{};
      unicode_scalar base{};
      std::size_t cursor = 0;
      if (unicode_text::next_cluster(text, &idx, &cluster) != SALTS_UNICODE_OK ||
          unicode_utf8_next(cluster, &cursor, &base) != SALTS_UNICODE_OK) {
        // Delegate invalid UTF-8 directly to gCanvas for strict error behavior.
        return {{chain.front(), text}};
      }
      const char32_t cp = base.value;
      ::gcanvas::Font *picked = chain.front();
      if (cp != U' ' && cp != U'\t' && cp != U'\n' && cp != U'\r') {
        for (auto *candidate : chain) {
          if (candidate->has_glyph(cp)) {
            picked = candidate;
            break;
          }
        }
      } else if (!runs.empty()) {
        picked = runs.back().face;
      }
      if (!runs.empty() && runs.back().face == picked) {
        runs.back().text.append(text.data() + cp_start, idx - cp_start);
      } else {
        runs.push_back({picked, text.substr(cp_start, idx - cp_start)});
      }
    }
    if (runs.empty()) {
      runs.push_back({chain.front(), text});
    }
    return runs;
  }

  ::gcanvas::Font *resolve_font(const std::string &family, bool bold) const {
    return resolve_font_chain(family, bold).front();
  }

  ::gcanvas::Image &raster_image(const std::string &src) {
    auto found = images_.find(src);
    if (found == images_.end()) {
      auto &image = context_.create_image(src);
      found = images_.emplace(src, &image).first;
    }
    return *found->second;
  }

  template <typename Loader>
  void draw_svg_impl(const std::string &source_key, float x, float y, float width, float height,
                     Loader &&loader) {
    require_non_negative_size(width, height, "SVG");
    validate_sampled_shadow();
    const std::string cache_key =
        source_key + "|" + std::to_string(width) + "|" + std::to_string(height);
    auto found = svg_images_.find(cache_key);
    int image_width = 0;
    int image_height = 0;

    if (found == svg_images_.end()) {
      auto document = loader();
      if (!document) {
        return;
      }

      constexpr float max_dimension = static_cast<float>((std::numeric_limits<int>::max)());
      if (width > max_dimension || height > max_dimension) {
        throw std::length_error("gCanvas SVG dimensions exceed PlutoSVG limits");
      }
      const int target_width =
          width > 0.0f ? (std::max)(1, static_cast<int>(std::lround(width))) : -1;
      const int target_height =
          height > 0.0f ? (std::max)(1, static_cast<int>(std::lround(height))) : -1;
      ::gcanvas::SvgBitmap bitmap = document->rasterize(target_width, target_height);
      if (bitmap.empty()) {
        return;
      }

      image_width = bitmap.width;
      image_height = bitmap.height;
      ::gcanvas::Image &image = context_.create_image(bitmap.width, bitmap.height, 4,
                                                      bitmap.rgba.data(), bitmap.rgba.size());
      found = svg_images_.emplace(cache_key, &image).first;
    } else {
      image_width = found->second->get_width();
      image_height = found->second->get_height();
    }

    const float draw_width = width > 0.0f ? width : static_cast<float>(image_width);
    const float draw_height = height > 0.0f ? height : static_cast<float>(image_height);
    if (has_shadow() && !state_.shadow.inset) {
      prepare_sampled_shadow();
      context_.draw_image_shadow(x, y, draw_width, draw_height, *found->second,
                                 state_.shadow.blur * shadow_effect_scale(state_.transform),
                                 sampled_shadow_spread(), shadow_transform());
    }
    context_.set_fill_color(to_color(Color::White, state_.alpha));
    if (has_blur()) {
      context_.draw_image_blur(x, y, draw_width, draw_height, *found->second,
                               transformed_blur_radius(state_.transform, state_.blur),
                               to_transform(state_.transform));
    } else {
      context_.draw_image(x, y, draw_width, draw_height, *found->second,
                          to_transform(state_.transform), true);
    }
    if (has_shadow() && state_.shadow.inset) {
      prepare_sampled_shadow();
      const Vec2 offset = transformed_shadow_offset(state_.transform, state_.shadow);
      context_.draw_image_inset_shadow(x, y, draw_width, draw_height, *found->second, offset.x,
                                       offset.y,
                                       state_.shadow.blur * shadow_effect_scale(state_.transform),
                                       sampled_shadow_spread(), to_transform(state_.transform));
    }
  }

  ::gcanvas::Context &context_;
  State state_;
  std::vector<State> state_stack_;
  std::vector<std::size_t> layer_floors_;
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
  ::gcanvas::Material *image_tint_material_ = nullptr; // owned by Context
#endif
  std::unordered_map<std::string, ::gcanvas::Image *> images_;
  std::unordered_map<std::string, ::gcanvas::Image *> svg_images_;
  std::unordered_map<std::string, ::gcanvas::Font *> fonts_;
  float width_ = 0.0f;
  float height_ = 0.0f;
  bool frame_active_ = false;
};

} // namespace

std::unique_ptr<Renderer> create_renderer(::gcanvas::Context &context) {
  return std::make_unique<GCanvasRenderer>(context);
}

bool register_font_data(Renderer &renderer, const std::string &family,
                        const unsigned char *data, std::size_t size) {
  return dynamic_cast<GCanvasRenderer &>(renderer).register_font_data(family, data, size);
}

std::array<Color, 9> image_palette(Renderer &renderer, const std::string &source) {
  return dynamic_cast<GCanvasRenderer &>(renderer).image_palette(source);
}

void update_rgba_image(Renderer &renderer, const std::string &name, int width, int height,
                       const std::uint8_t *pixels, std::size_t bytes) {
  dynamic_cast<GCanvasRenderer &>(renderer).update_rgba_image(name, width, height, pixels, bytes);
}

} // namespace gUIkits::graphics::gcanvas
