#include <jni.h>
#include <android/native_window_jni.h>
#include <android/log.h>

#include "gcanvas/backends/opengles.hpp"
#include "gcanvas/platform/android_egl.hpp"
#include "../../../../../material_pixel_cases.hpp"
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
#include "../../../../../variable_gaussian_cases.hpp"
#endif

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    std::unique_ptr<gcanvas::android::AndroidEglHost> host;
    std::unique_ptr<gcanvas::Context> context;
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    std::unique_ptr<gcanvas::test::MaterialPixelCases> material_cases;
#endif
    gcanvas::Image* persistent_image = nullptr;
    int stage = 0;
    std::string failure;

    std::string center_description(const std::vector<std::uint8_t>& pixels,
                                   int width, int height)
    {
        const std::size_t expected =
            width > 0 && height > 0
                ? static_cast<std::size_t>(width) *
                      static_cast<std::size_t>(height) * 4U
                : 0U;
        if (pixels.size() != expected || expected == 0U)
        {
            return "framebuffer=" + std::to_string(width) + "x" +
                   std::to_string(height) + " bytes=" +
                   std::to_string(pixels.size());
        }

        const std::size_t offset =
            (static_cast<std::size_t>(height / 2) *
                 static_cast<std::size_t>(width) +
             static_cast<std::size_t>(width / 2)) *
            4U;
        return "framebuffer=" + std::to_string(width) + "x" +
               std::to_string(height) + " center=(" +
               std::to_string(pixels[offset]) + "," +
               std::to_string(pixels[offset + 1U]) + "," +
               std::to_string(pixels[offset + 2U]) + "," +
               std::to_string(pixels[offset + 3U]) + ")";
    }

    bool center_matches(const std::vector<std::uint8_t>& pixels,
                        int width, int height,
                        std::uint8_t red, std::uint8_t green,
                        std::uint8_t blue)
    {
        if (width <= 0 || height <= 0 ||
            pixels.size() != static_cast<std::size_t>(width) *
                                 static_cast<std::size_t>(height) * 4U)
            return false;

        const std::size_t offset =
            (static_cast<std::size_t>(height / 2) *
                 static_cast<std::size_t>(width) +
             static_cast<std::size_t>(width / 2)) *
            4U;

        constexpr int tolerance = 32;
        const auto close = [](std::uint8_t actual, std::uint8_t expected) {
            const int delta = static_cast<int>(actual) - static_cast<int>(expected);
            return delta >= -tolerance && delta <= tolerance;
        };
        return close(pixels[offset], red) &&
               close(pixels[offset + 1U], green) &&
               close(pixels[offset + 2U], blue) &&
               pixels[offset + 3U] >= 220U;
    }

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    void verify_gaussian_surface(const char* phase)
    {
        const int width = context->get_width(), height = context->get_height();
        if (width < 32 || height < 32)
            throw std::runtime_error("Gaussian surface requires a 32x32 physical region");
        const auto saved = context->metrics();
        // Isolate the physical-pixel kernel from any logical DPI transform.
        context->set_metrics(gcanvas::CanvasMetrics{width, height});
        context->remove_rect_mask();
        context->set_clear_color(gcanvas::color(0, 0, 0, 255));
        context->begin_gaussian_layer(1.0f, gcanvas::shader::gaussian5_asset());
        context->set_fill_color(gcanvas::color(255, 255, 255, 255));
        context->fill_rect(8, 8, 1, 1);
        context->end_layer();
        context->draw_frame();
        const auto pixels = context->read_pixels();
        context->present_frame();
        context->set_metrics(saved);
        if (pixels.size() != static_cast<std::size_t>(width) * height * 4U)
            throw std::runtime_error("Gaussian Android readback size mismatch");

        // An impulse distinguishes H-only, V-only and true separable filtering.
        // Quantize the intermediate UNORM8 attachment before the second pass.
        std::array<double, 5> kernel{};
        double sum = 0.0;
        for (int k = -2; k <= 2; ++k)
            sum += kernel[k + 2] = std::exp(-0.5 * k * k);
        for (auto& w : kernel) w /= sum;
        for (int y = 4; y <= 12; ++y)
            for (int x = 4; x <= 12; ++x)
            {
                const int dx = x - 8, dy = y - 8;
                const auto offset = static_cast<std::size_t>((height - 1 - y) * width + x) * 4U;
                const int expected = std::abs(dx) <= 2 && std::abs(dy) <= 2
                    ? static_cast<int>(std::lround(std::lround(255.0 * kernel[dx + 2]) *
                                                   kernel[dy + 2]))
                    : 0;
                for (int c = 0; c < 3; ++c)
                    if (std::abs(static_cast<int>(pixels[offset + c]) - expected) > 3)
                        throw std::runtime_error(std::string("Gaussian Android ") + phase +
                            " pixel (" + std::to_string(x) + "," + std::to_string(y) +
                            "): " + std::to_string(pixels[offset + c]) +
                            " != " + std::to_string(expected));
            }
        __android_log_print(ANDROID_LOG_INFO, "GCANVAS_ANDROID_TEST",
                            "Gaussian5 physical-pixel impulse / %s PASS", phase);
    }

    void verify_mixed_gaussian_surface(const char* phase, int radius, double sigma)
    {
        using namespace gcanvas;
        const int width = context->get_width(), height = context->get_height();
        if (width < 32 || height < 32)
            throw std::runtime_error("Mixed Gaussian requires a 32x32 physical region");
        const auto saved = context->metrics();
        context->set_metrics(CanvasMetrics{width, height});
        context->remove_rect_mask();
        context->set_clear_color(color(0, 0, 0, 255));
        // Both independent program ABIs and the same scratch in one frame.
        context->begin_gaussian_layer(1.0f, shader::gaussian5_asset());
        context->set_fill_color(color(255, 255, 255, 255));
        context->fill_rect(0, 5, 1, 1);
        context->end_layer();
        context->begin_gaussian_layer(1.0f, shader::gaussian17_asset(), radius, sigma);
        context->fill_rect(24, 23, 1, 1);
        context->end_layer();
        context->draw_frame();
        const auto pixels = context->read_pixels();
        context->present_frame();
        context->set_metrics(saved);
        if (pixels.size() != static_cast<std::size_t>(width) * height * 4U)
            throw std::runtime_error("Mixed Gaussian Android readback size mismatch");

        // Independent normalized CPU oracle, zero outside the surface and
        // quantize each pass to UNORM8; footprints do not overlap.
        struct Impulse { int x, y, radius; double sigma; };
        const std::array<Impulse, 2> impulses{{{0, 5, 2, 1.0}, {24, 23, radius, sigma}}};
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x)
            {
                int expected = 0;
                for (const auto& impulse : impulses)
                {
                    const int dx = std::abs(x - impulse.x), dy = std::abs(y - impulse.y);
                    if (dx > impulse.radius || dy > impulse.radius) continue;
                    const auto weight = [&](int k) {
                        const double q = static_cast<double>(k) / impulse.sigma;
                        return std::exp(-0.5 * q * q);
                    };
                    double total = 0.0;
                    for (int k = -impulse.radius; k <= impulse.radius; ++k)
                        total += weight(k);
                    expected += static_cast<int>(std::lround(
                        std::lround(255.0 * weight(dx) / total) * weight(dy) / total));
                }
                const auto offset = static_cast<std::size_t>((height - 1 - y) * width + x) * 4U;
                for (int channel = 0; channel < 3; ++channel)
                    if (std::abs(static_cast<int>(pixels[offset + channel]) - expected) > 3)
                        throw std::runtime_error(std::string("Mixed Gaussian Android ") + phase +
                            " pixel (" + std::to_string(x) + "," + std::to_string(y) +
                            "): " + std::to_string(pixels[offset + channel]) +
                            " != " + std::to_string(expected));
            }
        __android_log_print(ANDROID_LOG_INFO, "GCANVAS_ANDROID_TEST",
                            "Gaussian5+17 mixed physical pixels / %s PASS", phase);
    }

    void verify_effect_chain_surface(const char* phase, int radius, double sigma)
    {
        using namespace gcanvas;
        const int width = context->get_width(), height = context->get_height();
        if (width < 32 || height < 32)
            throw std::runtime_error("Effect chain requires a 32x32 physical region");
        const auto saved = context->metrics();
        context->set_metrics(CanvasMetrics{width, height});
        context->remove_rect_mask();
        context->set_clear_color(color(0, 0, 0, 255));
        const LayerEffectStage stages[] = {
            {LayerFilterAbi::Gaussian5, &shader::gaussian5_asset()},
            {LayerFilterAbi::Gaussian17, &shader::gaussian17_asset(), radius, sigma}};
        context->begin_effect_layer(.75f, stages, 2U);
        gcanvas::test::paint_effect_chain_source(*context);
        context->end_layer();
        context->draw_frame();
        const auto pixels = context->read_pixels();
        context->present_frame();
        context->set_metrics(saved);
        if (pixels.size() != static_cast<std::size_t>(width) * height * 4U)
            throw std::runtime_error("Effect chain Android readback size mismatch");
        // Fixed first-stage footprint fits the reference extent; the final
        // stage has no further pass that reads its output beyond this region
        // on the same axis. Opaque black Surface backing is not sampled.
        const gcanvas::test::ReferenceGaussian reference[] = {{2,1.0}, {radius,sigma}};
        const auto expected = gcanvas::test::effect_chain_reference(reference, 2U, .75);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x)
            {
                const auto offset = static_cast<std::size_t>((height - 1 - y) * width + x) * 4U;
                const auto& value = expected[static_cast<std::size_t>(y * 32 + x)];
                for (std::size_t ch = 0; ch < 3U; ++ch)
                    if (std::abs(static_cast<int>(pixels[offset + ch]) - value[ch]) > 3)
                        throw std::runtime_error(std::string("Effect chain Android ") + phase +
                            " pixel (" + std::to_string(x) + "," + std::to_string(y) + ")");
            }
        __android_log_print(ANDROID_LOG_INFO, "GCANVAS_ANDROID_TEST",
                            "Gaussian5+17 ordered effect-chain pixels / %s PASS", phase);
    }
