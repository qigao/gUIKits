#pragma once

#include <gUIkits/mobile/audio.h>

#include <memory>
#include <string>
#include <vector>

namespace gUIkits::mobile {

// In-memory Opus packets, not an Ogg file. Only the worker mutates a new clip.
struct VoiceClip {
  std::vector<std::vector<std::uint8_t>> packets;
  int milliseconds() const { return static_cast<int>(packets.size()) * 20; }
};

class Voice {
public:
  using Clip = std::shared_ptr<const VoiceClip>;
  struct Result {
    Clip clip;
    std::string error;
  };

  Voice() = default;
  ~Voice() { cancel(); }
  Voice(const Voice &) = delete;
  Voice &operator=(const Voice &) = delete;

  // UI thread only. A positive token asks the host for microphone permission
  // and focus, a negative token asks for playback focus. Zero releases focus.
  bool record();
  bool play(Clip clip);
  int token() const;
  bool waiting() const;
  bool capturing() const;
  bool full() const;
  bool running() const;
  // The UI can drop its request immediately. The worker retains the
  // endpoint until stop returns. A competing request reports busy.
  static bool busy();
  void authorize(int token, bool allowed);
  void send();
  void cancel();
  bool poll(Result &result);

private:
  struct Job;
  struct Worker;
  static Worker &worker();
  std::shared_ptr<Job> job_;
  bool request(Clip clip);
};
} // namespace gUIkits::mobile
