/*
 * gUIkits - StyleEngine CSS property parsing and application
 */

#include "style_engine_internal.h"

#include <gUIkits/core/box.h>
#include <gUIkits/detail/css_length.h>
#include <gUIkits/detail/css_semantic_value.h>
#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/detail/style_motion.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace gUIkits {
namespace style_detail {

namespace {

class StylePropertyApplier {
public:
  StylePropertyApplier(
      const Element* current_element,
      std::unordered_map<const Element*, ContainerRegistration>*
          container_registrations)
      : current_element_(current_element),
        container_registrations_(container_registrations) {}

  static ContainerType parse_container_type_value(const std::string& value) {
    return to_lower_copy(trim_copy(value)) == "inline-size"
               ? ContainerType::InlineSize
               : ContainerType::None;
  }

  static std::vector<std::string> parse_container_name_value(
      const std::string& value) {
    std::vector<std::string> names;
    for (const auto& token : split_css_tokens(value)) {
      const std::string normalized = strip_quotes_copy(trim_copy(token));
      if (normalized.empty()) {
        continue;
      }
      if (to_lower_copy(normalized) == "none") {
        names.clear();
        return names;
      }
      names.push_back(normalized);
    }
    return names;
  }

  void apply_container_property(const Symbol& prop_sym,
                                const std::string& value,
                                ComputedStyle* style) {
    static const Symbol PROP_CONTAINER_TYPE("container-type");
    static const Symbol PROP_CONTAINER_NAME("container-name");
    ContainerRegistration* registration =
        (current_element_ && container_registrations_)
            ? &(*container_registrations_)[current_element_]
            : nullptr;
    if (prop_sym == PROP_CONTAINER_TYPE) {
      const ContainerType type = parse_container_type_value(value);
      if (registration) {
        registration->type = type;
      }
      if (style) {
        style->container_type = type;
      }
    } else if (prop_sym == PROP_CONTAINER_NAME) {
      const auto names = parse_container_name_value(value);
      if (registration) {
        registration->names = names;
      }
      if (style) {
        style->container_names = names;
      }
    }
  }

