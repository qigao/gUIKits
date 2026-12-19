#include "chat.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <random>

namespace telemoji {

std::string value(const Json &item, std::string_view key) {
  const auto it = item.find(key);
  return it != item.end() && it->is_string() ? it->get<std::string>() : "";
}

std::string content(const Json &message) {
  const auto text = value(message, "text");
  return text.empty() && message.contains("attachment") ? value(message["attachment"], "title")
                                                        : text;
}

std::string trim(std::string text) {
  const auto visible = [](unsigned char ch) { return !std::isspace(ch); };
  const auto first = std::find_if(text.begin(), text.end(), visible);
  return first == text.end()
             ? ""
             : std::string(first, std::find_if(text.rbegin(), text.rend(), visible).base());
}

bool matches(std::string text, std::string query) {
  const auto lower = [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); };
  std::transform(text.begin(), text.end(), text.begin(), lower);
  std::transform(query.begin(), query.end(), query.begin(), lower);
  return text.find(query) != std::string::npos;
}

std::string duration(int seconds) {
  return std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") +
         std::to_string(seconds % 60);
}

Json *find(Json &array, std::string_view id) {
  const auto it = std::find_if(array.begin(), array.end(),
                               [&](const Json &item) { return value(item, "id") == id; });
  return it == array.end() ? nullptr : &*it;
}

Chat::Chat(Json fixture) : data(std::move(fixture)), chats(data.at("chats")) {
  recent = {"✨", "🔥", "❤️", "😂", "🚀", "👍", "🎉", "☕"};
}

void Chat::select(int index) {
  active = index;
  current()["unread"] = 0;
  open_thread();
  search_messages = false;
  popup = Popup::None;
  selected.clear();
  reply.clear();
  edit.clear();
  jump.clear();
  highlight.clear();
  recording = {};
  scroll_from_bottom = 0;
}

void Chat::notify(std::string text, std::string emoji) {
  toast = std::move(text);
  toast_emoji = std::move(emoji);
  toast_until = Clock::now() + 2200ms;
}

Json Chat::new_message(const char *sender, std::string text) {
  const auto now = std::time(nullptr);
  char time[8]{};
  std::strftime(time, sizeof(time), "%H:%M", std::localtime(&now));
  return {{"id", "sent_" + std::to_string(++serial_)},
          {"sender", sender},
          {"text", std::move(text)},
          {"time", time},
          {"reactions", Json::array()}};
}

void Chat::send(std::string text, Json attachment) {
  text = trim(std::move(text));
  if (text.empty() && attachment.is_null())
    return;

  if (!edit.empty() && attachment.is_null()) {
    if (auto *msg = message(edit)) {
      (*msg)["text"] = std::move(text);
      (*msg)["edited"] = true;
      notify("Message updated", "✏️");
    }
    edit.clear();
    return;
  }

  auto msg = new_message("me", attachment.is_null() ? text : value(attachment, "caption"));
  msg["status"] = current().value("isSavedMessages", false) ? "read" : "sent";
  if (const auto *original = message(reply)) {
    auto sender = value(*original, "senderName");
    if (sender.empty())
      sender = value(current(), "name");
    if (value(*original, "sender") == "me")
      sender = "You";
    auto quoted = content(*original);
    if (quoted.empty())
      quoted = "Attachment";
    msg["replyTo"] = {
        {"id", reply}, {"senderName", std::move(sender)}, {"text", std::move(quoted)}};
  }
  if (!attachment.is_null())
    msg["attachment"] = std::move(attachment);
  messages().push_back(std::move(msg));
  reply.clear();
  popup = Popup::None;
  scroll_from_bottom = 0;
  responses_.push_back({active, Clock::now()});
}

void Chat::react(std::string_view id, std::string_view emoji) {
  auto *msg = message(id);
  if (!msg)
    return;
  auto &reactions = (*msg)["reactions"].as_array();
  const auto it = std::find_if(reactions.begin(), reactions.end(), [&](const Json &reaction) {
    return value(reaction, "emoji") == emoji;
  });
  if (it == reactions.end()) {
    reactions.push_back({{"emoji", emoji}, {"count", 1}, {"me", true}});
  } else {
    const bool mine = it->value("me", false);
    const int count = it->value("count", 0) + (mine ? -1 : 1);
    if (count <= 0)
      reactions.erase(it);
    else {
      (*it)["count"] = count;
      (*it)["me"] = !mine;
    }
  }
  selected.clear();
}

