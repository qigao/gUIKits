#include <gUIkits/mobile/voice.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cstring>
#include <thread>

namespace gUIkits::mobile {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr int rate = 48000, frame = rate / 50;
using Frame = OpusStream::Frame;
static_assert(frame == std::tuple_size<Frame>::value);

struct Recording {
  std::vector<int16_t> data = std::vector<int16_t>(30 * rate);
  std::atomic<size_t> used{0};

  static void copy(const uint8_t *input, size_t frames, uint64_t, void *context) {
    auto &r = *static_cast<Recording *>(context);
    const auto offset = r.used.load(std::memory_order_relaxed);
    const auto n = std::min(frames, r.data.size() - offset);
    if (n && input) {
      std::memcpy(r.data.data() + offset, input, n * sizeof(int16_t));
      r.used.store(offset + n, std::memory_order_release);
    }
  }
};
} // namespace

// The device worker never borrows the UI owner. Its lifetime includes
// device destruction, even when the screen that requested it is gone.
struct Voice::Job {
  AudioSession session_;
  Clip source_;
  enum Command { Continue, Send, Cancel };
  std::atomic<Command> command_{Continue};
  std::mutex gate_;
  std::condition_variable confirmed_;
  std::atomic<bool> recording_{false}, full_{false}, done{false};
  Result result;

  void signal(Command command) {
    {
      std::lock_guard<std::mutex> lock(gate_);
      command_ = command;
    }
    confirmed_.notify_one();
  }
  Result capture();
  Result playback();
};

// One short-note endpoint per process. The mutex protects admission only.
// No device, codec, or blocking drain operation runs under this mutex.
struct Voice::Worker {
  std::mutex gate;
  std::condition_variable wake;
  std::shared_ptr<Job> current;
  bool submitted = false;
  bool closing = false;
  std::thread thread;

  Worker() : thread([this] { run(); }) {}
  ~Worker() {
    {
      std::lock_guard<std::mutex> lock(gate);
      closing = true;
      if (current) current->signal(Job::Cancel);
    }
    wake.notify_one();
    thread.join();
  }

  void run() {
    std::unique_lock<std::mutex> lock(gate);
    for (;;) {
      wake.wait(lock, [this] { return closing || submitted; });
      if (closing) return;
      auto job = current;
      lock.unlock();
      try {
        job->result = job->source_ ? job->playback() : job->capture();
      } catch (...) {
        job->result = {{}, "Audio worker failed"};
      }
      lock.lock();
      submitted = false;
      current.reset();
      job->done.store(true, std::memory_order_release);
      lock.unlock();
      job.reset();
      lock.lock();
    }
  }
};

Voice::Worker &Voice::worker() {
  static Worker instance;
  return instance;
}

bool Voice::busy() {
  auto &w = worker();
  std::lock_guard<std::mutex> lock(w.gate);
  return bool(w.current);
}

bool Voice::request(Clip clip) {
  if (job_) return false;
  try {
    auto &w = worker();
    auto job = std::make_shared<Job>();
    std::lock_guard<std::mutex> lock(w.gate);
    if (w.current || w.closing) return false;
    if (!job->session_.request(clip ? AudioSession::Mode::Playback : AudioSession::Mode::Record))
      return false;
    job->source_ = std::move(clip);
    w.current = job_ = std::move(job);
    return true;
  } catch (...) { return false; }
}

bool Voice::record() { return request({}); }
bool Voice::play(Clip clip) {
  return clip && !clip->packets.empty() && clip->packets.size() <= 1500 && request(std::move(clip));
}
int Voice::token() const { return job_ ? job_->session_.token() : 0; }
bool Voice::waiting() const { return job_ && job_->session_.waiting(); }
bool Voice::capturing() const { return job_ && job_->recording_.load(); }
bool Voice::full() const { return job_ && job_->full_.load(); }
bool Voice::running() const { return job_ && !waiting(); }

void Voice::authorize(int token, bool allowed) {
  if (!waiting() || token != this->token()) return;
  if (!allowed) { cancel(); return; }
  auto &w = worker();
  {
    std::lock_guard<std::mutex> lock(w.gate);
    if (w.current != job_ || !job_->session_.authorize(token, true)) return;
    w.submitted = true;
  }
  w.wake.notify_one();
}

