#pragma once

#include <ir/unified_infographic.h>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <optional>

namespace flex::modules::infographic {

// 语法风味:零分配嗅探后分流到花括号 DSL 或历史缩进语法
enum class SyntaxFlavor : uint8_t {
    AutoDetect = 0,
    BraceDsl,
    LegacyIndent
};

// 解析结果
struct ParseResult {
    std::unique_ptr<UnifiedInfographic> infographic;
    bool success = false;
    std::optional<std::string> error;
    int error_line = 0;
    int error_column = 0;
    SyntaxFlavor detected_flavor = SyntaxFlavor::BraceDsl;
    
    // 便利方法
    bool has_error() const { return !success; }
    std::string get_error() const { return error.value_or("Unknown error"); }
};

// 两种输入语法共用同一份模板与数据模型。
class UnifiedParser {
public:
    // 解析 infographic 文本 (自动嗅探语法风味)
    ParseResult parse(const std::string& text) {
        return parse(std::string_view(text), SyntaxFlavor::AutoDetect);
    }
    ParseResult parse(std::string_view text, SyntaxFlavor flavor);

    static std::string format_as_brace_dsl(const UnifiedInfographic& infographic);

private:
    static SyntaxFlavor sniff_syntax_flavor(std::string_view text) noexcept;
    ParseResult parse_brace_dsl(std::string_view text);
    ParseResult parse_legacy_indent(const std::string& text);

    // 词法分析
    struct Token {
        enum Type {
            INFOGRAPHIC,     // infographic keyword
            TEMPLATE_NAME,   // template name
            DATA,            // data keyword
            THEME,           // theme keyword
            IDENTIFIER,      // field names, values
            STRING,          // quoted strings
            NUMBER,          // numeric values
            BOOLEAN,         // true/false
            SYMBOL,          // special characters like +, %, $, @, etc.
            DASH,            // - for array items
            NEWLINE,         // \n
            END_OF_FILE
        };
        
        Type type;
        std::string value;
        int line = 1;
        int column = 1;
        int indent_level = 0;  // Track indentation for YAML-like parsing
    };
    
    std::vector<Token> tokenize(const std::string& text);
    
    // 语法分析
    class Parser {
    public:
        Parser(const std::vector<Token>& tokens);
        ParseResult parse();
        
    private:
        const std::vector<Token>& tokens_;
        size_t current_ = 0;
        std::unique_ptr<UnifiedInfographic> infographic_;
        
        // 解析方法
        bool parse_infographic();
        bool parse_header();
        bool parse_data_block();
        bool parse_theme_block();
        bool parse_data_field();
        bool parse_items_array();
        bool parse_item();
        std::unique_ptr<DataItem> parse_item_at_indent(int item_indent);
        bool parse_item_field(DataItem& item, int item_indent);
        bool parse_children_array(DataItem& parent, int child_indent);
        bool parse_theme_field();
        bool parse_palette();
        
        // 辅助方法
        const Token& current_token() const;
        bool match(Token::Type type) const;
        bool consume(Token::Type type);
        void advance();
        bool at_end() const;
        
        // 错误处理
        [[noreturn]] void error(const std::string& message);
        
        // 值解析
        std::string parse_string_value();
        double parse_number_value();
        bool parse_boolean_value();
    };
};

} // namespace flex::modules::infographic
