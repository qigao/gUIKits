#include "gcanvas/window.hpp"
#include "native_window_callbacks.hpp"
#include "window_impl.hpp"
#include "material_pixel_cases.hpp"
#if defined(GCANVAS_TEST_OPENGL)
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "gcanvas/backends/opengl.hpp"
#include "capture_pixel_cases.hpp"
#endif
#if defined(GCANVAS_TEST_VULKAN)
#include "vulkan_capture_pixel_cases.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    bool near_channel(std::uint8_t actual, std::uint8_t expected)
    {
        constexpr int tolerance = 8;
        return std::abs(static_cast<int>(actual) - static_cast<int>(expected)) <= tolerance;
    }

    bool verify_uniform_color(const std::vector<std::uint8_t>& pixels, gcanvas::color expected)
    {
        if (pixels.size() < 4 || pixels.size() % 4 != 0)
        {
            return false;
        }
        const std::size_t center = (pixels.size() / 8U) * 4U;
        return near_channel(pixels[center], expected.r()) &&
               near_channel(pixels[center + 1U], expected.g()) &&
               near_channel(pixels[center + 2U], expected.b()) &&
               near_channel(pixels[center + 3U], expected.a());
    }

    bool render_and_verify(gcanvas::Context& canvas, int width, int height, gcanvas::color color)
    {
        canvas.set_clear_color(color);
        canvas.set_fill_color(color);
        canvas.fill_rect(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        const bool verified = verify_uniform_color(pixels, color);
        canvas.present_frame();
        return verified;
    }

    bool render_image_and_verify(gcanvas::Context& canvas, gcanvas::Image& image, int width,
                                 int height, gcanvas::color expected)
    {
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.draw_image(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), image);
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        const bool verified = verify_uniform_color(pixels, expected);
        canvas.present_frame();
        return verified;
    }

    std::array<std::uint8_t, 4> sample_pixel(const std::vector<std::uint8_t>& pixels,
                                             const std::string& backend, int width, int height,
                                             int x, int y)
    {
        const int storage_y = backend == "opengl" ? height - 1 - y : y;
        const std::size_t offset = (static_cast<std::size_t>(storage_y) * width + x) * 4U;
        return {pixels[offset], pixels[offset + 1U], pixels[offset + 2U], pixels[offset + 3U]};
    }

    std::array<std::uint8_t, 4> sample_logical_pixel(const gcanvas::Context& canvas,
                                                     const std::vector<std::uint8_t>& pixels,
                                                     const std::string& backend, int width,
                                                     int height, float x, float y)
    {
        const gcanvas::CanvasMetrics& metrics = canvas.metrics();
        const int physical_x = static_cast<int>(
            std::lround((x + metrics.offset_x) * metrics.scale_x * metrics.dpi_scale));
        const int physical_y = static_cast<int>(
            std::lround((y + metrics.offset_y) * metrics.scale_y * metrics.dpi_scale));
        return sample_pixel(pixels, backend, width, height, physical_x, physical_y);
    }

    bool verify_zero_framebuffer_discards_commands(gcanvas::Window& window,
                                                   gcanvas::Context& canvas,
                                                   const std::string& backend, int width,
                                                   int height)
    {
        canvas.resize_context(0, 0);
        canvas.set_fill_color(gcanvas::color(231, 76, 60, 255));
        canvas.fill_rect(4.0f, 4.0f, 12.0f, 12.0f);
        canvas.draw_frame();
        canvas.present_frame();

        window.set_size(width + 1, height + 1);
        window.poll_events();
        window.set_size(width, height);
        window.poll_events();
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.set_fill_color(gcanvas::color(46, 204, 113, 255));
        canvas.fill_rect(40.0f, 20.0f, 12.0f, 12.0f);
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        const std::size_t pixel_count = pixels.size() / 4U;
        const int framebuffer_width = static_cast<int>(std::lround(std::sqrt(
            static_cast<double>(pixel_count) * static_cast<double>(width) /
            static_cast<double>(height))));
        const int framebuffer_height = static_cast<int>(
            pixel_count / static_cast<std::size_t>(framebuffer_width));
        const auto discarded = sample_logical_pixel(
            canvas, pixels, backend, framebuffer_width, framebuffer_height, 8.0f, 8.0f);
        const auto current = sample_logical_pixel(
            canvas, pixels, backend, framebuffer_width, framebuffer_height, 44.0f, 24.0f);
        canvas.present_frame();

        return discarded[0] < 20 && discarded[1] < 20 && discarded[2] < 20 &&
               current[0] < 70 && current[1] > 180 && current[2] < 130;
    }

    bool render_affine_image_and_verify(gcanvas::Context& canvas, gcanvas::Image& image,
                                        const std::string& backend, int width, int height)
    {
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        const gcanvas::Transform transform =
            gcanvas::Transform::translation(50.0f, 10.0f) *
            gcanvas::Transform::rotation(3.14159265358979323846f * 0.5f);
        canvas.draw_image(0.0f, 0.0f, 20.0f, 8.0f, image, transform);
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        const auto inside =
            sample_logical_pixel(canvas, pixels, backend, width, height, 46.0f, 20.0f);
        const auto outside =
            sample_logical_pixel(canvas, pixels, backend, width, height, 20.0f, 20.0f);
        canvas.present_frame();
        const bool verified = inside[0] >= 40 && inside[0] <= 70 && inside[1] > 130 &&
                              inside[2] > 200 && outside[0] < 20 && outside[1] < 20 &&
                              outside[2] < 20;
        if (!verified)
        {
            std::cerr << backend << " affine image samples: inside=(" << static_cast<int>(inside[0])
                      << ',' << static_cast<int>(inside[1]) << ',' << static_cast<int>(inside[2])
                      << ',' << static_cast<int>(inside[3]) << ") outside=("
                      << static_cast<int>(outside[0]) << ',' << static_cast<int>(outside[1]) << ','
                      << static_cast<int>(outside[2]) << ',' << static_cast<int>(outside[3])
                      << ")\n";
        }
        return verified;
    }

    std::size_t count_bright_pixels(const gcanvas::Context& canvas,
                                    const std::vector<std::uint8_t>& pixels,
                                    const std::string& backend, int width, int height,
                                    int minimum_x, int minimum_y, int maximum_x, int maximum_y)
    {
        std::size_t count = 0;
        for (int y = minimum_y; y < maximum_y; ++y)
        {
            for (int x = minimum_x; x < maximum_x; ++x)
            {
                const auto pixel =
                    sample_logical_pixel(canvas, pixels, backend, width, height,
                                         static_cast<float>(x), static_cast<float>(y));
                if (pixel[0] > 180 && pixel[1] > 180 && pixel[2] > 180)
                    ++count;
            }
        }
        return count;
    }

    bool render_affine_text_and_verify(gcanvas::Context& canvas, const std::string& backend,
                                       int width, int height)
    {
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.set_fill_color(gcanvas::color(255, 255, 255, 255));
        canvas.set_font_size(24);
        const gcanvas::Transform transform =
            gcanvas::Transform::translation(75.0f, 5.0f) *
            gcanvas::Transform::rotation(3.14159265358979323846f * 0.5f);
        canvas.draw_text(0.0f, 0.0f, "HI", transform);
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        const std::size_t rotated =
            count_bright_pixels(canvas, pixels, backend, width, height, 48, 6, 73, 30);
        const std::size_t untransformed =
            count_bright_pixels(canvas, pixels, backend, width, height, 80, 6, 95, 32);
        canvas.present_frame();
        if (rotated < 8U || untransformed != 0U)
        {
            std::cerr << backend << " affine text coverage mismatch: rotated=" << rotated
                      << " untransformed=" << untransformed << '\n';
            return false;
        }
        return true;
    }

    bool verify_alpha_features(gcanvas::Context& canvas, gcanvas::Image& image,
                               const std::string& backend, int width, int height)
    {
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.set_fill_color(gcanvas::color(255, 255, 255, 128));
        canvas.draw_image(4.0f, 4.0f, 24.0f, 16.0f, image, true);
        canvas.draw_frame();
        auto pixels = canvas.read_pixels();
        const auto tinted_image =
            sample_logical_pixel(canvas, pixels, backend, width, height, 12.0f, 12.0f);
        canvas.present_frame();
        const bool image_ok = tinted_image[0] >= 20 && tinted_image[0] <= 34 &&
                              tinted_image[1] >= 68 && tinted_image[1] <= 86 &&
                              tinted_image[2] >= 100 && tinted_image[2] <= 120;
        if (!image_ok)
        {
            std::cerr << backend << " tinted image alpha mismatch\n";
            return false;
        }

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.set_stroke_color(gcanvas::color(255, 0, 0, 128));
        canvas.set_line_width(4.0f);
        canvas.stroke_rect(36.0f, 4.0f, 24.0f, 16.0f);
        canvas.draw_frame();
        pixels = canvas.read_pixels();
        const auto stroke =
            sample_logical_pixel(canvas, pixels, backend, width, height, 38.0f, 12.0f);
        canvas.present_frame();
        const bool stroke_ok =
            stroke[0] >= 110 && stroke[0] <= 145 && stroke[1] < 16 && stroke[2] < 16;
        if (!stroke_ok)
        {
            std::cerr << backend << " stroke alpha mismatch: sample=("
                      << static_cast<int>(stroke[0]) << ',' << static_cast<int>(stroke[1]) << ','
                      << static_cast<int>(stroke[2]) << ',' << static_cast<int>(stroke[3]) << ")\n";
            return false;
        }

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.set_fill_color(gcanvas::color(255, 255, 255, 128));
        canvas.use_default_font();
        canvas.set_font_size(24);
        canvas.draw_text(64.0f, 0.0f, "A");
        canvas.draw_frame();
        pixels = canvas.read_pixels();
        std::uint8_t brightest_text = 0;
        for (int y = 0; y < 32; ++y)
        {
            for (int x = 62; x < width; ++x)
            {
                const auto pixel = sample_pixel(pixels, backend, width, height, x, y);
                brightest_text = (std::max)(brightest_text, pixel[0]);
            }
        }
        canvas.present_frame();
        const bool text_ok = brightest_text >= 110 && brightest_text <= 145;
        if (!text_ok)
        {
            std::cerr << backend
                      << " text alpha mismatch: brightest=" << static_cast<int>(brightest_text)
                      << '\n';
        }
        return text_ok;
    }

    bool verify_shadow_features(gcanvas::Context& canvas, const std::string& backend, int width,
                                int height)
    {
        bool rejected_negative_blur = false;
        try
        {
            canvas.draw_rect_shadow(24.0f, 14.0f, 24.0f, 16.0f, -1.0f);
        }
        catch (const std::invalid_argument&)
        {
            rejected_negative_blur = true;
        }
        if (!rejected_negative_blur)
        {
            std::cerr << backend << " accepted a negative shadow blur radius\n";
            return false;
        }

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.set_fill_color(gcanvas::color(255, 255, 255, 255));
        canvas.draw_rect_shadow(24.0f, 14.0f, 24.0f, 16.0f, 6.0f);
        canvas.draw_frame();
        auto pixels = canvas.read_pixels();
        const auto interior =
            sample_logical_pixel(canvas, pixels, backend, width, height, 30.0f, 22.0f);
        const auto falloff =
            sample_logical_pixel(canvas, pixels, backend, width, height, 21.0f, 22.0f);
        const auto exterior =
            sample_logical_pixel(canvas, pixels, backend, width, height, 16.0f, 22.0f);
        canvas.present_frame();
        const bool rect_ok =
            interior[0] > 240 && falloff[0] > 45 && falloff[0] < 210 && exterior[0] < 16;
        if (!rect_ok)
        {
            std::cerr << backend
                      << " rect shadow samples: interior=" << static_cast<int>(interior[0])
                      << " falloff=" << static_cast<int>(falloff[0])
                      << " exterior=" << static_cast<int>(exterior[0]) << '\n';
            return false;
        }

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        canvas.draw_rounded_rect_shadow(58.0f, 12.0f, 20.0f, 20.0f, 6.0f, 4.0f);
        canvas.draw_circle_shadow(40.0f, 24.0f, 7.0f, 4.0f);
        canvas.draw_frame();
        pixels = canvas.read_pixels();
        const auto rounded_center =
            sample_logical_pixel(canvas, pixels, backend, width, height, 68.0f, 22.0f);
        const auto circle_center =
            sample_logical_pixel(canvas, pixels, backend, width, height, 40.0f, 24.0f);
        const auto circle_falloff =
            sample_logical_pixel(canvas, pixels, backend, width, height, 49.0f, 24.0f);
        canvas.present_frame();
        const bool primitive_ok = rounded_center[0] > 240 && circle_center[0] > 240 &&
                                  circle_falloff[0] > 20 && circle_falloff[0] < 235;
        if (!primitive_ok)
        {
            std::cerr << backend << " rounded/circle shadow coverage mismatch\n";
        }
        return primitive_ok;
    }

    bool verify_path_features(gcanvas::Context& canvas, const std::string& backend, int width,
                              int height)
    {
        const auto sample_logical = [&](const std::vector<std::uint8_t>& pixels, float x, float y) {
            return sample_logical_pixel(canvas, pixels, backend, width, height, x, y);
        };
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        gcanvas::Path gradient_rect;
        gradient_rect.rect(8.0f, 8.0f, 80.0f, 24.0f);
        const gcanvas::Paint gradient =
            gcanvas::Paint::linear_gradient(8.0f, 8.0f, 88.0f, 8.0f,
                                            {{0.0f, gcanvas::color(255, 0, 0, 255)},
                                             {0.5f, gcanvas::color(0, 255, 0, 255)},
                                             {1.0f, gcanvas::color(0, 0, 255, 255)}});
        canvas.fill_path(gradient_rect, gradient);
        canvas.draw_frame();
        auto pixels = canvas.read_pixels();
        const auto left = sample_logical(pixels, 16.0f, 20.0f);
        const auto right = sample_logical(pixels, 80.0f, 20.0f);
        const bool gradient_ok =
            left[0] > left[2] && right[2] > right[0] && left[3] > 240 && right[3] > 240;
        canvas.present_frame();
        if (!gradient_ok)
        {
            int min_x = width;
            int min_y = height;
            int max_x = -1;
            int max_y = -1;
            for (int y = 0; y < height; ++y)
            {
                for (int x = 0; x < width; ++x)
                {
                    const auto pixel = sample_pixel(pixels, backend, width, height, x, y);
                    if (pixel[0] != 0 || pixel[1] != 0 || pixel[2] != 0)
                    {
                        min_x = std::min(min_x, x);
                        min_y = std::min(min_y, y);
                        max_x = std::max(max_x, x);
                        max_y = std::max(max_y, y);
                    }
                }
            }
            std::cerr << backend << " gradient samples: left=(" << static_cast<int>(left[0]) << ','
                      << static_cast<int>(left[1]) << ',' << static_cast<int>(left[2]) << ','
                      << static_cast<int>(left[3]) << ") right=(" << static_cast<int>(right[0])
                      << ',' << static_cast<int>(right[1]) << ',' << static_cast<int>(right[2])
                      << ',' << static_cast<int>(right[3]) << ") bounds=(" << min_x << ',' << min_y
                      << ")-(" << max_x << ',' << max_y << ") logical=(" << width << ','
                      << height << ") dpi=" << canvas.metrics().dpi_scale
                      << " pixel_bytes=" << pixels.size() << '\n';
            return false;
        }

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        gcanvas::Path rotated_rect;
        rotated_rect.rect(0.0f, 0.0f, 20.0f, 8.0f);
        const gcanvas::Transform transform =
            gcanvas::Transform::translation(50.0f, 10.0f) *
            gcanvas::Transform::rotation(3.14159265358979323846f * 0.5f);
        canvas.fill_path(rotated_rect, gcanvas::Paint::solid(gcanvas::color(0, 255, 0, 255)),
                         transform);
        canvas.draw_frame();
        pixels = canvas.read_pixels();
        const auto inside = sample_logical(pixels, 46.0f, 20.0f);
        const auto outside = sample_logical(pixels, 20.0f, 20.0f);
        const bool transform_ok = inside[1] > 220 && inside[0] < 20 && outside[0] < 20 &&
                                  outside[1] < 20 && outside[2] < 20;
        canvas.present_frame();
        if (!transform_ok)
        {
            int min_x = width;
            int min_y = height;
            int max_x = -1;
            int max_y = -1;
            for (int y = 0; y < height; ++y)
            {
                for (int x = 0; x < width; ++x)
                {
                    const auto pixel = sample_pixel(pixels, backend, width, height, x, y);
                    if (pixel[1] > 32)
                    {
                        min_x = std::min(min_x, x);
                        min_y = std::min(min_y, y);
                        max_x = std::max(max_x, x);
                        max_y = std::max(max_y, y);
                    }
                }
            }
            std::cerr << backend << " transform samples: inside=(" << static_cast<int>(inside[0])
                      << ',' << static_cast<int>(inside[1]) << ',' << static_cast<int>(inside[2])
                      << ',' << static_cast<int>(inside[3]) << ") outside=("
                      << static_cast<int>(outside[0]) << ',' << static_cast<int>(outside[1]) << ','
                      << static_cast<int>(outside[2]) << ',' << static_cast<int>(outside[3])
                      << ") bounds=(" << min_x << ',' << min_y << ")-(" << max_x << ',' << max_y
                      << ")\n";
        }
        if (!transform_ok)
            return false;

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        gcanvas::Path even_odd;
        even_odd.rect(4.0f, 4.0f, 28.0f, 28.0f);
        even_odd.rect(11.0f, 11.0f, 14.0f, 14.0f);
        canvas.fill_path(even_odd, gcanvas::Paint::solid(gcanvas::color(255, 0, 255, 255)));
        canvas.draw_frame();
        pixels = canvas.read_pixels();
        const auto ring = sample_logical(pixels, 7.0f, 18.0f);
        const auto hole = sample_logical(pixels, 18.0f, 18.0f);
        const bool even_odd_ok =
            ring[0] > 220 && ring[2] > 220 && hole[0] < 20 && hole[1] < 20 && hole[2] < 20;
        canvas.present_frame();
        if (!even_odd_ok)
        {
            std::cerr << backend << " even-odd path pixel mismatch\n";
            return false;
        }

        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        gcanvas::Path ellipse;
        ellipse.ellipse(20.0f, 18.0f, 8.0f, 5.0f);
        canvas.fill_path(ellipse,
                         gcanvas::Paint::radial_gradient(20.0f, 18.0f, 0.0f, 8.0f,
                                                         {{0.0f, gcanvas::color(255, 0, 0, 255)},
                                                          {1.0f, gcanvas::color(0, 0, 255, 255)}}));
        gcanvas::Path line;
        line.move_to(35.0f, 10.0f).line_to(55.0f, 30.0f);
        canvas.stroke_path(line, gcanvas::Paint::solid(gcanvas::color(255, 255, 255, 255)), 3.0f);
        gcanvas::Path cubic;
        cubic.move_to(60.0f, 30.0f).cubic_to(65.0f, 5.0f, 80.0f, 5.0f, 85.0f, 30.0f);
        canvas.stroke_path(cubic, gcanvas::Paint::solid(gcanvas::color(255, 255, 0, 255)), 2.0f);
        canvas.draw_frame();
        pixels = canvas.read_pixels();
        const auto ellipse_center = sample_logical(pixels, 20.0f, 18.0f);
        const auto ellipse_edge = sample_logical(pixels, 26.0f, 18.0f);
        const auto line_center = sample_logical(pixels, 45.0f, 20.0f);
        const auto cubic_center = sample_logical(pixels, 72.5f, 11.25f);
        const bool shapes_ok =
            ellipse_center[0] > ellipse_center[2] && ellipse_edge[2] > ellipse_edge[0] &&
            line_center[0] > 220 && line_center[1] > 220 && line_center[2] > 220 &&
            cubic_center[0] > 220 && cubic_center[1] > 220 && cubic_center[2] < 32;
        canvas.present_frame();
        if (!shapes_ok)
        {
            std::cerr << backend << " ellipse/line/cubic pixel mismatch\n";
        }
        return shapes_ok;
    }
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    void verify_managed_vulkan_layers(gcanvas::Context& canvas, bool queued)
    {
        using namespace gcanvas;
        const unsigned char blue[] = {0, 0, 255, 255};
        auto& image = canvas.create_image(1, 1, 4, blue, sizeof(blue));
        // Multiple submissions without readback exercise the real managed
        // frame ring before verifying a fresh, differently colored frame.
        if (queued)
        {
            for (int i = 0; i < 5; ++i)
            {
                canvas.set_clear_color(color(0, 0, 0, 0));
                canvas.begin_layer(0.5f);
                canvas.begin_layer(0.5f);
                canvas.set_fill_color(color(255, i * 30, 255, 255));
                canvas.fill_rect(0, 0, 32, 32);
                canvas.end_layer();
                canvas.end_layer();
                canvas.draw_frame();
                canvas.present_frame();
            }
        }
        canvas.set_clear_color(color(0, 0, 0, 0));
        canvas.set_fill_color(color(0, 255, 0, 128));
        canvas.fill_rect(0, 0, 8, 20);
        canvas.set_rect_mask(0, 0, 28, 28);
        canvas.begin_layer(0.5f);
        Path red;
        red.rect(2, 2, 18, 18);
        canvas.fill_path(red, Paint::solid(color(255, 0, 0, 128)));
        canvas.set_convex_mask({vec2(0,0), vec2(24,0), vec2(24,20), vec2(0,20)});
        canvas.begin_layer(0.5f);
        canvas.set_rect_mask(0, 0, 30, 14);
        canvas.draw_image(12, 2, 18, 18, image);
        canvas.end_layer();
        canvas.set_fill_color(color(0, 255, 0, 255));
        canvas.fill_rect(22, 15, 6, 4);
        canvas.remove_rect_mask();
        canvas.end_layer();
        canvas.remove_rect_mask();
        canvas.begin_layer(0.25f);
        canvas.set_fill_color(color(255, 255, 255, 255));
        canvas.fill_rect(2, 24, 6, 6);
        canvas.end_layer();
        canvas.begin_layer(1.0f);
        canvas.end_layer();
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        canvas.present_frame();

        const auto expect = [&](int x, int y, std::array<int, 4> expected)
        {
            const auto actual = sample_logical_pixel(canvas, pixels, "vulkan",
                canvas.get_width(), canvas.get_height(), static_cast<float>(x), static_cast<float>(y));
            for (std::size_t channel = 0; channel < expected.size(); ++channel)
                if (std::abs(static_cast<int>(actual[channel]) - expected[channel]) > 3)
                    throw std::runtime_error("managed Vulkan layer pixel " +
                        std::to_string(x) + "," + std::to_string(y) + " channel " +
                        std::to_string(channel) + " expected " + std::to_string(expected[channel]) +
                        " actual " + std::to_string(actual[channel]));
        };
        // Root alpha deliberately stays additive; inner alpha must be
        // source-over. This differentiates both primitive and material variants.
        expect(5, 8, {64, 96, 0, 192});
        expect(15, 8, {32, 0, 64, 96});
        expect(22, 8, {0, 0, 64, 64});
        expect(25, 8, {0, 0, 0, 0});
        expect(23, 16, {0, 128, 0, 128});
        expect(26, 16, {0, 0, 0, 0});
        expect(5, 26, {64, 64, 64, 64});
    }

    void verify_managed_vulkan_gaussian(gcanvas::Context& canvas)
    {
        using namespace gcanvas;
        // Exercise slot reuse without intermediate readback, then a physical
        // impulse with the independent H/V UNORM8 oracle. Same function runs
        // after actual swapchain resize to prove target/parameter recreation.
        const auto& asset = shader::gaussian5_asset();
        const auto saved = canvas.metrics();
        const int width = canvas.get_width(), height = canvas.get_height();
        canvas.set_metrics(CanvasMetrics{width, height});
        for (int i = 0; i < 5; ++i)
        {
            canvas.set_clear_color(color(0,0,0,0));
            canvas.begin_gaussian_layer(0.5f, asset);
            canvas.set_fill_color(color(255, i * 30, 0, 255));
            canvas.fill_rect(2,2,16,16);
            canvas.end_layer();
            canvas.draw_frame();
            canvas.present_frame();
        }
        canvas.set_clear_color(color(0,0,0,0));
        canvas.begin_gaussian_layer(1.0f, asset);
        canvas.set_fill_color(color(255,255,255,255));
        canvas.fill_rect(8,8,1,1);
        canvas.end_layer();
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        canvas.present_frame();
        std::array<double, 5> kernel{};
        double total = 0;
        for (int k = -2; k <= 2; ++k)
            total += kernel[k + 2] = std::exp(-0.5 * k * k);
        for (auto& w : kernel) w /= total;
        for (int y = 4; y <= 12; ++y)
            for (int x = 4; x <= 12; ++x)
            {
                const auto actual = sample_logical_pixel(canvas, pixels, "vulkan",
                    width, height, static_cast<float>(x), static_cast<float>(y));
                const int dx = x - 8, dy = y - 8;
                const int expected = std::abs(dx) <= 2 && std::abs(dy) <= 2
                    ? static_cast<int>(std::lround(std::lround(255.0 * kernel[dx + 2]) *
                                                   kernel[dy + 2]))
                    : 0;
                for (const auto channel : actual)
                    if (std::abs(static_cast<int>(channel) - expected) > 3)
                        throw std::runtime_error("managed Vulkan Gaussian impulse mismatch at " +
                            std::to_string(x) + "," + std::to_string(y));
            }
        canvas.set_metrics(saved);
        std::cout << "Vulkan managed Gaussian impulse / frame-slot pixels PASS\n";
    }