void Voice::send() {
  if (token() > 0 && running()) job_->signal(Job::Send);
}

void Voice::cancel() {
  if (!job_) return;
  auto old = std::move(job_);
  auto &w = worker();
  std::lock_guard<std::mutex> lock(w.gate);
  if (w.current != old) return;
  if (w.submitted) old->signal(Job::Cancel);
  else w.current.reset();
}

bool Voice::poll(Result &result) {
  if (!job_ || !job_->done.load(std::memory_order_acquire)) return false;
  result = std::move(job_->result);
  job_.reset();
  return true;
}

Voice::Result Voice::Job::capture() {
  Recording r;
  if (command_ == Cancel) return {};
  AudioRecorder mic;
  if (!mic.start(session_, Recording::copy, &r)) return {{}, "Cannot start microphone"};
  recording_ = true;
  auto deadline = Clock::now() + 3s;
  size_t previous = 0;
  bool failed = false;
  while (command_ == Continue) {
    const auto count = r.used.load(std::memory_order_acquire);
    if (count == r.data.size()) break;
    if (count != previous) deadline = Clock::now() + 3s;
    previous = count;
    if (Clock::now() > deadline || mic.failed()) {
      failed = true;
      break;
    }
    std::this_thread::sleep_for(10ms);
  }
  mic.stop();
  recording_ = false;
  if (failed) return {{}, "Microphone stopped"};
  full_ = r.used == r.data.size();
  if (full_) {
    std::unique_lock<std::mutex> lock(gate_);
    confirmed_.wait(lock, [this] { return command_ != Continue; });
  }
  if (command_ == Cancel) return {};
  const auto samples = r.used.load();
  if (samples < frame) return {{}, "Recording too short"};
  OpusStream encoder(AudioSession::Mode::Record);
  if (!encoder) return {{}, "Opus encoder unavailable"};
  auto clip = std::make_shared<VoiceClip>();
  OpusStream::Packet packet{};
  Frame pcm{};
  size_t remaining = 256 * 1024;
  for (size_t i = 0; i < samples; i += frame) {
    if (command_ == Cancel) return {};
    // The preallocated buffer is zero-filled and a multiple of one frame.
    std::copy_n(r.data.data() + i, frame, pcm.data());
    auto size = encoder.encode(pcm, packet);
    if (!size || size > remaining) return {{}, "Cannot encode voice note"};
    remaining -= size;
    clip->packets.emplace_back(packet.begin(), packet.begin() + size);
  }
  return {std::move(clip), {}};
}

Voice::Result Voice::Job::playback() {
  OpusStream decoder(AudioSession::Mode::Playback);
  if (!decoder) return {{}, "Opus decoder unavailable"};
  if (command_ == Cancel) return {};
  AudioPlayer speaker;
  if (!speaker.start(session_)) return {{}, "Cannot start playback"};
  Frame pcm{};
  for (const auto &packet : source_->packets) {
    if (command_ == Cancel) return {};
    if (!decoder.decode(packet.data(), packet.size(), pcm)) return {{}, "Cannot decode voice note"};
    const auto deadline = Clock::now() + 2s;
    for (size_t offset = 0; offset < pcm.size();) {
      if (command_ == Cancel) return {};
      size_t written = 0;
      if (Clock::now() > deadline ||
          !speaker.write(pcm.data() + offset, pcm.size() - offset, written)) return {{}, "Playback stopped"};
      offset += written;
      if (!written) std::this_thread::sleep_for(5ms);
    }
  }
  const auto deadline = Clock::now() + 2s;
  while (command_ != Cancel && speaker.buffered()) {
    if (Clock::now() > deadline) return {{}, "Playback stalled"};
    std::this_thread::sleep_for(5ms);
  }
  // The device can still own the last submitted period after the ring empties.
  for (int i = 0; i < 12 && command_ != Cancel; ++i) std::this_thread::sleep_for(10ms);
  return {};
}
} // namespace gUIkits::mobile
