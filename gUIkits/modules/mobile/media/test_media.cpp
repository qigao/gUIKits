#include <gUIkits/mobile/media.h>
#include <gUIkits/mobile/media_session.h>
#include <gUIkits/mobile/preview_layout.h>

#ifdef GUIKITS_TURBO_PLAYBACK
#include <gUIkits/mobile/playback.h>
#endif
#ifdef GUIKITS_TURBO_AUDIO
#include <gUIkits/mobile/audio.h>
#endif
#ifdef GUIKITS_TURBO_VIDEO
#include <turbo_video_codec.h>
#endif
#ifdef GUIKITS_TURBO_RTC
#include <gUIkits/mobile/rtc.h>
#endif

#ifdef GUIKITS_TURBO_CAMERA
#include <gUIkits/mobile/video_capture.h>
#include <gUIkits/mobile/camera_output.h>
#include <gUIkits/mobile/bayer16.h>
#endif
#ifdef GUIKITS_VIDEO_SURFACE
#include "../video/test_surface.h"
#endif
#include <array>
#include <cstdio>
#include <cstdlib>

using namespace gUIkits::mobile;

static void check(bool condition, int line) {
  if (!condition) {
    std::fprintf(stderr, "media check failed at line %d\n", line);
    std::exit(1);
  }
}
#define CHECK(expr) check((expr), __LINE__)

static void check_camera_screen() {
  using C = CameraScreen;
  CHECK(C::requirements(C::Jpeg, true) == C::Camera);
  CHECK(C::requirements(C::Preview, true) == (C::Camera | C::Live | C::VideoLayer));
  CHECK(C::requirements(C::PqChart, false) == C::VideoLayer);
  for (int mode = C::HlgStill; mode <= C::Raw; ++mode) CHECK(!C::requirements(mode, true));
  CHECK(!C::requirements(-1, false));
  const int sizes[] = {0, 1, 1280, 720, 4080, 3072, 8160, 6144, 1919, 1080};
  CHECK(C::select(C::Jpeg, sizes, 10) == 4 && C::select(C::Raw, sizes, 10) == 2);
  CHECK(C::select(C::HlgStream, sizes, 10) == 1);
  CHECK(C::select(C::Jpeg, sizes, 9) == -1 && C::select(C::Jpeg, nullptr, 2) == -1);
  CHECK(C::select(C::HlgChart, sizes, 10) == -1);
  using P = PhotoScreen;
  int state = P::Idle;
  CHECK(!P::label(state, P::Use) && P::next(state, P::Decoded) == P::ignored);
  CHECK(P::next(state, P::Shutter) == P::Capturing);
  state = P::next(state, P::Toggle);
  CHECK(state == P::Previewing && P::next(state, P::Toggle) == P::Idle);
  state = P::next(state, P::Shutter);
  CHECK(state == P::Capturing && P::next(state, P::Shutter) == P::ignored);
  CHECK(P::next(state, P::Toggle) == P::Idle && P::next(state, P::Use) == P::ignored);
  state = P::next(state, P::Decoded);
  CHECK(state == P::Reviewing && P::label(state, P::Use));
  CHECK(P::next(state, P::Shutter) == P::Capturing);
  CHECK(P::next(state, P::Cancel) == P::Closed);
  state = P::next(state, P::Use);
  CHECK(state == P::Writing && P::next(state, P::WriteFailed) == P::Reviewing);
  for (int slot = 0; slot < P::slots; ++slot) CHECK(P::next(state, slot) == P::ignored);
  CHECK(P::next(state, P::Reset) == P::Idle);
  CHECK(P::next(state, P::Saved) == P::Closed);
  for (int event = -1; event <= P::Reset + 1; ++event)
    CHECK(P::next(P::Closed, event) == P::ignored && P::next(-1, event) == P::ignored);
  CHECK(!P::label(P::Idle, 4) && P::next(P::Idle, 99) == P::ignored);
  std::puts("PASS shared attachment controls, retake, cancellation, retry and duplicate suppression");
  std::puts("PASS shared camera policy, JPEG attachment scope, mode budgets and invalid sizes");
}

