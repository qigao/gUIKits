#include <gUIkits/tailwindcss.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gUIkits::tailwind {
namespace {

constexpr std::size_t kMaxTokenBytes = 512;
constexpr std::size_t kMaxVariantDepth = 8;

bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
bool is_alpha(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
bool is_ident_char(char c) noexcept {
  return is_alpha(c) || is_digit(c) || c == '-' || c == '_';
}
bool starts_with(std::string_view s, std::string_view prefix) noexcept {
  return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}
bool ends_with(std::string_view s, std::string_view suffix) noexcept {
  return s.size() >= suffix.size() &&
         s.substr(s.size() - suffix.size()) == suffix;
}

std::string format_number(double value) {
  if (std::fabs(value) < 1e-9) return "0";
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.setf(std::ios::fixed);
  out.precision(6);
  out << value;
  std::string s = out.str();
  while (!s.empty() && s.back() == '0') s.pop_back();
  if (!s.empty() && s.back() == '.') s.pop_back();
  if (s == "-0" || s.empty()) return "0";
  return s;
}

bool parse_strict_double(std::string_view text, double& out) {
  if (text.empty()) return false;
  std::size_t i = 0;
  if (text[i] == '+' || text[i] == '-') {
    if (++i == text.size()) return false;
  }
  bool saw_digit = false;
  while (i < text.size() && is_digit(text[i])) {
    saw_digit = true;
    ++i;
  }
  if (i < text.size() && text[i] == '.') {
    ++i;
    while (i < text.size() && is_digit(text[i])) {
      saw_digit = true;
      ++i;
    }
  }
  if (!saw_digit || i != text.size()) return false;
  std::istringstream in{std::string(text)};
  in.imbue(std::locale::classic());
  in >> std::noskipws >> out;
  return in && in.eof() && std::isfinite(out);
}

bool parse_strict_uint(std::string_view text, int& out) {
  if (text.empty() || text.size() > 6) return false;
  int value = 0;
  for (char c : text) {
    if (!is_digit(c)) return false;
    value = value * 10 + (c - '0');
  }
  out = value;
  return true;
}

bool parse_px_or_rem_length(std::string_view raw, float& px_out) {
  double num = 0.0;
  if (ends_with(raw, "px")) {
    if (!parse_strict_double(raw.substr(0, raw.size() - 2), num) || num < 0.0)
      return false;
    px_out = static_cast<float>(num);
    return true;
  }
  if (ends_with(raw, "rem")) {
    if (!parse_strict_double(raw.substr(0, raw.size() - 3), num) || num < 0.0)
      return false;
    px_out = static_cast<float>(num * 16.0);
    return true;
  }
  return false;
}

bool split_candidate(std::string_view token,
                     std::vector<std::string_view>& parts) {
  if (token.empty() || token.size() > kMaxTokenBytes) return false;
  std::vector<char> closing;
  char quote = 0;
  bool escaped = false;
  std::size_t begin = 0;
  for (std::size_t i = 0; i < token.size(); ++i) {
    const char c = token[i];
    const auto byte = static_cast<unsigned char>(c);
    if (byte <= 0x20 || byte == 0x7f) return false;
    if (escaped) {
      escaped = false;
      continue;
    }
    if (c == '\\') {
      escaped = true;
      continue;
    }
    if (quote) {
      if (c == quote) quote = 0;
      continue;
    }
    if (c == '\'' || c == '"') {
      if (closing.empty()) return false;
      quote = c;
    } else if (c == '[' || c == '(' || c == '{') {
      closing.push_back(c == '[' ? ']' : (c == '(' ? ')' : '}'));
    } else if (c == ']' || c == ')' || c == '}') {
      if (closing.empty() || closing.back() != c) return false;
      closing.pop_back();
    } else if (c == ':' && closing.empty()) {
      if (i == begin) return false;
      parts.push_back(token.substr(begin, i - begin));
      begin = i + 1;
    }
  }
  if (quote || escaped || !closing.empty() || begin == token.size())
    return false;
  parts.push_back(token.substr(begin));
  return true;
}

std::string decode_arbitrary(std::string_view inner, bool convert_underscores) {
  std::string out;
  out.reserve(inner.size());
  for (std::size_t i = 0; i < inner.size(); ++i) {
    if (inner[i] == '\\' && i + 1 < inner.size() && inner[i + 1] == '_') {
      out.push_back('_');
      ++i;
    } else if (convert_underscores && inner[i] == '_') {
      out.push_back(' ');
    } else {
      out.push_back(inner[i]);
    }
  }
  return out;
}

bool extract_bracketed(std::string_view value, std::string_view& inner) noexcept {
  if (value.size() < 3 || value.front() != '[' || value.back() != ']')
    return false;
  inner = value.substr(1, value.size() - 2);
  return !inner.empty();
}

bool extract_css_var_shorthand(std::string_view value, std::string& css_var) {
  if (value.size() >= 5 && value.front() == '(' && value.back() == ')' &&
      value[1] == '-' && value[2] == '-') {
    const auto name = value.substr(1, value.size() - 2);
    for (char c : name) {
      if (!is_ident_char(c)) return false;
    }
    css_var = "var(" + std::string(name) + ")";
    return true;
  }
  return false;
}

bool is_valid_hex(std::string_view s) noexcept {
  if (s.empty() || s.front() != '#') return false;
  const auto n = s.size() - 1;
  if (n != 3 && n != 4 && n != 6 && n != 8) return false;
  for (std::size_t i = 1; i < s.size(); ++i) {
    const char c = s[i];
    if (!is_digit(c) && !(c >= 'a' && c <= 'f') && !(c >= 'A' && c <= 'F'))
      return false;
  }
  return true;
}

bool parse_hex_rgba(std::string_view s, int& r, int& g, int& b, double& a) noexcept {
  if (!is_valid_hex(s)) return false;
  auto hex_val = [](char c) noexcept -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
  };
  const auto body = s.substr(1);
  if (body.size() == 3 || body.size() == 4) {
    r = hex_val(body[0]) * 17;
    g = hex_val(body[1]) * 17;
    b = hex_val(body[2]) * 17;
    a = body.size() == 4 ? (hex_val(body[3]) * 17) / 255.0 : 1.0;
    return true;
  }
  r = hex_val(body[0]) * 16 + hex_val(body[1]);
  g = hex_val(body[2]) * 16 + hex_val(body[3]);
  b = hex_val(body[4]) * 16 + hex_val(body[5]);
  a = body.size() == 8
          ? (hex_val(body[6]) * 16 + hex_val(body[7])) / 255.0
          : 1.0;
  return true;
}

bool parse_opacity_value(std::string_view raw, double& alpha_out) {
  std::string_view inner;
  if (extract_bracketed(raw, inner)) {
    double v = 0.0;
    if (ends_with(inner, "%")) {
      if (!parse_strict_double(inner.substr(0, inner.size() - 1), v) ||
          v < 0.0 || v > 100.0)
        return false;
      alpha_out = v / 100.0;
      return true;
    }
    if (!parse_strict_double(inner, v) || v < 0.0 || v > 1.0) return false;
    alpha_out = v;
    return true;
  }
  double pct = 0.0;
  if (!parse_strict_double(raw, pct) || pct < 0.0 || pct > 100.0) return false;
  alpha_out = pct / 100.0;
  return true;
}

// Complete Tailwind CSS color palette (22 hues x 11 shades).
const std::unordered_map<std::string_view, std::string_view>& palette_colors() {
  static const std::unordered_map<std::string_view, std::string_view> kPalette = {
      {"slate-50", "#f8fafc"}, {"slate-100", "#f1f5f9"}, {"slate-200", "#e2e8f0"},
      {"slate-300", "#cbd5e1"}, {"slate-400", "#94a3b8"}, {"slate-500", "#64748b"},
      {"slate-600", "#475569"}, {"slate-700", "#334155"}, {"slate-800", "#1e293b"},
      {"slate-900", "#0f172a"}, {"slate-950", "#020617"},
      {"gray-50", "#f9fafb"}, {"gray-100", "#f3f4f6"}, {"gray-200", "#e5e7eb"},
      {"gray-300", "#d1d5db"}, {"gray-400", "#9ca3af"}, {"gray-500", "#6b7280"},
      {"gray-600", "#4b5563"}, {"gray-700", "#374151"}, {"gray-800", "#1f2937"},
      {"gray-900", "#111827"}, {"gray-950", "#030712"},
      {"zinc-50", "#fafafa"}, {"zinc-100", "#f4f4f5"}, {"zinc-200", "#e4e4e7"},
      {"zinc-300", "#d4d4d8"}, {"zinc-400", "#a1a1aa"}, {"zinc-500", "#71717a"},
      {"zinc-600", "#52525b"}, {"zinc-700", "#3f3f46"}, {"zinc-800", "#27272a"},
      {"zinc-900", "#18181b"}, {"zinc-950", "#09090b"},
      {"neutral-50", "#fafafa"}, {"neutral-100", "#f5f5f5"}, {"neutral-200", "#e5e5e5"},
      {"neutral-300", "#d4d4d4"}, {"neutral-400", "#a3a3a3"}, {"neutral-500", "#737373"},
      {"neutral-600", "#525252"}, {"neutral-700", "#404040"}, {"neutral-800", "#262626"},
      {"neutral-900", "#171717"}, {"neutral-950", "#0a0a0a"},
      {"stone-50", "#fafaf9"}, {"stone-100", "#f5f5f4"}, {"stone-200", "#e7e5e4"},
      {"stone-300", "#d6d3d1"}, {"stone-400", "#a8a29e"}, {"stone-500", "#78716c"},
      {"stone-600", "#57534e"}, {"stone-700", "#44403c"}, {"stone-800", "#292524"},
      {"stone-900", "#1c1917"}, {"stone-950", "#0c0a09"},
      {"red-50", "#fef2f2"}, {"red-100", "#fee2e2"}, {"red-200", "#fecaca"},
      {"red-300", "#fca5a5"}, {"red-400", "#f87171"}, {"red-500", "#ef4444"},
      {"red-600", "#dc2626"}, {"red-700", "#b91c1c"}, {"red-800", "#991b1b"},
      {"red-900", "#7f1d1d"}, {"red-950", "#450a0a"},
      {"orange-50", "#fff7ed"}, {"orange-100", "#ffedd5"}, {"orange-200", "#fed7aa"},
      {"orange-300", "#fdba74"}, {"orange-400", "#fb923c"}, {"orange-500", "#f97316"},
      {"orange-600", "#ea580c"}, {"orange-700", "#c2410c"}, {"orange-800", "#9a3412"},
      {"orange-900", "#7c2d12"}, {"orange-950", "#431407"},
      {"amber-50", "#fffbeb"}, {"amber-100", "#fef3c7"}, {"amber-200", "#fde68a"},
      {"amber-300", "#fcd34d"}, {"amber-400", "#fbbf24"}, {"amber-500", "#f59e0b"},
      {"amber-600", "#d97706"}, {"amber-700", "#b45309"}, {"amber-800", "#92400e"},
      {"amber-900", "#78350f"}, {"amber-950", "#451a03"},
      {"yellow-50", "#fefce8"}, {"yellow-100", "#fef9c3"}, {"yellow-200", "#fef08a"},
      {"yellow-300", "#fde047"}, {"yellow-400", "#facc15"}, {"yellow-500", "#eab308"},
      {"yellow-600", "#ca8a04"}, {"yellow-700", "#a16207"}, {"yellow-800", "#854d0e"},
      {"yellow-900", "#713f12"}, {"yellow-950", "#422006"},
      {"lime-50", "#f7fee7"}, {"lime-100", "#ecfccb"}, {"lime-200", "#d9f99d"},
      {"lime-300", "#bef264"}, {"lime-400", "#a3e635"}, {"lime-500", "#84cc16"},
      {"lime-600", "#65a30d"}, {"lime-700", "#4d7c0f"}, {"lime-800", "#3f6212"},
      {"lime-900", "#365314"}, {"lime-950", "#1a2e05"},
      {"green-50", "#f0fdf4"}, {"green-100", "#dcfce7"}, {"green-200", "#bbf7d0"},
      {"green-300", "#86efac"}, {"green-400", "#4ade80"}, {"green-500", "#22c55e"},
      {"green-600", "#16a34a"}, {"green-700", "#15803d"}, {"green-800", "#166534"},
      {"green-900", "#14532d"}, {"green-950", "#052e16"},
      {"emerald-50", "#ecfdf5"}, {"emerald-100", "#d1fae5"}, {"emerald-200", "#a7f3d0"},
      {"emerald-300", "#6ee7b7"}, {"emerald-400", "#34d399"}, {"emerald-500", "#10b981"},
      {"emerald-600", "#059669"}, {"emerald-700", "#047857"}, {"emerald-800", "#065f46"},
      {"emerald-900", "#064e3b"}, {"emerald-950", "#022c22"},
      {"teal-50", "#f0fdfa"}, {"teal-100", "#ccfbf1"}, {"teal-200", "#99f6e4"},
      {"teal-300", "#5eead4"}, {"teal-400", "#2dd4bf"}, {"teal-500", "#14b8a6"},
      {"teal-600", "#0d9488"}, {"teal-700", "#0f766e"}, {"teal-800", "#115e59"},
      {"teal-900", "#134e4a"}, {"teal-950", "#042f2e"},
      {"cyan-50", "#ecfeff"}, {"cyan-100", "#cffafe"}, {"cyan-200", "#a5f3fc"},
      {"cyan-300", "#67e8f9"}, {"cyan-400", "#22d3ee"}, {"cyan-500", "#06b6d4"},
      {"cyan-600", "#0891b2"}, {"cyan-700", "#0e7490"}, {"cyan-800", "#155e75"},
      {"cyan-900", "#164e63"}, {"cyan-950", "#083344"},
      {"sky-50", "#f0f9ff"}, {"sky-100", "#e0f2fe"}, {"sky-200", "#bae6fd"},
      {"sky-300", "#7dd3fc"}, {"sky-400", "#38bdf8"}, {"sky-500", "#0ea5e9"},
      {"sky-600", "#0284c7"}, {"sky-700", "#0369a1"}, {"sky-800", "#075985"},
      {"sky-900", "#0c4a6e"}, {"sky-950", "#082f49"},
      {"blue-50", "#eff6ff"}, {"blue-100", "#dbeafe"}, {"blue-200", "#bfdbfe"},
      {"blue-300", "#93c5fd"}, {"blue-400", "#60a5fa"}, {"blue-500", "#3b82f6"},
      {"blue-600", "#2563eb"}, {"blue-700", "#1d4ed8"}, {"blue-800", "#1e40af"},
      {"blue-900", "#1e3a8a"}, {"blue-950", "#172554"},
      {"indigo-50", "#eef2ff"}, {"indigo-100", "#e0e7ff"}, {"indigo-200", "#c7d2fe"},
      {"indigo-300", "#a5b4fc"}, {"indigo-400", "#818cf8"}, {"indigo-500", "#6366f1"},
      {"indigo-600", "#4f46e5"}, {"indigo-700", "#4338ca"}, {"indigo-800", "#3730a3"},
      {"indigo-900", "#312e81"}, {"indigo-950", "#1e1b4b"},
      {"violet-50", "#f5f3ff"}, {"violet-100", "#ede9fe"}, {"violet-200", "#ddd6fe"},
      {"violet-300", "#c4b5fd"}, {"violet-400", "#a78bfa"}, {"violet-500", "#8b5cf6"},
      {"violet-600", "#7c3aed"}, {"violet-700", "#6d28d9"}, {"violet-800", "#5b21b6"},
      {"violet-900", "#4c1d95"}, {"violet-950", "#2e1065"},
      {"purple-50", "#faf5ff"}, {"purple-100", "#f3e8ff"}, {"purple-200", "#e9d5ff"},
      {"purple-300", "#d8b4fe"}, {"purple-400", "#c084fc"}, {"purple-500", "#a855f7"},
      {"purple-600", "#9333ea"}, {"purple-700", "#7e22ce"}, {"purple-800", "#6b21a8"},
      {"purple-900", "#581c87"}, {"purple-950", "#3b0764"},
      {"fuchsia-50", "#fdf4ff"}, {"fuchsia-100", "#fae8ff"}, {"fuchsia-200", "#f5d0fe"},
      {"fuchsia-300", "#f0abfc"}, {"fuchsia-400", "#e879f9"}, {"fuchsia-500", "#d946ef"},
      {"fuchsia-600", "#c026d3"}, {"fuchsia-700", "#a21caf"}, {"fuchsia-800", "#86198f"},
      {"fuchsia-900", "#701a75"}, {"fuchsia-950", "#4a044e"},
      {"pink-50", "#fdf2f8"}, {"pink-100", "#fce7f3"}, {"pink-200", "#fbcfe8"},
      {"pink-300", "#f9a8d4"}, {"pink-400", "#f472b6"}, {"pink-500", "#ec4899"},
      {"pink-600", "#db2777"}, {"pink-700", "#be185d"}, {"pink-800", "#9d174d"},
      {"pink-900", "#831843"}, {"pink-950", "#500724"},
      {"rose-50", "#fff1f2"}, {"rose-100", "#ffe4e6"}, {"rose-200", "#fecdd3"},
      {"rose-300", "#fda4af"}, {"rose-400", "#fb7185"}, {"rose-500", "#f43f5e"},
      {"rose-600", "#e11d48"}, {"rose-700", "#be123c"}, {"rose-800", "#9f1239"},
      {"rose-900", "#881337"}, {"rose-950", "#4c0519"},
  };
  return kPalette;
}

bool is_semantic_theme_color(std::string_view token) noexcept {
  static constexpr std::string_view kTokens[] = {
      "background", "foreground", "card", "card-foreground",
      "popover", "popover-foreground", "primary", "primary-foreground",
      "secondary", "secondary-foreground", "muted", "muted-foreground",
      "accent", "accent-foreground", "destructive", "destructive-foreground",
      "border", "input", "ring", "sidebar", "sidebar-foreground",
      "sidebar-primary", "sidebar-primary-foreground",
      "sidebar-accent", "sidebar-accent-foreground", "sidebar-border",
      "sidebar-ring", "chart-1", "chart-2", "chart-3", "chart-4", "chart-5",
  };
  for (auto name : kTokens) {
    if (token == name) return true;
  }
  return false;
}

// Split optional /opacity suffix outside brackets.
std::pair<std::string_view, std::string_view> split_slash_modifier(
    std::string_view text) noexcept {
  int depth = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '[' || text[i] == '(') ++depth;
    else if ((text[i] == ']' || text[i] == ')') && depth > 0) --depth;
    else if (text[i] == '/' && depth == 0) {
      return {text.substr(0, i), text.substr(i + 1)};
    }
  }
  return {text, {}};
}

