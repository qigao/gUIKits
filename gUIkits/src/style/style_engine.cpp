/*
 * gUIkits - StyleEngine stylesheet lifecycle, and cascade
 */

#include "style_engine_internal.h"
#include "default_style_assets.h"

#include <gUIkits/core/box.h>
#include <gUIkits/tailwindcss.h>
#include "tailwindcss_internal.h"
#include <gUIkits/detail/css_length.h>
#include <gUIkits/detail/css_semantic_value.h>
#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/detail/tailwind_style_apply.h>
#include <gUIkits/detail/style_motion.h>
#include <graphics/cmeta_types.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace gUIkits {

using namespace style_detail;

// Rules compiled from component presets or Tailwind utility tokens.
// Group by one required target key so a style change only visits candidates.
struct NativeLayer {
  std::unordered_map<std::string, CompiledAnimationProgram> animations;
  std::vector<CSSRule> rules;
  using Index = std::unordered_map<Symbol, std::vector<size_t>, SymbolHash>;
  Index ids, classes, tags;
  std::vector<size_t> any;

  void add(ComplexSelector target, DeclarationList props, std::vector<MediaQueryList> media,
           std::vector<ContainerQueryList> containers = {}) {
    if (target.steps.empty() || props.empty()) return;
    const auto& key = target.steps.back().selector;
    const auto index = rules.size();
    if (!key.id_text.empty()) ids[key.id].push_back(index);
    else if (!key.classes.empty()) classes[*key.classes.begin()].push_back(index);
    else if (key.type.id && key.type != Symbol("*")) tags[key.type].push_back(index);
    else any.push_back(index);
    const auto priority = calculate_specificity(target);
    rules.push_back({std::move(target), std::move(props), priority, std::move(media), std::move(containers)});
  }

  template<class Visit>
  void visit(const Element& element, Visit visit_rule) const {
    auto lookup = [&](const Index& index, Symbol key) {
      auto it = index.find(key);
      if (it != index.end())
        for (auto i : it->second) visit_rule(rules[i], i);
    };
    lookup(ids, element.element_id());
    lookup(tags, element.tag_name());
    for (auto name : element.classes()) lookup(classes, name);
    for (auto i : any) visit_rule(rules[i], i);
  }
};

class StyleEngine::Impl {
public:

  bool remove_styles(StylesheetId stylesheet_id) {
    auto it = std::find_if(stylesheets_.begin(), stylesheets_.end(),
                           [stylesheet_id](const StylesheetRecord& sheet) {
                             return sheet.id == stylesheet_id;
                           });
    if (it == stylesheets_.end()) {
      return false;
    }
    stylesheets_.erase(it);
    rebuild_stylesheets();
    return true;
  }

  StylesheetId install_layer(StylesheetId id, std::shared_ptr<NativeLayer> program) {
    if (!id) {
      id = next_stylesheet_id_++;
      stylesheets_.push_back({id, std::move(program)});
    } else {
      auto it = std::find_if(stylesheets_.begin(), stylesheets_.end(),
                             [id](const auto& sheet) { return sheet.id == id; });
      if (it == stylesheets_.end()) throw std::invalid_argument("unknown native layer");
      it->native = std::move(program);
    }
    rebuild_stylesheets();
    return id;
  }

  static ComplexSelector compile_target(const JsonValue& path, const std::string& anchor,
                                        std::string& part, bool nested = false) {
    ComplexSelector target;
    if (!path.is_array() || path.empty() || path.size() > 64)
      throw std::invalid_argument("invalid native target");
    for (const auto& item : path) {
      if (!item.is_object() || item.empty()) throw std::invalid_argument("empty target step");
      auto& step = target.steps.emplace_back();
      auto& token = step.selector;
      const auto rel = item.value("via", std::string("ancestor"));
      if (target.steps.size() > 1) {
        if (rel == "parent") step.combinator_to_left = SelectorCombinator::Child;
        else if (rel == "previous") step.combinator_to_left = SelectorCombinator::AdjacentSibling;
        else if (rel == "sibling") step.combinator_to_left = SelectorCombinator::GeneralSibling;
        else if (rel == "ancestor") step.combinator_to_left = SelectorCombinator::Descendant;
        else throw std::invalid_argument("unknown native target relation");
      }
      if (item.value("anchor", false)) {
        if (anchor.empty()) throw std::invalid_argument("missing utility anchor");
        token.classes.insert(Symbol(anchor));
      }
      auto predicate = [&](const char* field) {
        if (nested) throw std::invalid_argument("nested target predicate");
        std::string ignored;
        auto result = compile_target(item.at(field), anchor, ignored, true);
        if (!ignored.empty()) throw std::invalid_argument("unexpected part in target predicate");
        return std::make_shared<const ComplexSelector>(std::move(result));
      };
      if (item.contains("has")) {
        token.descendant = predicate("has");
        token.direct_child = item.value("direct", false);
      }
      if (item.contains("not")) token.excluded = predicate("not");
      if (item.contains("unlessAttr"))
        token.excluded_attribute = Symbol(item.at("unlessAttr").get<std::string>());
      if (item.contains("id")) {
        token.id_text = item.at("id").get<std::string>();
        if (token.id_text.empty()) throw std::invalid_argument("empty native target ID");
        token.id = Symbol(token.id_text);
      }
      if (item.contains("tag")) token.type = Symbol(item.at("tag").get<std::string>());
      if (item.contains("class"))
        for (const auto& cls : item.at("class")) token.classes.insert(Symbol(cls.get<std::string>()));
      if (item.contains("except"))
        token.excluded_classes.emplace_back(item.at("except").get<std::string>());
      if (item.contains("state"))
        for (const auto& state : item.at("state")) token.pseudo_classes.emplace_back(state.get<std::string>());
      auto position = [&](const char* field, const char* function) {
        if (!item.contains(field)) return;
        const auto& arg = item.at(field);
        std::string value;
        if (arg.is_number_integer() && arg.get<int>() > 0) {
          value = std::to_string(arg.get<int>());
        } else if (arg.is_string() && (arg.get<std::string>() == "even" ||
                                       arg.get<std::string>() == "odd")) {
          value = arg.get<std::string>();
        } else {
          throw std::invalid_argument("expected a positive index, odd or even");
        }
        token.pseudo_functions.emplace_back(std::string(function) + "(" + value + ")");
      };
      position("nthChild", "nth-child");
      position("nthOfType", "nth-of-type");
      if (item.value("even", false)) token.pseudo_functions.emplace_back("nth-child(even)");
      if (item.contains("attrs"))
        for (const auto& attr : item.at("attrs"))
          token.attributes.push_back({Symbol(attr[0].get<std::string>()),
              attr.size() == 2 ? attr[1].get<std::string>() : "", attr.size() == 2});
      if (item.contains("part")) part = "::" + item.at("part").get<std::string>();
    }
    return target;
  }

