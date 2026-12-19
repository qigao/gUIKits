#pragma once
#include <gUIkits/mobile/video_surface.h>
#include <gcanvas/backends/opengles.hpp>
#include <EGL/egl.h>
#include "hdr_renderer.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
using namespace gUIkits::mobile;

void expect(bool ok, int line) {
  if (ok) return;
  std::fprintf(stderr, "Video surface check failed at line %d, EGL %x\n", line, eglGetError());
  std::exit(1);
}
#define EXPECT(expr) expect((expr), __LINE__)

void check_slots() {
  EXPECT(!VideoFrames::supported(5, 8) && !VideoFrames::supported(4096, 4096));
  VideoFrames frames(8, 4);
  std::array<uint8_t, 48> raw{};
  raw.fill(128);
  EXPECT(!frames.publish_packed(VideoFormat::NV12, VideoColor::Bt601Full, 0,
                                raw.data(), raw.size() - 1));
  EXPECT(!frames.publish(VideoFormat::NV12, VideoColor::Bt601Full, 1,
                         {raw.data(), 31, 8}, {raw.data() + 32, 16, 8}));
  EXPECT(!frames.pending());
  for (int i = 1; i <= 4; ++i)
    EXPECT(frames.publish_packed(VideoFormat::NV12, VideoColor::Bt601Full, i,
                                 raw.data(), raw.size()));
  EXPECT(frames.dropped() == 3);
  raw.fill(0);
  auto *held = frames.take();
  EXPECT(held && held->timestamp_us == 4 && held->rgba[0] == 128 && !frames.take());
  std::thread producer([&] {
    for (int i = 5; i <= 10000; ++i) {
      std::fill_n(raw.data(), 32, i % 256);
      std::fill_n(raw.data() + 32, 16, 128);
      EXPECT(frames.publish_packed(VideoFormat::NV12, VideoColor::Bt601Full, i,
                                   raw.data(), raw.size()));
    }
  });
  uint64_t last = 4;
  while (last < 10000) {
    const auto *frame = frames.take();
    if (!frame) { std::this_thread::yield(); continue; }
    EXPECT(frame->timestamp_us > last);
    last = frame->timestamp_us;
    for (size_t i = 0; i < frame->rgba.size(); i += 4)
      EXPECT(std::abs(int(frame->rgba[i]) - int(last % 256)) <= 1);
  }
  producer.join();
}

