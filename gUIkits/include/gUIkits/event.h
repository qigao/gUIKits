/*
 * gUIkits - Event System
 *
 * 统一的事件表示
 */

#ifndef GUIKITS_EVENT_H
#define GUIKITS_EVENT_H

#include <gUIkits/export.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gUIkits {

// 前向声明
class GUIKITS_API Element;

// A native widget can identify the item hit by an activation on its host.
struct UiActivatedItem {
  std::string id;
  std::string series;
  double value = 0.0;
};

// ============================================================================
// 事件类型
// ============================================================================

enum class CompositionAttribute {
  Unknown, Input, Converted, TargetConverted, TargetInput, InputError, FixedConverted,
  Selected, Emphasized
};

struct CompositionClause {
  std::size_t begin;
  std::size_t end;
  CompositionAttribute attribute;
};

enum class EventType {
  // 鼠标事件
  MouseMove,
  MouseDown,
  MouseUp,
  MouseWheel,
  MouseEnter,
  MouseLeave,

  // 键盘事件
  KeyDown,
  KeyUp,
  TextInput,
  KeyInputComplete,

  // 焦点事件
  FocusIn,
  FocusOut,

  // IME 事件
  CompositionStart,
  CompositionUpdate,
  CompositionEnd,

  // 触摸事件（未来）
  TouchStart,
  TouchMove,
  TouchEnd,

  /// Synthesized after an unconsumed matching MouseDown/MouseUp activation.
  /// Appended to preserve the numeric values of existing native event kinds.
  Click,
  /// Semantic widget value/selection change emitted by interactive controls.
  Change,
  /// Semantic form/input submission (e.g., pressing Enter in an InputWidget).
  Submit,
  /// A host has resolved metadata for one picked or dropped document.
  FileDrop,
};

enum class MouseButton {
  Left = 0,
  Right = 1,
  Middle = 2,
};

// Backend-neutral key identities. Preserve the established numeric assignments.
// Each supported native key has its own identity; text is delivered separately.
enum class KeyCode : int {
  Unknown = 0,
  Space = 32,
  Apostrophe = 39,
  Comma = 44,
  Minus = 45,
  Period = 46,
  Slash = 47,
  Num0 = 48,
  Num1 = 49,
  Num2 = 50,
  Num3 = 51,
  Num4 = 52,
  Num5 = 53,
  Num6 = 54,
  Num7 = 55,
  Num8 = 56,
  Num9 = 57,
  Semicolon = 59,
  Equal = 61,
  A = 65,
  B = 66,
  C = 67,
  D = 68,
  E = 69,
  F = 70,
  G = 71,
  H = 72,
  I = 73,
  J = 74,
  K = 75,
  L = 76,
  M = 77,
  N = 78,
  O = 79,
  P = 80,
  Q = 81,
  R = 82,
  S = 83,
  T = 84,
  U = 85,
  V = 86,
  W = 87,
  X = 88,
  Y = 89,
  Z = 90,
  LeftBracket = 91,
  Backslash = 92,
  RightBracket = 93,
  GraveAccent = 96,
  World1 = 161,
  World2 = 162,
  Escape = 256,
  Enter = 257,
  Tab = 258,
  Backspace = 259,
  Insert = 260,
  Delete = 261,
  Right = 262,
  Left = 263,
  Down = 264,
  Up = 265,
  PageUp = 266,
  PageDown = 267,
  Home = 268,
  End = 269,
  CapsLock = 280,
  ScrollLock = 281,
  NumLock = 282,
  PrintScreen = 283,
  Pause = 284,
  F1 = 290,
  F2 = 291,
  F3 = 292,
  F4 = 293,
  F5 = 294,
  F6 = 295,
  F7 = 296,
  F8 = 297,
  F9 = 298,
  F10 = 299,
  F11 = 300,
  F12 = 301,
  F13 = 302,
  F14 = 303,
  F15 = 304,
  F16 = 305,
  F17 = 306,
  F18 = 307,
  F19 = 308,
  F20 = 309,
  F21 = 310,
  F22 = 311,
  F23 = 312,
  F24 = 313,
  F25 = 314,
  Keypad0 = 320,
  Keypad1 = 321,
  Keypad2 = 322,
  Keypad3 = 323,
  Keypad4 = 324,
  Keypad5 = 325,
  Keypad6 = 326,
  Keypad7 = 327,
  Keypad8 = 328,
  Keypad9 = 329,
  KeypadDecimal = 330,
  KeypadDivide = 331,
  KeypadMultiply = 332,
  KeypadSubtract = 333,
  KeypadAdd = 334,
  KeypadEnter = 335,
  KeypadEqual = 336,
  LeftShift = 340,
  LeftControl = 341,
  LeftAlt = 342,
  LeftSuper = 343,
  RightShift = 344,
  RightControl = 345,
  RightAlt = 346,
  RightSuper = 347,
  Menu = 348,
};

enum class KeyMod {
  None = 0,
  Shift = 1 << 0,
  Control = 1 << 1,
  Alt = 1 << 2,
  Super = 1 << 3,
  CapsLock = 1 << 4,
  NumLock = 1 << 5,
};

// ============================================================================
// 事件对象
// ============================================================================

/**
 * Event - 统一的事件表示
 *
 * 设计原则：
 * 1. 用 type 字段区分事件类型
 * 2. 所有事件数据在一个结构体中
 * 3. 不相关的字段为默认值
 */
struct Event {
  EventType type;