bool resolve_color(std::string_view raw, std::string& css_out) {
  auto [base, alpha_part] = split_slash_modifier(raw);
  if (base.empty()) return false;

  std::string base_color;
  bool is_hex = false;
  std::string_view hex_src;
  std::string_view inner;

  if (extract_bracketed(base, inner)) {
    std::string decoded = decode_arbitrary(inner, true);
    if (starts_with(decoded, "color:")) {
      decoded = decoded.substr(6);
    }
    if (decoded.empty()) return false;
    if (is_valid_hex(decoded)) {
      base_color = decoded;
      is_hex = true;
      hex_src = base_color;
    } else if (starts_with(decoded, "var(") || starts_with(decoded, "rgb(") ||
               starts_with(decoded, "rgba(") || starts_with(decoded, "hsl(") ||
               starts_with(decoded, "hsla(") || starts_with(decoded, "oklch(") ||
               starts_with(decoded, "color-mix(")) {
      base_color = std::move(decoded);
    } else {
      return false;
    }
  } else if (extract_css_var_shorthand(base, base_color)) {
    // var(--...)
  } else if (base == "transparent") {
    base_color = "transparent";
  } else if (base == "current") {
    base_color = "currentColor";
  } else if (base == "black") {
    base_color = "#000000";
    is_hex = true;
    hex_src = base_color;
  } else if (base == "white") {
    base_color = "#ffffff";
    is_hex = true;
    hex_src = base_color;
  } else if (is_semantic_theme_color(base)) {
    base_color = "var(--" + std::string(base) + ")";
  } else {
    const auto& pal = palette_colors();
    auto it = pal.find(base);
    if (it == pal.end()) return false;
    base_color = std::string(it->second);
    is_hex = true;
    hex_src = base_color;
  }

  if (alpha_part.empty()) {
    css_out = std::move(base_color);
    return true;
  }

  double alpha = 1.0;
  if (!parse_opacity_value(alpha_part, alpha)) return false;
  if (is_hex) {
    int r = 0, g = 0, b = 0;
    double orig_a = 1.0;
    if (parse_hex_rgba(hex_src, r, g, b, orig_a)) {
      const double combined = std::clamp(orig_a * alpha, 0.0, 1.0);
      css_out = "rgba(" + std::to_string(r) + ", " + std::to_string(g) +
                ", " + std::to_string(b) + ", " + format_number(combined) + ")";
      return true;
    }
  }
  css_out = "color-mix(in srgb, " + base_color + " " +
            format_number(alpha * 100.0) + "%, transparent)";
  return true;
}

bool is_length_unit_string(std::string_view s) noexcept {
  if (s.empty()) return false;
  if (starts_with(s, "calc(") || starts_with(s, "min(") ||
      starts_with(s, "max(") || starts_with(s, "clamp(") ||
      starts_with(s, "var("))
    return true;
  std::size_t i = 0;
  if (s[i] == '+' || s[i] == '-') ++i;
  bool saw_digit = false;
  while (i < s.size() && (is_digit(s[i]) || s[i] == '.')) {
    if (is_digit(s[i])) saw_digit = true;
    ++i;
  }
  if (!saw_digit) return false;
  const auto unit = s.substr(i);
  if (unit.empty()) return true;
  static constexpr std::string_view kUnits[] = {
      "px", "rem", "em", "%", "vw", "vh", "vi", "vb", "vmin", "vmax",
      "svw", "svh", "lvw", "lvh", "dvw", "dvh", "ch"};
  for (auto u : kUnits) {
    if (unit == u) return true;
  }
  return false;
}

std::string negate_css_value(const std::string& v) {
  if (v == "0" || v == "0px") return "0px";
  if (starts_with(v, "-")) return v.substr(1);
  if (starts_with(v, "var(") || starts_with(v, "calc(") ||
      starts_with(v, "min(") || starts_with(v, "max(") ||
      starts_with(v, "clamp(")) {
    return "calc(" + v + " * -1)";
  }
  return "-" + v;
}

enum class LengthDomain {
  Spacing,
  Width,
  Height,
  MaxWidth,
  Inset,
};

