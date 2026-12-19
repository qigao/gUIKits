// Text stylesheet reader for compatibility builds and the designer.
  std::pair<size_t, size_t> source_position(const char* position) const {
    if (!active_source_css_ || !position || active_source_css_->empty()) {
      return {0, 0};
    }
    const auto* begin = active_source_css_->data();
    const auto* end = begin + active_source_css_->size();
    if (position < begin || position > end) {
      return {0, 0};
    }
    const size_t offset = static_cast<size_t>(position - begin);
    size_t line = 1;
    size_t column = 1;
    for (size_t i = 0; i < offset; ++i) {
      if ((*active_source_css_)[i] == '\n') {
        ++line;
        column = 1;
      } else {
        ++column;
      }
    }
    return {line, column};
  }

  void add_diagnostic(CssDiagnosticSeverity severity,
                      const std::string& selector,
                      const std::string& property,
                      const std::string& value,
                      const std::string& message,
                      const char* position = nullptr) {
    if (!active_diagnostics_ || active_stylesheet_id_ != collect_diagnostics_for_) {
      return;
    }
    const auto [line, column] = source_position(position);
    active_diagnostics_->push_back({severity, active_source_, line, column,
                                    selector, property, value, message});
  }

  static bool starts_with_at_rule_keyword(const std::string& css, size_t pos,
                                          const std::string& keyword) {
    if (pos + keyword.size() > css.size()) {
      return false;
    }
    for (size_t i = 0; i < keyword.size(); ++i) {
      if (std::tolower(static_cast<unsigned char>(css[pos + i])) !=
          std::tolower(static_cast<unsigned char>(keyword[i]))) {
        return false;
      }
    }
    return true;
  }

  static bool starts_with_media_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@media");
  }

  static bool starts_with_container_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@container");
  }

  static bool starts_with_supports_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@supports");
  }

  static bool starts_with_keyframes_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@keyframes") ||
           starts_with_at_rule_keyword(css, pos, "@-webkit-keyframes");
  }

  static bool has_outer_parentheses(const std::string& expr) {
    if (expr.size() < 2 || expr.front() != '(' || expr.back() != ')') {
      return false;
    }
    int depth = 0;
    for (size_t i = 0; i < expr.size(); ++i) {
      if (expr[i] == '(') {
        ++depth;
      } else if (expr[i] == ')') {
        --depth;
        if (depth == 0 && i + 1 < expr.size()) {
          return false;
        }
      }
      if (depth < 0) {
        return false;
      }
    }
    return depth == 0;
  }

  static bool split_supports_expression(const std::string& expr,
                                        const std::string& op,
                                        std::vector<std::string>& parts) {
    const std::string lowered = to_lower_copy(expr);
    const std::string needle = " " + op + " ";
    std::string current;
    int paren_depth = 0;

    for (size_t i = 0; i < expr.size(); ++i) {
      const char ch = expr[i];
      if (ch == '(') {
        ++paren_depth;
      } else if (ch == ')' && paren_depth > 0) {
        --paren_depth;
      }

      if (paren_depth == 0 &&
          i + needle.size() <= lowered.size() &&
          lowered.compare(i, needle.size(), needle) == 0) {
        const std::string trimmed = trim_copy(current);
        if (trimmed.empty()) {
          return false;
        }
        parts.push_back(trimmed);
        current.clear();
        i += needle.size() - 1;
        continue;
      }

      current.push_back(ch);
    }

    const std::string tail = trim_copy(current);
    if (tail.empty()) {
      return false;
    }
    parts.push_back(tail);
    return parts.size() > 1;
  }

  static bool supports_property_name(std::string property) {
    property = to_lower_copy(trim_copy(property));
    if (property.empty()) {
      return false;
    }
    if (property.rfind("--", 0) == 0) {
      return true;
    }
    if (property == "-webkit-backdrop-filter") {
      property = "backdrop-filter";
    } else if (property == "-webkit-appearance") {
      property = "appearance";
    }

    static const std::unordered_set<std::string> supported = {
        "width",        "height",        "inline-size",     "block-size",
        "aspect-ratio", "min-width",     "max-width",       "min-height",
        "max-height",   "min-inline-size","max-inline-size", "min-block-size",
        "max-block-size","padding",
        "padding-top",  "padding-right", "padding-bottom",  "padding-left",
        "padding-inline", "padding-inline-start", "padding-inline-end",
        "padding-block", "padding-block-start", "padding-block-end",
        "margin",       "margin-top",    "margin-right",    "margin-bottom",
        "margin-left",  "margin-inline", "margin-inline-start",
        "margin-inline-end", "margin-block", "margin-block-start",
        "margin-block-end", "border",        "border-top",      "border-right",
        "border-bottom","border-left",   "border-inline",   "border-inline-start",
        "border-inline-end","border-block","border-block-start","border-block-end",
        "border-style", "border-width",  "border-top-width","border-right-width",
        "border-bottom-width","border-left-width","border-top-style","border-right-style",
        "border-bottom-style","border-left-style","border-top-color","border-right-color",
        "border-bottom-color","border-left-color","border-inline-width",
        "border-inline-start-width","border-inline-end-width","border-block-width",
        "border-block-start-width","border-block-end-width","border-inline-style",
        "border-inline-start-style","border-inline-end-style","border-block-style",
        "border-block-start-style","border-block-end-style","border-inline-color",
        "border-inline-start-color","border-inline-end-color","border-block-color",
        "border-block-start-color","border-block-end-color","border-radius",
        "border-top-left-radius","border-top-right-radius",
        "border-bottom-right-radius","border-bottom-left-radius",
        "border-start-start-radius","border-start-end-radius",
        "border-end-end-radius","border-end-start-radius",
        "border-color","box-sizing",   "display",
        "position",     "inset",         "inset-x",         "inset-y",
        "inset-inline", "inset-inline-start", "inset-inline-end",
        "inset-block", "inset-block-start", "inset-block-end",
        "top",          "right",         "bottom",          "left",
        "z-index",      "flex-direction","justify-content", "align-items",
        "align-content","align-self",    "justify-items",   "justify-self",
        "place-content","place-items",   "place-self",      "gap",
        "flex-grow",    "flex-shrink",   "flex-basis",      "flex-wrap",
        "flex",         "grid-template-columns",            "grid-template-rows",
        "grid-template-areas", "grid-auto-flow","grid-auto-columns", "grid-auto-rows",
        "grid-column",  "grid-row",      "grid-area",       "row-gap",         "column-gap",
        "font-size",    "font-family",   "font-weight",     "font-style",
        "line-height",  "direction",     "unicode-bidi",    "text-align",
        "text-align-last",
        "text-decoration",
        "text-decoration-line",
        "text-decoration-color","text-decoration-style","text-decoration-thickness",
        "text-underline-offset","text-transform",
        "letter-spacing","word-spacing","text-indent","tab-size","text-shadow","font-variant-numeric","vertical-align","white-space",    "text-wrap",    "text-wrap-mode",    "text-overflow",
        "overflow-wrap","word-break",   "max-lines",    "line-clamp",
        "-webkit-line-clamp",
        "object-fit",   "object-position","caret-color",    "accent-color",
        "color",        "background-color","background-image","background-position",
        "background-position-x","background-position-y",
        "background-size","background-repeat","background-clip","background-origin",
        "background", "clip-path", "filter",
        "backdrop-filter","-webkit-backdrop-filter","cursor",      "appearance",
        "-webkit-appearance","user-select","-webkit-user-select","touch-action","color-scheme",
        "-webkit-color-scheme","opacity",
        "visibility",   "pointer-events","overflow",        "overflow-x",
        "overflow-y",   "scrollbar-width","scrollbar-color","translate",
        "scale",        "rotate",       "transform",       "transform-origin","box-shadow",
        "outline",      "outline-width", "outline-style", "outline-color",
        "outline-offset", "content",
        "ring",         "ring-width",    "ring-color",      "ring-offset",
        "ring-offset-color",
        "scroll-padding","scroll-padding-top","scroll-padding-right",
        "scroll-padding-bottom","scroll-padding-left","scroll-padding-inline",
        "scroll-padding-inline-start","scroll-padding-inline-end",
        "scroll-padding-block","scroll-padding-block-start",
        "scroll-padding-block-end","scroll-margin","scroll-margin-top",
        "scroll-margin-right","scroll-margin-bottom","scroll-margin-left",
        "scroll-margin-inline","scroll-margin-inline-start",
        "scroll-margin-inline-end","scroll-margin-block",
        "scroll-margin-block-start","scroll-margin-block-end",
        "transition",   "transition-property","transition-duration",
        "transition-delay","transition-timing-function",    "animation",
        "animation-name","animation-duration","animation-delay",
        "animation-timing-function","animation-iteration-count",
        "animation-fill-mode","animation-direction","animation-play-state",
        "container-type","container-name"};
    return supported.count(property) > 0;
  }

  static bool supports_selector_query(const std::string& query) {
    const std::string trimmed = trim_copy(query);
    if (trimmed.empty()) {
      return false;
    }
    return !parse_complex_selector(trimmed).steps.empty();
  }

  static bool evaluate_supports_condition(const std::string& raw) {
    std::string expr = trim_copy(raw);
    if (expr.empty()) {
      return false;
    }

    while (has_outer_parentheses(expr)) {
      expr = trim_copy(expr.substr(1, expr.size() - 2));
    }

    const std::string lowered = to_lower_copy(expr);
    if (lowered.rfind("not ", 0) == 0) {
      return !evaluate_supports_condition(expr.substr(4));
    }

    std::vector<std::string> parts;
    if (split_supports_expression(expr, "or", parts)) {
      for (const auto& part : parts) {
        if (evaluate_supports_condition(part)) {
          return true;
        }
      }
      return false;
    }

    parts.clear();
    if (split_supports_expression(expr, "and", parts)) {
      for (const auto& part : parts) {
        if (!evaluate_supports_condition(part)) {
          return false;
        }
      }
      return true;
    }

    const std::string atom = trim_copy(expr);
    if (atom.size() > 10 &&
        to_lower_copy(atom).rfind("selector(", 0) == 0 &&
        atom.back() == ')') {
      return supports_selector_query(atom.substr(9, atom.size() - 10));
    }

    const size_t colon = find_top_level_colon(atom);
    if (colon == std::string::npos) {
      return false;
    }
    const std::string property = trim_copy(atom.substr(0, colon));
    const std::string value = trim_copy(atom.substr(colon + 1));
    return !value.empty() && supports_property_name(property);
  }

  // Legacy stylesheet input. Delimiters in strings and function arguments
  // (including data URLs) are data, not declaration or block boundaries.
  static size_t delimiter(const std::string& text, size_t pos, const char* chars) {
    char quote = 0;
    int depth = 0;
    for (; pos < text.size(); ++pos) {
      const char ch = text[pos];
      if (ch == '\\') { ++pos; continue; }
      if (quote) { if (ch == quote) quote = 0; continue; }
      if (ch == '"' || ch == '\'') { quote = ch; continue; }
      if (ch == '(' || ch == '[') ++depth;
      else if ((ch == ')' || ch == ']') && depth) --depth;
      else if (!depth && std::strchr(chars, ch)) return pos;
    }
    return text.size();
  }

  static bool extract_at_rule_block(const std::string& css, size_t at_pos,
                                    size_t keyword_len, std::string& prelude,
                                    std::string& block, size_t& rule_end) {
    const size_t start = at_pos + keyword_len;
    const size_t open = delimiter(css, start, "{}");
    if (open == css.size() || css[open] != '{') return false;
    int depth = 1;
    size_t close = open;
    while (depth) {
      close = delimiter(css, close + 1, "{}");
      if (close == css.size()) return false;
      depth += css[close] == '{' ? 1 : -1;
    }
    prelude = trim_copy(css.substr(start, open - start));
    block = css.substr(open + 1, close - open - 1);
    rule_end = close + 1;
    return true;
  }

  void parse_declarations_from_block(const std::string& block, DeclarationList& props) {
    for (size_t i = 0; i < block.size();) {
      const auto end = delimiter(block, i, ";");
      auto decl = trim_copy(block.substr(i, end - i));
      i = end + 1;
      if (decl.empty()) continue;
      const auto colon = decl.find(':');
      auto name = trim_copy(decl.substr(0, colon));
      auto value = colon == std::string::npos ? std::string{} : trim_copy(decl.substr(colon + 1));
      const auto bang = delimiter(value, 0, "!");
      const bool important = bang < value.size() &&
          to_lower_copy(trim_copy(value.substr(bang + 1))) == "important";
      if (important) value = trim_copy(value.substr(0, bang));
      if (name.empty() || value.empty()) {
        add_diagnostic(CssDiagnosticSeverity::Error, {}, name, value, "invalid declaration");
        continue;
      }
      if (name.compare(0, 2, "--") != 0) name = to_lower_copy(name);
      props.emplace_back(std::move(name), std::move(value), important, next_declaration_order_++);
    }
  }

  void parse_declarations_from_block(const std::string& block,
                                     std::map<std::string, std::string>& props) {
    DeclarationList list;
    parse_declarations_from_block(block, list);
    for (auto& item : list) props[std::move(item.property)] = std::move(item.value);
  }

  static std::vector<float> parse_keyframe_offsets(
      const std::string& selector_text) {
    std::vector<float> offsets;
    for (const auto& token : split_selector_list(selector_text)) {
      const std::string lowered = to_lower_copy(trim_copy(token));
      if (lowered == "from") {
        offsets.push_back(0.0f);
      } else if (lowered == "to") {
        offsets.push_back(1.0f);
      } else if (!lowered.empty() && lowered.back() == '%') {
        offsets.push_back(std::stof(lowered.substr(0, lowered.size() - 1)) /
                          100.0f);
      }
    }
    return offsets;
  }

  void parse_keyframes_rule(const std::string& name, const std::string& block) {
    if (name.empty() || block.empty()) {
      return;
    }

    struct TrackBuilder {
      const detail::StylePropertyDesc* property = nullptr;
      std::map<float, TransitionValue> values;
    };
    std::map<detail::StylePropertyId, TrackBuilder> compiled_tracks;

    const auto descriptor = [](detail::StylePropertyId id) {
      return detail::style_property_descriptor(id);
    };
    const auto append_value = [&](float offset,
                                  const detail::StylePropertyDesc& property,
                                  const ComputedStyle& style) {
      TransitionValue value;
      if (detail::style_value_type_matches(property.type,
                                           &cmeta_type_float)) {
        float scalar = 0.0f;
        if (!detail::style_property_read(property, style, &cmeta_type_float,
                                         &scalar)) {
          return false;
        }
        value = {&cmeta_type_float, TransitionStorage{scalar}};
      } else if (detail::style_value_type_matches(
                     property.type, &gUIkits::graphics::cmeta_type_color)) {
        Color color;
        if (!detail::style_property_read(
                property, style, &gUIkits::graphics::cmeta_type_color, &color)) {
          return false;
        }
        value = {&gUIkits::graphics::cmeta_type_color, TransitionStorage{color}};
      } else {
        return false;
      }

      auto& track = compiled_tracks[property.id];
      track.property = &property;
      track.values[offset] = std::move(value);
      return true;
    };
    const auto report_invalid = [&](const std::string& property,
                                    const std::string& value) {
      add_diagnostic(CssDiagnosticSeverity::Error, "@keyframes " + name,
                     property, value,
                     "invalid value for typed animation property");
    };
    const auto is_concrete_length = [](const std::string& token) {
      return detail::parse_css_context_independent_length_literal(token)
          .is_concrete();
    };
    const auto is_concrete_number = [](const std::string& token) {
      return detail::parse_css_number_literal(token).is_concrete();
    };
    const auto is_concrete_angle = [](const std::string& token) {
      return detail::parse_css_angle_literal(token).is_concrete();
    };
    const auto valid_transform = [&](const std::string& raw_value) {
      const std::string value = trim_copy(raw_value);
      if (to_lower_copy(value) == "none") {
        return true;
      }

      bool parsed_function = false;
      size_t position = 0;
      while (position < value.size()) {
        position = skip_selector_ws(value, position);
        if (position >= value.size()) {
          break;
        }
        const std::string function =
            to_lower_copy(parse_identifier_token(value, position));
        position = skip_selector_ws(value, position);
        if (function.empty() || position >= value.size() ||
            value[position] != '(') {
          return false;
        }
        const std::string inner =
            parse_balanced_token(value, position, '(', ')');
        const auto args = split_transform_arguments(inner);
        const auto all_lengths = [&] {
          return std::all_of(args.begin(), args.end(), is_concrete_length);
        };
        const auto all_numbers = [&] {
          return std::all_of(args.begin(), args.end(), is_concrete_number);
        };

        bool valid = false;
        if (function == "translate") {
          valid = args.size() >= 1 && args.size() <= 2 && all_lengths();
        } else if (function == "translate3d") {
          valid = args.size() == 3 && is_concrete_length(args[0]) &&
                  is_concrete_length(args[1]) && is_concrete_number(args[2]);
        } else if (function == "translatex" || function == "translatey") {
          valid = args.size() == 1 && is_concrete_length(args[0]);
        } else if (function == "scale") {
          valid = args.size() >= 1 && args.size() <= 2 && all_numbers();
        } else if (function == "scale3d") {
          valid = args.size() == 3 && all_numbers();
        } else if (function == "scalex" || function == "scaley") {
          valid = args.size() == 1 && is_concrete_number(args[0]);
        } else if (function == "rotate" || function == "rotatez") {
          valid = args.size() == 1 && is_concrete_angle(args[0]);
        } else if (function == "matrix") {
          valid = args.size() == 6 && is_concrete_number(args[0]) &&
                  is_concrete_number(args[1]) &&
                  is_concrete_number(args[2]) &&
                  is_concrete_number(args[3]) &&
                  is_concrete_length(args[4]) &&
                  is_concrete_length(args[5]);
        } else if (function == "skewx" || function == "skewy") {
          valid = args.size() == 1 && is_concrete_angle(args[0]);
        } else if (function == "skew") {
          valid = args.size() >= 1 && args.size() <= 2 &&
                  std::all_of(args.begin(), args.end(), is_concrete_angle);
        }
        if (!valid) {
          return false;
        }
        parsed_function = true;
      }
      return parsed_function;
    };
    const auto compile_declaration = [&](float offset,
                                         const std::string& raw_property,
                                         const std::string& raw_value) {
      const std::string property = to_lower_copy(trim_copy(raw_property));
      const std::string value = trim_copy(raw_value);
      std::vector<const detail::StylePropertyDesc*> targets;

      const auto append_target = [&](detail::StylePropertyId id) {
        const auto* target = descriptor(id);
        if (target &&
            (target->flags & detail::STYLE_PROPERTY_ANIMATABLE) != 0u) {
          targets.push_back(target);
        }
      };

      if (property == "transform") {
        append_target(detail::StylePropertyId::TransformX);
        append_target(detail::StylePropertyId::TransformY);
        append_target(detail::StylePropertyId::TransformScale);
        append_target(detail::StylePropertyId::TransformScaleX);
        append_target(detail::StylePropertyId::TransformScaleY);
        append_target(detail::StylePropertyId::TransformRotate);
      } else if (property == "box-shadow") {
        append_target(detail::StylePropertyId::BoxShadowOffsetX);
        append_target(detail::StylePropertyId::BoxShadowOffsetY);
        append_target(detail::StylePropertyId::BoxShadowBlur);
        append_target(detail::StylePropertyId::BoxShadowSpread);
        append_target(detail::StylePropertyId::BoxShadowColor);
      } else if (property == "background") {
        append_target(detail::StylePropertyId::BackgroundColor);
      } else if (const auto* exact =
                     detail::style_property_find(raw_property)) {
        switch (exact->id) {
        case detail::StylePropertyId::Opacity:
        case detail::StylePropertyId::BackgroundColor:
        case detail::StylePropertyId::TextColor:
        case detail::StylePropertyId::BorderColor:
        case detail::StylePropertyId::FontSize:
        case detail::StylePropertyId::OutlineWidth:
        case detail::StylePropertyId::OutlineOffset:
        case detail::StylePropertyId::OutlineColor:
        case detail::StylePropertyId::RingWidth:
        case detail::StylePropertyId::RingOffset:
        case detail::StylePropertyId::RingColor:
        case detail::StylePropertyId::RingOffsetColor:
          append_target(exact->id);
          break;
        default:
          break;
        }
      }

      if (targets.empty()) {
        return;
      }

      if (property == "opacity") {
        const auto literal =
            detail::compile_css_literal(targets.front(), value);
        if (!literal.has_value() ||
            !detail::style_value_type_matches(literal.type,
                                              &cmeta_type_float)) {
          report_invalid(raw_property, raw_value);
          return;
        }
      }
      if (property == "transform" && !valid_transform(value)) {
        report_invalid(raw_property, raw_value);
        return;
      }
      const bool color_target = std::all_of(
          targets.begin(), targets.end(), [](const auto* target) {
            return target && detail::style_value_type_matches(
                                 target->type, &gUIkits::graphics::cmeta_type_color);
          });
      if (color_target && property != "box-shadow" &&
          !detail::parse_css_color_literal(value).is_concrete()) {
        report_invalid(raw_property, raw_value);
        return;
      }

      ComputedStyle parsed;
      try {
        apply_property(property, value, &parsed);
      } catch (...) {
        report_invalid(raw_property, raw_value);
        return;
      }
      if (property == "box-shadow" &&
          to_lower_copy(value) != "none" && !parsed.has_shadow) {
        report_invalid(raw_property, raw_value);
        return;
      }

      for (const auto* target : targets) {
        if (!append_value(offset, *target, parsed)) {
          report_invalid(raw_property, raw_value);
          return;
        }
      }
    };

    size_t segment_start = 0;
    size_t i = 0;
    int brace_depth = 0;

    while (i < block.size()) {
      if (block[i] == '{') {
        if (brace_depth == 0) {
          const std::string selector_text =
              trim_copy(block.substr(segment_start, i - segment_start));
          int inner_depth = 1;
          const size_t content_start = i + 1;
          size_t block_close = content_start;
          for (; block_close < block.size(); ++block_close) {
            if (block[block_close] == '{') {
              ++inner_depth;
            } else if (block[block_close] == '}') {
              --inner_depth;
              if (inner_depth == 0) {
                break;
              }
            }
          }
          if (inner_depth != 0 || block_close >= block.size()) {
            break;
          }

          std::map<std::string, std::string> props;
          parse_declarations_from_block(
              block.substr(content_start, block_close - content_start), props);
          if (!props.empty()) {
            for (float offset : parse_keyframe_offsets(selector_text)) {
              for (const auto& [property, value] : props) {
                compile_declaration(offset, property, value);
              }
            }
          }

          i = block_close + 1;
          segment_start = i;
          continue;
        }
        ++brace_depth;
      } else if (block[i] == '}' && brace_depth > 0) {
        --brace_depth;
      }
      ++i;
    }

    if (compiled_tracks.empty()) {
      return;
    }

    CompiledAnimationProgram program;
    program.tracks.reserve(compiled_tracks.size());
    for (auto& [property_id, builder] : compiled_tracks) {
      (void)property_id;
      CompiledAnimationTrack track;
      track.property = builder.property;
      track.keyframes.reserve(builder.values.size());
      for (auto& [offset, value] : builder.values) {
        track.keyframes.push_back({offset, std::move(value)});
      }
      program.tracks.push_back(std::move(track));
    }
    keyframes_[name] = std::move(program);
  }

  void parse_css_fragment(const std::string& css,
                          const std::vector<MediaQueryList>& media,
                          const std::vector<ContainerQueryList>& containers = {},
                          unsigned depth = 0) {
    if (depth > 64) {
      add_diagnostic(CssDiagnosticSeverity::Error, {}, {}, {}, "too many nested rules");
      return;
    }
    for (size_t i = 0; i < css.size();) {
      i = css.find_first_not_of(" \t\r\n;", i);
      if (i == std::string::npos) break;
      std::string prelude, block;
      size_t end = i;
      const size_t keyword = starts_with_media_at_rule(css, i) ? 6 :
          starts_with_container_at_rule(css, i) ? 10 :
          starts_with_supports_at_rule(css, i) ? 9 :
          starts_with_keyframes_at_rule(css, i) ? 10 : 0;
      if (!extract_at_rule_block(css, i, keyword, prelude, block, end) || prelude.empty()) {
        add_diagnostic(CssDiagnosticSeverity::Error, {}, {}, {}, "invalid rule block", css.data() + i);
        return;
      }
      if (starts_with_media_at_rule(css, i)) {
        auto list = parse_media_query_list(prelude);
        if (!list.queries.empty()) {
          auto nested = media;
          nested.push_back(std::move(list));
          parse_css_fragment(block, nested, containers, depth + 1);
        }
      } else if (starts_with_container_at_rule(css, i)) {
        auto list = parse_container_query_list(prelude);
        if (!list.queries.empty()) {
          auto nested = containers;
          nested.push_back(std::move(list));
          parse_css_fragment(block, media, nested, depth + 1);
        }
      } else if (starts_with_supports_at_rule(css, i)) {
        if (evaluate_supports_condition(prelude))
          parse_css_fragment(block, media, containers, depth + 1);
      } else if (starts_with_keyframes_at_rule(css, i)) {
        parse_keyframes_rule(prelude, block);
      } else if (css[i] != '@') {
        DeclarationList props;
        parse_declarations_from_block(block, props);
        add_style_rule(prelude, std::move(props), media, containers);
      }
      i = end;
    }
  }

  void add_style_rule(const std::string& selector_text, DeclarationList props,
                      const std::vector<MediaQueryList>& media_conditions,
                      const std::vector<ContainerQueryList>& container_conditions) {
    props.erase(std::remove_if(props.begin(), props.end(),
                               [&](const CSSDeclaration& declaration) {
      if (!supports_property_name(declaration.property)) {
        add_diagnostic(CssDiagnosticSeverity::Warning, selector_text,
                       declaration.property, declaration.value,
                       "unsupported CSS property");
      }
      const std::string property = to_lower_copy(declaration.property);
      const std::string value = to_lower_copy(trim_copy(declaration.value));
      const bool is_size = property == "width" || property == "height" ||
                           property == "inline-size" || property == "block-size";
      if (is_size && value != "auto" && value.find("var(") == std::string::npos &&
          std::isnan(detail::parse_css_length(value))) {
        add_diagnostic(CssDiagnosticSeverity::Warning, selector_text,
                       declaration.property, declaration.value,
                       "invalid CSS size value");
        return true;
      }
      return false;
    }), props.end());
    if (!props.empty()) {
      for (const auto& selector : split_selector_list(selector_text)) {
        collect_selector_text_pseudo_classes(selector, pseudo_dependencies_);
        collect_selector_pseudo_classes(parse_complex_selector(selector),
                                        pseudo_dependencies_);
        std::string normalized_selector = selector;
        DeclarationList normalized_props = props;
        normalize_selector_props(normalized_selector, normalized_props, pseudo_element_properties_);
        collect_selector_text_pseudo_classes(normalized_selector,
                                             pseudo_dependencies_);
        if (normalized_selector.empty() || normalized_props.empty()) {
          continue;
        }
        ComplexSelector parsed_sel = parse_complex_selector(normalized_selector);
        CSSRule rule{parsed_sel, normalized_props,
                     calculate_specificity(parsed_sel), media_conditions,
                     container_conditions};
        collect_selector_pseudo_classes(parsed_sel, pseudo_dependencies_);
        rules_.push_back(rule);
      }
    }
  }
