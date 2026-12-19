// Device smoke check. Only digital silence is sent to the output device.
#include <gUIkits/mobile/voice.h>
#include <turbo_audio_codec.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <thread>

int main() {
  using namespace gUIkits::mobile;
  using namespace std::chrono_literals;
  const turbo_audio_codec_config_t cfg{48000, 1, 24000, 20, 0, 0, 5};
  auto *encoder = turbo_audio_codec_create_encoder("opus", &cfg);
  if (!encoder) return 1;
  auto clip = std::make_shared<VoiceClip>();
  std::array<int16_t, 960> silence{};
  std::array<uint8_t, 4000> packet{};
  for (int i = 0; i < 15; ++i) {
    size_t n = packet.size();
    if (turbo_audio_codec_encode(encoder, reinterpret_cast<const uint8_t *>(silence.data()),
           sizeof(silence), packet.data(), &n, nullptr) != TURBO_CODEC_OK) {
      turbo_audio_codec_destroy(encoder);
      return 2;
    }
    clip->packets.emplace_back(packet.begin(), packet.begin() + n);
  }
  turbo_audio_codec_destroy(encoder);
  Voice player;
  if (!player.play(clip)) return 3;
  player.authorize(player.token(), true);
  Voice::Result result;
  for (int i = 0; i < 500; ++i) {
    if (player.poll(result)) {
      if (!result.error.empty()) {
        std::fprintf(stderr, "%s\n", result.error.c_str());
        return 4;
      }
      std::puts("PASS 300 ms Opus silence drained through TurboMedia playback");
      return 0;
    }
    std::this_thread::sleep_for(10ms);
  }
  return 5;
}
