#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/css_stylesheet.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>

#include <graphics/cmeta_types.h>
#include <tinytest.hpp>

#include <variant>

using namespace gUIkits;
using namespace gUIkits::detail;

suite("gUIkits typed CSS declaration literals") {
    it("compiles context-independent opacity once") {
        const auto* opacity = style_property_find("opacity");
        const auto compiled = compile_css_literal(opacity, " 0.625 ");

        check_true(compiled.has_value());
        check_true(cmeta_type_equal(compiled.type, &cmeta_type_float));
        check_true(std::holds_alternative<float>(compiled.value));
        check_within(std::get<float>(compiled.value), 0.625f, 0.0001f);
    }

    it("keeps deferred opacity values on the legacy path") {
        const auto* opacity = style_property_find("opacity");

        check_false(compile_css_literal(opacity, "var(--opacity)").has_value());
        check_false(compile_css_literal(opacity, "calc(1 - 0.2)").has_value());
        check_false(compile_css_literal(opacity, "50%").has_value());
        check_false(compile_css_literal(opacity, "0.5junk").has_value());
    }

    it("compiles the visibility discrete enum with CMeta identity") {
        const auto* visibility = style_property_find("visibility");
        check_not_null(visibility);
        check_true(cmeta_type_desc_valid(visibility->type));

        const auto compiled = compile_css_literal(visibility, "hidden");
        check_true(compiled.has_value());
        check_true(cmeta_type_equal(compiled.type, visibility->type));
        check_true(std::holds_alternative<Visibility>(compiled.value));
        check(std::get<Visibility>(compiled.value) == Visibility::Hidden);

        check_false(compile_css_literal(visibility, "inherit").has_value());
        check_false(
            compile_css_literal(visibility, "var(--visibility)").has_value());
    }

    it("compiles safe context-independent color literals") {
        const auto* background = style_property_find("background-color");
        const auto* outline = style_property_find("outline-color");
        const auto* ring = style_property_find("ring-color");
        const auto* ring_offset = style_property_find("ring-offset-color");

        for (const auto* property : {background, outline, ring, ring_offset}) {
            check_not_null(property);
        }

        const auto hex = compile_css_literal(background, "#336699");
        const auto rgb = compile_css_literal(outline, "rgb(255 0 128 / 50%)");
        const auto hsl = compile_css_literal(ring, "hsl(120 100% 25%)");
        const auto oklch =
            compile_css_literal(ring_offset, "oklch(62% 0.1 250)");
        const auto mixed = compile_css_literal(
            background, "color-mix(in srgb, #000000 25%, #ffffff)");

        for (const auto* compiled : {&hex, &rgb, &hsl, &oklch, &mixed}) {
            check_true(compiled->has_value());
            check_true(cmeta_type_equal(compiled->type,
                                        &gUIkits::graphics::cmeta_type_color));
            check_true(std::holds_alternative<Color>(compiled->value));
        }

        const auto color = std::get<Color>(hex.value);
        check_within(color.r, 0.2f, 0.001f);
        check_within(color.g, 0.4f, 0.001f);
        check_within(color.b, 0.6f, 0.001f);
    }

    it("compiles context-independent effect lengths") {
        const auto* outline_width = style_property_find("outline-width");
        const auto* outline_offset = style_property_find("outline-offset");
        const auto* ring_width = style_property_find("ring-width");
        const auto* ring_offset = style_property_find("ring-offset");

        const auto thin = compile_css_literal(outline_width, "thin");
        const auto px = compile_css_literal(outline_offset, "2px");
        const auto ring = compile_css_literal(ring_width, "3.5");
        const auto offset = compile_css_literal(ring_offset, "-1px");

        for (const auto* compiled : {&thin, &px, &ring, &offset}) {
            check_true(compiled->has_value());
            check_true(cmeta_type_equal(compiled->type, &cmeta_type_float));
            check_true(std::holds_alternative<float>(compiled->value));
        }
        check_within(std::get<float>(thin.value), 1.0f, 0.0001f);
        check_within(std::get<float>(px.value), 2.0f, 0.0001f);
    }

    it("defers context-dependent effect lengths") {
        const auto* outline = style_property_find("outline-offset");
        const auto* ring = style_property_find("ring-width");

        check_false(compile_css_literal(outline, "10%").has_value());
        check_false(compile_css_literal(outline, "2rem").has_value());
        check_false(compile_css_literal(ring, "10vw").has_value());
        check_false(
            compile_css_literal(ring, "calc(1px + 2px)").has_value());
        check_false(
            compile_css_literal(ring, "var(--ring-width)").has_value());
    }

    it("compiles individual transforms into bounded typed writes") {
        const auto translate =
            compile_css_property_writes("translate", "12px -4px");
        check(translate.size() == static_cast<std::size_t>(2));
        check(translate[0].property->id == StylePropertyId::TransformX);
        check(translate[1].property->id == StylePropertyId::TransformY);
        check_within(std::get<float>(translate[0].value.value),
                       12.0f, 0.0001f);
        check_within(std::get<float>(translate[1].value.value),
                       -4.0f, 0.0001f);

        const auto uniform = compile_css_property_writes("scale", "2");
        check(uniform.size() == static_cast<std::size_t>(3));
        check(uniform[0].property->id == StylePropertyId::TransformScale);
        check_within(std::get<float>(uniform[0].value.value),
                       2.0f, 0.0001f);

        const auto non_uniform =
            compile_css_property_writes("scale", "2 3");
        check(non_uniform.size() == static_cast<std::size_t>(3));
        check_within(std::get<float>(non_uniform[0].value.value),
                       1.0f, 0.0001f);
        check_within(std::get<float>(non_uniform[1].value.value),
                       2.0f, 0.0001f);
        check_within(std::get<float>(non_uniform[2].value.value),
                       3.0f, 0.0001f);

        const auto rotate =
            compile_css_property_writes("rotate", ".25turn");
        check(rotate.size() == static_cast<std::size_t>(1));
        check(rotate[0].property->id == StylePropertyId::TransformRotate);
        check_within(std::get<float>(rotate[0].value.value),
                       90.0f, 0.0001f);
    }

    it("keeps dependent and compound transforms on fallback") {
        check_true(
            compile_css_property_writes("translate", "50% 2px").empty());
        check_true(
            compile_css_property_writes("translate", "var(--x) 2px").empty());
        check_true(
            compile_css_property_writes("scale", "calc(1 + .5)").empty());
        check_true(
            compile_css_property_writes("rotate", "var(--angle)").empty());
        check_true(
            compile_css_property_writes(
                "transform", "translate(1px, 2px) scale(2)")
                .empty());
    }

    it("keeps dependent and unsafe color properties on the fallback path") {
        const auto* background = style_property_find("background-color");
        const auto* border = style_property_find("border-color");
        const auto* text = style_property_find("color");
        const auto* shadow = style_property_find("box-shadow-color");
        const auto* font_size = style_property_find("font-size");

        check_false(
            compile_css_literal(background, "var(--surface)").has_value());
        check_false(
            compile_css_literal(background, "currentColor").has_value());
        check_false(compile_css_literal(border, "#336699").has_value());
        check_false(compile_css_literal(text, "#336699").has_value());
        check_false(compile_css_literal(shadow, "#336699").has_value());
        check_false(compile_css_literal(font_size, "16px").has_value());
    }
};

