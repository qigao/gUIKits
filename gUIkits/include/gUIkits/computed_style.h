/*
 * gUIkits - Computed Style
 *
 * 计算后的样式（已解析的 CSS 属性值）
 */

#ifndef GUIKITS_COMPUTED_STYLE_H
#define GUIKITS_COMPUTED_STYLE_H

#include <gUIkits/export.h>

#include "types.h"
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <cmath>
#include <vector>

namespace gUIkits {

enum class BackgroundClip {
  BorderBox,
  PaddingBox,
  ContentBox,
};

enum class TextTransform {
  None,
  Uppercase,
  Lowercase,
  Capitalize,
};

enum class ObjectFit : uint8_t {
  Contain,
  Cover,
  Fill,
  None,
  ScaleDown,
};

enum class ObjectPositionEdge : uint8_t {
  Start,
  Center,
  End,
};

struct ObjectPositionAxis {
  ObjectPositionEdge edge = ObjectPositionEdge::Center;
  float offset = 0.0f;
  bool has_offset = false;
  bool offset_is_percent = false;

  bool operator==(const ObjectPositionAxis& other) const {
    return edge == other.edge && offset == other.offset &&
           has_offset == other.has_offset &&
           offset_is_percent == other.offset_is_percent;
  }
};

struct ObjectPosition {
  ObjectPositionAxis x;
  ObjectPositionAxis y;

  bool operator==(const ObjectPosition& other) const {
    return x == other.x && y == other.y;
  }
};

enum class LineHeightKind : uint8_t {
  Normal,
  Number,
  Length,
  Percentage,
  Em,
};

struct LineHeight {
  LineHeightKind kind = LineHeightKind::Normal;
  float value = 0.0f;

  bool operator==(const LineHeight& other) const {
    return kind == other.kind && value == other.value;
  }
};

enum class TextAlignLast : uint8_t {
  Auto,
  Left,
  Center,
  Right,
  Justify,
  Start,
  End,
};

enum TextDecorationLine : uint8_t {
  TextDecorationNone = 0,
  TextDecorationUnderline = 1 << 0,
  TextDecorationOverline = 1 << 1,
  TextDecorationLineThrough = 1 << 2,
};

enum class TextLengthKind : uint8_t {
  Auto,
  Length,
  Percentage,
};

struct TextLength {
  TextLengthKind kind = TextLengthKind::Auto;
  float value = 0.0f;

  bool operator==(const TextLength& other) const {
    return kind == other.kind && value == other.value;
  }
};

struct TextDecorationStyle {
  uint8_t lines = TextDecorationNone;
  std::optional<Color> color;
  BorderStyle style = BorderStyle::Solid;
  TextLength thickness;
  TextLength underline_offset;

  bool operator==(const TextDecorationStyle& other) const {
    return lines == other.lines && color == other.color &&
           style == other.style && thickness == other.thickness &&
           underline_offset == other.underline_offset;
  }
};

enum class VerticalAlign : uint8_t {
  Auto,
  Top,
  Middle,
  Bottom,
};

enum class WhiteSpace : uint8_t {
  Normal,
  NoWrap,
  Pre,
  PreWrap,
  PreLine,
  BreakSpaces,
};

enum class TextWrapMode : uint8_t {
  Wrap,
  NoWrap,
};

enum class OverflowWrap : uint8_t {
  Normal,
  BreakWord,
  Anywhere,
};

enum class WordBreak : uint8_t {
  Normal,
  BreakAll,
  KeepAll,
  BreakWord,
};

enum class TextOverflow : uint8_t {
  None,
  Clip,
  Ellipsis,
};

struct AnimationStyleEntry {
  std::string name;
  float duration_ms = 0.0f;
  float delay_ms = 0.0f;
  EasingType timing = EasingType::Ease;
  float iteration_count = 1.0f;
  bool infinite = false;
  AnimationFillMode fill_mode = AnimationFillMode::None;
  AnimationDirection direction = AnimationDirection::Normal;
  AnimationPlayState play_state = AnimationPlayState::Running;

  bool equals_ignoring_play_state(const AnimationStyleEntry& other) const {
    return name == other.name &&
           std::fabs(duration_ms - other.duration_ms) <= 0.001f &&
           std::fabs(delay_ms - other.delay_ms) <= 0.001f &&
           timing == other.timing &&
           std::fabs(iteration_count - other.iteration_count) <= 0.001f &&
           infinite == other.infinite &&
           fill_mode == other.fill_mode &&
           direction == other.direction;
  }
};

struct BackgroundImageLayer {
  bool has_gradient = false;
  bool has_image_url = false;
  LinearGradient gradient;
  std::string gradient_type = "linear";
  std::string image_url;
  std::string radial_position = "center";
  std::string radial_size = "farthest-corner";
  std::string position;
  std::string size;
  std::string repeat;
  std::string origin;
  std::string clip;
};

struct BackgroundMetadata {
  std::string gradient_type = "linear";
  std::string radial_position = "center";
  std::string radial_size = "farthest-corner";
  std::string position;
  std::string position_x;
  std::string position_y;
  std::string size;
  std::string repeat;
  std::string origin;
  std::string clip;