bool resolve_length(std::string_view raw, LengthDomain domain, bool negative,
                    std::string& out) {
  if (raw.empty()) return false;
  std::string_view inner;
  if (extract_bracketed(raw, inner)) {
    std::string decoded = decode_arbitrary(inner, true);
    if (starts_with(decoded, "length:")) decoded = decoded.substr(7);
    if (!is_length_unit_string(decoded)) return false;
    out = negative ? negate_css_value(decoded) : std::move(decoded);
    return true;
  }
  if (extract_css_var_shorthand(raw, out)) {
    if (negative) out = negate_css_value(out);
    return true;
  }

  if (raw == "0") {
    out = "0px";
    return true;
  }
  if (raw == "px") {
    out = negative ? "-1px" : "1px";
    return true;
  }
  if (raw == "auto" && !negative &&
      (domain == LengthDomain::Width || domain == LengthDomain::Height ||
       domain == LengthDomain::Inset || domain == LengthDomain::Spacing)) {
    out = "auto";
    return true;
  }
  if (raw == "full" && domain != LengthDomain::Spacing) {
    out = negative ? "-100%" : "100%";
    return true;
  }
  if (!negative && domain == LengthDomain::MaxWidth) {
    if (raw == "none") { out = "none"; return true; }
    static const std::unordered_map<std::string_view, std::string_view> kMaxW = {
        {"3xs", "16rem"}, {"2xs", "18rem"}, {"xs", "20rem"}, {"sm", "24rem"},
        {"md", "28rem"}, {"lg", "32rem"}, {"xl", "36rem"}, {"2xl", "42rem"},
        {"3xl", "48rem"}, {"4xl", "56rem"}, {"5xl", "64rem"}, {"6xl", "72rem"},
        {"7xl", "80rem"}, {"prose", "65ch"}, {"screen-sm", "640px"},
        {"screen-md", "768px"}, {"screen-lg", "1024px"},
        {"screen-xl", "1280px"}, {"screen-2xl", "1536px"},
    };
    auto it = kMaxW.find(raw);
    if (it != kMaxW.end()) {
      out = std::string(it->second);
      return true;
    }
  }
  if (!negative &&
      (domain == LengthDomain::Width || domain == LengthDomain::Height ||
       domain == LengthDomain::MaxWidth)) {
    if (raw == "screen") {
      out = (domain == LengthDomain::Height) ? "100vh" : "100vw";
      return true;
    }
    if (raw == "svw" || raw == "svh" || raw == "lvw" || raw == "lvh" ||
        raw == "dvw" || raw == "dvh") {
      out = "100" + std::string(raw);
      return true;
    }
    if (raw == "min") { out = "min-content"; return true; }
    if (raw == "max") { out = "max-content"; return true; }
    if (raw == "fit") { out = "fit-content"; return true; }
  }

  // Fractions: e.g. 1/2, 2/3, 5/12
  if (domain != LengthDomain::Spacing) {
    const auto slash = raw.find('/');
    if (slash != std::string_view::npos && raw.find('/', slash + 1) == std::string_view::npos) {
      int num = 0, den = 0;
      if (parse_strict_uint(raw.substr(0, slash), num) &&
          parse_strict_uint(raw.substr(slash + 1), den) &&
          num > 0 && den > 0 && num <= den) {
        const double pct = (static_cast<double>(num) * 100.0) / static_cast<double>(den);
        out = (negative ? "-" : "") + format_number(pct) + "%";
        return true;
      }
      return false;
    }
  }

  // Standard Tailwind numeric spacing scale: N * 0.25rem
  double steps = 0.0;
  if (parse_strict_double(raw, steps) && steps >= 0.0 && steps <= 1000.0) {
    const double rem = steps * 0.25;
    out = (negative ? "-" : "") + format_number(rem) + "rem";
    return true;
  }
  return false;
}

bool parse_variant(std::string_view variant, CompiledUtilityRule& rule,
                   int& variant_order) {
  // Interactive / element pseudo-classes
  static const std::unordered_map<std::string_view, int> kStates = {
      {"hover", 700},
      {"focus", 715},
      {"focus-within", 710},
      {"focus-visible", 725},
      {"active", 735},
      {"checked", 745},
      {"selected", 745},
      {"indeterminate", 745},
      {"open", 745},
      {"invalid", 750},
      {"valid", 750},
      {"read-only", 750},
      {"placeholder-shown", 750},
      {"empty", 750},
      {"disabled", 760},
  };
  if (auto it = kStates.find(variant); it != kStates.end()) {
    rule.states.emplace_back(variant);
    variant_order = std::max(variant_order, it->second);
    return true;
  }

  // Pseudo-elements
  if (variant == "before" || variant == "after" ||
      variant == "placeholder" || variant == "selection") {
    if (!rule.pseudo_part.empty()) return false;
    rule.pseudo_part = std::string(variant);
    variant_order = std::max(variant_order, 100);
    return true;
  }

  // gUIkits widget parts: part-[track], part-[thumb], part-[box], part-[popup]
  if (starts_with(variant, "part-[") && variant.back() == ']') {
    const auto name = variant.substr(6, variant.size() - 7);
    if (name.empty() || !rule.widget_part.empty()) return false;
    for (char c : name) {
      if (!is_ident_char(c)) return false;
    }
    rule.widget_part = std::string(name);
    variant_order = std::max(variant_order, 150);
    return true;
  }

  // Theme & media
  if (variant == "dark") {
    rule.dark = true;
    variant_order = std::max(variant_order, 200);
    return true;
  }
  if (variant == "motion-reduce") {
    rule.reduce_motion = true;
    variant_order = std::max(variant_order, 210);
    return true;
  }
  if (variant == "motion-safe") {
    rule.reduce_motion = false;
    variant_order = std::max(variant_order, 210);
    return true;
  }
  if (variant == "contrast-more") {
    rule.prefers_contrast = "more";
    variant_order = std::max(variant_order, 210);
    return true;
  }
  if (variant == "contrast-less") {
    rule.prefers_contrast = "less";
    variant_order = std::max(variant_order, 210);
    return true;
  }
  if (variant == "portrait" || variant == "landscape") {
    rule.orientation = std::string(variant);
    variant_order = std::max(variant_order, 210);
    return true;
  }
  if (variant == "rtl" || variant == "ltr") {
    rule.direction = std::string(variant);
    variant_order = std::max(variant_order, 205);
    return true;
  }

  // Responsive breakpoints
  static const std::unordered_map<std::string_view, std::pair<float, int>> kMinBp = {
      {"sm", {640.0f, 400}},
      {"md", {768.0f, 450}},
      {"lg", {1024.0f, 500}},
      {"xl", {1280.0f, 550}},
      {"2xl", {1536.0f, 600}},
  };
  if (auto it = kMinBp.find(variant); it != kMinBp.end()) {
    rule.min_width = it->second.first;
    variant_order = std::max(variant_order, it->second.second);
    return true;
  }
  static const std::unordered_map<std::string_view, std::pair<float, int>> kMaxBp = {
      {"max-sm", {639.98f, 660}},
      {"max-md", {767.98f, 650}},
      {"max-lg", {1023.98f, 640}},
      {"max-xl", {1279.98f, 630}},
      {"max-2xl", {1535.98f, 620}},
  };
  if (auto it = kMaxBp.find(variant); it != kMaxBp.end()) {
    rule.max_width = it->second.first;
    variant_order = std::max(variant_order, it->second.second);
    return true;
  }
  if (starts_with(variant, "min-[") && variant.back() == ']') {
    float px = 0.0f;
    if (!parse_px_or_rem_length(variant.substr(5, variant.size() - 6), px))
      return false;
    rule.min_width = px;
    variant_order = std::max(variant_order, 400 + std::min(static_cast<int>(px / 8.0f), 210));
    return true;
  }
  if (starts_with(variant, "max-[") && variant.back() == ']') {
    float px = 0.0f;
    if (!parse_px_or_rem_length(variant.substr(5, variant.size() - 6), px))
      return false;
    rule.max_width = px;
    variant_order = std::max(variant_order, 650);
    return true;
  }
  if (starts_with(variant, "min-h-[") && variant.back() == ']') {
    float px = 0.0f;
    if (!parse_px_or_rem_length(variant.substr(7, variant.size() - 8), px))
      return false;
    rule.min_height = px;
    variant_order = std::max(variant_order, 420);
    return true;
  }
  if (starts_with(variant, "max-h-[") && variant.back() == ']') {
    float px = 0.0f;
    if (!parse_px_or_rem_length(variant.substr(7, variant.size() - 8), px))
      return false;
    rule.max_height = px;
    variant_order = std::max(variant_order, 650);
    return true;
  }

  // Container queries: @sm, @md, @lg, @[400px], @max-[400px], optional /name
  if (starts_with(variant, "@") && variant.size() > 1) {
    auto body = variant.substr(1);
    std::string container_name;
    const auto slash = body.find('/');
    if (slash != std::string_view::npos) {
      container_name = std::string(body.substr(slash + 1));
      if (container_name.empty()) return false;
      for (char c : container_name) {
        if (!is_ident_char(c)) return false;
      }
      body = body.substr(0, slash);
    }
    static const std::unordered_map<std::string_view, float> kContainerBp = {
        {"3xs", 256.0f}, {"2xs", 288.0f}, {"xs", 320.0f}, {"sm", 384.0f},
        {"md", 448.0f}, {"lg", 512.0f}, {"xl", 576.0f}, {"2xl", 672.0f},
        {"3xl", 768.0f}, {"4xl", 896.0f}, {"5xl", 1024.0f}, {"6xl", 1152.0f},
        {"7xl", 1280.0f},
    };
    CompiledUtilityRule::ContainerCondition cond;
    cond.name = std::move(container_name);
    if (auto it = kContainerBp.find(body); it != kContainerBp.end()) {
      cond.min_width = it->second;
      rule.container = std::move(cond);
      variant_order = std::max(variant_order, 300 + std::min(static_cast<int>(it->second / 16.0f), 90));
      return true;
    }
    if (starts_with(body, "[") && body.back() == ']') {
      float px = 0.0f;
      if (!parse_px_or_rem_length(body.substr(1, body.size() - 2), px))
        return false;
      cond.min_width = px;
      rule.container = std::move(cond);
      variant_order = std::max(variant_order, 300 + std::min(static_cast<int>(px / 16.0f), 90));
      return true;
    }
    if (starts_with(body, "max-[") && body.back() == ']') {
      float px = 0.0f;
      if (!parse_px_or_rem_length(body.substr(5, body.size() - 6), px))
        return false;
      cond.max_width = px;
      rule.container = std::move(cond);
      variant_order = std::max(variant_order, 390);
      return true;
    }
    return false;
  }

  // Data attributes: data-[key=val] or data-[key]
  if (starts_with(variant, "data-[") && variant.back() == ']') {
    const auto expr = variant.substr(6, variant.size() - 7);
    if (expr.empty()) return false;
    const auto eq = expr.find('=');
    CompiledUtilityRule::AttrCondition cond;
    if (eq == std::string_view::npos) {
      cond.name = "data-" + std::string(expr);
      cond.has_value = false;
    } else {
      const auto k = expr.substr(0, eq);
      auto v = expr.substr(eq + 1);
      if (k.empty()) return false;
      if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') ||
                            (v.front() == '\'' && v.back() == '\''))) {
        v = v.substr(1, v.size() - 2);
      }
      cond.name = "data-" + std::string(k);
      cond.value = std::string(v);
      cond.has_value = true;
    }
    rule.attrs.push_back(std::move(cond));
    variant_order = std::max(variant_order, 705);
    return true;
  }

  // ARIA attributes
  static constexpr std::string_view kAriaBool[] = {
      "aria-checked", "aria-selected", "aria-expanded", "aria-disabled",
      "aria-pressed", "aria-readonly", "aria-required", "aria-hidden",
      "aria-busy", "aria-invalid",
  };
  for (auto name : kAriaBool) {
    if (variant == name) {
      rule.attrs.push_back({std::string(name), "true", true});
      variant_order = std::max(variant_order, 705);
      return true;
    }
  }
  if (starts_with(variant, "aria-[") && variant.back() == ']') {
    const auto expr = variant.substr(6, variant.size() - 7);
    if (expr.empty()) return false;
    const auto eq = expr.find('=');
    CompiledUtilityRule::AttrCondition cond;
    if (eq == std::string_view::npos) {
      cond.name = "aria-" + std::string(expr);
      cond.has_value = false;
    } else {
      const auto k = expr.substr(0, eq);
      auto v = expr.substr(eq + 1);
      if (k.empty()) return false;
      if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') ||
                            (v.front() == '\'' && v.back() == '\''))) {
        v = v.substr(1, v.size() - 2);
      }
      cond.name = "aria-" + std::string(k);
      cond.value = std::string(v);
      cond.has_value = true;
    }
    rule.attrs.push_back(std::move(cond));
    variant_order = std::max(variant_order, 705);
    return true;
  }

  // Group variants: group-hover, group-focus, group-data-[...], group-[.cls]
  if (starts_with(variant, "group-")) {
    const auto sub = variant.substr(6);
    if (auto it = kStates.find(sub); it != kStates.end()) {
      if (rule.group_classes.empty()) rule.group_classes.push_back("group");
      rule.group_states.emplace_back(sub);
      variant_order = std::max(variant_order, 690);
      return true;
    }
    if (starts_with(sub, "[.") && sub.back() == ']') {
      const auto cls = sub.substr(2, sub.size() - 3);
      if (cls.empty()) return false;
      for (char c : cls) {
        if (!is_ident_char(c)) return false;
      }
      rule.group_classes.emplace_back(cls);
      variant_order = std::max(variant_order, 690);
      return true;
    }
    if (starts_with(sub, "data-[") && sub.back() == ']') {
      const auto expr = sub.substr(6, sub.size() - 7);
      if (expr.empty()) return false;
      if (rule.group_classes.empty()) rule.group_classes.push_back("group");
      const auto eq = expr.find('=');
      if (eq == std::string_view::npos) {
        rule.group_attrs.push_back({"data-" + std::string(expr), "", false});
      } else {
        rule.group_attrs.push_back(
            {"data-" + std::string(expr.substr(0, eq)),
             std::string(expr.substr(eq + 1)), true});
      }
      variant_order = std::max(variant_order, 690);
      return true;
    }
    return false;
  }

  return false;
}

