#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct playback_device;

namespace gUIkits::media {

enum class Endpoint { Microphone, Speaker, Camera, Screen };

struct Device {
  Endpoint endpoint;
  int index;
  std::string name;
  std::string id;
  bool is_default;
  // Playback IDs are opaque. Retain the complete enumeration result.
  std::shared_ptr<const playback_device> output;
};

// Copies share one admission table. A lease may outlive its manager.
class DeviceManager {
  using Slots = std::shared_ptr<std::atomic<unsigned>>;

public:
  class Lease {
  public:
    Lease() = default;
    Lease(const Lease &) = delete;
    Lease &operator=(const Lease &) = delete;
    Lease(Lease &&other) noexcept : slots_(std::move(other.slots_)), bit_(other.bit_) {}
    Lease &operator=(Lease &&other) noexcept {
      if (this != &other) {
        reset();
        slots_ = std::move(other.slots_);
        bit_ = other.bit_;
      }
      return *this;
    }
    ~Lease() { reset(); }
    explicit operator bool() const { return bool(slots_); }
    void reset() {
      if (slots_) slots_->fetch_and(~bit_, std::memory_order_release);
      slots_.reset();
    }

  private:
    friend class DeviceManager;
    Lease(Slots slots, unsigned bit) : slots_(std::move(slots)), bit_(bit) {}
    Slots slots_;
    unsigned bit_ = 0;
  };

  static const DeviceManager &shared() {
    static const DeviceManager instance;
    return instance;
  }

  // Acquire before opening a device, release only after callback quiescence.
  Lease try_acquire(Endpoint endpoint) const {
    const auto n = static_cast<unsigned>(endpoint);
    if (!slots_ || n > static_cast<unsigned>(Endpoint::Screen)) return {};
    const unsigned bit = 1u << n;
    if (slots_->fetch_or(bit, std::memory_order_acquire) & bit) return {};
    return Lease(slots_, bit);
  }

  // Bind the host's admission table into a native engine, including across
  // DSOs using the same C++ runtime. Keep the token until callbacks drain.
  std::function<std::shared_ptr<void>()> reservation(Endpoint endpoint) const {
    return [manager = *this, endpoint]() -> std::shared_ptr<void> {
      auto lease = manager.try_acquire(endpoint);
      if (!lease) return {};
      return std::make_shared<Lease>(std::move(lease));
    };
  }

  // Control thread only. Success with an empty list means no devices.
  static bool enumerate(Endpoint endpoint, std::vector<Device> &out);

private:
  Slots slots_ = std::make_shared<std::atomic<unsigned>>(0u);
};

} // namespace gUIkits::media
