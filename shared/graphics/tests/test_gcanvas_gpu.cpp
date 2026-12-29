#include <charts/ui/plot_scene.h>
#include <gUIkits/tree/shape.h>
#include <gUIkits/tree/text.h>
#include "graphics/gcanvas.h"

#include <gcanvas/window.hpp>
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
#include <gcanvas/shader.hpp>
#include <fstream>
#include <filesystem>
#include <iostream>
#endif
#include <tinytest.hpp>
#if defined(GUIKITS_MIXED_GPU_TESTS)
#undef group
#include <gUIkits/render_command.h>
#include <gUIkits/renderer.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr int kCanvasWidth = 320;
constexpr int kCanvasHeight = 160;

struct Pixel {
  std::uint8_t r;
  std::uint8_t g;
  std::uint8_t b;
  std::uint8_t a;
};

Pixel sample_pixel(const std::vector<std::uint8_t>& pixels, gcanvas::Backend backend,
                   int x, int y) {
  if (x < 0 || y < 0 || x >= kCanvasWidth || y >= kCanvasHeight ||
      pixels.size() != static_cast<std::size_t>(kCanvasWidth * kCanvasHeight * 4)) {
    throw std::out_of_range("invalid gCanvas pixel sample");
  }
  // glReadPixels starts at the lower-left row; Vulkan copies swapchain rows top-down.
  const int storage_y = backend == gcanvas::Backend::OpenGL ? kCanvasHeight - 1 - y : y;
  const std::size_t offset =
      static_cast<std::size_t>((storage_y * kCanvasWidth + x) * 4);
  return {pixels[offset], pixels[offset + 1], pixels[offset + 2], pixels[offset + 3]};
}

bool is_background(Pixel pixel) {
  constexpr std::uint8_t tolerance = 8;
  return pixel.r <= tolerance && pixel.g <= tolerance && pixel.b <= tolerance &&
         pixel.a >= 247;
}

bool is_red(Pixel pixel) {
  return pixel.r >= 235 && pixel.g >= 35 && pixel.g <= 70 && pixel.b >= 35 &&
         pixel.b <= 70;
}

bool is_green(Pixel pixel) {
  return pixel.r < 20 && pixel.g > 235 && pixel.b < 20;
}

bool is_half_green(Pixel pixel) {
  return pixel.r >= 15 && pixel.r <= 40 && pixel.g >= 85 && pixel.g <= 120 &&
         pixel.b >= 35 && pixel.b <= 70;
}

bool is_blue(Pixel pixel) {
  return pixel.r >= 35 && pixel.r <= 70 && pixel.g >= 80 && pixel.g <= 125 &&
         pixel.b >= 235;
}

bool region_has_text(const std::vector<std::uint8_t>& pixels, gcanvas::Backend backend) {
  for (int y = 30; y < 55; ++y) {
    for (int x = 198; x < 245; ++x) {
      const Pixel pixel = sample_pixel(pixels, backend, x, y);
      if (pixel.r > 40 && pixel.g > 40 && pixel.b > 40) {
        return true;
      }
    }
  }
  return false;
}

template <typename Predicate>
bool region_has_pixel(const std::vector<std::uint8_t>& pixels, gcanvas::Backend backend,
                      int minimum_x, int minimum_y, int maximum_x, int maximum_y,
                      Predicate&& predicate) {
  for (int y = minimum_y; y < maximum_y; ++y) {
    for (int x = minimum_x; x < maximum_x; ++x) {
      if (predicate(sample_pixel(pixels, backend, x, y))) {
        return true;
      }
    }
  }
  return false;
}

std::size_t count_bright_pixels(const std::vector<std::uint8_t>& pixels,
                                gcanvas::Backend backend, int minimum_x, int minimum_y,
                                int maximum_x, int maximum_y) {
  std::size_t count = 0;
  for (int y = minimum_y; y < maximum_y; ++y) {
    for (int x = minimum_x; x < maximum_x; ++x) {
      const Pixel pixel = sample_pixel(pixels, backend, x, y);
      if (pixel.r > 180 && pixel.g > 180 && pixel.b > 180) {
        ++count;
      }
    }
  }
  return count;
}

gUIkits::tree::Scene::RawPtr build_clip_scene(gUIkits::tree::ArenaAllocator& arena) {
  auto scene = gUIkits::tree::Scene::create(static_cast<float>(kCanvasWidth),
                                   static_cast<float>(kCanvasHeight), arena);
  auto clipper = gUIkits::tree::Group::create(arena);
  clipper->set_position(80.0f, 80.0f);
  clipper->set_layout_width(20.0f);
  clipper->set_layout_height(16.0f);
  clipper->set_clip(true);
  scene->add_child(clipper);

  auto inside = gUIkits::tree::Shape::create(arena);
  inside->set_rect(12.0f, 12.0f);
  inside->set_fill(gUIkits::graphics::Color{1.0f, 0.2f, 0.2f, 1.0f});
  clipper->add_child(inside);

  auto outside = gUIkits::tree::Shape::create(arena);
  outside->set_position(24.0f, 0.0f);
  outside->set_rect(12.0f, 12.0f);
  outside->set_fill(gUIkits::graphics::Color{0.2f, 0.8f, 0.4f, 1.0f});
  clipper->add_child(outside);
  return scene;
}

gUIkits::tree::Scene::RawPtr build_shadow_scene(gUIkits::tree::ArenaAllocator& arena) {
  auto scene = gUIkits::tree::Scene::create(static_cast<float>(kCanvasWidth),
                                   static_cast<float>(kCanvasHeight), arena);

  auto rect = gUIkits::tree::Shape::create(arena);
  rect->set_position(40.0f, 60.0f);
  rect->set_rect(24.0f, 16.0f, 3.0f);
  rect->set_fill(gUIkits::graphics::Color::White);
  gUIkits::graphics::Shadow rect_shadow = gUIkits::graphics::Shadow::drop(
      8.0f, 0.0f, 6.0f, gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f});
  rect_shadow.spread = 2.0f;
  rect->set_shadow(rect_shadow);
  scene->add_child(rect);

  auto circle = gUIkits::tree::Shape::create(arena);
  circle->set_position(110.0f, 70.0f);
  circle->set_circle(10.0f);
  circle->set_fill(gUIkits::graphics::Color::White);
  gUIkits::graphics::Shadow circle_shadow = gUIkits::graphics::Shadow::drop(
      0.0f, 8.0f, 5.0f, gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f});
  circle_shadow.spread = 2.0f;
  circle->set_shadow(circle_shadow);
  scene->add_child(circle);
  return scene;
}

