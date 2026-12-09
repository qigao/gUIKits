#include "views/hover_markdown.h"

#include <tinytest.hpp>

spec("Hover markdown")
{
	it("ParseHoverMarkdown splits fenced code from prose")
	{
		const std::string src = "hello `int`\n```cpp\nint x;\n```\nworld";
		const auto blocks = ParseHoverMarkdown(src);
		check_greater_equal(blocks.size(), 2);
		bool sawCode = false;
		bool sawProse = false;
		for (const auto &b : blocks)
		{
			if (b.code)
			{
				sawCode = true;
				check_equal(b.language, "cpp");
				check_not_equal(b.text.find("int x;"), std::string::npos);
			} else if (b.text.find("hello") != std::string::npos)
				sawProse = true;
		}
		check(sawCode);
		check(sawProse);
	}

	it("ParseHoverMarkdown treats --- as a rule")
	{
		const auto blocks = ParseHoverMarkdown("a\n---\nb");
		check_size(blocks, 3);
		check_equal(blocks[1].text, "---");
		check_false(blocks[1].code);
	}

	it("ParseHoverMarkdown trims fence-adjacent blank lines but keeps paragraphs")
	{
		const auto blocks = ParseHoverMarkdown(
			"```cpp\nint foo();\n```\n\nFirst paragraph.\n\nSecond paragraph.\n");
		check_size(blocks, 2);
		check(blocks[0].code);
		check_equal(blocks[1].text, "First paragraph.\n\nSecond paragraph.");
	}

	it("SplitHoverLines handles terminators and CR")
	{
		const auto lines = SplitHoverLines("a\r\nb\nc");
		check_size(lines, 3);
		check_equal(lines[0], "a");
		check_equal(lines[1], "b");
		check_equal(lines[2], "c");
		check_size(SplitHoverLines(""), 1);
		check_size(SplitHoverLines("x\n"), 2);
		check_empty(SplitHoverLines("x\n")[1]);
	}
}
