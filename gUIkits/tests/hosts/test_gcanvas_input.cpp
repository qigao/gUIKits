#include <gUIkits/gcanvas_input.h>

#include <tinytest.hpp>

#include <cmath>
#include <limits>
#include <string>

spec("gCanvas input normalizer validates pointer state") {
  it("normalizes logical pointer coordinates and reuses them for wheel events") {
    gUIkits::GCanvasInputNormalizer normalizer;

    const auto missing_pointer = normalizer.scroll({1.0, -2.0});
    check_false(static_cast<bool>(missing_pointer));
    check(missing_pointer.error.code == gUIkits::GCanvasInputErrorCode::MissingPointerPosition);

    const auto move = normalizer.mouse_move({12.5, 24.25});
    check(static_cast<bool>(move));
    check(move.event->type == gUIkits::EventType::MouseMove);
    check_equal(move.event->x, 12.5F);
    check_equal(move.event->y, 24.25F);

    const auto wheel = normalizer.scroll({1.5, -2.5});
    check(static_cast<bool>(wheel));
    check(wheel.event->type == gUIkits::EventType::MouseWheel);
    check_equal(wheel.event->x, 12.5F);
    check_equal(wheel.event->y, 24.25F);
    check_equal(wheel.event->delta_x, 1.5F);
    check_equal(wheel.event->delta_y, -2.5F);

    const auto invalid = normalizer.mouse_move({std::numeric_limits<double>::infinity(), 4.0});
    check_false(static_cast<bool>(invalid));
    check(invalid.error.code == gUIkits::GCanvasInputErrorCode::NonFiniteScalar);

    const auto preserved_pointer = normalizer.scroll({0.0, 1.0});
    check(static_cast<bool>(preserved_pointer));
    check_equal(preserved_pointer.event->x, 12.5F);
    check_equal(preserved_pointer.event->y, 24.25F);
  }
}