std::vector<std::uint8_t> render_scene(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                                       gUIkits::tree::Scene::RawPtr scene) {
  renderer.begin_frame(static_cast<float>(kCanvasWidth),
                       static_cast<float>(kCanvasHeight), 1.0f);
  renderer.clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  scene->render(renderer);
  renderer.end_frame();
  auto pixels = context.read_pixels();
  context.present_frame();
  return pixels;
}

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
void validate_image_tint(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                         gcanvas::Backend backend) {
  const std::string source = "flex-gcanvas-image-tint-white.ppm";
  {
    std::ofstream out(source, std::ios::binary | std::ios::trunc);
    out << "P6\n2 2\n255\n";
    const unsigned char white[12] = {
        255,255,255,255,255,255,255,255,255,255,255,255};
    out.write(reinterpret_cast<const char*>(white), sizeof(white));
    if (!out) throw std::runtime_error("cannot write image tint test fixture");
  }
  check_true(renderer.capabilities().image_tint);
  // Establish the ordinary image baseline using an actual draw on both
  // backends: GL realizes its default material at initialization, whereas
  // Vulkan realizes it on first use. Count only the *additional* effect
  // resources below, without weakening the exact +1 or steady-state checks.
  renderer.begin_frame(static_cast<float>(kCanvasWidth),
                       static_cast<float>(kCanvasHeight), 1.0f);
  renderer.clear({0,0,0,1});
  renderer.draw_image(source, 70, 10, 20, 20);
  renderer.end_frame();
  const auto baseline_pixels = context.read_pixels();
  context.present_frame();
  const auto baseline_white = sample_pixel(baseline_pixels, backend, 80, 20);
  check_true(baseline_white.r >= 247 && baseline_white.g >= 247 &&
             baseline_white.b >= 247);
  const auto initial = context.shader_runtime_stats();
  auto draw = [&] {
    renderer.begin_frame(static_cast<float>(kCanvasWidth),
                         static_cast<float>(kCanvasHeight), 1.0f);
    renderer.clear({0,0,0,1});
    renderer.draw_image_tinted(source, 10, 10, 20, 20, {1,0,0,1});
    renderer.save();
    renderer.set_global_alpha(0.5f);
    renderer.clip_rect(40, 10, 10, 20);
    renderer.draw_image_tinted(source, 40, 10, 20, 20, {0,1,0,0.5f});
    renderer.restore();
    renderer.draw_image(source, 70, 10, 20, 20);
    renderer.end_frame();
    auto pixels = context.read_pixels();
    context.present_frame();
    return pixels;
  };
  auto pixels = draw();
  const auto red = sample_pixel(pixels, backend, 20, 20);
  const auto green = sample_pixel(pixels, backend, 45, 20);
  const auto white = sample_pixel(pixels, backend, 80, 20);
  check_true(red.r >= 247 && red.g <= 8 && red.b <= 8);
  check_true(green.g >= 58 && green.g <= 70 && green.r <= 8 && green.b <= 8);
  check_true(is_background(sample_pixel(pixels, backend, 55, 20)));
  check_true(white.r >= 247 && white.g >= 247 && white.b >= 247);
  const auto first = context.shader_runtime_stats();
  check_equal(first.materials, initial.materials + 1U);
  check_equal(first.shaders, initial.shaders + 1U);
  pixels = draw();
  const auto second = context.shader_runtime_stats();
  check_equal(second.materials, first.materials);
  check_equal(second.shaders, first.shaders);
  check_equal(second.programs_created, first.programs_created);
  check_equal(second.pipelines_created, first.pipelines_created);
  check_true(sample_pixel(pixels, backend, 20, 20).r >= 247);
  std::filesystem::remove(source);
}
#endif

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
void validate_isolated_layers(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                              gcanvas::Backend backend) {
  using gUIkits::graphics::Color;
  using gUIkits::graphics::Paint;
  check_true(renderer.capabilities().isolated_layers);
  renderer.validate_layer_plan(kCanvasWidth, kCanvasHeight, 1, 2, 3);
  check_throws_as(renderer.validate_layer_plan(kCanvasWidth, kCanvasHeight, 1, 17, 17),
                  std::length_error);
  renderer.begin_frame(kCanvasWidth, kCanvasHeight, 1);
  renderer.clear({0, 0, 0, 1});
  const auto rect = [&](float x, float y, float w, float h, Color color) {
    renderer.draw_rect(x, y, w, h, 0, Paint::solid(color), Paint::none(), 0);
  };
  renderer.save();
  renderer.clip_rect(0, 0, 40, 40);
  renderer.begin_layer(0.5f);
  rect(2, 2, 24, 24, {1, 0, 0, 0.5f});
  renderer.begin_layer(0.5f);
  check_throws_as(renderer.restore(), std::logic_error);
  renderer.clip_rect(0, 0, 50, 20);
  rect(14, 2, 36, 24, {0, 0, 1, 1});
  renderer.translate(70, 0); // child transform cannot leak into its parent
  renderer.end_layer();
  rect(28, 22, 10, 10, {0, 1, 0, 1});
  renderer.end_layer();
  rect(34, 4, 14, 8, {1, 1, 0, 1}); // parent clip remains active
  renderer.restore();
  renderer.begin_layer(0.25f);
  rect(2, 50, 10, 10, {1, 1, 1, 1});
  renderer.end_layer();
  renderer.end_frame();
  const auto pixels = context.read_pixels();
  context.present_frame();
  const auto expect = [&](int x, int y, int r, int g, int b) {
    const auto p = sample_pixel(pixels, backend, x, y);
    check_true(std::abs(static_cast<int>(p.r) - r) <= 3 &&
               std::abs(static_cast<int>(p.g) - g) <= 3 &&
               std::abs(static_cast<int>(p.b) - b) <= 3 && p.a >= 250);
  };
  expect(8, 8, 64, 0, 0);
  expect(20, 8, 32, 0, 64);
  expect(30, 8, 0, 0, 64);
  expect(30, 27, 0, 128, 0);
  expect(37, 8, 255, 255, 0);
  expect(45, 8, 0, 0, 0);
  expect(8, 55, 64, 64, 64);
}

void validate_gaussian_layers(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                              gcanvas::Backend backend) {
  check_true(renderer.capabilities().gaussian_layers);
  renderer.validate_layer_plan(kCanvasWidth, kCanvasHeight, 1, 1, 1, 1);
  check_throws_as(renderer.validate_layer_plan(kCanvasWidth, kCanvasHeight, 1, 1, 1, 2),
                  std::invalid_argument);
  renderer.begin_frame(kCanvasWidth, kCanvasHeight, 1);
  renderer.clear({0,0,0,1});
  renderer.begin_gaussian_layer(0.5f);
  renderer.draw_rect(8,8,1,1,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,1,1,1}),gUIkits::graphics::Paint::none(),0);
  renderer.end_layer();
  renderer.end_frame();
  const auto pixels = context.read_pixels();
  context.present_frame();
  double weights[5]{}, sum = 0;
  for (int k = -2; k <= 2; ++k) sum += weights[k+2] = std::exp(-0.5*k*k);
  for (auto& w : weights) w /= sum;
  for (int y = 4; y <= 12; ++y) {
    for (int x = 4; x <= 12; ++x) {
      const int dx = x-8, dy = y-8;
      const int expected = std::abs(dx)<=2 && std::abs(dy)<=2
        ? static_cast<int>(std::lround(0.5 * std::lround(
            std::lround(255.0*weights[dx+2])*weights[dy+2]))) : 0;
      const auto p = sample_pixel(pixels, backend, x, y);
      check_true(std::abs(static_cast<int>(p.r)-expected)<=3 &&
                 std::abs(static_cast<int>(p.g)-expected)<=3 &&
                 std::abs(static_cast<int>(p.b)-expected)<=3 && p.a>=250);
    }
  }
}

void validate_variable_gaussian_layers(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                                       gcanvas::Backend backend) {
  check_true(renderer.capabilities().variable_gaussian_layers);
  const auto saved = context.metrics();
  struct Case { float dpi, logical; };
  // Keep the physical framebuffer unchanged. Both integral and fractional
  // support are evaluated, including ceil(radius) with unrounded sigma.
  const Case cases[] = {{2.0f, 2.0f}, {2.0f, 1.375f}, {1.25f, 2.5f}};
  for (const auto& entry : cases) {
    const int lw = static_cast<int>(kCanvasWidth / entry.dpi);
    const int lh = static_cast<int>(kCanvasHeight / entry.dpi);
    context.set_metrics({lw, lh, 1.0f, 1.0f, 0.0f, 0.0f, entry.dpi});
    renderer.validate_layer_plan(static_cast<float>(lw), static_cast<float>(lh),
                                 1, 1, 1, 0, 1, entry.logical);
    check_throws_as(renderer.validate_layer_plan(static_cast<float>(lw),
                    static_cast<float>(lh), 1, 1, 1, 0, 1, 8.0f / entry.dpi + .25f),
                    std::invalid_argument);
    renderer.begin_frame(static_cast<float>(lw), static_cast<float>(lh), 1);
    renderer.clear({0,0,0,1});
    renderer.begin_gaussian_layer(1.0f, entry.logical);
    renderer.draw_rect(10.0f / entry.dpi, 10.0f / entry.dpi,
                       1.0f / entry.dpi, 1.0f / entry.dpi, 0,
                       gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,1,1,1}),gUIkits::graphics::Paint::none(),0);
    renderer.end_layer();
    renderer.end_frame();
    const auto pixels = context.read_pixels();
    context.present_frame();
    const double physical = static_cast<double>(entry.logical) * entry.dpi;
    const int radius = static_cast<int>(std::ceil(physical));
    const double sigma = physical * .5;
    double sum = 0.0;
    const auto weight = [sigma](int k) {
      const auto q = static_cast<double>(k) / sigma;
      return std::exp(-0.5*q*q);
    };
    for (int k = -radius; k <= radius; ++k) sum += weight(k);
    for (int y = 2; y <= 18; ++y)
      for (int x = 2; x <= 18; ++x) {
        const int dx = x-10, dy = y-10;
        const int expected = std::abs(dx)<=radius && std::abs(dy)<=radius
          ? static_cast<int>(std::lround(std::lround(255.0*weight(dx)/sum)*weight(dy)/sum))
          : 0;
        const auto p = sample_pixel(pixels, backend, x, y);
        check_true(std::abs(static_cast<int>(p.r)-expected)<=3 &&
                   std::abs(static_cast<int>(p.g)-expected)<=3 &&
                   std::abs(static_cast<int>(p.b)-expected)<=3 && p.a>=250);
      }
  }
  context.set_metrics({kCanvasWidth / 2, kCanvasHeight / 2, 1.0f, .5f,
                       0.0f, 0.0f, 2.0f});
  check_throws_as(renderer.validate_layer_plan(kCanvasWidth/2, kCanvasHeight/2, 1,
                                               1, 1, 0, 1, 2.0f),
                  std::invalid_argument);
  context.set_metrics(saved);
}

