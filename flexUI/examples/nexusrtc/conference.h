#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nexusrtc {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

enum class Join { WebRtc, Pstn, Sip };
enum class Tab { People, DialOut, Chat };
enum class Filter { All, Unmuted, Hands, Mobile, Muted };
enum class Dialog { None, DialIn, Scaling };

struct Participant {
  int id;
  std::string name, subtitle, person, role, codec;
  Join join;
  bool muted, video, hand, pinned = false;
  int hue;
  bool local() const { return id == 0; }
};

struct ChatMessage {
  std::string author, time, text;
  bool local = false, system = false;
};

struct Caption {
  std::string_view name, text;
};

struct Gallery {
  const Participant *spotlight = nullptr;
  bool share = false;
  std::vector<const Participant *> tiles, audio;
  int page = 0, pages = 1, first = 0, total = 0;
  int subscribed = 0, paused = 0;
  std::string_view layer;
};

struct PendingDial {
  std::string destination, label;
  Clock::time_point ready;
};

struct Reaction {
  std::string emoji;
  Clock::time_point start;
};

class Conference {
public:
  Conference();
  std::vector<Participant> people;
  std::vector<ChatMessage> chat;
  std::vector<Reaction> reactions;
  Tab tab = Tab::People;
  Filter filter = Filter::All;
  Dialog dialog = Dialog::None;
  std::optional<PendingDial> pending;
  std::string toast;
  int page = 0, density = 12, elapsed = 252, caption = 0;
  bool in_call = true, low_data = false, speaker = false, priority = true, ribbon = false;
  bool sharing = false, captions = false, handset = false;
  std::optional<bool> drawer;

  void load(int amount);
  Participant *find(int id);
  const Participant &local() const;
  void toggle_mute(int id);
  void toggle_pin(int id);
  void remove(int id);
  void mute_all();
  void lower_hands();
  void set_in_call(bool active);
  void add_mobile();
  bool dial(std::string number, std::string label);
  void cancel_dial();
  bool send_chat(std::string text);
  void react(std::string emoji);
  void notify(std::string text);
  bool tick(Clock::time_point now);
  Gallery gallery(bool compact) const;
  std::vector<const Participant *> roster(std::string_view query) const;
  int count(Filter selected) const;
  double audio_level(const Participant &participant) const;
  float animation_time() const;
  Caption current_caption() const;

private:
  Clock::time_point now_ = Clock::now(), started_ = now_, second_ = now_;
  Clock::time_point toast_until_{}, caption_at_ = now_;
  int next_id_ = 1, caller_seed_ = 1;
};

std::string trim(std::string text);
std::string initials(std::string_view name);
std::string call_time(int seconds);

} // namespace nexusrtc