spec("gCanvas input normalizer maps buttons keys and modifiers") {
  it("maps supported mouse buttons and rejects unsupported native values") {
    gUIkits::GCanvasInputNormalizer normalizer;
    const auto mods =
        static_cast<gcanvas::mouse_mod>(gcanvas::MOUSE_MOD_SHIFT | gcanvas::MOUSE_MOD_CONTROL);
    const auto press = normalizer.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_PRESS, mods, 8.0, 9.0});

    check(static_cast<bool>(press));
    check(press.event->type == gUIkits::EventType::MouseDown);
    check(press.event->button == gUIkits::MouseButton::Left);
    check_equal(press.event->mods, static_cast<int>(gUIkits::KeyMod::Shift) |
                                       static_cast<int>(gUIkits::KeyMod::Control));

    const auto unsupported_button =
        normalizer.mouse_button({gcanvas::MOUSE_BUTTON_4, gcanvas::ACTION_PRESS, mods, 8.0, 9.0});
    check_false(static_cast<bool>(unsupported_button));
    check(unsupported_button.error.code == gUIkits::GCanvasInputErrorCode::UnsupportedMouseButton);

    const auto unsupported_action = normalizer.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_REPEAT, mods, 8.0, 9.0});
    check_false(static_cast<bool>(unsupported_action));
    check(unsupported_action.error.code == gUIkits::GCanvasInputErrorCode::UnsupportedAction);

    const auto invalid_mods = normalizer.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_PRESS,
         static_cast<gcanvas::mouse_mod>(gcanvas::MOUSE_MOD_SHIFT | 0x4000), 8.0, 9.0});
    check_false(static_cast<bool>(invalid_mods));
    check(invalid_mods.error.code == gUIkits::GCanvasInputErrorCode::InvalidModifiers);
  }

  it("retains distinct function, punctuation, keypad and modifier key identities") {
    gUIkits::GCanvasInputNormalizer normalizer;
    const struct {
      gcanvas::keyboard_key native;
      gUIkits::KeyCode expected;
    } cases[] = {
        {gcanvas::KEY_F1, gUIkits::KeyCode::F1},
        {gcanvas::KEY_F25, gUIkits::KeyCode::F25},
        {gcanvas::KEY_APOSTROPHE, gUIkits::KeyCode::Apostrophe},
        {gcanvas::KEY_WORLD_2, gUIkits::KeyCode::World2},
        {gcanvas::KEY_0, gUIkits::KeyCode::Num0},
        {gcanvas::KEY_KP_0, gUIkits::KeyCode::Keypad0},
        {gcanvas::KEY_ENTER, gUIkits::KeyCode::Enter},
        {gcanvas::KEY_KP_ENTER, gUIkits::KeyCode::KeypadEnter},
        {gcanvas::KEY_KP_DIVIDE, gUIkits::KeyCode::KeypadDivide},
        {gcanvas::KEY_LEFT_SHIFT, gUIkits::KeyCode::LeftShift},
        {gcanvas::KEY_RIGHT_SHIFT, gUIkits::KeyCode::RightShift},
        {gcanvas::KEY_RIGHT_CONTROL, gUIkits::KeyCode::RightControl},
        {gcanvas::KEY_RIGHT_ALT, gUIkits::KeyCode::RightAlt},
        {gcanvas::KEY_RIGHT_SUPER, gUIkits::KeyCode::RightSuper},
        {gcanvas::KEY_CAPS_LOCK, gUIkits::KeyCode::CapsLock},
        {gcanvas::KEY_NUM_LOCK, gUIkits::KeyCode::NumLock},
        {gcanvas::KEY_MENU, gUIkits::KeyCode::Menu},
    };
    for (const auto &entry : cases) {
      const auto event = normalizer.key(
          {entry.native, 30, gcanvas::ACTION_PRESS,
           static_cast<gcanvas::keyboard_mod>(0), {}});
      check(static_cast<bool>(event));
      check(event.event->key == entry.expected);
    }
  }

  it("preserves press repeat release and native scan code and lock modifiers") {
    gUIkits::GCanvasInputNormalizer normalizer;
    const auto mods = static_cast<gcanvas::keyboard_mod>(
        gcanvas::KEY_MOD_ALT | gcanvas::KEY_MOD_SUPER | gcanvas::KEY_MOD_CAPS_LOCK |
        gcanvas::KEY_MOD_NUM_LOCK);
    gcanvas::key_event native{gcanvas::KEY_A, 30, gcanvas::ACTION_PRESS, mods, "ф", "Ф", 41};
    const auto pressed = normalizer.key(native);
    native.action = gcanvas::ACTION_REPEAT;
    native.key_input_id = 42;
    const auto repeated = normalizer.key(native);
    native.action = gcanvas::ACTION_RELEASE;
    const auto invalid_release = normalizer.key(native);
    check_false(static_cast<bool>(invalid_release));
    check(invalid_release.error.code == gUIkits::GCanvasInputErrorCode::InvalidTextPhase);
    native.key_input_id = 0;
    const auto released = normalizer.key(native);
    native.key_name.clear();
    native.shifted_key_name.clear();

    check(static_cast<bool>(pressed));
    check(static_cast<bool>(released));
    check(pressed.event->type == gUIkits::EventType::KeyDown);
    check(released.event->type == gUIkits::EventType::KeyUp);
    check_false(pressed.event->repeat);
    check_false(released.event->repeat);
    check_equal(pressed.event->native_scancode, 30);
    check_equal(released.event->native_scancode, 30);
    check_equal(pressed.event->key_name, std::string("ф"));
    check_equal(released.event->key_name, std::string("ф"));
    check_equal(pressed.event->shifted_key_name, std::string("Ф"));
    check_equal(released.event->shifted_key_name, std::string("Ф"));
    check_equal(pressed.event->base_layout_key, std::uint32_t{97});
    check_equal(released.event->base_layout_key, std::uint32_t{97});
    check_equal(pressed.event->key_input_id, std::uint64_t{41});
    check_equal(released.event->key_input_id, std::uint64_t{0});
    check_equal(repeated.event->key_input_id, std::uint64_t{42});
    check(pressed.event->text.empty());
    check(released.event->text.empty());

    check(static_cast<bool>(repeated));
    check(repeated.event->type == gUIkits::EventType::KeyDown);
    check(repeated.event->key == gUIkits::KeyCode::A);
    check_true(repeated.event->repeat);
    check_equal(repeated.event->native_scancode, 30);
    check_equal(repeated.event->key_name, std::string("ф"));
    check_equal(repeated.event->shifted_key_name, std::string("Ф"));
    check_equal(repeated.event->base_layout_key, std::uint32_t{97});
    check(repeated.event->text.empty());
    check_equal(repeated.event->mods,
                static_cast<int>(gUIkits::KeyMod::Alt) | static_cast<int>(gUIkits::KeyMod::Super) |
                static_cast<int>(gUIkits::KeyMod::CapsLock) | static_cast<int>(gUIkits::KeyMod::NumLock));

    const auto unknown = normalizer.key(
        {gcanvas::KEY_UNKNOWN, 123, gcanvas::ACTION_PRESS, mods, {}});
    check(static_cast<bool>(unknown));
    check(unknown.event->key == gUIkits::KeyCode::Unknown);
    check_equal(unknown.event->native_scancode, 123);
    check_false(unknown.event->repeat);
    check(unknown.event->key_name.empty());
    check(unknown.event->shifted_key_name.empty());
    check_equal(unknown.event->base_layout_key, std::uint32_t{0});
    const struct {
      gcanvas::keyboard_key key;
      std::uint32_t expected;
    } reference_keys[] = {
      {gcanvas::KEY_A, U'a'}, {gcanvas::KEY_Z, U'z'},
      {gcanvas::KEY_0, U'0'}, {gcanvas::KEY_9, U'9'},
      {gcanvas::KEY_SPACE, U' '}, {gcanvas::KEY_APOSTROPHE, U'\''},
      {gcanvas::KEY_COMMA, U','}, {gcanvas::KEY_MINUS, U'-'},
      {gcanvas::KEY_PERIOD, U'.'}, {gcanvas::KEY_SLASH, U'/'},
      {gcanvas::KEY_SEMICOLON, U';'}, {gcanvas::KEY_EQUAL, U'='},
      {gcanvas::KEY_LEFT_BRACKET, U'['}, {gcanvas::KEY_BACKSLASH, U'\\'},
      {gcanvas::KEY_RIGHT_BRACKET, U']'}, {gcanvas::KEY_GRAVE_ACCENT, 96},
      {gcanvas::KEY_WORLD_1, 0}, {gcanvas::KEY_WORLD_2, 0},
      {gcanvas::KEY_KP_0, 0}, {gcanvas::KEY_KP_ENTER, 0},
      {gcanvas::KEY_F1, 0}, {gcanvas::KEY_LEFT_SHIFT, 0}
    };
    for (const auto& entry : reference_keys) {
      const auto result = normalizer.key({entry.key, 30, gcanvas::ACTION_PRESS, mods, {}});
      check(static_cast<bool>(result));
      check_equal(result.event->base_layout_key, entry.expected);
      check(result.event->key_name.empty());
      check(result.event->text.empty());
    }
    const auto malformed_shifted = normalizer.key({gcanvas::KEY_A, 30, gcanvas::ACTION_PRESS, mods, "a", "\xc0\xaf"});
    check_false(static_cast<bool>(malformed_shifted));
    check(malformed_shifted.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);
    const auto malformed = normalizer.key({gcanvas::KEY_A, 30, gcanvas::ACTION_PRESS, mods, "\xc0\xaf"});
    check_false(static_cast<bool>(malformed));
    check(malformed.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);
    const auto nul_name = normalizer.key({gcanvas::KEY_A, 30, gcanvas::ACTION_PRESS, mods, std::string("a\0b", 3)});
    check_false(static_cast<bool>(nul_name));
    check(nul_name.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);

    const auto invalid_mods = normalizer.key({gcanvas::KEY_A, 0, gcanvas::ACTION_PRESS,
                                              static_cast<gcanvas::keyboard_mod>(0x4000), "a"});
    check_false(static_cast<bool>(invalid_mods));
    check(invalid_mods.error.code == gUIkits::GCanvasInputErrorCode::InvalidModifiers);
  }
}