void Chat::pin(std::string_view id) {
  if (!message(id))
    return;
  const bool pinned = value(current(), "pinnedMessageId") == id;
  current()["pinnedMessageId"] = pinned ? Json(nullptr) : Json(id);
  selected.clear();
  notify(pinned ? "Message unpinned" : "Message pinned to top", "📌");
}

void Chat::erase(std::string_view id) {
  auto &history = messages().as_array();
  history.erase(std::remove_if(history.begin(), history.end(),
                               [&](const Json &msg) { return value(msg, "id") == id; }),
                history.end());
  if (value(current(), "pinnedMessageId") == id)
    current()["pinnedMessageId"] = nullptr;
  if (reply == id)
    reply.clear();
  if (edit == id)
    edit.clear();
  selected.clear();
  notify("Message deleted", "🗑️");
}

void Chat::vote(std::string_view id, std::size_t option) {
  if (auto *msg = message(id)) {
    auto &options = (*msg)["attachment"]["options"];
    if (option >= options.size())
      return;
    auto &item = options[option];
    const bool voted = item.value("voted", false);
    item["voted"] = !voted;
    item["votes"] = std::max(0, item.value("votes", 0) + (voted ? -1 : 1));
  }
}

void Chat::clear() {
  messages().clear();
  current()["pinnedMessageId"] = nullptr;
  selected.clear();
  reply.clear();
  edit.clear();
  popup = Popup::None;
  notify("Chat history cleared", "🧹");
}

void Chat::show_message(std::string id) {
  jump = id;
  highlight = std::move(id);
  highlight_until = Clock::now() + 1400ms;
}

bool Chat::typing() const {
  return preferences.demo_replies && std::any_of(responses_.begin(), responses_.end(), [&](const Response &response) {
    return response.chat == active && response.stage == 2;
  });
}

int Chat::next_wake_ms(Clock::time_point now) const {
  auto next = Clock::time_point::max();
  if (!toast.empty()) next = toast_until;
  if (!highlight.empty()) next = (std::min)(next, highlight_until);
  if (recording != Clock::time_point{}) {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - recording);
    next = (std::min)(next, recording + elapsed + 1s);
  }
  for (const auto &response : responses_) {
    auto delay = response.stage == 0 ? 850ms : response.stage == 1 ? 1050ms : 2600ms;
    next = (std::min)(next, response.started + delay);
  }
  if (next == Clock::time_point::max()) return -1;
  return static_cast<int>((std::max)(0ms, std::chrono::ceil<std::chrono::milliseconds>(next - now)).count());
}

bool Chat::advance(Clock::time_point now) {
  bool changed = false;
  for (auto &response : responses_) {
    auto &target = chats[response.chat];
    const auto elapsed = now - response.started;
    if (elapsed >= 850ms && response.stage == 0) {
      for (auto &msg : target["messages"]) {
        if (value(msg, "status") == "sent")
          msg["status"] = "read";
      }
      response.stage = preferences.demo_replies && target.contains("autoReplies") &&
                               !target["autoReplies"].empty() ? 1 : 3;
      changed = true;
    }
    if (!preferences.demo_replies && (response.stage == 1 || response.stage == 2)) {
      response.stage = 3;
      changed = true;
    }
    if (elapsed >= 1050ms && response.stage == 1) {
      response.stage = 2;
      changed = true;
    }
    if (elapsed >= 2600ms && response.stage == 2) {
      const auto &pool = target["autoReplies"];
      static std::mt19937 random(std::random_device{}());
      const auto index = std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(random);
      auto msg = new_message("them", pool[index].get<std::string>());
      if (value(target, "id") == "c2")
        msg["senderName"] = "Elena Rostova";
      target["messages"].push_back(std::move(msg));
      if (response.chat == active)
        scroll_from_bottom = 0;
      response.stage = 3;
      changed = true;
    }
  }
  responses_.erase(std::remove_if(responses_.begin(), responses_.end(),
                                  [](const Response &response) { return response.stage == 3; }),
                   responses_.end());
  if (!toast.empty() && now >= toast_until) {
    toast.clear();
    changed = true;
  }
  if (!highlight.empty() && now >= highlight_until) {
    highlight.clear();
    changed = true;
  }
  return changed;
}

} // namespace telemoji
