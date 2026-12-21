/*
 * gUIkits - StyleEngine stylesheet lifecycle, and cascade
 */

#include "style_engine_internal.h"
#include "default_style_assets.h"

#include <gUIkits/box.h>
#include <gUIkits/tailwindcss.h>
#include "tailwindcss_internal.h"
#include <gUIkits/detail/css_length.h>
#include <gUIkits/detail/css_semantic_value.h>
#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/detail/tailwind_style_apply.h>
#include <gUIkits/transition.h>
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
  std::unordered_set<Symbol, SymbolHash> generated;

  void add(ComplexSelector target, DeclarationList props, std::vector<MediaQueryList> media) {
    if (target.steps.empty() || props.empty()) return;
    const auto& key = target.steps.back().selector;
    const auto index = rules.size();
    if (key.id.id) ids[key.id].push_back(index);
    else if (!key.classes.empty()) classes[*key.classes.begin()].push_back(index);
    else if (key.type.id && key.type != Symbol("*")) tags[key.type].push_back(index);
    else any.push_back(index);
    const auto priority = calculate_specificity(target);
    rules.push_back({std::move(target), std::move(props), priority, std::move(media), {}});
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
#ifdef GUIKITS_LEGACY_STYLES
  void parse_css(const std::string &css) {
    stylesheets_.clear();
    const StylesheetId id = next_stylesheet_id_++;
    stylesheets_.push_back({id, css, "<inline>"});
    rebuild_stylesheets();
  }

  void append_css(const std::string& css) {
    const StylesheetId id = next_stylesheet_id_++;
    stylesheets_.push_back({id, css, "<inline>"});
    rebuild_stylesheets();
  }

  CssLoadResult load_stylesheet(const std::string& css,
                                const CssLoadOptions& options) {
    const StylesheetId id = next_stylesheet_id_++;
    CssLoadResult result;
    result.stylesheet_id = id;
    stylesheets_.push_back({id, css, options.source});
    collect_diagnostics_for_ = id;
    active_diagnostics_ = &result.diagnostics;
    try {
      rebuild_stylesheets();
    } catch (const std::exception& error) {
      active_source_css_ = nullptr;
      add_diagnostic(CssDiagnosticSeverity::Error, {}, {}, {}, error.what());
    }
    active_diagnostics_ = nullptr;
    collect_diagnostics_for_ = 0;

    if ((options.strict && !result.diagnostics.empty()) ||
        result.has_errors()) {
      stylesheets_.pop_back();
      rebuild_stylesheets();
      return result;
    }
    result.applied = true;
    return result;
  }

  CssLoadResult replace_stylesheet(StylesheetId stylesheet_id,
                                   const std::string& css,
                                   const CssLoadOptions& options) {
    CssLoadResult result;
    result.stylesheet_id = stylesheet_id;
    auto it = std::find_if(stylesheets_.begin(), stylesheets_.end(),
                           [stylesheet_id](const StylesheetRecord& sheet) {
                             return sheet.id == stylesheet_id;
                           });
    if (it == stylesheets_.end()) {
      result.diagnostics.push_back(
          {CssDiagnosticSeverity::Error, options.source, 0, 0, {}, {}, {},
           "unknown stylesheet id"});
      return result;
    }

    const StylesheetRecord previous = *it;
    it->native.reset();
    it->css = css;
    it->source = options.source;
    collect_diagnostics_for_ = stylesheet_id;
    active_diagnostics_ = &result.diagnostics;
    try {
      rebuild_stylesheets();
    } catch (const std::exception& error) {
      active_source_css_ = nullptr;
      add_diagnostic(CssDiagnosticSeverity::Error, {}, {}, {}, error.what());
    }
    active_diagnostics_ = nullptr;
    collect_diagnostics_for_ = 0;

    if ((options.strict && !result.diagnostics.empty()) ||
        result.has_errors()) {
      *it = previous;
      rebuild_stylesheets();
      return result;
    }
    result.applied = true;
    return result;
  }

#endif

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
      stylesheets_.push_back({id, {}, "<native>", std::move(program)});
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
      if (item.contains("has")) {
        if (nested) throw std::invalid_argument("nested descendant predicate");
        std::string ignored;
        token.descendant = std::make_shared<ComplexSelector>(
            compile_target(item.at("has"), anchor, ignored, true));
      }
      if (item.contains("unlessAttr")) token.excluded_attribute = Symbol(item.at("unlessAttr").get<std::string>());
      if (item.contains("id")) token.id = Symbol(item.at("id").get<std::string>());
      if (item.contains("tag")) token.type = Symbol(item.at("tag").get<std::string>());
      if (item.contains("class"))
        for (const auto& cls : item.at("class")) token.classes.insert(Symbol(cls.get<std::string>()));
      if (item.contains("except"))
        token.excluded_classes.emplace_back(item.at("except").get<std::string>());
      if (item.contains("state"))
        for (const auto& state : item.at("state")) token.pseudo_classes.emplace_back(state.get<std::string>());
      if (item.contains("nthChild")) {
        const auto index = item.at("nthChild").get<int>();
        if (index < 1) throw std::invalid_argument("expected a positive child index");
        token.pseudo_functions.emplace_back("nth-child(" + std::to_string(index) + ")");
      }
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
    MediaQuery query;
    auto& constraints = query.constraints;
    if (item.contains("minWidth"))
      constraints.push_back({MediaConstraintType::MinWidth, item.at("minWidth").get<float>()});
    if (item.contains("maxWidth"))
      constraints.push_back({MediaConstraintType::MaxWidth, item.at("maxWidth").get<float>()});
    if (item.contains("maxHeight"))
      constraints.push_back({MediaConstraintType::MaxHeight, item.at("maxHeight").get<float>()});
    if (item.value("reduceMotion", false))
      constraints.push_back({MediaConstraintType::PrefersReducedMotionReduce, 0});
    if (item.value("dark", false))
      constraints.push_back({MediaConstraintType::PrefersColorSchemeDark, 0});
    if (!constraints.empty()) return {MediaQueryList{{std::move(query)}}};
#ifdef GUIKITS_LEGACY_STYLES
    if (item.contains("media")) return {parse_media_query_list(item.at("media").get<std::string>())};
#else
    if (item.contains("media")) throw std::invalid_argument("use native utility media variants");
#endif
    return {};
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

      // Preserve pixel values exactly, independent of the root font size.
      static const std::unordered_map<std::string, std::string> arbitrary = {
        {"w", "width"}, {"h", "height"}, {"min-w", "min-width"}, {"min-h", "min-height"},
        {"max-w", "max-width"}, {"max-h", "max-height"}, {"m", "margin"}, {"p", "padding"},
        {"ml", "margin-left"}, {"mr", "margin-right"}, {"mt", "margin-top"}, {"mb", "margin-bottom"},
        {"pl", "padding-left"}, {"pr", "padding-right"}, {"pt", "padding-top"}, {"pb", "padding-bottom"},
        {"top", "top"}, {"bottom", "bottom"}, {"left", "left"}, {"right", "right"},
        {"gap", "gap"}, {"gap-x", "column-gap"}, {"gap-y", "row-gap"}, {"text", "font-size"},
        {"leading", "line-height"}, {"tracking", "letter-spacing"}, {"rounded", "border-radius"},
        {"bg", "background-color"}, {"opacity", "opacity"}, {"basis", "flex-basis"}, {"z", "z-index"}
      };
      const auto pos = name.find("-[");
      auto found = arbitrary.find(name.substr(0, pos));
      if (pos == std::string::npos || pos + 3 >= name.size() || name.back() != ']' || found == arbitrary.end())
        throw std::invalid_argument("unknown native utility: " + name);
      const auto value = name.substr(pos + 2, name.size() - pos - 3);
      const bool text_color = found->first == "text" && (value.front() == '#' || value.rfind("var(", 0) == 0);
      props.emplace_back(text_color ? "color" : found->second, value, false, props.size());
    }
  }

  static CompiledAnimationProgram compile_native_animation(const JsonValue& tracks) {
    using Id = detail::StylePropertyId;
    static const std::unordered_map<std::string, Id> properties = {
        {"translateX", Id::TransformX}, {"translateY", Id::TransformY}, {"opacity", Id::Opacity}};
    CompiledAnimationProgram animation;
    for (auto it = tracks.begin(); it != tracks.end(); ++it) {
      CompiledAnimationTrack track;
      track.property = detail::style_property_descriptor(properties.at(it.key()));
      float previous = -1.f;
      for (const auto& point : it.value()) {
        if (!point.is_array() || point.size() != 2) throw std::invalid_argument("invalid keyframe");
        const float offset = point[0].get<float>();
        const float value = point[1].get<float>();
        if (!(offset >= 0 && offset <= 1 && offset > previous) || !std::isfinite(value))
          throw std::invalid_argument("invalid native animation track");
        track.keyframes.push_back({offset, {&cmeta_type_float, TransitionStorage{value}}});
        previous = offset;
      }
      if (track.keyframes.empty()) throw std::invalid_argument("empty native animation track");
      animation.tracks.push_back(std::move(track));
    }
    return animation;
  }

  StylesheetId load_native_styles(const std::string& source) {
    const auto recipes = JsonValue::parse(source);
    if (!recipes.is_array()) throw std::invalid_argument("expected a native style array");
    auto program = std::make_shared<NativeLayer>();
    for (const auto& recipe : recipes) {
      if (recipe.contains("keyframes")) {
        program->animations[recipe.at("keyframes").get<std::string>()] =
            compile_native_animation(recipe.at("tracks"));
        continue;
      }
      DeclarationList properties;
      if (recipe.contains("apply"))
        apply_utilities(recipe.at("apply").get<std::string>(), properties);
      if (recipe.contains("set")) {
        for (const auto& pair : recipe.at("set")) {
          if (!pair.is_array() || pair.size() < 2 || pair.size() > 3)
            throw std::invalid_argument("invalid native style assignment");
          properties.emplace_back(pair[0].get<std::string>(), pair[1].get<std::string>(),
                                  pair.size() == 3 && pair[2].get<bool>(), properties.size());
        }
      } else if (!recipe.contains("apply")) {
        throw std::invalid_argument("expected native style assignments or utilities");
      }
      const auto media = variants(recipe);
      for (const auto& path : recipe.at("targets")) {
        std::string part;
        auto target = compile_target(path, {}, part);
        auto props = properties;
        if (!part.empty()) normalize_selector_props(part, props, program->generated);
        program->add(std::move(target), std::move(props), media);
      }
    }
    return install_layer(0, std::move(program));
  }

  StylesheetId set_utilities(StylesheetId id, const tailwind::UtilityCatalog& catalog,
                             const std::vector<std::string>& tokens) {
    auto program = std::make_shared<NativeLayer>();
    const auto& definitions = catalog.definitions().at("tokens");
    for (const auto& name : tokens) {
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
        } else if (item.contains("selector")) {
#ifdef GUIKITS_LEGACY_STYLES
          // Explicit relative targets in older catalogs. Never interpolate
          // a user class name into a selector or serialize its assignments.
          auto text = item.at("selector").get<std::string>();
          auto pseudo = text.find("::");
          if (pseudo != std::string::npos) {
            part = text.substr(pseudo);
            text.resize(pseudo);
          }
          target = parse_complex_selector(tailwind::detail::replace_all(text, "&", ".__tw_anchor"));
          for (auto& step : target.steps)
            if (step.selector.classes.erase(Symbol("__tw_anchor"))) step.selector.classes.insert(Symbol(name));
#else
          throw std::invalid_argument("use a structured utility target");
#endif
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
        if (!part.empty()) normalize_selector_props(part, props, program->generated);
        program->add(std::move(target), std::move(props), variants(item));
      };
      expand(expand, name);
    }
    return install_layer(id, std::move(program));
  }

  void apply_styles(Element *elem) {
    if (!elem || !elem->computed_style)
      return;

    current_element_ = elem;
    container_registrations_[elem] = ContainerRegistration{};

    // A repeated pass must restore the baseline without constructing and
    // discarding a copy of the current style (including inherited variables).
    auto [baseline_it, inserted] = baseline_styles_.try_emplace(elem, *elem->computed_style);
    if (!inserted) *elem->computed_style = baseline_it->second;

    // Step 1: Inherit properties from parent
    if (elem->parent_elem() && elem->parent_elem()->computed_style) {
      auto* parent_style = elem->parent_elem()->computed_style;
      auto* style = elem->computed_style;

      // Inherit variables
      for (const auto &[name, value] : parent_style->variables) {
        if (!is_non_inherited_property_projection(name) &&
            !pseudo_element_properties_.count(name)) {
          style->variables[name] = value;
        }
      }

      // Inherit typographic properties
      style->text_color = parent_style->text_color;
      style->font_family = parent_style->font_family;
      style->font_size = parent_style->font_size;
      style->font_weight = parent_style->font_weight;
      style->font_style = parent_style->font_style;
      style->direction = parent_style->direction;
      style->text_align = parent_style->text_align;
      style->has_text_shadow = parent_style->has_text_shadow;
      style->text_shadow = parent_style->text_shadow;
      style->text_shadows = parent_style->text_shadows;
      style->visibility = parent_style->visibility;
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
      if (sheet.native) sheet.native->visit(*elem, match);
      else for (size_t index = sheet.first; index < sheet.last; ++index) match(rules_[index], index);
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
      if (declaration.property.size() > 2 && declaration.property[0] == '-' &&
          declaration.property[1] == '-') {
        apply_property(declaration.property, declaration.value,
                       elem->computed_style);
      }
    }

    // Element custom properties are the inline declaration layer consumed by
    // C++ bindings and designers. They remain separate from ComputedStyle so
    // recomputing the cascade cannot discard their source values.
    for (const auto& [name, value] : elem->custom_properties()) {
      elem->computed_style->variables[name] = value;
    }

    // Pass 1b: direction must be stable before logical properties map to
    // physical sides, regardless of declaration order.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.property == "direction") {
        apply_property(declaration.property, declaration.value,
                       elem->computed_style);
      }
    }

    // Pass 2a: Resolve final text color before properties that consume currentColor.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.property == "color") {
        apply_property(declaration.property, declaration.value,
                       elem->computed_style);
      }
    }

    // Pass 2b: Apply other properties after currentColor has a stable source.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      const auto& prop = declaration.property;
      if (!(prop.size() > 2 && prop[0] == '-' && prop[1] == '-') &&
          prop != "color" && prop != "direction") {
        if (!apply_compiled_declaration(declaration, elem->computed_style)) {
          apply_property(prop, declaration.value, elem->computed_style);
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
      auto applied = tailwind::apply_native_style(*native, *elem->computed_style, state);
      if (!applied) {
        throw std::runtime_error("admitted native-paint evaluation failed: " +
                                 applied.diagnostic.message);
      }
      *elem->computed_style = std::move(*applied.style);
    }

    // Binding/controller overrides are already typed and descriptor-validated.
    // Apply them after the CSS cascade so recomputation cannot discard them.
    for (const auto& [property_id, value] :
         elem->registered_style_numbers()) {
      if (const auto* property =
              detail::style_property_descriptor(property_id)) {
        (void)detail::style_property_write(
            *property, *elem->computed_style, &cmeta_type_float, &value);
      }
    }

    for (const auto& [property_id, value] : elem->registered_style_colors()) {
      if (const auto* property = detail::style_property_descriptor(property_id)) {
        (void)detail::style_property_write(
            *property, *elem->computed_style, &gUIkits::graphics::cmeta_type_color, &value);
      }
    }

    // Composite controls paint their visible control surface through stable
    // child parts. Project author-facing host box properties into inherited
    // internal tokens so normal CSS remains useful without overriding a
    // directly styled part or a legacy widget variable.
    const std::string* role = elem->attribute("role");
    if (role && (*role == "checkbox" || *role == "switch")) {
      bool has_background = false;
      bool has_border_color = false;
      bool has_border_width = false;
      bool has_border_radius = false;
      for (const auto& matched : matched_declarations) {
        const auto& prop = matched.declaration->property;
        has_background = has_background || prop == "background" ||
                         prop == "background-color";
        has_border_color = has_border_color || prop == "border" ||
                           prop == "border-color" ||
                           prop == "border-top-color" ||
                           prop == "border-right-color" ||
                           prop == "border-bottom-color" ||
                           prop == "border-left-color";
        has_border_width = has_border_width || prop == "border" ||
                           prop == "border-width" ||
                           prop == "border-top-width" ||
                           prop == "border-right-width" ||
                           prop == "border-bottom-width" ||
                           prop == "border-left-width";
        has_border_radius = has_border_radius || prop == "border-radius" ||
                            prop == "border-top-left-radius" ||
                            prop == "border-top-right-radius" ||
                            prop == "border-bottom-right-radius" ||
                            prop == "border-bottom-left-radius";
      }
      auto* style = elem->computed_style;
      if (has_background) {
        style->variables[Symbol("--host-control-background")] =
            color_to_css_variable_value(style->background_color);
      }
      if (has_border_color) {
        style->variables[Symbol("--host-control-border-color")] =
            color_to_css_variable_value(style->border_color);
      }
      if (has_border_width) {
        style->variables[Symbol("--host-control-border-width")] =
            std::to_string(*std::max_element(std::begin(style->border_width),
                                             std::end(style->border_width))) +
            "px";
      }
      if (has_border_radius) {
        style->variables[Symbol("--host-control-border-radius")] =
            std::to_string(style->border_radius[0]) + "px";
      }
    }

    current_element_ = nullptr;
  }

  void clear() {
    stylesheets_.clear();
    rules_.clear();
    pseudo_dependencies_.clear();
    pseudo_element_properties_.clear();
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

  bool uses_pseudo_class(Symbol pseudo) const {
    return pseudo_dependencies_.count(pseudo) > 0;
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
    std::string css;
    std::string source;
    std::shared_ptr<const NativeLayer> native;
    size_t first = 0, last = 0;
  };

  std::vector<StylesheetRecord> stylesheets_;
  std::vector<CSSRule> rules_;
  std::unordered_set<Symbol, SymbolHash> pseudo_dependencies_;
  std::unordered_set<Symbol, SymbolHash> pseudo_element_properties_;
  std::unordered_map<std::string, CompiledAnimationProgram> keyframes_;
  std::unordered_map<const Element *, ComputedStyle> baseline_styles_;
  std::unordered_map<const Element*, ContainerRegistration> container_registrations_;
  const Element* current_element_ = nullptr;
  uint64_t next_declaration_order_ = 0;
  StylesheetId next_stylesheet_id_ = 1;
#ifdef GUIKITS_LEGACY_STYLES
  StylesheetId active_stylesheet_id_ = 0;
  StylesheetId collect_diagnostics_for_ = 0;
  std::string active_source_ = "<inline>";
  const std::string* active_source_css_ = nullptr;
  std::vector<CssDiagnostic>* active_diagnostics_ = nullptr;

#endif
  void rebuild_stylesheets() {
    rules_.clear();
    keyframes_.clear();
    pseudo_dependencies_.clear();
    pseudo_element_properties_.clear();
    container_registrations_.clear();
    next_declaration_order_ = 0;
    for (auto& sheet : stylesheets_) {
      if (sheet.native) {
        for (const auto& [name, animation] : sheet.native->animations)
          keyframes_[name] = animation;
        pseudo_element_properties_.insert(sheet.native->generated.begin(), sheet.native->generated.end());
        for (const auto& rule : sheet.native->rules)
          collect_selector_pseudo_classes(rule.selector, pseudo_dependencies_);
        continue;
      }
#ifdef GUIKITS_LEGACY_STYLES
      sheet.first = rules_.size();
      active_stylesheet_id_ = sheet.id;
      active_source_ = sheet.source.empty() ? "<inline>" : sheet.source;
      const std::string normalized_css = normalize_css_for_parser(sheet.css);
      active_source_css_ = &normalized_css;
      parse_css_fragment(normalized_css, {});
      sheet.last = rules_.size();
      active_source_css_ = nullptr;
#endif
    }
#ifdef GUIKITS_LEGACY_STYLES
    active_stylesheet_id_ = 0;
#endif
  }

#ifdef GUIKITS_LEGACY_STYLES
#include "../tests/fixtures/text_style_reader.inc"
#endif

  static void normalize_selector_props(std::string& selector, DeclarationList& props,
                                       std::unordered_set<Symbol, SymbolHash>& generated) {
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
      const auto remap = [&](std::string name, std::string mapped_value) {
        // Generated boxes belong only to the matching element. Keep their
        // internal properties local while normal CSS variables still cascade.
        if (pseudo == PseudoKind::Before || pseudo == PseudoKind::After)
          generated.insert(Symbol(name));
        remapped.push_back({std::move(name), std::move(mapped_value),
                            declaration.important, declaration.source_order});
      };
      if (pseudo == PseudoKind::Placeholder) {
        if (prop == "color") {
          const auto serialized = color_to_css_variable_value(parse_color(value));
          remap("--input-placeholder", serialized);
          remap("--textarea-placeholder", serialized);
        }
        continue;
      }

      if (pseudo == PseudoKind::Selection) {
        if (prop == "color") {
          const auto serialized = color_to_css_variable_value(parse_color(value));
          remap("--selection-color", serialized);
          remap("--input-selection-color", serialized);
          remap("--textarea-selection-color", serialized);
        } else if (prop == "background-color" || prop == "background") {
          const auto serialized = color_to_css_variable_value(parse_color(value));
          remap("--selection-bg", serialized);
          remap("--input-selection-bg", serialized);
          remap("--textarea-selection-bg", serialized);
        }
        continue;
      }

      const std::string prefix =
          pseudo == PseudoKind::Before ? "--before-" : "--after-";
      if (prop == "color" || prop == "background-color" || prop == "background") {
        remap(prefix + prop, color_to_css_variable_value(parse_color(value)));
      } else if (prop == "border-color") {
        remap(prefix + prop, color_to_css_variable_value(parse_color(value)));
      } else if (prop == "border") {
        bool hidden_style = false;
        for (const auto& token : split_css_tokens(value)) {
          if (is_border_style_token(token)) {
            hidden_style = hidden_style || is_border_style_hidden(token);
            continue;
          }
          if (is_color_value_token(token)) {
            remap(prefix + "border-color",
                  color_to_css_variable_value(parse_color(token)));
            continue;
          }
          remap(prefix + "border-width", token);
        }
        if (hidden_style) {
          remap(prefix + "border-width", "0");
        }
      } else if (prop == "content") {
        remap(prefix + prop, strip_quotes_copy(value));
      } else if (prop == "width" || prop == "height" || prop == "top" ||
                 prop == "left" || prop == "right" || prop == "bottom" ||
                 prop == "font-size" || prop == "display" ||
                 prop == "border-width" || prop == "border-radius" ||
                 prop == "opacity" || prop == "inset" ||
                 prop == "inset-x" || prop == "inset-y") {
        remap(prefix + prop, value);
      }
    }
    props = std::move(remapped);
  }

  void apply_property(const std::string& prop, const std::string& raw_value,
                      ComputedStyle* style) {
    style_detail::apply_css_property(prop, raw_value, style, current_element_,
                                     &container_registrations_);
  }

  static Color parse_color(const std::string& value) {
    return style_detail::parse_css_color(value);
  }
};