#if defined(GCANVAS_TEST_VULKAN)
    void verify_managed_variable_gaussian(gcanvas::Context& canvas,
                                           const gcanvas::ShaderAsset& asset)
    {
        using namespace gcanvas;
        const auto saved = canvas.metrics();
        const int width = canvas.get_width(), height = canvas.get_height();
        canvas.set_metrics(CanvasMetrics{width, height});
        // Cycle both managed slots with changing weight snapshots, without
        // intermediate readback. Then prove the final two-axis impulse.
        for (int i = 0; i < 5; ++i)
        {
            canvas.set_clear_color(color(0,0,0,0));
            const LayerEffectStage stages[] = {
                {LayerFilterAbi::Gaussian5, &shader::gaussian5_asset()},
                {LayerFilterAbi::Gaussian17, &asset, 4 + i, 1.0 + i * 0.5}};
            canvas.begin_effect_layer(1.0f, stages, 2U);
            canvas.set_fill_color(color(255, i * 30, 0, 255));
            canvas.fill_rect(2,2,16,16);
            canvas.end_layer();
            canvas.draw_frame();
            canvas.present_frame();
        }
        canvas.set_clear_color(color(0,0,0,0));
        const LayerEffectStage stages[] = {
            {LayerFilterAbi::Gaussian17, &asset, 0, 1.0},
            {LayerFilterAbi::Gaussian17, &asset, 4, 2.0}};
        canvas.begin_effect_layer(1.0f, stages, 2U);
        canvas.set_fill_color(color(255,255,255,255));
        canvas.fill_rect(10,10,1,1);
        canvas.end_layer();
        canvas.draw_frame();
        const auto pixels = canvas.read_pixels();
        canvas.present_frame();
        double total = 0.0;
        const auto weight = [](int k) { return std::exp(-0.5 * k * k / 4.0); };
        for (int k = -4; k <= 4; ++k) total += weight(k);
        for (int y = 4; y <= 16; ++y)
            for (int x = 4; x <= 16; ++x)
            {
                const auto actual = sample_logical_pixel(canvas, pixels, "vulkan",
                    width, height, static_cast<float>(x), static_cast<float>(y));
                const int dx = x - 10, dy = y - 10;
                const int expected = std::abs(dx) <= 4 && std::abs(dy) <= 4
                    ? static_cast<int>(std::lround(std::lround(255.0 * weight(dx) / total) *
                                                    weight(dy) / total)) : 0;
                for (const auto channel : actual)
                    if (std::abs(static_cast<int>(channel) - expected) > 3)
                        throw std::runtime_error("managed Vulkan variable Gaussian impulse mismatch");
            }
        // The two managed slots currently hold full-target pools. Replace
        // them independently at completion, then alternate translated and
        // resized local tiles without intermediate readback.
        const auto& fixed = shader::gaussian5_asset();
        for (int i = 0; i < 5; ++i)
        {
            const int x = 8+i, y = 9+i;
            const LayerEffectStage chain[] = {
                {LayerFilterAbi::Gaussian5, &fixed},
                {LayerFilterAbi::Gaussian17, &asset, i+2, 1.0+i*.25}};
            canvas.set_clear_color(color(0,0,0,0));
            canvas.begin_local_effect_layer(1.0f, chain, 2U,
                {x,y,x+1,y+1}, {0,0,width,height});
            canvas.set_fill_color(color(255,255,255,255));
            canvas.fill_rect(x,y,1,1);
            canvas.end_layer();
            canvas.draw_frame();
            canvas.present_frame();
        }
        canvas.set_clear_color(color(0,0,0,0));
        canvas.begin_local_effect_layer(1.0f, stages, 2U,
            {10,10,11,11}, {0,0,width,height});
        canvas.set_fill_color(color(255,255,255,255));
        canvas.fill_rect(10,10,1,1);
        canvas.end_layer();
        canvas.draw_frame();
        const auto local = canvas.read_pixels();
        canvas.present_frame();
        if (pixels.size() != local.size())
            throw std::runtime_error("Managed Vulkan local readback extent mismatch");
        for (std::size_t i = 0; i < local.size(); ++i)
            if (std::abs(static_cast<int>(local[i])-static_cast<int>(pixels[i])) > 2)
                throw std::runtime_error("Managed Vulkan local/full frame mismatch");
        // Previous slot: source (12,13), halo 10, unpadded bounds
        // [2,3,23,24). Current slot: source (10,10), halo 16, bounds
        // [0,0,27,27). Account for actual root-lattice padding after
        // clipping. Both pools retain a layer and a scratch attachment.
        const int first_right = (std::min)(width,23);
        const int first_bottom = (std::min)(height,24);
        const int last_right = (std::min)(width,27);
        const int last_bottom = (std::min)(height,27);
        const auto expected_pool = 2U * (
            static_cast<std::size_t>(first_right-2) *
                static_cast<std::size_t>(first_bottom+(height-first_bottom)%2-2) +
            static_cast<std::size_t>(last_right) *
                static_cast<std::size_t>(last_bottom+(height-last_bottom)%2));
        if (canvas.layer_limits().retained_local_pixels != expected_pool)
            throw std::runtime_error("Managed Vulkan local slot pool extent mismatch");
        canvas.set_metrics(saved);
        std::cout << "Vulkan managed Gaussian17 effect-chain / frame-slot pixels PASS\n";
        std::cout << "Vulkan managed local effect / mixed extent frame-slot pixels PASS\n";
    }