#endif

    void render_first_frame()
    {
        const int width = host->framebuffer_width();
        const int height = host->framebuffer_height();

        context->set_clear_color(gcanvas::color(0, 0, 0, 255));
        context->set_fill_color(gcanvas::color(255, 0, 0, 255));
        context->fill_rect(0.0f, 0.0f,
                           static_cast<float>(width),
                           static_cast<float>(height));
        context->draw_image(0.0f, 0.0f, 16.0f, 16.0f, *persistent_image);
        context->draw_frame();

        const auto pixels = context->read_pixels();
        if (!center_matches(pixels, width, height, 255U, 0U, 0U))
            throw std::runtime_error(
                "first GLES frame readback is not red: " +
                center_description(pixels, width, height));

        context->present_frame();
    }

    void render_second_frame()
    {
        const int width = host->framebuffer_width();
        const int height = host->framebuffer_height();

        context->set_clear_color(gcanvas::color(0, 0, 0, 255));
        context->draw_image(0.0f, 0.0f,
                            static_cast<float>(width),
                            static_cast<float>(height),
                            *persistent_image);

        context->set_fill_color(gcanvas::color(255, 255, 255, 255));
        context->draw_text(8.0f, 28.0f, std::string("GLES"));
        context->fill_rounded_rect(8.0f, 36.0f, 48.0f, 24.0f, 6.0f);
        context->fill_circle(static_cast<float>(width - 24), 24.0f, 12.0f);

        context->draw_frame();

        const auto pixels = context->read_pixels();
        if (!center_matches(pixels, width, height, 0U, 255U, 0U))
            throw std::runtime_error(
                "persistent texture did not survive Android Surface replacement: " +
                center_description(pixels, width, height));

        context->present_frame();
    }

    void destroy_state() noexcept
    {
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
        material_cases.reset();
#endif
        persistent_image = nullptr;
        context.reset();
        host.reset();
        stage = 0;
    }

    jint on_surface_created(JNIEnv* env, jobject surface)
    {
        ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
        if (window == nullptr)
            throw std::runtime_error("ANativeWindow_fromSurface returned null");

        struct WindowRelease
        {
            ANativeWindow* value;
            ~WindowRelease()
            {
                if (value != nullptr)
                    ANativeWindow_release(value);
            }
        } release{window};

        if (!host)
        {
            host = gcanvas::android::AndroidEglHost::create(window);

            gcanvas::opengles::CreateInfo create_info{};
            create_info.metrics.width = host->framebuffer_width();
            create_info.metrics.height = host->framebuffer_height();
            create_info.host = host->host_callbacks();
            // Test fixture explicitly budgets 40 work units for two full-
            // target filters on the emulator surface. Production defaults
            // and admission checks remain unchanged.
            create_info.resource_limits.max_layer_work_pixels = 128U * 1024U * 1024U;

            context = gcanvas::opengles::create_context(create_info);
            if (!context || context->backend() != gcanvas::Backend::OpenGLES)
                throw std::runtime_error("OpenGLES context creation failed");

            const std::uint8_t green_pixel[4] = {0U, 255U, 0U, 255U};
            persistent_image = &context->create_image(
                1, 1, 4, green_pixel, sizeof(green_pixel));

#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
            material_cases = std::make_unique<gcanvas::test::MaterialPixelCases>(*context);
            material_cases->run();
            verify_gaussian_surface("initial Surface");
            verify_mixed_gaussian_surface("initial Surface", 4, 2.0);
            verify_effect_chain_surface("initial Surface", 4, 2.0);
#endif
            render_first_frame();
            stage = 1;
            return stage;
        }

        if (stage != 1 || !context || persistent_image == nullptr)
            throw std::logic_error("unexpected Android lifecycle stage before resume");

        host->resume(*context, window);
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
        material_cases->verify_after_resize();
        verify_gaussian_surface("replacement Surface");
        verify_mixed_gaussian_surface("replacement Surface", 8, 3.0);
        verify_effect_chain_surface("replacement Surface", 8, 3.0);
#endif
        render_second_frame();
        stage = 2;
        return stage;
    }
}

extern "C" JNIEXPORT jint JNICALL
Java_com_qigao_gcanvas_lifecycle_MainActivity_nativeSurfaceCreated(
    JNIEnv* env, jclass, jobject surface)
{
    try
    {
        if (!failure.empty())
            return -1;
        return on_surface_created(env, surface);
    }
    catch (const std::exception& error)
    {
        failure = error.what();
        return -1;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_qigao_gcanvas_lifecycle_MainActivity_nativeSurfaceDestroyed(
    JNIEnv*, jclass)
{
    try
    {
        if (host && context && host->has_surface())
            host->suspend(*context);
    }
    catch (const std::exception& error)
    {
        failure = error.what();
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_qigao_gcanvas_lifecycle_MainActivity_nativeDestroy(
    JNIEnv*, jclass)
{
    destroy_state();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_qigao_gcanvas_lifecycle_MainActivity_nativeFailure(
    JNIEnv* env, jclass)
{
    return env->NewStringUTF(failure.empty() ? "unknown native error" : failure.c_str());
}
