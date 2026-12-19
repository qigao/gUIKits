#include <infographic/parser/unified_parser.h>
#include "brace_parse_context.h"

#include <sstream>

void* InfographicBraceParseAlloc(void* (*mallocProc)(std::size_t));
void  InfographicBraceParse(void* yyp, int yymajor,
                            flex::modules::infographic::detail::TokenSpan yyminor,
                            flex::modules::infographic::detail::BraceParseContext* ctx);
void  InfographicBraceParseFree(void* p, void (*freeProc)(void*));

namespace flex::modules::infographic {

namespace detail {
bool lex_and_parse_brace_dsl(
    const std::string& null_terminated_src,
    BraceParseContext& ctx,
    void* (*alloc_parser)(void* (*)(std::size_t)),
    void (*step_parser)(void*, int, TokenSpan, BraceParseContext*),
    void (*free_parser)(void*, void (*)(void*)));
} // namespace detail

namespace {

void skip_ws_and_comments(std::string_view s, std::size_t& i) noexcept {
    while (i < s.size()) {
        const char c = s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f') {
            ++i;
        } else if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            i += 2;
            while (i < s.size() && s[i] != '\n') ++i;
        } else if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/')) ++i;
            i = (i + 1 < s.size()) ? (i + 2) : s.size();
        } else if (c == '#') {
            while (i < s.size() && s[i] != '\n') ++i;
        } else {
            break;
        }
    }
}

std::string_view read_word(std::string_view s, std::size_t& i) noexcept {
    const std::size_t start = i;
    while (i < s.size()) {
        const char c = s[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) break;
        ++i;
    }
    return s.substr(start, i - start);
}

} // namespace

SyntaxFlavor UnifiedParser::sniff_syntax_flavor(std::string_view text) noexcept {
    std::size_t i = 0;
    skip_ws_and_comments(text, i);
    if (read_word(text, i) != "infographic") {
        return SyntaxFlavor::BraceDsl;
    }
    skip_ws_and_comments(text, i);
    (void)read_word(text, i);

    skip_ws_and_comments(text, i);
    const std::string_view first_section = read_word(text, i);
    if (first_section.empty()) {
        return SyntaxFlavor::BraceDsl;
    }

    skip_ws_and_comments(text, i);
    if (i < text.size() && text[i] == ':') {
        ++i;
        skip_ws_and_comments(text, i);
    }
    if (i < text.size() && text[i] == '{') {
        return SyntaxFlavor::BraceDsl;
    }
    return SyntaxFlavor::LegacyIndent;
}

ParseResult UnifiedParser::parse(std::string_view text, SyntaxFlavor flavor) {
    const SyntaxFlavor resolved = (flavor == SyntaxFlavor::AutoDetect)
        ? sniff_syntax_flavor(text) : flavor;

    if (resolved == SyntaxFlavor::LegacyIndent) {
        ParseResult res = parse_legacy_indent(std::string(text));
        res.detected_flavor = SyntaxFlavor::LegacyIndent;
        return res;
    }
    return parse_brace_dsl(text);
}

ParseResult UnifiedParser::parse_brace_dsl(std::string_view text) {
    ParseResult out{};
    out.detected_flavor = SyntaxFlavor::BraceDsl;

    std::string buffer(text);
    detail::BraceParseContext ctx;
    const bool ok = detail::lex_and_parse_brace_dsl(
        buffer, ctx,
        &InfographicBraceParseAlloc,
        &InfographicBraceParse,
        &InfographicBraceParseFree);

    if (!ok || ctx.has_error()) {
        out.success      = false;
        out.error        = ctx.error_message();
        out.error_line   = ctx.error_line();
        out.error_column = ctx.error_column();
        return out;
    }

    out.infographic = ctx.take_result();
    if (!out.infographic) {
        out.success      = false;
        out.error        = "Empty infographic input";
        out.error_line   = 1;
        out.error_column = 1;
        return out;
    }
    out.success = true;
    return out;
}

namespace {

std::string bdsl_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

bool bdsl_valid_key(std::string_view key) {
    if (key.empty()) return false;
    const auto is_start = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    };
    const auto is_rest = [&](char c) {
        return is_start(c) || (c >= '0' && c <= '9') || c == '-';
    };
    if (!is_start(key.front())) return false;
    for (char c : key) if (!is_rest(c)) return false;
    return true;
}

