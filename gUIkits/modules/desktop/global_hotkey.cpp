#include "gUIkits/global_hotkey.h"
#include "gUIkits/gcanvas_window_host.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <Carbon/Carbon.h>
#elif defined(__linux__)
#include <X11/Xlib.h>
#include <X11/keysym.h>
#undef None
#undef Status
#undef Success
#undef Bool
#endif

namespace gUIkits {
namespace {

GlobalHotkeyError make_error(GlobalHotkeyErrorCode code, std::string message) {
  return {code, std::move(message)};
}

struct RegisteredEntry {
  GlobalHotkeySpec spec{};
  GlobalHotkeyRegistry::Callback callback;
#if defined(__APPLE__)
  EventHotKeyRef native_ref = nullptr;
#elif defined(__linux__)
  unsigned int x11_keycode = 0;
  unsigned int x11_mods = 0;
#endif
};

#if defined(_WIN32)

UINT map_win_modifiers(GlobalHotkeyModifier mods) noexcept {
  UINT out = MOD_NOREPEAT;
  if (has_modifier(mods, GlobalHotkeyModifier::Ctrl)) out |= MOD_CONTROL;
  if (has_modifier(mods, GlobalHotkeyModifier::Alt)) out |= MOD_ALT;
  if (has_modifier(mods, GlobalHotkeyModifier::Shift)) out |= MOD_SHIFT;
  if (has_modifier(mods, GlobalHotkeyModifier::Super)) out |= MOD_WIN;
  return out;
}

UINT map_win_vkey(GlobalHotkeyKey key) noexcept {
  const auto v = static_cast<std::uint32_t>(key);
  if (v >= static_cast<std::uint32_t>(GlobalHotkeyKey::A) &&
      v <= static_cast<std::uint32_t>(GlobalHotkeyKey::Z)) {
    return 'A' + (v - static_cast<std::uint32_t>(GlobalHotkeyKey::A));
  }
  if (v >= static_cast<std::uint32_t>(GlobalHotkeyKey::Digit0) &&
      v <= static_cast<std::uint32_t>(GlobalHotkeyKey::Digit9)) {
    return '0' + (v - static_cast<std::uint32_t>(GlobalHotkeyKey::Digit0));
  }
  if (v >= static_cast<std::uint32_t>(GlobalHotkeyKey::F1) &&
      v <= static_cast<std::uint32_t>(GlobalHotkeyKey::F12)) {
    return VK_F1 + (v - static_cast<std::uint32_t>(GlobalHotkeyKey::F1));
  }
  switch (key) {
  case GlobalHotkeyKey::Escape:
    return VK_ESCAPE;
  case GlobalHotkeyKey::Space:
    return VK_SPACE;
  case GlobalHotkeyKey::Enter:
    return VK_RETURN;
  case GlobalHotkeyKey::Tab:
    return VK_TAB;
  default:
    return 0;
  }
}

#elif defined(__APPLE__)

UInt32 map_mac_modifiers(GlobalHotkeyModifier mods) noexcept {
  UInt32 out = 0;
  if (has_modifier(mods, GlobalHotkeyModifier::Ctrl)) out |= controlKey;
  if (has_modifier(mods, GlobalHotkeyModifier::Alt)) out |= optionKey;
  if (has_modifier(mods, GlobalHotkeyModifier::Shift)) out |= shiftKey;
  if (has_modifier(mods, GlobalHotkeyModifier::Super)) out |= cmdKey;
  return out;
}

bool map_mac_vkey(GlobalHotkeyKey key, UInt32 &out) noexcept {
  switch (key) {
  case GlobalHotkeyKey::A: out = kVK_ANSI_A; return true;
  case GlobalHotkeyKey::B: out = kVK_ANSI_B; return true;
  case GlobalHotkeyKey::C: out = kVK_ANSI_C; return true;
  case GlobalHotkeyKey::D: out = kVK_ANSI_D; return true;
  case GlobalHotkeyKey::E: out = kVK_ANSI_E; return true;
  case GlobalHotkeyKey::F: out = kVK_ANSI_F; return true;
  case GlobalHotkeyKey::G: out = kVK_ANSI_G; return true;
  case GlobalHotkeyKey::H: out = kVK_ANSI_H; return true;
  case GlobalHotkeyKey::I: out = kVK_ANSI_I; return true;
  case GlobalHotkeyKey::J: out = kVK_ANSI_J; return true;
  case GlobalHotkeyKey::K: out = kVK_ANSI_K; return true;
  case GlobalHotkeyKey::L: out = kVK_ANSI_L; return true;
  case GlobalHotkeyKey::M: out = kVK_ANSI_M; return true;
  case GlobalHotkeyKey::N: out = kVK_ANSI_N; return true;
  case GlobalHotkeyKey::O: out = kVK_ANSI_O; return true;
  case GlobalHotkeyKey::P: out = kVK_ANSI_P; return true;
  case GlobalHotkeyKey::Q: out = kVK_ANSI_Q; return true;
  case GlobalHotkeyKey::R: out = kVK_ANSI_R; return true;
  case GlobalHotkeyKey::S: out = kVK_ANSI_S; return true;
  case GlobalHotkeyKey::T: out = kVK_ANSI_T; return true;
  case GlobalHotkeyKey::U: out = kVK_ANSI_U; return true;
  case GlobalHotkeyKey::V: out = kVK_ANSI_V; return true;
  case GlobalHotkeyKey::W: out = kVK_ANSI_W; return true;
  case GlobalHotkeyKey::X: out = kVK_ANSI_X; return true;
  case GlobalHotkeyKey::Y: out = kVK_ANSI_Y; return true;
  case GlobalHotkeyKey::Z: out = kVK_ANSI_Z; return true;
  case GlobalHotkeyKey::Digit0: out = kVK_ANSI_0; return true;
  case GlobalHotkeyKey::Digit1: out = kVK_ANSI_1; return true;
  case GlobalHotkeyKey::Digit2: out = kVK_ANSI_2; return true;
  case GlobalHotkeyKey::Digit3: out = kVK_ANSI_3; return true;
  case GlobalHotkeyKey::Digit4: out = kVK_ANSI_4; return true;
  case GlobalHotkeyKey::Digit5: out = kVK_ANSI_5; return true;
  case GlobalHotkeyKey::Digit6: out = kVK_ANSI_6; return true;
  case GlobalHotkeyKey::Digit7: out = kVK_ANSI_7; return true;
  case GlobalHotkeyKey::Digit8: out = kVK_ANSI_8; return true;
  case GlobalHotkeyKey::Digit9: out = kVK_ANSI_9; return true;
  case GlobalHotkeyKey::F1: out = kVK_F1; return true;
  case GlobalHotkeyKey::F2: out = kVK_F2; return true;
  case GlobalHotkeyKey::F3: out = kVK_F3; return true;
  case GlobalHotkeyKey::F4: out = kVK_F4; return true;
  case GlobalHotkeyKey::F5: out = kVK_F5; return true;
  case GlobalHotkeyKey::F6: out = kVK_F6; return true;
  case GlobalHotkeyKey::F7: out = kVK_F7; return true;
  case GlobalHotkeyKey::F8: out = kVK_F8; return true;
  case GlobalHotkeyKey::F9: out = kVK_F9; return true;
  case GlobalHotkeyKey::F10: out = kVK_F10; return true;
  case GlobalHotkeyKey::F11: out = kVK_F11; return true;
  case GlobalHotkeyKey::F12: out = kVK_F12; return true;
  case GlobalHotkeyKey::Escape: out = kVK_Escape; return true;
  case GlobalHotkeyKey::Space: out = kVK_Space; return true;
  case GlobalHotkeyKey::Enter: out = kVK_Return; return true;
  case GlobalHotkeyKey::Tab: out = kVK_Tab; return true;
  default: return false;
  }
}

#elif defined(__linux__)

unsigned int map_x11_modifiers(GlobalHotkeyModifier mods) noexcept {
  unsigned int out = 0;
  if (has_modifier(mods, GlobalHotkeyModifier::Ctrl)) out |= ControlMask;
  if (has_modifier(mods, GlobalHotkeyModifier::Alt)) out |= Mod1Mask;
  if (has_modifier(mods, GlobalHotkeyModifier::Shift)) out |= ShiftMask;
  if (has_modifier(mods, GlobalHotkeyModifier::Super)) out |= Mod4Mask;
  return out;
}

::KeySym map_x11_keysym(GlobalHotkeyKey key) noexcept {
  const auto v = static_cast<std::uint32_t>(key);
  if (v >= static_cast<std::uint32_t>(GlobalHotkeyKey::A) &&
      v <= static_cast<std::uint32_t>(GlobalHotkeyKey::Z)) {
    return XK_a + (v - static_cast<std::uint32_t>(GlobalHotkeyKey::A));
  }
  if (v >= static_cast<std::uint32_t>(GlobalHotkeyKey::Digit0) &&
      v <= static_cast<std::uint32_t>(GlobalHotkeyKey::Digit9)) {
    return XK_0 + (v - static_cast<std::uint32_t>(GlobalHotkeyKey::Digit0));
  }
  if (v >= static_cast<std::uint32_t>(GlobalHotkeyKey::F1) &&
      v <= static_cast<std::uint32_t>(GlobalHotkeyKey::F12)) {
    return XK_F1 + (v - static_cast<std::uint32_t>(GlobalHotkeyKey::F1));
  }
  switch (key) {
  case GlobalHotkeyKey::Escape: return XK_Escape;
  case GlobalHotkeyKey::Space: return XK_space;
  case GlobalHotkeyKey::Enter: return XK_Return;
  case GlobalHotkeyKey::Tab: return XK_Tab;
  default: return NoSymbol;
  }
}

thread_local int g_x11_grab_error_code = 0;

int x11_grab_error_handler(::Display *, ::XErrorEvent *ev) {
  if (ev) {
    g_x11_grab_error_code = ev->error_code;
  }
  return 0;
}

#endif

} // namespace

struct GlobalHotkeyRegistry::Impl final {
  std::thread::id owner_thread = std::this_thread::get_id();
  std::uint32_t next_id = 1;
  std::unordered_map<std::uint32_t, RegisteredEntry> entries;

