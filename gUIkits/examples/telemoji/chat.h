#pragma once

#include <gUIkits/json_value.h>
#include <gUIkits/interaction/navigation.h>

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

namespace telemoji {

using Json = gUIkits::JsonValue;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

std::string value(const Json &item, std::string_view key);
std::string content(const Json &message);
std::string trim(std::string text);
bool matches(std::string text, std::string query);
std::string duration(int seconds);
Json *find(Json &array, std::string_view id);

enum class Popup { None, Status, Chat, Emoji, Attachment, Poll, Call, Settings };
enum Field {
  SearchChats,
  SearchMessages,
  Composer,
  SearchEmoji,
  Question,
  Option1,
  Option2,
  Option3,
  Option4,
  FieldCount
};

struct Preferences {
  bool large_emoji = true;
  bool demo_replies = true;
};

struct Chat {
  explicit Chat(Json data);

  Json data;
  Json chats;
  int active = 0;
  Popup popup = Popup::None;
  bool dark = false;
  Preferences preferences;
  enum class Page { Chats, Thread };
  gUIkits::interaction::NavigationStack<Page> pages{Page::Chats};
  bool thread_open() const { return pages.current() == Page::Thread; }
  void open_thread() {
    if (!thread_open()) pages.push(Page::Thread);
  }
  bool search_messages = false;
  std::string category = "All";
  std::string status;
  std::string emoji_category = "smileys";
  std::vector<std::string> recent;
  std::string reply;
  std::string edit;
  std::string selected;
  std::string highlight;
  std::string jump;
  std::string toast;
  std::string toast_emoji;
  Clock::time_point toast_until{}, highlight_until{}, recording{};
  float scroll_from_bottom = 0;
  float list_scroll = 0;
  float emoji_scroll = 0;
  int poll_options = 2;

  Json &current() { return chats.as_array().at(active); }
  Json &messages() { return current().at("messages"); }
  Json *message(std::string_view id) { return find(messages(), id); }
  void select(int index);
  void notify(std::string text, std::string emoji);
  void send(std::string text, Json attachment = nullptr);
  void react(std::string_view id, std::string_view emoji);
  void pin(std::string_view id);
  void erase(std::string_view id);
  void vote(std::string_view id, std::size_t option);
  void clear();
  void show_message(std::string id);
  bool typing() const;
  bool advance(Clock::time_point now);
  int next_wake_ms(Clock::time_point now) const;

private:
  struct Response {
    int chat;
    Clock::time_point started;
    int stage = 0;
  };
  unsigned long serial_ = 0;
  std::vector<Response> responses_;
  Json new_message(const char *sender, std::string text);
};

} // namespace telemoji
