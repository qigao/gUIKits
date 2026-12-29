#pragma once

#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/presentation.h>

#include <array>
#include <cmath>
#include <string>

namespace charts::ui {

struct ChartThemeTokens {
  gUIkits::Color background = gUIkits::Color::from_hex("#ffffff");
  gUIkits::Color surface = gUIkits::Color::from_hex("#f1f5f9");
  gUIkits::Color ink = gUIkits::Color::from_hex("#0f172a");
  gUIkits::Color muted = gUIkits::Color::from_hex("#64748b");
  gUIkits::Color border = gUIkits::Color::from_hex("#cbd5e1");
  gUIkits::Color accent = gUIkits::Color::from_hex("#2563eb");
  gUIkits::Color accent_foreground = gUIkits::Color::from_hex("#ffffff");
  gUIkits::Color selection = gUIkits::Color::from_hex("#2563eb");
  gUIkits::Color hover = gUIkits::Color::from_hex("#3b82f6");
  std::array<gUIkits::Color, 5> palette = {
      gUIkits::Color::from_hex("#2563eb"),
      gUIkits::Color::from_hex("#0d9488"),
      gUIkits::Color::from_hex("#d97706"),
      gUIkits::Color::from_hex("#7c3aed"),
      gUIkits::Color::from_hex("#db2777"),
  };
  std::string font_family = "sans-serif";
  float font_size = 14.0f;
  bool is_dark = false;
  bool reduced_motion = false;

  gUIkits::Color series_color(std::size_t index) const noexcept {
    return palette[index % palette.size()];
  }

  bool visual_equals(const ChartThemeTokens& o) const noexcept {
    return background == o.background && surface == o.surface && ink == o.ink &&
           muted == o.muted && border == o.border && accent == o.accent &&
           selection == o.selection && hover == o.hover &&
           palette == o.palette && font_family == o.font_family &&
           std::abs(font_size - o.font_size) < 0.01f && is_dark == o.is_dark;
  }
};

namespace detail {

inline bool lookup_var_color(const gUIkits::ComputedStyle& style, const char* name,
                             gUIkits::Color& out) {
  const gUIkits::Color sentinel{-1.0f, -1.0f, -1.0f, -1.0f};
  const auto c = style.get_variable_color(gUIkits::graphics::Symbol(name), sentinel);
  if (c.r >= 0.0f) {
    out = c;
    return true;
  }
  return false;
}

inline gUIkits::Color first_var_color(const gUIkits::ComputedStyle& style,
                                      std::initializer_list<const char*> names,
                                      gUIkits::Color fallback) {
  gUIkits::Color out;
  for (const char* name : names) {
    if (lookup_var_color(style, name, out)) return out;
  }
  return fallback;
}

inline float relative_luminance(const gUIkits::Color& c) noexcept {
  return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
}

}  // namespace detail

/// Resolve unified chart/diagram/infographic visual tokens from CSS/Tailwind ComputedStyle.
inline ChartThemeTokens resolve_chart_theme(const gUIkits::Element& element) {
  ChartThemeTokens tokens;
  const auto& style = element.computed_style();

  tokens.reduced_motion = gUIkits::motion::prefers_reduced_motion(element);

  // Background & surface
  gUIkits::Color bg_fallback = style.background_color.a > 0.01f
                                   ? style.background_color
                                   : gUIkits::Color::from_hex("#ffffff");
  tokens.background = detail::first_var_color(
      style, {"--chart-bg", "--card", "--color-base-100", "--background"}, bg_fallback);
  tokens.is_dark = (style.color_scheme == "dark") ||
                   (tokens.background.a > 0.1f && detail::relative_luminance(tokens.background) < 0.42f);

  const auto default_surface = tokens.is_dark
      ? gUIkits::Color::from_hex("#1e293b")
      : gUIkits::Color::from_hex("#f1f5f9");
  const auto default_ink = tokens.is_dark
      ? gUIkits::Color::from_hex("#f1f5f9")
      : gUIkits::Color::from_hex("#172947");
  const auto default_muted = tokens.is_dark
      ? gUIkits::Color::from_hex("#94a3b8")
      : gUIkits::Color::from_hex("#536587");
  const auto default_border = tokens.is_dark
      ? gUIkits::Color::from_hex("#334155")
      : gUIkits::Color::from_hex("#cbd5e1");
  const auto default_accent = tokens.is_dark
      ? gUIkits::Color::from_hex("#60a5fa")
      : gUIkits::Color::from_hex("#3b60da");

  tokens.surface = detail::first_var_color(
      style, {"--chart-surface", "--muted", "--color-base-200", "--secondary"}, default_surface);
  gUIkits::Color ink_fallback = style.text_color.a > 0.01f ? style.text_color : default_ink;
  tokens.ink = detail::first_var_color(
      style, {"--chart-ink", "--card-foreground", "--foreground", "--color-base-content"}, ink_fallback);
  tokens.muted = detail::first_var_color(
      style, {"--chart-axis-color", "--muted-foreground", "--daisy-muted"}, default_muted);
  tokens.border = detail::first_var_color(
      style, {"--chart-grid-color", "--border", "--color-base-300"}, default_border);
  tokens.accent = detail::first_var_color(
      style, {"--chart-accent", "--primary", "--color-primary"}, default_accent);
  tokens.accent_foreground = detail::first_var_color(
      style, {"--primary-foreground", "--color-primary-content"},
      gUIkits::Color::from_hex("#ffffff"));
  tokens.selection = detail::first_var_color(
      style, {"--chart-selection", "--ring", "--chart-accent", "--primary"}, tokens.accent);
  tokens.hover = detail::first_var_color(
      style, {"--chart-hover", "--ring", "--chart-accent", "--primary"}, tokens.accent);

  // 5-color series palette (CSS --chart-1..5 override defaults)
  tokens.palette[0] = detail::first_var_color(style, {"--chart-1", "--chart-accent", "--primary", "--color-primary"}, tokens.accent);
  tokens.palette[1] = detail::first_var_color(
      style, {"--chart-2", "--color-secondary"},
      tokens.is_dark ? gUIkits::Color::from_hex("#2dd4bf") : gUIkits::Color::from_hex("#147f72"));
  tokens.palette[2] = detail::first_var_color(
      style, {"--chart-3", "--color-accent"},
      tokens.is_dark ? gUIkits::Color::from_hex("#fbbf24") : gUIkits::Color::from_hex("#b85b18"));
  tokens.palette[3] = detail::first_var_color(
      style, {"--chart-4", "--color-info"},
      tokens.is_dark ? gUIkits::Color::from_hex("#a78bfa") : gUIkits::Color::from_hex("#754ba8"));
  tokens.palette[4] = detail::first_var_color(
      style, {"--chart-5", "--color-error"},
      tokens.is_dark ? gUIkits::Color::from_hex("#f472b6") : gUIkits::Color::from_hex("#b14b6a"));

  if (!style.font_family.empty()) tokens.font_family = style.font_family;
  if (style.font_size > 0.0f && std::isfinite(style.font_size)) tokens.font_size = style.font_size;
  return tokens;
}

}  // namespace charts::ui