  // 鼠标事件数据
  float x = 0;       // 鼠标 X 坐标（窗口坐标系）
  float y = 0;       // 鼠标 Y 坐标
  float delta_x = 0; // 鼠标滚轮/移动增量
  float delta_y = 0;
  MouseButton button = MouseButton::Left;

  // 键盘事件数据
  KeyCode key = KeyCode::Unknown;
  // Native platform-local scan code, -1 when no native identity is supplied.
  int native_scancode = -1;
  std::string key_name;         // Layout-dependent native key identity, not text input.
  std::string shifted_key_name; // Native Shift-only translation, when available.
  std::uint32_t base_layout_key = 0; // Standard PC-101 reference codepoint; zero if unavailable.
  std::uint64_t key_input_id = 0; // Window-local native key/commit association.
  bool composition_observed = false; // Meaningful only for KeyInputComplete.
  // KeyDown may be an initial press or an autorepeat. KeyUp never repeats.
  bool repeat = false;
  int mods = 0;                 // KeyMod 位标记
  std::string text;             // TextInput 事件的文本（UTF-8）
  std::string composition_text; // IME 构字文本
  std::optional<std::size_t> composition_caret; // UTF-8 byte offset, if known
  std::vector<CompositionClause> composition_clauses;

  // 目标元素（事件路由后填充）
  Element *target = nullptr;

  // 时间戳
  float timestamp_ms = 0;

  // 控制标记
  bool handled = false;  // Widget 是否消费了这个事件
  bool propagate = true; // 是否继续传播到父元素

  // ========== 便捷构造函数 ==========

  std::int64_t file_bytes = -1;
  static Event file_drop(Element& target, std::string name, std::int64_t bytes) {
    Event e;
    e.type = EventType::FileDrop;
    e.target = &target;
    e.text = std::move(name);
    e.file_bytes = bytes;
    return e;
  }

  static Event mouse_move(float x, float y) {
    Event e;
    e.type = EventType::MouseMove;
    e.x = x;
    e.y = y;
    return e;
  }

  static Event mouse_down(float x, float y, MouseButton btn = MouseButton::Left) {
    Event e;
    e.type = EventType::MouseDown;
    e.x = x;
    e.y = y;
    e.button = btn;
    return e;
  }

  static Event mouse_up(float x, float y, MouseButton btn = MouseButton::Left) {
    Event e;
    e.type = EventType::MouseUp;
    e.x = x;
    e.y = y;
    e.button = btn;
    return e;
  }

  static Event mouse_wheel(float x, float y, float dx, float dy) {
    Event e;
    e.type = EventType::MouseWheel;
    e.x = x;
    e.y = y;
    e.delta_x = dx;
    e.delta_y = dy;
    return e;
  }

  static Event key_down(KeyCode key, int mods = 0, bool repeat = false,
                        int native_scancode = -1, std::string key_name = {},
                        std::string shifted_key_name = {}, std::uint32_t base_layout_key = 0,
                        std::uint64_t key_input_id = 0) {
    Event e;
    e.type = EventType::KeyDown;
    e.key = key;
    e.mods = mods;
    e.repeat = repeat;
    e.key_input_id = key_input_id;
    e.native_scancode = native_scancode;
    e.key_name = std::move(key_name);
    e.shifted_key_name = std::move(shifted_key_name);
    e.base_layout_key = base_layout_key;
    return e;
  }

  static Event key_up(KeyCode key, int mods = 0, int native_scancode = -1,
                      std::string key_name = {}, std::string shifted_key_name = {},
                      std::uint32_t base_layout_key = 0) {
    Event e;
    e.type = EventType::KeyUp;
    e.key = key;
    e.mods = mods;
    e.native_scancode = native_scancode;
    e.key_name = std::move(key_name);
    e.shifted_key_name = std::move(shifted_key_name);
    e.base_layout_key = base_layout_key;
    return e;
  }

  static Event text_input(std::string text, std::uint64_t key_input_id = 0) {
    Event e;
    e.type = EventType::TextInput;
    e.text = std::move(text);
    e.key_input_id = key_input_id;
    return e;
  }

  static Event key_input_complete(std::uint64_t id, bool composition_observed) {
    Event e;
    e.type = EventType::KeyInputComplete;
    e.key_input_id = id;
    e.composition_observed = composition_observed;
    return e;
  }

  static Event focus_in() {
    Event e;
    e.type = EventType::FocusIn;
    return e;
  }

  static Event focus_out() {
    Event e;
    e.type = EventType::FocusOut;
    return e;
  }

  static Event composition_start() {
    Event e;
    e.type = EventType::CompositionStart;
    return e;
  }

  static Event composition_update(std::string text,
                                  std::optional<std::size_t> caret = std::nullopt,
                                  std::vector<CompositionClause> clauses = {}) {
    Event e;
    e.type = EventType::CompositionUpdate;
    e.composition_text = std::move(text);
    e.composition_caret = caret;
    e.composition_clauses = std::move(clauses);
    return e;
  }

  static Event composition_end() {
    Event e;
    e.type = EventType::CompositionEnd;
    return e;
  }

  static Event change(std::string value) {
    Event e;
    e.type = EventType::Change;
    e.text = std::move(value);
    return e;
  }

  static Event submit(std::string value = {}) {
    Event e;
    e.type = EventType::Submit;
    e.text = std::move(value);
    return e;
  }
};

} // namespace gUIkits

#endif // GUIKITS_EVENT_H
