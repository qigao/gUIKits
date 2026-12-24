#include <gUIkits/global_hotkey.h>

#include <tinytest.hpp>

#include <atomic>
#include <thread>

using namespace gUIkits;

spec("GlobalHotkeyRegistry") {
  it("validates hotkey specs and rejects invalid inputs before OS registration") {
    GlobalHotkeySpec empty{};
    check_false(empty.valid());

    GlobalHotkeySpec bare_letter{GlobalHotkeyModifier::None, GlobalHotkeyKey::G};
    check_false(bare_letter.valid());

    GlobalHotkeySpec bare_space{GlobalHotkeyModifier::None, GlobalHotkeyKey::Space};
    check_false(bare_space.valid());

    GlobalHotkeySpec bare_fn{GlobalHotkeyModifier::None, GlobalHotkeyKey::F9};
    check(bare_fn.valid());

    GlobalHotkeySpec chord{GlobalHotkeyModifier::Ctrl | GlobalHotkeyModifier::Alt,
                           GlobalHotkeyKey::G};
    check(chord.valid());

    GlobalHotkeyRegistry registry;
    check(registry.is_owner_thread());
    check(registry.active_count() == 0);

    const auto bad_spec = registry.register_hotkey(bare_letter, [](const GlobalHotkeyEvent &) {});
    check_false(static_cast<bool>(bad_spec));
    check(bad_spec.error.code == GlobalHotkeyErrorCode::InvalidSpec);

    const auto bad_cb = registry.register_hotkey(chord, nullptr);
    check_false(static_cast<bool>(bad_cb));
    check(bad_cb.error.code == GlobalHotkeyErrorCode::InvalidSpec);

    const auto missing = registry.unregister_hotkey(999);
    check(static_cast<bool>(missing));
    check(missing.code == GlobalHotkeyErrorCode::NotRegistered);
  }

  it("rejects calls from non-owner threads cleanly") {
    GlobalHotkeyRegistry registry;
    const GlobalHotkeySpec spec{GlobalHotkeyModifier::Ctrl | GlobalHotkeyModifier::Alt |
                                    GlobalHotkeyModifier::Shift,
                                GlobalHotkeyKey::F10};

    GlobalHotkeyRegisterResult reg_res;
    GlobalHotkeyError wake_err;
    GlobalHotkeyError unreg_err;
    std::thread([&] {
      reg_res = registry.register_hotkey(spec, [](const GlobalHotkeyEvent &) {});
      wake_err = registry.set_wake_callback([] {});
      unreg_err = registry.unregister_hotkey(1);
    }).join();

    check_false(static_cast<bool>(reg_res));
    check(reg_res.error.code == GlobalHotkeyErrorCode::WrongThread);
    check(wake_err.code == GlobalHotkeyErrorCode::WrongThread);
    check(unreg_err.code == GlobalHotkeyErrorCode::WrongThread);
  }

  it("registers, detects conflicts, unregisters and cleans up via RAII on supported hosts") {
    if (!GlobalHotkeyRegistry::is_supported()) {
      return;
    }

    const GlobalHotkeySpec spec{GlobalHotkeyModifier::Ctrl | GlobalHotkeyModifier::Alt |
                                    GlobalHotkeyModifier::Shift,
                                GlobalHotkeyKey::F11};

    {
      GlobalHotkeyRegistry registry;
      check_false(static_cast<bool>(registry.set_wake_callback([] {})));

      const auto first = registry.register_hotkey(spec, [](const GlobalHotkeyEvent &) {});
      check(static_cast<bool>(first));
      if (!first) {
        return;
      }
      check(registry.is_registered(first.id));
      check(registry.active_count() == 1);

      // Duplicate spec in the same registry must fail with Conflict.
      const auto dup_same = registry.register_hotkey(spec, [](const GlobalHotkeyEvent &) {});
      check_false(static_cast<bool>(dup_same));
      check(dup_same.error.code == GlobalHotkeyErrorCode::Conflict);

#if defined(_WIN32)
      // A second registry attempting the same OS shortcut must also detect Conflict.
      GlobalHotkeyRegistry other;
      const auto dup_os = other.register_hotkey(spec, [](const GlobalHotkeyEvent &) {});
      check_false(static_cast<bool>(dup_os));
      check(dup_os.error.code == GlobalHotkeyErrorCode::Conflict);
#endif

      check(registry.poll() == 0);
      check_false(static_cast<bool>(registry.unregister_hotkey(first.id)));
      check_false(registry.is_registered(first.id));
      check(registry.active_count() == 0);

      // Re-registering after clean unregistration succeeds.
      const auto second = registry.register_hotkey(spec, [](const GlobalHotkeyEvent &) {});
      check(static_cast<bool>(second));
      check(second.id != first.id);
      check(registry.active_count() == 1);
      // Let ~GlobalHotkeyRegistry() unregister `second` via RAII.
    }

    // After RAII destruction, a fresh registry can claim the exact same shortcut.
    GlobalHotkeyRegistry fresh;
    const auto reclaimed = fresh.register_hotkey(spec, [](const GlobalHotkeyEvent &) {});
    check(static_cast<bool>(reclaimed));
    check(fresh.active_count() == 1);
  }
}
