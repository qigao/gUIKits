/*
	Load-path tests: fromString / EOL detection / line split.
*/
#include "monaco/text_model.h"

#include <tinytest.hpp>

using monaco::TextModel;

spec("Text model data")
{
	it("TextModelData.fromString — one line text")
	{
		auto m = TextModel::create("Hello world!");
		const std::string eol = m.getEOL();
		check((eol == "\n" || eol == "\r\n")); // platform if no EOL in text
		// No newline → platform EOL from EditorState
		check_eq_container(m.getLinesContent(), std::vector<std::string>{"Hello world!"});
	}

	it("TextModelData.fromString — multiline text")
	{
		// Primary EOL is CRLF when mixed endings include CRLF.
		auto m = TextModel::create("Hello,\r\ndear friend\nHow\rare\r\nyou?");
		check_equal(m.getEOL(), "\r\n");
		check((m.getLinesContent() ==
				std::vector<std::string>{"Hello,", "dear friend", "How", "are", "you?"}));
	}

	it("TextModelData.fromString — Non Basic ASCII 1")
	{
		auto m = TextModel::create("Hello,\nZürich");
		check_equal(m.getEOL(), "\n");
		check_eq_container(m.getLinesContent(), (std::vector<std::string>{"Hello,", "Zürich"}));
	}

	it("TextModelData.fromString — containsRTL 1")
	{
		auto m = TextModel::create("Hello,\nזוהי עובדה מבוססת שדעתו");
		check_equal(m.getEOL(), "\n");
		check_equal(m.getLineCount(), 2);
		check((m.getLineContent(1) == "Hello,"));
		check_equal(m.getLineContent(2), "זוהי עובדה מבוססת שדעתו");
	}

	it("TextModelData.fromString — containsRTL 2")
	{
		auto m = TextModel::create("Hello,\nهناك حقيقة مثبتة منذ زمن طويل");
		check_equal(m.getEOL(), "\n");
		check_equal(m.getLineCount(), 2);
		check((m.getLineContent(1) == "Hello,"));
	}
}