  static std::vector<MediaQueryList> variants(const JsonValue& item) {
    using Type = MediaConstraintType;
    MediaQuery query;
    auto& constraints = query.constraints;
    auto limit = [&](const char* key, Type type) {
      if (item.contains(key)) constraints.push_back({type, item.at(key).get<float>()});
    };
    limit("minWidth", Type::MinWidth);
    limit("maxWidth", Type::MaxWidth);
    limit("widthAbove", Type::MinWidthExclusive);
    limit("widthBelow", Type::MaxWidthExclusive);
    limit("heightAbove", Type::MinHeightExclusive);
    limit("heightBelow", Type::MaxHeightExclusive);
    limit("aspectRatioAbove", Type::MinAspectRatioExclusive);
    limit("aspectRatioBelow", Type::MaxAspectRatioExclusive);
    limit("minHeight", Type::MinHeight);
    limit("maxHeight", Type::MaxHeight);
    limit("minAspectRatio", Type::MinAspectRatio);
    limit("maxAspectRatio", Type::MaxAspectRatio);
    if (item.contains("reduceMotion"))
      constraints.push_back({item.at("reduceMotion").get<bool>() ?
          Type::PrefersReducedMotionReduce : Type::PrefersReducedMotionNoPreference, 0});
    if (item.contains("dark"))
      constraints.push_back({item.at("dark").get<bool>() ?
          Type::PrefersColorSchemeDark : Type::PrefersColorSchemeLight, 0});
    auto choice = [&](const char* key, std::initializer_list<std::pair<const char*, Type>> allowed) {
      if (!item.contains(key)) return;
      const auto value = item.at(key).get<std::string>();
      for (const auto& [name, type] : allowed) {
        if (value == name) {
          constraints.push_back({type, 0});
          return;
        }
      }
      throw std::invalid_argument(std::string("invalid native variant: ") + key);
    };
    choice("orientation", {{"portrait", Type::OrientationPortrait}, {"landscape", Type::OrientationLandscape}});
    choice("hover", {{"hover", Type::HoverHover}, {"none", Type::HoverNone}});
    choice("anyHover", {{"hover", Type::AnyHoverHover}, {"none", Type::AnyHoverNone}});
    choice("pointer", {{"none", Type::PointerNone}, {"coarse", Type::PointerCoarse}, {"fine", Type::PointerFine}});
    choice("anyPointer", {{"none", Type::AnyPointerNone}, {"coarse", Type::AnyPointerCoarse}, {"fine", Type::AnyPointerFine}});
    choice("prefersContrast", {{"more", Type::PrefersContrastMore}, {"less", Type::PrefersContrastLess},
                               {"no-preference", Type::PrefersContrastNoPreference}});
    choice("forcedColors", {{"active", Type::ForcedColorsActive}, {"none", Type::ForcedColorsNone}});
    if (!constraints.empty()) return {MediaQueryList{{std::move(query)}}};
    return {};
  }

  static std::vector<ContainerQueryList> container_variants(const JsonValue& item) {
    if (!item.contains("container")) return {};
    const auto& spec = item.at("container");
    ContainerQuery query;
    query.name = spec.value("name", std::string{});
    if (spec.contains("minWidth"))
      query.constraints.push_back({ContainerConstraintType::MinWidth, spec.at("minWidth").get<float>()});
    if (spec.contains("maxWidth"))
      query.constraints.push_back({ContainerConstraintType::MaxWidth, spec.at("maxWidth").get<float>()});
    if (query.constraints.empty()) throw std::invalid_argument("expected a container width constraint");
    return {ContainerQueryList{{std::move(query)}}};
  }

  // Apply only plain utilities. State, media and descendant constraints belong
  // to the enclosing recipe and must never be discarded on expansion.
  static void apply_utilities(const std::string& classes, DeclarationList& props) {
    const auto& tokens = detail::builtin_utility_catalog()->definitions().at("tokens");
    std::istringstream words(classes);
    for (std::string name; words >> name;) {
      if (tokens.contains(name)) {
        const auto& token = tokens.at(name);
        if (token.size() != 2 || !token.contains("decls") || token.value("kind", std::string{}) != "decl")
          throw std::invalid_argument("expected an unconditional utility: " + name);
        const auto& decls = token.at("decls");
        for (auto it = decls.begin(); it != decls.end(); ++it)
          props.emplace_back(it.key(), it.value().get<std::string>(), false, props.size());
        continue;
      }

      if (const auto compiled = tailwind::compile_utility_token(name)) {
        if (!compiled->is_unconditional())
          throw std::invalid_argument("expected an unconditional utility: " + name);
        for (const auto& [prop, val] : compiled->decls)
          props.emplace_back(prop, val, compiled->important, props.size());
        continue;
      }

      throw std::invalid_argument("unknown native utility: " + name);
    }
  }

