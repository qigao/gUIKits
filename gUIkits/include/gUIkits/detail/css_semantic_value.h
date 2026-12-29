#pragma once

#include <gUIkits/export.h>

#include <gUIkits/types.h>

#include <cstdint>
#include <string_view>

namespace gUIkits::detail {

enum class CssLiteralState : std::uint8_t {
    Invalid,
    Concrete,
    Deferred,
};

template <typename T>
struct CssLiteralResult {
    CssLiteralState state = CssLiteralState::Invalid;
    T value{};

    bool is_concrete() const noexcept {
        return state == CssLiteralState::Concrete;
    }

    bool is_deferred() const noexcept {
        return state == CssLiteralState::Deferred;
    }
};

GUIKITS_API CssLiteralResult<float> parse_css_number_literal(
    std::string_view raw_value) noexcept;

GUIKITS_API CssLiteralResult<Color> parse_css_color_literal(
    std::string_view raw_value) noexcept;

GUIKITS_API CssLiteralResult<Visibility> parse_css_visibility_literal(
    std::string_view raw_value) noexcept;

GUIKITS_API CssLiteralResult<float> parse_css_angle_literal(
    std::string_view raw_value) noexcept;

GUIKITS_API CssLiteralResult<float> parse_css_context_independent_length_literal(
    std::string_view raw_value) noexcept;

GUIKITS_API CssLiteralResult<float> parse_css_border_width_literal(
    std::string_view raw_value) noexcept;

} // namespace gUIkits::detail
