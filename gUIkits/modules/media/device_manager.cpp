#include <gUIkits/media/device_manager.h>
#include <turbomedia/capture.h>
#include <turbomedia/playback.h>

#include <algorithm>
#include <array>

namespace gUIkits::media {
namespace {
template<std::size_t N>
std::string text(const char (&value)[N]) {
  return {value, std::find(value, value + N, '\0')};
}
}

bool DeviceManager::enumerate(Endpoint endpoint, std::vector<Device> &out) {
  out.clear();
  if (endpoint == Endpoint::Speaker) {
    std::array<playback_device_t, SALTS_PLAYBACK_MAX_DEVICES> devices{};
    std::size_t count = 0;
    if (playback_list_devices(devices.data(), devices.size(), &count) != SALTS_PLAYBACK_OK ||
        count > devices.size()) return false;
    for (std::size_t i = 0; i < count; ++i) {
      const auto &d = devices[i];
      out.push_back({endpoint, static_cast<int>(d.index), text(d.name), {}, d.is_default != 0,
                     std::make_shared<playback_device_t>(d)});
    }
    return true;
  }
  std::array<capture_device_t, SALTS_CAPTURE_MAX_DEVICES> devices{};
  int count;
  switch (endpoint) {
  case Endpoint::Microphone: count = capture_list_audio_devices(devices.data(), devices.size()); break;
  case Endpoint::Camera: count = capture_list_video_devices(devices.data(), devices.size()); break;
  case Endpoint::Screen: count = capture_list_screens(devices.data(), devices.size()); break;
  default: return false;
  }
  if (count < 0 || static_cast<std::size_t>(count) > devices.size()) return false;
  for (int i = 0; i < count; ++i) {
    const auto &d = devices[i];
    out.push_back({endpoint, d.index, text(d.name), text(d.id), d.is_default != 0, {}});
  }
  return true;
}

} // namespace gUIkits::media
