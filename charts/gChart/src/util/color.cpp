#include "gChart/util/color.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>
#include <unordered_map>

namespace gChart::util {

namespace {

int hexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

int hexByte(char hi, char lo) {
    const int a = hexDigit(hi);
    const int b = hexDigit(lo);
    if (a < 0 || b < 0) return -1;
    return (a << 4) | b;
}

std::string toLowerTrim(std::string_view sv) {
    std::size_t s = 0, e = sv.size();
    while (s < e && std::isspace(static_cast<unsigned char>(sv[s]))) ++s;
    while (e > s && std::isspace(static_cast<unsigned char>(sv[e - 1]))) --e;
    std::string out;
    out.reserve(e - s);
    for (std::size_t i = s; i < e; ++i) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(sv[i]))));
    }
    return out;
}

void rgbToHsl(float r, float g, float b, float& h, float& s, float& l) {
    const float maxC = (std::max)({r, g, b});
    const float minC = (std::min)({r, g, b});
    l = (maxC + minC) * 0.5f;
    const float d = maxC - minC;
    if (d < 1e-6f) {
        h = 0.0f;
        s = 0.0f;
        return;
    }
    s = l > 0.5f ? d / (2.0f - maxC - minC) : d / (maxC + minC);
    if (maxC == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (maxC == g) h = (b - r) / d + 2.0f;
    else h = (r - g) / d + 4.0f;
    h /= 6.0f;
}

float hue2rgb(float p, float q, float t) {
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

void hslToRgb(float h, float s, float l, float& r, float& g, float& b) {
    if (s < 1e-6f) {
        r = g = b = l;
        return;
    }
    const float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
    const float p = 2.0f * l - q;
    r = hue2rgb(p, q, h + 1.0f / 3.0f);
    g = hue2rgb(p, q, h);
    b = hue2rgb(p, q, h - 1.0f / 3.0f);
}

} // namespace

std::optional<zr::Color> parseColor(std::string_view text) {
    const std::string s = toLowerTrim(text);
    if (s.empty() || s == "none") return std::nullopt;
    if (s == "transparent") return zr::Color(0.0f, 0.0f, 0.0f, 0.0f);

    if (s[0] == '#') {
        if (s.size() == 4 || s.size() == 5) {
            const int r = hexDigit(s[1]);
            const int g = hexDigit(s[2]);
            const int b = hexDigit(s[3]);
            const int a = s.size() == 5 ? hexDigit(s[4]) : 15;
            if (r < 0 || g < 0 || b < 0 || a < 0) return std::nullopt;
            return zr::Color((r * 17) / 255.0f, (g * 17) / 255.0f,
                             (b * 17) / 255.0f, (a * 17) / 255.0f);
        }
        if (s.size() == 7 || s.size() == 9) {
            const int r = hexByte(s[1], s[2]);
            const int g = hexByte(s[3], s[4]);
            const int b = hexByte(s[5], s[6]);
            const int a = s.size() == 9 ? hexByte(s[7], s[8]) : 255;
            if (r < 0 || g < 0 || b < 0 || a < 0) return std::nullopt;
            return zr::Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
        }
        return std::nullopt;
    }

    if (s.rfind("rgb(", 0) == 0 || s.rfind("rgba(", 0) == 0) {
        const auto lp = s.find('(');
        const auto rp = s.rfind(')');
        if (lp == std::string::npos || rp == std::string::npos || rp <= lp) return std::nullopt;
        std::string inner = s.substr(lp + 1, rp - lp - 1);
        std::replace(inner.begin(), inner.end(), ',', ' ');
        std::replace(inner.begin(), inner.end(), '/', ' ');
        std::istringstream in(inner);
        in.imbue(std::locale::classic());
        float r = 0, g = 0, b = 0, a = 1.0f;
        if (!(in >> r >> g >> b)) return std::nullopt;
        if (!(in >> a)) a = 1.0f;
        return zr::Color(std::clamp(r / 255.0f, 0.0f, 1.0f),
                         std::clamp(g / 255.0f, 0.0f, 1.0f),
                         std::clamp(b / 255.0f, 0.0f, 1.0f),
                         std::clamp(a, 0.0f, 1.0f));
    }

    if (s.rfind("hsl(", 0) == 0 || s.rfind("hsla(", 0) == 0) {
        const auto lp = s.find('(');
        const auto rp = s.rfind(')');
        if (lp == std::string::npos || rp == std::string::npos || rp <= lp) return std::nullopt;
        std::string inner = s.substr(lp + 1, rp - lp - 1);
        for (char& ch : inner) {
            if (ch == ',' || ch == '%' || ch == '/') ch = ' ';
        }
        std::istringstream in(inner);
        in.imbue(std::locale::classic());
        float h = 0, sat = 0, lit = 0, a = 1.0f;
        if (!(in >> h >> sat >> lit)) return std::nullopt;
        if (!(in >> a)) a = 1.0f;
        float r = 0, g = 0, b = 0;
        hslToRgb(std::fmod(std::fmod(h, 360.0f) + 360.0f, 360.0f) / 360.0f,
                 std::clamp(sat * 0.01f, 0.0f, 1.0f),
                 std::clamp(lit * 0.01f, 0.0f, 1.0f), r, g, b);
        return zr::Color(r, g, b, std::clamp(a, 0.0f, 1.0f));
    }

    static const std::unordered_map<std::string, uint32_t> kNamed = {
        {"black", 0x000000ff}, {"white", 0xffffffff}, {"red", 0xff0000ff},
        {"green", 0x008000ff}, {"blue", 0x0000ffff}, {"yellow", 0xffff00ff},
        {"cyan", 0x00ffffff}, {"magenta", 0xff00ffff}, {"gray", 0x808080ff},
        {"grey", 0x808080ff}, {"orange", 0xffa500ff}, {"purple", 0x800080ff},
        {"pink", 0xffc0cbff}, {"navy", 0x000080ff}, {"teal", 0x008080ff},
        {"silver", 0xc0c0c0ff}, {"gold", 0xffd700ff}, {"coral", 0xff7f50ff},
        {"crimson", 0xdc143cff}, {"indigo", 0x4b0082ff}, {"lime", 0x00ff00ff},
        {"maroon", 0x800000ff}, {"olive", 0x808000ff}, {"skyblue", 0x87ceebff},
        {"steelblue", 0x4682b4ff}, {"tomato", 0xff6347ff}, {"violet", 0xee82eeff}
    };
    if (auto it = kNamed.find(s); it != kNamed.end()) {
        return zr::Color::from_rgba32(it->second);
    }
    return std::nullopt;
}

zr::Paint parsePaint(const Option& opt, zr::Color fallback) {
    if (opt.is_string()) {
        if (auto c = parseColor(opt.get_ref<const std::string&>())) {
            return zr::Paint::solid(*c);
        }
    } else if (opt.is_object()) {
        const std::string type = opt.value("type", std::string{});
        if (type == "linear") {
            zr::LinearGradient g(
                opt.value("x", 0.0f), opt.value("y", 0.0f),
                opt.value("x2", 0.0f), opt.value("y2", 1.0f));
            if (opt.contains("colorStops") && opt["colorStops"].is_array()) {
                for (const auto& stop : opt["colorStops"]) {
                    if (!stop.is_object()) continue;
                    const float offset = stop.value("offset", 0.0f);
                    const auto col = parseColor(stop.value("color", std::string{}));
                    g.add_stop(offset, col.value_or(fallback));
                }
            }
            if (!g.stops.empty()) return zr::Paint(g);
        } else if (type == "radial") {
            zr::RadialGradient g(
                opt.value("x", 0.5f), opt.value("y", 0.5f),
                opt.value("r", 0.5f));
            if (opt.contains("colorStops") && opt["colorStops"].is_array()) {
                for (const auto& stop : opt["colorStops"]) {
                    if (!stop.is_object()) continue;
                    const float offset = stop.value("offset", 0.0f);
                    const auto col = parseColor(stop.value("color", std::string{}));
                    g.add_stop(offset, col.value_or(fallback));
                }
            }
            if (!g.stops.empty()) return zr::Paint(g);
        }
    }
    if (fallback.a <= 0.0f) return zr::Paint::none();
    return zr::Paint::solid(fallback);
}

std::string colorToHex(const zr::Color& c) {
    auto byte = [](float v) {
        return static_cast<unsigned>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    };
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", byte(c.r), byte(c.g), byte(c.b));
    return buf;
}

zr::Color modifyHSL(const zr::Color& c,
                    std::optional<float> hOverride,
                    std::optional<float> sScale,
                    std::optional<float> lOverrideOrDelta,
                    bool lIsAbsolute) {
    float h = 0, s = 0, l = 0;
    rgbToHsl(c.r, c.g, c.b, h, s, l);
    if (hOverride) h = std::clamp(*hOverride, 0.0f, 1.0f);
    if (sScale) s = std::clamp(s * (*sScale), 0.0f, 1.0f);
    if (lOverrideOrDelta) {
        l = lIsAbsolute ? std::clamp(*lOverrideOrDelta, 0.0f, 1.0f)
                        : std::clamp(l + *lOverrideOrDelta, 0.0f, 1.0f);
    }
    float r = 0, g = 0, b = 0;
    hslToRgb(h, s, l, r, g, b);
    return zr::Color(r, g, b, c.a);
}

zr::Color liftColor(const zr::Color& c, float level) {
    if (level >= 0.0f) {
        return zr::Color(
            c.r + (1.0f - c.r) * level,
            c.g + (1.0f - c.g) * level,
            c.b + (1.0f - c.b) * level,
            c.a);
    }
    const float factor = 1.0f + level;
    return zr::Color(
        std::clamp(c.r * factor, 0.0f, 1.0f),
        std::clamp(c.g * factor, 0.0f, 1.0f),
        std::clamp(c.b * factor, 0.0f, 1.0f),
        c.a);
}

zr::Color lerpColor(const zr::Color& a, const zr::Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return zr::Color(
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t);
}

zr::Color withAlpha(zr::Color c, float a) {
    c.a = std::clamp(a, 0.0f, 1.0f);
    return c;
}

} // namespace gChart::util
