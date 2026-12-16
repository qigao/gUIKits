#include "gUIkits/gcanvas_input.h"

#include <gUIkits/text_util.h>
#include <stdexcept>

#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace gUIkits {
namespace {

constexpr int kRecognizedModifierMask =
    gcanvas::KEY_MOD_SHIFT | gcanvas::KEY_MOD_CONTROL | gcanvas::KEY_MOD_ALT |
    gcanvas::KEY_MOD_SUPER | gcanvas::KEY_MOD_CAPS_LOCK | gcanvas::KEY_MOD_NUM_LOCK;

GCanvasInputResult input_error(GCanvasInputErrorCode code, const char *message) {
  return {std::nullopt, {code, message}};
}

void validate_native_utf8(const std::string& text) {
  std::size_t cursor = 0;
  while (cursor < text.size()) {
    if (utf8_next_scalar(text, cursor).value == 0)
      throw std::invalid_argument("native input contains NUL");
  }
}

std::optional<float> checked_float(double value) {
  constexpr double maximum = static_cast<double>(std::numeric_limits<float>::max());
  if (!std::isfinite(value) || value < -maximum || value > maximum) {
    return std::nullopt;
  }
  return static_cast<float>(value);
}

std::optional<MouseButton> map_mouse_button(gcanvas::mouse_button button) {
  switch (button) {
  case gcanvas::MOUSE_BUTTON_LEFT:
    return MouseButton::Left;
  case gcanvas::MOUSE_BUTTON_RIGHT:
    return MouseButton::Right;
  case gcanvas::MOUSE_BUTTON_MIDDL:
    return MouseButton::Middle;
  default:
    return std::nullopt;
  }
}

std::optional<int> map_modifiers(int modifiers) {
  if ((modifiers & ~kRecognizedModifierMask) != 0) {
    return std::nullopt;
  }

  int mapped = static_cast<int>(KeyMod::None);
  if ((modifiers & gcanvas::KEY_MOD_SHIFT) != 0) {
    mapped |= static_cast<int>(KeyMod::Shift);
  }
  if ((modifiers & gcanvas::KEY_MOD_CONTROL) != 0) {
    mapped |= static_cast<int>(KeyMod::Control);
  }
  if ((modifiers & gcanvas::KEY_MOD_ALT) != 0) {
    mapped |= static_cast<int>(KeyMod::Alt);
  }
  if ((modifiers & gcanvas::KEY_MOD_SUPER) != 0) {
    mapped |= static_cast<int>(KeyMod::Super);
  }
  if ((modifiers & gcanvas::KEY_MOD_CAPS_LOCK) != 0) {
    mapped |= static_cast<int>(KeyMod::CapsLock);
  }
  if ((modifiers & gcanvas::KEY_MOD_NUM_LOCK) != 0) {
    mapped |= static_cast<int>(KeyMod::NumLock);
  }
  return mapped;
}

KeyCode map_key(gcanvas::keyboard_key key) {
  switch (key) {
  case gcanvas::KEY_SPACE: return KeyCode::Space;
  case gcanvas::KEY_APOSTROPHE: return KeyCode::Apostrophe;
  case gcanvas::KEY_COMMA: return KeyCode::Comma;
  case gcanvas::KEY_MINUS: return KeyCode::Minus;
  case gcanvas::KEY_PERIOD: return KeyCode::Period;
  case gcanvas::KEY_SLASH: return KeyCode::Slash;
  case gcanvas::KEY_0: return KeyCode::Num0;
  case gcanvas::KEY_1: return KeyCode::Num1;
  case gcanvas::KEY_2: return KeyCode::Num2;
  case gcanvas::KEY_3: return KeyCode::Num3;
  case gcanvas::KEY_4: return KeyCode::Num4;
  case gcanvas::KEY_5: return KeyCode::Num5;
  case gcanvas::KEY_6: return KeyCode::Num6;
  case gcanvas::KEY_7: return KeyCode::Num7;
  case gcanvas::KEY_8: return KeyCode::Num8;
  case gcanvas::KEY_9: return KeyCode::Num9;
  case gcanvas::KEY_SEMICOLON: return KeyCode::Semicolon;
  case gcanvas::KEY_EQUAL: return KeyCode::Equal;
  case gcanvas::KEY_A: return KeyCode::A;
  case gcanvas::KEY_B: return KeyCode::B;
  case gcanvas::KEY_C: return KeyCode::C;
  case gcanvas::KEY_D: return KeyCode::D;
  case gcanvas::KEY_E: return KeyCode::E;
  case gcanvas::KEY_F: return KeyCode::F;
  case gcanvas::KEY_G: return KeyCode::G;
  case gcanvas::KEY_H: return KeyCode::H;
  case gcanvas::KEY_I: return KeyCode::I;
  case gcanvas::KEY_J: return KeyCode::J;
  case gcanvas::KEY_K: return KeyCode::K;
  case gcanvas::KEY_L: return KeyCode::L;
  case gcanvas::KEY_M: return KeyCode::M;
  case gcanvas::KEY_N: return KeyCode::N;
  case gcanvas::KEY_O: return KeyCode::O;
  case gcanvas::KEY_P: return KeyCode::P;
  case gcanvas::KEY_Q: return KeyCode::Q;
  case gcanvas::KEY_R: return KeyCode::R;
  case gcanvas::KEY_S: return KeyCode::S;
  case gcanvas::KEY_T: return KeyCode::T;
  case gcanvas::KEY_U: return KeyCode::U;
  case gcanvas::KEY_V: return KeyCode::V;
  case gcanvas::KEY_W: return KeyCode::W;
  case gcanvas::KEY_X: return KeyCode::X;
  case gcanvas::KEY_Y: return KeyCode::Y;
  case gcanvas::KEY_Z: return KeyCode::Z;
  case gcanvas::KEY_LEFT_BRACKET: return KeyCode::LeftBracket;
  case gcanvas::KEY_BACKSLASH: return KeyCode::Backslash;
  case gcanvas::KEY_RIGHT_BRACKET: return KeyCode::RightBracket;
  case gcanvas::KEY_GRAVE_ACCENT: return KeyCode::GraveAccent;
  case gcanvas::KEY_WORLD_1: return KeyCode::World1;
  case gcanvas::KEY_WORLD_2: return KeyCode::World2;
  case gcanvas::KEY_ESCAPE: return KeyCode::Escape;
  case gcanvas::KEY_ENTER: return KeyCode::Enter;
  case gcanvas::KEY_TAB: return KeyCode::Tab;
  case gcanvas::KEY_BACKSPACE: return KeyCode::Backspace;
  case gcanvas::KEY_INSERT: return KeyCode::Insert;
  case gcanvas::KEY_DELETE: return KeyCode::Delete;
  case gcanvas::KEY_RIGHT: return KeyCode::Right;
  case gcanvas::KEY_LEFT: return KeyCode::Left;
  case gcanvas::KEY_DOWN: return KeyCode::Down;
  case gcanvas::KEY_UP: return KeyCode::Up;
  case gcanvas::KEY_PAGE_UP: return KeyCode::PageUp;
  case gcanvas::KEY_PAGE_DOWN: return KeyCode::PageDown;
  case gcanvas::KEY_HOME: return KeyCode::Home;
  case gcanvas::KEY_END: return KeyCode::End;
  case gcanvas::KEY_CAPS_LOCK: return KeyCode::CapsLock;
  case gcanvas::KEY_SCROLL_LOCK: return KeyCode::ScrollLock;
  case gcanvas::KEY_NUM_LOCK: return KeyCode::NumLock;
  case gcanvas::KEY_PRINT_SCREEN: return KeyCode::PrintScreen;
  case gcanvas::KEY_PAUSE: return KeyCode::Pause;
  case gcanvas::KEY_F1: return KeyCode::F1;
  case gcanvas::KEY_F2: return KeyCode::F2;
  case gcanvas::KEY_F3: return KeyCode::F3;
  case gcanvas::KEY_F4: return KeyCode::F4;
  case gcanvas::KEY_F5: return KeyCode::F5;
  case gcanvas::KEY_F6: return KeyCode::F6;
  case gcanvas::KEY_F7: return KeyCode::F7;
  case gcanvas::KEY_F8: return KeyCode::F8;
  case gcanvas::KEY_F9: return KeyCode::F9;
  case gcanvas::KEY_F10: return KeyCode::F10;
  case gcanvas::KEY_F11: return KeyCode::F11;
  case gcanvas::KEY_F12: return KeyCode::F12;
  case gcanvas::KEY_F13: return KeyCode::F13;
  case gcanvas::KEY_F14: return KeyCode::F14;
  case gcanvas::KEY_F15: return KeyCode::F15;
  case gcanvas::KEY_F16: return KeyCode::F16;
  case gcanvas::KEY_F17: return KeyCode::F17;
  case gcanvas::KEY_F18: return KeyCode::F18;
  case gcanvas::KEY_F19: return KeyCode::F19;
  case gcanvas::KEY_F20: return KeyCode::F20;
  case gcanvas::KEY_F21: return KeyCode::F21;
  case gcanvas::KEY_F22: return KeyCode::F22;
  case gcanvas::KEY_F23: return KeyCode::F23;
  case gcanvas::KEY_F24: return KeyCode::F24;
  case gcanvas::KEY_F25: return KeyCode::F25;
  case gcanvas::KEY_KP_0: return KeyCode::Keypad0;
  case gcanvas::KEY_KP_1: return KeyCode::Keypad1;
  case gcanvas::KEY_KP_2: return KeyCode::Keypad2;
  case gcanvas::KEY_KP_3: return KeyCode::Keypad3;
  case gcanvas::KEY_KP_4: return KeyCode::Keypad4;
  case gcanvas::KEY_KP_5: return KeyCode::Keypad5;
  case gcanvas::KEY_KP_6: return KeyCode::Keypad6;
  case gcanvas::KEY_KP_7: return KeyCode::Keypad7;
  case gcanvas::KEY_KP_8: return KeyCode::Keypad8;
  case gcanvas::KEY_KP_9: return KeyCode::Keypad9;
  case gcanvas::KEY_KP_DECIMAL: return KeyCode::KeypadDecimal;
  case gcanvas::KEY_KP_DIVIDE: return KeyCode::KeypadDivide;
  case gcanvas::KEY_KP_MULTIPLY: return KeyCode::KeypadMultiply;
  case gcanvas::KEY_KP_SUBTRACT: return KeyCode::KeypadSubtract;
  case gcanvas::KEY_KP_ADD: return KeyCode::KeypadAdd;
  case gcanvas::KEY_KP_ENTER: return KeyCode::KeypadEnter;
  case gcanvas::KEY_KP_EQUAL: return KeyCode::KeypadEqual;
  case gcanvas::KEY_LEFT_SHIFT: return KeyCode::LeftShift;
  case gcanvas::KEY_LEFT_CONTROL: return KeyCode::LeftControl;
  case gcanvas::KEY_LEFT_ALT: return KeyCode::LeftAlt;
  case gcanvas::KEY_LEFT_SUPER: return KeyCode::LeftSuper;
  case gcanvas::KEY_RIGHT_SHIFT: return KeyCode::RightShift;
  case gcanvas::KEY_RIGHT_CONTROL: return KeyCode::RightControl;
  case gcanvas::KEY_RIGHT_ALT: return KeyCode::RightAlt;
  case gcanvas::KEY_RIGHT_SUPER: return KeyCode::RightSuper;
  case gcanvas::KEY_MENU: return KeyCode::Menu;
  default: return KeyCode::Unknown;
  }
}


} // namespace