suite("gUIkits CSS stylesheet frontend") {
    it("lowers Tailwind apply, selectors, declarations, and media into typed style IR") {
        const auto compiled = compile_css_style_layer(R"css(
            @import "tailwindcss";
            #shell, .card.is-active {
              @apply flex gap-[12px] text-[#152541];
              background: #ffffff;
              --chart-accent: #3b60da;
            }
            #shell .button:hover[aria-pressed="true"] {
              color: #173653 !important;
            }
            @media (max-width: 690px) {
              #shell { @apply flex-col; padding: 10px 12px; }
            }
        )css");

        check_true(static_cast<bool>(compiled));
        if (!compiled) return;
        check_equal(compiled.layer.rules.size(), std::size_t{3});

        const auto& base = compiled.layer.rules[0];
        check_equal(base.targets.size(), std::size_t{2});
        check_equal(base.apply_tokens,
                    std::string("flex gap-[12px] text-[#152541]"));
        check_equal(base.declarations.size(), std::size_t{2});
        check_equal(base.declarations[1].property,
                    std::string("--chart-accent"));

        const auto& interactive = compiled.layer.rules[1];
        check_equal(interactive.targets.size(), std::size_t{1});
        check_equal(interactive.targets[0].size(), std::size_t{2});
        check_equal(interactive.targets[0][1].states[0],
                    std::string("hover"));
        check_equal(interactive.targets[0][1].attrs[0].name,
                    std::string("aria-pressed"));
        check_true(interactive.declarations[0].important);

        const auto& responsive = compiled.layer.rules[2];
        check_true(responsive.media.max_width.has_value());
        check_within(*responsive.media.max_width, 690.0f, 0.001f);

        Box box(nullptr);
        auto* shell = box.create("div", "shell");
        auto* button = box.create("button", "action");
        button->add_class("button");
        button->set_attribute("aria-pressed", "true");
        shell->append(button);
        box.set_root(shell);
        box.load_style_layer(compiled.layer);
        box.set_viewport(800.0f, 600.0f);
        box.update();
        check(shell->computed_style().display == Display::Flex);
        check_within(shell->computed_style().background_color.r, 1.0f, 0.001f);
        check_equal(shell->computed_style().get_variable("--chart-accent"),
                    std::string("#3b60da"));
    }

    it("rejects unsupported imports and malformed selector blocks") {
        const auto universal =
            compile_css_style_layer("* { box-sizing: border-box; }");
        check_true(static_cast<bool>(universal));
        if (universal) {
            check_equal(universal.layer.rules[0].targets[0][0].tag,
                        std::string("*"));
        }

        const auto pseudo = compile_css_style_layer(R"css(
            .list > .card:not(.disabled):nth-child(2)::selection-layer {
              color: red;
            }
            @keyframes reveal {
              from { motion-progress: 0; opacity: 0.4; }
              100% { motion-progress: 1; opacity: 1; }
            }
            @media (prefers-reduced-motion: reduce) {
              .card { animation-duration: 1ms; }
            }
        )css");
        check_true(static_cast<bool>(pseudo));
        if (pseudo) {
            const auto& selected = pseudo.layer.rules[0].targets[0][1];
            check_equal(selected.part, std::string("selection-layer"));
            check_equal(selected.except_class, std::string("disabled"));
            check_equal(selected.nth_child, std::string("2"));
            check(selected.via == StyleRelation::Parent);
            check_equal(pseudo.layer.keyframes.size(), std::size_t{1});
            check_equal(pseudo.layer.keyframes[0].tracks.size(), std::size_t{2});
            check_equal(pseudo.layer.keyframes[0].tracks[0].stops.size(),
                        std::size_t{2});
            check_true(pseudo.layer.rules[1].media.reduce_motion.value_or(false));
        }

        const auto bad_import =
            compile_css_style_layer("@import \"remote.css\";");
        check_false(static_cast<bool>(bad_import));
        check(bad_import.error.code == CssCompileErrorCode::UnsupportedAtRule);

        const auto bad_selector =
            compile_css_style_layer(".card:has(.active) { color: red; }");
        check_false(static_cast<bool>(bad_selector));
        check(bad_selector.error.code == CssCompileErrorCode::UnsupportedSelector);
    }
};