  static ComplexSelector compile_typed_target(const StyleTarget& path, std::string& part,
                                              bool nested = false) {
    ComplexSelector target;
    if (path.empty() || path.size() > 64)
      throw std::invalid_argument("invalid style layer target");
    for (const auto& item : path) {
      if (item.id.empty() && item.tag.empty() && item.classes.empty() &&
          item.states.empty() && item.attrs.empty() && item.part.empty() &&
          item.except_class.empty() && item.unless_attr.empty() &&
          item.nth_child.empty() && item.nth_of_type.empty() &&
          item.has.empty() && item.not_match.empty()) {
        throw std::invalid_argument("empty style layer target step");
      }
      auto& step = target.steps.emplace_back();
      auto& token = step.selector;
      if (target.steps.size() > 1) {
        switch (item.via) {
          case StyleRelation::Ancestor: step.combinator_to_left = SelectorCombinator::Descendant; break;
          case StyleRelation::Parent: step.combinator_to_left = SelectorCombinator::Child; break;
          case StyleRelation::Previous: step.combinator_to_left = SelectorCombinator::AdjacentSibling; break;
          case StyleRelation::Sibling: step.combinator_to_left = SelectorCombinator::GeneralSibling; break;
        }
      }
      auto predicate = [&](const StyleTarget& sub) {
        if (nested) throw std::invalid_argument("nested target predicate");
        std::string ignored;
        auto result = compile_typed_target(sub, ignored, true);
        if (!ignored.empty()) throw std::invalid_argument("unexpected part in target predicate");
        return std::make_shared<const ComplexSelector>(std::move(result));
      };
      if (!item.has.empty()) {
        token.descendant = predicate(item.has);
        token.direct_child = item.has_direct;
      }
      if (!item.not_match.empty()) token.excluded = predicate(item.not_match);
      if (!item.unless_attr.empty()) token.excluded_attribute = Symbol(item.unless_attr);
      if (!item.id.empty()) {
        token.id_text = item.id;
        token.id = Symbol(token.id_text);
      }
      if (!item.tag.empty()) token.type = Symbol(item.tag);
      for (const auto& cls : item.classes) token.classes.insert(Symbol(cls));
      if (!item.except_class.empty()) token.excluded_classes.emplace_back(item.except_class);
      for (const auto& state : item.states) token.pseudo_classes.emplace_back(state);
      auto validate_position = [&](const std::string& val, const char* fn) {
        if (val.empty()) return;
        if (val == "even" || val == "odd") {
          token.pseudo_functions.emplace_back(std::string(fn) + "(" + val + ")");
          return;
        }
        char* end = nullptr;
        const long idx = std::strtol(val.c_str(), &end, 10);
        if (end == val.c_str() || end != val.data() + val.size() || idx <= 0)
          throw std::invalid_argument("expected a positive index, odd or even");
        token.pseudo_functions.emplace_back(std::string(fn) + "(" + std::to_string(idx) + ")");
      };
      validate_position(item.nth_child, "nth-child");
      validate_position(item.nth_of_type, "nth-of-type");
      for (const auto& attr : item.attrs) {
        token.attributes.push_back({Symbol(attr.name), attr.value, attr.has_value});
      }
      if (!item.part.empty()) part = "::" + item.part;
    }
    return target;
  }

  static std::vector<MediaQueryList> compile_typed_media(const StyleMediaQuery& mq) {
    using Type = MediaConstraintType;
    MediaQuery query;
    auto& c = query.constraints;
    auto add_opt = [&](const std::optional<float>& v, Type t) {
      if (v) c.push_back({t, *v});
    };
    add_opt(mq.min_width, Type::MinWidth);
    add_opt(mq.max_width, Type::MaxWidth);
    add_opt(mq.width_above, Type::MinWidthExclusive);
    add_opt(mq.width_below, Type::MaxWidthExclusive);
    add_opt(mq.min_height, Type::MinHeight);
    add_opt(mq.max_height, Type::MaxHeight);
    add_opt(mq.height_above, Type::MinHeightExclusive);
    add_opt(mq.height_below, Type::MaxHeightExclusive);
    add_opt(mq.min_aspect_ratio, Type::MinAspectRatio);
    add_opt(mq.max_aspect_ratio, Type::MaxAspectRatio);
    add_opt(mq.aspect_ratio_above, Type::MinAspectRatioExclusive);
    add_opt(mq.aspect_ratio_below, Type::MaxAspectRatioExclusive);
    if (mq.reduce_motion)
      c.push_back({*mq.reduce_motion ? Type::PrefersReducedMotionReduce
                                     : Type::PrefersReducedMotionNoPreference, 0});
    if (mq.dark)
      c.push_back({*mq.dark ? Type::PrefersColorSchemeDark
                            : Type::PrefersColorSchemeLight, 0});
    auto choice = [&](const std::string& val, const char* key,
                      std::initializer_list<std::pair<const char*, Type>> allowed) {
      if (val.empty()) return;
      for (const auto& [name, type] : allowed) {
        if (val == name) {
          c.push_back({type, 0});
          return;
        }
      }
      throw std::invalid_argument(std::string("invalid style media variant: ") + key);
    };
    choice(mq.orientation, "orientation",
           {{"portrait", Type::OrientationPortrait}, {"landscape", Type::OrientationLandscape}});
    choice(mq.hover, "hover", {{"hover", Type::HoverHover}, {"none", Type::HoverNone}});
    choice(mq.any_hover, "anyHover", {{"hover", Type::AnyHoverHover}, {"none", Type::AnyHoverNone}});
    choice(mq.pointer, "pointer",
           {{"none", Type::PointerNone}, {"coarse", Type::PointerCoarse}, {"fine", Type::PointerFine}});
    choice(mq.any_pointer, "anyPointer",
           {{"none", Type::AnyPointerNone}, {"coarse", Type::AnyPointerCoarse}, {"fine", Type::AnyPointerFine}});
    choice(mq.prefers_contrast, "prefersContrast",
           {{"more", Type::PrefersContrastMore}, {"less", Type::PrefersContrastLess},
            {"no-preference", Type::PrefersContrastNoPreference}});
    choice(mq.forced_colors, "forcedColors",
           {{"active", Type::ForcedColorsActive}, {"none", Type::ForcedColorsNone}});
    if (!c.empty()) return {MediaQueryList{{std::move(query)}}};
    return {};
  }

  static std::vector<ContainerQueryList> compile_typed_container(
      const std::optional<StyleContainerQuery>& cq) {
    if (!cq) return {};
    ContainerQuery query;
    query.name = cq->name;
    if (cq->min_width) query.constraints.push_back({ContainerConstraintType::MinWidth, *cq->min_width});
    if (cq->max_width) query.constraints.push_back({ContainerConstraintType::MaxWidth, *cq->max_width});
    if (query.constraints.empty())
      throw std::invalid_argument("expected a container width constraint");
    return {ContainerQueryList{{std::move(query)}}};
  }