GCanvasInputResult GCanvasInputNormalizer::mouse_move(const gcanvas::mouse_move_event &native) {
  const auto x = checked_float(native.x);
  const auto y = checked_float(native.y);
  if (!x || !y) {
    return input_error(GCanvasInputErrorCode::NonFiniteScalar,
                       "gCanvas pointer coordinates must be finite float values");
  }

  pointer_x_ = x;
  pointer_y_ = y;
  return {Event::mouse_move(*x, *y), {}};
}

GCanvasInputResult GCanvasInputNormalizer::mouse_button(const gcanvas::mouse_button_event &native) {
  const auto x = checked_float(native.x);
  const auto y = checked_float(native.y);
  if (!x || !y) {
    return input_error(GCanvasInputErrorCode::NonFiniteScalar,
                       "gCanvas pointer coordinates must be finite float values");
  }
  const auto button = map_mouse_button(native.button);
  if (!button) {
    return input_error(GCanvasInputErrorCode::UnsupportedMouseButton,
                       "gCanvas mouse button is not supported by gUIkits");
  }
  if (native.action != gcanvas::ACTION_PRESS && native.action != gcanvas::ACTION_RELEASE) {
    return input_error(GCanvasInputErrorCode::UnsupportedAction,
                       "gCanvas mouse action must be press or release");
  }
  const auto modifiers = map_modifiers(static_cast<int>(native.mods));
  if (!modifiers) {
    return input_error(GCanvasInputErrorCode::InvalidModifiers,
                       "gCanvas mouse modifiers contain unknown bits");
  }

  pointer_x_ = x;
  pointer_y_ = y;
  Event event = native.action == gcanvas::ACTION_PRESS ? Event::mouse_down(*x, *y, *button)
                                                       : Event::mouse_up(*x, *y, *button);
  event.mods = *modifiers;
  return {std::move(event), {}};
}