static void check_photo_layout() {
  using P = PhotoScreen;
  using L = PhotoLayout;
  CHECK(!L::measure(P::Idle, 0, 480).frames[L::Stage].width);
  CHECK(!L::measure(P::Closed, 320, 480).frames[L::Stage].width);
  CHECK(!L::measure(P::Reviewing, 32769, 240).frames[P::Use].height);
  for (int width : {240, 320, 375, 412, 440, 499, 500, 640, 900, 1366}) {
    for (int height : {220, 280, 320, 480, 812, 1024}) {
      for (int scale : {100, 130, 200}) {
        auto original = L::measure(P::Idle, width, height, scale).frames[L::Stage];
        for (int state = P::Idle; state <= P::Writing; ++state) {
          const auto layout = L::measure(state, width, height, scale);
          const auto stage = layout.frames[L::Stage];
          CHECK(stage.width > 0 && stage.height > 0);
          CHECK(stage.x == original.x && stage.y == original.y &&
                stage.width == original.width && stage.height == original.height);
          for (int i = 0; i < L::Count; ++i) {
            const auto a = layout.frames[i];
            CHECK(a.x >= 0 && a.y >= 0 && a.width >= 0 && a.height >= 0);
            CHECK(a.x + a.width <= width && a.y + a.height <= height);
            if (i < P::slots) {
              auto style = L::style(state, i);
              CHECK(style.enabled == (P::next(state, i) != P::ignored));
              CHECK(bool(style.text) == (a.width > 0));
              if (style.text) CHECK(a.width >= 48 && a.height >= 48);
            }
            if (!a.width || !a.height) continue;
            for (int j = 0; j < i; ++j) {
              const auto b = layout.frames[j];
              if (!b.width || !b.height) continue;
              CHECK(a.x + a.width <= b.x || b.x + b.width <= a.x ||
                    a.y + a.height <= b.y || b.y + b.height <= a.y);
            }
          }
        }
      }
    }
  }
  const auto wide = L::measure(P::Reviewing, 844, 390);
  CHECK(wide.frames[L::Stage].height == 390 && wide.frames[P::Use].x >= wide.frames[L::Stage].width);
  CHECK(L::measure(P::Reviewing, 320, 640).frames[P::Use].y >
        L::measure(P::Reviewing, 320, 640).frames[P::Shutter].y);
  CHECK(L::style(P::Idle, P::Shutter).background == L::style(P::Reviewing, P::Use).background);
  std::puts("PASS 900 safe viewport, font scale and attachment state combinations");
}

static void check_preview_layout() {
  using L = PreviewLayout;
  CHECK(!L::measure(0, 480).content_height && !L::measure(-1, 640).content_height);
  CHECK(!L::label(-1) && !L::label(L::Count));
  for (int width : {240, 280, 320, 375, 412, 440, 499, 500, 640, 844, 1024}) {
    for (int height : {220, 280, 320, 390, 480, 812, 1024}) {
      for (int scale : {100, 130, 160, 200}) {
        auto layout = L::measure(width, height, scale);
        const auto &frames = layout.frames;
        const auto tray = frames[L::Tray];
        CHECK(tray.height >= 48 && tray.height <= layout.content_height);
        CHECK(frames[L::Stage].height >= 48 && frames[L::Status].height > 0);
        for (int i = 0; i < L::Count; ++i) {
          const int first = i < L::Preview ? 0 : i < L::Exposure ? L::Preview : L::Exposure;
          const auto a = frames[i];
          CHECK(a.x >= 0 && a.y >= 0);
          CHECK(a.x + a.width <= (first ? tray.width : width));
          CHECK(a.y + a.height <= (first ? layout.content_height : height));
          if (first) CHECK(a.width >= 48 && a.height >= 48);
          if (!a.width || !a.height) continue;
          for (int j = first; j < i; ++j) {
            const auto b = frames[j];
            if (!b.width || !b.height) continue;
            CHECK(a.x + a.width <= b.x || b.x + b.width <= a.x ||
                  a.y + a.height <= b.y || b.y + b.height <= a.y);
          }
        }
        CHECK(frames[L::Png].y + frames[L::Png].height == layout.content_height);
        CHECK(frames[L::ToneMap].y + frames[L::ToneMap].height == layout.content_height);
      }
    }
  }
  std::puts("PASS 308 standalone camera and RAW layouts, reachability and target sizes");
}