#endif
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "usage: gcanvas_gpu_test <opengl|vulkan>\n";
        return 2;
    }

    try
    {
        constexpr int initial_width = 64;
        constexpr int initial_height = 64;
        gcanvas::WindowConfig config{"gCanvas GPU test", initial_width, initial_height};
        config.visible = false;
        config.decorated = false;
        config.vsync = false;
        const std::string backend = argv[1];
        if (backend == "opengl")
        {
            config.backend = gcanvas::Backend::OpenGL;
        }
        else if (backend == "vulkan")
        {
            config.backend = gcanvas::Backend::Vulkan;
        }
        else
        {
            std::cerr << "unknown backend: " << backend << '\n';
            return 2;
        }

        auto window = gcanvas::Window::create(config);
        gcanvas::Context& canvas = window->create_context();
        std::optional<gcanvas::resize_event> observed_resize;
        auto resize_subscription = window->subscribe_resize_listener(
            [&](gcanvas::resize_event event) { observed_resize = event; });
        if (window->get_width() != initial_width || window->get_height() != initial_height ||
            canvas.metrics().width != initial_width || canvas.metrics().height != initial_height)
        {
            std::cerr << backend << " initial logical viewport mismatch: window=("
                      << window->get_width() << ',' << window->get_height() << ") canvas=("
                      << canvas.metrics().width << ',' << canvas.metrics().height << ")\n";
            return 23;
        }
#ifdef _WIN32
        if (!window->supports_pointer_capture())
        {
            std::cerr << "Win32 window did not report native pointer capture support\n";
            return 18;
        }
        window->set_pointer_capture(true);
        window->set_pointer_capture(true);
        if (!window->has_pointer_capture())
        {
            std::cerr << "Win32 window did not acquire native pointer capture\n";
            return 19;
        }

        bool observed_focus_loss = false;
        bool capture_released_before_focus_listener = false;
        auto focus_subscription = window->subscribe_focus_listener(
            [&](gcanvas::focus_event event) {
                observed_focus_loss = !event.focused;
                capture_released_before_focus_listener = !window->has_pointer_capture();
            });
        auto* window_impl = static_cast<gcanvas::WindowImpl*>(window.get());
        gcanvas::focus_callback(window_impl->_glfw_window, 0);
        if (!observed_focus_loss || !capture_released_before_focus_listener)
        {
            std::cerr << "Win32 focus loss did not release native capture before notification\n";
            return 27;
        }
        if (window->has_pointer_capture())
        {
            std::cerr << "Win32 focus loss retained native pointer capture\n";
            return 28;
        }

        window->set_pointer_capture(false);
        window->set_pointer_capture(false);
        if (window->has_pointer_capture())
        {
            std::cerr << "Win32 window did not release native pointer capture\n";
            return 20;
        }
#else
        if (window->supports_pointer_capture())
        {
            std::cerr << "unsupported platform reported native pointer capture support\n";
            return 18;
        }
        bool capture_rejected = false;
        try
        {
            window->set_pointer_capture(true);
        }
        catch (const std::logic_error&)
        {
            capture_rejected = true;
        }
        if (!capture_rejected)
        {
            std::cerr << "unsupported platform accepted native pointer capture\n";
            return 19;
        }
#endif
        if (!render_and_verify(canvas, canvas.get_width(), canvas.get_height(),
                               gcanvas::color(231, 76, 60, 255)))
        {
            std::cerr << backend << " initial pixel readback mismatch\n";
            return 3;
        }

        // Frame submission is a single-use protocol. Repeated presentation and an empty frame
        // must remain no-ops instead of reusing an acquired image or consumed semaphore.
        canvas.present_frame();
        canvas.draw_frame();
        canvas.present_frame();
        if (!render_and_verify(canvas, canvas.get_width(), canvas.get_height(),
                               gcanvas::color(155, 89, 182, 255)))
        {
            std::cerr << backend << " did not recover from idle frame calls\n";
            return 10;
        }
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
        gcanvas::test::MaterialPixelCases material_cases(canvas);
        material_cases.run();
        if (backend == "vulkan")
        {
            verify_managed_vulkan_layers(canvas, true);
            verify_managed_vulkan_gaussian(canvas);
        }
#endif

        bool rejected_negative_framebuffer = false;
        try
        {
            canvas.resize_context(-1, canvas.get_height());
        }
        catch (const std::invalid_argument&)
        {
            rejected_negative_framebuffer = true;
        }
        if (!rejected_negative_framebuffer)
        {
            std::cerr << backend << " accepted a negative framebuffer extent\n";
            return 22;
        }

        if (!verify_zero_framebuffer_discards_commands(
                *window, canvas, backend, window->get_width(), window->get_height()))
        {
            std::cerr << backend << " retained commands while its framebuffer was empty\n";
            return 21;
        }

        if (backend == "vulkan")
        {
            const std::array<gcanvas::color, 5> queued_colors = {
                gcanvas::color(26, 188, 156, 255), gcanvas::color(52, 152, 219, 255),
                gcanvas::color(241, 196, 15, 255), gcanvas::color(230, 126, 34, 255),
                gcanvas::color(149, 165, 166, 255)};
            for (const gcanvas::color& frame_color : queued_colors)
            {
                canvas.set_clear_color(frame_color);
                canvas.set_fill_color(frame_color);
                canvas.fill_rect(0.0f, 0.0f, static_cast<float>(canvas.get_width()),
                                 static_cast<float>(canvas.get_height()));
                canvas.draw_frame();
                canvas.present_frame();
            }
            if (!render_and_verify(canvas, canvas.get_width(), canvas.get_height(),
                                   gcanvas::color(142, 68, 173, 255)))
            {
                std::cerr << "vulkan frame-ring reuse corrupted the next frame\n";
                return 17;
            }
        }

        int callback_after_failure_calls = 0;
        auto throwing_resize = window->subscribe_resize_listener(
            [](gcanvas::resize_event) {
                throw std::runtime_error("native resize listener failed");
            });
        auto callback_after_failure = window->subscribe_resize_listener(
            [&](gcanvas::resize_event) { ++callback_after_failure_calls; });
        bool deferred_resize_failure = false;
        try
        {
            window->set_size(80, 56);
            window->poll_events();
        }
        catch (const std::runtime_error& error)
        {
            deferred_resize_failure =
                std::string(error.what()) == "native resize listener failed";
        }
        throwing_resize.reset();
        callback_after_failure.reset();
        if (!deferred_resize_failure)
        {
            std::cerr << backend << " did not defer a native callback failure\n";
            return 25;
        }
        if (callback_after_failure_calls != 0)
        {
            std::cerr << backend << " dispatched callbacks after a native callback failure\n";
            return 26;
        }

        constexpr int resized_width = 96;
        constexpr int resized_height = 48;
        observed_resize.reset();
        window->set_size(resized_width, resized_height);
        window->poll_events();
        if (!observed_resize || observed_resize->width != resized_width ||
            observed_resize->height != resized_height || window->get_width() != resized_width ||
            window->get_height() != resized_height || canvas.metrics().width != resized_width ||
            canvas.metrics().height != resized_height)
        {
            std::cerr << backend << " logical resize contract mismatch: event=("
                      << (observed_resize ? observed_resize->width : -1) << ','
                      << (observed_resize ? observed_resize->height : -1) << ") window=("
                      << window->get_width() << ',' << window->get_height() << ") canvas=("
                      << canvas.metrics().width << ',' << canvas.metrics().height << ")\n";
            return 24;
        }
        const int actual_width = canvas.get_width();
        const int actual_height = canvas.get_height();
        if (!render_and_verify(canvas, actual_width, actual_height,
                               gcanvas::color(46, 204, 113, 255)))
        {
            std::cerr << backend << " resized pixel readback mismatch\n";
            return 4;
        }
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
        material_cases.verify_after_resize();
        if (backend == "vulkan")
        {
            verify_managed_vulkan_layers(canvas, true);
            verify_managed_vulkan_gaussian(canvas);
            std::cout << "Vulkan managed nested layer / frame-slot / resize pixels PASS\n";
        }
#endif

        if (!verify_path_features(canvas, backend, actual_width, actual_height))
        {
            std::cerr << backend << " path/gradient/transform pixel mismatch\n";
            return 5;
        }

        if (!render_affine_text_and_verify(canvas, backend, actual_width, actual_height))
            return 15;

        std::array<std::uint8_t, 16> image_pixels = {231, 76, 60, 255, 52, 152, 219, 255,
                                                     231, 76, 60, 255, 52, 152, 219, 255};
        bool rejected_short_span = false;
        try
        {
            canvas.create_image(2, 2, 4, image_pixels.data(), image_pixels.size() - 1U);
        }
        catch (const std::invalid_argument&)
        {
            rejected_short_span = true;
        }
        if (!rejected_short_span)
        {
            std::cerr << backend << " accepted a short image span\n";
            return 6;
        }

        gcanvas::Image& image =
            canvas.create_image(2, 2, 4, image_pixels.data(), image_pixels.size());
        canvas.set_clear_color(gcanvas::color(0, 0, 0, 255));
        gcanvas::Path pattern_rect;
        pattern_rect.rect(8.0f, 8.0f, 24.0f, 16.0f);
        canvas.fill_path(pattern_rect,
                         gcanvas::Paint::image_pattern(image, 8.0f, 8.0f, 8.0f, 16.0f));
        canvas.draw_frame();
        const auto pattern_pixels = canvas.read_pixels();
        const auto pattern_left = sample_logical_pixel(canvas, pattern_pixels, backend,
                                                       actual_width, actual_height, 10.0f, 16.0f);
        const auto pattern_right = sample_logical_pixel(canvas, pattern_pixels, backend,
                                                        actual_width, actual_height, 14.0f, 16.0f);
        const auto pattern_repeated = sample_logical_pixel(
            canvas, pattern_pixels, backend, actual_width, actual_height, 18.0f, 16.0f);
        const auto pattern_outside = sample_logical_pixel(
            canvas, pattern_pixels, backend, actual_width, actual_height, 48.0f, 16.0f);
        const bool pattern_ok = pattern_left[0] > pattern_left[2] &&
                                pattern_right[2] > pattern_right[0] && pattern_outside[0] < 20 &&
                                pattern_outside[1] < 20 && pattern_outside[2] < 20 &&
                                pattern_repeated[0] > pattern_repeated[2];
        canvas.present_frame();
        if (!pattern_ok)
        {
            std::cerr << backend << " image pattern pixel mismatch\n";
            return 7;
        }
        image_pixels = {52, 152, 219, 255, 52, 152, 219, 255, 52, 152, 219, 255, 52, 152, 219, 255};
        image.update_data(image_pixels.data(), image_pixels.size());
        if (!render_image_and_verify(canvas, image, actual_width, actual_height,
                                     gcanvas::color(52, 152, 219, 255)))
        {
            std::cerr << backend << " dynamic image pixel mismatch\n";
            return 8;
        }

        if (!render_affine_image_and_verify(canvas, image, backend, actual_width, actual_height))
        {
            std::cerr << backend << " affine image pixel mismatch\n";
            return 14;
        }

        if (!verify_alpha_features(canvas, image, backend, actual_width, actual_height))
        {
            return 13;
        }

        if (!verify_shadow_features(canvas, backend, actual_width, actual_height))
        {
            return 16;
        }

        image_pixels = {241, 196, 15, 255, 241, 196, 15, 255, 241, 196, 15, 255, 241, 196, 15, 255};
        image.update_data(image_pixels.data(), image_pixels.size());
        if (!render_image_and_verify(canvas, image, actual_width, actual_height,
                                     gcanvas::color(241, 196, 15, 255)))
        {
            std::cerr << backend << " updated image pixel mismatch\n";
            return 9;
        }

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
        {
            auto foreign_window = gcanvas::Window::create(config);
            material_cases.verify_foreign_context(foreign_window->create_context());
        }
        material_cases.verify_after_resize();
        material_cases.verify_limits(gcanvas::ResourceLimits{});
        std::cout << backend << " material pixel, ownership, cache and resource limits PASS\n";
#endif

        if (backend == "vulkan")
        {
#if !defined(GCANVAS_ENABLE_SHADER_RUNTIME)
            bool layer_rejected = false;
            try { canvas.begin_layer(0.5f); }
            catch (const std::logic_error&) { layer_rejected = true; }
            if (!layer_rejected)
                throw std::runtime_error("Vulkan layer accepted without Shader/Material");
#endif
#if defined(GCANVAS_TEST_VULKAN)
            gcanvas::test::verify_vulkan_capture_pixels();
            std::cout << "Vulkan borrowed capture / legacy alpha pixels PASS\n";
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
            {
                // Keep a separate small window for the managed slot/resize
                // sequence; both filter identities now coexist in its Context.
                const auto& asset = gcanvas::shader::gaussian17_asset();
                auto variable_window = gcanvas::Window::create(config);
                auto& variable = variable_window->create_context();
                verify_managed_variable_gaussian(variable, asset);
                variable_window->set_size(96, 48);
                variable_window->poll_events();
                if (variable.get_width() != 96 || variable.get_height() != 48)
                    throw std::runtime_error("managed Gaussian17 resize did not publish physical extent");
                verify_managed_variable_gaussian(variable, asset);
            }
#endif
#endif
            constexpr std::size_t vulkan_draw_capacity = 65536U * 2U;
            bool rejected_overflow = false;
            try
            {
                for (std::size_t index = 0; index <= vulkan_draw_capacity; ++index)
                    canvas.fill_rect(0.0f, 0.0f, 1.0f, 1.0f);
            }
            catch (const std::length_error&)
            {
                rejected_overflow = true;
            }
            if (!rejected_overflow)
            {
                std::cerr << "vulkan accepted draw records beyond its GPU buffer capacity\n";
                return 11;
            }
        }
#if defined(GCANVAS_TEST_OPENGL)
        if (backend == "opengl")
        {
            auto* native = static_cast<gcanvas::WindowImpl*>(window.get());
            glfwMakeContextCurrent(native->_glfw_window);
            gcanvas::test::verify_capture_pixels([](gcanvas::TargetAlphaMode mode,
                                                    gcanvas::test::CaptureExtent& extent,
                                                    const gcanvas::ResourceLimits& limits) {
                gcanvas::opengl::CreateInfo info{};
                info.metrics.width = extent.width;
                info.metrics.height = extent.height;
                info.resource_limits = limits;
                info.host.user_data = &extent;
                info.presentation = gcanvas::opengl::PresentationMode::External;
                info.target_alpha = mode;
                info.host.get_proc_address = [](void*, const char* name) {
                    return glfwGetProcAddress(name);
                };
                info.host.framebuffer_size = gcanvas::test::capture_framebuffer_size;
                return gcanvas::opengl::create_context(info);
            });
            std::cout << "OpenGL borrowed FBO capture / legacy alpha pixels PASS\n";
        }
#endif
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "GPU test failed: " << error.what() << '\n';
        return 12;
    }
}
