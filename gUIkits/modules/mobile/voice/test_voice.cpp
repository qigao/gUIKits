// Substitute only the hardware endpoints. Link TurboMedia's real Opus codec.
#include <gUIkits/mobile/voice.h>
#include <gUIkits/mobile/audio_queue.h>
#include <turbomedia/capture.h>
#include <turbomedia/playback.h>

#include <algorithm>
#include <atomic>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

using namespace std::chrono_literals;
using gUIkits::mobile::Voice;
struct playback {};
static capture_t mic{};
static playback_t speaker;
static int frames = 50, starts, stops, writes;
static std::vector<int16_t> output;

capture_t *audio_capture_create(const char *, const audio_capture_config_t *config) {
  assert(config->sample_rate == 48000 && config->channels == 1 && config->bits_per_sample == 16);
  return &mic;
}
void audio_capture_set_callback(capture_t *c, audio_capture_cb cb, void *ctx) {
  c->audio_cb = cb;
  c->user_data = ctx;
}
int capture_start(capture_t *c) {
  ++starts;
  std::array<int16_t, 960> samples;
  for (int i = 0; i < frames; ++i) {
    for (size_t j = 0; j < samples.size(); ++j)
      samples[j] = static_cast<int16_t>(9000 * std::sin((i * 960 + j) * 0.0575958653));
    const auto *p = reinterpret_cast<const uint8_t *>(samples.data());
    c->audio_cb(c, p, 512, 0, c->user_data);
    c->audio_cb(c, p + 512, sizeof(samples) - 512, 0, c->user_data);
    samples.fill(0);
  }
  return SALTS_CAPTURE_OK;
}
static std::atomic<bool> block_stop{false}, entered_stop{false};
void capture_stop(capture_t *) {
  if (block_stop) {
    entered_stop = true;
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (block_stop && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(1ms);
    assert(!block_stop && "UI waited for the device to stop");
  }
  ++stops;
}
void capture_destroy(capture_t *) {}
capture_state_t capture_get_state(capture_t *) { return SALTS_CAPTURE_STATE_RUNNING; }
int playback_create(const playback_device_t *, const playback_config_t *config, playback_t **sink) {
  assert(config->sample_rate == 48000 && config->channels == 1);
  *sink = &speaker;
  return SALTS_PLAYBACK_OK;
}
int playback_pause(playback_t *) { return SALTS_PLAYBACK_OK; }
int playback_resume(playback_t *) { return SALTS_PLAYBACK_OK; }
int playback_start(playback_t *) { return SALTS_PLAYBACK_OK; }
void playback_destroy(playback_t *) {}
size_t playback_get_buffered(const playback_t *) { return 0; }
int playback_write(playback_t *, const void *src, size_t bytes, size_t *written) {
  *written = ++writes == 1 ? 0 : std::min<size_t>(bytes, 246);
  const auto *pcm = static_cast<const int16_t *>(src);
  output.insert(output.end(), pcm, pcm + *written / 2);
  return SALTS_PLAYBACK_OK;
}

template<class Predicate> void wait_until(Predicate done) {
  for (int i = 0; i < 5000; ++i) {
    if (done()) return;
    std::this_thread::sleep_for(1ms);
  }
  assert(false && "worker stalled");
}

void check_stream() {
  using namespace gUIkits::mobile;
  AudioSession session;
  AudioPlayer player;
  AudioRecorder recorder;
  auto sink = [](const uint8_t *, size_t, uint64_t, void *) {};
  auto token = session.request(AudioSession::Mode::Playback);
  assert(token < 0 && !player.start(session) && !session.authorize(-token, true));
  assert(session.authorize(token, true) && !session.authorize(token, true));
  assert(!recorder.start(session, sink, nullptr));
  assert(!player.start(session, 44100) && !player.start(session, 48000, 3));
  assert(player.start(session) && !player.start(session));
  size_t n = 1;
  assert(!player.write(nullptr, 1, n) && !n);
  assert(player.pause() && player.resume());
  player.stop();
  session.release();
  AudioSession next;
  auto call = next.request(AudioSession::Mode::Call);
  assert(call > 0 && !next.authorize(token, true));
  assert(next.authorize(call, true) && next.can_record() && next.can_play());
  assert(player.start(next) && recorder.start(next, sink, nullptr));
  assert(!recorder.failed());
  gUIkits::media::AudioOutput second_output;
  gUIkits::media::AudioInput second_input;
  assert(!second_output.start(next) && !second_input.start(next, sink, nullptr));
  recorder.stop();
  player.stop();
  assert(second_output.start(next));
  second_output.stop();
  assert(gUIkits::media::DeviceManager::shared().try_acquire(gUIkits::media::Endpoint::Microphone));
  next.release();
  assert(!player.start(next) && !recorder.start(next, sink, nullptr));
  assert(starts == 1 && stops == 1);
  starts = stops = 0;

  OpusStream senderCodec(AudioSession::Mode::Call), receiverCodec(AudioSession::Mode::Call);
  OpusStream::Frame frame{}, decoded{};
  OpusStream::Packet packet{};
  assert(senderCodec && receiverCodec);
  assert(!senderCodec.decode(nullptr, 1, decoded));
  assert(!senderCodec.decode(packet.data(), packet.size() + 1, decoded));
  for (int i = 0; i < 100; ++i) {
    for (size_t j = 0; j < frame.size(); ++j)
      frame[j] = static_cast<int16_t>(12000 * std::sin((i * frame.size() + j) * .12));
    auto n = senderCodec.encode(frame, packet);
    assert(n > 0);
    if (i == 42) assert(receiverCodec.conceal_loss(decoded));
    else assert(receiverCodec.decode(packet.data(), n, decoded));
    n = receiverCodec.encode(frame, packet);
    assert(n && senderCodec.decode(packet.data(), n, decoded));
  }
  std::puts("PASS bidirectional Opus, 100 frames each way and one concealed packet");

  AudioQueue<1024> q;
  std::array<int16_t, 1025> data{};
  assert(q.write(data.data(), data.size()) == 1024);
  assert(!q.write(data.data(), 1) && q.read(data.data(), data.size()) == 1024);
  assert(!q.read(data.data(), 1));
  constexpr int samples = 480000;
  std::thread sender([&] {
    std::array<int16_t, 227> in{};
    for (int i = 0; i < samples;) {
      const int count = std::min(227, samples - i);
      for (int j = 0; j < count; ++j) in[j] = (i + j) % 32768;
      i += q.write(in.data(), count);
    }
  });
  for (int i = 0; i < samples;) {
    auto got = q.read(data.data(), 173);
    for (size_t j = 0; j < got; ++j) assert(data[j] == (i + j) % 32768);
    i += got;
  }
  sender.join();
  std::puts("PASS sessions, duplex mock, pause/resume and 480000 ordered PCM samples");
}

int main() {
  check_stream();
  Voice device;
  Voice::Result result;
  assert(device.record() && !device.record());
  int old = device.token();
  device.authorize(old, false);
  assert(!device.token() && !starts);
  assert(device.record());
  device.authorize(old, true);
  assert(device.waiting() && !starts);
  device.authorize(device.token(), true);
  wait_until([&] { return device.capturing(); });
  device.send();
  wait_until([&] { return device.poll(result); });
  assert(result.error.empty() && result.clip && result.clip->milliseconds() == 1000);
  size_t bytes = 0;
  for (const auto &packet : result.clip->packets) bytes += packet.size();
  assert(bytes && bytes < 96000 && starts == 1 && stops == 1);
  assert(device.play(result.clip) && device.token() < 0);
  device.authorize(device.token(), true);
  wait_until([&] { return device.poll(result); });
  assert(result.error.empty() && output.size() == 48000 && writes > 50);
  assert(*std::max_element(output.begin(), output.end()) > 2000);
  frames = 1501;
  assert(device.record());
  device.authorize(device.token(), true);
  wait_until([&] { return device.full(); });
  assert(!device.poll(result));
  device.cancel();
  assert(!device.token() && starts == 2 && stops == 2);
  wait_until([] { return !Voice::busy(); });
  frames = 50;
  block_stop = true;
  int stale = 0;
  {
    Voice leaving;
    assert(leaving.record() && !device.record());
    stale = leaving.token();
    leaving.authorize(stale, true);
    wait_until([&] { return leaving.capturing(); });
    leaving.cancel();
    assert(!leaving.token() && !leaving.running() && !leaving.poll(result));
  }
  wait_until([] { return entered_stop.load(); });
  assert(Voice::busy() && !device.record());
  block_stop = false;
  wait_until([] { return !Voice::busy(); });
  assert(stops == 3 && device.record());
  device.authorize(stale, true);
  assert(device.waiting() && !device.poll(result));
  device.cancel();
  assert(!Voice::busy());
  std::puts("PASS nonblocking retirement, exclusive worker and late authorization");
  std::printf("PASS Opus 48000 PCM samples -> %zu bytes -> %zu samples, %d writes, "
              "denial, stale permission, capacity and cancellation\n", bytes, output.size(), writes);
}
