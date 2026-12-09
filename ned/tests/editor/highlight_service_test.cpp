#include "editor/services/highlight/highlight_service.h"
#include "harness/editor_fixture.h"
#include "harness/temp_directory.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <string>
#include <thread>

#include <tinytest.hpp>

namespace {

std::string manyCLines(int n)
{
	std::string s;
	s.reserve(static_cast<size_t>(n) * 24);
	for (int i = 0; i < n; ++i)
	{
		s += "int x";
		s += std::to_string(i);
		s += " = 0;\n";
	}
	return s;
}

bool waitSpans(EditorHighlight &hl, int row, int ms = 3000)
{
	const auto deadline =
		std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
	while (std::chrono::steady_clock::now() < deadline)
	{
		hl.poll();
		if (!hl.spansForLine(row).empty())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	hl.poll();
	return !hl.spansForLine(row).empty();
}

bool hasColor(const LineColorSpans &spans, int start, int end, ThemeSlot slot)
{
	return std::any_of(spans.begin(), spans.end(), [=](const ColorSpan &span) {
		return span.start <= start && span.end >= end && span.slot == slot;
	});
}

} // namespace

spec("Highlight service")
{
	it("colors Markdown blocks and inline markup from the same document")
	{
		const auto spans = TreeSitter::highlightSnippet("markdown",
			"# Title\r\n\r\n"
			"- [x] **done** and *note*\r\n\r\n"
			"[Docs](https://example.org) and `x`\r\n\r\n"
			"```cpp\r\n"
			"int x;\r\n"
			"```\r\n\r\n"
			"> *first\r\n"
			"> second*\r\n\r\n"
			"| Key |\r\n"
			"| --- |\r\n"
			"| *v* |");
		check_equal(spans.size(), 16u);
		check(hasColor(spans[0], 0, 1, ThemeSlot::Punctuation));
		check(hasColor(spans[0], 2, 7, ThemeSlot::Keyword));
		check(hasColor(spans[2], 2, 5, ThemeSlot::Constant));
		check(hasColor(spans[2], 8, 12, ThemeSlot::Constant));
		check(hasColor(spans[2], 20, 24, ThemeSlot::Type));
		check(hasColor(spans[4], 1, 5, ThemeSlot::Function));
		check(hasColor(spans[4], 7, 26, ThemeSlot::String));
		check(hasColor(spans[4], 33, 34, ThemeSlot::String));
		check(hasColor(spans[6], 0, 3, ThemeSlot::Punctuation));
		check(hasColor(spans[6], 3, 6, ThemeSlot::Type));
		check(hasColor(spans[7], 0, 6, ThemeSlot::String));
		check(hasColor(spans[11], 0, 1, ThemeSlot::Punctuation));
		check(hasColor(spans[11], 2, 8, ThemeSlot::Type));
		check(hasColor(spans[15], 3, 4, ThemeSlot::Type));
	}

	it("updates multiline Markdown emphasis after an edit changes its opener")
	{
		test::EditorFixture fx;
		fx.setDocument("# Notes\n\n*first\nsecond*\n", "notes.md");
		fx.state.languageId = EditorState::languageIdFromPath(fx.state.path);
		EditorHighlight hl(fx.state, fx.ops);
		hl.highlightContent();
		check(waitSpans(hl, 3));
		check(hasColor(hl.spansForLine(3), 0, 6, ThemeSlot::Type));

		check(fx.ops.apply({OpKind::Delete, 2, 0, {}, 1}).ok);
		hl.highlightContent();
		check_empty(hl.spansForLine(3));
	}

	it("uses the built-in ToadScript query and keeps a host override separate")
	{
		const test::TempDirectory customQueries("ned-queries-");
		std::ofstream(customQueries.path() / "toad.scm") << "(number) @string\n";

		test::EditorFixture fx;
		fx.setDocument("let x = 1;", "test.toad");
		fx.state.languageId = "toad";

		EditorHighlight builtIn(fx.state, fx.ops);
		builtIn.highlightContent();
		check(waitSpans(builtIn, 0));
		check(hasColor(builtIn.spansForLine(0), 8, 9, ThemeSlot::Number));

		EditorHighlight custom(fx.state, fx.ops, customQueries.path());
		custom.highlightContent();
		check(waitSpans(custom, 0));
		check(hasColor(custom.spansForLine(0), 8, 9, ThemeSlot::String));
	}

	it("colors XML tags, attributes, entities, and CDATA")
	{
		const auto spans = TreeSitter::highlightSnippet("xml",
			"<ui name=\"demo\">\n"
			"  <!-- note -->\n"
			"  <item>&amp;<![CDATA[plain <text>]]></item>\n"
			"</ui>");
		check_equal(spans.size(), 4u);
		check(hasColor(spans[0], 1, 3, ThemeSlot::Type));
		check(hasColor(spans[0], 4, 8, ThemeSlot::Property));
		check(hasColor(spans[0], 9, 15, ThemeSlot::String));
		check(hasColor(spans[1], 2, 15, ThemeSlot::Comment));
		check(hasColor(spans[2], 8, 13, ThemeSlot::Constant));
		check(hasColor(spans[2], 22, 34, ThemeSlot::String));
		check(hasColor(spans[3], 2, 4, ThemeSlot::Type));
	}

	it("colors Tailwind CSS directives and utility names in CSS files")
	{
		const std::string css = "@theme { --color-mint: #98ff98; }\n"
								"@utility tab-4 { tab-size: 4; }\n"
								".btn { @apply font-bold hover:bg-blue-500; }";
		for (const auto *language : {"css", "tailwindcss"})
		{
			const auto spans = TreeSitter::highlightSnippet(language, css);
			check_equal(spans.size(), 3u);
			check(hasColor(spans[0], 0, 6, ThemeSlot::Keyword));
			check(hasColor(spans[1], 9, 14, ThemeSlot::Type));
			check(hasColor(spans[2], 7, 13, ThemeSlot::Keyword));
			check(hasColor(spans[2], 14, 23, ThemeSlot::Type));
			check(hasColor(spans[2], 24, 41, ThemeSlot::Type));
		}
	}

	it("colors ToadScript maps, operators, templates, and comments")
	{
		const std::string source =
			"let x = map{value: 1.5e2}\r\n"
			"return not ready and /ab[\\/]c/i.test(\"ab/c\") / 2\r\n"
			"print(`x=${len(`${x.value}`)}`)\r\n"
			"/* unclosed\r\n"
			"  let inside = \"comment\"";
		const auto spans = TreeSitter::highlightSnippet("toadscript", source);
		check_equal(spans.size(), 5u);
		check(hasColor(spans[0], 0, 3, ThemeSlot::Keyword));
		check(hasColor(spans[0], 8, 11, ThemeSlot::Keyword));
		check(hasColor(spans[0], 19, 24, ThemeSlot::Number));
		check(hasColor(spans[1], 7, 10, ThemeSlot::Operator));
		check(hasColor(spans[1], 17, 20, ThemeSlot::Operator));
		check(hasColor(spans[1], 21, 31, ThemeSlot::String));
		check(hasColor(spans[1], 45, 46, ThemeSlot::Operator));
		check(hasColor(spans[2], 0, 5, ThemeSlot::Function));
		check(hasColor(spans[2], 6, 9, ThemeSlot::String));
		check(hasColor(spans[2], 11, 14, ThemeSlot::Function));
		check(hasColor(spans[3], 0, 11, ThemeSlot::Comment));
		check(hasColor(spans[4], 0, 24, ThemeSlot::Comment));
	}

	it("updates ToadScript regex highlighting when an edit changes its context")
	{
		test::EditorFixture fx;
		fx.setDocument("print(total /abc/i)", "test.toad");
		fx.state.languageId = "toad";
		EditorHighlight hl(fx.state, fx.ops);
		hl.highlightContent();
		check(waitSpans(hl, 0));
		check(hasColor(hl.spansForLine(0), 12, 13, ThemeSlot::Operator));

		check(fx.ops.apply({OpKind::Delete, 0, 6, {}, 5}).ok);
		check(fx.ops.apply({OpKind::Insert, 0, 6, "not", 0}).ok);
		hl.highlightContent();
		check(hasColor(hl.spansForLine(0), 10, 16, ThemeSlot::String));
	}

	it("highlightSnippet colors a C++ signature")
	{
		const auto spans = TreeSitter::highlightSnippet("cpp", "int foo(int x);");
		check_not_empty(spans);
		bool nonText = false;
		for (const auto &line : spans)
		{
			for (const auto &s : line)
			{
				if (s.slot != ThemeSlot::Text)
					nonText = true;
			}
		}
		check(nonText);
	}

	it("full rebuild colors the prime window before poll")
	{
		test::EditorFixture fx;
		fx.setDocument(manyCLines(2000), "test.c");
		fx.state.languageId = "c";

		EditorHighlight hl(fx.state, fx.ops);
		hl.resetForDocument(static_cast<size_t>(fx.state.lineCount()));
		hl.highlightContent();
		// First pass may compile the query on a worker.
		check((waitSpans(hl, 0)));

		hl.resetForDocument(static_cast<size_t>(fx.state.lineCount()));
		hl.highlightContent();

		const int prime = EditorHighlight::kPrimeQueryLines;
		check_not_empty(hl.spansForLine(0));
		check(hl.spansForLine(0)[0].slot == ThemeSlot::Special);
		check_not_empty(hl.spansForLine(prime - 1));
		check_empty(hl.spansForLine(prime));

		check((waitSpans(hl, prime)));
		check_not_empty(hl.spansForLine(prime));
	}

	it("insert at end of a span keeps the slot before recolor")
	{
		test::EditorFixture fx;
		// Big enough that recolor is async — morph must not flash default.
		fx.setDocument("// hi\n" + manyCLines(2000), "test.c");
		fx.state.languageId = "c";

		EditorHighlight hl(fx.state, fx.ops);
		hl.resetForDocument(static_cast<size_t>(fx.state.lineCount()));
		hl.highlightContent();
		check((waitSpans(hl, 0)));

		const auto before = hl.spansForLine(0);
		check_not_empty(before);
		check(before.back().slot == ThemeSlot::Comment);

		const int col = fx.state.lineLength(0);
		check((fx.ops.apply({OpKind::Insert, 0, col, "x", 0}).ok));
		hl.highlightContent();

		const auto after = hl.spansForLine(0);
		check_not_empty(after);
		check(after.back().slot == ThemeSlot::Comment);
		check(after.back().end >= col + 1);
	}

	it("language switch replaces c spans with python spans")
	{
		test::EditorFixture fx;
		fx.setDocument("def foo():\n    return 1\n", "test.py");
		fx.state.languageId = "c";

		EditorHighlight hl(fx.state, fx.ops);
		hl.resetForDocument(static_cast<size_t>(fx.state.lineCount()));
		hl.highlightContent();
		check((waitSpans(hl, 0)));

		fx.state.languageId = "py";
		fx.ops.bumpGeneration();
		hl.highlightContent();

		const auto deadline =
			std::chrono::steady_clock::now() + std::chrono::milliseconds(3000);
		bool sawKeyword = false;
		while (std::chrono::steady_clock::now() < deadline)
		{
			hl.poll();
			for (const ColorSpan &s : hl.spansForLine(0))
			{
				if (s.slot == ThemeSlot::Keyword)
					sawKeyword = true;
			}
			if (sawKeyword)
				break;
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		check(sawKeyword);
	}

	it("empty buffer stays spannless")
	{
		test::EditorFixture fx;
		fx.setDocument("", "empty.c");
		fx.state.languageId = "c";

		EditorHighlight hl(fx.state, fx.ops);
		hl.resetForDocument(static_cast<size_t>(fx.state.lineCount()));
		hl.highlightContent();
		hl.poll();

		check_empty(hl.spansForLine(0));
		check_empty(hl.spansForLine(1));
	}
}