  std::mutex queue_mutex;
  std::deque<std::uint32_t> pending_ids;
  std::function<void()> wake = [] { GCanvasWindowHost::wake(); };

  void enqueue_triggered(std::uint32_t id) {
    std::function<void()> wake_fn;
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      pending_ids.push_back(id);
      wake_fn = wake;
    }
    if (wake_fn) {
      try {
        wake_fn();
      } catch (...) {
      }
    }
  }

#if defined(_WIN32)
  static constexpr UINT kMsgRegister = WM_APP + 10;
  static constexpr UINT kMsgUnregister = WM_APP + 11;
  static constexpr UINT kMsgShutdown = WM_APP + 12;

  struct RegisterOp {
    std::uint32_t id = 0;
    UINT mods = 0;
    UINT vk = 0;
    std::promise<DWORD> done;
  };
  struct UnregisterOp {
    std::uint32_t id = 0;
    std::promise<bool> done;
  };

  HWND msg_hwnd = nullptr;
  DWORD worker_tid = 0;
  std::thread worker;

  static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
      const auto *cs = reinterpret_cast<const CREATESTRUCTW *>(lp);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                        reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
      return TRUE;
    }
    if (!self) {
      return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_HOTKEY) {
      self->enqueue_triggered(static_cast<std::uint32_t>(wp));
      return 0;
    }
    if (msg == kMsgRegister) {
      auto *op = reinterpret_cast<RegisterOp *>(lp);
      const BOOL ok = RegisterHotKey(hwnd, static_cast<int>(op->id), op->mods, op->vk);
      op->done.set_value(ok ? ERROR_SUCCESS : GetLastError());
      return 0;
    }
    if (msg == kMsgUnregister) {
      auto *op = reinterpret_cast<UnregisterOp *>(lp);
      const BOOL ok = UnregisterHotKey(hwnd, static_cast<int>(op->id));
      op->done.set_value(ok != FALSE);
      return 0;
    }
    if (msg == kMsgShutdown) {
      DestroyWindow(hwnd);
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

  bool ensure_worker() {
    if (msg_hwnd != nullptr) return true;
    std::promise<HWND> ready;
    auto fut = ready.get_future();
    worker = std::thread([this, ready = std::move(ready)]() mutable {
      worker_tid = GetCurrentThreadId();
      WNDCLASSEXW wc{};
      wc.cbSize = sizeof(wc);
      wc.lpfnWndProc = &Impl::wnd_proc;
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.lpszClassName = L"gUIkits.GlobalHotkey.MessageOnly";
      RegisterClassExW(&wc); // Idempotent if already registered in process.
      HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr, wc.hInstance, this);
      ready.set_value(hwnd);
      if (!hwnd) return;
      MSG msg{};
      while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    });
    msg_hwnd = fut.get();
    if (!msg_hwnd) {
      if (worker.joinable()) worker.join();
      return false;
    }
    return true;
  }

  void shutdown_platform() noexcept {
    for (const auto &kv : entries) {
      if (msg_hwnd) {
        UnregisterOp op{kv.first, {}};
        auto fut = op.done.get_future();
        if (PostMessageW(msg_hwnd, kMsgUnregister, 0, reinterpret_cast<LPARAM>(&op))) {
          static_cast<void>(fut.get());
        }
      }
    }
    entries.clear();
    if (msg_hwnd) {
      PostMessageW(msg_hwnd, kMsgShutdown, 0, 0);
      msg_hwnd = nullptr;
    }
    if (worker.joinable()) {
      worker.join();
    }
  }