void validate_local_gaussian_selection(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer) {
  const auto saved = context.metrics();
  // Borrowed metrics override the Flex pixel_ratio. Compare the entire
  // framebuffer, then verify actual local allocation rather than a hint.
  for (const float dpi : {1.0f, 1.25f, 2.0f}) {
    const int lw = static_cast<int>(kCanvasWidth/dpi);
    const int lh = static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1.0f,1.0f,0.0f,0.0f,dpi});
    const gUIkits::graphics::LocalLayerSource source{20,15,32,25};
    const auto plan = renderer.select_local_gaussian_layer(
        static_cast<float>(lw),static_cast<float>(lh),1,0.75f,false,2.0f,source);
    check_true(plan.has_value());
    if (!plan) continue;
    const auto draw = [&](bool local) {
      renderer.begin_frame(static_cast<float>(lw),static_cast<float>(lh),1);
      renderer.clear({0,0,0,1});
      if (local) renderer.begin_local_gaussian_layer(.75f,false,2.0f,*plan);
      else renderer.begin_gaussian_layer(.75f,2.0f);
      renderer.draw_rect(20,15,12,10,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,0,0,1}),
                         gUIkits::graphics::Paint::none(),0);
      renderer.end_layer();
      renderer.end_frame();
      auto pixels = context.read_pixels();
      context.present_frame();
      return pixels;
    };
    const auto full = draw(false);
    const auto local = draw(true);
    check_equal(full.size(),local.size());
    if (full.size() == local.size()) {
      std::size_t mismatches = 0;
      for (std::size_t i=0;i<full.size();++i)
        if (std::abs(static_cast<int>(full[i])-static_cast<int>(local[i]))>2) ++mismatches;
      check_equal(mismatches,std::size_t{0});
    }
    const auto limits = context.layer_limits();
    check_true(limits.retained_local_pixels > 0U);
    check_true(limits.retained_local_pixels <
        2U * static_cast<std::size_t>(kCanvasWidth*kCanvasHeight));
  }
  context.set_metrics(saved);
}

void validate_mixed_local_gaussian_selection(gcanvas::Context& context,
                                              gUIkits::graphics::Renderer& renderer,
                                              gcanvas::Backend backend) {
  const std::string image = "flex-gcanvas-local-image.ppm";
  {
    std::ofstream out(image, std::ios::binary | std::ios::trunc);
    out << "P6\n2 2\n255\n";
    const unsigned char rgb[12] = {0,255,255,0,128,255,0,192,128,0,255,128};
    out.write(reinterpret_cast<const char*>(rgb), sizeof(rgb));
    if (!out) throw std::runtime_error("cannot write local image fixture");
  }
  const auto saved = context.metrics();
  std::size_t total_mismatches = 0;
  for (const float dpi : {1.0f,1.25f,2.0f}) {
    const int lw = static_cast<int>(kCanvasWidth/dpi);
    const int lh = static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1.0f,1.0f,0.0f,0.0f,dpi});
    const gUIkits::graphics::LocalLayerSource source{20,15,44.25f,28.75f};
    const auto plan = renderer.select_local_gaussian_layer(
        static_cast<float>(lw),static_cast<float>(lh),1,0.75f,false,2.0f,source);
    check_true(plan.has_value());
    if (!plan) continue;
    // Keep the original fractional mixed case and its tolerance exactly.
    // Always isolate source draws, a different allocation origin and
    // nearby image edges on the same physical surface. Every comparison
    // uses the same full-frame oracle and same per-component tolerance.
    const auto draw = [&](bool local, const gUIkits::graphics::LocalLayerSelection& selected,
                          bool rounded, bool raster, float delta) {
      renderer.begin_frame(static_cast<float>(lw),static_cast<float>(lh),1);
      renderer.clear({0,0,0,1});
      if (local) renderer.begin_local_gaussian_layer(.75f,false,2.0f,selected);
      else renderer.begin_gaussian_layer(.75f,2.0f);
      if (rounded)
        renderer.draw_rect(20,15,12,10,3,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,0,0,1}),
                           gUIkits::graphics::Paint::none(),0);
      if (raster) {
        renderer.save();
        renderer.translate(3.5f,-2.25f);
        renderer.set_global_alpha(.6f);
        renderer.draw_image(image,24.75f+delta,21.5f+delta,16,9.5f);
        renderer.restore();
      }
      renderer.end_layer();
      renderer.end_frame();
      auto pixels = context.read_pixels();
      context.present_frame();
      return pixels;
    };
    const auto compare = [&](const char* name, const auto& full, const auto& local,
                             const gUIkits::graphics::LocalLayerSelection& selected) {
      check_equal(full.size(),local.size());
      if (full.size() != local.size()) return false;
      std::size_t mismatches = 0;
      int max_delta = 0;
      int min_x = kCanvasWidth, min_y = kCanvasHeight, max_x = -1, max_y = -1;
      for (std::size_t i=0;i<full.size();++i) {
        const int error = std::abs(static_cast<int>(full[i])-static_cast<int>(local[i]));
        max_delta = (std::max)(max_delta,error);
        if (error <= 2) continue;
        const int px = static_cast<int>((i/4U)%kCanvasWidth);
        const int row = static_cast<int>((i/4U)/kCanvasWidth);
        const int py = backend == gcanvas::Backend::OpenGL ? kCanvasHeight-1-row : row;
        min_x = (std::min)(min_x,px);
        min_y = (std::min)(min_y,py);
        max_x = (std::max)(max_x,px);
        max_y = (std::max)(max_y,py);
        if (mismatches < 8U)
          std::cerr << "local paint diff " << name << " dpi=" << dpi
                    << " xy=" << px << "," << py << " channel=" << i%4U
                    << " full=" << static_cast<int>(full[i])
                    << " local=" << static_cast<int>(local[i]) << "\n";
        ++mismatches;
      }
      std::cerr << "local paint compare " << name << " backend="
                << (backend == gcanvas::Backend::OpenGL ? "GL" : "Vulkan")
                << " dpi=" << dpi << " source=" << selected.x0 << "," << selected.y0
                << "," << selected.x1 << "," << selected.y1
                << " count=" << mismatches << " max_delta=" << max_delta
                << " diff_bbox=" << min_x << "," << min_y << "," << max_x << "," << max_y
                << "\n";
      // TinyTest assertions terminate this spec on failure. Defer the
      // mismatch assertion until all same-oracle isolation probes and DPI
      // cases have actually executed; do not lose the original RED.
      total_mismatches += mismatches;
      return mismatches == 0U;
    };
    const auto full = draw(false,*plan,true,true,0);
    const auto local = draw(true,*plan,true,true,0);
    compare("mixed-original",full,local,*plan);
    const auto visible = sample_pixel(full,backend,static_cast<int>(39*dpi),
                                      static_cast<int>(23*dpi));
    check_true(visible.g > 20 && visible.b > 20);
    {
      // Same source region, filter, viewport size and resource profile:
      // isolate coverage of the two actual source primitives.
      const auto rounded_full = draw(false,*plan,true,false,0);
      const auto rounded_local = draw(true,*plan,true,false,0);
      compare("rounded-only",rounded_full,rounded_local,*plan);
      const auto image_full = draw(false,*plan,false,true,0);
      const auto image_local = draw(true,*plan,false,true,0);
      compare("image-only",image_full,image_local,*plan);
      // An enlarged source proof moves the allocation origin while keeping
      // the painted content exactly unchanged.
      const auto expanded = renderer.select_local_gaussian_layer(
          static_cast<float>(lw),static_cast<float>(lh),1,.75f,false,2.0f,
          gUIkits::graphics::LocalLayerSource{17,12,47.25f,31.75f});
      check_true(expanded.has_value());
      if (expanded)
        compare("mixed-expanded-bound",full,draw(true,*expanded,true,true,0),*expanded);
      // Exercise neighboring image edge positions within the same
      // conservative enlarged source proof.
      if (expanded) {
        for (const float delta : {-.125f,.125f}) {
          const auto shifted_full = draw(false,*expanded,true,true,delta);
          const auto shifted_local = draw(true,*expanded,true,true,delta);
          compare(delta < 0 ? "mixed-negative-edge" : "mixed-positive-edge",
                  shifted_full,shifted_local,*expanded);
        }
      }
    }
    const auto limits = context.layer_limits();
    check_true(limits.retained_local_pixels > 0U);
    check_true(limits.retained_local_pixels <
        2U * static_cast<std::size_t>(kCanvasWidth*kCanvasHeight));
  }
  context.set_metrics(saved);
  std::filesystem::remove(image);
  check_equal(total_mismatches,std::size_t{0});
}