  static CompiledAnimationProgram compile_typed_animation(const KeyframeSpec& spec) {
    using Id = detail::StylePropertyId;
    static const std::unordered_map<std::string, Id> properties = {
        {"translateX", Id::TransformX}, {"translateY", Id::TransformY}, {"opacity", Id::Opacity},
        {"scale", Id::TransformScale}, {"scaleX", Id::TransformScaleX}, {"scaleY", Id::TransformScaleY},
        {"rotate", Id::TransformRotate}, {"motion-progress", Id::MotionProgress},
        {"box-shadow-offset-x", Id::BoxShadowOffsetX}, {"box-shadow-offset-y", Id::BoxShadowOffsetY},
        {"box-shadow-blur", Id::BoxShadowBlur}, {"box-shadow-spread", Id::BoxShadowSpread},
        {"box-shadow-color", Id::BoxShadowColor}, {"background-color", Id::BackgroundColor},
        {"border-color", Id::BorderColor}, {"outline-color", Id::OutlineColor}};
    if (spec.name.empty() || spec.tracks.empty())
      throw std::invalid_argument("expected named, nonempty keyframes: " + spec.name);
    bool has_uniform_scale = false;
    bool has_axis_scale = false;
    for (const auto& t : spec.tracks) {
      if (t.property == "scale") has_uniform_scale = true;
      if (t.property == "scaleX" || t.property == "scaleY") has_axis_scale = true;
    }
    if (has_uniform_scale && has_axis_scale)
      throw std::invalid_argument("keyframes " + spec.name + ": choose uniform or axis scale");

    CompiledAnimationProgram animation;
    for (const auto& t : spec.tracks) {
      const auto prefix = "keyframes " + spec.name + " / " + t.property + ": ";
      const auto property = properties.find(t.property);
      if (property == properties.end()) throw std::invalid_argument(prefix + "unsupported track");
      if (t.stops.empty()) throw std::invalid_argument(prefix + "expected non-empty stops");
      CompiledAnimationTrack track;
      track.property = detail::style_property_descriptor(property->second);
      const auto* type = track.property->type;
      float previous = -1.f;
      bool has_pixels = false;
      for (const auto& stop : t.stops) {
        const float offset = stop.offset;
        if (!(offset >= 0.f && offset <= 1.f && offset > previous))
          throw std::invalid_argument(prefix + "offsets must increase from 0 to 1");
        if (detail::style_value_type_matches(type, &graphics::cmeta_type_color)) {
          const auto* text = std::get_if<std::string>(&stop.value);
          if (!text) throw std::invalid_argument(prefix + "expected color literal");
          const auto color = detail::parse_css_color_literal(*text);
          if (!color.is_concrete() || !detail::style_property_accepts_value(*track.property, type, &color.value))
            throw std::invalid_argument(prefix + "invalid color literal");
          track.keyframes.push_back({offset, {type, TransitionStorage{color.value}}});
        } else {
          double number = 0;
          if (const auto* text = std::get_if<std::string>(&stop.value);
              text && (property->second == Id::TransformX || property->second == Id::TransformY)) {
            char* end = nullptr;
            number = std::strtod(text->c_str(), &end) / 100.0;
            if (end == text->c_str() || end != text->data() + text->size() - 1 ||
                *end != '%' || !std::isfinite(number))
              throw std::invalid_argument(prefix + "expected a translation percentage");
            track.relative_translation = true;
          } else {
            const auto* num = std::get_if<double>(&stop.value);
            if (!num) throw std::invalid_argument(prefix + "expected number");
            number = *num;
            if (number != 0) has_pixels = true;
          }
          float value;
          if (!detail::style_property_number_from_double(*track.property, number, value) ||
              (property->second == Id::Opacity && (number < 0 || number > 1)))
            throw std::invalid_argument(prefix + "value outside property range");
          track.keyframes.push_back({offset, {type, TransitionStorage{value}}});
        }
        previous = offset;
      }
      if (track.relative_translation && (has_pixels || track.keyframes.front().offset != 0 ||
                                         track.keyframes.back().offset != 1))
        throw std::invalid_argument(prefix + "use percentages or zero with explicit endpoints");
      animation.tracks.push_back(std::move(track));
    }
    return animation;
  }

  StylesheetId load_style_layer(const StyleLayerSpec& spec, StylesheetId id) {
    auto program = std::make_shared<NativeLayer>();
    for (const auto& kf : spec.keyframes) {
      program->animations[kf.name] = compile_typed_animation(kf);
    }
    for (const auto& rule : spec.rules) {
      DeclarationList properties;
      if (!rule.apply_tokens.empty()) {
        apply_utilities(rule.apply_tokens, properties);
      }
      for (const auto& decl : rule.declarations) {
        properties.emplace_back(decl.property, decl.value, decl.important, properties.size());
      }
      if (properties.empty()) {
        throw std::invalid_argument("expected style declarations or utilities");
      }
      const auto media = compile_typed_media(rule.media);
      const auto containers = compile_typed_container(rule.container);
      if (rule.targets.empty()) {
        throw std::invalid_argument("expected at least one style rule target");
      }
      for (const auto& path : rule.targets) {
        std::string part;
        auto target = compile_typed_target(path, part);
        auto props = properties;
        if (!part.empty()) normalize_selector_props(part, props);
        program->add(std::move(target), std::move(props), media, containers);
      }
    }
    return install_layer(id, std::move(program));
  }