  void apply_property(const std::string &prop, const std::string &raw_value, ComputedStyle *style) {
    // CSS Variables (--xxx)
    if (prop.size() > 2 && prop[0] == '-' && prop[1] == '-') {
      style->variables[Symbol(prop)] = raw_value;
      return;
    }

    // Intern common property names as Symbols for fast comparison
    static const Symbol PROP_WIDTH("width");
    static const Symbol PROP_HEIGHT("height");
    static const Symbol PROP_ASPECT_RATIO("aspect-ratio");
    static const Symbol PROP_MIN_WIDTH("min-width");
    static const Symbol PROP_MAX_WIDTH("max-width");
    static const Symbol PROP_MIN_HEIGHT("min-height");
    static const Symbol PROP_MAX_HEIGHT("max-height");
    static const Symbol PROP_PADDING("padding");
    static const Symbol PROP_PADDING_TOP("padding-top");
    static const Symbol PROP_PADDING_RIGHT("padding-right");
    static const Symbol PROP_PADDING_BOTTOM("padding-bottom");
    static const Symbol PROP_PADDING_LEFT("padding-left");
    static const Symbol PROP_PADDING_INLINE("padding-inline");
    static const Symbol PROP_PADDING_INLINE_START("padding-inline-start");
    static const Symbol PROP_PADDING_INLINE_END("padding-inline-end");
    static const Symbol PROP_PADDING_BLOCK("padding-block");
    static const Symbol PROP_PADDING_BLOCK_START("padding-block-start");
    static const Symbol PROP_PADDING_BLOCK_END("padding-block-end");
    static const Symbol PROP_MARGIN("margin");
    static const Symbol PROP_MARGIN_TOP("margin-top");
    static const Symbol PROP_MARGIN_RIGHT("margin-right");
    static const Symbol PROP_MARGIN_BOTTOM("margin-bottom");
    static const Symbol PROP_MARGIN_LEFT("margin-left");
    static const Symbol PROP_MARGIN_INLINE("margin-inline");
    static const Symbol PROP_MARGIN_INLINE_START("margin-inline-start");
    static const Symbol PROP_MARGIN_INLINE_END("margin-inline-end");
    static const Symbol PROP_MARGIN_BLOCK("margin-block");
    static const Symbol PROP_MARGIN_BLOCK_START("margin-block-start");
    static const Symbol PROP_MARGIN_BLOCK_END("margin-block-end");
    static const Symbol PROP_SCROLL_PADDING("scroll-padding");
    static const Symbol PROP_SCROLL_PADDING_TOP("scroll-padding-top");
    static const Symbol PROP_SCROLL_PADDING_RIGHT("scroll-padding-right");
    static const Symbol PROP_SCROLL_PADDING_BOTTOM("scroll-padding-bottom");
    static const Symbol PROP_SCROLL_PADDING_LEFT("scroll-padding-left");
    static const Symbol PROP_SCROLL_PADDING_INLINE("scroll-padding-inline");
    static const Symbol PROP_SCROLL_PADDING_INLINE_START("scroll-padding-inline-start");
    static const Symbol PROP_SCROLL_PADDING_INLINE_END("scroll-padding-inline-end");
    static const Symbol PROP_SCROLL_PADDING_BLOCK("scroll-padding-block");
    static const Symbol PROP_SCROLL_PADDING_BLOCK_START("scroll-padding-block-start");
    static const Symbol PROP_SCROLL_PADDING_BLOCK_END("scroll-padding-block-end");
    static const Symbol PROP_SCROLL_MARGIN("scroll-margin");
    static const Symbol PROP_SCROLL_MARGIN_TOP("scroll-margin-top");
    static const Symbol PROP_SCROLL_MARGIN_RIGHT("scroll-margin-right");
    static const Symbol PROP_SCROLL_MARGIN_BOTTOM("scroll-margin-bottom");
    static const Symbol PROP_SCROLL_MARGIN_LEFT("scroll-margin-left");
    static const Symbol PROP_SCROLL_MARGIN_INLINE("scroll-margin-inline");
    static const Symbol PROP_SCROLL_MARGIN_INLINE_START("scroll-margin-inline-start");
    static const Symbol PROP_SCROLL_MARGIN_INLINE_END("scroll-margin-inline-end");
    static const Symbol PROP_SCROLL_MARGIN_BLOCK("scroll-margin-block");
    static const Symbol PROP_SCROLL_MARGIN_BLOCK_START("scroll-margin-block-start");
    static const Symbol PROP_SCROLL_MARGIN_BLOCK_END("scroll-margin-block-end");
    static const Symbol PROP_BORDER("border");
    static const Symbol PROP_BORDER_TOP("border-top");
    static const Symbol PROP_BORDER_RIGHT("border-right");
    static const Symbol PROP_BORDER_BOTTOM("border-bottom");
    static const Symbol PROP_BORDER_LEFT("border-left");
    static const Symbol PROP_BORDER_INLINE("border-inline");
    static const Symbol PROP_BORDER_INLINE_START("border-inline-start");
    static const Symbol PROP_BORDER_INLINE_END("border-inline-end");
    static const Symbol PROP_BORDER_BLOCK("border-block");
    static const Symbol PROP_BORDER_BLOCK_START("border-block-start");
    static const Symbol PROP_BORDER_BLOCK_END("border-block-end");
    static const Symbol PROP_BORDER_STYLE("border-style");
    static const Symbol PROP_BORDER_WIDTH("border-width");
    static const Symbol PROP_BORDER_TOP_WIDTH("border-top-width");
    static const Symbol PROP_BORDER_RIGHT_WIDTH("border-right-width");
    static const Symbol PROP_BORDER_BOTTOM_WIDTH("border-bottom-width");
    static const Symbol PROP_BORDER_LEFT_WIDTH("border-left-width");
    static const Symbol PROP_BORDER_TOP_STYLE("border-top-style");
    static const Symbol PROP_BORDER_RIGHT_STYLE("border-right-style");
    static const Symbol PROP_BORDER_BOTTOM_STYLE("border-bottom-style");
    static const Symbol PROP_BORDER_LEFT_STYLE("border-left-style");
    static const Symbol PROP_BORDER_TOP_COLOR("border-top-color");
    static const Symbol PROP_BORDER_RIGHT_COLOR("border-right-color");
    static const Symbol PROP_BORDER_BOTTOM_COLOR("border-bottom-color");
    static const Symbol PROP_BORDER_LEFT_COLOR("border-left-color");
    static const Symbol PROP_BORDER_RADIUS("border-radius");
    static const Symbol PROP_BORDER_TOP_LEFT_RADIUS("border-top-left-radius");
    static const Symbol PROP_BORDER_TOP_RIGHT_RADIUS("border-top-right-radius");
    static const Symbol PROP_BORDER_BOTTOM_RIGHT_RADIUS("border-bottom-right-radius");
    static const Symbol PROP_BORDER_BOTTOM_LEFT_RADIUS("border-bottom-left-radius");
    static const Symbol PROP_BORDER_START_START_RADIUS("border-start-start-radius");
    static const Symbol PROP_BORDER_START_END_RADIUS("border-start-end-radius");
    static const Symbol PROP_BORDER_END_END_RADIUS("border-end-end-radius");
    static const Symbol PROP_BORDER_END_START_RADIUS("border-end-start-radius");
    static const Symbol PROP_BOX_SIZING("box-sizing");
    static const Symbol PROP_DISPLAY("display");
    static const Symbol PROP_POSITION("position");
    static const Symbol PROP_INSET("inset");
    static const Symbol PROP_INSET_X("inset-x");
    static const Symbol PROP_INSET_Y("inset-y");
    static const Symbol PROP_INSET_INLINE("inset-inline");
    static const Symbol PROP_INSET_INLINE_START("inset-inline-start");
    static const Symbol PROP_INSET_INLINE_END("inset-inline-end");
    static const Symbol PROP_INSET_BLOCK("inset-block");
    static const Symbol PROP_INSET_BLOCK_START("inset-block-start");
    static const Symbol PROP_INSET_BLOCK_END("inset-block-end");
    static const Symbol PROP_TOP("top");
    static const Symbol PROP_RIGHT("right");
    static const Symbol PROP_BOTTOM("bottom");
    static const Symbol PROP_LEFT("left");
    static const Symbol PROP_Z_INDEX("z-index");
    static const Symbol PROP_FLEX_DIRECTION("flex-direction");
    static const Symbol PROP_JUSTIFY_CONTENT("justify-content");
    static const Symbol PROP_ALIGN_ITEMS("align-items");
    static const Symbol PROP_ALIGN_CONTENT("align-content");
    static const Symbol PROP_ALIGN_SELF("align-self");
    static const Symbol PROP_JUSTIFY_ITEMS("justify-items");
    static const Symbol PROP_JUSTIFY_SELF("justify-self");
    static const Symbol PROP_PLACE_CONTENT("place-content");
    static const Symbol PROP_PLACE_ITEMS("place-items");
    static const Symbol PROP_PLACE_SELF("place-self");
    static const Symbol PROP_GAP("gap");
    static const Symbol PROP_FLEX_GROW("flex-grow");
    static const Symbol PROP_FLEX_SHRINK("flex-shrink");
    static const Symbol PROP_FLEX_BASIS("flex-basis");
    static const Symbol PROP_FLEX_WRAP("flex-wrap");
    static const Symbol PROP_FLEX("flex");
    static const Symbol PROP_GRID_TEMPLATE_COLUMNS("grid-template-columns");
    static const Symbol PROP_GRID_TEMPLATE_ROWS("grid-template-rows");
    static const Symbol PROP_GRID_TEMPLATE_AREAS("grid-template-areas");
    static const Symbol PROP_GRID_AUTO_FLOW("grid-auto-flow");
    static const Symbol PROP_GRID_AUTO_COLUMNS("grid-auto-columns");
    static const Symbol PROP_GRID_AUTO_ROWS("grid-auto-rows");
    static const Symbol PROP_GRID_COLUMN("grid-column");
    static const Symbol PROP_GRID_ROW("grid-row");
    static const Symbol PROP_GRID_AREA("grid-area");
    static const Symbol PROP_ROW_GAP("row-gap");
    static const Symbol PROP_COLUMN_GAP("column-gap");
    static const Symbol PROP_FONT_SIZE("font-size");
    static const Symbol PROP_FONT_FAMILY("font-family");
    static const Symbol PROP_FONT_WEIGHT("font-weight");
    static const Symbol PROP_FONT_STYLE("font-style");
    static const Symbol PROP_DIRECTION("direction");
    static const Symbol PROP_UNICODE_BIDI("unicode-bidi");
    static const Symbol PROP_LINE_HEIGHT("line-height");
    static const Symbol PROP_TEXT_ALIGN("text-align");
    static const Symbol PROP_TEXT_ALIGN_LAST("text-align-last");
    static const Symbol PROP_TEXT_DECORATION("text-decoration");
    static const Symbol PROP_TEXT_DECORATION_LINE("text-decoration-line");
    static const Symbol PROP_TEXT_DECORATION_COLOR("text-decoration-color");
    static const Symbol PROP_TEXT_DECORATION_STYLE("text-decoration-style");
    static const Symbol PROP_TEXT_DECORATION_THICKNESS("text-decoration-thickness");
    static const Symbol PROP_TEXT_UNDERLINE_OFFSET("text-underline-offset");
    static const Symbol PROP_TEXT_TRANSFORM("text-transform");
    static const Symbol PROP_LETTER_SPACING("letter-spacing");
    static const Symbol PROP_WORD_SPACING("word-spacing");
    static const Symbol PROP_TEXT_INDENT("text-indent");
    static const Symbol PROP_TAB_SIZE("tab-size");
    static const Symbol PROP_TEXT_SHADOW("text-shadow");
    static const Symbol PROP_FONT_VARIANT_NUMERIC("font-variant-numeric");
    static const Symbol PROP_VERTICAL_ALIGN("vertical-align");
    static const Symbol PROP_WHITE_SPACE("white-space");
    static const Symbol PROP_TEXT_WRAP("text-wrap");
    static const Symbol PROP_TEXT_WRAP_MODE("text-wrap-mode");
    static const Symbol PROP_TEXT_OVERFLOW("text-overflow");
    static const Symbol PROP_OVERFLOW_WRAP("overflow-wrap");
    static const Symbol PROP_WORD_BREAK("word-break");
    static const Symbol PROP_MAX_LINES("max-lines");
    static const Symbol PROP_LINE_CLAMP("line-clamp");
    static const Symbol PROP_WEBKIT_LINE_CLAMP("-webkit-line-clamp");
    static const Symbol PROP_OBJECT_FIT("object-fit");
    static const Symbol PROP_OBJECT_POSITION("object-position");
    static const Symbol PROP_CARET_COLOR("caret-color");
    static const Symbol PROP_ACCENT_COLOR("accent-color");
    static const Symbol PROP_COLOR("color");
    static const Symbol PROP_BACKGROUND_COLOR("background-color");
    static const Symbol PROP_BACKGROUND_IMAGE("background-image");
    static const Symbol PROP_BACKGROUND_POSITION("background-position");
    static const Symbol PROP_BACKGROUND_POSITION_X("background-position-x");
    static const Symbol PROP_BACKGROUND_POSITION_Y("background-position-y");
    static const Symbol PROP_BACKGROUND_SIZE("background-size");
    static const Symbol PROP_BACKGROUND_REPEAT("background-repeat");
    static const Symbol PROP_BACKGROUND_CLIP("background-clip");
    static const Symbol PROP_BACKGROUND_ORIGIN("background-origin");
    static const Symbol PROP_BACKGROUND("background");
    static const Symbol PROP_CLIP_PATH("clip-path");
    static const Symbol PROP_FILTER("filter");
    static const Symbol PROP_BACKDROP_FILTER("backdrop-filter");
    static const Symbol PROP_WEBKIT_BACKDROP_FILTER("-webkit-backdrop-filter");
    static const Symbol PROP_CURSOR("cursor");
    static const Symbol PROP_APPEARANCE("appearance");
    static const Symbol PROP_WEBKIT_APPEARANCE("-webkit-appearance");
    static const Symbol PROP_USER_SELECT("user-select");
    static const Symbol PROP_WEBKIT_USER_SELECT("-webkit-user-select");
    static const Symbol PROP_TOUCH_ACTION("touch-action");
    static const Symbol PROP_COLOR_SCHEME("color-scheme");
    static const Symbol PROP_WEBKIT_COLOR_SCHEME("-webkit-color-scheme");
    static const Symbol PROP_BORDER_COLOR("border-color");
    static const Symbol PROP_OPACITY("opacity");
    static const Symbol PROP_MOTION_PROGRESS("motion-progress");
    static const Symbol PROP_VISIBILITY("visibility");
    static const Symbol PROP_POINTER_EVENTS("pointer-events");
    static const Symbol PROP_OVERFLOW("overflow");
    static const Symbol PROP_OVERFLOW_X("overflow-x");
    static const Symbol PROP_OVERFLOW_Y("overflow-y");
    static const Symbol PROP_SCROLLBAR_WIDTH("scrollbar-width");
    static const Symbol PROP_SCROLLBAR_COLOR("scrollbar-color");
    static const Symbol PROP_TRANSLATE("translate");
    static const Symbol PROP_SCALE("scale");
    static const Symbol PROP_ROTATE("rotate");
    static const Symbol PROP_TRANSFORM("transform");
    static const Symbol PROP_TRANSFORM_ORIGIN("transform-origin");
    static const Symbol PROP_BOX_SHADOW("box-shadow");
    static const Symbol PROP_OUTLINE("outline");
    static const Symbol PROP_OUTLINE_STYLE("outline-style");
    static const Symbol PROP_OUTLINE_WIDTH("outline-width");
    static const Symbol PROP_OUTLINE_COLOR("outline-color");
    static const Symbol PROP_OUTLINE_OFFSET("outline-offset");
    static const Symbol PROP_RING("ring");
    static const Symbol PROP_RING_WIDTH("ring-width");
    static const Symbol PROP_RING_COLOR("ring-color");
    static const Symbol PROP_RING_OFFSET("ring-offset");
    static const Symbol PROP_RING_OFFSET_COLOR("ring-offset-color");
    static const Symbol PROP_TRANSITION("transition");
    static const Symbol PROP_TRANSITION_PROPERTY("transition-property");
    static const Symbol PROP_TRANSITION_DURATION("transition-duration");
    static const Symbol PROP_TRANSITION_DELAY("transition-delay");
    static const Symbol PROP_TRANSITION_TIMING_FUNCTION("transition-timing-function");
    static const Symbol PROP_ANIMATION("animation");
    static const Symbol PROP_ANIMATION_NAME("animation-name");
    static const Symbol PROP_ANIMATION_DURATION("animation-duration");
    static const Symbol PROP_ANIMATION_DELAY("animation-delay");
    static const Symbol PROP_ANIMATION_TIMING_FUNCTION("animation-timing-function");
    static const Symbol PROP_ANIMATION_ITERATION_COUNT("animation-iteration-count");
    static const Symbol PROP_ANIMATION_FILL_MODE("animation-fill-mode");
    static const Symbol PROP_ANIMATION_DIRECTION("animation-direction");
    static const Symbol PROP_ANIMATION_PLAY_STATE("animation-play-state");
    static const Symbol PROP_CONTAINER_TYPE("container-type");
    static const Symbol PROP_CONTAINER_NAME("container-name");

    Symbol prop_sym(prop);

    // Resolve var() references
    std::string value = style->resolve_variable_value(raw_value);

    if (prop.rfind("--", 0) == 0) {
      style->variables[prop_sym] = value;
      return;
    }

    // Deferred values (including var()) follow the same domain as typed writes.
    if (prop_sym == PROP_MOTION_PROGRESS) {
      const auto parsed = detail::parse_css_number_literal(value);
      if (parsed.is_concrete() && parsed.value >= 0.f && parsed.value <= 1.f)
        style->motion_progress = parsed.value;
      return;
    }

    if (prop_sym == PROP_CONTAINER_TYPE || prop_sym == PROP_CONTAINER_NAME) {
      apply_container_property(prop_sym, value, style);
      return;
    }

    const auto apply_shared_text_property = [&]() -> bool {
      if (prop_sym == PROP_DIRECTION) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->direction = lowered == "rtl" ? Direction::Rtl : Direction::Ltr;
        return true;
      }
      if (prop_sym == PROP_UNICODE_BIDI) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "plaintext") {
          style->unicode_bidi = UnicodeBidi::Plaintext;
        } else if (lowered == "isolate") {
          style->unicode_bidi = UnicodeBidi::Isolate;
        } else {
          style->unicode_bidi = UnicodeBidi::Normal;
        }
        return true;
      }
      if (prop_sym == PROP_LINE_HEIGHT) {
        style->line_height = parse_line_height(value);
        return true;
      }
      if (prop_sym == PROP_TEXT_ALIGN) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "left") {
          style->text_align = TextAlign::Left;
          style->has_text_align = true;
        } else if (lowered == "center") {
          style->text_align = TextAlign::Center;
          style->has_text_align = true;
        } else if (lowered == "right") {
          style->text_align = TextAlign::Right;
          style->has_text_align = true;
        } else if (lowered == "justify") {
          style->text_align = TextAlign::Justify;
          style->has_text_align = true;
        } else if (lowered == "start") {
          style->text_align = TextAlign::Start;
          style->has_text_align = true;
        } else if (lowered == "end") {
          style->text_align = TextAlign::End;
          style->has_text_align = true;
        }
        return true;
      }
      if (prop_sym == PROP_TEXT_ALIGN_LAST) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "left") style->text_align_last = TextAlignLast::Left;
        else if (lowered == "center") style->text_align_last = TextAlignLast::Center;
        else if (lowered == "right") style->text_align_last = TextAlignLast::Right;
        else if (lowered == "justify") style->text_align_last = TextAlignLast::Justify;
        else if (lowered == "start") style->text_align_last = TextAlignLast::Start;
        else if (lowered == "end") style->text_align_last = TextAlignLast::End;
        else if (lowered == "auto" || lowered == "initial" || lowered == "unset")
          style->text_align_last = TextAlignLast::Auto;
        return true;
      }
      if (prop_sym == PROP_TEXT_DECORATION) {
        parse_text_decoration(value, style);
        return true;
      }
      if (prop_sym == PROP_TEXT_DECORATION_LINE) {
        assign_text_decoration_line(value, style);
        return true;
      }
      if (prop_sym == PROP_TEXT_DECORATION_COLOR) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "initial" || lowered == "unset" || lowered == "auto") {
          style->text_decoration.color.reset();
        } else if (lowered != "inherit") {
          style->text_decoration.color = parse_style_color(value, style);
        }
        return true;
      }
      if (prop_sym == PROP_TEXT_DECORATION_STYLE) {
        style->text_decoration.style =
            parse_text_decoration_style(to_lower_copy(trim_copy(value)));
        return true;
      }
      if (prop_sym == PROP_TEXT_DECORATION_THICKNESS) {
        style->text_decoration.thickness =
            parse_text_length(to_lower_copy(trim_copy(value)));
        return true;
      }
      if (prop_sym == PROP_TEXT_UNDERLINE_OFFSET) {
        style->text_decoration.underline_offset =
            parse_text_length(to_lower_copy(trim_copy(value)));
        return true;
      }
      if (prop_sym == PROP_TEXT_TRANSFORM) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "uppercase") {
          style->text_transform = TextTransform::Uppercase;
        } else if (lowered == "lowercase") {
          style->text_transform = TextTransform::Lowercase;
        } else if (lowered == "capitalize") {
          style->text_transform = TextTransform::Capitalize;
        } else {
          style->text_transform = TextTransform::None;
        }
        return true;
      }
      if (prop_sym == PROP_LETTER_SPACING) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->letter_spacing =
            lowered.empty() || lowered == "normal" ? 0.0f : parse_length(lowered);
        return true;
      }
      if (prop_sym == PROP_WORD_SPACING) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->word_spacing =
            lowered.empty() || lowered == "normal" ? 0.0f : parse_length(lowered);
        return true;
      }
      if (prop_sym == PROP_TEXT_INDENT) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->text_indent = lowered.empty() ? 0.0f : parse_length(lowered);
        return true;
      }
      if (prop_sym == PROP_TAB_SIZE) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->tab_size = lowered.empty() ? 8.0f : std::max(parse_length(lowered), 0.0f);
        return true;
      }
      if (prop_sym == PROP_FONT_VARIANT_NUMERIC) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->tabular_nums = lowered.find("tabular-nums") != std::string::npos;
        return true;
      }
      if (prop_sym == PROP_VERTICAL_ALIGN) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "top") style->vertical_align = VerticalAlign::Top;
        else if (lowered == "bottom") style->vertical_align = VerticalAlign::Bottom;
        else if (lowered == "middle" || lowered == "center")
          style->vertical_align = VerticalAlign::Middle;
        else if (lowered == "auto" || lowered == "baseline" ||
                 lowered == "initial" || lowered == "unset")
          style->vertical_align = VerticalAlign::Auto;
        return true;
      }
      if (prop_sym == PROP_WHITE_SPACE) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "nowrap") style->white_space = WhiteSpace::NoWrap;
        else if (lowered == "pre") style->white_space = WhiteSpace::Pre;
        else if (lowered == "pre-wrap") style->white_space = WhiteSpace::PreWrap;
        else if (lowered == "pre-line") style->white_space = WhiteSpace::PreLine;
        else if (lowered == "break-spaces") style->white_space = WhiteSpace::BreakSpaces;
        else style->white_space = WhiteSpace::Normal;
        return true;
      }
      if (prop_sym == PROP_TEXT_WRAP || prop_sym == PROP_TEXT_WRAP_MODE) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        style->text_wrap_mode =
            lowered == "nowrap" ? TextWrapMode::NoWrap : TextWrapMode::Wrap;
        return true;
      }
      if (prop_sym == PROP_TEXT_OVERFLOW) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "ellipsis") style->text_overflow = TextOverflow::Ellipsis;
        else if (lowered == "clip") style->text_overflow = TextOverflow::Clip;
        else style->text_overflow = TextOverflow::None;
        return true;
      }
      if (prop_sym == PROP_OVERFLOW_WRAP) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "break-word") style->overflow_wrap = OverflowWrap::BreakWord;
        else if (lowered == "anywhere") style->overflow_wrap = OverflowWrap::Anywhere;
        else style->overflow_wrap = OverflowWrap::Normal;
        return true;
      }
      if (prop_sym == PROP_WORD_BREAK) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "break-all") style->word_break = WordBreak::BreakAll;
        else if (lowered == "keep-all") style->word_break = WordBreak::KeepAll;
        else if (lowered == "break-word") style->word_break = WordBreak::BreakWord;
        else style->word_break = WordBreak::Normal;
        return true;
      }
      if (prop_sym == PROP_MAX_LINES || prop_sym == PROP_LINE_CLAMP ||
          prop_sym == PROP_WEBKIT_LINE_CLAMP) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered.empty() || lowered == "none" || lowered == "initial" ||
            lowered == "unset") {
          style->line_clamp = 0;
        } else {
          const int count = std::atoi(lowered.c_str());
          style->line_clamp = count > 0 ? count : 0;
        }
        return true;
      }
      return false;
    };

    const auto apply_bridge_visual_property = [&]() -> bool {
      if (prop_sym == PROP_OBJECT_FIT) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "cover") style->object_fit = ObjectFit::Cover;
        else if (lowered == "fill") style->object_fit = ObjectFit::Fill;
        else if (lowered == "none") style->object_fit = ObjectFit::None;
        else if (lowered == "scale-down") style->object_fit = ObjectFit::ScaleDown;
        else style->object_fit = ObjectFit::Contain;
        return true;
      }
      if (prop_sym == PROP_OBJECT_POSITION) {
        style->object_position = parse_object_position(value);
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_POSITION) {
        assign_background_layer_metadata(value, style, "position");
        style->background.position_x.clear();
        style->background.position_y.clear();
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_POSITION_X) {
        assign_background_position_axis_metadata(value, style, true);
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_POSITION_Y) {
        assign_background_position_axis_metadata(value, style, false);
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_SIZE) {
        assign_background_layer_metadata(value, style, "size");
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_REPEAT) {
        assign_background_layer_metadata(value, style, "repeat");
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_ORIGIN) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        const auto items = split_top_level_csv(lowered);
        bool valid = !items.empty();
        for (const auto& item : items) {
          if (!is_background_box_token(transition_trim_copy(item))) {
            valid = false;
            break;
          }
        }
        if (valid) {
          assign_background_layer_metadata(value, style, "origin");
        }
        return true;
      }
      if (prop_sym == PROP_BACKGROUND_CLIP) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        const auto items = split_top_level_csv(lowered);
        bool valid = !items.empty();
        for (const auto& item : items) {
          if (!is_background_box_token(transition_trim_copy(item))) {
            valid = false;
            break;
          }
        }
        if (valid) {
          assign_background_layer_metadata(value, style, "clip");
        }
        return true;
      }
      if (prop_sym == PROP_CARET_COLOR) {
        const auto keyword = to_lower_copy(trim_copy(value));
        if (keyword == "auto" || keyword == "initial")
          style->caret_color.reset();
        else if (keyword != "inherit" && keyword != "unset")
          style->caret_color = parse_style_color(value, style, style->text_color);
        return true;
      }
      if (prop_sym == PROP_ACCENT_COLOR) {
        const auto keyword = to_lower_copy(trim_copy(value));
        if (keyword == "auto" || keyword == "initial")
          style->accent_color.reset();
        else if (keyword != "inherit" && keyword != "unset")
          style->accent_color = parse_style_color(value, style, style->text_color);
        return true;
      }
      if (prop_sym == PROP_CLIP_PATH) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered.empty() || lowered == "none" || lowered == "initial" ||
            lowered == "unset") {
          style->clip_path.clear();
        } else {
          style->clip_path = lowered;
        }
        return true;
      }
      if (prop_sym == PROP_FILTER) {
        parse_filter_effect(value, style, style->filter_blur, true);
        return true;
      }
      if (prop_sym == PROP_BACKDROP_FILTER ||
          prop_sym == PROP_WEBKIT_BACKDROP_FILTER) {
        parse_filter_effect(value, style, style->backdrop_blur, false);
        return true;
      }
      if (prop_sym == PROP_CURSOR) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "initial" || lowered == "unset") style->cursor.clear();
        else if (lowered != "inherit") style->cursor = lowered;
        return true;
      }
      if (prop_sym == PROP_APPEARANCE ||
          prop_sym == PROP_WEBKIT_APPEARANCE) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "initial" || lowered == "unset") style->appearance.clear();
        else if (lowered != "inherit") style->appearance = lowered;
        return true;
      }
      if (prop_sym == PROP_USER_SELECT ||
          prop_sym == PROP_WEBKIT_USER_SELECT) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "initial" || lowered == "unset") style->user_select.clear();
        else if (lowered != "inherit") style->user_select = lowered;
        return true;
      }
      if (prop_sym == PROP_TOUCH_ACTION) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "initial" || lowered == "unset") style->touch_action.clear();
        else if (lowered != "inherit") style->touch_action = lowered;
        return true;
      }
      if (prop_sym == PROP_COLOR_SCHEME ||
          prop_sym == PROP_WEBKIT_COLOR_SCHEME) {
        const std::string lowered = to_lower_copy(trim_copy(value));
        if (lowered == "initial" || lowered == "unset") style->color_scheme.clear();
        else if (lowered != "inherit") style->color_scheme = lowered;
        return true;
      }
      return false;
    };
    const auto apply_logical_pair = [&](const std::string& raw,
                                        float& start_value,
                                        float& end_value,
                                        auto&& parser) {
      const auto values = split_css_tokens(raw);
      if (values.empty()) {
        return;
      }
      start_value = parser(values[0]);
      end_value = parser(values.size() > 1 ? values[1] : values[0]);
    };
    const auto inline_start_side = [&]() -> int {
      return style->direction == Direction::Rtl ? 1 : 3;
    };
    const auto inline_end_side = [&]() -> int {
      return style->direction == Direction::Rtl ? 3 : 1;
    };
    const auto start_start_radius_index = [&]() -> int {
      return style->direction == Direction::Rtl ? 1 : 0;
    };
    const auto start_end_radius_index = [&]() -> int {
      return style->direction == Direction::Rtl ? 0 : 1;
    };
    const auto end_end_radius_index = [&]() -> int {
      return style->direction == Direction::Rtl ? 3 : 2;
    };
    const auto end_start_radius_index = [&]() -> int {
      return style->direction == Direction::Rtl ? 2 : 3;
    };
    const auto assign_scroll_edges = [&](const std::string& raw,
                                         std::string out[4]) {
      const auto values = split_css_tokens(raw);
      if (values.empty()) {
        return;
      }
      if (values.size() == 1) {
        out[0] = out[1] = out[2] = out[3] = values[0];
      } else if (values.size() == 2) {
        out[0] = out[2] = values[0];
        out[1] = out[3] = values[1];
      } else if (values.size() == 3) {
        out[0] = values[0];
        out[1] = out[3] = values[1];
        out[2] = values[2];
      } else {
        out[0] = values[0];
        out[1] = values[1];
        out[2] = values[2];
        out[3] = values[3];
      }
    };
    const auto assign_scroll_logical_pair = [&](const std::string& raw,
                                                std::string& start_side,
                                                std::string& end_side) {
      const auto values = split_css_tokens(raw);
      if (values.empty()) {
        return;
      }
      start_side = values[0];
      end_side = values.size() > 1 ? values[1] : values[0];
    };
    const auto apply_scroll_reveal_property = [&]() -> bool {
      if (prop_sym == PROP_SCROLL_PADDING) {
        assign_scroll_edges(value, style->scroll_padding);
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_TOP) {
        style->scroll_padding[0] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_RIGHT) {
        style->scroll_padding[1] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_BOTTOM) {
        style->scroll_padding[2] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_LEFT) {
        style->scroll_padding[3] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_INLINE) {
        assign_scroll_logical_pair(value, style->scroll_padding[inline_start_side()],
                                   style->scroll_padding[inline_end_side()]);
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_INLINE_START) {
        style->scroll_padding[inline_start_side()] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_INLINE_END) {
        style->scroll_padding[inline_end_side()] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_BLOCK) {
        assign_scroll_logical_pair(value, style->scroll_padding[0],
                                   style->scroll_padding[2]);
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_BLOCK_START) {
        style->scroll_padding[0] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_PADDING_BLOCK_END) {
        style->scroll_padding[2] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN) {
        assign_scroll_edges(value, style->scroll_margin);
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_TOP) {
        style->scroll_margin[0] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_RIGHT) {
        style->scroll_margin[1] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_BOTTOM) {
        style->scroll_margin[2] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_LEFT) {
        style->scroll_margin[3] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_INLINE) {
        assign_scroll_logical_pair(value, style->scroll_margin[inline_start_side()],
                                   style->scroll_margin[inline_end_side()]);
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_INLINE_START) {
        style->scroll_margin[inline_start_side()] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_INLINE_END) {
        style->scroll_margin[inline_end_side()] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_BLOCK) {
        assign_scroll_logical_pair(value, style->scroll_margin[0],
                                   style->scroll_margin[2]);
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_BLOCK_START) {
        style->scroll_margin[0] = value;
        return true;
      }
      if (prop_sym == PROP_SCROLL_MARGIN_BLOCK_END) {
        style->scroll_margin[2] = value;
        return true;
      }
      return false;
    };

    if (apply_shared_text_property() || apply_bridge_visual_property() ||
        apply_scroll_reveal_property()) {
      return;
    }

    if (apply_logical_size_property(prop, value, style) ||
        apply_logical_border_property(prop, value, style)) {
      return;
    }

    // Box Model
    if (prop_sym == PROP_WIDTH) {
      assign_size(value, style->width_size, style->width,
                  style->width_is_percent);
    } else if (prop_sym == PROP_HEIGHT) {
      assign_size(value, style->height_size, style->height,
                  style->height_is_percent);
    } else if (prop_sym == PROP_ASPECT_RATIO) {
      assign_aspect_ratio(value, style->layout);
    } else if (prop_sym == PROP_MIN_WIDTH) {
      assign_constraint_size(value, style->layout.min_width);
    } else if (prop_sym == PROP_MAX_WIDTH) {
      assign_constraint_size(value, style->layout.max_width);
    } else if (prop_sym == PROP_MIN_HEIGHT) {
      assign_constraint_size(value, style->layout.min_height);
    } else if (prop_sym == PROP_MAX_HEIGHT) {
      assign_constraint_size(value, style->layout.max_height);
    }
    else if (prop_sym == PROP_PADDING)
      parse_box_values(value, style->padding);
    else if (prop_sym == PROP_PADDING_TOP)
      style->padding[0] = parse_length(value);
    else if (prop_sym == PROP_PADDING_RIGHT)
      style->padding[1] = parse_length(value);
    else if (prop_sym == PROP_PADDING_BOTTOM)
      style->padding[2] = parse_length(value);
    else if (prop_sym == PROP_PADDING_LEFT)
      style->padding[3] = parse_length(value);
    else if (prop_sym == PROP_PADDING_INLINE)
      apply_logical_pair(value, style->padding[inline_start_side()],
                         style->padding[inline_end_side()],
                         [this](const std::string& token) { return parse_length(token); });
    else if (prop_sym == PROP_PADDING_INLINE_START)
      style->padding[inline_start_side()] = parse_length(value);
    else if (prop_sym == PROP_PADDING_INLINE_END)
      style->padding[inline_end_side()] = parse_length(value);
    else if (prop_sym == PROP_PADDING_BLOCK)
      apply_logical_pair(value, style->padding[0], style->padding[2],
                         [this](const std::string& token) { return parse_length(token); });
    else if (prop_sym == PROP_PADDING_BLOCK_START)
      style->padding[0] = parse_length(value);
    else if (prop_sym == PROP_PADDING_BLOCK_END)
      style->padding[2] = parse_length(value);
    else if (prop_sym == PROP_MARGIN)
      parse_box_values(value, style->margin);
    else if (prop_sym == PROP_MARGIN_TOP)
      style->margin[0] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_RIGHT)
      style->margin[1] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_BOTTOM)
      style->margin[2] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_LEFT)
      style->margin[3] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_INLINE)
      apply_logical_pair(value, style->margin[inline_start_side()],
                         style->margin[inline_end_side()],
                         [this](const std::string& token) { return parse_length(token); });
    else if (prop_sym == PROP_MARGIN_INLINE_START)
      style->margin[inline_start_side()] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_INLINE_END)
      style->margin[inline_end_side()] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_BLOCK)
      apply_logical_pair(value, style->margin[0], style->margin[2],
                         [this](const std::string& token) { return parse_length(token); });
    else if (prop_sym == PROP_MARGIN_BLOCK_START)
      style->margin[0] = parse_length(value);
    else if (prop_sym == PROP_MARGIN_BLOCK_END)
      style->margin[2] = parse_length(value);
    else if (prop_sym == PROP_BORDER)
      parse_border_shorthand(value, style);
    else if (prop_sym == PROP_BORDER_TOP)
      parse_border_shorthand(value, style, 0);
    else if (prop_sym == PROP_BORDER_RIGHT)
      parse_border_shorthand(value, style, 1);
    else if (prop_sym == PROP_BORDER_BOTTOM)
      parse_border_shorthand(value, style, 2);
    else if (prop_sym == PROP_BORDER_LEFT)
      parse_border_shorthand(value, style, 3);
    else if (prop_sym == PROP_BORDER_INLINE)
      apply_border_to_sides({inline_start_side(), inline_end_side()}, [&](int side) {
        parse_border_shorthand(value, style, side);
      });
    else if (prop_sym == PROP_BORDER_INLINE_START)
      parse_border_shorthand(value, style, inline_start_side());
    else if (prop_sym == PROP_BORDER_INLINE_END)
      parse_border_shorthand(value, style, inline_end_side());
    else if (prop_sym == PROP_BORDER_BLOCK)
      apply_border_to_sides({0, 2}, [&](int side) {
        parse_border_shorthand(value, style, side);
      });
    else if (prop_sym == PROP_BORDER_BLOCK_START)
      parse_border_shorthand(value, style, 0);
    else if (prop_sym == PROP_BORDER_BLOCK_END)
      parse_border_shorthand(value, style, 2);
    else if (prop_sym == PROP_BORDER_STYLE)
      parse_border_style(value, style);
    else if (prop_sym == PROP_BORDER_WIDTH)
      parse_border_width_values(value, style->border_width);
    else if (prop_sym == PROP_BORDER_TOP_WIDTH)
      set_border_width_for_side(style->border_width, 0,
                                parse_border_width_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_RIGHT_WIDTH)
      set_border_width_for_side(style->border_width, 1,
                                parse_border_width_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_BOTTOM_WIDTH)
      set_border_width_for_side(style->border_width, 2,
                                parse_border_width_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_LEFT_WIDTH)
      set_border_width_for_side(style->border_width, 3,
                                parse_border_width_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_TOP_STYLE)
      set_border_style_for_side(style->border_style, 0,
                                parse_border_style_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_RIGHT_STYLE)
      set_border_style_for_side(style->border_style, 1,
                                parse_border_style_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_BOTTOM_STYLE)
      set_border_style_for_side(style->border_style, 2,
                                parse_border_style_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_LEFT_STYLE)
      set_border_style_for_side(style->border_style, 3,
                                parse_border_style_token(to_lower_copy(trim_copy(value))));
    else if (prop_sym == PROP_BORDER_TOP_COLOR ||
             prop_sym == PROP_BORDER_RIGHT_COLOR ||
             prop_sym == PROP_BORDER_BOTTOM_COLOR ||
             prop_sym == PROP_BORDER_LEFT_COLOR) {
      int side = 0;
      if (prop_sym == PROP_BORDER_RIGHT_COLOR) {
        side = 1;
      } else if (prop_sym == PROP_BORDER_BOTTOM_COLOR) {
        side = 2;
      } else if (prop_sym == PROP_BORDER_LEFT_COLOR) {
        side = 3;
      }
      set_border_color_for_side(
          style, side, parse_style_color(value, style, style->border_color));
    }
    else if (prop_sym == PROP_BORDER_RADIUS)
      parse_box_values(value, style->border_radius);
    else if (prop_sym == PROP_BORDER_TOP_LEFT_RADIUS)
      style->border_radius[0] = parse_length(value);
    else if (prop_sym == PROP_BORDER_TOP_RIGHT_RADIUS)
      style->border_radius[1] = parse_length(value);
    else if (prop_sym == PROP_BORDER_BOTTOM_RIGHT_RADIUS)
      style->border_radius[2] = parse_length(value);
    else if (prop_sym == PROP_BORDER_BOTTOM_LEFT_RADIUS)
      style->border_radius[3] = parse_length(value);
    else if (prop_sym == PROP_BORDER_START_START_RADIUS)
      style->border_radius[start_start_radius_index()] = parse_length(value);
    else if (prop_sym == PROP_BORDER_START_END_RADIUS)
      style->border_radius[start_end_radius_index()] = parse_length(value);
    else if (prop_sym == PROP_BORDER_END_END_RADIUS)
      style->border_radius[end_end_radius_index()] = parse_length(value);
    else if (prop_sym == PROP_BORDER_END_START_RADIUS)
      style->border_radius[end_start_radius_index()] = parse_length(value);
    else if (prop_sym == PROP_BOX_SIZING) {
      if (value == "border-box")
        style->box_sizing = BoxSizing::BorderBox;
      else
        style->box_sizing = BoxSizing::ContentBox;
    }

    // Display & Position
    else if (prop_sym == PROP_DISPLAY) {
      if (value == "none")
        style->display = Display::None;
      else if (value == "block")
        style->display = Display::Block;
      else if (value == "inline-block")
        style->display = Display::Block;
      else if (value == "inline")
        style->display = Display::Inline;
      else if (value == "inline-flex")
        style->display = Display::Flex;
      else if (value == "flex")
        style->display = Display::Flex;
      else if (value == "inline-grid")
        style->display = Display::Grid;
      else if (value == "grid")
        style->display = Display::Grid;
    } else if (prop_sym == PROP_POSITION) {
      if (value == "static")
        style->position = Position::Static;
      else if (value == "relative")
        style->position = Position::Relative;
      else if (value == "absolute")
        style->position = Position::Absolute;
      else if (value == "fixed")
        style->position = Position::Fixed;
      else if (value == "sticky")
        style->position = Position::Sticky;
    } else if (prop_sym == PROP_INSET) {
      const auto values = split_css_tokens(value);
      if (values.size() == 1) {
        const float inset = parse_position_offset(values[0]);
        style->top = inset;
        style->right = inset;
        style->bottom = inset;
        style->left = inset;
      } else if (values.size() == 2) {
        style->top = parse_position_offset(values[0]);
        style->bottom = style->top;
        style->right = parse_position_offset(values[1]);
        style->left = style->right;
      } else if (values.size() == 3) {
        style->top = parse_position_offset(values[0]);
        style->right = parse_position_offset(values[1]);
        style->left = style->right;
        style->bottom = parse_position_offset(values[2]);
      } else if (values.size() >= 4) {
        style->top = parse_position_offset(values[0]);
        style->right = parse_position_offset(values[1]);
        style->bottom = parse_position_offset(values[2]);
        style->left = parse_position_offset(values[3]);
      }
    } else if (prop_sym == PROP_INSET_X) {
      const auto values = split_css_tokens(value);
      if (values.size() == 1) {
        const float inset = parse_position_offset(values[0]);
        style->left = inset;
        style->right = inset;
      } else if (values.size() >= 2) {
        style->left = parse_position_offset(values[0]);
        style->right = parse_position_offset(values[1]);
      }
    } else if (prop_sym == PROP_INSET_Y) {
      const auto values = split_css_tokens(value);
      if (values.size() == 1) {
        const float inset = parse_position_offset(values[0]);
        style->top = inset;
        style->bottom = inset;
      } else if (values.size() >= 2) {
        style->top = parse_position_offset(values[0]);
        style->bottom = parse_position_offset(values[1]);
      }
    } else if (prop_sym == PROP_INSET_INLINE) {
      apply_logical_pair(value,
                         style->direction == Direction::Rtl ? style->right : style->left,
                         style->direction == Direction::Rtl ? style->left : style->right,
                         [this](const std::string& token) {
                           return parse_position_offset(token);
                         });
    } else if (prop_sym == PROP_INSET_INLINE_START) {
      if (style->direction == Direction::Rtl)
        style->right = parse_position_offset(value);
      else
        style->left = parse_position_offset(value);
    } else if (prop_sym == PROP_INSET_INLINE_END) {
      if (style->direction == Direction::Rtl)
        style->left = parse_position_offset(value);
      else
        style->right = parse_position_offset(value);
    } else if (prop_sym == PROP_INSET_BLOCK) {
      apply_logical_pair(value, style->top, style->bottom,
                         [this](const std::string& token) {
                           return parse_position_offset(token);
                         });
    } else if (prop_sym == PROP_INSET_BLOCK_START) {
      style->top = parse_position_offset(value);
    } else if (prop_sym == PROP_INSET_BLOCK_END) {
      style->bottom = parse_position_offset(value);
    } else if (prop_sym == PROP_TOP)
      style->top = parse_position_offset(value);
    else if (prop_sym == PROP_RIGHT)
      style->right = parse_position_offset(value);
    else if (prop_sym == PROP_BOTTOM)
      style->bottom = parse_position_offset(value);
    else if (prop_sym == PROP_LEFT)
      style->left = parse_position_offset(value);
    else if (prop_sym == PROP_Z_INDEX)
      style->z_index = std::stoi(value);

    // Flexbox
    else if (prop_sym == PROP_FLEX_DIRECTION) {
      if (value == "row")
        style->flex_direction = FlexDirection::Row;
      else if (value == "row-reverse")
        style->flex_direction = FlexDirection::RowReverse;
      else if (value == "column")
        style->flex_direction = FlexDirection::Column;
      else if (value == "column-reverse")
        style->flex_direction = FlexDirection::ColumnReverse;
    } else if (prop_sym == PROP_JUSTIFY_CONTENT) {
      assign_content_alignment(value, style->justify_content);
    } else if (prop_sym == PROP_ALIGN_ITEMS) {
      assign_items_alignment(value, style->align_items);
    } else if (prop_sym == PROP_ALIGN_CONTENT) {
      assign_content_alignment(value, style->layout.align_content);
    } else if (prop_sym == PROP_ALIGN_SELF) {
      assign_self_alignment(value, style->layout.has_align_self,
                            style->layout.align_self);
    } else if (prop_sym == PROP_JUSTIFY_ITEMS) {
      assign_items_alignment(value, style->layout.justify_items);
    } else if (prop_sym == PROP_JUSTIFY_SELF) {
      assign_self_alignment(value, style->layout.has_justify_self,
                            style->layout.justify_self);
    } else if (prop_sym == PROP_PLACE_CONTENT) {
      auto parts = split_css_tokens(value);
      if (!parts.empty()) {
        assign_content_alignment(parts[0], style->layout.align_content);
        const std::string justify_value =
            parts.size() > 1 ? parts[1] : parts[0];
        assign_content_alignment(justify_value, style->justify_content);
      }
    } else if (prop_sym == PROP_PLACE_ITEMS) {
      auto parts = split_css_tokens(value);
      if (!parts.empty()) {
        const std::string align_value = parts[0];
        assign_items_alignment(align_value, style->align_items);
        assign_items_alignment(parts.size() > 1 ? parts[1] : align_value,
                               style->layout.justify_items);
      }
    } else if (prop_sym == PROP_PLACE_SELF) {
      auto parts = split_css_tokens(value);
      if (!parts.empty()) {
        assign_self_alignment(parts[0], style->layout.has_align_self,
                              style->layout.align_self);
        assign_self_alignment(parts.size() > 1 ? parts[1] : parts[0],
                              style->layout.has_justify_self,
                              style->layout.justify_self);
      }
    } else if (prop_sym == PROP_GAP)
      style->gap = parse_length(value);
    else if (prop_sym == PROP_FLEX_GROW) {
      assign_flex_grow(value, style->layout);
    } else if (prop_sym == PROP_FLEX_SHRINK) {
      assign_flex_shrink(value, style->layout);
    } else if (prop_sym == PROP_FLEX_BASIS) {
      assign_flex_basis(value, style->layout);
    } else if (prop_sym == PROP_FLEX_WRAP) {
      style->layout.has_flex_wrap = true;
      style->layout.flex_wrap =
          to_lower_copy(trim_copy(value)) == "wrap" ? FlexWrap::Wrap : FlexWrap::NoWrap;
    } else if (prop_sym == PROP_GRID_TEMPLATE_COLUMNS)
      style->layout.grid_template_columns = trim_copy(value);
    else if (prop_sym == PROP_GRID_TEMPLATE_ROWS)
      style->layout.grid_template_rows = trim_copy(value);
    else if (prop_sym == PROP_GRID_TEMPLATE_AREAS)
      style->layout.grid_template_areas = trim_copy(value);
    else if (prop_sym == PROP_GRID_AUTO_FLOW) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      const bool column = lowered.find("column") != std::string::npos;
      const bool dense = lowered.find("dense") != std::string::npos;
      if (column && dense) {
        style->layout.grid_auto_flow = GridAutoFlow::ColumnDense;
      } else if (column) {
        style->layout.grid_auto_flow = GridAutoFlow::Column;
      } else if (dense) {
        style->layout.grid_auto_flow = GridAutoFlow::RowDense;
      } else {
        style->layout.grid_auto_flow = GridAutoFlow::Row;
      }
    } else if (prop_sym == PROP_GRID_AUTO_COLUMNS)
      style->layout.grid_auto_columns = trim_copy(value);
    else if (prop_sym == PROP_GRID_AUTO_ROWS)
      style->layout.grid_auto_rows = trim_copy(value);
    else if (prop_sym == PROP_GRID_COLUMN)
      style->layout.grid_column = trim_copy(value);
    else if (prop_sym == PROP_GRID_ROW)
      style->layout.grid_row = trim_copy(value);
    else if (prop_sym == PROP_GRID_AREA)
      style->layout.grid_area = trim_copy(value);
    else if (prop_sym == PROP_ROW_GAP) {
      assign_constraint_size(value, style->layout.row_gap);
    } else if (prop_sym == PROP_COLUMN_GAP) {
      assign_constraint_size(value, style->layout.column_gap);
    } else if (prop_sym == PROP_FLEX) {
      // Shorthand: flex: <grow> [<shrink>] [<basis>]
      // Common cases: flex: 1, flex: 1 1 0, flex: none, flex: auto
      if (value == "none") {
        style->layout.has_flex_grow = true;
        style->layout.flex_grow = 0.0f;
        style->layout.has_flex_shrink = true;
        style->layout.flex_shrink = 0.0f;
      } else if (value == "auto") {
        style->layout.has_flex_grow = true;
        style->layout.flex_grow = 1.0f;
        style->layout.has_flex_shrink = true;
        style->layout.flex_shrink = 1.0f;
      } else {
        std::istringstream ss(value);
        std::string grow, shrink, basis;
        ss >> grow;
        if (ss >> shrink) {
          ss >> basis;
        }
        assign_flex_grow(grow, style->layout);
        if (!shrink.empty()) {
          assign_flex_shrink(shrink, style->layout);
        } else {
          style->layout.has_flex_shrink = true;
          style->layout.flex_shrink = 1.0f;
          style->layout.has_flex_basis = true;
          style->layout.flex_basis_auto = false;
          style->layout.flex_basis = 0.0f;
        }
        if (!basis.empty()) {
          assign_flex_basis(basis, style->layout);
        }
      }
    }

    // Typography
    if (prop_sym == PROP_FONT_SIZE)
      style->font_size = parse_font_size_value(value, style->font_size);
    else if (prop_sym == PROP_FONT_FAMILY)
      style->font_family = parse_font_family_value(value);
    else if (prop_sym == PROP_FONT_WEIGHT) {
      style->font_weight = parse_font_weight_value(value, style->font_weight);
    } else if (prop_sym == PROP_FONT_STYLE) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      if (lowered == "normal")
        style->font_style = FontStyle::Normal;
      else if (lowered == "italic")
        style->font_style = FontStyle::Italic;
      else if (lowered == "oblique" || lowered.rfind("oblique ", 0) == 0)
        style->font_style = FontStyle::Oblique;
    }

    // Colors
    if (prop_sym == PROP_COLOR)
      style->text_color = parse_style_color(value, style, style->text_color);
    else if (prop_sym == PROP_BACKGROUND_COLOR || prop_sym == PROP_BACKGROUND ||
             prop_sym == PROP_BACKGROUND_IMAGE) {
      if (prop_sym == PROP_BACKGROUND &&
          parse_background_shorthand(value, style)) {
        // Parsed shorthand image/color/position/size/repeat.
      } else if ((prop_sym == PROP_BACKGROUND || prop_sym == PROP_BACKGROUND_IMAGE) &&
                 parse_background_image_layers(value, style)) {
        // Parsed multi-layer gradient background-image list.
      } else if ((prop_sym == PROP_BACKGROUND || prop_sym == PROP_BACKGROUND_IMAGE) &&
                 (parse_linear_gradient(value, style) ||
                  parse_radial_gradient(value, style))) {
        if (style->background_layers.empty()) {
          BackgroundImageLayer layer;
          layer.has_gradient = style->has_gradient;
          layer.gradient = style->gradient;
          layer.gradient_type = style->background.gradient_type;
          layer.radial_position = style->background.radial_position;
          layer.radial_size = style->background.radial_size;
          layer.position = style->background.position;
          layer.size = style->background.size;
          layer.repeat = style->background.repeat;
          layer.origin = style->background.origin;
          layer.clip = style->background.clip;
          style->background_layers = {layer};
        } else {
          sync_primary_background_layer(style);
        }
        // Keep any previously resolved background color as a fallback.
      } else if (prop_sym == PROP_BACKGROUND_IMAGE) {
        if (to_lower_copy(trim_copy(value)) == "none") {
          clear_background_gradient_metadata(style);
          sync_primary_background_layer(style);
        }
      } else if (value.find("gradient") == std::string::npos) {
        if (prop_sym == PROP_BACKGROUND) {
          clear_background_gradient_metadata(style);
          sync_primary_background_layer(style);
        }
        style->background_color =
            parse_style_color(value, style, style->background_color);
      }
    } else if (prop_sym == PROP_BORDER_COLOR)
      parse_border_color_list(value, style);
    else if (prop_sym == PROP_OUTLINE_COLOR)
      style->outline_color = parse_style_color(value, style, style->outline_color);
    else if (prop_sym == PROP_RING_COLOR)
      style->ring_color = parse_style_color(value, style, style->ring_color);
    else if (prop_sym == PROP_RING_OFFSET_COLOR)
      style->ring_offset_color =
          parse_style_color(value, style, style->ring_offset_color);

    // Visibility & Overflow
    if (prop_sym == PROP_OPACITY) {
      const auto parsed = detail::parse_css_number_literal(value);
      if (parsed.is_concrete()) {
        style->opacity = parsed.value;
      }
    } else if (prop_sym == PROP_VISIBILITY) {
      if (value == "visible")
        style->visibility = Visibility::Visible;
      else if (value == "hidden")
        style->visibility = Visibility::Hidden;
      else if (value == "collapse")
        style->visibility = Visibility::Collapse;
    } else if (prop_sym == PROP_POINTER_EVENTS) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      if (lowered == "none") {
        style->pointer_events = PointerEvents::None;
      } else if (!lowered.empty()) {
        style->pointer_events = PointerEvents::Auto;
      }
    } else if (prop_sym == PROP_OVERFLOW) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      Overflow ov = Overflow::Visible;
      if (lowered == "hidden" || lowered == "clip")
        ov = Overflow::Hidden;
      else if (lowered == "scroll")
        ov = Overflow::Scroll;
      else if (lowered == "auto")
        ov = Overflow::Auto;
      style->overflow_x = style->overflow_y = ov;
    } else if (prop_sym == PROP_OVERFLOW_X) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      if (lowered == "hidden" || lowered == "clip")
        style->overflow_x = Overflow::Hidden;
      else if (lowered == "scroll")
        style->overflow_x = Overflow::Scroll;
      else if (lowered == "auto")
        style->overflow_x = Overflow::Auto;
      else
        style->overflow_x = Overflow::Visible;
    } else if (prop_sym == PROP_OVERFLOW_Y) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      if (lowered == "hidden" || lowered == "clip")
        style->overflow_y = Overflow::Hidden;
      else if (lowered == "scroll")
        style->overflow_y = Overflow::Scroll;
      else if (lowered == "auto")
        style->overflow_y = Overflow::Auto;
      else
        style->overflow_y = Overflow::Visible;
    } else if (prop_sym == PROP_SCROLLBAR_WIDTH) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      if (lowered.empty() || lowered == "initial" || lowered == "unset") {
        style->scrollbar_width.reset();
      } else if (lowered == "auto") {
        style->scrollbar_width = 8.0f;
      } else if (lowered == "thin") {
        style->scrollbar_width = 6.0f;
      } else if (lowered == "none") {
        style->scrollbar_width = 0.0f;
      } else {
        style->scrollbar_width = std::max(0.0f, parse_length(lowered));
      }
    } else if (prop_sym == PROP_SCROLLBAR_COLOR) {
      const std::string lowered = to_lower_copy(trim_copy(value));
      if (lowered == "auto" || lowered == "initial" || lowered == "unset") {
        style->scrollbar_thumb_color.reset();
        style->scrollbar_track_color.reset();
        return;
      }
      if (lowered == "inherit") {
        return;
      }

      const auto parts = split_css_tokens(value);
      if (!parts.empty()) {
        style->scrollbar_thumb_color =
            parse_style_color(parts[0], style, style->text_color);
      }
      if (parts.size() > 1) {
        style->scrollbar_track_color =
            parse_style_color(parts[1], style, style->background_color);
      }
    }

    // Transform
    if (prop_sym == PROP_TRANSLATE) {
      parse_individual_translate(value, style);
    } else if (prop_sym == PROP_SCALE) {
      parse_individual_scale(value, style);
    } else if (prop_sym == PROP_ROTATE) {
      parse_individual_rotate(value, style);
    } else if (prop_sym == PROP_TRANSFORM) {
      parse_transform(value, style);
    } else if (prop_sym == PROP_TRANSFORM_ORIGIN) {
      parse_transform_origin(value, style);
    }

    // Effects
    if (prop_sym == PROP_BOX_SHADOW)
      parse_box_shadow(value, style);
    else if (prop_sym == PROP_TEXT_SHADOW)
      parse_text_shadow(value, style);
    else if (prop_sym == PROP_OUTLINE)
      parse_outline(value, style);
    else if (prop_sym == PROP_OUTLINE_STYLE)
      parse_outline_style(value, style);
    else if (prop_sym == PROP_OUTLINE_WIDTH)
      style->outline_width =
          parse_border_width_token(to_lower_copy(trim_copy(value)));
    else if (prop_sym == PROP_OUTLINE_OFFSET)
      style->outline_offset = parse_length(value);
    else if (prop_sym == PROP_RING)
      parse_ring(value, style);
    else if (prop_sym == PROP_RING_WIDTH)
      style->ring_width = parse_length(value);
    else if (prop_sym == PROP_RING_OFFSET)
      style->ring_offset = parse_length(value);
    else if (prop_sym == PROP_TRANSITION) {
      style->transition = value;
      style->transition_longhands.clear();
    } else if (prop_sym == PROP_TRANSITION_PROPERTY) {
      style->transition_longhands.has_property = true;
      style->transition_longhands.property = value;
      style->transition = rebuild_transition_shorthand(style);
    } else if (prop_sym == PROP_TRANSITION_DURATION) {
      style->transition_longhands.has_duration = true;
      style->transition_longhands.duration = value;
      style->transition = rebuild_transition_shorthand(style);
    } else if (prop_sym == PROP_TRANSITION_DELAY) {
      style->transition_longhands.has_delay = true;
      style->transition_longhands.delay = value;
      style->transition = rebuild_transition_shorthand(style);
    } else if (prop_sym == PROP_TRANSITION_TIMING_FUNCTION) {
      style->transition_longhands.has_timing_function = true;
      style->transition_longhands.timing_function = value;
      style->transition = rebuild_transition_shorthand(style);
    } else if (prop_sym == PROP_ANIMATION) {
      parse_animation_shorthand(value, style);
    } else if (prop_sym == PROP_ANIMATION_NAME) {
      style->animation_name = value == "none" ? "" : value;
      apply_animation_longhand_list(
          style, value, [](AnimationStyleEntry& animation, const std::string& item) {
            animation.name = to_lower_copy(item) == "none" ? "" : item;
          });
    } else if (prop_sym == PROP_ANIMATION_DURATION) {
      style->animation_duration_ms = parse_time_ms(value);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            animation.duration_ms = parse_time_ms(item);
          });
    } else if (prop_sym == PROP_ANIMATION_DELAY) {
      style->animation_delay_ms = parse_time_ms(value);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            animation.delay_ms = parse_time_ms(item);
          });
    } else if (prop_sym == PROP_ANIMATION_TIMING_FUNCTION) {
      style->animation_timing = parse_easing_type(value);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            animation.timing = parse_easing_type(item);
          });
    } else if (prop_sym == PROP_ANIMATION_ITERATION_COUNT) {
      parse_animation_iteration_count(value, style->animation_iteration_count,
                                      style->animation_infinite);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            parse_animation_iteration_count(item, animation.iteration_count,
                                            animation.infinite);
          });
    } else if (prop_sym == PROP_ANIMATION_FILL_MODE) {
      style->animation_fill_mode = parse_animation_fill_mode(value);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            animation.fill_mode = parse_animation_fill_mode(item);
          });
    } else if (prop_sym == PROP_ANIMATION_DIRECTION) {
      style->animation_direction = parse_animation_direction(value);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            animation.direction = parse_animation_direction(item);
          });
    } else if (prop_sym == PROP_ANIMATION_PLAY_STATE) {
      style->animation_play_state = parse_animation_play_state(value);
      apply_animation_longhand_list(
          style, value, [this](AnimationStyleEntry& animation, const std::string& item) {
            animation.play_state = parse_animation_play_state(item);
          });
    }
  }

  detail::CssLengthContext length_context(
      float percent_reference = detail::css_nan()) const {
    detail::CssLengthContext context;
    context.percent_reference = percent_reference;
    if (current_element_ && current_element_->owner_box_) {
      context.viewport_width = current_element_->owner_box_->viewport_width();
      context.viewport_height = current_element_->owner_box_->viewport_height();
    }
    return context;
  }

  float parse_length(const std::string &value,
                     float percent_reference = detail::css_nan()) {
    const std::string trimmed = trim_copy(value);
    if (trimmed.empty() || trimmed == "auto")
      return 0;
    const float parsed =
        detail::parse_css_length(trimmed, length_context(percent_reference));
    return std::isnan(parsed) ? 0.0f : parsed;
  }

  bool assign_constraint_size(const std::string& value, CssSize& size) {
    const std::string trimmed = to_lower_copy(trim_copy(value));
    if (trimmed.empty() || trimmed == "auto" || trimmed == "none") {
      size = {};
      return true;
    }
    const float parsed = detail::parse_css_length(trimmed, length_context());
    if (std::isnan(parsed)) {
      return false;
    }
    size.kind = detail::is_css_math_length(trimmed)
                    ? CssSizeKind::Expression
                    : (!trimmed.empty() && trimmed.back() == '%'
                           ? CssSizeKind::Percentage
                           : CssSizeKind::Length);
    size.value = parsed;
    size.expression = size.kind == CssSizeKind::Expression ? trimmed : "";
    return true;
  }

  static void assign_content_alignment(const std::string& value,
                                       JustifyContent& out) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "flex-start" || lowered == "start") {
      out = JustifyContent::Start;
    } else if (lowered == "flex-end" || lowered == "end") {
      out = JustifyContent::End;
    } else if (lowered == "center") {
      out = JustifyContent::Center;
    } else if (lowered == "space-between") {
      out = JustifyContent::SpaceBetween;
    } else if (lowered == "space-around") {
      out = JustifyContent::SpaceAround;
    } else if (lowered == "space-evenly") {
      out = JustifyContent::SpaceEvenly;
    }
  }

  static void assign_items_alignment(const std::string& value,
                                     AlignItems& out) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "flex-start" || lowered == "start" ||
        lowered == "self-start" || lowered == "normal") {
      out = AlignItems::Start;
    } else if (lowered == "flex-end" || lowered == "end" ||
               lowered == "self-end") {
      out = AlignItems::End;
    } else if (lowered == "center") {
      out = AlignItems::Center;
    } else if (lowered == "stretch") {
      out = AlignItems::Stretch;
    }
  }

  static void assign_self_alignment(const std::string& value, bool& has_value,
                                    AlignSelf& out) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    has_value = true;
    if (lowered == "flex-start" || lowered == "start" ||
        lowered == "self-start" || lowered == "normal") {
      out = AlignSelf::Start;
    } else if (lowered == "flex-end" || lowered == "end" ||
               lowered == "self-end") {
      out = AlignSelf::End;
    } else if (lowered == "center") {
      out = AlignSelf::Center;
    } else if (lowered == "stretch") {
      out = AlignSelf::Stretch;
    } else {
      out = AlignSelf::Auto;
    }
  }

  static void assign_flex_grow(const std::string& value, LayoutStyle& layout) {
    const std::string trimmed = trim_copy(value);
    char* end = nullptr;
    const float parsed = std::strtof(trimmed.c_str(), &end);
    if (end != trimmed.c_str() && std::isfinite(parsed)) {
      layout.has_flex_grow = true;
      layout.flex_grow = parsed;
    }
  }

  static void assign_flex_shrink(const std::string& value, LayoutStyle& layout) {
    const std::string trimmed = trim_copy(value);
    char* end = nullptr;
    const float parsed = std::strtof(trimmed.c_str(), &end);
    if (end != trimmed.c_str() && std::isfinite(parsed)) {
      layout.has_flex_shrink = true;
      layout.flex_shrink = parsed;
    }
  }

  void assign_flex_basis(const std::string& value, LayoutStyle& layout) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    layout.has_flex_basis = true;
    if (lowered.empty() || lowered == "auto") {
      layout.flex_basis_auto = true;
      layout.flex_basis = 0.0f;
      return;
    }
    layout.flex_basis_auto = false;
    layout.flex_basis = parse_length(lowered);
  }

  static void assign_aspect_ratio(const std::string& value, LayoutStyle& layout) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty() || lowered == "auto") {
      layout.has_aspect_ratio = false;
      layout.aspect_ratio = 0.0f;
      return;
    }
    const size_t slash = lowered.find('/');
    float ratio = 0.0f;
    if (slash != std::string::npos) {
      char* end_n = nullptr;
      char* end_d = nullptr;
      const std::string num_s = trim_copy(lowered.substr(0, slash));
      const std::string den_s = trim_copy(lowered.substr(slash + 1));
      const float n = std::strtof(num_s.c_str(), &end_n);
      const float d = std::strtof(den_s.c_str(), &end_d);
      if (end_n != num_s.c_str() && end_d != den_s.c_str() &&
          std::isfinite(n) && std::isfinite(d) && n > 0.0f && d > 0.0f) {
        ratio = n / d;
      }
    } else {
      char* end = nullptr;
      const float parsed = std::strtof(lowered.c_str(), &end);
      if (end != lowered.c_str() && std::isfinite(parsed) && parsed > 0.0f) {
        ratio = parsed;
      }
    }
    layout.has_aspect_ratio = ratio > 0.0f;
    layout.aspect_ratio = ratio;
  }

  bool assign_size(const std::string& value, CssSize& size, float& projection,
                   bool& percent_projection) {
    const std::string trimmed = to_lower_copy(trim_copy(value));
    if (trimmed == "auto") {
      size = {};
      projection = 0.0f;
      percent_projection = false;
      return true;
    }
    const float parsed = detail::parse_css_length(trimmed, length_context());
    if (std::isnan(parsed)) {
      return false;
    }
    size.kind = detail::is_css_math_length(trimmed)
                    ? CssSizeKind::Expression
                    : (!trimmed.empty() && trimmed.back() == '%'
                           ? CssSizeKind::Percentage
                           : CssSizeKind::Length);
    size.value = parsed;
    size.expression = size.kind == CssSizeKind::Expression ? trimmed : "";
    projection = parsed;
    percent_projection = size.kind == CssSizeKind::Percentage;
    return true;
  }

  float parse_font_size_value(const std::string& value, float inherited_size) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "xx-small") return 9.0f;
    if (lowered == "x-small") return 10.0f;
    if (lowered == "small") return 13.0f;
    if (lowered == "medium") return 16.0f;
    if (lowered == "large") return 18.0f;
    if (lowered == "x-large") return 24.0f;
    if (lowered == "xx-large") return 32.0f;
    if (lowered == "xxx-large") return 48.0f;
    if (lowered == "smaller") return inherited_size / 1.2f;
    if (lowered == "larger") return inherited_size * 1.2f;
    return parse_length(lowered);
  }

  FontWeight parse_font_weight_value(const std::string& value,
                                     FontWeight inherited_weight) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "normal") return FontWeight::Normal;
    if (lowered == "bold") return FontWeight::Bold;
    if (lowered == "light" || lowered == "300") return FontWeight::Light;
    if (lowered == "medium" || lowered == "500") return FontWeight::Medium;
    if (lowered == "600") return FontWeight::SemiBold;
    if (lowered == "800") return FontWeight::ExtraBold;
    if (lowered == "900") return FontWeight::Black;
    if (lowered == "bolder") {
      const int current = static_cast<int>(inherited_weight);
      if (current < 350) return FontWeight::Normal;
      if (current < 600) return FontWeight::Bold;
      return FontWeight::Black;
    }
    if (lowered == "lighter") {
      const int current = static_cast<int>(inherited_weight);
      if (current < 600) return static_cast<FontWeight>(100);
      if (current < 800) return FontWeight::Normal;
      return FontWeight::Bold;
    }
    return static_cast<FontWeight>(std::stoi(lowered));
  }

  std::string parse_font_family_value(const std::string& value) {
    // Keep list delimiters and quoted commas intact until the renderer resolves the stack.
    const auto family = trim_copy(value);
    return family.find(',') == std::string::npos ? strip_quotes_copy(family) : family;
  }

  float parse_position_offset(const std::string &value) {
    if (value.empty() || value == "auto")
      return NAN;
    return parse_length(value);
  }

  float parse_time_ms(const std::string& value) {
    const std::string trimmed = trim_copy(value);
    if (trimmed.empty()) {
      return 0.0f;
    }
    if (trimmed.size() >= 2 &&
        trimmed.compare(trimmed.size() - 2, 2, "ms") == 0) {
      return std::stof(trimmed.substr(0, trimmed.size() - 2));
    }
    if (!trimmed.empty() && trimmed.back() == 's') {
      return std::stof(trimmed.substr(0, trimmed.size() - 1)) * 1000.0f;
    }
    return std::stof(trimmed);
  }

  bool is_time_value_token(const std::string& value) {
    const std::string trimmed = trim_copy(value);
    if (trimmed.empty()) {
      return false;
    }

    size_t numeric_end = 0;
    if (trimmed.size() >= 2 &&
        trimmed.compare(trimmed.size() - 2, 2, "ms") == 0) {
      numeric_end = trimmed.size() - 2;
    } else if (trimmed.back() == 's') {
      numeric_end = trimmed.size() - 1;
    } else {
      return false;
    }

    if (numeric_end == 0) {
      return false;
    }

    bool saw_digit = false;
    for (size_t i = 0; i < numeric_end; ++i) {
      const char ch = trimmed[i];
      if (std::isdigit(static_cast<unsigned char>(ch))) {
        saw_digit = true;
        continue;
      }
      if (ch == '.' || ch == '+' || ch == '-') {
        continue;
      }
      return false;
    }

    return saw_digit;
  }

  EasingType parse_easing_type(const std::string& value) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "linear") {
      return EasingType::Linear;
    }
    if (lowered == "ease-in") {
      return EasingType::EaseIn;
    }
    if (lowered == "ease-out") {
      return EasingType::EaseOut;
    }
    if (lowered == "ease-in-out") {
      return EasingType::EaseInOut;
    }
    if (lowered.find("cubic-bezier") == 0) {
      return EasingType::CubicBezier;
    }
    return EasingType::Ease;
  }

  void parse_animation_iteration_count(const std::string& value,
                                       float& iteration_count,
                                       bool& infinite) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "infinite") {
      infinite = true;
      iteration_count = 1.0f;
      return;
    }
    infinite = false;
    iteration_count = std::max(std::stof(lowered), 0.0f);
  }

  AnimationFillMode parse_animation_fill_mode(const std::string& value) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "forwards") {
      return AnimationFillMode::Forwards;
    }
    if (lowered == "backwards") {
      return AnimationFillMode::Backwards;
    }
    if (lowered == "both") {
      return AnimationFillMode::Both;
    }
    return AnimationFillMode::None;
  }

  AnimationDirection parse_animation_direction(const std::string& value) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "reverse") {
      return AnimationDirection::Reverse;
    }
    if (lowered == "alternate") {
      return AnimationDirection::Alternate;
    }
    if (lowered == "alternate-reverse") {
      return AnimationDirection::AlternateReverse;
    }
    return AnimationDirection::Normal;
  }

  AnimationPlayState parse_animation_play_state(const std::string& value) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "paused") {
      return AnimationPlayState::Paused;
    }
    return AnimationPlayState::Running;
  }

  AnimationStyleEntry make_default_animation_entry() {
    return AnimationStyleEntry{};
  }

  void apply_animation_entry_to_primary_fields(const AnimationStyleEntry& entry,
                                               ComputedStyle* style) {
    if (!style) {
      return;
    }
    style->animation_name = entry.name;
    style->animation_duration_ms = entry.duration_ms;
    style->animation_delay_ms = entry.delay_ms;
    style->animation_timing = entry.timing;
    style->animation_iteration_count = entry.iteration_count;
    style->animation_infinite = entry.infinite;
    style->animation_fill_mode = entry.fill_mode;
    style->animation_direction = entry.direction;
    style->animation_play_state = entry.play_state;
  }

  void sync_single_animation_entry(ComputedStyle* style) {
    if (!style) {
      return;
    }

    AnimationStyleEntry entry;
    entry.name = style->animation_name;
    entry.duration_ms = style->animation_duration_ms;
    entry.delay_ms = style->animation_delay_ms;
    entry.timing = style->animation_timing;
    entry.iteration_count = style->animation_iteration_count;
    entry.infinite = style->animation_infinite;
    entry.fill_mode = style->animation_fill_mode;
    entry.direction = style->animation_direction;
    entry.play_state = style->animation_play_state;

    style->animations.clear();
    style->animations.push_back(entry);
  }

  template <typename Setter>
  void apply_animation_longhand_list(ComputedStyle* style,
                                     const std::string& value,
                                     Setter&& setter) {
    if (!style) {
      return;
    }

    auto items = split_top_level_csv(value);
    if (items.empty()) {
      items.push_back(value);
    }

    const size_t target_count = std::max(style->animations.size(), items.size());
    if (target_count == 0) {
      style->animations.push_back(make_default_animation_entry());
    } else if (style->animations.size() < target_count) {
      style->animations.resize(target_count, make_default_animation_entry());
    }

    for (size_t i = 0; i < style->animations.size(); ++i) {
      const std::string& item = items[std::min(i, items.size() - 1)];
      setter(style->animations[i], trim_copy(item));
    }

    apply_animation_entry_to_primary_fields(style->animations.front(), style);
  }

  AnimationStyleEntry parse_single_animation_shorthand_item(const std::string& value) {
    AnimationStyleEntry entry = make_default_animation_entry();
    const auto tokens = split_css_tokens(value);
    bool saw_duration = false;
    bool saw_delay = false;

    for (const auto& token : tokens) {
      const std::string lowered = to_lower_copy(trim_copy(token));
      if (lowered.empty()) {
        continue;
      }

      if (is_time_value_token(lowered)) {
        const float time_ms = parse_time_ms(lowered);
        if (!saw_duration) {
          entry.duration_ms = time_ms;
          saw_duration = true;
        } else if (!saw_delay) {
          entry.delay_ms = time_ms;
          saw_delay = true;
        }
        continue;
      }

      if (lowered == "linear" || lowered == "ease" ||
          lowered == "ease-in" || lowered == "ease-out" ||
          lowered == "ease-in-out" ||
          lowered.find("cubic-bezier") == 0) {
        entry.timing = parse_easing_type(lowered);
        continue;
      }

      if (lowered == "none" || lowered == "forwards" ||
          lowered == "backwards" || lowered == "both") {
        if (lowered == "none") {
          entry.name.clear();
        } else {
          entry.fill_mode = parse_animation_fill_mode(lowered);
        }
        continue;
      }

      if (lowered == "normal" || lowered == "reverse" ||
          lowered == "alternate" || lowered == "alternate-reverse") {
        entry.direction = parse_animation_direction(lowered);
        continue;
      }

      if (lowered == "running" || lowered == "paused") {
        entry.play_state = parse_animation_play_state(lowered);
        continue;
      }

      if (lowered == "infinite" ||
          std::isdigit(static_cast<unsigned char>(lowered.front()))) {
        parse_animation_iteration_count(lowered, entry.iteration_count,
                                        entry.infinite);
        continue;
      }

      entry.name = token;
    }

    return entry;
  }

  void parse_animation_shorthand(const std::string& value,
                                 ComputedStyle* style) {
    if (!style) {
      return;
    }

    const auto items = split_top_level_csv(value);
    if (items.empty()) {
      apply_animation_entry_to_primary_fields(make_default_animation_entry(), style);
      style->animations.clear();
      return;
    }

    style->animations.clear();
    for (const auto& item : items) {
      style->animations.push_back(parse_single_animation_shorthand_item(item));
    }

    if (!style->animations.empty()) {
      apply_animation_entry_to_primary_fields(style->animations.front(), style);
    } else {
      apply_animation_entry_to_primary_fields(make_default_animation_entry(), style);
    }
  }

  Color parse_color(const std::string& value) {
    const auto parsed = detail::parse_css_color_literal(value);
    return parsed.is_concrete()
               ? parsed.value
               : Color(0.0f, 0.0f, 0.0f, 1.0f);
  }

  Color parse_style_color(const std::string& value, const ComputedStyle* style,
                          const Color& fallback = Color(0.0f, 0.0f, 0.0f, 1.0f)) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered == "accentcolor") {
      return style ? style->accent_color.value_or(fallback) : fallback;
    }
    if (lowered == "currentcolor") {
      return style ? style->text_color : fallback;
    }
    if (lowered == "inherit" || lowered == "unset") {
      return fallback;
    }
    if (lowered == "initial") {
      return Color(0.0f, 0.0f, 0.0f, 1.0f);
    }
    return parse_color(value);
  }

  void clear_background_gradient_metadata(ComputedStyle* style) {
    if (!style) {
      return;
    }
    style->background_layers.clear();
    style->background.clear_gradient();
  }

  void sync_primary_background_layer(ComputedStyle* style) {
    if (!style) {
      return;
    }

    if (style->background_layers.empty()) {
      style->has_gradient = false;
      style->gradient = LinearGradient{};
      style->background.clear_all();
      return;
    }

    const auto& layer = style->background_layers.front();
    if (!layer.origin.empty()) {
      if (layer.origin == "padding-box") {
        style->background_origin = BackgroundClip::PaddingBox;
      } else if (layer.origin == "content-box") {
        style->background_origin = BackgroundClip::ContentBox;
      } else {
        style->background_origin = BackgroundClip::BorderBox;
      }
      style->background.origin = layer.origin;
    } else {
      style->background.origin.clear();
    }

    if (!layer.clip.empty()) {
      if (layer.clip == "padding-box") {
        style->background_clip = BackgroundClip::PaddingBox;
      } else if (layer.clip == "content-box") {
        style->background_clip = BackgroundClip::ContentBox;
      } else {
        style->background_clip = BackgroundClip::BorderBox;
      }
      style->background.clip = layer.clip;
    } else {
      style->background.clip.clear();
    }

    style->has_gradient = layer.has_gradient;
    if (layer.has_gradient) {
      style->gradient = layer.gradient;
      style->background.gradient_type = layer.gradient_type;
      if (layer.gradient_type == "radial") {
        style->background.radial_position = layer.radial_position;
        style->background.radial_size = layer.radial_size;
      } else {
        style->background.radial_position = "center";
        style->background.radial_size = "farthest-corner";
      }
    } else {
      style->gradient = LinearGradient{};
      style->background.clear_gradient();
    }

    style->background.position = layer.position;
    style->background.position_x.clear();
    style->background.position_y.clear();
    style->background.size = layer.size;
    style->background.repeat = layer.repeat;
  }

  bool parse_gradient_layer_value(const std::string& value,
                                  BackgroundImageLayer* layer) {
    if (!layer) {
      return false;
    }

    ComputedStyle scratch;
    if (!(parse_linear_gradient(value, &scratch) ||
          parse_radial_gradient(value, &scratch))) {
      return false;
    }

    layer->has_gradient = scratch.has_gradient;
    layer->has_image_url = false;
    layer->gradient = scratch.gradient;
    layer->gradient_type = scratch.background.gradient_type;
    layer->image_url.clear();
    layer->radial_position = scratch.background.radial_position;
    layer->radial_size = scratch.background.radial_size;
    layer->origin = scratch.background.origin;
    layer->clip = scratch.background.clip;
    return layer->has_gradient;
  }

  bool parse_background_url_layer_value(const std::string& value,
                                        BackgroundImageLayer* layer) {
    if (!layer) {
      return false;
    }

    const std::string trimmed = transition_trim_copy(value);
    const std::string lowered = to_lower_copy(trimmed);
    static const std::string prefix = "url(";
    if (lowered.rfind(prefix, 0) != 0 || trimmed.empty() || trimmed.back() != ')') {
      return false;
    }

    std::string image_url =
        transition_trim_copy(trimmed.substr(prefix.size(), trimmed.size() - prefix.size() - 1));
    if (image_url.size() >= 2) {
      const char quote = image_url.front();
      if ((quote == '"' || quote == '\'') && image_url.back() == quote) {
        image_url = image_url.substr(1, image_url.size() - 2);
      }
    }

    layer->has_gradient = false;
    layer->has_image_url = true;
    layer->gradient = LinearGradient{};
    layer->gradient_type = "linear";
    layer->image_url = std::move(image_url);
    layer->radial_position = "center";
    layer->radial_size = "farthest-corner";
    layer->origin.clear();
    layer->clip.clear();
    return true;
  }

  bool parse_background_image_layer_value(const std::string& value,
                                          BackgroundImageLayer* layer) {
    return parse_gradient_layer_value(value, layer) ||
           parse_background_url_layer_value(value, layer);
  }

  void apply_background_layer_metadata_list(const std::string& value,
                                            std::vector<BackgroundImageLayer>* layers,
                                            const char* kind) {
    if (!layers || !kind || layers->empty()) {
      return;
    }

    const auto items = split_top_level_csv(to_lower_copy(trim_copy(value)));
    if (items.empty()) {
      return;
    }

    const auto apply_to_layer = [&](BackgroundImageLayer& layer,
                                    const std::string& item) {
      if (std::string(kind) == "position") {
        layer.position = item;
      } else if (std::string(kind) == "size") {
        layer.size = item;
      } else if (std::string(kind) == "repeat") {
        layer.repeat = item;
      } else if (std::string(kind) == "origin") {
        layer.origin = item;
      } else if (std::string(kind) == "clip") {
        layer.clip = item;
      }
    };

    for (size_t i = 0; i < layers->size(); ++i) {
      const std::string item =
          transition_trim_copy(items[std::min(i, items.size() - 1)]);
      apply_to_layer((*layers)[i], item);
    }
  }

  void hydrate_background_layer_metadata(ComputedStyle* style) {
    if (!style || style->background_layers.empty()) {
      return;
    }

    const auto apply_if_present = [&](const std::string& value, const char* kind) {
      if (value.empty()) {
        return;
      }
      apply_background_layer_metadata_list(value, &style->background_layers,
                                           kind);
    };

    apply_if_present(style->background.position, "position");
    apply_if_present(style->background.size, "size");
    apply_if_present(style->background.repeat, "repeat");
    apply_if_present(style->background.origin, "origin");
    apply_if_present(style->background.clip, "clip");
  }

  bool parse_background_image_layers(const std::string& value,
                                     ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const auto items = split_top_level_csv(value);
    if (items.empty()) {
      return false;
    }

    std::vector<BackgroundImageLayer> layers;
    for (const auto& item : items) {
      const std::string trimmed = transition_trim_copy(item);
      const std::string lowered = to_lower_copy(trimmed);
      if (trimmed.empty()) {
        continue;
      }
      if (lowered == "none") {
        continue;
      }

      BackgroundImageLayer layer;
      if (!parse_background_image_layer_value(trimmed, &layer)) {
        return false;
      }
      layers.push_back(std::move(layer));
    }

    style->background_layers = std::move(layers);
    hydrate_background_layer_metadata(style);
    sync_primary_background_layer(style);
    return true;
  }

  void assign_background_layer_metadata(const std::string& value,
                                        ComputedStyle* style,
                                        const char* kind) {
    if (!style || !kind) {
      return;
    }

    const std::string normalized = to_lower_copy(trim_copy(value));

    if (!style->background_layers.empty()) {
      apply_background_layer_metadata_list(normalized, &style->background_layers,
                                           kind);
      sync_primary_background_layer(style);
      return;
    }

    if (std::string(kind) == "position") {
      style->background.position = normalized;
    } else if (std::string(kind) == "size") {
      style->background.size = normalized;
    } else if (std::string(kind) == "repeat") {
      style->background.repeat = normalized;
    } else if (std::string(kind) == "origin") {
      const auto items = split_top_level_csv(normalized);
      const std::string box =
          items.empty() ? normalized : transition_trim_copy(items.front());
      if (box == "padding-box") {
        style->background_origin = BackgroundClip::PaddingBox;
      } else if (box == "content-box") {
        style->background_origin = BackgroundClip::ContentBox;
      } else {
        style->background_origin = BackgroundClip::BorderBox;
      }
      style->background.origin = normalized;
    } else if (std::string(kind) == "clip") {
      const auto items = split_top_level_csv(normalized);
      const std::string box =
          items.empty() ? normalized : transition_trim_copy(items.front());
      if (box == "padding-box") {
        style->background_clip = BackgroundClip::PaddingBox;
      } else if (box == "content-box") {
        style->background_clip = BackgroundClip::ContentBox;
      } else {
        style->background_clip = BackgroundClip::BorderBox;
      }
      style->background.clip = normalized;
    }
  }

  void assign_background_position_axis_metadata(const std::string& value,
                                                ComputedStyle* style,
                                                bool horizontal) {
    if (!style) {
      return;
    }

    const std::string normalized = to_lower_copy(trim_copy(value));
    const auto items = split_top_level_csv(normalized);
    if (items.empty()) {
      return;
    }

    if (!style->background_layers.empty()) {
      for (size_t i = 0; i < style->background_layers.size(); ++i) {
        const std::string item =
            transition_trim_copy(items[std::min(i, items.size() - 1)]);
        auto& layer = style->background_layers[i];
        layer.position =
            merge_background_position_axis(layer.position, item, horizontal);
      }
      sync_primary_background_layer(style);
      return;
    }

    std::string& axis_field =
        horizontal ? style->background.position_x : style->background.position_y;
    const std::string& other_axis_field =
        horizontal ? style->background.position_y : style->background.position_x;
    axis_field = normalized;

    const bool has_other_axis = !other_axis_field.empty();
    const auto other_items = has_other_axis
                                 ? split_top_level_csv(other_axis_field)
                                 : std::vector<std::string>{};
    const auto current_items =
        split_top_level_csv(style->background.position);

    std::vector<std::string> merged_items;
    const size_t count =
        std::max(items.size(), has_other_axis ? other_items.size()
                                              : std::max<size_t>(current_items.size(), 1));
    merged_items.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      const std::string axis_item =
          transition_trim_copy(items[std::min(i, items.size() - 1)]);
      std::string base;
      if (has_other_axis) {
        const std::string other_item = transition_trim_copy(
            other_items[std::min(i, other_items.size() - 1)]);
        base = horizontal ? compose_background_position_axes(axis_item, other_item)
                          : compose_background_position_axes(other_item, axis_item);
      } else if (!current_items.empty()) {
        base = transition_trim_copy(
            current_items[std::min(i, current_items.size() - 1)]);
        base = merge_background_position_axis(base, axis_item, horizontal);
      } else {
        base = merge_background_position_axis("", axis_item, horizontal);
      }
      merged_items.push_back(base);
    }

    std::string joined;
    for (const auto& item : merged_items) {
      if (!joined.empty()) {
        joined += ", ";
      }
      joined += item;
    }
    style->background.position = joined;
  }

  bool parse_background_shorthand(const std::string& value, ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const auto items = split_top_level_csv(value);
    if (items.empty()) {
      return false;
    }

    ComputedStyle next = *style;
    next.has_gradient = false;
    next.background_color = Color(0.0f, 0.0f, 0.0f, 0.0f);
    next.background_clip = BackgroundClip::BorderBox;
    next.background_origin = BackgroundClip::PaddingBox;
    next.background_layers.clear();
    next.background.clear_all();

    std::vector<BackgroundImageLayer> layers;
    bool saw_supported_token = false;

    for (size_t item_index = 0; item_index < items.size(); ++item_index) {
      const auto tokens = split_background_shorthand_tokens(items[item_index]);
      if (tokens.empty()) {
        return false;
      }

      std::string image_value;
      std::string color_value;
      std::vector<std::string> position_tokens;
      std::vector<std::string> size_tokens;
      std::vector<std::string> repeat_tokens;
      std::vector<std::string> box_tokens;
      bool in_size_clause = false;
      bool saw_layer_token = false;

      for (const auto& raw_token : tokens) {
        const std::string token = transition_trim_copy(raw_token);
        const std::string lowered = to_lower_copy(token);
        if (lowered.empty()) {
          continue;
        }

        if (lowered == "/") {
          in_size_clause = true;
          continue;
        }

        if (image_value.empty() && is_background_image_token(lowered)) {
          image_value = token;
          saw_layer_token = true;
          continue;
        }

        if (is_background_repeat_token(lowered)) {
          repeat_tokens.push_back(lowered);
          saw_layer_token = true;
          continue;
        }

        if (is_background_box_token(lowered)) {
          box_tokens.push_back(lowered);
          saw_layer_token = true;
          continue;
        }

        if (color_value.empty() && is_color_value_token(lowered)) {
          color_value = token;
          saw_layer_token = true;
          continue;
        }

        if (!in_size_clause && is_background_position_token(lowered)) {
          position_tokens.push_back(lowered);
          saw_layer_token = true;
          continue;
        }

        if (in_size_clause && is_background_size_token(lowered)) {
          size_tokens.push_back(lowered);
          saw_layer_token = true;
          continue;
        }

        return false;
      }

      if (!saw_layer_token) {
        return false;
      }
      if (box_tokens.size() > 2) {
        return false;
      }

      if (!color_value.empty()) {
        if (item_index + 1 != items.size()) {
          return false;
        }
        next.background_color =
            parse_style_color(color_value, &next, next.background_color);
      }

      std::string layer_origin;
      std::string layer_clip;
      if (!box_tokens.empty()) {
        layer_origin = box_tokens[0];
        layer_clip = box_tokens.size() >= 2 ? box_tokens[1] : box_tokens[0];

        if (layer_origin == "content-box") {
          next.background_origin = BackgroundClip::ContentBox;
        } else if (layer_origin == "border-box") {
          next.background_origin = BackgroundClip::BorderBox;
        } else {
          next.background_origin = BackgroundClip::PaddingBox;
        }

        if (layer_clip == "content-box") {
          next.background_clip = BackgroundClip::ContentBox;
        } else if (layer_clip == "padding-box") {
          next.background_clip = BackgroundClip::PaddingBox;
        } else {
          next.background_clip = BackgroundClip::BorderBox;
        }
        next.background.origin = layer_origin;
        next.background.clip = layer_clip;
      }

      if (!image_value.empty() && to_lower_copy(image_value) != "none") {
        BackgroundImageLayer layer;
        if (!parse_background_image_layer_value(image_value, &layer)) {
          return false;
        }
        layer.position = join_space_separated_tokens(position_tokens);
        layer.size = join_space_separated_tokens(size_tokens);
        layer.repeat = join_space_separated_tokens(repeat_tokens);
        layer.origin = layer_origin;
        layer.clip = layer_clip;
        layers.push_back(std::move(layer));
      }

      saw_supported_token = true;
    }

    if (!saw_supported_token) {
      return false;
    }

    next.background_layers = std::move(layers);
    sync_primary_background_layer(&next);
    *style = std::move(next);
    return true;
  }

  void clear_drop_shadow_filter_vars(ComputedStyle* style) {
    if (!style) {
      return;
    }
    style->filter_drop_shadow.clear();
  }

  void clear_filter_effect_vars(ComputedStyle* style) {
    if (!style) {
      return;
    }
    style->filter_blur.clear();
    style->has_filter_opacity = false;
    style->filter_opacity = 1.0f;
    clear_drop_shadow_filter_vars(style);
  }

  bool parse_opacity_filter(const std::string& token, ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const std::string lowered = to_lower_copy(transition_trim_copy(token));
    static const std::string prefix = "opacity(";
    if (lowered.rfind(prefix, 0) != 0 || lowered.back() != ')') {
      return false;
    }

    std::string inner =
        transition_trim_copy(token.substr(prefix.size(), token.size() - prefix.size() - 1));
    if (inner.empty()) {
      return false;
    }

    float alpha = 1.0f;
    const std::string lowered_inner = to_lower_copy(inner);
    try {
      if (!lowered_inner.empty() && lowered_inner.back() == '%') {
        alpha = std::stof(lowered_inner.substr(0, lowered_inner.size() - 1)) / 100.0f;
      } else {
        alpha = std::stof(lowered_inner);
      }
    } catch (...) {
      return false;
    }
    style->has_filter_opacity = true;
    style->filter_opacity = std::clamp(alpha, 0.0f, 1.0f);
    return true;
  }

  bool parse_drop_shadow_filter(const std::string& token, ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const std::string lowered = to_lower_copy(transition_trim_copy(token));
    static const std::string prefix = "drop-shadow(";
    if (lowered.rfind(prefix, 0) != 0 || lowered.back() != ')') {
      return false;
    }

    const std::string inner =
        transition_trim_copy(token.substr(prefix.size(), token.size() - prefix.size() - 1));
    const auto parts = split_css_tokens(inner);
    if (parts.size() < 2) {
      return false;
    }

    std::vector<std::string> lengths;
    lengths.reserve(3);
    Color color{0.0f, 0.0f, 0.0f, 1.0f};
    bool has_color = false;
    for (const auto& part : parts) {
      const std::string trimmed = transition_trim_copy(part);
      const std::string lowered_part = to_lower_copy(trimmed);
      if (is_color_value_token(lowered_part)) {
        if (has_color) {
          return false;
        }
        color = parse_style_color(trimmed, style, color);
        has_color = true;
        continue;
      }
      try {
        parse_length(lowered_part);
      } catch (...) {
        return false;
      }
      lengths.push_back(lowered_part);
    }

    if (lengths.size() < 2 || lengths.size() > 3) {
      return false;
    }

    style->filter_drop_shadow.enabled = true;
    style->filter_drop_shadow.offset_x = lengths[0];
    style->filter_drop_shadow.offset_y = lengths[1];
    style->filter_drop_shadow.blur_radius =
        lengths.size() >= 3 ? lengths[2] : "0px";
    style->filter_drop_shadow.color =
        has_color ? color : Color{0.0f, 0.0f, 0.0f, 1.0f};
    return true;
  }

  void parse_filter_effect(const std::string& value, ComputedStyle* style,
                           std::string& blur_target, bool allow_drop_shadow) {
    if (!style) {
      return;
    }

    const std::string trimmed = to_lower_copy(transition_trim_copy(value));
    if (trimmed.empty() || trimmed == "none") {
      blur_target.clear();
      if (allow_drop_shadow) {
        clear_filter_effect_vars(style);
      }
      return;
    }

    blur_target.clear();
    if (allow_drop_shadow) {
      clear_drop_shadow_filter_vars(style);
      style->has_filter_opacity = false;
      style->filter_opacity = 1.0f;
    }

    for (const auto& token : split_css_tokens(value)) {
      const std::string lowered_token = to_lower_copy(transition_trim_copy(token));
      if (lowered_token.rfind("blur(", 0) == 0 && lowered_token.back() == ')') {
        const std::string radius =
            transition_trim_copy(token.substr(5, token.size() - 6));
        if (!radius.empty()) {
          blur_target = radius;
        }
        continue;
      }
      if (allow_drop_shadow) {
        parse_opacity_filter(token, style);
        parse_drop_shadow_filter(token, style);
      }
    }
  }

  bool parse_gradient_stops(const std::vector<std::string>& items, size_t stop_start,
                            ComputedStyle* style, LinearGradient* gradient) {
    if (!gradient) {
      return false;
    }

    const size_t stop_count = items.size() - stop_start;
    if (stop_count < 2 || stop_count > 8) {
      return false;
    }

    std::vector<bool> explicit_offsets(stop_count, false);
    std::vector<float> offsets(stop_count, NAN);

    for (size_t i = 0; i < stop_count; ++i) {
      const auto stop_tokens = split_css_tokens(items[stop_start + i]);
      if (stop_tokens.empty()) {
        return false;
      }

      std::string color_token = stop_tokens.front();
      if (stop_tokens.size() > 1) {
        const std::string maybe_offset = transition_trim_copy(stop_tokens.back());
        if (maybe_offset.empty() || maybe_offset.back() != '%') {
          return false;
        }
        try {
          offsets[i] = std::clamp(
              std::stof(maybe_offset.substr(0, maybe_offset.size() - 1)) / 100.0f,
              0.0f, 1.0f);
        } catch (...) {
          return false;
        }
        explicit_offsets[i] = true;

        color_token.clear();
        for (size_t token_index = 0; token_index + 1 < stop_tokens.size();
             ++token_index) {
          if (!color_token.empty()) {
            color_token.push_back(' ');
          }
          color_token += stop_tokens[token_index];
        }
      }

      gradient->stops[i].color =
          parse_style_color(color_token, style, style ? style->text_color
                                                      : Color{0.0f, 0.0f, 0.0f, 1.0f});
    }

    if (!explicit_offsets.front()) {
      offsets.front() = 0.0f;
    }
    if (!explicit_offsets.back()) {
      offsets.back() = 1.0f;
    }

    size_t index = 0;
    while (index < stop_count) {
      if (explicit_offsets[index] || index == 0 || index + 1 == stop_count) {
        ++index;
        continue;
      }

      size_t run_end = index;
      while (run_end < stop_count - 1 && !explicit_offsets[run_end]) {
        ++run_end;
      }

      const float start_offset = offsets[index - 1];
      const float end_offset = offsets[run_end];
      const size_t gap = run_end - index + 1;
      for (size_t step = 0; step < gap; ++step) {
        offsets[index + step] =
            start_offset + (end_offset - start_offset) *
                               static_cast<float>(step + 1) /
                               static_cast<float>(gap + 1);
      }
      index = run_end + 1;
    }

    for (size_t i = 0; i < stop_count; ++i) {
      gradient->stops[i].offset = offsets[i];
    }

    gradient->stop_count = static_cast<int>(stop_count);
    return true;
  }

  bool parse_linear_gradient(const std::string& value, ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const std::string trimmed = transition_trim_copy(value);
    const std::string lowered = to_lower_copy(trimmed);
    static const std::string prefix = "linear-gradient(";
    if (lowered.rfind(prefix, 0) != 0 || trimmed.empty() || trimmed.back() != ')') {
      return false;
    }

    const std::string inner =
        trimmed.substr(prefix.size(), trimmed.size() - prefix.size() - 1);
    const auto items = split_top_level_csv(inner);
    if (items.size() < 2) {
      return false;
    }

    LinearGradient gradient;
    gradient.angle = 180.0f;
    size_t stop_start = 0;

    const std::string first = transition_trim_copy(items.front());
    const std::string first_lower = to_lower_copy(first);
    if (first_lower.rfind("to ", 0) == 0) {
      bool to_top = false;
      bool to_bottom = false;
      bool to_left = false;
      bool to_right = false;
      for (const auto& token : split_css_tokens(first_lower.substr(3))) {
        if (token == "top") to_top = true;
        else if (token == "bottom") to_bottom = true;
        else if (token == "left") to_left = true;
        else if (token == "right") to_right = true;
      }
      gradient.angle =
          gradient_direction_to_angle(to_top, to_bottom, to_left, to_right);
      stop_start = 1;
    } else if (ends_with_copy(first_lower, "deg")) {
      try {
        gradient.angle =
            std::stof(first_lower.substr(0, first_lower.size() - 3));
        stop_start = 1;
      } catch (...) {
        return false;
      }
    }

    if (!parse_gradient_stops(items, stop_start, style, &gradient)) {
      return false;
    }

    style->has_gradient = true;
    style->gradient = gradient;
    style->background.clear_gradient();
    style->background.gradient_type = "linear";
    return true;
  }

  bool parse_radial_gradient(const std::string& value, ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const std::string trimmed = transition_trim_copy(value);
    const std::string lowered = to_lower_copy(trimmed);
    static const std::string prefix = "radial-gradient(";
    if (lowered.rfind(prefix, 0) != 0 || trimmed.empty() || trimmed.back() != ')') {
      return false;
    }

    const std::string inner =
        trimmed.substr(prefix.size(), trimmed.size() - prefix.size() - 1);
    const auto items = split_top_level_csv(inner);
    if (items.size() < 2) {
      return false;
    }

    LinearGradient gradient;
    size_t stop_start = 0;
    std::string radial_position = "center";
    std::string radial_size = "farthest-corner";

    const std::string first = transition_trim_copy(items.front());
    const std::string first_lower = to_lower_copy(first);
    const bool has_descriptor =
        first_lower.rfind("at ", 0) == 0 ||
        first_lower.find(" at ") != std::string::npos ||
        first_lower == "circle" || first_lower == "ellipse" ||
        first_lower == "closest-side" || first_lower == "closest-corner" ||
        first_lower == "farthest-side" || first_lower == "farthest-corner";
    if (has_descriptor) {
      stop_start = 1;

      std::string descriptor = first_lower;
      if (descriptor.rfind("at ", 0) == 0) {
        radial_position = transition_trim_copy(descriptor.substr(3));
        descriptor.clear();
      } else {
        const size_t at_pos = descriptor.find(" at ");
        if (at_pos != std::string::npos) {
          radial_position = transition_trim_copy(descriptor.substr(at_pos + 4));
          descriptor = transition_trim_copy(descriptor.substr(0, at_pos));
        }
      }

      radial_size.clear();
      const auto descriptor_tokens = split_css_tokens(descriptor);
      for (const auto& token : descriptor_tokens) {
        if (token == "circle" || token == "ellipse") {
          continue;
        }
        if (!radial_size.empty()) {
          radial_size.push_back(' ');
        }
        radial_size += token;
      }
      radial_size = transition_trim_copy(radial_size);
      if (radial_size.empty()) {
        radial_size = "farthest-corner";
      }
    }

    if (!parse_gradient_stops(items, stop_start, style, &gradient)) {
      return false;
    }

    style->has_gradient = true;
    style->gradient = gradient;
    style->background.gradient_type = "radial";
    style->background.radial_position = radial_position;
    style->background.radial_size = radial_size;
    return true;
  }

  void parse_box_shadow(const std::string &value, ComputedStyle *style) {
    if (!style) {
      return;
    }

    if (value == "none" || value.empty()) {
      style->has_shadow = false;
      style->shadow = BoxShadow{};
      style->shadows.clear();
      return;
    }

    auto parse_shadow_layer = [&](const std::string& layer,
                                  BoxShadow& shadow) -> bool {
      shadow = BoxShadow{};
      const auto parts = split_css_tokens(layer);
      if (parts.empty()) {
        return false;
      }

      std::vector<float> lengths;
      lengths.reserve(4);
      for (const auto& raw_part : parts) {
        const std::string part = trim_copy(raw_part);
        if (part.empty()) {
          continue;
        }

        const std::string lowered = to_lower_copy(part);
        if (lowered == "inset") {
          shadow.inset = true;
          continue;
        }
        if (is_color_value_token(lowered)) {
          shadow.color = parse_style_color(part, style, shadow.color);
          continue;
        }

        try {
          lengths.push_back(parse_length(part));
        } catch (...) {
          return false;
        }
      }

      if (lengths.size() < 2) {
        return false;
      }
      shadow.offset_x = lengths[0];
      shadow.offset_y = lengths[1];
      if (lengths.size() >= 3) {
        shadow.blur_radius = lengths[2];
      }
      if (lengths.size() >= 4) {
        shadow.spread_radius = lengths[3];
      }
      return true;
    };

    style->shadows.clear();
    for (const auto& item : split_top_level_csv(value)) {
      BoxShadow shadow;
      if (parse_shadow_layer(item, shadow)) {
        style->shadows.push_back(shadow);
      }
    }

    style->has_shadow = !style->shadows.empty();
    style->shadow = style->has_shadow ? style->shadows.front() : BoxShadow{};
  }

  void parse_text_shadow(const std::string& value, ComputedStyle* style) {
    if (!style) {
      return;
    }

    const std::string lowered_value = to_lower_copy(trim_copy(value));
    if (lowered_value == "none" || lowered_value.empty()) {
      style->has_text_shadow = false;
      style->text_shadow = TextShadow{};
      style->text_shadows.clear();
      return;
    }

    auto parse_shadow_layer = [&](const std::string& layer,
                                  TextShadow& shadow) -> bool {
      shadow = TextShadow{};
      shadow.color = style->text_color;
      const auto parts = split_css_tokens(layer);
      if (parts.empty()) {
        return false;
      }

      std::vector<float> lengths;
      lengths.reserve(3);
      bool saw_color = false;
      for (const auto& raw_part : parts) {
        const std::string part = trim_copy(raw_part);
        if (part.empty()) {
          continue;
        }

        const std::string lowered = to_lower_copy(part);
        if (is_color_value_token(lowered)) {
          if (saw_color) {
            return false;
          }
          shadow.color = parse_style_color(part, style, style->text_color);
          saw_color = true;
          continue;
        }

        if (lengths.size() >= 3) {
          return false;
        }
        try {
          lengths.push_back(parse_length(part));
        } catch (...) {
          return false;
        }
      }

      if (lengths.size() < 2 || lengths.size() > 3) {
        return false;
      }
      shadow.offset_x = lengths[0];
      shadow.offset_y = lengths[1];
      if (lengths.size() >= 3) {
        shadow.blur_radius = lengths[2];
      }
      return true;
    };

    style->text_shadows.clear();
    for (const auto& item : split_top_level_csv(value)) {
      TextShadow shadow;
      if (parse_shadow_layer(item, shadow)) {
        style->text_shadows.push_back(shadow);
      }
    }

    style->has_text_shadow = !style->text_shadows.empty();
    style->text_shadow =
        style->has_text_shadow ? style->text_shadows.front() : TextShadow{};
  }

  void parse_transform(const std::string& value, ComputedStyle* style) {
    style->transform_x = 0.0f;
    style->transform_y = 0.0f;
    style->transform_scale = 1.0f;
    style->transform_scale_x = 1.0f;
    style->transform_scale_y = 1.0f;
    style->transform_rotate = 0.0f;
    style->has_transform_matrix = false;
    style->transform_matrix = gUIkits::graphics::Transform{};

    size_t i = 0;
    while (i < value.size()) {
      i = skip_selector_ws(value, i);
      if (i >= value.size()) {
        break;
      }

      const std::string function = parse_identifier_token(value, i);
      i = skip_selector_ws(value, i);
      if (function.empty() || i >= value.size() || value[i] != '(') {
        ++i;
        continue;
      }

      const std::string inner = parse_balanced_token(value, i, '(', ')');
      const auto args = split_transform_arguments(inner);
      if (args.empty()) {
        continue;
      }

      const std::string function_name = to_lower_copy(function);
      if (function_name == "translate") {
        style->transform_x = parse_length(args[0]);
        style->transform_y = args.size() > 1 ? parse_length(args[1]) : 0.0f;
      } else if (function_name == "translate3d") {
        style->transform_x = parse_length(args[0]);
        style->transform_y = args.size() > 1 ? parse_length(args[1]) : 0.0f;
      } else if (function_name == "translatex") {
        style->transform_x = parse_length(args[0]);
      } else if (function_name == "translatey") {
        style->transform_y = parse_length(args[0]);
      } else if (function_name == "scale") {
        const float sx = std::stof(args[0]);
        const float sy = args.size() > 1 ? std::stof(args[1]) : sx;
        style->transform_scale = sx == sy ? sx : 1.0f;
        style->transform_scale_x = sx;
        style->transform_scale_y = sy;
      } else if (function_name == "scale3d") {
        const float sx = std::stof(args[0]);
        const float sy = args.size() > 1 ? std::stof(args[1]) : sx;
        style->transform_scale = sx == sy ? sx : 1.0f;
        style->transform_scale_x = sx;
        style->transform_scale_y = sy;
      } else if (function_name == "scalex") {
        style->transform_scale_x = std::stof(args[0]);
      } else if (function_name == "scaley") {
        style->transform_scale_y = std::stof(args[0]);
      } else if (function_name == "rotate" || function_name == "rotatez") {
        style->transform_rotate = parse_angle_degrees(args[0]);
      } else if (function_name == "matrix" && args.size() == 6) {
        gUIkits::graphics::Transform matrix;
        matrix.data[0] = std::stof(args[0]);
        matrix.data[1] = std::stof(args[2]);
        matrix.data[2] = parse_length(args[4]);
        matrix.data[3] = std::stof(args[1]);
        matrix.data[4] = std::stof(args[3]);
        matrix.data[5] = parse_length(args[5]);
        append_transform_matrix(style, matrix);
      } else if (function_name == "skewx") {
        append_transform_matrix(style, make_skew_transform(args[0], ""));
      } else if (function_name == "skewy") {
        append_transform_matrix(style, make_skew_transform("", args[0]));
      } else if (function_name == "skew") {
        append_transform_matrix(
            style,
            make_skew_transform(args[0], args.size() > 1 ? args[1] : ""));
      }
    }

    sync_uniform_transform_scale(style);
  }

  gUIkits::graphics::Transform make_skew_transform(const std::string& x_angle,
                                      const std::string& y_angle) {
    constexpr float kPi = 3.14159265358979323846f;
    gUIkits::graphics::Transform transform;
    if (!trim_copy(x_angle).empty()) {
      transform.data[1] =
          std::tan(parse_angle_degrees(x_angle) * kPi / 180.0f);
    }
    if (!trim_copy(y_angle).empty()) {
      transform.data[3] =
          std::tan(parse_angle_degrees(y_angle) * kPi / 180.0f);
    }
    return transform;
  }

  void append_transform_matrix(ComputedStyle* style,
                               const gUIkits::graphics::Transform& transform) {
    using gUIkits::graphics::operator*;
    style->transform_matrix =
        style->has_transform_matrix ? style->transform_matrix * transform
                                    : transform;
    style->has_transform_matrix = true;
  }

  float parse_angle_degrees(std::string token) {
    const auto parsed = detail::parse_css_angle_literal(token);
    if (!parsed.is_concrete()) {
      throw std::invalid_argument("invalid CSS angle");
    }
    return parsed.value;
  }

  void sync_uniform_transform_scale(ComputedStyle* style) {
    if (style->transform_scale == 1.0f &&
        std::abs(style->transform_scale_x - style->transform_scale_y) <
            0.0001f) {
      style->transform_scale = style->transform_scale_x;
    }
  }

  void parse_individual_translate(const std::string& value,
                                  ComputedStyle* style) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty() || lowered == "none") {
      style->transform_x = 0.0f;
      style->transform_y = 0.0f;
      return;
    }

    const auto args = split_transform_arguments(value);
    if (args.empty()) {
      return;
    }
    style->transform_x = parse_length(args[0]);
    style->transform_y = args.size() > 1 ? parse_length(args[1]) : 0.0f;
  }

  void parse_individual_scale(const std::string& value, ComputedStyle* style) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty() || lowered == "none") {
      style->transform_scale = 1.0f;
      style->transform_scale_x = 1.0f;
      style->transform_scale_y = 1.0f;
      return;
    }

    const auto args = split_transform_arguments(value);
    if (args.empty()) {
      return;
    }
    const float sx = std::stof(args[0]);
    const float sy = args.size() > 1 ? std::stof(args[1]) : sx;
    style->transform_scale = sx == sy ? sx : 1.0f;
    style->transform_scale_x = sx;
    style->transform_scale_y = sy;
    sync_uniform_transform_scale(style);
  }

  void parse_individual_rotate(const std::string& value, ComputedStyle* style) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty() || lowered == "none") {
      style->transform_rotate = 0.0f;
      return;
    }

    const auto args = split_transform_arguments(value);
    if (args.empty()) {
      return;
    }
    style->transform_rotate = parse_angle_degrees(args.back());
  }

  void parse_transform_origin(const std::string& value, ComputedStyle* style) {
    style->transform_origin_x = 0.5f;
    style->transform_origin_y = 0.5f;
    style->transform_origin_x_percent = true;
    style->transform_origin_y_percent = true;

    const auto tokens = split_css_tokens(value);
    if (tokens.empty()) {
      return;
    }

    const auto apply_component = [this](const std::string& token, bool horizontal,
                                        float& out_value, bool& out_percent) -> bool {
      const std::string lowered = to_lower_copy(trim_copy(token));
      if (lowered == "center") {
        out_value = 0.5f;
        out_percent = true;
        return true;
      }
      if (horizontal) {
        if (lowered == "left") {
          out_value = 0.0f;
          out_percent = true;
          return true;
        }
        if (lowered == "right") {
          out_value = 1.0f;
          out_percent = true;
          return true;
        }
      } else {
        if (lowered == "top") {
          out_value = 0.0f;
          out_percent = true;
          return true;
        }
        if (lowered == "bottom") {
          out_value = 1.0f;
          out_percent = true;
          return true;
        }
      }
      if (!lowered.empty() && lowered.back() == '%') {
        out_value =
            std::clamp(std::stof(lowered.substr(0, lowered.size() - 1)) / 100.0f,
                       0.0f, 1.0f);
        out_percent = true;
        return true;
      }
      out_value = parse_length(lowered);
      out_percent = false;
      return true;
    };

    if (tokens.size() == 1) {
      const std::string lowered = to_lower_copy(trim_copy(tokens[0]));
      if (lowered == "top" || lowered == "bottom") {
        apply_component(tokens[0], false, style->transform_origin_y,
                        style->transform_origin_y_percent);
      } else {
        apply_component(tokens[0], true, style->transform_origin_x,
                        style->transform_origin_x_percent);
      }
      return;
    }

    apply_component(tokens[0], true, style->transform_origin_x,
                    style->transform_origin_x_percent);
    apply_component(tokens[1], false, style->transform_origin_y,
                    style->transform_origin_y_percent);
  }

  void parse_outline(const std::string& value, ComputedStyle* style) {
    if (value.empty() || value == "none") {
      style->outline_width = 0.0f;
      style->outline_offset = 0.0f;
      style->outline_color = Color(0.0f, 0.0f, 0.0f, 0.0f);
      style->outline_style = BorderStyle::None;
      return;
    }

    for (const auto& token : split_css_tokens(value)) {
      if (is_border_style_token(token)) {
        style->outline_style = parse_border_style_token(token);
        continue;
      }
      if (is_color_value_token(token)) {
        style->outline_color =
            parse_style_color(token, style, style->outline_color);
      } else {
        style->outline_width =
            parse_border_width_token(to_lower_copy(trim_copy(token)));
      }
    }
  }

  void parse_outline_style(const std::string& value, ComputedStyle* style) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty()) {
      return;
    }
    style->outline_style = parse_border_style_token(lowered);
    if (lowered == "none" || lowered == "hidden") {
      style->outline_width = 0.0f;
      style->outline_offset = 0.0f;
      style->outline_color = Color(0.0f, 0.0f, 0.0f, 0.0f);
    }
  }

  void parse_ring(const std::string& value, ComputedStyle* style) {
    if (value.empty() || value == "none") {
      style->ring_width = 0.0f;
      style->ring_offset = 0.0f;
      style->ring_color = Color(0.0f, 0.0f, 0.0f, 0.0f);
      return;
    }

    bool width_set = false;
    for (const auto& token : split_css_tokens(value)) {
      if (is_color_value_token(token)) {
        style->ring_color = parse_style_color(token, style, style->ring_color);
      } else if (!width_set) {
        style->ring_width = parse_length(token);
        width_set = true;
      } else {
        style->ring_offset = parse_length(token);
      }
    }
  }

  bool is_text_decoration_line_token(const std::string& token) const {
    return token == "none" || token == "underline" || token == "line-through" ||
           token == "overline";
  }

  bool is_text_decoration_thickness_token(const std::string& token) const {
    if (token == "auto" || token == "from-font") {
      return true;
    }
    if (!token.empty() &&
        (std::isdigit(static_cast<unsigned char>(token.front())) ||
         token.front() == '-' || token.front() == '.')) {
      return true;
    }
    return false;
  }

  LineHeight parse_line_height(const std::string& raw) {
    const std::string lowered = to_lower_copy(trim_copy(raw));
    if (lowered.empty() || lowered == "normal" || lowered == "initial" ||
        lowered == "unset") {
      return {};
    }
    if (lowered.back() == '%') {
      return {LineHeightKind::Percentage,
              std::strtof(lowered.substr(0, lowered.size() - 1).c_str(), nullptr)};
    }
    if (lowered.size() >= 2 && lowered.compare(lowered.size() - 2, 2, "px") == 0) {
      return {LineHeightKind::Length,
              std::strtof(lowered.substr(0, lowered.size() - 2).c_str(), nullptr)};
    }
    if (lowered.size() >= 3 && lowered.compare(lowered.size() - 3, 3, "rem") == 0) {
      return {LineHeightKind::Length,
              16.0f * std::strtof(lowered.substr(0, lowered.size() - 3).c_str(), nullptr)};
    }
    if (lowered.size() >= 2 && lowered.compare(lowered.size() - 2, 2, "em") == 0) {
      return {LineHeightKind::Em,
              std::strtof(lowered.substr(0, lowered.size() - 2).c_str(), nullptr)};
    }
    const float numeric = std::strtof(lowered.c_str(), nullptr);
    return numeric > 0.0f ? LineHeight{LineHeightKind::Number, numeric} : LineHeight{};
  }

  TextLength parse_text_length(const std::string& lowered) {
    if (lowered.empty() || lowered == "auto" || lowered == "from-font" ||
        lowered == "initial" || lowered == "unset") {
      return {};
    }
    if (lowered.back() == '%') {
      return {TextLengthKind::Percentage,
              std::strtof(lowered.substr(0, lowered.size() - 1).c_str(), nullptr)};
    }
    return {TextLengthKind::Length, parse_length(lowered)};
  }

  BorderStyle parse_text_decoration_style(const std::string& token) const {
    if (token == "dashed") return BorderStyle::Dashed;
    if (token == "dotted") return BorderStyle::Dotted;
    if (token == "double") return BorderStyle::Double;
    if (token == "wavy") return BorderStyle::Wavy;
    if (token == "none") return BorderStyle::None;
    return BorderStyle::Solid;
  }

  ObjectPosition parse_object_position(const std::string& raw) {
    const std::string lowered = to_lower_copy(trim_copy(raw));
    if (lowered.empty() || lowered == "initial" || lowered == "unset") {
      return {};
    }
    const auto tokens = split_css_tokens(lowered);
    if (tokens.empty()) {
      return {};
    }

    const auto is_horizontal = [](const std::string& t) {
      return t == "left" || t == "right";
    };
    const auto is_vertical = [](const std::string& t) {
      return t == "top" || t == "bottom";
    };
    const auto is_offset = [](const std::string& t) {
      if (t.empty()) return false;
      char* end = nullptr;
      std::strtof(t.c_str(), &end);
      if (end == t.c_str()) return false;
      const std::string suffix = end ? std::string(end) : std::string();
      return suffix.empty() || suffix == "px" || suffix == "%" ||
             suffix == "rem" || suffix == "em";
    };
    const auto parse_keyword = [](const std::string& t,
                                  bool horizontal) -> std::optional<ObjectPositionAxis> {
      if (t == "center") return ObjectPositionAxis{};
      if (horizontal) {
        if (t == "left") return ObjectPositionAxis{ObjectPositionEdge::Start, 0.0f, false, false};
        if (t == "right") return ObjectPositionAxis{ObjectPositionEdge::End, 0.0f, false, false};
      } else {
        if (t == "top") return ObjectPositionAxis{ObjectPositionEdge::Start, 0.0f, false, false};
        if (t == "bottom") return ObjectPositionAxis{ObjectPositionEdge::End, 0.0f, false, false};
      }
      return std::nullopt;
    };
    const auto parse_offset = [this](const std::string& t) {
      ObjectPositionAxis axis{ObjectPositionEdge::Start, 0.0f, true, false};
      axis.offset_is_percent = !t.empty() && t.back() == '%';
      axis.offset = axis.offset_is_percent ? std::strtof(t.c_str(), nullptr) : parse_length(t);
      return axis;
    };
    const auto parse_axis = [&](const std::string& t, bool horizontal) {
      if (const auto kw = parse_keyword(t, horizontal)) return *kw;
      if (is_offset(t)) return parse_offset(t);
      return ObjectPositionAxis{};
    };

    ObjectPosition result;
    if (tokens.size() == 1) {
      const auto& token = tokens[0];
      if (token == "left" || token == "right") {
        result.x = parse_axis(token, true);
      } else if (token == "top" || token == "bottom") {
        result.y = parse_axis(token, false);
      } else {
        result.x = parse_axis(token, true);
      }
    } else if (tokens.size() == 2 && is_horizontal(tokens[0]) && is_offset(tokens[1])) {
      result.x = *parse_keyword(tokens[0], true);
      const ObjectPositionAxis offset = parse_offset(tokens[1]);
      result.x.offset = offset.offset;
      result.x.has_offset = true;
      result.x.offset_is_percent = offset.offset_is_percent;
    } else if (tokens.size() == 2 && is_vertical(tokens[0]) && is_offset(tokens[1])) {
      result.y = *parse_keyword(tokens[0], false);
      const ObjectPositionAxis offset = parse_offset(tokens[1]);
      result.y.offset = offset.offset;
      result.y.has_offset = true;
      result.y.offset_is_percent = offset.offset_is_percent;
    } else if (tokens.size() >= 3) {
      size_t index = 0;
      while (index < tokens.size()) {
        const std::string& token = tokens[index];
        const bool horiz = is_horizontal(token);
        const bool vert = is_vertical(token);
        if (!horiz && !vert) break;
        ObjectPositionAxis axis = *parse_keyword(token, horiz);
        if (index + 1 < tokens.size() && is_offset(tokens[index + 1])) {
          const ObjectPositionAxis offset = parse_offset(tokens[index + 1]);
          axis.offset = offset.offset;
          axis.has_offset = true;
          axis.offset_is_percent = offset.offset_is_percent;
          index += 2;
        } else {
          ++index;
        }
        if (horiz) result.x = axis;
        else result.y = axis;
      }
    } else {
      if (is_vertical(tokens[0]) && is_horizontal(tokens[1])) {
        result.y = parse_axis(tokens[0], false);
        result.x = parse_axis(tokens[1], true);
      } else {
        result.x = parse_axis(tokens[0], true);
        result.y = parse_axis(tokens[1], false);
      }
    }
    return result;
  }

  void apply_pseudo_property(DeclarationTarget target, const std::string& prop,
                             const std::string& raw_value, ComputedStyle* style) {
    if (!style) return;
    const std::string value = style->resolve_variable_value(raw_value);
    const std::string keyword = to_lower_copy(trim_copy(value));
    const auto assign_optional_color = [&](std::optional<Color>& slot) {
      if (keyword.empty() || keyword == "auto" || keyword == "initial" ||
          keyword == "unset") {
        slot.reset();
      } else if (keyword != "inherit") {
        slot = parse_style_color(value, style, style->text_color);
      }
    };
    if (target == DeclarationTarget::Placeholder) {
      if (prop == "color") assign_optional_color(style->placeholder_color);
    } else if (target == DeclarationTarget::Selection) {
      if (prop == "color") assign_optional_color(style->selection_color);
      else if (prop == "background-color" || prop == "background")
        assign_optional_color(style->selection_background_color);
    } else if (target == DeclarationTarget::Before ||
               target == DeclarationTarget::After) {
      auto& slot = target == DeclarationTarget::Before ? style->before_pseudo
                                                       : style->after_pseudo;
      if (!slot) slot.emplace();
      PseudoElementStyle& pseudo = *slot;
      if (prop == "color") {
        assign_optional_color(pseudo.color);
      } else if (prop == "background-color" || prop == "background") {
        assign_optional_color(pseudo.background_color);
      } else if (prop == "border-color") {
        assign_optional_color(pseudo.border_color);
      } else if (prop == "border") {
        bool hidden_style = false;
        for (const auto& token : split_css_tokens(value)) {
          if (is_border_style_token(token)) {
            hidden_style = hidden_style || is_border_style_hidden(token);
            continue;
          }
          if (is_color_value_token(token)) {
            pseudo.border_color =
                parse_style_color(token, style, style->text_color);
            continue;
          }
          pseudo.border_width = token;
        }
        if (hidden_style) {
          pseudo.border_width = "0";
        }
      } else if (prop == "content") {
        if (keyword == "none" || keyword == "normal") {
          pseudo.has_content = false;
          pseudo.content.clear();
        } else {
          pseudo.has_content = true;
          pseudo.content = strip_quotes_copy(value);
        }
      } else if (prop == "display") {
        pseudo.display = trim_copy(value);
      } else if (prop == "border-width") {
        pseudo.border_width = trim_copy(value);
      } else if (prop == "border-radius") {
        pseudo.border_radius = trim_copy(value);
      } else if (prop == "opacity") {
        pseudo.opacity = trim_copy(value);
      } else if (prop == "width") {
        pseudo.width = trim_copy(value);
      } else if (prop == "height") {
        pseudo.height = trim_copy(value);
      } else if (prop == "left") {
        pseudo.left = trim_copy(value);
      } else if (prop == "right") {
        pseudo.right = trim_copy(value);
      } else if (prop == "top") {
        pseudo.top = trim_copy(value);
      } else if (prop == "bottom") {
        pseudo.bottom = trim_copy(value);
      } else if (prop == "inset") {
        pseudo.inset = trim_copy(value);
      } else if (prop == "inset-x") {
        const std::string trimmed = trim_copy(value);
        pseudo.left = trimmed;
        pseudo.right = trimmed;
      } else if (prop == "inset-y") {
        const std::string trimmed = trim_copy(value);
        pseudo.top = trimmed;
        pseudo.bottom = trimmed;
      } else if (prop == "font-size") {
        pseudo.font_size = trim_copy(value);
      }
    }
  }

  bool is_text_decoration_style_token(const std::string& token) const {
    return token == "solid" || token == "dashed" || token == "dotted" ||
           token == "double" || token == "wavy";
  }

  void assign_text_decoration_line(const std::string& value, ComputedStyle* style) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty()) {
      return;
    }
    if (lowered == "none") {
      style->text_decoration.lines = TextDecorationNone;
      return;
    }

    uint8_t lines = TextDecorationNone;
    for (const auto& token : split_css_tokens(lowered)) {
      if (token == "underline") lines |= TextDecorationUnderline;
      else if (token == "overline") lines |= TextDecorationOverline;
      else if (token == "line-through") lines |= TextDecorationLineThrough;
    }
    style->text_decoration.lines = lines;
  }

  void parse_text_decoration(const std::string& value, ComputedStyle* style) {
    const std::string lowered = to_lower_copy(trim_copy(value));
    if (lowered.empty()) {
      return;
    }
    if (lowered == "none") {
      style->text_decoration.lines = TextDecorationNone;
      style->text_decoration.color.reset();
      style->text_decoration.style = BorderStyle::Solid;
      style->text_decoration.thickness = {};
      return;
    }

    uint8_t lines = TextDecorationNone;
    std::optional<Color> color_value;
    std::optional<BorderStyle> style_value;
    std::optional<TextLength> thickness_value;
    for (const auto& token : split_css_tokens(lowered)) {
      if (is_text_decoration_line_token(token)) {
        if (token == "underline") lines |= TextDecorationUnderline;
        else if (token == "overline") lines |= TextDecorationOverline;
        else if (token == "line-through") lines |= TextDecorationLineThrough;
        continue;
      }
      if (!color_value && is_color_value_token(token)) {
        color_value = parse_style_color(token, style);
        continue;
      }
      if (!style_value && is_text_decoration_style_token(token)) {
        style_value = parse_text_decoration_style(token);
        continue;
      }
      if (!thickness_value && is_text_decoration_thickness_token(token)) {
        thickness_value = parse_text_length(token);
      }
    }

    style->text_decoration.lines = lines;
    if (color_value) {
      style->text_decoration.color = *color_value;
    }
    if (style_value) {
      style->text_decoration.style = *style_value;
    }
    if (thickness_value) {
      style->text_decoration.thickness = *thickness_value;
    }
  }

  bool is_border_style_token(const std::string& token) const {
    return token == "none" || token == "hidden" || token == "solid" ||
           token == "dashed" || token == "dotted" || token == "double" ||
           token == "groove" || token == "ridge" || token == "inset" ||
           token == "outset";
  }

  bool is_border_style_hidden(const std::string& token) const {
    return token == "none" || token == "hidden";
  }

  float parse_border_width_token(const std::string& token) {
    if (token == "thin") return 1.0f;
    if (token == "medium") return 3.0f;
    if (token == "thick") return 5.0f;
    return parse_length(token);
  }

  BorderStyle parse_border_style_token(const std::string& token) {
    if (token == "none" || token == "hidden") return BorderStyle::None;
    if (token == "dashed") return BorderStyle::Dashed;
    if (token == "dotted") return BorderStyle::Dotted;
    if (token == "double") return BorderStyle::Double;
    if (token == "groove") return BorderStyle::Groove;
    if (token == "ridge") return BorderStyle::Ridge;
    if (token == "inset") return BorderStyle::Inset;
    if (token == "outset") return BorderStyle::Outset;
    return BorderStyle::Solid;
  }

  void set_border_width_for_side(float widths[4], int side, float value) {
    if (side >= 0 && side < 4) {
      widths[side] = value;
      return;
    }

    widths[0] = widths[1] = widths[2] = widths[3] = value;
  }

  void set_border_style_for_side(BorderStyle styles[4], int side,
                                 BorderStyle value) {
    if (side >= 0 && side < 4) {
      styles[side] = value;
      return;
    }

    styles[0] = styles[1] = styles[2] = styles[3] = value;
  }

  void set_border_color_for_side(ComputedStyle* style, int side,
                                 const Color& value) {
    if (!style) {
      return;
    }

    style->has_border_side_colors = true;
    if (side >= 0 && side < 4) {
      style->border_color = value;
      style->border_colors[side] = value;
      return;
    }

    style->border_color = value;
    style->border_colors[0] = value;
    style->border_colors[1] = value;
    style->border_colors[2] = value;
    style->border_colors[3] = value;
  }

  void parse_border_color_list(const std::string& value, ComputedStyle* style) {
    if (!style) {
      return;
    }

    // gUIkits custom properties historically serialize a single RGBA color as
    // four comma-separated channels. Treat that form as one color before
    // applying the standard one-to-four border-color list grammar.
    if (split_top_level_csv(value).size() == 4) {
      const Color color = parse_style_color(value, style, style->border_color);
      style->has_border_side_colors = true;
      style->border_color = color;
      for (Color& side_color : style->border_colors) {
        side_color = color;
      }
      return;
    }

    const auto tokens = split_css_tokens(value);
    if (tokens.empty() || tokens.size() > 4) {
      return;
    }
    for (const auto& token : tokens) {
      if (!is_color_value_token(token)) {
        return;
      }
    }

    Color colors[4];
    colors[0] = parse_style_color(tokens[0], style, style->border_color);
    if (tokens.size() == 1) {
      colors[1] = colors[2] = colors[3] = colors[0];
    } else if (tokens.size() == 2) {
      colors[1] = parse_style_color(tokens[1], style, style->border_color);
      colors[2] = colors[0];
      colors[3] = colors[1];
    } else if (tokens.size() == 3) {
      colors[1] = parse_style_color(tokens[1], style, style->border_color);
      colors[2] = parse_style_color(tokens[2], style, style->border_color);
      colors[3] = colors[1];
    } else {
      colors[1] = parse_style_color(tokens[1], style, style->border_color);
      colors[2] = parse_style_color(tokens[2], style, style->border_color);
      colors[3] = parse_style_color(tokens[3], style, style->border_color);
    }

    style->has_border_side_colors = true;
    style->border_color = colors[0];
    for (size_t i = 0; i < 4; ++i) {
      style->border_colors[i] = colors[i];
    }
  }

  template <typename Fn>
  void apply_border_to_sides(std::initializer_list<int> sides, Fn&& fn) {
    for (const int side : sides) {
      fn(side);
    }
  }

  void parse_logical_border_width_pair(const std::string& value,
                                       ComputedStyle* style, int start_side,
                                       int end_side) {
    if (!style) {
      return;
    }
    const auto values = split_css_tokens(value);
    if (values.empty()) {
      return;
    }
    set_border_width_for_side(
        style->border_width, start_side,
        parse_border_width_token(to_lower_copy(trim_copy(values[0]))));
    set_border_width_for_side(
        style->border_width, end_side,
        parse_border_width_token(to_lower_copy(trim_copy(
            values.size() > 1 ? values[1] : values[0]))));
  }

  void parse_logical_border_style_single(const std::string& value,
                                         ComputedStyle* style, int side) {
    if (!style) {
      return;
    }
    const std::string lowered = to_lower_copy(trim_copy(value));
    set_border_style_for_side(style->border_style, side,
                              parse_border_style_token(lowered));
    if (is_border_style_hidden(lowered)) {
      set_border_width_for_side(style->border_width, side, 0.0f);
    }
  }

  void parse_logical_border_style_pair(const std::string& value,
                                       ComputedStyle* style, int start_side,
                                       int end_side) {
    const auto values = split_css_tokens(value);
    if (values.empty()) {
      return;
    }
    parse_logical_border_style_single(values[0], style, start_side);
    parse_logical_border_style_single(values.size() > 1 ? values[1] : values[0],
                                      style, end_side);
  }

  void parse_logical_border_color_pair(const std::string& value,
                                       ComputedStyle* style, int start_side,
                                       int end_side) {
    if (!style) {
      return;
    }
    const auto values = split_css_tokens(value);
    if (values.empty()) {
      return;
    }
    set_border_color_for_side(
        style, start_side,
        parse_style_color(values[0], style, style->border_color));
    set_border_color_for_side(
        style, end_side,
        parse_style_color(values.size() > 1 ? values[1] : values[0], style,
                          style->border_color));
  }

  bool apply_logical_size_property(const std::string& property,
                                   const std::string& value,
                                   ComputedStyle* style) {
    if (!style) {
      return false;
    }

    if (property == "inline-size") {
      assign_size(value, style->width_size, style->width,
                  style->width_is_percent);
      return true;
    }
    if (property == "block-size") {
      assign_size(value, style->height_size, style->height,
                  style->height_is_percent);
      return true;
    }
    if (property == "min-inline-size") {
      assign_constraint_size(value, style->layout.min_width);
      return true;
    }
    if (property == "max-inline-size") {
      assign_constraint_size(value, style->layout.max_width);
      return true;
    }
    if (property == "min-block-size") {
      assign_constraint_size(value, style->layout.min_height);
      return true;
    }
    if (property == "max-block-size") {
      assign_constraint_size(value, style->layout.max_height);
      return true;
    }

    return false;
  }

  bool apply_logical_border_property(const std::string& property,
                                     const std::string& value,
                                     ComputedStyle* style) {
    if (!style) {
      return false;
    }

    const int inline_start = style->direction == Direction::Rtl ? 1 : 3;
    const int inline_end = style->direction == Direction::Rtl ? 3 : 1;

    if (property == "border-inline-width") {
      parse_logical_border_width_pair(value, style, inline_start, inline_end);
      return true;
    }
    if (property == "border-inline-start-width") {
      set_border_width_for_side(
          style->border_width, inline_start,
          parse_border_width_token(to_lower_copy(trim_copy(value))));
      return true;
    }
    if (property == "border-inline-end-width") {
      set_border_width_for_side(
          style->border_width, inline_end,
          parse_border_width_token(to_lower_copy(trim_copy(value))));
      return true;
    }
    if (property == "border-block-width") {
      parse_logical_border_width_pair(value, style, 0, 2);
      return true;
    }
    if (property == "border-block-start-width") {
      set_border_width_for_side(
          style->border_width, 0,
          parse_border_width_token(to_lower_copy(trim_copy(value))));
      return true;
    }
    if (property == "border-block-end-width") {
      set_border_width_for_side(
          style->border_width, 2,
          parse_border_width_token(to_lower_copy(trim_copy(value))));
      return true;
    }

    if (property == "border-inline-style") {
      parse_logical_border_style_pair(value, style, inline_start, inline_end);
      return true;
    }
    if (property == "border-inline-start-style") {
      parse_logical_border_style_single(value, style, inline_start);
      return true;
    }
    if (property == "border-inline-end-style") {
      parse_logical_border_style_single(value, style, inline_end);
      return true;
    }
    if (property == "border-block-style") {
      parse_logical_border_style_pair(value, style, 0, 2);
      return true;
    }
    if (property == "border-block-start-style") {
      parse_logical_border_style_single(value, style, 0);
      return true;
    }
    if (property == "border-block-end-style") {
      parse_logical_border_style_single(value, style, 2);
      return true;
    }

    if (property == "border-inline-color") {
      parse_logical_border_color_pair(value, style, inline_start, inline_end);
      return true;
    }
    if (property == "border-inline-start-color") {
      set_border_color_for_side(
          style, inline_start,
          parse_style_color(value, style, style->border_color));
      return true;
    }
    if (property == "border-inline-end-color") {
      set_border_color_for_side(
          style, inline_end,
          parse_style_color(value, style, style->border_color));
      return true;
    }
    if (property == "border-block-color") {
      parse_logical_border_color_pair(value, style, 0, 2);
      return true;
    }
    if (property == "border-block-start-color") {
      set_border_color_for_side(
          style, 0, parse_style_color(value, style, style->border_color));
      return true;
    }
    if (property == "border-block-end-color") {
      set_border_color_for_side(
          style, 2, parse_style_color(value, style, style->border_color));
      return true;
    }

    return false;
  }

  void parse_border_shorthand(const std::string& value, ComputedStyle* style,
                              int side = -1) {
    if (value.empty()) {
      return;
    }

    float parsed_width = 0.0f;
    bool width_set = false;
    bool hidden_style = false;
    bool saw_style = false;
    BorderStyle parsed_style = BorderStyle::Solid;

    for (const auto& token : split_css_tokens(value)) {
      if (is_border_style_token(token)) {
        parsed_style = parse_border_style_token(token);
        saw_style = true;
        hidden_style = hidden_style || is_border_style_hidden(token);
        continue;
      }

      if (is_color_value_token(token)) {
        set_border_color_for_side(
            style, side, parse_style_color(token, style, style->border_color));
        continue;
      }

      parsed_width = parse_border_width_token(token);
      width_set = true;
    }

    if (hidden_style) {
      set_border_width_for_side(style->border_width, side, 0.0f);
      set_border_style_for_side(style->border_style, side, BorderStyle::None);
      return;
    }

    if (width_set) {
      set_border_width_for_side(style->border_width, side, parsed_width);
    }
    if (saw_style) {
      set_border_style_for_side(style->border_style, side, parsed_style);
    }
  }

  void parse_border_style(const std::string& value, ComputedStyle* style) {
    const auto tokens = split_css_tokens(value);
    if (tokens.empty()) {
      return;
    }

    std::string sides[4];
    if (tokens.size() == 1) {
      sides[0] = sides[1] = sides[2] = sides[3] = tokens[0];
    } else if (tokens.size() == 2) {
      sides[0] = sides[2] = tokens[0];
      sides[1] = sides[3] = tokens[1];
    } else if (tokens.size() == 3) {
      sides[0] = tokens[0];
      sides[1] = sides[3] = tokens[1];
      sides[2] = tokens[2];
    } else {
      sides[0] = tokens[0];
      sides[1] = tokens[1];
      sides[2] = tokens[2];
      sides[3] = tokens[3];
    }

    for (int i = 0; i < 4; ++i) {
      style->border_style[i] = parse_border_style_token(sides[i]);
      if (is_border_style_hidden(sides[i])) {
        style->border_width[i] = 0.0f;
      }
    }
  }

  void parse_box_values(const std::string &value, float out[4]) {
    std::vector<float> values;
    for (const auto& token : split_css_tokens(value)) {
      values.push_back(parse_length(token));
    }
    if (values.empty())
      return;
    if (values.size() == 1) {
      out[0] = out[1] = out[2] = out[3] = values[0];
    } else if (values.size() == 2) {
      out[0] = out[2] = values[0];
      out[1] = out[3] = values[1];
    } else if (values.size() == 3) {
      out[0] = values[0];
      out[1] = out[3] = values[1];
      out[2] = values[2];
    } else {
      out[0] = values[0];
      out[1] = values[1];
      out[2] = values[2];
      out[3] = values[3];
    }
  }

  void parse_border_width_values(const std::string& value, float out[4]) {
    std::vector<float> values;
    for (const auto& token : split_css_tokens(value)) {
      values.push_back(parse_border_width_token(to_lower_copy(trim_copy(token))));
    }
    if (values.empty())
      return;
    if (values.size() == 1) {
      out[0] = out[1] = out[2] = out[3] = values[0];
    } else if (values.size() == 2) {
      out[0] = out[2] = values[0];
      out[1] = out[3] = values[1];
    } else if (values.size() == 3) {
      out[0] = values[0];
      out[1] = out[3] = values[1];
      out[2] = values[2];
    } else {
      out[0] = values[0];
      out[1] = values[1];
      out[2] = values[2];
      out[3] = values[3];
    }
  }

