#include <gUIkits/media/audio.h>
#include <gUIkits/media/camera.h>
#include <gUIkits/media/device_manager.h>
#include <gUIkits/media/media.h>
#include <gUIkits/media/media_session.h>
#include <gUIkits/media/playback.h>
#include <gUIkits/media/screen_capture.h>
#include <gUIkits/media/stream.h>
#include <gUIkits/media/video_frames.h>
#include <gUIkits/media/video_surface.h>
#include <gUIkits/mobile/audio.h>
#include <gUIkits/mobile/video_capture.h>
#include <gUIkits/mobile/video_surface.h>

#include <limits>
#include <thread>
#include <type_traits>
#include <tinytest.hpp>

using namespace gUIkits::media;
static_assert(std::is_same_v<AudioInput, gUIkits::mobile::AudioRecorder>);
static_assert(std::is_same_v<AudioOutput, gUIkits::mobile::AudioPlayer>);
static_assert(std::is_same_v<Camera, gUIkits::mobile::VideoCapture>);
static_assert(std::is_same_v<VideoSurface, gUIkits::mobile::VideoSurface>);
static_assert(!std::is_copy_constructible_v<DeviceManager::Lease>);

spec("gUIkits media") {
  it("checks the host grant before probing and separates PCM from Opus") {
    constexpr auto caps = compiled_media();
    static_assert(caps.built(MediaFeature::Microphone) && !caps.built(MediaFeature::Opus));
    int calls = 0;
    auto probe = [&](MediaFeature) { ++calls; return MediaStatus::Ready; };
    check(caps.status(MediaFeature::ScreenStream, probe) == MediaStatus::NeedsPermission);
    check(caps.status(MediaFeature::CameraStream, probe, MediaPermission::Denied) == MediaStatus::Denied);
    check(caps.status(MediaFeature::Opus, probe) == MediaStatus::NotBuilt);
    check_equal(calls, 0);
    check(caps.status(MediaFeature::ScreenStream, probe, MediaPermission::Granted) == MediaStatus::Ready);
    check_equal(calls, 1);
  }

  it("shares reservations across owners and releases the previous lease on move") {
    DeviceManager devices;
    auto copy = devices;
    auto camera = devices.try_acquire(Endpoint::Camera);
    auto other = copy.try_acquire(Endpoint::Speaker);
    check(camera && other);
    bool conflict = false;
    std::thread contender([&] { conflict = !copy.try_acquire(Endpoint::Camera); });
    contender.join();
    check(conflict);
    other = std::move(camera);
    camera.reset();
    check(!devices.try_acquire(Endpoint::Camera));
    check(bool(copy.try_acquire(Endpoint::Speaker)));
    other.reset();
    check(bool(copy.try_acquire(Endpoint::Camera)));
    std::vector<Device> invalid;
    check(!DeviceManager::enumerate(static_cast<Endpoint>(255), invalid));
  }

  it("retains the host reservation until the last native token is released") {
    DeviceManager manager;
    auto reserve = manager.reservation(Endpoint::Camera);
    auto first = reserve();
    check(bool(first));
    auto worker = first;
    first.reset();
    check(!manager.try_acquire(Endpoint::Camera));
    check(!reserve());
    std::thread closer([token = std::move(worker)]() mutable { token.reset(); });
    closer.join();
    check(bool(manager.try_acquire(Endpoint::Camera)));
    auto detached = DeviceManager{}.reservation(Endpoint::Screen);
    auto screen = detached();
    check(screen && !detached());
    screen.reset();
    check(bool(detached()));
  }

  it("rejects ungranted or externally reserved endpoints without opening hardware") {
    DeviceManager devices;
    Camera camera(devices);
    ScreenCapture screen(devices);
    const auto sink = [](const ScreenFrame &, void *) noexcept {};
    check(camera.start(MediaPermission::Denied) == MediaStatus::Denied);
    check(screen.start(MediaPermission::Unknown, sink, nullptr) == MediaStatus::NeedsPermission);
    check(screen.start(MediaPermission::Denied, sink, nullptr) == MediaStatus::Denied);
    check(screen.status() == MediaStatus::Denied);
    check(screen.start(MediaPermission::Granted, sink, nullptr, {0, 0}) == MediaStatus::Unavailable);
    auto video = devices.try_acquire(Endpoint::Camera);
    auto display = devices.try_acquire(Endpoint::Screen);
    check(video && display);
    check(camera.start(MediaPermission::Granted) == MediaStatus::Busy);
    check(screen.start(MediaPermission::Granted, sink, nullptr) == MediaStatus::Busy);
    camera.stop();
    screen.stop();
    check(!devices.try_acquire(Endpoint::Screen));
    check(!devices.try_acquire(Endpoint::Camera));

    AudioSession session;
    AudioInput input(devices);
    AudioOutput output(devices);
    const auto token = session.request(AudioSession::Mode::Call);
    check(!session.authorize(token + 1, true));
    check(!output.start(session));
    auto mic = devices.try_acquire(Endpoint::Microphone);
    auto speaker = devices.try_acquire(Endpoint::Speaker);
    check(mic && speaker);
    check(session.authorize(token, true));
    check(!input.start(session, [](const std::uint8_t *, std::size_t, std::uint64_t, void *) {}, nullptr));
    check(!output.start(session));
    std::size_t accepted = 1;
    check(!output.write(nullptr, 1, accepted));
    check(accepted == 0);
  }

  it("synchronously presents only complete external frames without copying") {
    std::uint8_t pixels[16]{};
    int calls = 0;
    const std::uint8_t *received = nullptr;
    VideoSink sink([&](const auto &, int, int, const auto *data, std::size_t) {
      ++calls;
      received = data;
    });
    check(!sink.present("", {2, 2, pixels, 16}));
    check(!sink.present("remote", {2, 2, pixels, 15}));
    check(!sink.present("remote", {2, 2, nullptr, 16}));
    check(!sink.present("remote", {std::numeric_limits<int>::max(), 2, pixels, 16}));
    check(sink.present("remote", {2, 2, pixels, 16}));
    check_equal(calls, 1);
    check(received == pixels);
  }

  it("converts BGRA and preserves the reader when the producer replaces pending frames") {
    VideoFrames frames(2, 2);
    std::uint8_t bytes[20] = {1,2,3,255, 4,5,6,255, 0,0,0,0, 7,8,9,255, 10,11,12,255};
    check(frames.publish(VideoFormat::BGRA, VideoColor::Bt601Limited, 1, {bytes, 20, 12}, {}));
    const auto *first = frames.take();
    check(first && first->rgba[0] == 3 && first->rgba[2] == 1 && first->rgba[8] == 9);
    ScreenFrame frame{2, 2, VideoFormat::RGBA, bytes, 16, 2};
    check(frame.publish(frames));
    frame.timestamp_us = 3;
    check(frame.publish(frames));
    frame.bytes = 15;
    check(!frame.publish(frames));
    check(first && first->rgba[0] == 3 && first->timestamp_us == 1);
    check(frames.dropped() == 1);
    const auto *last = frames.take();
    check(last && last->rgba[0] == 1 && last->timestamp_us == 3);
    check(!frames.take());
  }

  it("validates Android I420 and Apple NV12 screen payloads") {
    VideoFrames frames(2, 2);
    const std::uint8_t black[] = {16,16,16,16,128,128};
    for (auto format : {VideoFormat::I420, VideoFormat::NV12}) {
      ScreenFrame frame{2, 2, format, black, 5, 9};
      check(!frame.publish(frames));
      frame.bytes = 6;
      check(frame.publish(frames));
      const auto *image = frames.take();
      check(image && image->rgba[0] == 0 && image->rgba[3] == 255);
    }
  }

  it("rejects late preview input after the old device retires") {
    MediaSession session;
    const auto old = session.begin(MediaSession::Mode::Preview);
    check(session.retire(old));
    check(!session.begin(MediaSession::Mode::Still));
    check(session.released(old));
    const auto current = session.begin(MediaSession::Mode::Preview);
    check(!session.input(old));
    check(session.input(current));
    check(session.submitted(current));
  }
}
