#ifndef GCANVAS_TEST_CAPTURE_PIXEL_CASES_HPP
#define GCANVAS_TEST_CAPTURE_PIXEL_CASES_HPP

// Include after the actual GL or GLES declarations.
#include "gcanvas/context.hpp"
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace gcanvas::test
{
inline constexpr int capture_extent = 32;

struct CaptureFramebuffer
{
    GLint previous_draw = 0, previous_read = 0;
    GLint viewport[4]{};
    GLuint framebuffer = 0, texture = 0, stencil = 0;

    CaptureFramebuffer()
    {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous_draw);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_read);
        glGetIntegerv(GL_VIEWPORT, viewport);
    }
    CaptureFramebuffer(const CaptureFramebuffer&) = delete;
    ~CaptureFramebuffer()
    {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previous_draw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, previous_read);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteRenderbuffers(1, &stencil);
        glDeleteTextures(1, &texture);
    }
    void initialize()
    {
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, capture_extent, capture_extent,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glGenRenderbuffers(1, &stencil);
        glBindRenderbuffer(GL_RENDERBUFFER, stencil);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, capture_extent, capture_extent);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                  GL_RENDERBUFFER, stencil);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("test capture FBO incomplete");
    }
};

inline void expect_capture_pixel(const std::vector<std::uint8_t>& pixels, int x, int y,
                                 std::array<int, 4> expected)
{
    if (pixels.size() != capture_extent * capture_extent * 4U)
        throw std::runtime_error("capture pixel readback extent mismatch");
    const auto offset = static_cast<std::size_t>((capture_extent - 1 - y) * capture_extent + x) * 4U;
    for (std::size_t channel = 0; channel < expected.size(); ++channel)
        if (std::abs(static_cast<int>(pixels[offset + channel]) - expected[channel]) > 2)
            throw std::runtime_error("capture pixel mismatch at " + std::to_string(x) + "," +
                                     std::to_string(y) + " channel " + std::to_string(channel) +
                                     ": " + std::to_string(pixels[offset + channel]) + " != " +
                                     std::to_string(expected[channel]));
}

// The actual backend draws a straight-alpha solid followed by an ordinary
// image (Material path when enabled). Expectations are independent RGBA8 values.
template<class Factory>
void verify_capture_pixels(Factory create)
{
    CaptureFramebuffer target;
    target.initialize();
    for (const auto mode : {TargetAlphaMode::PremultipliedSourceOver,
                            TargetAlphaMode::CanvasAdditive})
    {
        auto canvas = create(mode);
        const bool capture = mode == TargetAlphaMode::PremultipliedSourceOver;
        canvas->set_clear_color(capture ? color(23, 45, 67, 0) : color(0, 0, 0, 0));
        canvas->set_fill_color(color(255, 0, 0, 128));
        canvas->fill_rect(2, 2, 18, 18);
        const unsigned char blue[] = {0, 0, 255, 128};
        auto& image = canvas->create_image(1, 1, 4, blue, sizeof(blue));
        canvas->draw_image(12, 2, 18, 18, image);
        canvas->draw_frame();
        auto pixels = canvas->read_pixels();
        canvas->present_frame();
        expect_capture_pixel(pixels, 5, 8, {128, 0, 0, 128});
        expect_capture_pixel(pixels, 15, 8, {64, 0, 128, capture ? 192 : 255});
        expect_capture_pixel(pixels, 25, 8, {0, 0, 128, 128});
        expect_capture_pixel(pixels, 1, 25, {0, 0, 0, 0});
        if (capture)
        {
            // A previous scissor must not restrict the next transparent clear.
            canvas->set_rect_mask(2, 2, 8, 8);
            canvas->fill_rect(2, 2, 8, 8);
            canvas->draw_frame();
            canvas->present_frame();
            canvas->set_clear_color(color(200, 100, 50, 128));
            canvas->draw_frame();
            pixels = canvas->read_pixels();
            canvas->present_frame();
            expect_capture_pixel(pixels, 5, 5, {100, 50, 25, 128});
            expect_capture_pixel(pixels, 25, 25, {100, 50, 25, 128});

            // The borrowed FBO cannot silently become the native surface.
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            bool rejected = false;
            try { canvas->draw_frame(); }
            catch (const std::logic_error&) { rejected = true; }
            glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
            if (!rejected)
                throw std::runtime_error("capture accepted a changed framebuffer");
        }
    }
}
} // namespace gcanvas::test

#endif