#elif defined(__APPLE__)
  static constexpr OSType kSignature = 'gUHK';
  EventHandlerRef handler_ref = nullptr;

  static OSStatus carbon_handler(EventHandlerCallRef, EventRef event,
                                 void *user_data) {
    auto *self = static_cast<Impl *>(user_data);
    EventHotKeyID hk_id{};
    if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID,
                          nullptr, sizeof(hk_id), nullptr, &hk_id) == noErr &&
        hk_id.signature == kSignature && self) {
      self->enqueue_triggered(static_cast<std::uint32_t>(hk_id.id));
    }
    return noErr;
  }

  bool ensure_handler() {
    if (handler_ref) return true;
    EventTypeSpec spec{kEventClassKeyboard, kEventHotKeyPressed};
    return InstallApplicationEventHandler(
               NewEventHandlerUPP(&Impl::carbon_handler), 1, &spec, this,
               &handler_ref) == noErr;
  }

  void shutdown_platform() noexcept {
    for (auto &kv : entries) {
      if (kv.second.native_ref) {
        UnregisterEventHotKey(kv.second.native_ref);
      }
    }
    entries.clear();
    if (handler_ref) {
      RemoveEventHandler(handler_ref);
      handler_ref = nullptr;
    }
  }

#elif defined(__linux__)
  ::Display *display = nullptr;

  bool ensure_display() {
    if (display) return true;
    const char *env_display = std::getenv("DISPLAY");
    if (!env_display || env_display[0] == '\0') return false;
    display = XOpenDisplay(nullptr);
    return display != nullptr;
  }

  void ungrab_entry(const RegisteredEntry &entry) noexcept {
    if (!display || entry.x11_keycode == 0) return;
    const ::Window root = DefaultRootWindow(display);
    static constexpr unsigned int kLockMasks[] = {
        0, LockMask, Mod2Mask, LockMask | Mod2Mask};
    for (unsigned int mask : kLockMasks) {
      XUngrabKey(display, static_cast<int>(entry.x11_keycode),
                 entry.x11_mods | mask, root);
    }
    XFlush(display);
  }

  void shutdown_platform() noexcept {
    for (const auto &kv : entries) {
      ungrab_entry(kv.second);
    }
    entries.clear();
    if (display) {
      XCloseDisplay(display);
      display = nullptr;
    }
  }
