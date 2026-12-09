#include "generated/tree_sitter/parser.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace {

// Keep this order aligned with the external tokens in grammar.js.
enum Token
{
	Keyword, Constant, Identifier, FunctionName, Number, String, Regex, Comment,
	Operator, Punctuation, Other, BraceOpen, BraceClose, TemplateStart, TemplateEnd,
	TemplateText, InterpolationStart, InterpolationEnd,
};

void advance(TSLexer *lexer) { lexer->advance(lexer, false); }
bool digit(int32_t ch) { return ch >= '0' && ch <= '9'; }
bool letter(int32_t ch)
{
	return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}
bool identifierChar(int32_t ch) { return letter(ch) || digit(ch) || ch == '_'; }
bool newline(int32_t ch) { return ch == '\r' || ch == '\n'; }
bool space(int32_t ch) { return ch == ' ' || ch == '\t' || newline(ch); }
bool oneOf(int32_t ch, std::string_view ascii)
{
	return ch > 0 && ch <= 127 && ascii.find(static_cast<char>(ch)) != std::string_view::npos;
}

struct Scanner
{
	bool regexAllowed = true;

	bool emit(TSLexer *lexer, Token token)
	{
		lexer->mark_end(lexer);
		lexer->result_symbol = token;
		return true;
	}

	bool scan(TSLexer *lexer, const bool *valid)
	{
		if (valid[TemplateText] && !valid[Identifier])
			return templateText(lexer);

		while (space(lexer->lookahead))
			lexer->advance(lexer, true);
		if (lexer->eof(lexer))
			return false;

		const int32_t ch = lexer->lookahead;
		if (letter(ch) || ch == '_')
			return word(lexer);
		if (digit(ch))
			return number(lexer);
		if (ch == '/')
			return slash(lexer);

		advance(lexer);
		regexAllowed = oneOf(ch, "([{,:;?=+-*%^<>!&|");
		if (ch == '"')
			return quotedString(lexer);
		if (ch == '`')
			return emit(lexer, TemplateStart);
		if (ch == '{')
			return emit(lexer, BraceOpen);
		if (ch == '}' && valid[InterpolationEnd])
			return emit(lexer, InterpolationEnd);
		if (ch == '}' && valid[BraceClose])
			return emit(lexer, BraceClose);
		if (oneOf(ch, "+-*%^<>=!?&|"))
			return emit(lexer, Operator);
		if (ch == '.' && lexer->lookahead == '.')
		{
			advance(lexer);
			if (lexer->lookahead == '.')
				advance(lexer);
			return emit(lexer, Operator);
		}
		return emit(lexer, oneOf(ch, "()[]},.:;") ? Punctuation : Other);
	}

	bool word(TSLexer *lexer)
	{
		char buffer[16];
		size_t length = 0;
		while (identifierChar(lexer->lookahead))
		{
			if (length < sizeof(buffer))
				buffer[length++] = static_cast<char>(lexer->lookahead);
			advance(lexer);
		}
		const std::string_view name(buffer, length);
		constexpr std::string_view keywords[] = {
			"abstract", "await", "break", "case", "catch", "class", "const", "constructor",
			"continue", "default", "do", "else", "extends", "final", "for", "function", "if",
			"implements", "in", "instanceof", "interface", "let", "new", "override",
			"private", "protected", "public", "return", "static", "super", "switch",
			"this", "throw", "try", "var", "while",
		};
		const bool logicalOperator = name == "and" || name == "or" || name == "not";
		regexAllowed = logicalOperator || name == "return" || name == "throw" ||
					   name == "case" || name == "else" || name == "do" ||
					   name == "in" || name == "await";
		if (logicalOperator)
			return emit(lexer, Operator);
		if (name == "true" || name == "false" || name == "null")
			return emit(lexer, Constant);
		if (std::binary_search(std::begin(keywords), std::end(keywords), name))
			return emit(lexer, Keyword);

		lexer->mark_end(lexer);
		while (space(lexer->lookahead))
			advance(lexer);
		Token token = lexer->lookahead == '(' ? FunctionName : Identifier;
		if (name == "map" && lexer->lookahead == '{')
			token = Keyword;
		if (name == "async" && takeWord(lexer, "function"))
			token = Keyword;
		lexer->result_symbol = token;
		return true;
	}