  void clear_gradient() {
    gradient_type = "linear";
    radial_position = "center";
    radial_size = "farthest-corner";
  }

  void clear_all() {
    clear_gradient();
    position.clear();
    position_x.clear();
    position_y.clear();
    size.clear();
    repeat.clear();
    origin.clear();
    clip.clear();
  }
};

struct FilterDropShadow {
  bool enabled = false;
  std::string offset_x;
  std::string offset_y;
  std::string blur_radius = "0px";
  Color color{0.0f, 0.0f, 0.0f, 1.0f};

  void clear() {
    enabled = false;
    offset_x.clear();
    offset_y.clear();
    blur_radius = "0px";
    color = Color{0.0f, 0.0f, 0.0f, 1.0f};
  }
};

struct PseudoElementStyle {
  bool has_content = false;
  std::string content;
  std::string display;
  std::optional<Color> background_color;
  std::optional<Color> color;
  std::optional<Color> border_color;
  std::string border_width;
  std::string opacity;
  std::string width;
  std::string height;
  std::string left;
  std::string right;
  std::string top;
  std::string bottom;
  std::string inset;
  std::string font_size;
  std::string border_radius;

  bool has_visible_content() const {
    return has_content || background_color.has_value() ||
           !border_width.empty();
  }
};

struct GUIKITS_API TransitionLonghands {
  std::string property;
  std::string duration;
  std::string delay;
  std::string timing_function;
  bool has_property = false;
  bool has_duration = false;
  bool has_delay = false;
  bool has_timing_function = false;

  void clear() {
    property.clear();
    duration.clear();
    delay.clear();
    timing_function.clear();
    has_property = false;
    has_duration = false;
    has_delay = false;
    has_timing_function = false;
  }
};

struct CachedColorValue {
  std::string resolved;
  Color color{};
};

struct CachedFloatValue {
  std::string resolved;
  float value = 0.0f;
};

struct TextShadow {
  float offset_x = 0.0f;
  float offset_y = 0.0f;
  float blur_radius = 0.0f;
  Color color{0.0f, 0.0f, 0.0f, 1.0f};
};

enum class CssSizeKind {
  Auto,
  Length,
  Percentage,
  Expression,
};

struct CssSize {
  CssSizeKind kind = CssSizeKind::Auto;
  float value = 0.0f;
  std::string expression;
};

enum class ContainerType : uint8_t {
  None,
  InlineSize,
};

enum class PointerEvents : uint8_t {
  Auto,
  None,
};

enum class GridAutoFlow : uint8_t {
  Row,
  Column,
  RowDense,
  ColumnDense,
};

struct LayoutStyle {
  FlexWrap flex_wrap = FlexWrap::NoWrap;
  bool has_flex_wrap = false;
  bool has_flex_grow = false;
  float flex_grow = 0.0f;
  bool has_flex_shrink = false;
  float flex_shrink = 1.0f;
  bool has_flex_basis = false;
  bool flex_basis_auto = true;
  float flex_basis = 0.0f;
  bool has_align_self = false;
  AlignSelf align_self = AlignSelf::Auto;
  bool has_justify_self = false;
  AlignSelf justify_self = AlignSelf::Auto;
  JustifyContent align_content = JustifyContent::Start;
  AlignItems justify_items = AlignItems::Stretch;
  bool has_aspect_ratio = false;
  float aspect_ratio = 0.0f;
  CssSize min_width;
  CssSize max_width;
  CssSize min_height;
  CssSize max_height;
  CssSize row_gap;
  CssSize column_gap;
  std::string grid_template_columns;
  std::string grid_template_rows;
  std::string grid_template_areas;
  GridAutoFlow grid_auto_flow = GridAutoFlow::Row;
  std::string grid_auto_columns;
  std::string grid_auto_rows;
  std::string grid_column;
  std::string grid_row;
  std::string grid_area;
};

/**
 * ComputedStyle - 计算后的样式
 *
 * 设计原则：
 * 1. 只包含已解析的值（不是字符串）
 * 2. 所有元素共享的通用属性
 * 3. Widget 特定属性通过 CSS variables
 */
struct GUIKITS_API ComputedStyle {
  // Presence on this element, independent of the value and of inheritance.
  // A transparent fill, a black foreground or a zero width can be intentional.
  enum Declaration : uint8_t {
    Background = 1, Foreground = 2, BorderColor = 4, BorderWidth = 8,
    BorderRadius = 16, FontSize = 32, Padding = 64
  };
  uint8_t declarations = 0;
  bool declares(Declaration property) const { return (declarations & property) != 0; }

