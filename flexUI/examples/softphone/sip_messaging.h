#pragma once

#include "profile.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#if defined(RELAY_SIP_EXPORTS)
#define RELAY_SIP_API __declspec(dllexport)
#else
#define RELAY_SIP_API __declspec(dllimport)
#endif
#else
#define RELAY_SIP_API __attribute__((visibility("default")))
#endif

namespace relay {

inline constexpr std::size_t max_message_bytes = 1024;

// Validate addresses before using them in SIP headers or as conversation keys.
RELAY_SIP_API std::string message_uri(std::string_view address);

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

class RELAY_SIP_API SipMessaging {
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

#undef RELAY_SIP_API
