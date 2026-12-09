#include "editor/services/highlight/capture_map.h"

#include <tinytest.hpp>

spec("Syntax capture mapping")
{
	it("capturePriority: specific roles beat bare variable")
	{
		check_less(capturePriority("variable"), capturePriority("function"));
		check_less(capturePriority("variable"), capturePriority("type"));
		check_less(capturePriority("variable"), capturePriority("keyword"));
		check_less(capturePriority("property"), capturePriority("function"));
		check_less_equal(capturePriority("function"), capturePriority("function.builtin"));
		check_less(capturePriority("punctuation.bracket"), capturePriority("function"));
	}

	it("themeKeyForCapture hierarchical map")
	{
		check_equal(std::string(themeKeyForCapture("keyword")), "keyword");
		check_equal(std::string(themeKeyForCapture("keyword.import")), "keyword");
		check_equal(std::string(themeKeyForCapture("function")), "function");
		check_equal(std::string(themeKeyForCapture("function.method")), "function");
		check_equal(std::string(themeKeyForCapture("function.method.call")), "function");
		check_equal(std::string(themeKeyForCapture("type.builtin")), "special");
		check_equal(std::string(themeKeyForCapture("string.escape")), "special");
		check_equal(std::string(themeKeyForCapture("comment.documentation")), "comment");
		check_equal(std::string(themeKeyForCapture("variable.parameter")), "parameter");
		check_equal(std::string(themeKeyForCapture("variable.member")), "property");
		check_equal(std::string(themeKeyForCapture("property")), "property");
		check_equal(std::string(themeKeyForCapture("constructor")), "type");
		check_equal(std::string(themeKeyForCapture("constant.builtin")), "special");
		check_greater(capturePriority("function.macro"), capturePriority("keyword.exception"));
		check_equal(std::string(themeKeyForCapture("constant")), "constant");
		check_equal(std::string(themeKeyForCapture("operator")), "operator");
		check_equal(std::string(themeKeyForCapture("punctuation.bracket")), "punctuation");
		check_equal(std::string(themeKeyForCapture("tag")), "type");
		check_equal(std::string(themeKeyForCapture("unknown.capture.xyz")), "text");
		check_equal(std::string(themeKeyForCapture("default")), "text");
	}

	it("themeSlotForKey matches theme JSON keys")
	{
		check(themeSlotForKey("comment") == ThemeSlot::Comment);
		check(themeSlotForKey("keyword") == ThemeSlot::Keyword);
		check(themeSlotForKey("string") == ThemeSlot::String);
		check(themeSlotForKey("function") == ThemeSlot::Function);
		check(themeSlotForKey("operator") == ThemeSlot::Operator);
		check(themeSlotForKey("text") == ThemeSlot::Text);
		check(themeSlotForKey("nope") == ThemeSlot::Text);
		check(themeSlotForCapture("keyword.import") == ThemeSlot::Keyword);
		check(themeSlotForCapture("function.method") == ThemeSlot::Function);
		check(themeSlotForCapture("type.builtin") == ThemeSlot::Special);
		check(themeSlotForCapture("variable.parameter") == ThemeSlot::Parameter);
		check(themeSlotForCapture("unknown.capture.xyz") == ThemeSlot::Text);
	}
}