#else
  void shutdown_platform() noexcept { entries.clear(); }
#endif
};

GlobalHotkeyRegistry::GlobalHotkeyRegistry() : impl_(std::make_unique<Impl>()) {}

GlobalHotkeyRegistry::~GlobalHotkeyRegistry() { unregister_all(); }

bool GlobalHotkeyRegistry::is_supported() noexcept {
#if defined(_WIN32) || defined(__APPLE__)
  return true;
#elif defined(__linux__)
  const char *env_display = std::getenv("DISPLAY");
  return env_display != nullptr && env_display[0] != '\0';
#else
  return false;
#endif
}

bool GlobalHotkeyRegistry::is_owner_thread() const noexcept {
  return impl_ && std::this_thread::get_id() == impl_->owner_thread;
}

GlobalHotkeyError GlobalHotkeyRegistry::set_wake_callback(
    std::function<void()> wake) {
  if (!is_owner_thread()) {
    return make_error(GlobalHotkeyErrorCode::WrongThread,
                      "set_wake_callback must run on the owner thread");
  }
  std::lock_guard<std::mutex> lock(impl_->queue_mutex);
  impl_->wake = std::move(wake);
  return {};
}

GlobalHotkeyRegisterResult GlobalHotkeyRegistry::register_hotkey(
    GlobalHotkeySpec spec, Callback callback) {
  if (!is_owner_thread()) {
    return {0, make_error(GlobalHotkeyErrorCode::WrongThread,
                          "register_hotkey must run on the owner thread")};
  }
  if (!spec.valid()) {
    return {0, make_error(GlobalHotkeyErrorCode::InvalidSpec,
                          "hotkey requires a valid key and modifier (or function key)")};
  }
  if (!callback) {
    return {0, make_error(GlobalHotkeyErrorCode::InvalidSpec,
                          "hotkey callback must not be empty")};
  }
  for (const auto &kv : impl_->entries) {
    if (kv.second.spec == spec) {
      return {0, make_error(GlobalHotkeyErrorCode::Conflict,
                            "hotkey is already registered in this registry")};
    }
  }

  const std::uint32_t id = impl_->next_id++;
  if (id == 0) {
    return {0, make_error(GlobalHotkeyErrorCode::RegistrationFailed,
                          "hotkey id space exhausted")};
  }

#if defined(_WIN32)
  const UINT vk = map_win_vkey(spec.key);
  if (vk == 0) {
    return {0, make_error(GlobalHotkeyErrorCode::InvalidSpec,
                          "unsupported Windows virtual key")};
  }
  if (!impl_->ensure_worker()) {
    return {0, make_error(GlobalHotkeyErrorCode::PlatformFailure,
                          "failed to create Windows hotkey message thread")};
  }
  Impl::RegisterOp op{id, map_win_modifiers(spec.modifiers), vk, {}};
  auto fut = op.done.get_future();
  if (!PostMessageW(impl_->msg_hwnd, Impl::kMsgRegister, 0,
                    reinterpret_cast<LPARAM>(&op))) {
    return {0, make_error(GlobalHotkeyErrorCode::PlatformFailure,
                          "failed to post hotkey registration message")};
  }
  const DWORD err = fut.get();
  if (err != ERROR_SUCCESS) {
    if (err == ERROR_HOTKEY_ALREADY_REGISTERED) {
      return {0, make_error(GlobalHotkeyErrorCode::Conflict,
                            "hotkey is already registered by another handler")};
    }
    return {0, make_error(GlobalHotkeyErrorCode::RegistrationFailed,
                          "RegisterHotKey failed with Win32 error " +
                              std::to_string(err))};
  }
  impl_->entries.emplace(id, RegisteredEntry{spec, std::move(callback)});
  return {id, {}};

#elif defined(__APPLE__)
  UInt32 mac_vk = 0;
  if (!map_mac_vkey(spec.key, mac_vk)) {
    return {0, make_error(GlobalHotkeyErrorCode::InvalidSpec,
                          "unsupported macOS virtual key")};
  }
  if (!impl_->ensure_handler()) {
    return {0, make_error(GlobalHotkeyErrorCode::PlatformFailure,
                          "failed to install macOS Carbon hotkey handler")};
  }
  EventHotKeyID hk_id{Impl::kSignature, id};
  EventHotKeyRef ref = nullptr;
  const OSStatus st = RegisterEventHotKey(
      mac_vk, map_mac_modifiers(spec.modifiers), hk_id,
      GetApplicationEventTarget(), 0, &ref);
  if (st != noErr || !ref) {
    return {0, make_error(GlobalHotkeyErrorCode::RegistrationFailed,
                          "RegisterEventHotKey failed")};
  }
  RegisteredEntry entry{spec, std::move(callback), ref};
  impl_->entries.emplace(id, std::move(entry));
  return {id, {}};

#elif defined(__linux__)
  if (!impl_->ensure_display()) {
    return {0, make_error(GlobalHotkeyErrorCode::Unsupported,
                          "X11 DISPLAY is unavailable for global hotkeys")};
  }
  const ::KeySym sym = map_x11_keysym(spec.key);
  const ::KeyCode kc = sym != NoSymbol ? XKeysymToKeycode(impl_->display, sym) : 0;
  if (kc == 0) {
    return {0, make_error(GlobalHotkeyErrorCode::InvalidSpec,
                          "X11 keysym could not be mapped to a keycode")};
  }
  const unsigned int mods = map_x11_modifiers(spec.modifiers);
  const ::Window root = DefaultRootWindow(impl_->display);
  static constexpr unsigned int kLockMasks[] = {
      0, LockMask, Mod2Mask, LockMask | Mod2Mask};
  g_x11_grab_error_code = 0;
  auto prev_handler = XSetErrorHandler(&x11_grab_error_handler);
  std::size_t grabbed = 0;
  for (unsigned int mask : kLockMasks) {
    XGrabKey(impl_->display, static_cast<int>(kc), mods | mask, root, False,
             GrabModeAsync, GrabModeAsync);
    ++grabbed;
  }
  XSync(impl_->display, False);
  XSetErrorHandler(prev_handler);
  if (g_x11_grab_error_code != 0) {
    for (std::size_t i = 0; i < grabbed; ++i) {
      XUngrabKey(impl_->display, static_cast<int>(kc), mods | kLockMasks[i], root);
    }
    XFlush(impl_->display);
    return {0, make_error(g_x11_grab_error_code == BadAccess
                              ? GlobalHotkeyErrorCode::Conflict
                              : GlobalHotkeyErrorCode::RegistrationFailed,
                          "XGrabKey failed")};
  }
  RegisteredEntry entry{spec, std::move(callback), static_cast<unsigned int>(kc),
                        mods};
  impl_->entries.emplace(id, std::move(entry));
  return {id, {}};

#else
  (void)id;
  return {0, make_error(GlobalHotkeyErrorCode::Unsupported,
                        "global hotkeys are not supported on this platform")};
#endif
}