void check_hdr() {
  gUIkits::mobile::detail::HdrRenderer renderer;
  EXPECT(renderer.init());
  std::array<uint16_t, 20> y{};
  std::array<uint16_t, 8> uv{};
  constexpr int codes[] = {64, 283, 500, 501, 502, 503, 721, 940};
  for (int x = 0; x < 8; ++x) y[x] = y[10 + x] = codes[x] << 6;
  uv.fill(512 << 6);
  auto *luma = reinterpret_cast<const uint8_t *>(y.data());
  auto *chroma = reinterpret_cast<const uint8_t *>(uv.data());
  CameraOutput sample{CameraEncoding::P010Hlg, 8, 2, 0,
                      {luma, 36, 20}, {chroma, 14, 16}, {chroma + 2, 14, 16}};
  EXPECT(!renderer.draw(sample, 8, 2, 13, false, false));
  --sample.first.bytes;
  EXPECT(!renderer.draw(sample, 8, 2, 0, false, false));
  ++sample.first.bytes;
  GLuint fbo = 0, buffer = 0;
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glGenRenderbuffers(1, &buffer);
  glBindRenderbuffer(GL_RENDERBUFFER, buffer);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGB10_A2, 8, 2);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffer);
  EXPECT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
  EXPECT(renderer.draw(sample, 8, 2, 0, false, false));
  uint32_t rgb[8]{};
  glReadPixels(0, 0, 8, 1, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, rgb);
  EXPECT(glGetError() == GL_NO_ERROR);
  for (int i = 0; i < 8; ++i) {
    int value = rgb[i] & 1023;
    EXPECT(std::abs(value - (codes[i] - 64) * 1023.0 / 876.0) < 1.1);
    if (i) EXPECT(value > int(rgb[i - 1] & 1023));
  }
  // Reuse the 10-bit target. Test the linear RAW path independently of camera access.
  gUIkits::mobile::detail::HdrRenderer raw;
  EXPECT(raw.init(true));
  std::array<uint16_t, 48> sensor{};
  const uint16_t ramp[] = {0, 1000, 4096, 16384, 32768, 49152, 62000, 65535};
  for (int i = 0; i < 48; ++i) sensor[i] = ramp[(i / 3) % 8];
  RawPreview source{reinterpret_cast<const uint8_t *>(sensor.data()), sizeof(sensor), 8, 2, {1, 1, 1}};
  EXPECT(!raw.draw_raw({}, 8, 2, 0, false, false));
  EXPECT(raw.upload(source) && raw.draw_raw({}, 8, 2, 0, false, false));
  glReadPixels(0, 0, 8, 1, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, rgb);
  EXPECT(glGetError() == GL_NO_ERROR && !(rgb[0] & 1023));
  EXPECT(std::abs(int(rgb[7] & 1023) - 767) <= 2);
  for (int i = 1; i < 8; ++i) EXPECT((rgb[i] & 1023) > (rgb[i - 1] & 1023));
  EXPECT(raw.draw_raw({1, 0, 0, 0}, 8, 2, 0, false, false));
  glReadPixels(0, 0, 8, 1, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, rgb);
  EXPECT((rgb[7] & 1023) > 880);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glDeleteFramebuffers(1, &fbo);
  glDeleteRenderbuffers(1, &buffer);
  source.gains[0] = 2.f;
  source.gains[2] = 1.4f;
  source.matrix[0] = 0.75f;
  source.matrix[3] = 0.25f;
  sensor[3] = 65535;
  sensor[4] = 30000;
  sensor[5] = 14000;
  sensor[18] = 51000;
  sensor[19] = 65535;
  EXPECT(raw.upload(source));
  for (RawAdjustments edits : {RawAdjustments{}, {-1, 0.25f, -1, 0.8f}, {1, -0.4f, 0.2f, -1}}) {
    EXPECT(raw.draw_raw(edits, 8, 2, 0, false, true));
    uint8_t expected[64]{}, actual[64]{};
    EXPECT(source.render(expected, sizeof(expected), edits));
    glReadPixels(0, 0, 8, 2, GL_RGBA, GL_UNSIGNED_BYTE, actual);
    EXPECT(glGetError() == GL_NO_ERROR);
    for (int i = 0; i < 64; ++i) EXPECT(std::abs(int(actual[i]) - expected[i ^ 32]) <= 2);
  }
  EXPECT(!raw.draw_raw({0, 0, NAN, 0}, 8, 2, 0, false, true));
  source.matrix[0] = NAN;
  EXPECT(!raw.upload(source));
  std::puts("PASS RAW RGB16 to HLG10, matrix, shadows, highlights and CPU/GPU SDR agreement");
  sample.uv.bytes = 16;
  sample.cr = {};
  for (auto format : {CameraEncoding::P010Hlg, CameraEncoding::P010Pq}) {
    sample.encoding = format;
    EXPECT(renderer.draw(sample, 8, 2, 0, false, true));
    uint8_t pixels[8][4]{};
    glReadPixels(0, 0, 8, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    EXPECT(glGetError() == GL_NO_ERROR);
    EXPECT(pixels[0][0] == 0 && pixels[7][0] > pixels[6][0]);
    for (int i = 1; i < 8; ++i) EXPECT(pixels[i][0] >= pixels[i-1][0]);
    const bool hlg = format == CameraEncoding::P010Hlg;
    EXPECT(std::abs(int(pixels[6][0]) - (hlg ? 222 : 248)) <= 2);
    EXPECT(std::abs(int(pixels[7][0]) - (hlg ? 248 : 255)) <= 2);
  }
  // Two BT.2020 color patches at 75% HLG signal with padded luma.
  sample.encoding = CameraEncoding::P010Hlg;
  for (int i = 0; i < 8; ++i) {
    y[i] = y[10 + i] = (i < 4 ? 237 : 103) << 6;
    uv[i] = (i < 4 ? (i % 2 ? 848 : 418) : (i % 2 ? 485 : 848)) << 6;
  }
  auto patches = [&](int angle, bool mirror, bool sdr) {
    EXPECT(renderer.draw(sample, 8, 8, angle, mirror, sdr));
    uint8_t a[4]{}, b[4]{}, edge[4]{};
    glReadPixels(angle ? 4 : 1, angle ? 6 : 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, a);
    glReadPixels(angle ? 4 : 6, angle ? 1 : 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, b);
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, edge);
    EXPECT(glGetError() == GL_NO_ERROR && !edge[0] && !edge[1] && !edge[2]);
    const auto *red = mirror ? b : a;
    const auto *blue = mirror ? a : b;
    EXPECT(red[0] > red[2] + 70 && blue[2] > blue[0] + 70);
  };
  patches(0, false, false);
  patches(0, true, true);
  patches(90, false, true);
  std::puts("PASS P010 RGB10_A2 adjacent codes, HLG and PQ to sRGB, BT.2020 patches, mirror, rotation");
}

