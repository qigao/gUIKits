#include <render_helpers.h>
#include <cctype>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>

namespace flex::modules::infographic {

namespace {

std::mutex g_illus_dir_mutex;
std::string g_illus_dir = "assets/illus/";

bool is_hex_digit(char c) noexcept {
    return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}

uint32_t hex_nibble(char c) noexcept {
    if (c >= '0' && c <= '9') return static_cast<uint32_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<uint32_t>(10 + (c - 'a'));
    return static_cast<uint32_t>(10 + (c - 'A'));
}

bool is_safe_illus_name(const std::string& name) noexcept {
    if (name.empty() || name.find("..") != std::string::npos) return false;
    for (char c : name) {
        if (c == '/' || c == '\\' || c == ':' || c == '\0') return false;
    }
    return true;
}

} // namespace

void set_illus_directory(const std::string& dir) {
    std::lock_guard<std::mutex> lock(g_illus_dir_mutex);
    g_illus_dir = dir;
}

const std::string& get_illus_directory() {
    std::lock_guard<std::mutex> lock(g_illus_dir_mutex);
    return g_illus_dir;
}

flex::Color to_color(const std::string& hex) {
    if (hex.empty() || hex[0] != '#') {
        throw std::invalid_argument("Invalid infographic hex color: " + hex);
    }
    const size_t digits = hex.size() - 1;
    if (digits != 3 && digits != 6 && digits != 8) {
        throw std::invalid_argument("Unsupported hex color length: " + hex);
    }
    for (size_t i = 1; i < hex.size(); ++i) {
        if (!is_hex_digit(hex[i])) {
            throw std::invalid_argument("Non-hex digit in color: " + hex);
        }
    }
    if (digits == 3) {
        const float r = static_cast<float>(hex_nibble(hex[1]) * 17U) / 255.0f;
        const float g = static_cast<float>(hex_nibble(hex[2]) * 17U) / 255.0f;
        const float b = static_cast<float>(hex_nibble(hex[3]) * 17U) / 255.0f;
        return flex::Color(r, g, b);
    }
    const uint32_t r = (hex_nibble(hex[1]) << 4) | hex_nibble(hex[2]);
    const uint32_t g = (hex_nibble(hex[3]) << 4) | hex_nibble(hex[4]);
    const uint32_t b = (hex_nibble(hex[5]) << 4) | hex_nibble(hex[6]);
    const uint32_t a = digits == 8 ? ((hex_nibble(hex[7]) << 4) | hex_nibble(hex[8])) : 255U;
    return flex::Color(static_cast<float>(r) / 255.0f,
                       static_cast<float>(g) / 255.0f,
                       static_cast<float>(b) / 255.0f,
                       static_cast<float>(a) / 255.0f);
}

flex::Color get_palette_color(const Theme& theme, size_t index) {
    if (theme.palette.empty()) {
        static const char* defaults[] = {"#3498db", "#2ecc71", "#e74c3c", "#f39c12", "#9b59b6", "#1abc9c"};
        return to_color(defaults[index % 6]);
    }
    return to_color(theme.palette[index % theme.palette.size()]);
}

flex::Svg* create_icon(const std::string& icon_name, float size, const std::string& color,
                       flex::ArenaAllocator& arena) {
    if (!has_icon(icon_name)) return nullptr;

    auto svg = arena.create<flex::Svg>();
    svg->set_data(get_icon_svg(icon_name, size, color));
    svg->set_width(size);
    svg->set_height(size);
    return svg;
}

static std::string load_illus_svg(const std::string& illus_name) {
    if (!is_safe_illus_name(illus_name)) {
        throw std::invalid_argument("Invalid illustration name: " + illus_name);
    }
    std::string dir;
    {
        std::lock_guard<std::mutex> lock(g_illus_dir_mutex);
        dir = g_illus_dir;
    }
    std::string path = dir + illus_name + ".svg";
    std::ifstream file(path);
    if (!file) return "";
    std::stringstream buf;
    buf << file.rdbuf();
    return buf.str();
}

flex::Node* create_illus(const std::string& illus_name, float w, float h,
                         flex::ArenaAllocator& arena) {
    std::string svg_data = load_illus_svg(illus_name);

    if (!svg_data.empty()) {
        auto svg = arena.create<flex::Svg>();
        svg->set_data(svg_data);
        svg->set_width(w);
        svg->set_height(h);
        return svg;
    }

    auto group = flex::Group::create(arena);

    auto bg = arena.create<flex::Shape>();
    bg->set_rect(w, h, 8.0f);
    bg->set_fill(flex::Color(0.9f, 0.9f, 0.9f));
    bg->set_stroke(flex::Color(0.7f, 0.7f, 0.7f), 1.0f);
    group->add_child(bg);

    auto label = arena.create<flex::Text>();
    label->set_content("[" + illus_name + "]");
    label->set_font_size(10.0f);
    label->set_color(flex::Color(0.5f, 0.5f, 0.5f));
    label->set_position(w / 2, h / 2);
    label->set_anchor(flex::Anchor::Center);
    group->add_child(label);

    return group;
}

} // namespace flex::modules::infographic