void validate_prepared_local_text(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer) {
  const auto saved = context.metrics();
  const std::string text = "j W\nFlex";
  const auto transform = gUIkits::graphics::make_translation(3.25f,-1.5f);
  for (const float dpi : {1.0f,1.25f,2.0f}) {
    const int lw = static_cast<int>(kCanvasWidth/dpi);
    const int lh = static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1.0f,1.0f,0.0f,0.0f,dpi});
    const auto proof = renderer.prepare_local_text(text,10.25f,6.5f,
                                                   "sans-serif",18,false,transform,gUIkits::graphics::Color::White,1.0f,{},{});
    check_true(proof.has_value());
    if (!proof) continue;
    const gUIkits::graphics::LocalLayerSource source{
      (std::min)(proof->source.left,10.0f),(std::min)(proof->source.top,10.0f),
      (std::max)(proof->source.right,24.0f),(std::max)(proof->source.bottom,23.0f)};
    const auto plan = renderer.select_local_gaussian_layer(lw,lh,1,.75f,false,2.0f,source);
    check_true(plan.has_value());
    if (!plan) continue;
    const auto draw = [&](bool local) {
      renderer.begin_frame(lw,lh,1);
      renderer.clear({0,0,0,1});
      if (local) renderer.begin_local_gaussian_layer(.75f,false,2.0f,*plan);
      else renderer.begin_gaussian_layer(.75f,2.0f);
      renderer.draw_rect(10,10,14,13,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,0,0,1}),
                         gUIkits::graphics::Paint::none(),0);
      renderer.set_transform(transform);
      if (local) proof->replay(renderer);
      else renderer.draw_text(text,10.25f,6.5f,"sans-serif",18,false,gUIkits::graphics::Color::White);
      renderer.end_layer();
      renderer.end_frame();
      auto pixels=context.read_pixels();
      context.present_frame();
      return pixels;
    };
    const auto full=draw(false);
    const auto local=draw(true);
    check_equal(full.size(),local.size());
    if (full.size()==local.size()) {
      std::size_t mismatch=0, glyph_signal=0;
      for (std::size_t i=0;i<full.size();++i) {
        if (std::abs(static_cast<int>(full[i])-static_cast<int>(local[i]))>2) ++mismatch;
        // The solid red source contributes no green: ensure visible text.
        if (i%4==1 && full[i]>2) ++glyph_signal;
      }
      check_true(glyph_signal>0U);
      check_equal(mismatch,std::size_t{0});
    }
    const auto limits=context.layer_limits();
    check_true(limits.retained_local_pixels>0U);
    check_true(limits.retained_local_pixels<2U*static_cast<std::size_t>(kCanvasWidth*kCanvasHeight));
  }
  context.set_metrics(saved);
}
#if defined(GUIKITS_MIXED_GPU_TESTS)
// Exercise the actual command compiler/selection/replay path. Full oracle
// emits the identical drawing sequence directly through the native adapter.
void validate_mixed_command_replay(gcanvas::Context& context, gUIkits::graphics::Renderer& native,
                                   gcanvas::Backend backend) {
  const std::string image = "guikits-mixed-command-image.ppm";
  {
    std::ofstream out(image,std::ios::binary|std::ios::trunc);
    out << "P6\n2 2\n255\n";
    const unsigned char rgb[12]={0,255,255,0,128,255,0,192,128,0,255,128};
    out.write(reinterpret_cast<const char*>(rgb),sizeof(rgb));
    if (!out) throw std::runtime_error("cannot create mixed command fixture");
  }
  const auto saved=context.metrics();
  gUIkits::Renderer facade(&native);
  std::size_t total_mismatches=0;
  for (const float dpi : {1.0f,1.25f,2.0f}) {
    const int lw=static_cast<int>(kCanvasWidth/dpi);
    const int lh=static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1,1,0,0,dpi});
    for (const int mode : {0,1,2}) {
    const bool with_path=mode!=0, affine=mode==2;
    for (const float shift : {0.0f,11.5f}) {
      // The root marker and parent clip are not part of the isolated source.
      const auto root = [&](auto& target) {
        target.clear(gUIkits::graphics::Color{0,0,0,1});
        target.draw_rect(3,3,6,6,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{0,0,1,1}),
                         gUIkits::graphics::Paint::none(),0);
        target.clip_rect(10,8,108,68);
      };
      const auto child = [&](auto& target) {
        target.save();
        target.translate(shift,0);
        target.save();
        if (affine) {
          target.translate(26,20);
          target.rotate(11);
          target.scale(.95f,1.05f);
          target.translate(-26,-20);
        }
        if (affine) {
          gUIkits::graphics::LinearGradient red(.20f,.15f,.32f,.25f);
          red.add_stop(0,gUIkits::graphics::Color{1,0,0,1});
          red.add_stop(1,gUIkits::graphics::Color{1,.12f,0,1});
          target.draw_rect(20,15,12,10,3,gUIkits::graphics::Paint(red),
                           gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,.3f,0,1}),1.5f);
        } else {
          target.draw_rect(20,15,12,10,3,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,0,0,1}),
                           gUIkits::graphics::Paint::none(),0);
        }
        target.restore();
        target.save();
        target.translate(3.5f,-2.25f);
        if (affine) {
          target.translate(32,26);
          target.rotate(-9);
          target.scale(1.05f,.95f);
          target.translate(-32,-26);
        }
        target.set_global_alpha(.6f);
        if (affine) {
          target.set_shadow(gUIkits::graphics::Shadow::drop(2,3,1,gUIkits::graphics::Color{0,1,1,.6f}));
          target.set_blur(gUIkits::graphics::BlurFilter(1));
          target.draw_image(image,24.75f,21.5f,16,9.5f);
        } else target.draw_image(image,24.75f,21.5f,16,9.5f);
        target.restore();
        target.save();
        target.translate(3.25f,-1.5f);
        if (affine) {
          target.translate(64,24);
          target.rotate(-7);
          target.scale(.95f,1.05f);
          target.translate(-64,-24);
        }
        if (affine) {
          target.set_shadow(gUIkits::graphics::Shadow::inner(1,1,1,gUIkits::graphics::Color{.5f,.5f,.5f,.4f}));
          target.set_blur(gUIkits::graphics::BlurFilter(.75f));
        }
        target.draw_text("j W\nFlex",46.25f,9.5f,"sans-serif",15,false,gUIkits::graphics::Color::White);
        target.restore();
        if (with_path) {
          target.save();
          target.set_global_alpha(.65f);
          if (affine) {
            // Set an actual shear, including the inherited shift, then
            // compose rotate/nonuniform scale/translate in local space.
            auto m=gUIkits::graphics::make_translation(shift+30,52);
            m.data[1]=.125f;
            target.set_transform(m);
            target.rotate(11);
            target.scale(.95f,1.05f);
            target.translate(-30,-52);
          }
          gUIkits::graphics::LinearGradient gradient(.20f,.44f,.40f,.61f);
          gradient.add_stop(0.0f,gUIkits::graphics::Color{1,0,1,1});
          gradient.add_stop(1.0f,gUIkits::graphics::Color{1,0,.4f,1});
          const std::string path="M 20 44 C 24 39 35 42 40 48 L 37 61 Q 28 66 20 58 Z";
          target.fill_path(path,gUIkits::graphics::Paint(gradient));
          target.stroke_path(path,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,1,0,1}),2.5f);
          if (affine) {
            target.draw_circle(48,52,4,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{0,1,0,1}),
                               gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White),1);
            target.draw_ellipse(62,53,6,3,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{0,0,1,1}),
                                gUIkits::graphics::Paint::none(),0);
            target.draw_line(50,63,68,63,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,1,0,1}),2);
          }
          target.restore();
        }
        target.restore();
      };
      gUIkits::RenderCommandList commands(facade.capabilities());
      commands.begin_frame({static_cast<float>(lw),static_cast<float>(lh),dpi});
      root(commands);
      commands.begin_layer(.75f,false,2.0f);
      child(commands);
      commands.end_layer();
      commands.reset_clip();
      commands.end_frame();
      const auto selected=commands.validate_layers(facade);
      check_true(selected.has_value());
      if (!selected) continue;

      native.begin_frame(lw,lh,dpi);
      root(native);
      native.begin_gaussian_layer(.75f,2.0f);
      child(native);
      native.end_layer();
      native.reset_clip();
      native.end_frame();
      const auto full=context.read_pixels();
      context.present_frame();

      commands.replay(facade);
      const auto local=context.read_pixels();
      context.present_frame();
      check_equal(full.size(),local.size());
      std::size_t mismatch=0;
      int max_delta=0;
      for (std::size_t i=0;i<full.size();++i) {
        const int delta=std::abs(static_cast<int>(full[i])-static_cast<int>(local[i]));
        max_delta=(std::max)(max_delta,delta);
        if (delta>2) ++mismatch;
      }
      const auto sample = [&](float x,float y) {
        return sample_pixel(full,backend,static_cast<int>(x*dpi),static_cast<int>(y*dpi));
      };
      const auto red=sample(25+shift,20);
      const auto cyan=sample(39+shift,23);
      check_true(red.r>80 && red.r>red.g*2);
      check_true(cyan.g>20 && cyan.b>20);
      check_true(region_has_pixel(full,backend,
          static_cast<int>((49+shift)*dpi),static_cast<int>(8*dpi),
          static_cast<int>((90+shift)*dpi),static_cast<int>(65*dpi),
          [](Pixel p){return p.r>30 && p.g>30 && p.b>30;}));
      check_true(sample(5,5).b>200);
      if (with_path)
        check_true(region_has_pixel(full,backend,
            static_cast<int>((20+shift)*dpi),static_cast<int>(43*dpi),
            static_cast<int>((40+shift)*dpi),static_cast<int>(63*dpi),
            [](Pixel p){return p.r>40 && p.b>20 && p.g<20;}));
      const auto limits=context.layer_limits();
      check_true(limits.retained_local_pixels>0U);
      check_true(limits.retained_local_pixels<
          2U*static_cast<std::size_t>(kCanvasWidth*kCanvasHeight));
      std::cerr<<"mixed command GPU "<<(backend==gcanvas::Backend::OpenGL?"GL":"Vulkan")
               <<" dpi="<<dpi<<" shift="<<shift<<" path="<<with_path
               <<" affine="<<affine<<" count="<<mismatch
               <<" max_delta="<<max_delta<<" retained="<<limits.retained_local_pixels<<"\n";
      total_mismatches+=mismatch;
    }
    }
  }
  context.set_metrics(saved);
  std::filesystem::remove(image);
  check_equal(total_mismatches,std::size_t{0});
}
#endif
#endif