	bool takeWord(TSLexer *lexer, std::string_view name)
	{
		for (char ch : name)
		{
			if (lexer->lookahead != ch)
				return false;
			advance(lexer);
		}
		return !identifierChar(lexer->lookahead);
	}

	bool number(TSLexer *lexer)
	{
		regexAllowed = false;
		while (digit(lexer->lookahead))
			advance(lexer);
		lexer->mark_end(lexer);
		if (lexer->lookahead == '.')
		{
			advance(lexer);
			if (!digit(lexer->lookahead))
			{
				lexer->result_symbol = Number;
				return true;
			}
			while (digit(lexer->lookahead))
				advance(lexer);
			lexer->mark_end(lexer);
		}
		if (lexer->lookahead == 'e' || lexer->lookahead == 'E')
		{
			advance(lexer);
			if (lexer->lookahead == '+' || lexer->lookahead == '-')
				advance(lexer);
			if (digit(lexer->lookahead))
			{
				while (digit(lexer->lookahead))
					advance(lexer);
				lexer->mark_end(lexer);
			}
		}
		lexer->result_symbol = Number;
		return true;
	}

	bool quotedString(TSLexer *lexer)
	{
		while (!lexer->eof(lexer))
		{
			const int32_t ch = lexer->lookahead;
			advance(lexer);
			if (ch == '\\' && !lexer->eof(lexer))
				advance(lexer);
			else if (ch == '"')
				break;
		}
		return emit(lexer, String);
	}

	bool templateText(TSLexer *lexer)
	{
		if (lexer->eof(lexer))
			return false;
		if (lexer->lookahead == '`')
		{
			advance(lexer);
			regexAllowed = false;
			return emit(lexer, TemplateEnd);
		}

		bool hasText = false;
		while (!lexer->eof(lexer) && lexer->lookahead != '`')
		{
			const int32_t ch = lexer->lookahead;
			lexer->mark_end(lexer);
			advance(lexer);
			if (ch == '$' && lexer->lookahead == '{')
			{
				if (hasText)
				{
					lexer->result_symbol = TemplateText;
					return true;
				}
				advance(lexer);
				regexAllowed = true;
				return emit(lexer, InterpolationStart);
			}
			if (ch == '\\' && !lexer->eof(lexer))
				advance(lexer);
			hasText = true;
		}
		return emit(lexer, TemplateText);
	}

	bool slash(TSLexer *lexer)
	{
		advance(lexer);
		if (lexer->lookahead == '/')
		{
			while (!lexer->eof(lexer) && !newline(lexer->lookahead))
				advance(lexer);
			return emit(lexer, Comment);
		}
		if (lexer->lookahead == '*')
		{
			advance(lexer);
			while (!lexer->eof(lexer))
			{
				const bool star = lexer->lookahead == '*';
				advance(lexer);
				if (star && lexer->lookahead == '/')
				{
					advance(lexer);
					break;
				}
			}
			return emit(lexer, Comment);
		}
		if (!regexAllowed)
		{
			regexAllowed = true;
			return emit(lexer, Operator);
		}

		bool inClass = false;
		while (!lexer->eof(lexer) && !newline(lexer->lookahead))
		{
			const int32_t ch = lexer->lookahead;
			advance(lexer);
			if (ch == '\\')
			{
				if (!lexer->eof(lexer) && !newline(lexer->lookahead))
					advance(lexer);
			}
			else if (ch == '[')
				inClass = true;
			else if (ch == ']')
				inClass = false;
			else if (ch == '/' && !inClass)
			{
				while (letter(lexer->lookahead))
					advance(lexer);
				break;
			}
		}
		regexAllowed = false;
		return emit(lexer, Regex);
	}
};

} // namespace

extern "C" {

void *tree_sitter_toad_external_scanner_create() { return new Scanner; }

void tree_sitter_toad_external_scanner_destroy(void *payload)
{
	delete static_cast<Scanner *>(payload);
}

unsigned tree_sitter_toad_external_scanner_serialize(void *payload, char *buffer)
{
	buffer[0] = static_cast<Scanner *>(payload)->regexAllowed;
	return 1;
}

void tree_sitter_toad_external_scanner_deserialize(void *payload, const char *buffer, unsigned length)
{
	static_cast<Scanner *>(payload)->regexAllowed = length == 0 || buffer[0] != 0;
}

bool tree_sitter_toad_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid)
{
	return static_cast<Scanner *>(payload)->scan(lexer, valid);
}

} // extern "C"