  // ========== 盒模型 ==========
  BoxSizing box_sizing = BoxSizing::ContentBox;
  CssSize width_size;
  CssSize height_size;
  // Compatibility projections. New code should inspect width_size/height_size.
  float width = 0;
  float height = 0;
  bool width_is_percent = false;   // true if width was specified as percentage
  bool height_is_percent = false;  // true if height was specified as percentage
  float padding[4] = {0};  // top, right, bottom, left
  float margin[4] = {0};
  float border_width[4] = {0};
  BorderStyle border_style[4] = {BorderStyle::Solid, BorderStyle::Solid,
                                 BorderStyle::Solid, BorderStyle::Solid};
  float border_radius[4] = {0};

  // ========== 颜色 ==========
  Color background_color{1.0f, 1.0f, 1.0f, 0.0f};  // transparent white
  std::optional<Color> accent_color;
  std::optional<Color> caret_color;
  std::optional<Color> placeholder_color;
  std::optional<Color> selection_background_color;
  std::optional<Color> selection_color;
  Color text_color{0.0f, 0.0f, 0.0f, 1.0f};        // black
  Color border_color{0.0f, 0.0f, 0.0f, 1.0f};      // black
  Color border_colors[4] = {
      Color{0.0f, 0.0f, 0.0f, 1.0f},
      Color{0.0f, 0.0f, 0.0f, 1.0f},
      Color{0.0f, 0.0f, 0.0f, 1.0f},
      Color{0.0f, 0.0f, 0.0f, 1.0f}};
  bool has_border_side_colors = false;

  // 渐变（如果 background 是渐变）
  bool has_gradient = false;
  LinearGradient gradient;
  BackgroundClip background_clip = BackgroundClip::BorderBox;
  BackgroundClip background_origin = BackgroundClip::PaddingBox;
  BackgroundMetadata background;
  std::vector<BackgroundImageLayer> background_layers;

  // 阴影
  bool has_shadow = false;
  BoxShadow shadow;
  std::vector<BoxShadow> shadows;
  float outline_width = 0.0f;
  float outline_offset = 0.0f;
  Color outline_color{0.0f, 0.0f, 0.0f, 0.0f};
  BorderStyle outline_style = BorderStyle::Solid;
  float ring_width = 0.0f;
  float ring_offset = 0.0f;
  Color ring_color{0.0f, 0.0f, 0.0f, 0.0f};
  Color ring_offset_color{0.0f, 0.0f, 0.0f, 0.0f};

  // ========== 字体 ==========
  std::string font_family = "Arial";
  float font_size = 16.0f;
  FontWeight font_weight = FontWeight::Normal;
  FontStyle font_style = FontStyle::Normal;
  Direction direction = Direction::Ltr;
  UnicodeBidi unicode_bidi = UnicodeBidi::Normal;
  TextAlign text_align = TextAlign::Left;
  bool has_text_align = false;
  TextAlignLast text_align_last = TextAlignLast::Auto;
  LineHeight line_height;
  TextDecorationStyle text_decoration;
  TextTransform text_transform = TextTransform::None;
  float letter_spacing = 0.0f;
  float word_spacing = 0.0f;
  float text_indent = 0.0f;
  float tab_size = 8.0f;
  bool tabular_nums = false;
  VerticalAlign vertical_align = VerticalAlign::Auto;
  WhiteSpace white_space = WhiteSpace::Normal;
  TextWrapMode text_wrap_mode = TextWrapMode::Wrap;
  OverflowWrap overflow_wrap = OverflowWrap::Normal;
  WordBreak word_break = WordBreak::Normal;
  TextOverflow text_overflow = TextOverflow::None;
  int line_clamp = 0;
  bool has_text_shadow = false;
  TextShadow text_shadow;
  std::vector<TextShadow> text_shadows;

  // ========== 布局 ==========
  Display display = Display::Block;
  Position position = Position::Static;

  // Flexbox & Grid
  FlexDirection flex_direction = FlexDirection::Row;
  JustifyContent justify_content = JustifyContent::Start;
  AlignItems align_items = AlignItems::Stretch;
  float gap = 0;
  LayoutStyle layout;
  ContainerType container_type = ContainerType::None;
  std::vector<std::string> container_names;