GlobalHotkeyError GlobalHotkeyRegistry::unregister_hotkey(std::uint32_t id) {
  if (!is_owner_thread()) {
    return make_error(GlobalHotkeyErrorCode::WrongThread,
                      "unregister_hotkey must run on the owner thread");
  }
  auto it = impl_->entries.find(id);
  if (it == impl_->entries.end()) {
    return make_error(GlobalHotkeyErrorCode::NotRegistered,
                      "hotkey id is not registered");
  }
#if defined(_WIN32)
  if (impl_->msg_hwnd) {
    Impl::UnregisterOp op{id, {}};
    auto fut = op.done.get_future();
    if (PostMessageW(impl_->msg_hwnd, Impl::kMsgUnregister, 0,
                     reinterpret_cast<LPARAM>(&op))) {
      static_cast<void>(fut.get());
    }
  }
#elif defined(__APPLE__)
  if (it->second.native_ref) {
    UnregisterEventHotKey(it->second.native_ref);
  }
#elif defined(__linux__)
  impl_->ungrab_entry(it->second);
#endif
  impl_->entries.erase(it);
  return {};
}

void GlobalHotkeyRegistry::unregister_all() noexcept {
  if (!impl_) return;
  impl_->shutdown_platform();
  std::lock_guard<std::mutex> lock(impl_->queue_mutex);
  impl_->pending_ids.clear();
}