void check_surface() {
  check_slots();
  const EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EXPECT(display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr));
  const EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                          EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                          EGL_STENCIL_SIZE, 8, EGL_NONE};
  EGLConfig config{};
  EGLint count = 0;
  EXPECT(eglChooseConfig(display, attrs, &config, 1, &count) && count == 1);
  const EGLint size[] = {EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE};
  EGLSurface target = eglCreatePbufferSurface(display, config, size);
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
  EXPECT(eglMakeCurrent(display, target, target, context));
  {
    gcanvas::opengles::CreateInfo info{};
    info.presentation = gcanvas::opengles::PresentationMode::External;
    info.host.framebuffer_size = [](void *, int *w, int *h) { *w = *h = 64; };
    info.metrics = {64, 64};
    info.resource_limits.max_images = 1;
    auto canvas = gcanvas::opengles::create_context(info);
    canvas->set_clear_color(gcanvas::color(0, 0, 0, 255));
    VideoSurface view(*canvas);
    VideoFrames frames(16, 8);
    EXPECT(!view.upload(frames) && !view.draw(0, 0, 64, 64));
    // Padded I420 with red and blue halves. Poison input after publish.
    std::array<uint8_t, 20 * 8> y{};
    std::array<uint8_t, 10 * 4> u{}, v{};
    for (int i = 0; i < 8; ++i)
      for (int j = 0; j < 16; ++j) y[i * 20 + j] = j < 8 ? 82 : 41;
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 8; ++j) {
        u[i * 10 + j] = j < 4 ? 90 : 240;
        v[i * 10 + j] = j < 4 ? 240 : 110;
      }
    EXPECT(frames.publish(VideoFormat::I420, VideoColor::Bt601Limited, 11,
                          {y.data(), y.size(), 20}, {u.data(), u.size(), 10}, {v.data(), v.size(), 10}));
    y.fill(0); u.fill(0); v.fill(0);
    EXPECT(view.upload(frames) && !view.upload(frames) && view.timestamp_us() == 11);
    EXPECT(!view.draw(0, 0, 64, 64, 27));
    auto render = [&](int angle, bool mirror) {
      EXPECT(view.draw(0, 0, 64, 64, angle, mirror));
      canvas->draw_frame();
      auto pixels = canvas->read_pixels();
      canvas->present_frame();
      EXPECT(pixels.size() == 64 * 64 * 4);
      return pixels;
    };
    auto pixel = [](const auto &p, int x, int y, int red, int green, int blue) {
      // GLES read_pixels returns glReadPixels rows from the bottom up.
      const auto *c = p.data() + ((63 - y) * 64 + x) * 4;
      if (std::abs(c[0] - red) > 5 || std::abs(c[1] - green) > 5 || std::abs(c[2] - blue) > 5) {
        std::fprintf(stderr, "Pixel (%d,%d) = %u %u %u\n", x, y, c[0], c[1], c[2]);
        EXPECT(false);
      }
    };
    auto p = render(0, false);
    pixel(p, 16, 32, 255, 0, 0);
    pixel(p, 48, 32, 0, 0, 255);
    pixel(p, 16, 4, 0, 0, 0);
    pixel(render(0, true), 16, 32, 0, 0, 255);
    pixel(render(90, false), 32, 16, 255, 0, 0);
    pixel(render(180, false), 16, 32, 0, 0, 255);
    pixel(render(270, false), 32, 16, 0, 0, 255);
    std::array<uint8_t, 192> nv12{};
    for (int frame = 0; frame < 32; ++frame) {
      std::fill_n(nv12.data(), 128, frame % 2 ? 150 : 76);
      for (int i = 128; i < 192; i += 2) {
        nv12[i] = frame % 2 ? 44 : 85;
        nv12[i + 1] = frame % 2 ? 21 : 255;
      }
      EXPECT(frames.publish_packed(VideoFormat::NV12, VideoColor::Bt601Full, frame + 12,
                                   nv12.data(), nv12.size()));
      EXPECT(view.upload(frames));
      pixel(render(0, false), 32, 32, frame % 2 ? 0 : 255, frame % 2 ? 255 : 0, 0);
    }
  }
  check_hdr();
  EXPECT(eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
  EXPECT(eglDestroyContext(display, context) && eglDestroySurface(display, target));
  EXPECT(eglTerminate(display));
  std::puts("PASS 10000 frames, GLES I420/NV12, rotation, mirror, aspect fit and 32 texture updates");
}
#undef EXPECT
} // namespace