StyleEngine::StyleEngine() : impl_(new Impl()) {}
StyleEngine::~StyleEngine() = default;
StylesheetId StyleEngine::load_native_styles(const std::string& source) {
  return impl_->load_native_styles(source);
}
StylesheetId StyleEngine::set_utilities(StylesheetId id, const tailwind::UtilityCatalog& catalog,
                                        const std::vector<std::string>& tokens) {
  return impl_->set_utilities(id, catalog, tokens);
}
#ifdef GUIKITS_LEGACY_STYLES
void StyleEngine::parse_css(const std::string &css) { impl_->parse_css(css); }
void StyleEngine::append_css(const std::string& css) { impl_->append_css(css); }
#endif
bool StyleEngine::matches(const Element* elem, const std::string& selector) const {
  return impl_->matches(elem, selector);
}
#ifdef GUIKITS_LEGACY_STYLES
CssLoadResult StyleEngine::load_stylesheet(const std::string& css,
                                           const CssLoadOptions& options) {
  return impl_->load_stylesheet(css, options);
}
CssLoadResult StyleEngine::replace_stylesheet(
    StylesheetId stylesheet_id, const std::string& css,
    const CssLoadOptions& options) {
  return impl_->replace_stylesheet(stylesheet_id, css, options);
}
#endif
bool StyleEngine::remove_styles(StylesheetId stylesheet_id) {
  return impl_->remove_styles(stylesheet_id);
}
void StyleEngine::apply_styles(Element *elem) { impl_->apply_styles(elem); }
const CompiledAnimationProgram* StyleEngine::keyframes(
    const std::string& name) const {
  return impl_->keyframes(name);
}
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

#ifdef GUIKITS_LEGACY_STYLES
bool CssLoadResult::has_errors() const {
  return std::any_of(diagnostics.begin(), diagnostics.end(),
                     [](const CssDiagnostic& diagnostic) {
                       return diagnostic.severity == CssDiagnosticSeverity::Error;
                     });
}

#endif
} // namespace gUIkits