// Query the same native font and glyph geometry as the actual draw, not
// layout advances. Check every non-background pixel in the real framebuffer.
void validate_text_quad_bounds(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                               gcanvas::Backend backend) {
  const auto saved = context.metrics();
  auto& font = context.get_default_font();
  const auto glyph_count = font.get_characters().size();
  const std::u32string absent = U"\U0010FFFF";
  check_true(font.get_characters().find(absent.front()) == font.get_characters().end());
  const auto missing = font.measure_dimensions(absent,18);
  check_equal(missing.get_x(),0.0f);
  check_true(font.fit_substring(absent,1024,18) == absent);
  check_equal(font.get_characters().size(),glyph_count);
  check_true(font.get_characters().find(absent.front()) == font.get_characters().end());
  const std::string text = "j W\nFlex";
  const auto transform = gcanvas::Transform::translation(3.25f,-1.5f);
  for (const float dpi : {1.0f,1.25f,2.0f}) {
    const int lw = static_cast<int>(kCanvasWidth/dpi);
    const int lh = static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1.0f,1.0f,0.0f,0.0f,dpi});
    renderer.begin_frame(static_cast<float>(lw),static_cast<float>(lh),1.0f);
    renderer.clear({0,0,0,1});
    context.set_font(font);
    context.set_font_size(18);
    context.set_fill_color(gcanvas::color(255,255,255,255));
    const auto measure_before = context.measure_text(text);
    // First measurement populates the font's lazy glyph cache.
    const auto measured_glyphs = font.get_characters().size();
    const auto bounds = context.text_quad_bounds(text,font,18,10.25f,6.5f,transform);
    check_false(bounds.empty());
    check_true(bounds.valid() && bounds.x0 >= 0 && bounds.y0 >= 0 &&
               bounds.x1 <= kCanvasWidth && bounds.y1 <= kCanvasHeight);
    check_true(context.text_quad_bounds("",font,18,10.25f,6.5f,transform).empty());
    // A different-size query must not change the actual draw's font state.
    const auto smaller = context.text_quad_bounds(text,font,9,10.25f,6.5f,transform);
    check_false(smaller.empty());
    const auto measure_after = context.measure_text(text);
    check_true(measure_before == measure_after);
    check_equal(font.get_characters().size(),measured_glyphs);
    context.draw_text(10.25f,6.5f,text,transform);
    renderer.end_frame();
    const auto pixels = context.read_pixels();
    context.present_frame();
    std::size_t visible = 0, escaped = 0;
    for (int y=0;y<kCanvasHeight;++y) {
      for (int x=0;x<kCanvasWidth;++x) {
        const auto pixel = sample_pixel(pixels,backend,x,y);
        if (pixel.r <= 2 && pixel.g <= 2 && pixel.b <= 2) continue;
        ++visible;
        if (x < bounds.x0 || x >= bounds.x1 || y < bounds.y0 || y >= bounds.y1)
          ++escaped;
      }
    }
    check_true(visible > 0U);
    check_equal(escaped,std::size_t{0});
  }
  context.set_metrics(saved);
}

// A full-frame/local comparison alone can accept identically misplaced
// clips. Check independently known physical edges, including DPI and offset.
void validate_physical_rect_clip(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer,
                                 gcanvas::Backend backend) {
  const auto saved=context.metrics();
  for (const float dpi : {1.0f,1.25f,2.0f}) {
    const int lw=static_cast<int>(kCanvasWidth/dpi);
    const int lh=static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1,1,2.0f,3.0f,dpi});
    renderer.begin_frame(static_cast<float>(lw),static_cast<float>(lh),dpi);
    renderer.clear({0,0,0,1});
    renderer.clip_rect(-2,-3,static_cast<float>(lw+1),static_cast<float>(lh+1));
    renderer.save();
    renderer.clip_rect(6.0f,5.0f,16.0f,12.0f);
    renderer.save();
    renderer.translate(1,1);
    renderer.restore();
    renderer.draw_rect(0,0,60,50,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{1,0,0,1}),
                       gUIkits::graphics::Paint::none(),0);
    renderer.restore();
    // Restoring the full physical target must remove the child's stencil.
    renderer.draw_rect(38,5,8,8,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{0,0,1,1}),
                       gUIkits::graphics::Paint::none(),0);
    // A zero-area clip must not leak a fractional pixel.
    renderer.clip_rect(31.5f,8.5f,0,10);
    renderer.draw_rect(25,0,30,30,0,gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{0,1,0,1}),
                       gUIkits::graphics::Paint::none(),0);
    renderer.reset_clip();
    renderer.end_frame();
    const auto pixels=context.read_pixels();
    context.present_frame();
    const int x0=static_cast<int>(std::floor(8*dpi));
    const int y0=static_cast<int>(std::floor(8*dpi));
    const int x1=static_cast<int>(std::ceil(24*dpi));
    const int y1=static_cast<int>(std::ceil(20*dpi));
    std::size_t errors=0;
    for (int y=0;y<kCanvasHeight;++y) {
      for (int x=0;x<kCanvasWidth;++x) {
        const auto pixel=sample_pixel(pixels,backend,x,y);
        const bool inside=x>=x0 && x<x1 && y>=y0 && y<y1;
        const bool marker=x>=40*dpi && x<48*dpi && y>=8*dpi && y<16*dpi;
        if ((inside ? pixel.r<250 : pixel.r>2) || pixel.g>2 ||
            (marker ? pixel.b<250 : pixel.b>2) || pixel.a<250)
          ++errors;
      }
    }
    check_equal(errors,std::size_t{0});
  }
  // A scaled, offset viewport can put all four boundaries of the same
  // logical rectangle between physical pixels. Matching the actual shape
  // catches a one-pixel bleed from the next streamed card or table row.
  if (backend == gcanvas::Backend::Vulkan) {
    context.set_metrics({256,128,1.25f,1.1f,8.5f,6.25f,1.25f});
    auto draw = [&](bool clip) {
      renderer.begin_frame(256,128,1.25f);
      renderer.clear({0,0,0,1});
      const auto fill = gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::Green);
      const auto none = gUIkits::graphics::Paint::none();
      if (clip) {
        renderer.clip_rect(4,5,15,10);
        renderer.draw_rect(0,0,60,50,0,fill,none,0);
      } else renderer.draw_rect(4,5,15,10,0,fill,none,0);
      renderer.end_frame();
      auto pixels = context.read_pixels();
      context.present_frame();
      return pixels;
    };
    const auto shape = draw(false);
    const auto clipped = draw(true);
    check_true(is_green(sample_pixel(shape,backend,25,20)));
    size_t different = 0;
    for (int y=0; y<kCanvasHeight; ++y)
      for (int x=0; x<kCanvasWidth; ++x)
        different += is_green(sample_pixel(shape,backend,x,y)) != is_green(sample_pixel(clipped,backend,x,y));
    check_equal(different,std::size_t{0});
  }
  context.set_metrics(saved);
}