std::string bdsl_number(double v) {
    std::ostringstream os;
    os << v;
    return os.str();
}

void bdsl_item(std::ostringstream& os, const DataItem& item, int depth);

void bdsl_item_fields(std::ostringstream& os, const DataItem& item, int depth) {
    os << "label: \"" << bdsl_escape(item.label) << "\"";
    if (item.desc)  os << ", desc: \"" << bdsl_escape(*item.desc) << "\"";
    if (item.icon)  os << ", icon: \"" << bdsl_escape(*item.icon) << "\"";
    if (item.illus) os << ", illus: \"" << bdsl_escape(*item.illus) << "\"";
    if (item.time)  os << ", time: \"" << bdsl_escape(*item.time) << "\"";
    if (item.value) os << ", value: " << bdsl_number(*item.value);
    if (item.done)  os << ", done: " << (*item.done ? "true" : "false");
    for (const auto& [key, value] : item.properties) {
        if (!bdsl_valid_key(key)) continue;
        if (key == "children" || key == "label" || key == "desc" || key == "icon" ||
            key == "illus" || key == "time" || key == "value" || key == "done") {
            continue;
        }
        os << ", " << key << ": \"" << bdsl_escape(value) << "\"";
    }
    if (!item.children.empty()) {
        os << ", children: [\n";
        for (const auto& child : item.children) {
            if (!child) continue;
            bdsl_item(os, *child, depth + 1);
            os << ",\n";
        }
        os << std::string(static_cast<std::size_t>(depth + 1) * 2, ' ') << ']';
    }
}

void bdsl_item(std::ostringstream& os, const DataItem& item, int depth) {
    os << std::string(static_cast<std::size_t>(depth) * 2, ' ') << "{ ";
    bdsl_item_fields(os, item, depth);
    os << " }";
}

} // namespace

// BraceDsl 反序列化:把 UnifiedInfographic 写回可被 parse_brace_dsl 重新吃进的文本。
std::string UnifiedParser::format_as_brace_dsl(const UnifiedInfographic& infographic) {
    std::ostringstream os;
    const std::string canonical = canonical_template_name(infographic.template_type);
    const std::string template_name = (infographic.template_type == TemplateType::CustomComposed)
        ? infographic.get_prop("_raw_template", "custom-composed")
        : (canonical.empty() ? template_type_to_string(infographic.template_type) : canonical);
    os << "infographic " << template_name << "\n";
    os << "  data {\n";
    if (infographic.title) os << "    title: \"" << bdsl_escape(*infographic.title) << "\"\n";
    if (infographic.desc)  os << "    desc: \"" << bdsl_escape(*infographic.desc) << "\"\n";
    for (const auto& [key, value] : infographic.properties) {
        if (key == "title" || key == "desc" || key == "items") continue;
        if (key.empty() || key.front() == '_') continue;
        if (!bdsl_valid_key(key)) continue;
        os << "    " << key << ": \"" << bdsl_escape(value) << "\"\n";
    }
    if (!infographic.items.empty()) {
        os << "    items: [\n";
        for (const auto& item : infographic.items) {
            if (!item) continue;
            bdsl_item(os, *item, 3);
            os << ",\n";
        }
        os << "    ]\n";
    }
    os << "  }\n";
    const Theme& theme = infographic.theme;
    if (!theme.palette.empty() || theme.preset || theme.stylize ||
        !theme.custom_properties.empty()) {
        os << "  theme {\n";
        if (theme.preset)  os << "    preset: \"" << bdsl_escape(*theme.preset) << "\"\n";
        if (theme.stylize) os << "    stylize: \"" << bdsl_escape(*theme.stylize) << "\"\n";
        if (!theme.palette.empty()) {
            os << "    palette: [";
            for (std::size_t i = 0; i < theme.palette.size(); ++i) {
                if (i > 0) os << ", ";
                os << '"' << bdsl_escape(theme.palette[i]) << '"';
            }
            os << "]\n";
        }
        for (const auto& [key, value] : theme.custom_properties) {
            if (!bdsl_valid_key(key)) continue;
            os << "    " << key << ": \"" << bdsl_escape(value) << "\"\n";
        }
        os << "  }\n";
    }
    return os.str();
}

} // namespace flex::modules::infographic