static void check_session() {
  using namespace std::chrono_literals;
  using Mode = MediaSession::Mode;
  using Fault = MediaSession::Fault;
  using State = MediaSession::State;
  MediaSession session;
  const MediaSession::Time t{};
  auto old = session.begin(Mode::Preview, t);
  CHECK(old && !session.begin(Mode::Still, t) && !session.released(old));
  CHECK(!session.submitted(old, t) && session.expire(old, t + 7999ms) == Fault::None);
  CHECK(session.expire(old, t + 8s) == Fault::FirstFrameTimeout);
  CHECK(session.expire(old, t + 9s) == Fault::None && !session.input(old, t + 9s));
  CHECK(!session.begin(Mode::Preview, t) && session.released(old));
  auto id = session.begin(Mode::Preview, t);
  CHECK(id && id != old && !session.retire(old) && !session.released(old));
  CHECK(!session.input(old, t) && session.input(id, t + 1s));
  CHECK(session.snapshot().state == State::Starting);
  CHECK(session.submitted(id, t + 1s) && session.snapshot().state == State::Active);
  CHECK(session.input(id, t + 2500ms) && !session.input(id, t + 2s));
  CHECK(session.expire(id, t + 3s) == Fault::PresentationStalled && session.released(id));
  id = session.begin(Mode::Preview, t);
  CHECK(session.configure_rate(id, 1) && session.input(id, t) && session.submitted(id, t));
  CHECK(session.expire(id, t + 4s) == Fault::None && session.input(id, t + 4s));
  CHECK(session.submitted(id, t + 4s) && session.expire(id, t + 9s) == Fault::InputStalled);
  CHECK(session.released(id));
  id = session.begin(Mode::Still, t);
  CHECK(session.input(id, t) && session.expire(id, t + 60s) == Fault::None);
  CHECK(session.retire(id) && session.released(id) && !session.released(id));
  std::puts("PASS exclusive sessions, late callbacks, input and presentation timeouts");
}