bool resolve_radius(std::string_view raw, std::string& out) {
  if (raw.empty()) {
    out = "0.25rem";
    return true;
  }
  std::string_view inner;
  if (extract_bracketed(raw, inner)) {
    std::string decoded = decode_arbitrary(inner, true);
    if (!is_length_unit_string(decoded)) return false;
    out = std::move(decoded);
    return true;
  }
  if (extract_css_var_shorthand(raw, out)) return true;
  static const std::unordered_map<std::string_view, std::string_view> kRadii = {
      {"none", "0px"}, {"xs", "0.125rem"}, {"sm", "0.125rem"},
      {"md", "0.375rem"}, {"lg", "0.5rem"}, {"xl", "0.75rem"},
      {"2xl", "1rem"}, {"3xl", "1.5rem"}, {"full", "9999px"},
  };
  if (auto it = kRadii.find(raw); it != kRadii.end()) {
    out = std::string(it->second);
    return true;
  }
  return false;
}

bool resolve_blur_px(std::string_view raw, std::string& out) {
  if (raw.empty()) {
    out = "8px";
    return true;
  }
  std::string_view inner;
  if (extract_bracketed(raw, inner)) {
    // Reject negative or malformed blur radii (e.g. backdrop-blur-[-2px]).
    if (ends_with(inner, "px")) {
      double num = 0.0;
      if (!parse_strict_double(inner.substr(0, inner.size() - 2), num) ||
          num < 0.0)
        return false;
      out = std::string(inner);
      return true;
    }
    if (ends_with(inner, "rem")) {
      double num = 0.0;
      if (!parse_strict_double(inner.substr(0, inner.size() - 3), num) ||
          num < 0.0)
        return false;
      out = std::string(inner);
      return true;
    }
    return false;
  }
  static const std::unordered_map<std::string_view, std::string_view> kBlurs = {
      {"none", "0px"}, {"xs", "4px"}, {"sm", "8px"}, {"md", "12px"},
      {"lg", "16px"}, {"xl", "24px"}, {"2xl", "40px"}, {"3xl", "64px"},
  };
  if (auto it = kBlurs.find(raw); it != kBlurs.end()) {
    out = std::string(it->second);
    return true;
  }
  return false;
}