// Prepare the real stencil mesh and immutable paint once. Prove ordinary
// coverage against its physical bounds and exercise exact prepared replay
// inside the existing local Gaussian executor without a second parser.
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
void validate_prepared_path_geometry(gcanvas::Context& context,gUIkits::graphics::Renderer& renderer,
                                     gcanvas::Backend backend) {
  const auto saved=context.metrics();
  const auto path=gcanvas::Path::from_svg(
      "M 0 0 C 12 -6 27 2 34 10 L 31 30 Q 14 40 0 25 Z "
      "M 9 9 L 23 9 L 20 20 L 9 19 Z");
  const auto fill=gcanvas::Paint::linear_gradient(0,0,34,30,
      {{0,gcanvas::color(255,0,0,255)},{1,gcanvas::color(160,0,180,220)}});
  const auto stroke=gcanvas::Paint::solid(gcanvas::color(0,255,0,255));
  const auto transform=gcanvas::Transform::translation(23.25f,16.5f) *
      gcanvas::Transform::rotation(.17f) * gcanvas::Transform::scaling(1.1f,.9f);
  for (const float dpi : {1.0f,1.25f,2.0f}) {
    const int lw=static_cast<int>(kCanvasWidth/dpi);
    const int lh=static_cast<int>(kCanvasHeight/dpi);
    context.set_metrics({lw,lh,1,1,0,0,dpi});
    const auto initial_pool=context.layer_limits().retained_local_pixels;
    auto budget=context.prepared_path_quad_budget();
    const auto initial_budget=budget;
    const auto prepared_fill=context.prepare_path(path,fill,0,transform,budget);
    const auto prepared_stroke=context.prepare_path(path,stroke,3.25f,transform,budget);
    check_true(budget<initial_budget);
    check_equal(context.layer_limits().retained_local_pixels,initial_pool);
    const auto f=prepared_fill.bounds(), t=prepared_stroke.bounds();
    check_true(f.valid() && !f.empty() && t.valid() && !t.empty());
    const gcanvas::LayerPixelRect support{
        (std::min)(f.x0,t.x0),(std::min)(f.y0,t.y0),
        (std::max)(f.x1,t.x1),(std::max)(f.y1,t.y1)};
    const gUIkits::graphics::LocalLayerSource source{
        static_cast<float>(support.x0)/dpi,static_cast<float>(support.y0)/dpi,
        static_cast<float>(support.x1)/dpi,static_cast<float>(support.y1)/dpi};
    const auto selection=renderer.select_local_gaussian_layer(lw,lh,dpi,.75f,false,2.0f,source);
    check_true(selection.has_value());
    if (!selection) continue;

    const auto draw=[&](int mode) {
      renderer.begin_frame(lw,lh,dpi);
      renderer.clear({0,0,0,1});
      if (mode==1) renderer.begin_gaussian_layer(.75f,2.0f);
      if (mode==2) renderer.begin_local_gaussian_layer(.75f,false,2.0f,*selection);
      if (mode==2) {
        context.submit_prepared_path(prepared_fill);
        context.submit_prepared_path(prepared_stroke);
      } else {
        context.fill_path(path,fill,transform);
        context.stroke_path(path,stroke,3.25f,transform);
      }
      if (mode!=0) renderer.end_layer();
      renderer.end_frame();
      auto pixels=context.read_pixels();
      context.present_frame();
      return pixels;
    };
    const auto unfiltered=draw(0);
    std::size_t escaped=0, fill_signal=0, stroke_signal=0;
    for (int y=0;y<kCanvasHeight;++y) {
      for (int x=0;x<kCanvasWidth;++x) {
        const auto pixel=sample_pixel(unfiltered,backend,x,y);
        if (pixel.r<=2 && pixel.g<=2 && pixel.b<=2) continue;
        if (x<support.x0 || x>=support.x1 || y<support.y0 || y>=support.y1) ++escaped;
        if (pixel.r>30 && pixel.r>pixel.g) ++fill_signal;
        if (pixel.g>30 && pixel.g>pixel.r) ++stroke_signal;
      }
    }
    check_true(fill_signal>0 && stroke_signal>0);
    check_equal(escaped,std::size_t{0});
    const auto full=draw(1);
    const auto local=draw(2);
    check_equal(full.size(),local.size());
    std::size_t mismatches=0;
    int max_delta=0;
    for (std::size_t i=0;i<full.size();++i) {
      const int delta=std::abs(static_cast<int>(full[i])-static_cast<int>(local[i]));
      max_delta=(std::max)(max_delta,delta);
      if (delta>2) ++mismatches;
    }
    const auto limits=context.layer_limits();
    std::cerr<<"prepared path GPU "<<(backend==gcanvas::Backend::OpenGL?"GL":"Vulkan")
             <<" dpi="<<dpi<<" count="<<mismatches<<" max_delta="<<max_delta
             <<" retained="<<limits.retained_local_pixels<<"\n";
    check_equal(mismatches,std::size_t{0});
    check_true(limits.retained_local_pixels>0 &&
               limits.retained_local_pixels<2U*static_cast<std::size_t>(kCanvasWidth*kCanvasHeight));
    // A prepared physical mesh cannot be replayed under changed metrics.
    context.set_metrics({lw,lh,1,1,1,0,dpi});
    check_throws_as(context.submit_prepared_path(prepared_fill),std::logic_error);
  }
  context.set_metrics(saved);
}
#endif

#if __has_include(<gcanvas/backends/vulkan_damage.hpp>)
void validate_incremental_frame(gcanvas::Context& context, gUIkits::graphics::Renderer& renderer) {
  using namespace gUIkits::graphics;
  auto* incremental = dynamic_cast<IncrementalRenderer*>(&renderer);
  check_true(incremental != nullptr);
  if (!incremental) return;
  const auto scene = [&](int scroll, int step) {
    renderer.begin_frame(kCanvasWidth, kCanvasHeight, 1);
    renderer.clear({.08f,.1f,.2f,1});
    const auto rect = [&](int x, int y, int width, int height, Color color) {
      renderer.draw_rect(float(x), float(y), float(width), float(height), 0,
                         Paint::solid(color), Paint::none(), 0);
    };
    rect(0, 2, kCanvasWidth, 9, {1, .2f, .3f, 1});
    rect(280, 30, 23, 17, step >= 7 ? Color{0,1,0,1} : Color{1,0,0,1});
    renderer.save();
    renderer.clip_rect(13, 19, 213, 103);
    for (int i = 0; i < 60; ++i) {
      rect(0, 19 + 9*i - scroll, 240, 9, {i/60.f, (i%7)/7.f, .3f, 1});
    }
    // Stationary track, moving thumb. Neither follows the scrolled content.
    rect(216, 19, 10, 103, {.25f, .3f, .4f, 1});
    rect(217, 19 + scroll / 3, 8, 17, {.6f, .7f, .8f, 1});
    if (step >= 8) rect(27, 54, 196, 11, {.8f, .1f, .2f, 1});
    renderer.restore();
  };
  const auto pixels = [&] {
    auto result = context.read_pixels();
    context.present_frame();
    return result;
  };
  // Read the oracle first. Ordinary frames deliberately break the history chain.
  // At offset 61 the wrap falls at screen row 61. First update the static
  // toolbar, then a rectangle inside the viewport spanning that seam.
  const int offsets[] = {0, 40, 80, 120, 119, 60, 61, 61, 61, 180};
  std::vector<std::vector<std::uint8_t>> expected;
  for (int i = 0; i < 10; ++i) {
    scene(offsets[i], i);
    renderer.end_frame();
    expected.push_back(pixels());
  }
  bool supported = false;
  for (int i = 0; i < 10; ++i) {
    scene(offsets[i], i);
    FrameDamage damage{};
    if (i == 7) damage = {280, 30, 23, 17, 0};
    else if (i == 8) damage = {27, 54, 196, 11, 0};
    else if (i) damage = {13, 19, 213, 103, offsets[i] - offsets[i-1], 10};
    const auto result = incremental->end_frame_with_damage(damage);
    if (!i) supported = result == DamageResult::Baseline;
    if (supported)
      check_true(result == (i == 0 || i == 9 ? DamageResult::Baseline : DamageResult::Partial));
    check_true(pixels() == expected[i]);
  }
  scene(0, 0);
  renderer.end_frame();
  context.present_frame();
  scene(40, 1);
  check_true(incremental->end_frame_with_damage({13,19,213,103,40}) != DamageResult::Partial);
  check_true(pixels() == expected[1]);
}
#endif

