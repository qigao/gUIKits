/*
	Command-layer tests: type, delete, indent, undo path.
	Assert buffer text and invertibility after user edits.
*/
#include "harness/editor_fixture.h"

#include <string>

#include <tinytest.hpp>

using test::EditorFixture;

// Explicit UTF-8 bytes (not u8"…" / source glyphs) so MSVC matches other compilers
// even without /utf-8 on this TU.
static const std::string kEAcute("\xC3\xA9", 2);			// U+00E9 é
static const std::string kBookEmoji("\xF0\x9F\x93\x9A", 4); // U+1F4DA 📚

spec("Editor commands")
{
	it("EditorCommands typeText inserts and advances caret")
	{
		EditorFixture f;
		f.setDocument("hello");
		f.setCaret(0, 5);
		f.commands.typeText("!");
		check_equal(f.content(), "hello!");
		check_equal(f.view.row, 0);
		check_equal(f.view.column, 6);
		check(f.state.dirty);
	}

	it("EditorCommands typeText multi-byte UTF-8 (é)")
	{
		EditorFixture f;
		f.setDocument("");
		f.commands.typeText(kEAcute);
		check_equal(f.content(), kEAcute);
		// Column is UTF-8 byte offset.
		check_equal(f.view.column, static_cast<int>(kEAcute.size()));
		check_equal(f.state.line(0), kEAcute);
	}

	it("EditorCommands typeText multi-byte UTF-8 (emoji)")
	{
		EditorFixture f;
		f.setDocument("a");
		f.setCaret(0, 1);
		f.commands.typeText(kBookEmoji);
		f.commands.typeText("b");
		check(f.content() == "a" + kBookEmoji + "b");
		check_equal(f.view.column, static_cast<int>(("a" + kBookEmoji + "b").size()));
	}

	it("EditorCommands typeText replaces selection")
	{
		EditorFixture f;
		f.setDocument("abcdef");
		f.setSelection(0, 1, 0, 4); // "bcd"
		int edits = 0;
		f.events.subscribeDidEdit([&](const EditorEvents::DidEdit &) { ++edits; });
		f.commands.typeText("X");
		check_equal(f.content(), "aXef");
		check_equal(f.view.row, 0);
		check_equal(f.view.column, 2);
		check_false(f.view.hasSelection());
		check_equal(edits, 1); // delete+insert batched into one did-edit
	}

	it("EditorCommands DidEdit carries incremental changes")
	{
		EditorFixture f;
		f.setDocument("hello");
		f.setCaret(0, 5);
		EditorEvents::DidEdit last;
		f.events.subscribeDidEdit([&](const EditorEvents::DidEdit &e) { last = e; });
		f.commands.typeText("!");
		check_size(last.changes, 1);
		check_equal(last.changes[0].startLine, 0);
		check_equal(last.changes[0].startCharacter, 5);
		check_equal(last.changes[0].endLine, 0);
		check_equal(last.changes[0].endCharacter, 5);
		check_equal(last.changes[0].text, "!");
	}

	it("EditorCommands typeText empty is no-op")
	{
		EditorFixture f;
		f.setDocument("x");
		f.setCaret(0, 1);
		const int ver = f.state.version;
		f.commands.typeText("");
		check_equal(f.content(), "x");
		check(f.state.version == ver);
		check_equal(f.view.column, 1);
	}

	it("EditorCommands deleteLeft mid-line")
	{
		EditorFixture f;
		f.setDocument("abcd");
		f.setCaret(0, 3); // before 'd'
		f.commands.deleteLeft();
		check_equal(f.content(), "abd");
		check_equal(f.view.column, 2);
	}

	it("EditorCommands deleteLeft merges lines at column 0")
	{
		EditorFixture f;
		f.setDocument("ab\ncd");
		f.setCaret(1, 0);
		f.commands.deleteLeft();
		check_equal(f.content(), "abcd");
		check_equal(f.view.row, 0);
		check_equal(f.view.column, 2);
	}

	it("EditorCommands deleteLeft removes whole UTF-8 char")
	{
		EditorFixture f;
		f.setDocument("a" + kEAcute + "x");
		// Place caret after é (byte length of "a" + "é").
		f.setCaret(0, static_cast<int>(("a" + kEAcute).size()));
		f.commands.deleteLeft();
		check_equal(f.content(), "ax");
		check_equal(f.view.column, 1);
	}

	it("EditorCommands deleteLeft with selection deletes selection")
	{
		EditorFixture f;
		f.setDocument("hello world");
		f.setSelection(0, 0, 0, 5);
		f.commands.deleteLeft();
		check_equal(f.content(), " world");
		check_equal(f.view.column, 0);
	}

	it("EditorCommands deleteRight mid-line")
	{
		EditorFixture f;
		f.setDocument("abcd");
		f.setCaret(0, 1);
		f.commands.deleteRight();
		check_equal(f.content(), "acd");
		check_equal(f.view.column, 1);
	}

	it("EditorCommands insertNewline copies leading indent")
	{
		EditorFixture f;
		f.setDocument("\tfoo");
		f.setCaret(0, 4); // after "\tfoo"
		f.commands.insertNewline();
		check_equal(f.state.lineCount(), 2);
		check_equal(f.state.line(0), "\tfoo");
		check_equal(f.state.line(1), "\t");
		check_equal(f.view.row, 1);
		check_equal(f.view.column, 1);
	}

	it("EditorCommands indent single line inserts tab at column 0")
	{
		EditorFixture f;
		f.setDocument("foo");
		f.setCaret(0, 2);
		f.commands.indent();
		check_equal(f.content(), "\tfoo");
		// Caret shifts by one tab character.
		check_equal(f.view.column, 3);
	}

	it("EditorCommands indent multi-line selection")
	{
		EditorFixture f;
		f.setDocument("a\nb\nc");
		f.setSelection(0, 0, 1, 1); // lines 0–1
		f.commands.indent();
		check_equal(f.state.line(0), "\ta");
		check_equal(f.state.line(1), "\tb");
		check_equal(f.state.line(2), "c");
	}

	it("EditorCommands outdent removes leading tab")
	{
		EditorFixture f;
		f.setDocument("\tfoo");
		f.setCaret(0, 2);
		f.commands.outdent();
		check_equal(f.content(), "foo");
	}

	it("EditorCommands outdent removes leading four spaces")
	{
		EditorFixture f;
		f.setDocument("    foo");
		f.setCaret(0, 4);
		f.commands.outdent();
		check_equal(f.content(), "foo");
	}

	it("EditorCommands paste inserts clipboard text")
	{
		EditorFixture f;
		f.setDocument("ab");
		f.setCaret(0, 1);
		f.setClip("XY");
		f.commands.paste();
		check_equal(f.content(), "aXYb");
		check_equal(f.view.column, 3);
	}

	it("EditorCommands paste replaces selection")
	{
		EditorFixture f;
		f.setDocument("hello");
		f.setSelection(0, 1, 0, 4); // "ell"
		f.setClip("XX");
		f.commands.paste();
		check_equal(f.content(), "hXXo");
	}

	it("EditorCommands typeText multi-line inserts correctly")
	{
		// Same shape as EditorOperations multi-line insert: one line "ab", splice mid-line.
		EditorFixture f;
		f.setDocument("ab");
		f.state.lineEnding = "\n";
		f.setCaret(0, 1);
		f.commands.typeText("x\ny");
		check_eq_container(f.state.lines(), (std::vector<std::string>{"ax", "yb"}));
	}

	it("EditorCommands paste multi-line LF text")
	{
		EditorFixture f;
		f.setDocument("ab");
		f.state.lineEnding = "\n";
		f.setCaret(0, 1);
		f.setClip("x\ny");
		check_equal(f.getClip(), "x\ny");
		f.commands.paste();
		check_eq_container(f.state.lines(), (std::vector<std::string>{"ax", "yb"}));
	}

	it("EditorOperations normalizeLineEndings CRLF to LF")
	{
		EditorFixture f;
		f.setDocument("a\nb");
		check_equal(f.state.lineEnding, "\n");
		std::string crlf;
		crlf.push_back('x');
		crlf.push_back('\r');
		crlf.push_back('\n');
		crlf.push_back('y');
		check_equal(f.ops.normalizeLineEndings(crlf), "x\ny");
	}

	it("EditorCommands copy writes selection to clipboard")
	{
		EditorFixture f;
		f.setDocument("hello world");
		f.setSelection(0, 0, 0, 5);
		f.commands.copy();
		check_equal(f.getClip(), "hello");
		check_equal(f.content(), "hello world"); // unchanged
	}

	it("EditorCommands cut selection removes and copies")
	{
		EditorFixture f;
		f.setDocument("hello world");
		f.setSelection(0, 0, 0, 5);
		f.commands.cut();
		check_equal(f.getClip(), "hello");
		check_equal(f.content(), " world");
	}

	it("EditorCommands selectAll then deleteSelection")
	{
		EditorFixture f;
		f.setDocument("one\ntwo");
		f.commands.selectAll();
		check(f.view.hasSelection());
		f.commands.deleteSelection();
		// Empty document is one empty line.
		check_equal(f.state.lineCount(), 1);
		check_empty(f.state.line(0));
		check_empty(f.content());
	}

	it("EditorCommands moveLeft/Right update caret")
	{
		EditorFixture f;
		f.setDocument("ab");
		f.setCaret(0, 1);
		f.commands.moveRight(false);
		check_equal(f.view.column, 2);
		f.commands.moveLeft(false);
		check_equal(f.view.column, 1);
	}

	it("EditorCommands moveLeft with select creates selection")
	{
		EditorFixture f;
		f.setDocument("abc");
		f.setCaret(0, 2);
		f.commands.moveLeft(true);
		check(f.view.hasSelection());
		int sr, sc, er, ec;
		f.view.getOrdered(sr, sc, er, ec);
		check_equal(sr, 0);
		check_equal(sc, 1);
		check_equal(er, 0);
		check_equal(ec, 2);
	}
}