GCanvasInputResult GCanvasInputNormalizer::key(const gcanvas::key_event &native) const {
  const auto modifiers = map_modifiers(static_cast<int>(native.mods));
  if (!modifiers) {
    return input_error(GCanvasInputErrorCode::InvalidModifiers,
                       "gCanvas key modifiers contain unknown bits");
  }
  if (native.key_name.size() > gcanvas::maximum_text_input_bytes ||
      native.shifted_key_name.size() > gcanvas::maximum_text_input_bytes) {
    return input_error(GCanvasInputErrorCode::TextCapacityExceeded,
                       "native key name exceeds the byte limit");
  }
  try {
    validate_native_utf8(native.key_name);
    validate_native_utf8(native.shifted_key_name);
  } catch (const std::invalid_argument &error) {
    return input_error(GCanvasInputErrorCode::InvalidText, error.what());
  }
  if (native.action == gcanvas::ACTION_RELEASE) {
    if (native.key_input_id)
      return input_error(GCanvasInputErrorCode::InvalidTextPhase,
                         "key release cannot carry a text association");
    return {Event::key_up(map_key(native.key), *modifiers, native.scancode,
                          native.key_name, native.shifted_key_name, native.base_layout_key()), {}};
  }
  if (native.action == gcanvas::ACTION_PRESS || native.action == gcanvas::ACTION_REPEAT) {
    return {Event::key_down(map_key(native.key), *modifiers,
                            native.action == gcanvas::ACTION_REPEAT,
                            native.scancode, native.key_name, native.shifted_key_name,
                            native.base_layout_key(), native.key_input_id), {}};
  }
  return input_error(GCanvasInputErrorCode::UnsupportedAction,
                     "gCanvas key action must be press, repeat or release");
}