bool compile_utility_body(std::string_view utility, CompiledUtilityRule& rule) {
  bool negative = false;
  if (utility.size() > 1 && utility.front() == '-') {
    negative = true;
    utility.remove_prefix(1);
  }
  if (utility.empty()) return false;

  auto emit = [&](std::string prop, std::string val, int base_order = 10) {
    rule.decls.emplace_back(std::move(prop), std::move(val));
    rule.order = std::max(rule.order, base_order);
  };

  // --- Static utilities (non-negative only) ---
  if (!negative) {
    if (utility == "block") { emit("display", "block", 10); return true; }
    if (utility == "inline-block") { emit("display", "inline-block", 10); return true; }
    if (utility == "inline") { emit("display", "inline", 10); return true; }
    if (utility == "flex") { emit("display", "flex", 10); return true; }
    if (utility == "inline-flex") { emit("display", "inline-flex", 10); return true; }
    if (utility == "grid") { emit("display", "grid", 10); return true; }
    if (utility == "inline-grid") { emit("display", "inline-grid", 10); return true; }
    if (utility == "hidden") { emit("display", "none", 15); return true; }

    if (utility == "box-border") { emit("box-sizing", "border-box", 10); return true; }
    if (utility == "box-content") { emit("box-sizing", "content-box", 10); return true; }

    if (utility == "static" || utility == "fixed" || utility == "absolute" ||
        utility == "relative" || utility == "sticky") {
      emit("position", std::string(utility), 12);
      return true;
    }

    if (utility == "visible") { emit("visibility", "visible", 12); return true; }
    if (utility == "invisible") { emit("visibility", "hidden", 12); return true; }
    if (utility == "collapse") { emit("visibility", "collapse", 12); return true; }

    if (utility == "sr-only") {
      emit("position", "absolute", 12);
      emit("width", "1px", 12);
      emit("height", "1px", 12);
      emit("padding", "0", 12);
      emit("margin", "-1px", 12);
      emit("overflow", "hidden", 12);
      emit("clip-path", "inset(50%)", 12);
      emit("white-space", "nowrap", 12);
      emit("border-width", "0", 12);
      return true;
    }
    if (utility == "not-sr-only") {
      emit("position", "static", 12);
      emit("width", "auto", 12);
      emit("height", "auto", 12);
      emit("padding", "0", 12);
      emit("margin", "0", 12);
      emit("overflow", "visible", 12);
      emit("clip-path", "none", 12);
      emit("white-space", "normal", 12);
      return true;
    }

    // Container query declaration
    if (utility == "@container") {
      emit("container-type", "inline-size", 12);
      return true;
    }
    if (utility == "@container-normal") {
      emit("container-type", "normal", 12);
      return true;
    }
    if (starts_with(utility, "@container/")) {
      const auto name = utility.substr(11);
      if (name.empty()) return false;
      for (char c : name) {
        if (!is_ident_char(c)) return false;
      }
      emit("container-type", "inline-size", 12);
      emit("container-name", std::string(name), 12);
      return true;
    }

    // Overflow
    if (starts_with(utility, "overflow-")) {
      const auto rest = utility.substr(9);
      if (rest == "auto" || rest == "hidden" || rest == "clip" ||
          rest == "visible" || rest == "scroll") {
        emit("overflow", std::string(rest), 20);
        return true;
      }
      if (starts_with(rest, "x-")) {
        const auto v = rest.substr(2);
        if (v == "auto" || v == "hidden" || v == "clip" || v == "visible" || v == "scroll") {
          emit("overflow-x", std::string(v), 25);
          return true;
        }
      }
      if (starts_with(rest, "y-")) {
        const auto v = rest.substr(2);
        if (v == "auto" || v == "hidden" || v == "clip" || v == "visible" || v == "scroll") {
          emit("overflow-y", std::string(v), 25);
          return true;
        }
      }
      return false;
    }

    // Flex container & item
    if (utility == "flex-row") { emit("flex-direction", "row", 20); return true; }
    if (utility == "flex-row-reverse") { emit("flex-direction", "row-reverse", 20); return true; }
    if (utility == "flex-col") { emit("flex-direction", "column", 20); return true; }
    if (utility == "flex-col-reverse") { emit("flex-direction", "column-reverse", 20); return true; }
    if (utility == "flex-wrap") { emit("flex-wrap", "wrap", 20); return true; }
    if (utility == "flex-wrap-reverse") { emit("flex-wrap", "wrap-reverse", 20); return true; }
    if (utility == "flex-nowrap") { emit("flex-wrap", "nowrap", 20); return true; }
    if (utility == "flex-1") { emit("flex", "1 1 0%", 20); return true; }
    if (utility == "flex-auto") { emit("flex", "1 1 auto", 20); return true; }
    if (utility == "flex-initial") { emit("flex", "0 1 auto", 20); return true; }
    if (utility == "flex-none") { emit("flex", "none", 20); return true; }
    if (starts_with(utility, "flex-[")) {
      std::string_view inner;
      if (extract_bracketed(utility.substr(5), inner)) {
        emit("flex", decode_arbitrary(inner, true), 20);
        return true;
      }
      return false;
    }

    if (utility == "grow") { emit("flex-grow", "1", 25); return true; }
    if (utility == "grow-0") { emit("flex-grow", "0", 25); return true; }
    if (starts_with(utility, "grow-")) {
      const auto raw = utility.substr(5);
      std::string_view inner;
      double v = 0.0;
      if (extract_bracketed(raw, inner) && parse_strict_double(inner, v) && v >= 0.0) {
        emit("flex-grow", format_number(v), 25);
        return true;
      }
      if (parse_strict_double(raw, v) && v >= 0.0) {
        emit("flex-grow", format_number(v), 25);
        return true;
      }
      return false;
    }
    if (utility == "shrink") { emit("flex-shrink", "1", 25); return true; }
    if (utility == "shrink-0") { emit("flex-shrink", "0", 25); return true; }
    if (starts_with(utility, "shrink-")) {
      const auto raw = utility.substr(7);
      std::string_view inner;
      double v = 0.0;
      if (extract_bracketed(raw, inner) && parse_strict_double(inner, v) && v >= 0.0) {
        emit("flex-shrink", format_number(v), 25);
        return true;
      }
      if (parse_strict_double(raw, v) && v >= 0.0) {
        emit("flex-shrink", format_number(v), 25);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "basis-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::Width, false, len)) {
        emit("flex-basis", std::move(len), 25);
        return true;
      }
      return false;
    }

    // Alignment
    if (starts_with(utility, "justify-items-")) {
      const auto v = utility.substr(14);
      if (v == "start" || v == "end" || v == "center" || v == "stretch") {
        emit("justify-items", std::string(v), 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "justify-self-")) {
      const auto v = utility.substr(13);
      if (v == "auto" || v == "start" || v == "end" || v == "center" || v == "stretch") {
        emit("justify-self", std::string(v), 25);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "justify-")) {
      const auto v = utility.substr(8);
      if (v == "start") { emit("justify-content", "flex-start", 22); return true; }
      if (v == "end") { emit("justify-content", "flex-end", 22); return true; }
      if (v == "center") { emit("justify-content", "center", 22); return true; }
      if (v == "between") { emit("justify-content", "space-between", 22); return true; }
      if (v == "around") { emit("justify-content", "space-around", 22); return true; }
      if (v == "evenly") { emit("justify-content", "space-evenly", 22); return true; }
      if (v == "stretch" || v == "normal") { emit("justify-content", std::string(v), 22); return true; }
      return false;
    }
    if (starts_with(utility, "items-")) {
      const auto v = utility.substr(6);
      if (v == "start") { emit("align-items", "flex-start", 22); return true; }
      if (v == "end") { emit("align-items", "flex-end", 22); return true; }
      if (v == "center" || v == "baseline" || v == "stretch") {
        emit("align-items", std::string(v), 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "self-")) {
      const auto v = utility.substr(5);
      if (v == "start") { emit("align-self", "flex-start", 25); return true; }
      if (v == "end") { emit("align-self", "flex-end", 25); return true; }
      if (v == "auto" || v == "center" || v == "baseline" || v == "stretch") {
        emit("align-self", std::string(v), 25);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "content-")) {
      const auto v = utility.substr(8);
      std::string_view inner;
      if (extract_bracketed(v, inner)) {
        emit("content", decode_arbitrary(inner, true), 40);
        return true;
      }
      if (v == "none") { emit("content", "none", 40); return true; }
      if (v == "start") { emit("align-content", "flex-start", 22); return true; }
      if (v == "end") { emit("align-content", "flex-end", 22); return true; }
      if (v == "center") { emit("align-content", "center", 22); return true; }
      if (v == "between") { emit("align-content", "space-between", 22); return true; }
      if (v == "around") { emit("align-content", "space-around", 22); return true; }
      if (v == "evenly") { emit("align-content", "space-evenly", 22); return true; }
      if (v == "stretch" || v == "normal") { emit("align-content", std::string(v), 22); return true; }
      return false;
    }
    if (starts_with(utility, "place-content-")) {
      const auto v = utility.substr(14);
      if (v == "between") { emit("place-content", "space-between", 22); return true; }
      if (v == "around") { emit("place-content", "space-around", 22); return true; }
      if (v == "evenly") { emit("place-content", "space-evenly", 22); return true; }
      if (v == "start" || v == "end" || v == "center" || v == "stretch") {
        emit("place-content", std::string(v), 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "place-items-")) {
      const auto v = utility.substr(12);
      if (v == "start" || v == "end" || v == "center" || v == "stretch") {
        emit("place-items", std::string(v), 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "place-self-")) {
      const auto v = utility.substr(11);
      if (v == "auto" || v == "start" || v == "end" || v == "center" || v == "stretch") {
        emit("place-self", std::string(v), 25);
        return true;
      }
      return false;
    }

    // Grid
    if (starts_with(utility, "grid-cols-")) {
      const auto v = utility.substr(10);
      std::string_view inner;
      int n = 0;
      if (v == "none") { emit("grid-template-columns", "none", 22); return true; }
      if (extract_bracketed(v, inner)) {
        emit("grid-template-columns", decode_arbitrary(inner, true), 22);
        return true;
      }
      if (parse_strict_uint(v, n) && n >= 1 && n <= 24) {
        emit("grid-template-columns", "repeat(" + std::to_string(n) + ", minmax(0, 1fr))", 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "grid-rows-")) {
      const auto v = utility.substr(10);
      std::string_view inner;
      int n = 0;
      if (v == "none") { emit("grid-template-rows", "none", 22); return true; }
      if (extract_bracketed(v, inner)) {
        emit("grid-template-rows", decode_arbitrary(inner, true), 22);
        return true;
      }
      if (parse_strict_uint(v, n) && n >= 1 && n <= 24) {
        emit("grid-template-rows", "repeat(" + std::to_string(n) + ", minmax(0, 1fr))", 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "grid-flow-")) {
      const auto v = utility.substr(10);
      if (v == "row") { emit("grid-auto-flow", "row", 22); return true; }
      if (v == "col") { emit("grid-auto-flow", "column", 22); return true; }
      if (v == "dense") { emit("grid-auto-flow", "dense", 22); return true; }
      if (v == "row-dense") { emit("grid-auto-flow", "row dense", 22); return true; }
      if (v == "col-dense") { emit("grid-auto-flow", "column dense", 22); return true; }
      return false;
    }
    if (starts_with(utility, "auto-cols-")) {
      const auto v = utility.substr(10);
      std::string_view inner;
      if (v == "auto") { emit("grid-auto-columns", "auto", 22); return true; }
      if (v == "min") { emit("grid-auto-columns", "min-content", 22); return true; }
      if (v == "max") { emit("grid-auto-columns", "max-content", 22); return true; }
      if (v == "fr") { emit("grid-auto-columns", "minmax(0, 1fr)", 22); return true; }
      if (extract_bracketed(v, inner)) {
        emit("grid-auto-columns", decode_arbitrary(inner, true), 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "auto-rows-")) {
      const auto v = utility.substr(10);
      std::string_view inner;
      if (v == "auto") { emit("grid-auto-rows", "auto", 22); return true; }
      if (v == "min") { emit("grid-auto-rows", "min-content", 22); return true; }
      if (v == "max") { emit("grid-auto-rows", "max-content", 22); return true; }
      if (v == "fr") { emit("grid-auto-rows", "minmax(0, 1fr)", 22); return true; }
      if (extract_bracketed(v, inner)) {
        emit("grid-auto-rows", decode_arbitrary(inner, true), 22);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "col-span-")) {
      const auto v = utility.substr(9);
      std::string_view inner;
      int n = 0;
      if (v == "full") { emit("grid-column", "1 / -1", 25); return true; }
      if (extract_bracketed(v, inner)) {
        emit("grid-column", "span " + decode_arbitrary(inner, true) + " / span " + decode_arbitrary(inner, true), 25);
        return true;
      }
      if (parse_strict_uint(v, n) && n >= 1 && n <= 24) {
        const auto s = std::to_string(n);
        emit("grid-column", "span " + s + " / span " + s, 25);
        return true;
      }
      return false;
    }
    if (utility == "col-auto") { emit("grid-column", "auto", 25); return true; }
    if (starts_with(utility, "col-[")) {
      std::string_view inner;
      if (extract_bracketed(utility.substr(4), inner)) {
        emit("grid-column", decode_arbitrary(inner, true), 25);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "row-span-")) {
      const auto v = utility.substr(9);
      std::string_view inner;
      int n = 0;
      if (v == "full") { emit("grid-row", "1 / -1", 25); return true; }
      if (extract_bracketed(v, inner)) {
        emit("grid-row", "span " + decode_arbitrary(inner, true) + " / span " + decode_arbitrary(inner, true), 25);
        return true;
      }
      if (parse_strict_uint(v, n) && n >= 1 && n <= 24) {
        const auto s = std::to_string(n);
        emit("grid-row", "span " + s + " / span " + s, 25);
        return true;
      }
      return false;
    }
    if (utility == "row-auto") { emit("grid-row", "auto", 25); return true; }
    if (starts_with(utility, "row-[")) {
      std::string_view inner;
      if (extract_bracketed(utility.substr(4), inner)) {
        emit("grid-row", decode_arbitrary(inner, true), 25);
        return true;
      }
      return false;
    }

    // Gap
    if (starts_with(utility, "gap-x-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::Spacing, false, len)) {
        emit("column-gap", std::move(len), 30);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "gap-y-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::Spacing, false, len)) {
        emit("row-gap", std::move(len), 30);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "gap-")) {
      std::string len;
      if (resolve_length(utility.substr(4), LengthDomain::Spacing, false, len)) {
        emit("gap", std::move(len), 20);
        return true;
      }
      return false;
    }

    // Sizing
    if (starts_with(utility, "size-")) {
      std::string len;
      if (resolve_length(utility.substr(5), LengthDomain::Width, false, len)) {
        emit("width", len, 20);
        emit("height", std::move(len), 20);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "w-")) {
      std::string len;
      if (resolve_length(utility.substr(2), LengthDomain::Width, false, len)) {
        emit("width", std::move(len), 25);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "h-")) {
      std::string len;
      if (resolve_length(utility.substr(2), LengthDomain::Height, false, len)) {
        emit("height", std::move(len), 25);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "min-w-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::Width, false, len)) {
        emit("min-width", std::move(len), 28);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "max-w-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::MaxWidth, false, len)) {
        emit("max-width", std::move(len), 28);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "min-h-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::Height, false, len)) {
        emit("min-height", std::move(len), 28);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "max-h-")) {
      std::string len;
      if (resolve_length(utility.substr(6), LengthDomain::Height, false, len)) {
        emit("max-height", std::move(len), 28);
        return true;
      }
      return false;
    }

    // Aspect ratio
    if (starts_with(utility, "aspect-")) {
      const auto v = utility.substr(7);
      std::string_view inner;
      if (v == "auto") { emit("aspect-ratio", "auto", 25); return true; }
      if (v == "square") { emit("aspect-ratio", "1 / 1", 25); return true; }
      if (v == "video") { emit("aspect-ratio", "16 / 9", 25); return true; }
      if (extract_bracketed(v, inner)) {
        emit("aspect-ratio", decode_arbitrary(inner, true), 25);
        return true;
      }
      const auto slash = v.find('/');
      if (slash != std::string_view::npos) {
        int a = 0, b = 0;
        if (parse_strict_uint(v.substr(0, slash), a) &&
            parse_strict_uint(v.substr(slash + 1), b) && a > 0 && b > 0) {
          emit("aspect-ratio", std::to_string(a) + " / " + std::to_string(b), 25);
          return true;
        }
      }
      return false;
    }

    // Padding (non-negative)
    if (starts_with(utility, "p-")) {
      std::string len;
      if (resolve_length(utility.substr(2), LengthDomain::Spacing, false, len)) {
        emit("padding", std::move(len), 20);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "px-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-left", len, 30);
        emit("padding-right", std::move(len), 30);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "py-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-top", len, 30);
        emit("padding-bottom", std::move(len), 30);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "pt-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-top", std::move(len), 40);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "pr-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-right", std::move(len), 40);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "pb-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-bottom", std::move(len), 40);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "pl-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-left", std::move(len), 40);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "ps-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-inline-start", std::move(len), 40);
        return true;
      }
      return false;
    }
    if (starts_with(utility, "pe-")) {
      std::string len;
      if (resolve_length(utility.substr(3), LengthDomain::Spacing, false, len)) {
        emit("padding-inline-end", std::move(len), 40);
        return true;
      }
      return false;
    }

    // Scroll padding / margin
    if (starts_with(utility, "scroll-p")) {
      const auto rest = utility.substr(8);
      std::string len;
      if (starts_with(rest, "-") && resolve_length(rest.substr(1), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding", std::move(len), 20); return true;
      }
      if (starts_with(rest, "x-") && resolve_length(rest.substr(2), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding-left", len, 30); emit("scroll-padding-right", std::move(len), 30); return true;
      }
      if (starts_with(rest, "y-") && resolve_length(rest.substr(2), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding-top", len, 30); emit("scroll-padding-bottom", std::move(len), 30); return true;
      }
      if (starts_with(rest, "t-") && resolve_length(rest.substr(2), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding-top", std::move(len), 40); return true;
      }
      if (starts_with(rest, "r-") && resolve_length(rest.substr(2), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding-right", std::move(len), 40); return true;
      }
      if (starts_with(rest, "b-") && resolve_length(rest.substr(2), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding-bottom", std::move(len), 40); return true;
      }
      if (starts_with(rest, "l-") && resolve_length(rest.substr(2), LengthDomain::Spacing, false, len)) {
        emit("scroll-padding-left", std::move(len), 40); return true;
      }
      return false;
    }
  }

  // --- Margin & scroll-margin (supports negative) ---
  if (starts_with(utility, "m-")) {
    std::string len;
    if (resolve_length(utility.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("margin", std::move(len), 20);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "mx-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-left", len, 30);
      emit("margin-right", std::move(len), 30);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "my-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-top", len, 30);
      emit("margin-bottom", std::move(len), 30);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "mt-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-top", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "mr-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-right", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "mb-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-bottom", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "ml-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-left", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "ms-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-inline-start", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "me-")) {
    std::string len;
    if (resolve_length(utility.substr(3), LengthDomain::Spacing, negative, len)) {
      emit("margin-inline-end", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "scroll-m")) {
    const auto rest = utility.substr(8);
    std::string len;
    if (starts_with(rest, "-") && resolve_length(rest.substr(1), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin", std::move(len), 20); return true;
    }
    if (starts_with(rest, "x-") && resolve_length(rest.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin-left", len, 30); emit("scroll-margin-right", std::move(len), 30); return true;
    }
    if (starts_with(rest, "y-") && resolve_length(rest.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin-top", len, 30); emit("scroll-margin-bottom", std::move(len), 30); return true;
    }
    if (starts_with(rest, "t-") && resolve_length(rest.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin-top", std::move(len), 40); return true;
    }
    if (starts_with(rest, "r-") && resolve_length(rest.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin-right", std::move(len), 40); return true;
    }
    if (starts_with(rest, "b-") && resolve_length(rest.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin-bottom", std::move(len), 40); return true;
    }
    if (starts_with(rest, "l-") && resolve_length(rest.substr(2), LengthDomain::Spacing, negative, len)) {
      emit("scroll-margin-left", std::move(len), 40); return true;
    }
    return false;
  }

  // --- Inset / Top / Right / Bottom / Left (supports negative) ---
  if (starts_with(utility, "inset-x-")) {
    std::string len;
    if (resolve_length(utility.substr(8), LengthDomain::Inset, negative, len)) {
      emit("left", len, 30);
      emit("right", std::move(len), 30);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "inset-y-")) {
    std::string len;
    if (resolve_length(utility.substr(8), LengthDomain::Inset, negative, len)) {
      emit("top", len, 30);
      emit("bottom", std::move(len), 30);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "inset-")) {
    std::string len;
    if (resolve_length(utility.substr(6), LengthDomain::Inset, negative, len)) {
      emit("inset", std::move(len), 20);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "top-")) {
    std::string len;
    if (resolve_length(utility.substr(4), LengthDomain::Inset, negative, len)) {
      emit("top", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "right-")) {
    std::string len;
    if (resolve_length(utility.substr(6), LengthDomain::Inset, negative, len)) {
      emit("right", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "bottom-")) {
    std::string len;
    if (resolve_length(utility.substr(7), LengthDomain::Inset, negative, len)) {
      emit("bottom", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "left-")) {
    std::string len;
    if (resolve_length(utility.substr(5), LengthDomain::Inset, negative, len)) {
      emit("left", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "start-")) {
    std::string len;
    if (resolve_length(utility.substr(6), LengthDomain::Inset, negative, len)) {
      emit("inset-inline-start", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "end-")) {
    std::string len;
    if (resolve_length(utility.substr(4), LengthDomain::Inset, negative, len)) {
      emit("inset-inline-end", std::move(len), 40);
      return true;
    }
    return false;
  }

  // --- Z-index (supports negative) ---
  if (starts_with(utility, "z-")) {
    const auto raw = utility.substr(2);
    if (raw == "auto" && !negative) { emit("z-index", "auto", 20); return true; }
    std::string_view inner;
    int z = 0;
    if (extract_bracketed(raw, inner)) {
      double d = 0.0;
      if (parse_strict_double(inner, d)) {
        const int val = static_cast<int>(negative ? -d : d);
        emit("z-index", std::to_string(val), 20);
        return true;
      }
      return false;
    }
    if (parse_strict_uint(raw, z)) {
      emit("z-index", std::to_string(negative ? -z : z), 20);
      return true;
    }
    return false;
  }

  // --- Transforms (supports negative) ---
  if (starts_with(utility, "translate-x-")) {
    std::string len;
    if (resolve_length(utility.substr(12), LengthDomain::Inset, negative, len)) {
      emit("transform", "translateX(" + len + ")", 60);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "translate-y-")) {
    std::string len;
    if (resolve_length(utility.substr(12), LengthDomain::Inset, negative, len)) {
      emit("transform", "translateY(" + len + ")", 60);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "rotate-")) {
    const auto raw = utility.substr(7);
    std::string_view inner;
    double deg = 0.0;
    if (extract_bracketed(raw, inner)) {
      std::string decoded = decode_arbitrary(inner, true);
      emit("transform", "rotate(" + (negative ? negate_css_value(decoded) : decoded) + ")", 60);
      return true;
    }
    if (parse_strict_double(raw, deg)) {
      emit("transform", "rotate(" + format_number(negative ? -deg : deg) + "deg)", 60);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "scale-")) {
    auto rest = utility.substr(6);
    std::string fn = "scale";
    if (starts_with(rest, "x-")) { fn = "scaleX"; rest.remove_prefix(2); }
    else if (starts_with(rest, "y-")) { fn = "scaleY"; rest.remove_prefix(2); }
    std::string_view inner;
    double v = 0.0;
    if (extract_bracketed(rest, inner)) {
      if (parse_strict_double(inner, v)) {
        emit("transform", fn + "(" + format_number(negative ? -v : v) + ")", 60);
        return true;
      }
      return false;
    }
    if (parse_strict_double(rest, v)) {
      const double factor = (negative ? -v : v) / 100.0;
      emit("transform", fn + "(" + format_number(factor) + ")", 60);
      return true;
    }
    return false;
  }

  // --- Letter spacing & indent (supports negative) ---
  if (starts_with(utility, "tracking-")) {
    const auto raw = utility.substr(9);
    std::string_view inner;
    if (extract_bracketed(raw, inner)) {
      std::string decoded = decode_arbitrary(inner, true);
      if (!is_length_unit_string(decoded)) return false;
      emit("letter-spacing", negative ? negate_css_value(decoded) : decoded, 40);
      return true;
    }
    static const std::unordered_map<std::string_view, std::string_view> kTrack = {
        {"tighter", "-0.05em"}, {"tight", "-0.025em"}, {"normal", "0em"},
        {"wide", "0.025em"}, {"wider", "0.05em"}, {"widest", "0.1em"},
    };
    if (auto it = kTrack.find(raw); it != kTrack.end()) {
      std::string val(it->second);
      emit("letter-spacing", negative ? negate_css_value(val) : val, 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "indent-")) {
    std::string len;
    if (resolve_length(utility.substr(7), LengthDomain::Spacing, negative, len)) {
      emit("text-indent", std::move(len), 40);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "underline-offset-")) {
    const auto raw = utility.substr(17);
    if (raw == "auto" && !negative) { emit("text-underline-offset", "auto", 45); return true; }
    std::string_view inner;
    int px = 0;
    if (extract_bracketed(raw, inner)) {
      std::string decoded = decode_arbitrary(inner, true);
      if (!is_length_unit_string(decoded)) return false;
      emit("text-underline-offset", negative ? negate_css_value(decoded) : decoded, 45);
      return true;
    }
    if (parse_strict_uint(raw, px)) {
      emit("text-underline-offset", std::to_string(negative ? -px : px) + "px", 45);
      return true;
    }
    return false;
  }

  // Remaining utilities do not take a leading negative sign.
  if (negative) return false;

  // --- Border radius ---
  if (utility == "rounded") {
    emit("border-radius", "0.25rem", 20);
    return true;
  }
  if (starts_with(utility, "rounded-")) {
    const auto rest = utility.substr(8);
    std::string r;
    if (resolve_radius(rest, r)) {
      emit("border-radius", std::move(r), 20);
      return true;
    }
    auto match_side = [&](std::string_view prefix,
                          std::initializer_list<const char*> props,
                          int ord) -> bool {
      if (rest == prefix) {
        for (const char* p : props) emit(p, "0.25rem", ord);
        return true;
      }
      if (starts_with(rest, prefix) && rest.size() > prefix.size() &&
          rest[prefix.size()] == '-') {
        std::string val;
        if (resolve_radius(rest.substr(prefix.size() + 1), val)) {
          for (const char* p : props) emit(p, val, ord);
          return true;
        }
      }
      return false;
    };
    if (match_side("tl", {"border-top-left-radius"}, 40)) return true;
    if (match_side("tr", {"border-top-right-radius"}, 40)) return true;
    if (match_side("br", {"border-bottom-right-radius"}, 40)) return true;
    if (match_side("bl", {"border-bottom-left-radius"}, 40)) return true;
    if (match_side("t", {"border-top-left-radius", "border-top-right-radius"}, 30)) return true;
    if (match_side("r", {"border-top-right-radius", "border-bottom-right-radius"}, 30)) return true;
    if (match_side("b", {"border-bottom-right-radius", "border-bottom-left-radius"}, 30)) return true;
    if (match_side("l", {"border-top-left-radius", "border-bottom-left-radius"}, 30)) return true;
    return false;
  }

  // --- Borders ---
  if (utility == "border") {
    emit("border-width", "1px", 20);
    return true;
  }
  if (starts_with(utility, "border-")) {
    const auto rest = utility.substr(7);
    if (rest == "solid" || rest == "dashed" || rest == "dotted" ||
        rest == "double" || rest == "hidden" || rest == "none") {
      emit("border-style", std::string(rest), 25);
      return true;
    }
    int w = 0;
    if (parse_strict_uint(rest, w)) {
      emit("border-width", std::to_string(w) + "px", 25);
      return true;
    }
    auto match_border_side = [&](std::string_view prefix,
                                 std::initializer_list<const char*> width_props,
                                 std::initializer_list<const char*> color_props,
                                 int ord) -> bool {
      if (rest == prefix) {
        for (const char* p : width_props) emit(p, "1px", ord);
        return true;
      }
      if (starts_with(rest, prefix) && rest.size() > prefix.size() &&
          rest[prefix.size()] == '-') {
        const auto val = rest.substr(prefix.size() + 1);
        int sw = 0;
        if (parse_strict_uint(val, sw)) {
          for (const char* p : width_props) emit(p, std::to_string(sw) + "px", ord);
          return true;
        }
        std::string_view inner;
        if (extract_bracketed(val, inner)) {
          std::string decoded = decode_arbitrary(inner, true);
          if (starts_with(decoded, "length:") || is_length_unit_string(decoded)) {
            if (starts_with(decoded, "length:")) decoded = decoded.substr(7);
            for (const char* p : width_props) emit(p, decoded, ord);
            return true;
          }
        }
        std::string color;
        if (resolve_color(val, color)) {
          for (const char* p : color_props) emit(p, color, ord + 5);
          return true;
        }
      }
      return false;
    };
    if (match_border_side("x", {"border-left-width", "border-right-width"},
                          {"border-left-color", "border-right-color"}, 30)) return true;
    if (match_border_side("y", {"border-top-width", "border-bottom-width"},
                          {"border-top-color", "border-bottom-color"}, 30)) return true;
    if (match_border_side("t", {"border-top-width"}, {"border-top-color"}, 40)) return true;
    if (match_border_side("r", {"border-right-width"}, {"border-right-color"}, 40)) return true;
    if (match_border_side("b", {"border-bottom-width"}, {"border-bottom-color"}, 40)) return true;
    if (match_border_side("l", {"border-left-width"}, {"border-left-color"}, 40)) return true;

    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      std::string decoded = decode_arbitrary(inner, true);
      if (starts_with(decoded, "length:")) {
        emit("border-width", decoded.substr(7), 25);
        return true;
      }
      if (is_length_unit_string(decoded)) {
        emit("border-width", std::move(decoded), 25);
        return true;
      }
    }
    std::string color;
    if (resolve_color(rest, color)) {
      emit("border-color", std::move(color), 35);
      return true;
    }
    return false;
  }

  // --- Outline ---
  if (utility == "outline") { emit("outline-style", "solid", 25); emit("outline-width", "1px", 25); return true; }
  if (utility == "outline-none") { emit("outline-style", "none", 25); emit("outline-width", "0px", 25); return true; }
  if (starts_with(utility, "outline-offset-")) {
    const auto rest = utility.substr(15);
    int px = 0;
    std::string_view inner;
    if (parse_strict_uint(rest, px)) { emit("outline-offset", std::to_string(px) + "px", 30); return true; }
    if (extract_bracketed(rest, inner) && is_length_unit_string(decode_arbitrary(inner, true))) {
      emit("outline-offset", decode_arbitrary(inner, true), 30); return true;
    }
    return false;
  }
  if (starts_with(utility, "outline-")) {
    const auto rest = utility.substr(8);
    if (rest == "solid" || rest == "dashed" || rest == "dotted" || rest == "double") {
      emit("outline-style", std::string(rest), 25);
      return true;
    }
    int px = 0;
    if (parse_strict_uint(rest, px)) { emit("outline-width", std::to_string(px) + "px", 25); return true; }
    std::string color;
    if (resolve_color(rest, color)) { emit("outline-color", std::move(color), 30); return true; }
    return false;
  }

  // --- Ring ---
  if (utility == "ring") { emit("ring-width", "3px", 25); return true; }
  if (starts_with(utility, "ring-offset-")) {
    const auto rest = utility.substr(12);
    int px = 0;
    if (parse_strict_uint(rest, px)) { emit("ring-offset", std::to_string(px) + "px", 30); return true; }
    std::string color;
    if (resolve_color(rest, color)) { emit("ring-offset-color", std::move(color), 35); return true; }
    return false;
  }
  if (starts_with(utility, "ring-")) {
    const auto rest = utility.substr(5);
    int px = 0;
    if (parse_strict_uint(rest, px)) { emit("ring-width", std::to_string(px) + "px", 25); return true; }
    std::string color;
    if (resolve_color(rest, color)) { emit("ring-color", std::move(color), 30); return true; }
    return false;
  }

  // --- Shadow ---
  if (utility == "shadow") {
    emit("box-shadow", "0 1px 3px 0 rgba(0, 0, 0, 0.1), 0 1px 2px -1px rgba(0, 0, 0, 0.1)", 40);
    return true;
  }
  if (starts_with(utility, "shadow-")) {
    const auto rest = utility.substr(7);
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      emit("box-shadow", decode_arbitrary(inner, true), 40);
      return true;
    }
    static const std::unordered_map<std::string_view, std::string_view> kShadows = {
        {"none", "none"},
        {"2xs", "0 1px rgba(0, 0, 0, 0.05)"},
        {"xs", "0 1px 2px 0 rgba(0, 0, 0, 0.05)"},
        {"sm", "0 1px 2px 0 rgba(0, 0, 0, 0.05)"},
        {"md", "0 4px 6px -1px rgba(0, 0, 0, 0.1), 0 2px 4px -2px rgba(0, 0, 0, 0.1)"},
        {"lg", "0 10px 15px -3px rgba(0, 0, 0, 0.1), 0 4px 6px -4px rgba(0, 0, 0, 0.1)"},
        {"xl", "0 20px 25px -5px rgba(0, 0, 0, 0.1), 0 8px 10px -6px rgba(0, 0, 0, 0.1)"},
        {"2xl", "0 25px 50px -12px rgba(0, 0, 0, 0.25)"},
        {"inner", "inset 0 2px 4px 0 rgba(0, 0, 0, 0.05)"},
    };
    if (auto it = kShadows.find(rest); it != kShadows.end()) {
      emit("box-shadow", std::string(it->second), 40);
      return true;
    }
    return false;
  }

  // --- Background ---
  if (starts_with(utility, "bg-")) {
    const auto rest = utility.substr(3);
    if (rest == "clip-border") { emit("background-clip", "border-box", 35); return true; }
    if (rest == "clip-padding") { emit("background-clip", "padding-box", 35); return true; }
    if (rest == "clip-content") { emit("background-clip", "content-box", 35); return true; }
    if (rest == "clip-text") { emit("background-clip", "text", 35); return true; }
    if (rest == "origin-border") { emit("background-origin", "border-box", 35); return true; }
    if (rest == "origin-padding") { emit("background-origin", "padding-box", 35); return true; }
    if (rest == "origin-content") { emit("background-origin", "content-box", 35); return true; }
    if (rest == "auto" || rest == "cover" || rest == "contain") {
      emit("background-size", std::string(rest), 35);
      return true;
    }
    if (rest == "center" || rest == "top" || rest == "bottom" ||
        rest == "left" || rest == "right") {
      emit("background-position", std::string(rest), 35);
      return true;
    }
    if (rest == "repeat" || rest == "no-repeat" ||
        rest == "repeat-x" || rest == "repeat-y") {
      emit("background-repeat", std::string(rest), 35);
      return true;
    }
    if (rest == "none") { emit("background-image", "none", 35); return true; }
    std::string color;
    if (resolve_color(rest, color)) {
      emit("background-color", std::move(color), 30);
      return true;
    }
    return false;
  }

  // --- Typography: text-* ---
  if (starts_with(utility, "text-")) {
    const auto rest = utility.substr(5);
    if (rest == "left" || rest == "center" || rest == "right" ||
        rest == "justify" || rest == "start" || rest == "end") {
      emit("text-align", std::string(rest), 35);
      return true;
    }
    if (rest == "ellipsis") { emit("text-overflow", "ellipsis", 35); return true; }
    if (rest == "clip") { emit("text-overflow", "clip", 35); return true; }
    if (rest == "wrap") { emit("text-wrap", "wrap", 35); return true; }
    if (rest == "nowrap") { emit("text-wrap", "nowrap", 35); return true; }

    // Font size scale with optional /line-height modifier (e.g. text-sm/6, text-[15px]/[22px])
    auto [size_part, lh_part] = split_slash_modifier(rest);
    static const std::unordered_map<std::string_view, std::pair<std::string_view, std::string_view>> kTextSizes = {
        {"xs", {"0.75rem", "1rem"}},
        {"sm", {"0.875rem", "1.25rem"}},
        {"base", {"1rem", "1.5rem"}},
        {"lg", {"1.125rem", "1.75rem"}},
        {"xl", {"1.25rem", "1.75rem"}},
        {"2xl", {"1.5rem", "2rem"}},
        {"3xl", {"1.875rem", "2.25rem"}},
        {"4xl", {"2.25rem", "2.5rem"}},
        {"5xl", {"3rem", "1"}},
        {"6xl", {"3.75rem", "1"}},
        {"7xl", {"4.5rem", "1"}},
        {"8xl", {"6rem", "1"}},
        {"9xl", {"8rem", "1"}},
    };
    auto resolve_lh = [](std::string_view lh, std::string& out) -> bool {
      std::string_view inner;
      if (extract_bracketed(lh, inner)) {
        out = decode_arbitrary(inner, true);
        return !out.empty();
      }
      if (lh == "none") { out = "1"; return true; }
      if (lh == "tight") { out = "1.25"; return true; }
      if (lh == "snug") { out = "1.375"; return true; }
      if (lh == "normal") { out = "1.5"; return true; }
      if (lh == "relaxed") { out = "1.625"; return true; }
      if (lh == "loose") { out = "2"; return true; }
      return resolve_length(lh, LengthDomain::Spacing, false, out);
    };
    if (auto it = kTextSizes.find(size_part); it != kTextSizes.end()) {
      emit("font-size", std::string(it->second.first), 35);
      if (!lh_part.empty()) {
        std::string lh;
        if (!resolve_lh(lh_part, lh)) return false;
        emit("line-height", std::move(lh), 35);
      } else {
        emit("line-height", std::string(it->second.second), 35);
      }
      return true;
    }
    std::string_view inner;
    if (extract_bracketed(size_part, inner)) {
      std::string decoded = decode_arbitrary(inner, true);
      if (starts_with(decoded, "length:")) {
        emit("font-size", decoded.substr(7), 35);
        if (!lh_part.empty()) {
          std::string lh;
          if (!resolve_lh(lh_part, lh)) return false;
          emit("line-height", std::move(lh), 35);
        }
        return true;
      }
      if (!starts_with(decoded, "color:") && !starts_with(decoded, "#") &&
          !starts_with(decoded, "rgb") && !starts_with(decoded, "hsl") &&
          !starts_with(decoded, "oklch") && !starts_with(decoded, "var(") &&
          is_length_unit_string(decoded)) {
        emit("font-size", std::move(decoded), 35);
        if (!lh_part.empty()) {
          std::string lh;
          if (!resolve_lh(lh_part, lh)) return false;
          emit("line-height", std::move(lh), 35);
        }
        return true;
      }
    }

    std::string color;
    if (resolve_color(rest, color)) {
      emit("color", std::move(color), 35);
      return true;
    }
    return false;
  }

  // --- Typography: font-*, leading-*, decoration, transform, wrap ---
  if (starts_with(utility, "font-")) {
    const auto rest = utility.substr(5);
    static const std::unordered_map<std::string_view, std::string_view> kWeights = {
        {"thin", "100"}, {"extralight", "200"}, {"light", "300"},
        {"normal", "400"}, {"medium", "500"}, {"semibold", "600"},
        {"bold", "700"}, {"extrabold", "800"}, {"black", "900"},
    };
    if (auto it = kWeights.find(rest); it != kWeights.end()) {
      emit("font-weight", std::string(it->second), 35);
      return true;
    }
    if (rest == "sans") { emit("font-family", "sans-serif", 35); return true; }
    if (rest == "serif") { emit("font-family", "serif", 35); return true; }
    if (rest == "mono") { emit("font-family", "monospace", 35); return true; }
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      std::string decoded = decode_arbitrary(inner, true);
      int w = 0;
      if (parse_strict_uint(decoded, w) && w >= 100 && w <= 900) {
        emit("font-weight", std::move(decoded), 35);
        return true;
      }
      emit("font-family", std::move(decoded), 35);
      return true;
    }
    return false;
  }
  if (utility == "italic") { emit("font-style", "italic", 35); return true; }
  if (utility == "not-italic") { emit("font-style", "normal", 35); return true; }
  if (utility == "tabular-nums") { emit("font-variant-numeric", "tabular-nums", 35); return true; }
  if (utility == "normal-nums") { emit("font-variant-numeric", "normal", 35); return true; }

  if (starts_with(utility, "leading-")) {
    const auto rest = utility.substr(8);
    if (rest == "none") { emit("line-height", "1", 40); return true; }
    if (rest == "tight") { emit("line-height", "1.25", 40); return true; }
    if (rest == "snug") { emit("line-height", "1.375", 40); return true; }
    if (rest == "normal") { emit("line-height", "1.5", 40); return true; }
    if (rest == "relaxed") { emit("line-height", "1.625", 40); return true; }
    if (rest == "loose") { emit("line-height", "2", 40); return true; }
    std::string len;
    if (resolve_length(rest, LengthDomain::Spacing, false, len)) {
      emit("line-height", std::move(len), 40);
      return true;
    }
    return false;
  }

  if (utility == "underline") { emit("text-decoration-line", "underline", 38); return true; }
  if (utility == "overline") { emit("text-decoration-line", "overline", 38); return true; }
  if (utility == "line-through") { emit("text-decoration-line", "line-through", 38); return true; }
  if (utility == "no-underline") { emit("text-decoration-line", "none", 38); return true; }
  if (starts_with(utility, "decoration-")) {
    const auto rest = utility.substr(11);
    if (rest == "solid" || rest == "double" || rest == "dotted" ||
        rest == "dashed" || rest == "wavy") {
      emit("text-decoration-style", std::string(rest), 40);
      return true;
    }
    if (rest == "auto" || rest == "from-font") {
      emit("text-decoration-thickness", std::string(rest), 40);
      return true;
    }
    int px = 0;
    if (parse_strict_uint(rest, px)) {
      emit("text-decoration-thickness", std::to_string(px) + "px", 40);
      return true;
    }
    std::string color;
    if (resolve_color(rest, color)) {
      emit("text-decoration-color", std::move(color), 40);
      return true;
    }
    return false;
  }

  if (utility == "uppercase" || utility == "lowercase" || utility == "capitalize") {
    emit("text-transform", std::string(utility), 38);
    return true;
  }
  if (utility == "normal-case") { emit("text-transform", "none", 38); return true; }

  if (utility == "truncate") {
    emit("overflow", "hidden", 38);
    emit("text-overflow", "ellipsis", 38);
    emit("white-space", "nowrap", 38);
    return true;
  }
  if (starts_with(utility, "whitespace-")) {
    const auto rest = utility.substr(11);
    if (rest == "normal" || rest == "nowrap" || rest == "pre" ||
        rest == "pre-line" || rest == "pre-wrap" || rest == "break-spaces") {
      emit("white-space", std::string(rest), 38);
      return true;
    }
    return false;
  }
  if (utility == "break-normal") {
    emit("overflow-wrap", "normal", 38);
    emit("word-break", "normal", 38);
    return true;
  }
  if (utility == "break-words") { emit("overflow-wrap", "break-word", 38); return true; }
  if (utility == "break-all") { emit("word-break", "break-all", 38); return true; }
  if (utility == "break-keep") { emit("word-break", "keep-all", 38); return true; }

  if (starts_with(utility, "line-clamp-")) {
    const auto rest = utility.substr(11);
    if (rest == "none") { emit("line-clamp", "none", 38); return true; }
    int n = 0;
    std::string_view inner;
    if (extract_bracketed(rest, inner) && parse_strict_uint(inner, n) && n > 0) {
      emit("line-clamp", std::to_string(n), 38);
      return true;
    }
    if (parse_strict_uint(rest, n) && n > 0) {
      emit("line-clamp", std::to_string(n), 38);
      return true;
    }
    return false;
  }

  if (starts_with(utility, "align-")) {
    const auto rest = utility.substr(6);
    if (rest == "top" || rest == "middle" || rest == "bottom" || rest == "baseline") {
      emit("vertical-align", std::string(rest), 38);
      return true;
    }
    return false;
  }

  if (starts_with(utility, "caret-")) {
    const auto rest = utility.substr(6);
    if (rest == "auto") { emit("caret-color", "auto", 38); return true; }
    std::string color;
    if (resolve_color(rest, color)) { emit("caret-color", std::move(color), 38); return true; }
    return false;
  }
  if (starts_with(utility, "accent-")) {
    const auto rest = utility.substr(7);
    if (rest == "auto") { emit("accent-color", "auto", 38); return true; }
    std::string color;
    if (resolve_color(rest, color)) { emit("accent-color", std::move(color), 38); return true; }
    return false;
  }

  // --- Opacity & filters ---
  if (starts_with(utility, "opacity-")) {
    double alpha = 1.0;
    if (parse_opacity_value(utility.substr(8), alpha)) {
      emit("opacity", format_number(alpha), 50);
      return true;
    }
    return false;
  }
  if (utility == "blur") { emit("filter", "blur(8px)", 50); return true; }
  if (starts_with(utility, "blur-")) {
    std::string px;
    if (resolve_blur_px(utility.substr(5), px)) {
      emit("filter", px == "0px" ? "none" : "blur(" + px + ")", 50);
      return true;
    }
    return false;
  }
  if (utility == "backdrop-blur") { emit("backdrop-filter", "blur(8px)", 50); return true; }
  if (starts_with(utility, "backdrop-blur-")) {
    std::string px;
    if (resolve_blur_px(utility.substr(14), px)) {
      emit("backdrop-filter", px == "0px" ? "none" : "blur(" + px + ")", 50);
      return true;
    }
    return false;
  }

  // --- Object fit / position ---
  if (starts_with(utility, "object-")) {
    const auto rest = utility.substr(7);
    if (rest == "contain" || rest == "cover" || rest == "fill" ||
        rest == "none" || rest == "scale-down") {
      emit("object-fit", std::string(rest), 40);
      return true;
    }
    static const std::unordered_map<std::string_view, std::string_view> kObjPos = {
        {"center", "center"}, {"top", "top"}, {"bottom", "bottom"},
        {"left", "left"}, {"right", "right"},
        {"left-top", "left top"}, {"right-top", "right top"},
        {"left-bottom", "left bottom"}, {"right-bottom", "right bottom"},
    };
    if (auto it = kObjPos.find(rest); it != kObjPos.end()) {
      emit("object-position", std::string(it->second), 40);
      return true;
    }
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      emit("object-position", decode_arbitrary(inner, true), 40);
      return true;
    }
    return false;
  }

  // --- Transform origin ---
  if (starts_with(utility, "origin-")) {
    const auto rest = utility.substr(7);
    static const std::unordered_map<std::string_view, std::string_view> kOrigin = {
        {"center", "center"}, {"top", "top"}, {"top-right", "top right"},
        {"right", "right"}, {"bottom-right", "bottom right"},
        {"bottom", "bottom"}, {"bottom-left", "bottom left"},
        {"left", "left"}, {"top-left", "top left"},
    };
    if (auto it = kOrigin.find(rest); it != kOrigin.end()) {
      emit("transform-origin", std::string(it->second), 60);
      return true;
    }
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      emit("transform-origin", decode_arbitrary(inner, true), 60);
      return true;
    }
    return false;
  }

  // --- Interaction & host policies ---
  if (utility == "pointer-events-none") { emit("pointer-events", "none", 45); return true; }
  if (utility == "pointer-events-auto") { emit("pointer-events", "auto", 45); return true; }
  if (starts_with(utility, "cursor-")) {
    const auto rest = utility.substr(7);
    static constexpr std::string_view kCursors[] = {
        "auto", "default", "pointer", "wait", "text", "move", "help",
        "not-allowed", "none", "progress", "cell", "crosshair",
        "vertical-text", "alias", "copy", "no-drop", "grab", "grabbing",
        "all-scroll", "col-resize", "row-resize", "n-resize", "e-resize",
        "s-resize", "w-resize", "ne-resize", "nw-resize", "se-resize",
        "sw-resize", "ew-resize", "ns-resize", "nesw-resize", "nwse-resize",
        "zoom-in", "zoom-out",
    };
    for (auto c : kCursors) {
      if (rest == c) { emit("cursor", std::string(c), 45); return true; }
    }
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      emit("cursor", decode_arbitrary(inner, true), 45);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "select-")) {
    const auto rest = utility.substr(7);
    if (rest == "none" || rest == "text" || rest == "all" || rest == "auto") {
      emit("user-select", std::string(rest), 45);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "touch-")) {
    const auto rest = utility.substr(6);
    if (rest == "auto" || rest == "none" || rest == "pan-x" || rest == "pan-y" ||
        rest == "manipulation" || rest == "pinch-zoom") {
      emit("touch-action", std::string(rest), 45);
      return true;
    }
    return false;
  }
  if (utility == "appearance-none" || utility == "appearance-auto") {
    emit("appearance", std::string(utility.substr(11)), 45);
    return true;
  }
  if (utility == "scheme-light" || utility == "scheme-dark" || utility == "scheme-normal") {
    emit("color-scheme", std::string(utility.substr(7)), 45);
    return true;
  }
  if (utility == "scrollbar-auto" || utility == "scrollbar-thin" || utility == "scrollbar-none") {
    emit("scrollbar-width", std::string(utility.substr(10)), 45);
    return true;
  }

  // --- Transitions & Animations ---
  if (utility == "transition-none") { emit("transition-property", "none", 70); return true; }
  if (utility == "transition-all") {
    emit("transition-property", "all", 70);
    emit("transition-duration", "150ms", 70);
    emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 70);
    return true;
  }
  if (utility == "transition") {
    emit("transition-property", "color, background-color, border-color, opacity, box-shadow, transform", 70);
    emit("transition-duration", "150ms", 70);
    emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 70);
    return true;
  }
  if (utility == "transition-colors") {
    emit("transition-property", "color, background-color, border-color", 70);
    emit("transition-duration", "150ms", 70);
    emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 70);
    return true;
  }
  if (utility == "transition-opacity") {
    emit("transition-property", "opacity", 70);
    emit("transition-duration", "150ms", 70);
    emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 70);
    return true;
  }
  if (utility == "transition-shadow") {
    emit("transition-property", "box-shadow", 70);
    emit("transition-duration", "150ms", 70);
    emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 70);
    return true;
  }
  if (utility == "transition-transform") {
    emit("transition-property", "transform", 70);
    emit("transition-duration", "150ms", 70);
    emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 70);
    return true;
  }
  if (starts_with(utility, "duration-")) {
    const auto rest = utility.substr(9);
    int ms = 0;
    std::string_view inner;
    if (parse_strict_uint(rest, ms)) { emit("transition-duration", std::to_string(ms) + "ms", 75); return true; }
    if (extract_bracketed(rest, inner)) { emit("transition-duration", decode_arbitrary(inner, true), 75); return true; }
    return false;
  }
  if (starts_with(utility, "delay-")) {
    const auto rest = utility.substr(6);
    int ms = 0;
    std::string_view inner;
    if (parse_strict_uint(rest, ms)) { emit("transition-delay", std::to_string(ms) + "ms", 75); return true; }
    if (extract_bracketed(rest, inner)) { emit("transition-delay", decode_arbitrary(inner, true), 75); return true; }
    return false;
  }
  if (starts_with(utility, "ease-")) {
    const auto rest = utility.substr(5);
    if (rest == "linear") { emit("transition-timing-function", "linear", 75); return true; }
    if (rest == "in") { emit("transition-timing-function", "cubic-bezier(0.4, 0, 1, 1)", 75); return true; }
    if (rest == "out") { emit("transition-timing-function", "cubic-bezier(0, 0, 0.2, 1)", 75); return true; }
    if (rest == "in-out") { emit("transition-timing-function", "cubic-bezier(0.4, 0, 0.2, 1)", 75); return true; }
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      emit("transition-timing-function", decode_arbitrary(inner, true), 75);
      return true;
    }
    return false;
  }
  if (starts_with(utility, "animate-")) {
    const auto rest = utility.substr(8);
    if (rest == "none") { emit("animation", "none", 75); return true; }
    if (rest == "spin") { emit("animation", "spin 1s linear infinite", 75); return true; }
    if (rest == "pulse") { emit("animation", "pulse 2s cubic-bezier(0.4, 0, 0.6, 1) infinite", 75); return true; }
    if (rest == "bounce") { emit("animation", "bounce 1s infinite", 75); return true; }
    if (rest == "ping") { emit("animation", "ping 1s cubic-bezier(0, 0, 0.2, 1) infinite", 75); return true; }
    std::string_view inner;
    if (extract_bracketed(rest, inner)) {
      emit("animation", decode_arbitrary(inner, true), 75);
      return true;
    }
    return false;
  }

  return false;
}

}  // namespace

std::optional<CompiledUtilityRule> compile_utility_token(std::string_view token) {
  if (token.empty() || token.size() > kMaxTokenBytes) return std::nullopt;

  std::vector<std::string_view> parts;
  if (!split_candidate(token, parts) || parts.empty()) return std::nullopt;
  if (parts.size() - 1 > kMaxVariantDepth) return std::nullopt;

  CompiledUtilityRule rule;
  int variant_order = 0;
  for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
    if (!parse_variant(parts[i], rule, variant_order)) return std::nullopt;
  }

  std::string_view body = parts.back();
  if (!body.empty() && body.front() == '!') {
    rule.important = true;
    body.remove_prefix(1);
  } else if (!body.empty() && body.back() == '!') {
    rule.important = true;
    body.remove_suffix(1);
  }
  if (body.empty()) return std::nullopt;

  if (!compile_utility_body(body, rule) || rule.decls.empty()) {
    return std::nullopt;
  }

  rule.order += variant_order;
  return rule;
}

}  // namespace gUIkits::tailwind