  StylesheetId set_utilities(StylesheetId id, const tailwind::UtilityCatalog& catalog,
                             const std::vector<std::string>& tokens) {
    auto program = std::make_shared<NativeLayer>();
    const auto& definitions = catalog.definitions().at("tokens");
    for (const auto& name : tokens) {
      if (!definitions.contains(name)) {
        const auto compiled = catalog.compile(name);
        if (!compiled) {
          throw std::invalid_argument("unknown native utility token: " + name);
        }
        ComplexSelector target;
        if (!compiled->group_classes.empty() ||
            !compiled->group_states.empty() ||
            !compiled->group_attrs.empty()) {
          auto& group_step = target.steps.emplace_back();
          group_step.combinator_to_left = SelectorCombinator::None;
          for (const auto& cls : compiled->group_classes)
            group_step.selector.classes.insert(Symbol(cls));
          for (const auto& st : compiled->group_states)
            group_step.selector.pseudo_classes.emplace_back(st);
          for (const auto& attr : compiled->group_attrs)
            group_step.selector.attributes.push_back(
                {Symbol(attr.name), attr.value, attr.has_value});
        }
        {
          auto& anchor_step = target.steps.emplace_back();
          anchor_step.combinator_to_left = target.steps.size() > 1
                                               ? SelectorCombinator::Descendant
                                               : SelectorCombinator::None;
          anchor_step.selector.classes.insert(Symbol(name));
          for (const auto& st : compiled->states)
            anchor_step.selector.pseudo_classes.emplace_back(st);
          for (const auto& attr : compiled->attrs)
            anchor_step.selector.attributes.push_back(
                {Symbol(attr.name), attr.value, attr.has_value});
          if (compiled->direction == "rtl")
            anchor_step.selector.pseudo_classes.emplace_back("dir-rtl");
          else if (compiled->direction == "ltr")
            anchor_step.selector.pseudo_classes.emplace_back("dir-ltr");
        }
        if (!compiled->widget_part.empty()) {
          auto& part_step = target.steps.emplace_back();
          part_step.combinator_to_left = SelectorCombinator::Child;
          part_step.selector.attributes.push_back(
              {Symbol("part"), compiled->widget_part, true});
        }

        DeclarationList props;
        for (const auto& [prop, val] : compiled->decls) {
          props.emplace_back(prop, val, compiled->important, props.size());
        }
        if (!compiled->pseudo_part.empty()) {
          std::string part = "::" + compiled->pseudo_part;
          normalize_selector_props(part, props);
        }

        std::vector<MediaQueryList> media;
        {
          MediaQuery query;
          auto& constraints = query.constraints;
          using Type = MediaConstraintType;
          if (compiled->min_width) constraints.push_back({Type::MinWidth, *compiled->min_width});
          if (compiled->max_width) constraints.push_back({Type::MaxWidth, *compiled->max_width});
          if (compiled->min_height) constraints.push_back({Type::MinHeight, *compiled->min_height});
          if (compiled->max_height) constraints.push_back({Type::MaxHeight, *compiled->max_height});
          if (compiled->dark)
            constraints.push_back({*compiled->dark ? Type::PrefersColorSchemeDark
                                                   : Type::PrefersColorSchemeLight, 0});
          if (compiled->reduce_motion)
            constraints.push_back({*compiled->reduce_motion ? Type::PrefersReducedMotionReduce
                                                            : Type::PrefersReducedMotionNoPreference, 0});
          if (compiled->orientation == "portrait")
            constraints.push_back({Type::OrientationPortrait, 0});
          else if (compiled->orientation == "landscape")
            constraints.push_back({Type::OrientationLandscape, 0});
          if (compiled->prefers_contrast == "more")
            constraints.push_back({Type::PrefersContrastMore, 0});
          else if (compiled->prefers_contrast == "less")
            constraints.push_back({Type::PrefersContrastLess, 0});
          if (!constraints.empty()) media.push_back(MediaQueryList{{std::move(query)}});
        }

        std::vector<ContainerQueryList> containers;
        if (compiled->container) {
          ContainerQuery query;
          query.name = compiled->container->name;
          if (compiled->container->min_width)
            query.constraints.push_back(
                {ContainerConstraintType::MinWidth, *compiled->container->min_width});
          if (compiled->container->max_width)
            query.constraints.push_back(
                {ContainerConstraintType::MaxWidth, *compiled->container->max_width});
          if (!query.constraints.empty())
            containers.push_back(ContainerQueryList{{std::move(query)}});
        }

        program->add(std::move(target), std::move(props), std::move(media),
                     std::move(containers));
        continue;
      }

      std::unordered_set<std::string> expanding;
      auto expand = [&](auto& self, const std::string& key) -> void {
        const auto& item = definitions.at(key);
        const auto kind = item.value("kind", std::string{});
        if (kind == "macro") {
          if (!expanding.insert(key).second || expanding.size() > 64)
            throw std::invalid_argument("recursive utility macro: " + key);
          for (const auto& child : item.at("expand")) self(self, child.template get<std::string>());
          expanding.erase(key);
          return;
        }
        DeclarationList props;
        const auto& decls = item.at("decls");
        for (auto it = decls.begin(); it != decls.end(); ++it)
          props.emplace_back(it.key(), it.value().get<std::string>(), false, props.size());
        ComplexSelector target;
        std::string part = item.value("pseudo", std::string{});
        if (item.contains("target")) {
          target = compile_target(item.at("target"), name, part);
        } else {
          target.steps.emplace_back().selector.classes.insert(Symbol(name));
        }
        if (target.steps.empty()) throw std::invalid_argument("empty utility target");
        auto& last = target.steps.back().selector;
        if (item.contains("when")) for (const auto& test : item.at("when")) {
          const auto type = test.at("type").get<std::string>();
          const auto key = test.at("name").get<std::string>();
          if (type == "state") last.pseudo_classes.emplace_back(key);
          else if (type == "attr") {
            const bool has = test.contains("equals") || test.contains("value");
            last.attributes.push_back({Symbol(key), has ? tailwind::detail::quote_json_value(
                test.at(test.contains("equals") ? "equals" : "value")) : "", has});
          }
        }
        if (!part.empty()) normalize_selector_props(part, props);
        program->add(std::move(target), std::move(props), variants(item), container_variants(item));
      };
      expand(expand, name);
    }
    return install_layer(id, std::move(program));
  }