void validate_backend(gcanvas::Backend backend) {
  gcanvas::WindowConfig config{"gCanvas GPU validation", kCanvasWidth,
                             kCanvasHeight};
  config.backend = backend;
  config.visible = false;
  config.resizeable = false;
  config.vsync = false;
  config.native_pixel_size = true;

  auto window = gcanvas::Window::create(config);
  gcanvas::Context& context = window->create_context();
  auto renderer = gUIkits::graphics::gcanvas::create_renderer(context);

  const int framebuffer_width = context.get_width();
  const int framebuffer_height = context.get_height();
  const gcanvas::CanvasMetrics window_metrics = context.metrics();
  context.set_metrics({kCanvasWidth / 2, kCanvasHeight / 2, 1.0f, 1.0f,
                       0.0f, 0.0f, 2.0f});
  check_equal(context.get_width(), framebuffer_width);
  check_equal(context.get_height(), framebuffer_height);
  check_nothrow(renderer->begin_frame(static_cast<float>(kCanvasWidth / 2),
                                      static_cast<float>(kCanvasHeight / 2), 1.0f));
  renderer->end_frame();
  context.present_frame();
  check_throws_as(renderer->begin_frame(static_cast<float>(kCanvasWidth),
                                        static_cast<float>(kCanvasHeight), 1.0f),
                  std::invalid_argument);
  context.set_metrics(window_metrics);
#if __has_include(<gcanvas/backends/vulkan_damage.hpp>)
  if (backend == gcanvas::Backend::Vulkan) validate_incremental_frame(context, *renderer);
#endif
  validate_physical_rect_clip(context, *renderer, backend);
  validate_text_quad_bounds(context, *renderer, backend);
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
  validate_image_tint(context, *renderer, backend);
  validate_isolated_layers(context, *renderer, backend);
  validate_gaussian_layers(context, *renderer, backend);
  validate_variable_gaussian_layers(context, *renderer, backend);
  validate_local_gaussian_selection(context, *renderer);
  validate_prepared_local_text(context, *renderer);
  validate_prepared_path_geometry(context, *renderer, backend);
  validate_mixed_local_gaussian_selection(context, *renderer, backend);
#if defined(GUIKITS_MIXED_GPU_TESTS)
  validate_mixed_command_replay(context, *renderer, backend);
#endif
#endif

  auto instance = charts::ui::PlotScene::create(kCanvasWidth, kCanvasHeight);
  auto& arena_for_plot = *instance->object_allocator();
  auto* root = instance->scene()->root();
  auto* row = gUIkits::tree::Group::create(arena_for_plot);
  row->set_position(10.0f, 20.0f);
  row->set_layout_size(140.0f, 40.0f);
  row->set_layout(gUIkits::layout::LayoutMode::Flex);
  row->set_gap(8.0f);
  row->set_padding(4.0f);
  root->add_child(row);

  auto* first = row->add<gUIkits::tree::Shape>();
  first->set_rect(20.0f, 10.0f);
  first->set_fill(gUIkits::graphics::Color::from_hex("#ff3333"));
  auto* second = row->add<gUIkits::tree::Shape>();
  second->set_rect(30.0f, 12.0f);
  second->set_fill(gUIkits::graphics::Color::from_hex("#33cc66"));
  second->set_opacity(0.5f);

  auto* label = root->add<gUIkits::tree::Text>();
  label->set_position(200.0f, 30.0f);
  label->set_content("Plot");
  label->set_font_size(16.0f);
  label->set_font_family("sans-serif");
  label->set_color(gUIkits::graphics::Color::White);

  auto* marker = root->add<gUIkits::tree::Shape>();
  marker->set_position(180.0f, 12.0f);
  marker->set_rect(10.0f, 10.0f);
  marker->set_fill(gUIkits::graphics::Color::from_hex("#3366ff"));

  auto pixels = render_scene(context, *renderer, instance->scene());
  check_true(is_red(sample_pixel(pixels, backend, 20, 28)));
  check_true(is_half_green(sample_pixel(pixels, backend, 48, 28)));
  check_true(is_blue(sample_pixel(pixels, backend, 185, 17)));
  check_true(is_background(sample_pixel(pixels, backend, 38, 28)));
  check_true(region_has_text(pixels, backend));

  instance->animate(*marker, gUIkits::tree::PropertyID::X, 0.0f, 1.0f, 180.0f, 220.0f);
  instance->advance(0.5f);
  pixels = render_scene(context, *renderer, instance->scene());
  check_true(is_background(sample_pixel(pixels, backend, 185, 17)));
  // EaseOutCubic(0.5) = 0.875, so the 10px marker starts at x=215.
  check_true(is_blue(sample_pixel(pixels, backend, 220, 17)));

  gUIkits::tree::ArenaAllocator arena(4096);
  pixels = render_scene(context, *renderer, build_clip_scene(arena));
  check_true(is_red(sample_pixel(pixels, backend, 85, 85)));
  check_true(is_background(sample_pixel(pixels, backend, 108, 85)));

  gUIkits::tree::ArenaAllocator shadow_arena(4096);
  pixels = render_scene(context, *renderer, build_shadow_scene(shadow_arena));
  const Pixel rect_shadow = sample_pixel(pixels, backend, 70, 68);
  const Pixel rect_falloff = sample_pixel(pixels, backend, 78, 68);
  const Pixel circle_shadow = sample_pixel(pixels, backend, 110, 82);
  check_true(rect_shadow.r > 235 && rect_shadow.g < 20 && rect_shadow.b < 20);
  check_true(rect_falloff.r > 20 && rect_falloff.r < 230 &&
             rect_falloff.g < 20 && rect_falloff.b < 20);
  check_true(circle_shadow.b > 235 && circle_shadow.r < 20 && circle_shadow.g < 20);
  check_true(is_background(sample_pixel(pixels, backend, 84, 68)));

  constexpr const char* shadow_svg =
      "<svg xmlns='http://www.w3.org/2000/svg' width='16' height='8'>"
      "<rect width='16' height='8' fill='#ff0000'/></svg>";
  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  renderer->set_shadow(gUIkits::graphics::Shadow::drop(
      8.0f, 0.0f, 2.0f, gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f}));
  renderer->fill_path("M20 108 C30 100 42 106 40 120 C36 130 22 128 20 108 Z",
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White));
  renderer->set_shadow(gUIkits::graphics::Shadow::drop(
      0.0f, 8.0f, 2.0f, gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f}));
  renderer->draw_ellipse(78.0f, 114.0f, 12.0f, 6.0f,
                         gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White),
                         gUIkits::graphics::Paint::none(), 0.0f);
  renderer->set_shadow(gUIkits::graphics::Shadow::drop(
      8.0f, 0.0f, 2.0f, gUIkits::graphics::Color{1.0f, 1.0f, 0.0f, 1.0f}));
  renderer->draw_svg_data(shadow_svg, 112.0f, 108.0f, 16.0f, 8.0f);
  renderer->set_shadow(gUIkits::graphics::Shadow::drop(
      8.0f, 0.0f, 2.0f, gUIkits::graphics::Color{1.0f, 0.0f, 1.0f, 1.0f}));
  renderer->draw_text("GPU", 150.0f, 102.0f, "sans-serif", 18.0f, false,
                      gUIkits::graphics::Color::White);
  renderer->set_shadow(gUIkits::graphics::Shadow::inner(
      4.0f, 0.0f, 6.0f, gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}));
  renderer->draw_rect(220.0f, 104.0f, 30.0f, 20.0f, 3.0f,
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White),
                      gUIkits::graphics::Paint::none(), 0.0f);
  renderer->set_shadow(gUIkits::graphics::Shadow::inner(
      0.0f, 4.0f, 5.0f, gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f}));
  renderer->draw_ellipse(282.0f, 114.0f, 14.0f, 9.0f,
                         gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White),
                         gUIkits::graphics::Paint::none(), 0.0f);
  renderer->clear_shadow();
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  check_true(region_has_pixel(pixels, backend, 40, 104, 52, 130, [](Pixel pixel) {
    return pixel.g > 30 && pixel.g > pixel.r * 2 && pixel.g > pixel.b * 2;
  }));
  check_true(region_has_pixel(pixels, backend, 66, 120, 90, 132, [](Pixel pixel) {
    return pixel.b > 30 && pixel.b > pixel.r * 2 && pixel.b > pixel.g * 2;
  }));
  check_true(region_has_pixel(pixels, backend, 128, 106, 140, 120, [](Pixel pixel) {
    return pixel.r > 30 && pixel.g > 30 && pixel.b < 20;
  }));
  check_true(region_has_pixel(pixels, backend, 156, 100, 205, 132, [](Pixel pixel) {
    return pixel.r > 30 && pixel.b > 30 && pixel.g < 20;
  }));
  check_true(region_has_pixel(pixels, backend, 220, 104, 250, 124, [](Pixel pixel) {
    return pixel.r > pixel.g + 20 && pixel.r > pixel.b + 20;
  }));
  check_true(region_has_pixel(pixels, backend, 268, 105, 296, 123, [](Pixel pixel) {
    return pixel.b > pixel.r + 20 && pixel.b > pixel.g + 20;
  }));
  check_true(is_background(sample_pixel(pixels, backend, 216, 114)));

  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  renderer->save();
  renderer->clip_rect(20.0f, 20.0f, 25.0f, 30.0f);
  renderer->set_shadow(gUIkits::graphics::Shadow::inner(
      7.0f, 0.0f, 2.0f, gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f}));
  renderer->fill_path("M20 20 L62 20 L62 50 L20 50 Z",
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White));
  renderer->restore();
  renderer->set_shadow(gUIkits::graphics::Shadow::inner(
      7.0f, 0.0f, 2.0f, gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f}));
  renderer->draw_svg_data(shadow_svg, 90.0f, 20.0f, 32.0f, 20.0f);
  renderer->set_shadow(gUIkits::graphics::Shadow::inner(
      4.0f, 0.0f, 2.0f, gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f}));
  renderer->draw_text("GPU", 150.0f, 18.0f, "sans-serif", 24.0f, false,
                      gUIkits::graphics::Color::White);
  renderer->set_shadow(gUIkits::graphics::Shadow::inner(
      5.0f, 0.0f, 2.0f, gUIkits::graphics::Color{1.0f, 1.0f, 0.0f, 1.0f}));
  renderer->draw_ellipse(255.0f, 35.0f, 18.0f, 10.0f,
                         gUIkits::graphics::Paint::none(),
                         gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White), 5.0f);
  renderer->clear_shadow();
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  check_true(region_has_pixel(pixels, backend, 20, 20, 34, 50, [](Pixel pixel) {
    return pixel.r > pixel.g + 20 && pixel.r > pixel.b + 20;
  }));
  check_true(region_has_pixel(pixels, backend, 90, 20, 104, 40, [](Pixel pixel) {
    return pixel.g > pixel.r + 20 && pixel.g > pixel.b + 20;
  }));
  check_true(region_has_pixel(pixels, backend, 150, 18, 205, 50, [](Pixel pixel) {
    return pixel.b > pixel.r + 20 && pixel.b > pixel.g + 20;
  }));
  check_true(region_has_pixel(pixels, backend, 234, 23, 252, 47, [](Pixel pixel) {
    return pixel.r > 30 && pixel.g > 30 && pixel.b < 20;
  }));
  check_true(is_background(sample_pixel(pixels, backend, 18, 35)));
  check_true(is_background(sample_pixel(pixels, backend, 55, 35)));

  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  gUIkits::graphics::Shadow contracted_outer = gUIkits::graphics::Shadow::drop(
      8.0f, 0.0f, 0.0f, gUIkits::graphics::Color{1.0f, 0.0f, 0.0f, 1.0f});
  contracted_outer.spread = -3.0f;
  renderer->set_shadow(contracted_outer);
  renderer->fill_path("M20 20 L50 20 L50 50 L20 50 Z",
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White));
  contracted_outer.color = gUIkits::graphics::Color{0.0f, 1.0f, 0.0f, 1.0f};
  contracted_outer.spread = -2.0f;
  renderer->set_shadow(contracted_outer);
  renderer->draw_svg_data(shadow_svg, 80.0f, 20.0f, 24.0f, 20.0f);
  contracted_outer.color = gUIkits::graphics::Color{0.0f, 0.0f, 1.0f, 1.0f};
  contracted_outer.spread = -1.0f;
  renderer->set_shadow(contracted_outer);
  renderer->draw_text("GPU ", 140.0f, 18.0f, "sans-serif", 24.0f, false,
                      gUIkits::graphics::Color::White);

  gUIkits::graphics::Shadow contracted_inset = gUIkits::graphics::Shadow::inner(
      8.0f, 0.0f, 0.0f, gUIkits::graphics::Color{1.0f, 0.0f, 1.0f, 1.0f});
  contracted_inset.spread = -3.0f;
  renderer->set_shadow(contracted_inset);
  renderer->fill_path("M20 80 L50 80 L50 110 L20 110 Z",
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::White));
  contracted_inset.color = gUIkits::graphics::Color{0.0f, 1.0f, 1.0f, 1.0f};
  contracted_inset.spread = -2.0f;
  renderer->set_shadow(contracted_inset);
  renderer->draw_svg_data(shadow_svg, 80.0f, 80.0f, 24.0f, 20.0f);
  contracted_inset.color = gUIkits::graphics::Color{1.0f, 1.0f, 0.0f, 1.0f};
  contracted_inset.spread = -1.0f;
  renderer->set_shadow(contracted_inset);
  renderer->draw_text("GPU ", 140.0f, 78.0f, "sans-serif", 24.0f, false,
                      gUIkits::graphics::Color::White);
  renderer->clear_shadow();
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  const Pixel contracted_path_outer = sample_pixel(pixels, backend, 53, 35);
  check_true(contracted_path_outer.r > 180 && contracted_path_outer.g < 40 &&
             contracted_path_outer.b < 40);
  const Pixel contracted_svg_outer = sample_pixel(pixels, backend, 107, 30);
  check_true(contracted_svg_outer.g > 180 && contracted_svg_outer.r < 40 &&
             contracted_svg_outer.b < 40);
  check_true(region_has_pixel(pixels, backend, 165, 18, 190, 48, [](Pixel pixel) {
    return pixel.b > pixel.r + 20 && pixel.b > pixel.g + 20;
  }));
  const Pixel contracted_path_inset = sample_pixel(pixels, backend, 22, 95);
  check_true(contracted_path_inset.r > 180 && contracted_path_inset.b > 180 &&
             contracted_path_inset.g < 40);
  check_true(is_background(sample_pixel(pixels, backend, 18, 95)));
  const Pixel contracted_path_interior = sample_pixel(pixels, backend, 28, 95);
  check_true(contracted_path_interior.r > 220 && contracted_path_interior.g > 220 &&
             contracted_path_interior.b > 220);
  check_true(region_has_pixel(pixels, backend, 80, 80, 88, 100, [](Pixel pixel) {
    return pixel.g > 120 && pixel.b > 120 && pixel.r < 80;
  }));
  check_true(region_has_pixel(pixels, backend, 140, 78, 165, 108, [](Pixel pixel) {
    return pixel.r > 120 && pixel.g > 120 && pixel.b < 80;
  }));

  constexpr const char* affine_svg =
      "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='8'>"
      "<rect width='20' height='8' fill='#ff0000'/></svg>";
  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  renderer->save();
  renderer->translate(50.0f, 10.0f);
  renderer->rotate(90.0f);
  renderer->draw_svg_data(affine_svg, 0.0f, 0.0f, 20.0f, 8.0f);
  renderer->restore();
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  const Pixel affine_inside = sample_pixel(pixels, backend, 46, 20);
  check_true(affine_inside.r > 235 && affine_inside.g < 20 && affine_inside.b < 20);
  check_true(is_background(sample_pixel(pixels, backend, 20, 20)));

  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  renderer->translate(140.0f, 50.0f);
  renderer->rotate(45.0f);
  renderer->clip_rect(0.0f, 0.0f, 40.0f, 40.0f);
  renderer->set_transform(gUIkits::graphics::Transform{});
  renderer->clip_rect(130.0f, 60.0f, 20.0f, 40.0f);
  renderer->draw_rect(105.0f, 45.0f, 70.0f, 70.0f, 0.0f,
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::Red), gUIkits::graphics::Paint::none(), 0.0f);
  renderer->fill_path("M 130 68 L 150 68 L 150 88 L 130 88 Z",
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::Green));
  renderer->draw_rect(105.0f, 45.0f, 20.0f, 20.0f, 0.0f,
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::Red), gUIkits::graphics::Paint::none(), 0.0f);
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  check_true(is_green(sample_pixel(pixels, backend, 140, 78)));
  check_true(is_background(sample_pixel(pixels, backend, 125, 78)));
  check_true(is_background(sample_pixel(pixels, backend, 115, 53)));

  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  renderer->save();
  renderer->translate(75.0f, 5.0f);
  renderer->rotate(90.0f);
  renderer->draw_text("HI", 0.0f, 0.0f, "sans-serif", 24.0f, true,
                      gUIkits::graphics::Color::White);
  renderer->restore();
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  check_true(count_bright_pixels(pixels, backend, 48, 6, 73, 30) >= 8U);
  check_equal(count_bright_pixels(pixels, backend, 80, 6, 95, 32),
              std::size_t{0});

  renderer->begin_frame(static_cast<float>(kCanvasWidth),
                        static_cast<float>(kCanvasHeight), 1.0f);
  renderer->clear(gUIkits::graphics::Color{0.0f, 0.0f, 0.0f, 1.0f});
  renderer->set_blur(gUIkits::graphics::BlurFilter{6.0f});
  renderer->draw_rect(40.0f, 60.0f, 20.0f, 16.0f, 2.0f,
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::Red),
                      gUIkits::graphics::Paint::none(), 0.0f);
  renderer->draw_svg_data(shadow_svg, 100.0f, 60.0f, 16.0f, 8.0f);
  renderer->draw_text("GPU", 160.0f, 56.0f, "sans-serif", 20.0f, false,
                      gUIkits::graphics::Color::White);
  gUIkits::graphics::LinearGradient blur_gradient(2.6f, 0.0f, 3.0f, 0.0f);
  blur_gradient.add_stop(0.0f, gUIkits::graphics::Color::Red);
  blur_gradient.add_stop(1.0f, gUIkits::graphics::Color::Blue);
  renderer->fill_path("M260 60 L300 60 L300 76 L260 76 Z",
                      gUIkits::graphics::Paint(blur_gradient));
  renderer->save();
  renderer->clip_rect(30.0f, 108.0f, 20.0f, 20.0f);
  renderer->fill_path("M20 112 L60 112 L60 124 L20 124 Z",
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color{0.0f, 1.0f, 1.0f, 1.0f}));
  renderer->restore();
  renderer->clear_blur();
  renderer->draw_rect(230.0f, 60.0f, 20.0f, 16.0f, 0.0f,
                      gUIkits::graphics::Paint::solid(gUIkits::graphics::Color::Green),
                      gUIkits::graphics::Paint::none(), 0.0f);
  renderer->end_frame();
  pixels = context.read_pixels();
  context.present_frame();
  const Pixel blurred_center = sample_pixel(pixels, backend, 50, 68);
  const Pixel blurred_edge = sample_pixel(pixels, backend, 37, 68);
  check_true(blurred_center.r > 220 && blurred_center.g < 20 &&
             blurred_center.b < 20);
  check_true(blurred_edge.r > 5 && blurred_edge.r < 220 &&
             blurred_edge.g < 20 && blurred_edge.b < 20);
  check_true(is_background(sample_pixel(pixels, backend, 30, 68)));
  check_true(region_has_pixel(pixels, backend, 94, 56, 100, 74, [](Pixel pixel) {
    return pixel.r > 5 && pixel.r > pixel.g * 2 && pixel.r > pixel.b * 2;
  }));
  check_true(region_has_pixel(pixels, backend, 152, 52, 205, 86, [](Pixel pixel) {
    return pixel.r > 5 && pixel.g > 5 && pixel.b > 5;
  }));
  check_true(region_has_pixel(pixels, backend, 254, 62, 260, 74, [](Pixel pixel) {
    return pixel.r > 5 || pixel.b > 5;
  }));
  check_true(region_has_pixel(pixels, backend, 265, 62, 295, 74, [](Pixel pixel) {
    return pixel.r > 20 && pixel.b > 20;
  }));
  check_true(region_has_pixel(pixels, backend, 32, 112, 48, 124, [](Pixel pixel) {
    return pixel.g > 80 && pixel.b > 80 && pixel.r < 20;
  }));
  check_true(is_background(sample_pixel(pixels, backend, 26, 118)));
  check_true(is_background(sample_pixel(pixels, backend, 54, 118)));
  check_true(is_green(sample_pixel(pixels, backend, 240, 68)));
  check_true(is_background(sample_pixel(pixels, backend, 226, 68)));
}

} // namespace

suite("Shared scene on gCanvas GPU") {
  it("renders layout, affine clipping, text, chart transitions, and SVG on Vulkan") {
    validate_backend(gcanvas::Backend::Vulkan);
  }
}