private:
  const Element* current_element_ = nullptr;
  std::unordered_map<const Element*, ContainerRegistration>*
      container_registrations_ = nullptr;
};

} // namespace

bool is_border_style_token(const std::string& token) {
  return token == "solid" || token == "dashed" || token == "dotted" ||
         token == "double" || token == "groove" || token == "ridge" ||
         token == "inset" || token == "outset" || token == "none" ||
         token == "hidden";
}

bool is_border_style_hidden(const std::string& token) {
  return token == "none" || token == "hidden";
}

Color parse_css_color(const std::string& value) {
  StylePropertyApplier applier(nullptr, nullptr);
  return applier.parse_color(value);
}

void apply_css_property(
    const std::string& prop, const std::string& raw_value,
    ComputedStyle* style, const Element* current_element,
    std::unordered_map<const Element*, ContainerRegistration>*
        container_registrations) {
  StylePropertyApplier applier(current_element, container_registrations);
  applier.apply_property(prop, raw_value, style);
}

void apply_pseudo_css_property(
    DeclarationTarget target, const std::string& prop,
    const std::string& raw_value, ComputedStyle* style) {
  StylePropertyApplier applier(nullptr, nullptr);
  applier.apply_pseudo_property(target, prop, raw_value, style);
}

} // namespace style_detail
} // namespace gUIkits