  void apply_styles(Element *elem) {
    if (!elem)
      return;

    current_element_ = elem;
    container_registrations_[elem] = ContainerRegistration{};

    // A repeated pass must restore the baseline without constructing and
    // discarding a copy of the current style (including inherited variables).
    auto [baseline_it, inserted] = baseline_styles_.try_emplace(elem, elem->style_);
    if (!inserted) elem->style_ = baseline_it->second;

    // Step 1: Inherit properties from parent
    if (elem->parent_elem()) {
      auto* parent_style = &elem->parent_elem()->computed_style();
      auto* style = &elem->style_;

      // Inherit variables
      for (const auto &[name, value] : parent_style->variables) {
        style->variables[name] = value;
      }

      // Inherit typographic properties
      style->text_color = parent_style->text_color;
      style->accent_color = parent_style->accent_color;
      style->caret_color = parent_style->caret_color;
      style->selection_background_color = parent_style->selection_background_color;
      style->selection_color = parent_style->selection_color;
      style->font_family = parent_style->font_family;
      style->font_size = parent_style->font_size;
      style->font_weight = parent_style->font_weight;
      style->font_style = parent_style->font_style;
      style->direction = parent_style->direction;
      style->text_align = parent_style->text_align;
      style->text_align_last = parent_style->text_align_last;
      style->line_height = parent_style->line_height;
      style->text_decoration = parent_style->text_decoration;
      style->text_transform = parent_style->text_transform;
      style->letter_spacing = parent_style->letter_spacing;
      style->word_spacing = parent_style->word_spacing;
      style->text_indent = parent_style->text_indent;
      style->tab_size = parent_style->tab_size;
      style->tabular_nums = parent_style->tabular_nums;
      style->white_space = parent_style->white_space;
      style->text_wrap_mode = parent_style->text_wrap_mode;
      style->overflow_wrap = parent_style->overflow_wrap;
      style->word_break = parent_style->word_break;
      style->has_text_shadow = parent_style->has_text_shadow;
      style->text_shadow = parent_style->text_shadow;
      style->text_shadows = parent_style->text_shadows;
      style->visibility = parent_style->visibility;
      style->pointer_events = parent_style->pointer_events;
      style->cursor = parent_style->cursor;
      style->user_select = parent_style->user_select;
      style->color_scheme = parent_style->color_scheme;
      style->scrollbar_thumb_color = parent_style->scrollbar_thumb_color;
      style->scrollbar_track_color = parent_style->scrollbar_track_color;
    }

    struct MatchedDeclaration {
      uint32_t specificity = 0;
      const CSSDeclaration* declaration = nullptr;
      size_t layer, order;
    };

    // The cascade is declaration-based because !important can differ inside a rule.
    std::vector<MatchedDeclaration> matched_declarations;
    for (size_t layer = 0; layer < stylesheets_.size(); ++layer) {
      const auto& sheet = stylesheets_[layer];
      auto match = [&](const CSSRule& rule, size_t order) {
        if (rule_matches_media_conditions(rule, elem) &&
            rule_matches_container_conditions(rule, elem, container_registrations_) &&
            matches_selector(rule.selector, elem)) {
          for (const auto& declaration : rule.properties)
            matched_declarations.push_back({rule.specificity, &declaration, layer, order});
        }
      };
      sheet.native->visit(*elem, match);
    }
    std::stable_sort(
        matched_declarations.begin(), matched_declarations.end(),
        [](const MatchedDeclaration& lhs, const MatchedDeclaration& rhs) {
          if (lhs.declaration->important != rhs.declaration->important) {
            return !lhs.declaration->important;
          }
          if (lhs.specificity != rhs.specificity) {
            return lhs.specificity < rhs.specificity;
          }
          if (lhs.layer != rhs.layer) return lhs.layer < rhs.layer;
          return lhs.order < rhs.order;
        });

    // Step 3: Pass 1 - Apply CSS Variables (--*)
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.target == DeclarationTarget::Element &&
          declaration.property.size() > 2 && declaration.property[0] == '-' &&
          declaration.property[1] == '-') {
        apply_property(declaration.property, declaration.value,
                       &elem->style_);
      }
    }

    // Element custom properties are the inline declaration layer consumed by
    // C++ bindings and designers. They remain separate from ComputedStyle so
    // recomputing the cascade cannot discard their source values.
    for (const auto& [name, value] : elem->custom_properties()) {
      elem->style_.variables[name] = value;
    }

    // Pass 1b: direction must be stable before logical properties map to
    // physical sides, regardless of declaration order.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.target == DeclarationTarget::Element &&
          declaration.property == "direction") {
        apply_property(declaration.property, declaration.value,
                       &elem->style_);
      }
    }

    // Pass 2a: Resolve final text color before properties that consume currentColor.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.target == DeclarationTarget::Element &&
          declaration.property == "color") {
        apply_property(declaration.property, declaration.value,
                       &elem->style_);
        elem->style_.declarations |= ComputedStyle::Foreground;
      }
    }

    // Pass 2b: Apply other properties after currentColor has a stable source.
    uint8_t author_declarations = 0;
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.target != DeclarationTarget::Element) {
        apply_pseudo_css_property(declaration.target, declaration.property,
                                  declaration.value, &elem->style_);
        continue;
      }
      const auto& prop = declaration.property;
      if (!(prop.size() > 2 && prop[0] == '-' && prop[1] == '-') &&
          prop != "color" && prop != "direction") {
        uint8_t decl_flags = 0;
        if (prop == "background" || prop == "background-color") decl_flags |= ComputedStyle::Background;
        else if (prop == "font-size") decl_flags |= ComputedStyle::FontSize;
        else if (prop == "padding" || prop.compare(0, 8, "padding-") == 0) decl_flags |= ComputedStyle::Padding;
        else if (prop == "border") decl_flags |= ComputedStyle::BorderColor | ComputedStyle::BorderWidth;
        else if (prop.compare(0, 7, "border-") == 0) {
          if (prop.find("-color") != std::string::npos) decl_flags |= ComputedStyle::BorderColor;
          if (prop.find("-width") != std::string::npos) decl_flags |= ComputedStyle::BorderWidth;
          if (prop.find("-radius") != std::string::npos) decl_flags |= ComputedStyle::BorderRadius;
        }
        elem->style_.declarations |= decl_flags;
        if (matched.layer > 0) {
          author_declarations |= decl_flags;
        }
        if (!apply_compiled_declaration(declaration, &elem->style_)) {
          apply_property(prop, declaration.value, &elem->style_);
        }
      }
    }

    // Composite controls paint their visible control surface through stable
    // child parts. Bridge author-facing host box declarations onto the
    // default surface part unless the part itself was explicitly styled.
    if (elem->is_widget_owned() && elem->parent_elem()) {
      static const Symbol TAG_BOX("box");
      static const Symbol TAG_CIRCLE("circle");
      static const Symbol TAG_TRACK("track");
      const Element* parent = elem->parent_elem();
      const std::string* parent_role = parent->attribute("role");
      const bool is_checkbox_box =
          parent_role && *parent_role == "checkbox" && elem->tag_name() == TAG_BOX;
      const bool is_radio_circle =
          parent_role && *parent_role == "radio" && elem->tag_name() == TAG_CIRCLE;
      const bool is_switch_track =
          parent_role && *parent_role == "switch" && elem->tag_name() == TAG_TRACK;
      if (is_checkbox_box || is_radio_circle || is_switch_track) {
        const auto& host_style = parent->computed_style();
        auto& part_style = elem->style_;
        const bool checked_accent_wins =
            parent->has_state("checked") && part_style.accent_color.has_value();
        if (!(author_declarations & ComputedStyle::Background) &&
            host_style.declares(ComputedStyle::Background) &&
            !checked_accent_wins) {
          part_style.background_color = host_style.background_color;
          part_style.declarations |= ComputedStyle::Background;
        }
        if (!(author_declarations & ComputedStyle::BorderColor) &&
            host_style.declares(ComputedStyle::BorderColor)) {
          part_style.border_color = host_style.border_color;
          part_style.has_border_side_colors = host_style.has_border_side_colors;
          for (int side = 0; side < 4; ++side) {
            part_style.border_colors[side] = host_style.border_colors[side];
          }
          part_style.declarations |= ComputedStyle::BorderColor;
        }
        if (!(author_declarations & ComputedStyle::BorderWidth) &&
            host_style.declares(ComputedStyle::BorderWidth)) {
          const float width = *std::max_element(
              std::begin(host_style.border_width),
              std::end(host_style.border_width));
          for (int side = 0; side < 4; ++side) {
            part_style.border_width[side] = width;
          }
          part_style.declarations |= ComputedStyle::BorderWidth;
        }
        if (!is_radio_circle &&
            !(author_declarations & ComputedStyle::BorderRadius) &&
            host_style.declares(ComputedStyle::BorderRadius)) {
          const float radius = host_style.border_radius[0];
          for (int side = 0; side < 4; ++side) {
            part_style.border_radius[side] = radius;
          }
          part_style.declarations |= ComputedStyle::BorderRadius;
        }
      }
    }

    // The explicitly admitted native image paint program is immutable and
    // evaluated from this style baseline, never from the last hover result.
    // Runtime typed controller/binding overrides retain the last precedence.
    if (const auto* native = elem->native_paint_program()) {
      tailwind::NativeState state;
      state.hover = elem->is_hover();
      state.hover_capable = elem->owner_box_ &&
                            elem->owner_box_->media_environment().hover_available;
      auto applied = tailwind::apply_native_style(*native, elem->style_, state);
      if (!applied) {
        throw std::runtime_error("admitted native-paint evaluation failed: " +
                                 applied.diagnostic.message);
      }
      elem->style_ = std::move(*applied.style);
    }

    // Binding/controller overrides are already typed and descriptor-validated.
    // Apply them after the CSS cascade so recomputation cannot discard them.
    for (const auto& [property_id, value] :
         elem->registered_style_numbers()) {
      if (const auto* property =
              detail::style_property_descriptor(property_id)) {
        if (detail::style_property_write(*property, elem->style_, &cmeta_type_float, &value) &&
            property_id == detail::StylePropertyId::FontSize)
          elem->style_.declarations |= ComputedStyle::FontSize;
      }
    }

    for (const auto& [property_id, value] : elem->registered_style_colors()) {
      if (const auto* property = detail::style_property_descriptor(property_id)) {
        if (detail::style_property_write(*property, elem->style_, &gUIkits::graphics::cmeta_type_color, &value)) {
          if (property_id == detail::StylePropertyId::BackgroundColor) elem->style_.declarations |= ComputedStyle::Background;
          if (property_id == detail::StylePropertyId::TextColor) elem->style_.declarations |= ComputedStyle::Foreground;
          if (property_id == detail::StylePropertyId::BorderColor) elem->style_.declarations |= ComputedStyle::BorderColor;
        }
      }
    }

    current_element_ = nullptr;
  }

  void clear() {
    stylesheets_.clear();
    dependencies_ = {};
    keyframes_.clear();
    container_registrations_.clear();
  }

  void clear_baseline_styles() {
    baseline_styles_.clear();
  }

  void forget_element(const Element* element) noexcept {
    if (!element) return;
    baseline_styles_.erase(element);
    container_registrations_.erase(element);
    if (current_element_ == element) current_element_ = nullptr;
  }

  size_t tracked_element_count() const noexcept {
    return baseline_styles_.size();
  }

  const CompiledAnimationProgram* keyframes(const std::string& name) const {
    auto it = keyframes_.find(name);
    return it != keyframes_.end() ? &it->second : nullptr;
  }

  SelectorScope selector_scope() const { return dependencies_.scope; }

  bool uses_pseudo_class(Symbol pseudo) const {
    return dependencies_.states.count(pseudo) > 0;
  }

  bool matches(const Element* elem, const std::string& selector) const {
    if (!elem) {
      return false;
    }
    const std::string trimmed = trim_copy(selector);
    if (trimmed.empty()) {
      return false;
    }
    for (const auto& item : split_selector_list(trimmed)) {
      const std::string candidate = trim_copy(item);
      if (!candidate.empty() &&
          matches_selector(parse_complex_selector(candidate), elem)) {
        return true;
      }
    }
    return false;
  }

