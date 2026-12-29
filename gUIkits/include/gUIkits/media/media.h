#pragma once

#include <cstdint>

namespace gUIkits::media {

// A build contract for one consumer target. Never infer hardware, grants or
// a remote connection from the presence of a header or a shared library.
enum class MediaFeature : std::uint8_t {
  Playback, Microphone, Opus, VideoCodec, RtcPublisher, CameraStream, ScreenStream, VideoSurface
};

enum class MediaPermission : std::uint8_t { Unknown, Denied, Granted };

enum class MediaStatus : std::uint8_t {
  NotBuilt, NoHost, NeedsPermission, Denied, Unavailable, Busy, Idle, Ready, Connecting,
  Active, Disconnected
};

struct MediaCapabilities {
  bool playback = false;
  bool voice = false;
  bool video_codec = false;
  bool rtc_publisher = false;
  bool camera = false;
  bool surface = false;
  bool microphone = false;
  bool screen = false;

  constexpr bool built(MediaFeature feature) const {
    switch (feature) {
    case MediaFeature::Playback: return playback;
    case MediaFeature::Microphone: return voice || microphone;
    case MediaFeature::Opus: return voice;
    case MediaFeature::VideoCodec: return video_codec;
    case MediaFeature::RtcPublisher: return rtc_publisher;
    case MediaFeature::VideoSurface: return surface;
    case MediaFeature::CameraStream: return camera;
    case MediaFeature::ScreenStream: return screen;
    }
    return false;
  }

  // The host provides a side-effect-free snapshot on its owner thread.
  // Never run a probe or prompt for access to a component that was omitted.
  template<class Probe>
  MediaStatus status(MediaFeature feature, Probe probe,
                     MediaPermission permission = MediaPermission::Unknown) const {
    if (!built(feature)) return MediaStatus::NotBuilt;
    if (feature == MediaFeature::Microphone || feature == MediaFeature::CameraStream ||
        feature == MediaFeature::ScreenStream) {
      if (permission == MediaPermission::Denied) return MediaStatus::Denied;
      if (permission != MediaPermission::Granted) return MediaStatus::NeedsPermission;
    }
    return probe(feature);
  }
};

// Internal linkage keeps differing target definitions out of the public ABI.
// Take the snapshot in the app target and pass it by value to shared UI code.
static constexpr MediaCapabilities compiled_media() {
  MediaCapabilities result{};
#ifdef GUIKITS_TURBO_PLAYBACK
  result.playback = true;
#endif
#ifdef GUIKITS_TURBO_MICROPHONE
  result.microphone = true;
#endif
#ifdef GUIKITS_TURBO_SCREEN
  result.screen = true;
#endif
#ifdef GUIKITS_TURBO_AUDIO
  result.playback = result.voice = true;
#endif
#ifdef GUIKITS_TURBO_VIDEO
  result.video_codec = true;
#endif
#ifdef GUIKITS_TURBO_RTC
  result.rtc_publisher = true;
#endif
#ifdef GUIKITS_TURBO_CAMERA
  result.camera = true;
#endif
#ifdef GUIKITS_VIDEO_SURFACE
  result.surface = true;
#endif
  return result;
}

} // namespace gUIkits::media
