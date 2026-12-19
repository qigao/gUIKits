#include "brace_parse_context.h"
#include "infographic_grammar.h"

#include <cstdlib>
#include <string>

namespace flex::modules::infographic::detail {

namespace {

int utf8_codepoint_column(const unsigned char* line_start, const unsigned char* tok) noexcept {
    int col = 1;
    for (const unsigned char* p = line_start; p < tok; ++p) {
        if ((*p & 0xC0U) != 0x80U) ++col;
    }
    return col;
}

bool unescape_quoted_string(const unsigned char* begin, const unsigned char* end,
                            std::string& out, std::string& err)
{
    out.clear();
    out.reserve(static_cast<std::size_t>(end - begin));
    for (const unsigned char* p = begin; p < end; ++p) {
        if (*p != '\\') {
            out.push_back(static_cast<char>(*p));
            continue;
        }
        if (++p >= end) {
            err = "Unterminated escape sequence in string literal";
            return false;
        }
        switch (*p) {
            case '"':  out.push_back('"');  break;
            case '\\': out.push_back('\\'); break;
            case '/':  out.push_back('/');  break;
            case 'n':  out.push_back('\n'); break;
            case 'r':  out.push_back('\r'); break;
            case 't':  out.push_back('\t'); break;
            default:   out.push_back(static_cast<char>(*p)); break;
        }
    }
    return true;
}

} // namespace

bool lex_and_parse_brace_dsl(
    const std::string& null_terminated_src,
    BraceParseContext& ctx,
    void* (*alloc_parser)(void* (*)(std::size_t)),
    void (*step_parser)(void*, int, TokenSpan, BraceParseContext*),
    void (*free_parser)(void*, void (*)(void*)))
{
    const auto* base = reinterpret_cast<const unsigned char*>(null_terminated_src.c_str());
    const unsigned char* cur = base;
    const unsigned char* lim = base + null_terminated_src.size();
    const unsigned char* mar = cur;
    const unsigned char* line_start = base;
    int line = 1;

    void* lemon = alloc_parser(std::malloc);
    auto emit = [&](int token_id, TokenSpan span) {
        step_parser(lemon, token_id, span, &ctx);
    };

    while (!ctx.has_error()) {
        const unsigned char* tok = cur;
        const int col = utf8_codepoint_column(line_start, tok);

        /*!re2c
            re2c:yyfill:enable = 0;
            re2c:define:YYCTYPE = "unsigned char";
            re2c:define:YYCURSOR = cur;
            re2c:define:YYMARKER = mar;

            ws      = [ \t\v\f]+;
            nl      = "\r\n" | "\n" | "\r";
            digit   = [0-9];
            hex     = [0-9a-fA-F];
            ident   = [a-zA-Z_][a-zA-Z0-9_-]*;
            number  = "-"? digit+ ("." digit+)? ([eE] [+-]? digit+)?;

            "\x00" {
                if (tok >= lim) break;
                ctx.report_error(line, col, "Unexpected null byte in infographic input");
                break;
            }

            ws { continue; }
            nl { ++line; line_start = cur; continue; }

            "//" [^\r\n\x00]* { continue; }

            "/*" {
                bool closed = false;
                while (cur < lim) {
                    if (cur[0] == '*' && cur + 1 < lim && cur[1] == '/') {
                        cur += 2;
                        closed = true;
                        break;
                    }
                    if (*cur == '\r') {
                        ++cur;
                        if (cur < lim && *cur == '\n') ++cur;
                        ++line;
                        line_start = cur;
                    } else if (*cur == '\n') {
                        ++cur;
                        ++line;
                        line_start = cur;
                    } else {
                        ++cur;
                    }
                }
                if (!closed) {
                    ctx.report_error(line, col, "Unterminated block comment '/*'");
                    break;
                }
                continue;
            }

            "{" { emit(BTOK_LBRACE,   TokenSpan{0, 0.0, line, col, false}); continue; }
            "}" { emit(BTOK_RBRACE,   TokenSpan{0, 0.0, line, col, false}); continue; }
            "[" { emit(BTOK_LBRACKET, TokenSpan{0, 0.0, line, col, false}); continue; }
            "]" { emit(BTOK_RBRACKET, TokenSpan{0, 0.0, line, col, false}); continue; }
            ":" { emit(BTOK_COLON,    TokenSpan{0, 0.0, line, col, false}); continue; }
            "," { emit(BTOK_COMMA,    TokenSpan{0, 0.0, line, col, false}); continue; }

            "true"  { emit(BTOK_BOOL, TokenSpan{0, 0.0, line, col, true});  continue; }
            "false" { emit(BTOK_BOOL, TokenSpan{0, 0.0, line, col, false}); continue; }

            "#" hex+ {
                const std::size_t hex_digits = static_cast<std::size_t>(cur - tok) - 1U;
                if (hex_digits != 3 && hex_digits != 4 && hex_digits != 6 && hex_digits != 8) {
                    ctx.report_error(line, col, "Invalid hex color literal length (expected 3, 4, 6, or 8 hex digits)");
                    break;
                }
                const uint32_t sid = ctx.intern_string(
                    std::string(reinterpret_cast<const char*>(tok), static_cast<std::size_t>(cur - tok)));
                emit(BTOK_COLOR, TokenSpan{sid, 0.0, line, col, false});
                continue;
            }

            number {
                std::string num_txt(reinterpret_cast<const char*>(tok), static_cast<std::size_t>(cur - tok));
                char* end_ptr = nullptr;
                const double val = std::strtod(num_txt.c_str(), &end_ptr);
                emit(BTOK_NUMBER, TokenSpan{0, val, line, col, false});
                continue;
            }

            ident {
                const uint32_t sid = ctx.intern_string(
                    std::string(reinterpret_cast<const char*>(tok), static_cast<std::size_t>(cur - tok)));
                emit(BTOK_IDENT, TokenSpan{sid, 0.0, line, col, false});
                continue;
            }

            "\"" {
                const unsigned char* str_begin = cur;
                bool closed = false;
                while (cur < lim) {
                    if (*cur == '\\') {
                        cur += (cur + 1 < lim) ? 2 : 1;
                        continue;
                    }
                    if (*cur == '"') {
                        closed = true;
                        break;
                    }
                    if (*cur == '\n') {
                        ++line;
                        line_start = cur + 1;
                    }
                    ++cur;
                }
                if (!closed) {
                    ctx.report_error(line, col, "Unterminated string literal");
                    break;
                }
                std::string unescaped, err;
                if (!unescape_quoted_string(str_begin, cur, unescaped, err)) {
                    ctx.report_error(line, col, err);
                    break;
                }
                ++cur;
                const uint32_t sid = ctx.intern_string(std::move(unescaped));
                emit(BTOK_STRING, TokenSpan{sid, 0.0, line, col, false});
                continue;
            }

            * {
                const std::string bad(1, static_cast<char>(*tok));
                ctx.report_error(line, col, "Unexpected character '" + bad + "'");
                break;
            }
        */
    }

    if (!ctx.has_error()) {
        const int eof_col = utf8_codepoint_column(line_start, cur);
        step_parser(lemon, 0, TokenSpan{0, 0.0, line, eof_col, false}, &ctx);
    }

    free_parser(lemon, std::free);
    return !ctx.has_error();
}

} // namespace flex::modules::infographic::detail