private:
  struct StylesheetRecord {
    StylesheetId id = 0;
    std::shared_ptr<const NativeLayer> native;
  };

  std::vector<StylesheetRecord> stylesheets_;
  SelectorDependencies dependencies_;
  std::unordered_map<std::string, CompiledAnimationProgram> keyframes_;
  std::unordered_map<const Element *, ComputedStyle> baseline_styles_;
  std::unordered_map<const Element*, ContainerRegistration> container_registrations_;
  const Element* current_element_ = nullptr;
  StylesheetId next_stylesheet_id_ = 1;
  void rebuild_stylesheets() {
    keyframes_.clear();
    dependencies_ = {};
    container_registrations_.clear();
    for (const auto& sheet : stylesheets_) {
      for (const auto& [name, animation] : sheet.native->animations)
        keyframes_[name] = animation;
      for (const auto& rule : sheet.native->rules)
        collect_selector_dependencies(rule.selector, dependencies_);
    }
  }

  static void normalize_selector_props(std::string& selector, DeclarationList& props) {
    enum class PseudoKind {
      None,
      Placeholder,
      Before,
      After,
      Selection,
    };

    auto detect_pseudo = [&](const std::string* tokens, size_t count,
                             PseudoKind kind, size_t& out_pos,
                             size_t& out_len) -> PseudoKind {
      for (size_t i = 0; i < count; ++i) {
        out_pos = selector.find(tokens[i]);
        if (out_pos != std::string::npos) {
          out_len = tokens[i].size();
          return kind;
        }
      }
      return PseudoKind::None;
    };

    const std::string placeholder_tokens[] = {
        "[__flex_pseudo_placeholder]", "::placeholder", ":placeholder"};
    const std::string before_tokens[] = {"[__flex_pseudo_before]", "::before", ":before"};
    const std::string after_tokens[] = {"[__flex_pseudo_after]", "::after", ":after"};
    const std::string selection_tokens[] = {
        "[__flex_pseudo_selection]", "::selection", ":selection"};

    size_t pseudo_pos = std::string::npos;
    size_t pseudo_len = 0;
    PseudoKind pseudo = detect_pseudo(placeholder_tokens,
                                      sizeof(placeholder_tokens) /
                                          sizeof(placeholder_tokens[0]),
                                      PseudoKind::Placeholder, pseudo_pos,
                                      pseudo_len);
    if (pseudo == PseudoKind::None) {
      pseudo = detect_pseudo(before_tokens,
                             sizeof(before_tokens) / sizeof(before_tokens[0]),
                             PseudoKind::Before, pseudo_pos, pseudo_len);
    }
    if (pseudo == PseudoKind::None) {
      pseudo = detect_pseudo(after_tokens,
                             sizeof(after_tokens) / sizeof(after_tokens[0]),
                             PseudoKind::After, pseudo_pos, pseudo_len);
    }
    if (pseudo == PseudoKind::None) {
      pseudo = detect_pseudo(selection_tokens,
                             sizeof(selection_tokens) / sizeof(selection_tokens[0]),
                             PseudoKind::Selection, pseudo_pos, pseudo_len);
    }
    if (pseudo == PseudoKind::None) {
      return;
    }

    selector.erase(pseudo_pos, pseudo_len);
    selector = trim_copy(selector);

    DeclarationList remapped;
    for (const auto& declaration : props) {
      const auto& prop = declaration.property;
      const auto& value = declaration.value;
      if (pseudo == PseudoKind::Placeholder) {
        if (prop == "color") {
          remapped.emplace_back(prop, value, declaration.important,
                                declaration.source_order,
                                DeclarationTarget::Placeholder);
        }
        continue;
      }

      if (pseudo == PseudoKind::Selection) {
        if (prop == "color" || prop == "background-color" || prop == "background") {
          remapped.emplace_back(prop, value, declaration.important,
                                declaration.source_order,
                                DeclarationTarget::Selection);
        }
        continue;
      }

      const DeclarationTarget target = pseudo == PseudoKind::Before
                                           ? DeclarationTarget::Before
                                           : DeclarationTarget::After;
      if (prop == "color" || prop == "background-color" || prop == "background" ||
          prop == "border-color" || prop == "border" || prop == "content" ||
          prop == "width" || prop == "height" || prop == "top" ||
          prop == "left" || prop == "right" || prop == "bottom" ||
          prop == "font-size" || prop == "display" ||
          prop == "border-width" || prop == "border-radius" ||
          prop == "opacity" || prop == "inset" ||
          prop == "inset-x" || prop == "inset-y") {
        remapped.emplace_back(prop, value, declaration.important,
                              declaration.source_order, target);
      }
    }
    props = std::move(remapped);
  }

  void apply_property(const std::string& prop, const std::string& raw_value,
                      ComputedStyle* style) {
    style_detail::apply_css_property(prop, raw_value, style, current_element_,
                                     &container_registrations_);
  }
};