GCanvasInputResult GCanvasInputNormalizer::text(const gcanvas::text_input_event &native) const {
  using Kind = gcanvas::text_input_kind;
  if (native.key_input_id && (native.kind != Kind::Commit || native.composition_id != 0)) {
    return input_error(GCanvasInputErrorCode::InvalidTextPhase,
                       "only standalone committed text may carry a key association");
  }
  if ((native.composition_caret || !native.composition_clauses.empty()) &&
      native.kind != Kind::CompositionUpdate) {
    return input_error(GCanvasInputErrorCode::InvalidTextPhase,
                       "only composition update may carry preedit metadata");
  }
  switch (native.kind) {
  case Kind::CompositionStart:
  case Kind::CompositionEnd:
    if (native.composition_id == 0 || !native.text.empty()) {
      return input_error(GCanvasInputErrorCode::InvalidTextPhase,
                         "composition start/end requires an ID and no text");
    }
    return {native.kind == Kind::CompositionStart ? Event::composition_start()
                                                  : Event::composition_end(), {}};
  case Kind::CompositionUpdate:
    if (native.composition_id == 0) {
      return input_error(GCanvasInputErrorCode::InvalidTextPhase,
                         "composition update requires a session ID");
    }
    break;
  case Kind::Commit:
    if (native.text.empty()) {
      return input_error(GCanvasInputErrorCode::InvalidText,
                         "committed text must not be empty");
    }
    break;
  default:
    return input_error(GCanvasInputErrorCode::InvalidTextPhase,
                       "unknown native text event kind");
  }

  if (native.text.size() > gcanvas::maximum_text_input_bytes) {
    return input_error(GCanvasInputErrorCode::TextCapacityExceeded,
                       "native text input exceeds the byte limit");
  }
  std::string owned(native.text);
  try {
    validate_native_utf8(owned);
  } catch (const std::invalid_argument &error) {
    return input_error(GCanvasInputErrorCode::InvalidText, error.what());
  }

  const auto boundary = [&](std::size_t offset) {
    return offset <= owned.size() && (offset == owned.size() ||
        (static_cast<unsigned char>(owned[offset]) & 0xc0U) != 0x80U);
  };
  if (native.composition_caret) {
    if (!boundary(*native.composition_caret)) {
      return input_error(GCanvasInputErrorCode::InvalidText,
                         "composition caret is not a UTF-8 scalar boundary");
    }
  }
  if (native.composition_clauses.size() > gcanvas::maximum_composition_clauses) {
    return input_error(GCanvasInputErrorCode::TextCapacityExceeded, "too many composition clauses");
  }
  std::vector<CompositionClause> clauses;
  clauses.reserve(native.composition_clauses.size());
  std::size_t end = 0;
  for (const auto& clause : native.composition_clauses) {
    if (clause.begin != end || clause.end <= clause.begin || !boundary(clause.end)) {
      return input_error(GCanvasInputErrorCode::InvalidText, "invalid composition clause partition");
    }
    CompositionAttribute attribute;
    using Native = gcanvas::composition_attribute;
    switch (clause.attribute) {
      case Native::Unknown: attribute = CompositionAttribute::Unknown; break;
      case Native::Input: attribute = CompositionAttribute::Input; break;
      case Native::Converted: attribute = CompositionAttribute::Converted; break;
      case Native::TargetConverted: attribute = CompositionAttribute::TargetConverted; break;
      case Native::TargetInput: attribute = CompositionAttribute::TargetInput; break;
      case Native::InputError: attribute = CompositionAttribute::InputError; break;
      case Native::FixedConverted: attribute = CompositionAttribute::FixedConverted; break;
      case Native::Selected: attribute = CompositionAttribute::Selected; break;
      case Native::Emphasized: attribute = CompositionAttribute::Emphasized; break;
      default: return input_error(GCanvasInputErrorCode::InvalidText, "invalid composition attribute");
    }
    clauses.push_back({clause.begin, clause.end, attribute});
    end = clause.end;
  }
  if (!clauses.empty() && end != owned.size()) {
    return input_error(GCanvasInputErrorCode::InvalidText, "incomplete composition clause partition");
  }
  Event event = native.kind == Kind::Commit ? Event::text_input(std::move(owned), native.key_input_id)
      : Event::composition_update(std::move(owned), native.composition_caret, std::move(clauses));
  return {std::move(event), {}};
}

GCanvasInputResult GCanvasInputNormalizer::scroll(const gcanvas::scroll_event &native) const {
  const auto delta_x = checked_float(native.xoffset);
  const auto delta_y = checked_float(native.yoffset);
  if (!delta_x || !delta_y) {
    return input_error(GCanvasInputErrorCode::NonFiniteScalar,
                       "gCanvas scroll offsets must be finite float values");
  }
  if (!pointer_x_ || !pointer_y_) {
    return input_error(GCanvasInputErrorCode::MissingPointerPosition,
                       "gCanvas scroll input requires a prior valid pointer position");
  }
  return {Event::mouse_wheel(*pointer_x_, *pointer_y_, *delta_x, *delta_y), {}};
}

GCanvasViewportResult GCanvasInputNormalizer::resize(const gcanvas::resize_event &native) const {
  if (native.width <= 0 || native.height <= 0) {
    return {std::nullopt,
            {GCanvasInputErrorCode::InvalidViewportSize,
             "gCanvas viewport dimensions must be positive"}};
  }
  return {GCanvasViewportMetrics{native.width, native.height}, {}};
}

} // namespace gUIkits