bool GlobalHotkeyRegistry::is_registered(std::uint32_t id) const noexcept {
  return is_owner_thread() && impl_->entries.find(id) != impl_->entries.end();
}

std::size_t GlobalHotkeyRegistry::active_count() const noexcept {
  return is_owner_thread() ? impl_->entries.size() : 0;
}

std::size_t GlobalHotkeyRegistry::poll() {
  if (!is_owner_thread()) {
    return 0;
  }

#if defined(__linux__)
  if (impl_->display) {
    const unsigned int mask_clean = ControlMask | Mod1Mask | ShiftMask | Mod4Mask;
    while (XPending(impl_->display) > 0) {
      ::XEvent ev{};
      XNextEvent(impl_->display, &ev);
      if (ev.type != KeyPress) continue;
      const unsigned int kc = ev.xkey.keycode;
      const unsigned int mods = ev.xkey.state & mask_clean;
      for (const auto &kv : impl_->entries) {
        if (kv.second.x11_keycode == kc && kv.second.x11_mods == mods) {
          impl_->enqueue_triggered(kv.first);
          break;
        }
      }
    }
  }
#endif

  std::deque<std::uint32_t> batch;
  {
    std::lock_guard<std::mutex> lock(impl_->queue_mutex);
    batch.swap(impl_->pending_ids);
  }

  std::size_t dispatched = 0;
  for (std::uint32_t id : batch) {
    auto it = impl_->entries.find(id);
    if (it == impl_->entries.end()) continue;
    const GlobalHotkeyEvent ev{id, it->second.spec};
    auto cb = it->second.callback;
    cb(ev);
    ++dispatched;
  }
  return dispatched;
}

} // namespace gUIkits