  // Position offsets (NAN = auto)
  float top = NAN;
  float right = NAN;
  float bottom = NAN;
  float left = NAN;

  // ========== 视觉效果 ==========
  float opacity = 1.0f;
  // Explicit, non-inherited native subtree composition. Identity means no
  // isolated group; ordinary opacity remains the existing per-draw value.
  float group_opacity = 1.0f;
  // Discrete native effect selection. 0 = none, 1 = fixed Gaussian5.
  // This is not an arbitrary radius or interpolated strength.
  float group_gaussian5 = 0.0f;
  // Non-inherited logical radius; zero is identity. Surface admission is separate.
  float group_blur = 0.0f;
  // Optional normalized paint input for an application-defined drawing.
  float motion_progress = 0.0f;
  // CSS filter: opacity(...), blur(...) and drop-shadow(...) typed values.
  bool has_filter_opacity = false;
  float filter_opacity = 1.0f;
  std::string filter_blur;
  std::string backdrop_blur;
  FilterDropShadow filter_drop_shadow;
  std::string clip_path;
  Visibility visibility = Visibility::Visible;

  // Native image-tint parameters; no CSS literal or backend effect admission yet.
  // Unitless strength and normalized RGBA multipliers, both non-inherited.
  float image_tint_strength = 0.0f;
  Color image_tint_color{1.0f, 1.0f, 1.0f, 1.0f};
  ObjectFit object_fit = ObjectFit::Contain;
  ObjectPosition object_position;

  // Transform
  float transform_x = 0;
  float transform_y = 0;
  float transform_scale = 1.0f;
  float transform_scale_x = 1.0f;
  float transform_scale_y = 1.0f;
  float transform_rotate = 0;  // degrees
  bool has_transform_matrix = false;
  gUIkits::graphics::Transform transform_matrix{};
  float transform_origin_x = 0.5f;
  float transform_origin_y = 0.5f;
  bool transform_origin_x_percent = true;
  bool transform_origin_y_percent = true;

  // Overflow & Scroll
  Overflow overflow_x = Overflow::Visible;
  Overflow overflow_y = Overflow::Visible;
  std::string scroll_padding[4];  // top, right, bottom, left
  std::string scroll_margin[4];   // top, right, bottom, left
  std::optional<float> scrollbar_width;
  std::optional<Color> scrollbar_thumb_color;
  std::optional<Color> scrollbar_track_color;

  // Host interaction policies
  PointerEvents pointer_events = PointerEvents::Auto;
  std::string cursor;
  std::string appearance;
  std::string user_select;
  std::string touch_action;
  std::string color_scheme;

  // Z-index
  int z_index = 0;

  // Generated pseudo-elements (::before / ::after, non-inherited)
  std::optional<PseudoElementStyle> before_pseudo;
  std::optional<PseudoElementStyle> after_pseudo;

  // ========== Transitions ==========
  std::string transition;  // CSS transition shorthand
  TransitionLonghands transition_longhands;

  // ========== Animations ==========
  std::string animation_name;
  float animation_duration_ms = 0.0f;
  float animation_delay_ms = 0.0f;
  EasingType animation_timing = EasingType::Ease;
  float animation_iteration_count = 1.0f;
  bool animation_infinite = false;
  AnimationFillMode animation_fill_mode = AnimationFillMode::None;
  AnimationDirection animation_direction = AnimationDirection::Normal;
  AnimationPlayState animation_play_state = AnimationPlayState::Running;
  std::vector<AnimationStyleEntry> animations;

  // ========== CSS Variables ==========
  std::unordered_map<Symbol, std::string, SymbolHash> variables;
  mutable std::unordered_map<Symbol, CachedColorValue, SymbolHash> color_cache;
  mutable std::unordered_map<Symbol, CachedFloatValue, SymbolHash> float_cache;

  /**
   * Resolve var(--name) references recursively
   */
  std::string resolve_variable_value(const std::string& value, int depth = 0) const;

  /**
   * 获取 CSS variable
   */
  std::string get_variable(Symbol name,
                          const std::string& default_value = "") const;

  /**
   * 获取 CSS variable 并解析为颜色
   */
  Color get_variable_color(Symbol name,
                          const Color& default_color) const;

  /**
   * 获取 CSS variable 并解析为浮点数
   */
  float get_variable_float(Symbol name, float default_value) const;

  /**
   * Hash raw CSS variable entries for render-cache keys.
   */
  uint64_t variables_signature() const;

  /**
   * Hash typed text typography and text-editing style fields for render-cache keys.
   */
  uint64_t text_style_signature() const;
};

} // namespace gUIkits

#endif // GUIKITS_COMPUTED_STYLE_H