spec("gCanvas input normalizer validates text and viewport metrics") {
  it("copies complete UTF-8 commits and preedit text and rejects invalid input") {
    gUIkits::GCanvasInputNormalizer normalizer;
    using Kind = gcanvas::text_input_kind;
    std::string text = "中文🙂";
    const auto committed = normalizer.text({Kind::Commit, 0, text, std::nullopt, {}, 41});
    const auto invalid_ime = normalizer.text({Kind::Commit, 7, text, std::nullopt, {}, 41});
    const auto invalid_update = normalizer.text({Kind::CompositionUpdate, 7, text, 6, {}, 41});
    check_false(static_cast<bool>(invalid_ime));
    check_false(static_cast<bool>(invalid_update));
    check(invalid_ime.error.code == gUIkits::GCanvasInputErrorCode::InvalidTextPhase);
    check(invalid_update.error.code == gUIkits::GCanvasInputErrorCode::InvalidTextPhase);
    using Attr = gcanvas::composition_attribute;
    const auto preedit = normalizer.text({Kind::CompositionUpdate, 7, text, 6,
        {{0, 6, Attr::Converted}, {6, 10, Attr::TargetInput}}});
    text.clear();
    check(static_cast<bool>(committed));
    check(committed.event->type == gUIkits::EventType::TextInput);
    check_equal(committed.event->text, std::string("中文🙂"));
    check_equal(committed.event->key_input_id, std::uint64_t{41});
    check(static_cast<bool>(preedit));
    check(preedit.event->type == gUIkits::EventType::CompositionUpdate);
    check_equal(preedit.event->composition_text, std::string("中文🙂"));
    check(preedit.event->composition_caret.has_value());
    check_equal(*preedit.event->composition_caret, std::size_t{6});
    check_equal(preedit.event->composition_clauses.size(), std::size_t{2});
    check_equal(preedit.event->composition_clauses[1].begin, std::size_t{6});
    check(preedit.event->composition_clauses[1].attribute == gUIkits::CompositionAttribute::TargetInput);
    const auto cocoa = normalizer.text({Kind::CompositionUpdate, 7, "中文🙂", 6,
        {{0, 6, Attr::Emphasized}, {6, 10, Attr::Selected}}});
    check(static_cast<bool>(cocoa));
    check(cocoa.event->composition_clauses[0].attribute == gUIkits::CompositionAttribute::Emphasized);
    check(cocoa.event->composition_clauses[1].attribute == gUIkits::CompositionAttribute::Selected);
    const auto split_clause = normalizer.text({Kind::CompositionUpdate, 7, "中文🙂", 0,
        {{0, 7, Attr::Converted}, {7, 10, Attr::TargetInput}}});
    check_false(static_cast<bool>(split_clause));
    const auto gap = normalizer.text({Kind::CompositionUpdate, 7, "abc", 0,
        {{0, 1, Attr::Converted}, {2, 3, Attr::Input}}});
    check_false(static_cast<bool>(gap));
    const auto incomplete = normalizer.text({Kind::CompositionUpdate, 7, "abc", 0,
        {{0, 1, Attr::Input}}});
    check_false(static_cast<bool>(incomplete));
    check_false(committed.event->composition_caret.has_value());
    const auto split = normalizer.text({Kind::CompositionUpdate, 7, "中文🙂", 7});
    check_false(static_cast<bool>(split));
    check(split.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);
    const auto outside = normalizer.text({Kind::CompositionUpdate, 7, "中文🙂", 11});
    check_false(static_cast<bool>(outside));
    check(outside.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);
    const auto wrong_kind = normalizer.text({Kind::Commit, 7, "中", 0});
    check_false(static_cast<bool>(wrong_kind));
    check(wrong_kind.error.code == gUIkits::GCanvasInputErrorCode::InvalidTextPhase);
    const auto invalid = normalizer.text({Kind::Commit, 0, "\xc0\xaf"});
    check_false(static_cast<bool>(invalid));
    check(invalid.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);
    const auto nul = normalizer.text({Kind::Commit, 0, std::string_view("a\0b", 3)});
    check_false(static_cast<bool>(nul));
    check(nul.error.code == gUIkits::GCanvasInputErrorCode::InvalidText);
    const auto bad_phase = normalizer.text({Kind::CompositionUpdate, 0, "preedit"});
    check_false(static_cast<bool>(bad_phase));
    check(bad_phase.error.code == gUIkits::GCanvasInputErrorCode::InvalidTextPhase);
    const std::string large(1024U * 1024U + 1U, 'x');
    const auto too_large = normalizer.text({Kind::Commit, 0, large});
    check_false(static_cast<bool>(too_large));
    check(too_large.error.code == gUIkits::GCanvasInputErrorCode::TextCapacityExceeded);
  }

  it("accepts only positive logical viewport dimensions") {
    gUIkits::GCanvasInputNormalizer normalizer;
    const auto valid = normalizer.resize({1280, 720});
    check(static_cast<bool>(valid));
    check_equal(valid.metrics->width, 1280);
    check_equal(valid.metrics->height, 720);

    const auto invalid = normalizer.resize({0, 720});
    check_false(static_cast<bool>(invalid));
    check(invalid.error.code == gUIkits::GCanvasInputErrorCode::InvalidViewportSize);
  }
}
