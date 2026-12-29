#pragma once

#include <gUIkits/export.h>

#include <gUIkits/detail/style_property_registry.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <variant>

namespace gUIkits::detail {

using CompiledCssStorage =
    std::variant<std::monostate, float, Color, Visibility>;

struct CompiledCssLiteral {
    const cmeta_type_desc* type = nullptr;
    CompiledCssStorage value{};

    bool has_value() const noexcept {
        return type != nullptr && value.index() != 0;
    }
};

struct CompiledPropertyWrite {
    const StylePropertyDesc* property = nullptr;
    CompiledCssLiteral value{};
};

struct CompiledPropertyWriteList {
    std::array<CompiledPropertyWrite, 3> writes{};
    std::size_t count = 0;

    bool empty() const noexcept { return count == 0; }
    std::size_t size() const noexcept { return count; }

    const CompiledPropertyWrite& operator[](std::size_t index) const noexcept {
        return writes[index];
    }
};

GUIKITS_API CompiledCssLiteral compile_css_literal(
    const StylePropertyDesc* property,
    std::string_view raw_value) noexcept;

GUIKITS_API CompiledPropertyWriteList compile_css_property_writes(
    std::string_view property_name,
    std::string_view raw_value) noexcept;

} // namespace gUIkits::detail