StyleEngine::StyleEngine() : impl_(new Impl()) {}
StyleEngine::~StyleEngine() = default;
StylesheetId StyleEngine::load_style_layer(const StyleLayerSpec& spec, StylesheetId id) {
  return impl_->load_style_layer(spec, id);
}
StylesheetId StyleEngine::set_utilities(StylesheetId id, const tailwind::UtilityCatalog& catalog,
                                        const std::vector<std::string>& tokens) {
  return impl_->set_utilities(id, catalog, tokens);
}
bool StyleEngine::matches(const Element* elem, const std::string& selector) const {
  return impl_->matches(elem, selector);
}
bool StyleEngine::remove_styles(StylesheetId stylesheet_id) {
  return impl_->remove_styles(stylesheet_id);
}
void StyleEngine::apply_styles(Element *elem) { impl_->apply_styles(elem); }
const CompiledAnimationProgram* StyleEngine::keyframes(
    const std::string& name) const {
  return impl_->keyframes(name);
}
SelectorScope StyleEngine::selector_scope() const { return impl_->selector_scope(); }

bool StyleEngine::uses_pseudo_class(Symbol pseudo) const {
  return impl_->uses_pseudo_class(pseudo);
}
void StyleEngine::clear() { impl_->clear(); }
void StyleEngine::clear_baseline_styles() { impl_->clear_baseline_styles(); }
void StyleEngine::forget_element(const Element* element) noexcept {
  impl_->forget_element(element);
}
size_t StyleEngine::tracked_element_count() const noexcept {
  return impl_->tracked_element_count();
}

} // namespace gUIkits