#ifdef GUIKITS_TURBO_CAMERA
static void check_raw() {
  // Minimal IFD0 envelopes, not decodable photos.
  std::uint8_t le[26] = {'I', 'I', 42, 0, 8, 0, 0, 0, 1, 0, 0x12, 0xc6, 1, 0, 4, 0, 0, 0, 1, 4};
  std::uint8_t be[26] = {'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 0xc6, 0x12, 0, 1, 0, 0, 0, 4, 1, 4};
  std::uint8_t out[26]{};
  for (auto *data : {le, be}) {
    CameraOutput raw{CameraEncoding::Dng, 4080, 3072, 42, {data, 26, 0}};
    CHECK(!raw.is_hdr_video() && raw.packed_size() == 26 && !raw.copy_to(out, 25));
    CHECK(raw.copy_to(out, 26) && !std::memcmp(data, out, 26));
    --raw.first.bytes;
    CHECK(!raw.packed_size());
    ++raw.first.bytes;
    data[10] = 0;
    CHECK(!raw.packed_size());
    std::memset(data + 4, 0xff, 4);
    CHECK(!raw.packed_size());
  }
  constexpr float identity[9] = {1,0,0,0,1,0,0,0,1};
  for (int red = 0; red < 4; ++red) {
    std::uint8_t mosaic[10] = {64, 0, 64, 0, 255, 255, 64, 0, 64, 0};
    auto *r = mosaic + (red / 2) * 6 + (red % 2) * 2;
    r[0] = 255;
    r[1] = 3;
    Bayer16 raw{{mosaic, 10, 6}, 2, 2, red, 1023, {64, 64, 64, 64}, {1, 1, 1}};
    CHECK(raw.preview(out, 4, 2) && out[0] == 255 && !out[1] && !out[2] && out[3] == 255);
    CHECK(raw.develop_rows(out, 24, 0, 2, 0, identity, {}));
    for (int i = 0; i < 24; i += 6)
      CHECK(out[i] > 225 && !out[i + 2] && !out[i + 3] && !out[i + 4] && !out[i + 5]);
    CHECK(!raw.develop_rows(out, 23, 0, 2, 0, identity, {}));
    CHECK(!raw.develop_rows(out, 24, -1, 1, 0, identity, {}));
    CHECK(!raw.develop_rows(out, 24, 0, 2, 45, identity, {}));
    CHECK(!raw.preview(out, 3, 2) && !raw.preview(out, 4, 0));
    --raw.plane.bytes;
    CHECK(!raw.preview(out, 4, 2));
    ++raw.plane.bytes;
    raw.white = 64;
    CHECK(!raw.preview(out, 4, 2));
  }
  std::uint8_t gradient[16]{0,0, 80,0, 160,0, 240,0, 24,0, 100,0, 180,0, 255,0};
  Bayer16 strip{{gradient, 16, 8}, 4, 2, 0, 255, {}, {1,1,1}};
  std::uint8_t full[48], rotated[48];
  CHECK(strip.develop_rows(full, 48, 0, 2, 0, identity, {}));
  for (int angle : {0, 90, 180, 270}) {
    const int w = angle % 180 ? 2 : 4;
    for (int i = 0; i < 8 / w; ++i)
      CHECK(strip.develop_rows(rotated + i*w*6, w*6, i, 1, angle, identity, {}));
    for (int i = 0; i < 8; ++i) {
      const int x = i % 4, y = i / 4;
      const int dest = angle == 90 ? x*2 + 1-y : angle == 180 ? 7-i :
                       angle == 270 ? (3-x)*2 + y : i;
      CHECK(!std::memcmp(rotated + 6*dest, full + 6*i, 6));
    }
  }
  CHECK(strip.develop_rows(rotated, 48, 0, 2, 0, identity, {-1, 0.25f, -1, 0.2f}));
  CHECK(std::memcmp(full, rotated, 48) != 0);
  strip.plane.bytes--;
  CHECK(!strip.develop_rows(full, 48, 0, 2, 0, identity, {}));
  std::puts("PASS full-size RGB16 Bayer demosaic, edges, rotation, batch equivalence and bounds");
  std::uint8_t gray[8] = {0, 1, 0, 1, 0, 1, 0, 1};
  Bayer16 sensor{{gray, 8, 4}, 2, 2, 0, 1024, {}, {2, 1, 1}};
  std::uint8_t rgb[6]{};
  CHECK(!sensor.linear_preview(rgb, 5, 2) && sensor.linear_preview(rgb, 6, 2));
  RawPreview edit{rgb, 6, 1, 1, {2, 1, 1}};
  CHECK(edit.render(out, 4, 0, 0) && out[0] == 188 && out[1] == 137 && out[2] == 137);
  CHECK(edit.render(out, 4, 3, 0) && out[0] == 251 && out[2] == 247);
  CHECK(edit.render(out, 4, -2, 0) && out[0] == 99 && out[2] == 71);
  CHECK(edit.render(out, 4, 0, 1) && out[0] == 234 && out[1] == 137 && out[2] == 99);
  CHECK(edit.render(out, 4, 0, -1) && out[0] == 137 && out[2] == 188);
  CHECK(edit.render(out, 4, 0, 0) && out[0] == 188 && out[2] == 137);
  CHECK(!edit.render(out, 3, 0, 0) && !edit.render(out, 4, NAN, 0));
  CHECK(!edit.render(out, 4, 4, 0) && !edit.render(out, 4, 0, 2));
  edit.bytes = 5;
  CHECK(!edit.render(out, 4, 0, 0));
  std::puts("PASS linear RAW exposure, warmth, reset and bounds");
  std::puts("PASS RAW Bayer sites, padded rows, DNG byte orders and invalid inputs");
}
#endif

int main(int argc, char **argv) {
  check_session();
  check_camera_screen();
  check_photo_layout();
  check_preview_layout();
  (void)argc;
  (void)argv;
  constexpr auto media = compiled_media();
#ifdef GUIKITS_TURBO_CAMERA
  check_raw();
  static_assert(media.built(MediaFeature::CameraStream));
  auto forbidden = [](MediaFeature) { std::abort(); return MediaStatus::Active; };
  CHECK(media.status(MediaFeature::CameraStream, forbidden) == MediaStatus::NeedsPermission);
  CHECK(media.status(MediaFeature::CameraStream, forbidden, MediaPermission::Denied) == MediaStatus::Denied);
  const uint8_t y[] = {64, 0, 128, 0, 9, 9, 192, 0, 0xc0, 0xff};
  const uint8_t uv[] = {0x40, 0x80, 0x80, 0x81};
  uint8_t out[12]{};
  CameraOutput hdr{CameraEncoding::P010Hlg, 2, 2, 77, {y, 10, 6}, {uv, 2, 4}, {uv+2, 2, 4}};
  CHECK(!hdr.copy_to(out, 11) && hdr.copy_to(out, 12));
  CHECK(out[0] == 64 && out[4] == 192 && out[6] == 0xc0 && out[7] == 0xff &&
        std::memcmp(out + 8, uv, 4) == 0);
  hdr.encoding = CameraEncoding::P010Pq;
  hdr.cr = {};
  CHECK(!hdr.packed_size());
  hdr.uv.bytes = 4;
  CHECK(hdr.copy_to(out, 12) && std::memcmp(out + 8, uv, 4) == 0);
  hdr.first.bytes--;
  CHECK(!hdr.packed_size());
  const uint8_t markers[] = {0xff, 0xd8, 0x42, 0xff, 0xd9};
  CameraOutput photo{CameraEncoding::Jpeg, 2, 2, 78, {markers, sizeof markers}};
  CHECK(photo.copy_to(out, 12) && std::memcmp(out, markers, sizeof markers) == 0);
  --photo.first.bytes;
  CHECK(!photo.packed_size());
  VideoCapture capture;
  CHECK(capture.start(MediaPermission::Unknown) == MediaStatus::NeedsPermission);
  CHECK(capture.start(MediaPermission::Denied) == MediaStatus::Denied);
  CHECK(capture.start_mjpeg(MediaPermission::Denied, nullptr,
        [](const CameraOutput &, void *) noexcept { std::abort(); }, nullptr) == MediaStatus::Denied);
  CHECK(capture.start_mjpeg(MediaPermission::Granted, nullptr, nullptr, nullptr) == MediaStatus::Unavailable);
  CHECK(!capture.frames());
  capture.stop();
  CHECK(capture.status() == MediaStatus::Idle);
#else
  static_assert(!media.built(MediaFeature::CameraStream));
#endif
#ifdef GUIKITS_VIDEO_SURFACE
  static_assert(media.built(MediaFeature::VideoSurface));
  check_surface();
#else
  static_assert(!media.built(MediaFeature::VideoSurface));
#endif
  static_assert(!media.built(MediaFeature::ScreenStream));
  CHECK(media.status(MediaFeature::ScreenStream, [](MediaFeature) {
    std::abort();
    return MediaStatus::Active;
  }) == MediaStatus::NotBuilt);
#ifdef GUIKITS_TURBO_PLAYBACK
  static_assert(media.built(MediaFeature::Playback));
  AudioSession session;
  AudioPlayer player;
  auto token = session.request(AudioSession::Mode::Playback);
  CHECK(token < 0 && !player.start(session));
  CHECK(session.authorize(token, true));
  CHECK(player.start(session));
  std::array<std::int16_t, 960> silence{};
  std::size_t written = 0;
  CHECK(player.write(silence.data(), silence.size(), written) && written > 0);
  player.stop();
  session.release();
#endif
#ifdef GUIKITS_TURBO_AUDIO
  static_assert(media.built(MediaFeature::Microphone));
  int probes = 0;
  auto probe = [&](MediaFeature) {
    ++probes;
    return MediaStatus::Busy;
  };
  CHECK(media.status(MediaFeature::Microphone, probe) == MediaStatus::NeedsPermission);
  CHECK(media.status(MediaFeature::Microphone, probe, MediaPermission::Denied) == MediaStatus::Denied);
  CHECK(probes == 0);
  CHECK(media.status(MediaFeature::Microphone, probe, MediaPermission::Granted) == MediaStatus::Busy);
  CHECK(probes == 1);
  OpusStream opus(AudioSession::Mode::Call);
  CHECK(static_cast<bool>(opus));
  AudioRecorder mic;
  CHECK(!mic.start(session, [](const uint8_t *, size_t, uint64_t, void *) {}, nullptr));
#else
  static_assert(!media.built(MediaFeature::Microphone));
#endif
#ifdef GUIKITS_TURBO_VIDEO
  static_assert(media.built(MediaFeature::VideoCodec));
  const turbo_video_codec_config_t format{64, 48, 30, 128000, 30, 1, 30};
  auto *encoder = turbo_video_codec_create_encoder("vp8", &format);
  auto *decoder = turbo_video_codec_create_decoder("vp8", &format);
  CHECK(encoder && decoder);
  std::array<uint8_t, 64 * 48 * 3 / 2> image{}, result{};
  image.fill(128);
  for (int y = 0; y < 48; ++y)
    for (int x = 0; x < 64; ++x) image[y * 64 + x] = x < 32 ? 48 : 192;
  std::array<uint8_t, 16384> packet{};
  size_t bytes = packet.size(), decoded = result.size();
  turbo_encoded_frame_t info{};
  CHECK(turbo_video_codec_encode(encoder, image.data(), image.size(), packet.data(),
                                 &bytes, &info) == TURBO_CODEC_OK);
  CHECK(bytes > 0 && bytes <= packet.size() && info.is_keyframe);
  CHECK(turbo_video_codec_decode(decoder, packet.data(), bytes, result.data(),
                                 &decoded) == TURBO_CODEC_OK);
  CHECK(decoded == image.size() && result[16] < 80 && result[48] > 160);
  turbo_video_codec_destroy(decoder);
  turbo_video_codec_destroy(encoder);
#endif
#ifdef GUIKITS_TURBO_RTC
  static_assert(media.built(MediaFeature::RtcPublisher));
  CHECK(publisher_status(nullptr) == MediaStatus::NoHost);
  turbo_rtc_client_config_t config{};
  turbo_rtc_client_config_init(&config);
  CHECK(argc == 2);
  config.ca_file = argv[1];
  config.whip_base_url = "https://localhost";
  config.whip_path = "/whip";
  turbo_rtc_client_t *client = nullptr;
  CHECK(turbo_rtc_client_create(&config, &client) == TURBO_RTC_CLIENT_OK);
  CHECK(publisher_status(client) == MediaStatus::Idle);
  const auto prepared = turbo_rtc_client_prepare(client);
  if (prepared != TURBO_RTC_CLIENT_OK) {
    std::fprintf(stderr, "Publisher prepare failed (%d)\n", int(prepared));
    turbo_rtc_client_destroy(client);
    return 1;
  }
  CHECK(publisher_status(client) == MediaStatus::Ready);
  turbo_rtc_client_snapshot_t snapshot{};
  turbo_rtc_client_snapshot_init(&snapshot);
  CHECK(turbo_rtc_client_snapshot(client, &snapshot) == TURBO_RTC_CLIENT_OK);
  CHECK(!snapshot.connected && !snapshot.session_active && snapshot.frames_sent == 0);
  // No start(), no signaling and no packets sent.
  CHECK(turbo_rtc_client_stop(client) == TURBO_RTC_CLIENT_OK);
  CHECK(publisher_status(client) == MediaStatus::Disconnected);
  CHECK(turbo_rtc_client_destroy(client) == TURBO_RTC_CLIENT_OK);
#endif
  std::printf("PASS playback=%d voice=%d video=%d rtc=%d surface=%d camera=%d\n",
              media.playback, media.voice, media.video_codec, media.rtc_publisher,
              media.surface, media.camera);
}
