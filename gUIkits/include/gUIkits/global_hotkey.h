#pragma once

#include <gUIkits/export.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace gUIkits {

enum class GlobalHotkeyModifier : std::uint32_t {
  None = 0,
  Ctrl = 1u << 0,
  Alt = 1u << 1,
  Shift = 1u << 2,
  Super = 1u << 3,
};

constexpr GlobalHotkeyModifier operator|(GlobalHotkeyModifier a,
                                         GlobalHotkeyModifier b) noexcept {
  return static_cast<GlobalHotkeyModifier>(static_cast<std::uint32_t>(a) |
                                           static_cast<std::uint32_t>(b));
}

constexpr GlobalHotkeyModifier operator&(GlobalHotkeyModifier a,
                                         GlobalHotkeyModifier b) noexcept {
  return static_cast<GlobalHotkeyModifier>(static_cast<std::uint32_t>(a) &
                                           static_cast<std::uint32_t>(b));
}

constexpr bool has_modifier(GlobalHotkeyModifier mask,
                            GlobalHotkeyModifier flag) noexcept {
  return (static_cast<std::uint32_t>(mask) &
          static_cast<std::uint32_t>(flag)) != 0;
}

enum class GlobalHotkeyKey : std::uint32_t {
  None = 0,
  A,
  B,
  C,
  D,
  E,
  F,
  G,
  H,
  I,
  J,
  K,
  L,
  M,
  N,
  O,
  P,
  Q,
  R,
  S,
  T,
  U,
  V,
  W,
  X,
  Y,
  Z,
  Digit0,
  Digit1,
  Digit2,
  Digit3,
  Digit4,
  Digit5,
  Digit6,
  Digit7,
  Digit8,
  Digit9,
  F1,
  F2,
  F3,
  F4,
  F5,
  F6,
  F7,
  F8,
  F9,
  F10,
  F11,
  F12,
  Escape,
  Space,
  Enter,
  Tab,
};

struct GlobalHotkeySpec {
  GlobalHotkeyModifier modifiers = GlobalHotkeyModifier::None;
  GlobalHotkeyKey key = GlobalHotkeyKey::None;

  bool valid() const noexcept {
    if (key == GlobalHotkeyKey::None) {
      return false;
    }
    const bool is_function_key =
        static_cast<std::uint32_t>(key) >=
            static_cast<std::uint32_t>(GlobalHotkeyKey::F1) &&
        static_cast<std::uint32_t>(key) <=
            static_cast<std::uint32_t>(GlobalHotkeyKey::F12);
    return modifiers != GlobalHotkeyModifier::None || is_function_key;
  }

  bool operator==(const GlobalHotkeySpec &other) const noexcept {
    return modifiers == other.modifiers && key == other.key;
  }
  bool operator!=(const GlobalHotkeySpec &other) const noexcept {
    return !(*this == other);
  }
};

enum class GlobalHotkeyErrorCode {
  None,
  InvalidSpec,
  Unsupported,
  Conflict,
  RegistrationFailed,
  WrongThread,
  NotRegistered,
  PlatformFailure,
};

struct GlobalHotkeyError {
  GlobalHotkeyErrorCode code = GlobalHotkeyErrorCode::None;
  std::string message;

  explicit operator bool() const noexcept {
    return code != GlobalHotkeyErrorCode::None;
  }
};

struct GlobalHotkeyEvent {
  std::uint32_t id = 0;
  GlobalHotkeySpec spec{};
};

struct GlobalHotkeyRegisterResult {
  std::uint32_t id = 0;
  GlobalHotkeyError error;

  explicit operator bool() const noexcept {
    return id != 0 && !static_cast<bool>(error);
  }
};

/// Owner-thread RAII registry for desktop system-wide global hotkeys.
///
/// Backends:
///   - Windows: RegisterHotKey (MOD_NOREPEAT) on an internal HWND_MESSAGE thread
///   - macOS: Carbon RegisterEventHotKey + ApplicationEventHandler
///   - Linux: X11 XGrabKey on the root window (returns Unsupported on pure Wayland)
///
/// Triggered events invoke the optional wake callback (defaults to
/// GCanvasWindowHost::wake) and are dispatched deterministically on the owner
/// thread when poll() is called (for example from GCanvasWindowHostFrameHooks).
class GUIKITS_HOST_API GlobalHotkeyRegistry final {
public:
  using Callback = std::function<void(const GlobalHotkeyEvent &)>;

  GlobalHotkeyRegistry();
  ~GlobalHotkeyRegistry();

  GlobalHotkeyRegistry(const GlobalHotkeyRegistry &) = delete;
  GlobalHotkeyRegistry &operator=(const GlobalHotkeyRegistry &) = delete;
  GlobalHotkeyRegistry(GlobalHotkeyRegistry &&) = delete;
  GlobalHotkeyRegistry &operator=(GlobalHotkeyRegistry &&) = delete;

  static bool is_supported() noexcept;

  bool is_owner_thread() const noexcept;

  /// Override the wakeup hook called when a hotkey fires asynchronously.
  /// Defaults to GCanvasWindowHost::wake(). Must be called on the owner thread.
  GlobalHotkeyError set_wake_callback(std::function<void()> wake);

  /// Register one global shortcut and return its non-zero token id.
  GlobalHotkeyRegisterResult register_hotkey(GlobalHotkeySpec spec,
                                             Callback callback);

  /// Unregister a previously registered shortcut.
  GlobalHotkeyError unregister_hotkey(std::uint32_t id);

  /// Unregister all active shortcuts. Safe to call on shutdown.
  void unregister_all() noexcept;

  bool is_registered(std::uint32_t id) const noexcept;
  std::size_t active_count() const noexcept;

  /// Non-blocking owner-thread poll dispatching any triggered callbacks.
  /// Returns the number of hotkey callbacks invoked.
  std::size_t poll();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace gUIkits
