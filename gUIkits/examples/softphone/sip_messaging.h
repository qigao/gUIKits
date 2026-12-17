#pragma once

#include "profile.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace relay {

inline constexpr std::size_t max_message_bytes = 1024;

// Validate addresses before using them in SIP headers or as conversation keys.
std::string message_uri(std::string_view address);

struct SipEvent {
  enum class Kind { Registration, Sent, Received };
  Kind kind;
  std::size_t line;
  std::uint64_t generation;
  std::uint64_t message = 0;
  int status = 0;
  std::string peer;
  std::string text;
};

class SipMessaging {
public:
  SipMessaging();
  ~SipMessaging();

  bool connect(std::size_t line, std::uint64_t generation, SipAccount account, std::string password);
  bool disconnect(std::size_t line, std::uint64_t generation);
  bool send(std::size_t line, std::uint64_t generation, std::uint64_t id,
            std::string peer, std::string text);
  std::vector<SipEvent> take_events();

private:
  struct Worker;
  std::unique_ptr<Worker> worker_;
};

} // namespace relay
