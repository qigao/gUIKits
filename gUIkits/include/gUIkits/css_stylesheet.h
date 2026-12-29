#pragma once

#include <gUIkits/export.h>

#include <gUIkits/style_program.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace gUIkits {

enum class CssCompileErrorCode {
  None,
  ResourceLimit,
  MalformedSyntax,
  UnsupportedAtRule,
  UnsupportedSelector,
  InvalidDeclaration,
};

struct CssCompileError {
  CssCompileErrorCode code = CssCompileErrorCode::None;
  std::size_t offset = 0;
  std::string message;

  explicit operator bool() const noexcept {
    return code != CssCompileErrorCode::None;
  }
};

struct CssCompileLimits {
  std::size_t max_source_bytes = 256 * 1024;
  std::size_t max_rules = 4096;
  std::size_t max_selectors_per_rule = 64;
  std::size_t max_declarations_per_rule = 256;
  std::size_t max_selector_bytes = 4096;
  std::size_t max_value_bytes = 16 * 1024;
  std::size_t max_keyframes = 256;
  std::size_t max_keyframe_stops = 4096;
};

struct CssCompileResult {
  StyleLayerSpec layer;
  CssCompileError error;

  explicit operator bool() const noexcept { return !error; }
};

// Compiles the supported CSS authoring profile into the same immutable typed
// style layer consumed by StyleEngine. Tailwind is available through
// `@import "tailwindcss"` plus `@apply` declarations. The bounded native
// profile also supports selector relations/states/parts, responsive and
// reduced-motion media queries, and typed keyframes. No CSS text reaches the
// layout, paint, or backend stages.
GUIKITS_API CssCompileResult compile_css_style_layer(
    std::string_view source, const CssCompileLimits& limits = {});

}  // namespace gUIkits
