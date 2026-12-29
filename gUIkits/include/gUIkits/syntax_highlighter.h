/*
 * gUIkits - Syntax Highlighter Interface
 * 
 * Abstract interface for syntax highlighting.
 * Applications register their own implementation. Editor-specific parsing
 * engines, grammar discovery, and plugin loading remain outside gUIkits.
 */

#pragma once

#include <gUIkits/export.h>

#include <string>
#include <string_view>
#include <vector>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace gUIkits {

// Token types for syntax highlighting (One Dark Pro compatible)
enum class HighlightType {
    Plain,          // Default text
    Keyword,        // if, for, while, class, etc.
    Type,           // int, string, bool, etc.
    Function,       // Function names
    Variable,       // Variable names
    String,         // "string literals"
    Number,         // 42, 3.14, 0xFF
    Comment,        // // and /* */
    Preprocessor,   // #include, #define
    Operator,       // +, -, *, /, etc.
    Punctuation,    // (), {}, [], etc.
    Constant,       // true, false, nullptr
    Attribute,      // @decorator, [[attribute]]
    Tag,            // HTML/XML tags
    Property,       // Object properties
    Namespace,      // Namespace names
};

struct HighlightToken {
    HighlightType type;
    size_t start;   // Byte offset in source
    size_t length;  // Byte length
};

// Abstract highlighter interface
class SyntaxHighlighter {
public:
    virtual ~SyntaxHighlighter() = default;
    
    // Tokenize source code and return highlight tokens
    virtual std::vector<HighlightToken> highlight(std::string_view source) = 0;
    
    // Get language name
    virtual const char* language() const = 0;
};

// Factory to create highlighters by language name
class GUIKITS_API HighlighterFactory {
public:
    static HighlighterFactory& instance();
    
    // Register a highlighter for a language
    void register_highlighter(const std::string& lang, std::unique_ptr<SyntaxHighlighter> highlighter);
    
    // Get a registered highlighter for a language (returns nullptr if absent).
    // Legacy borrowed pointer: do not race get() with replacing the same
    // language in register_highlighter(). Concurrent consumers should acquire
    // a lifetime-owning handle and retain it throughout highlight().
    SyntaxHighlighter* get(const std::string& lang);
    std::shared_ptr<SyntaxHighlighter> acquire(const std::string& lang);

    // Check if a language is supported
    bool supports(const std::string& lang) const;

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<SyntaxHighlighter>> highlighters_;
};

// Map HighlightType to CSS class name
GUIKITS_API const char* highlight_class(HighlightType type);

} // namespace gUIkits
