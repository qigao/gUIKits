/*
	Multi-caret edit + compound undo/redo.
*/

#include "harness/editor_fixture.h"

#include <tinytest.hpp>

using test::EditorFixture;

spec("Multiple carets")
{
	it("Multi-cursor typeText inserts at every caret")
	{
		EditorFixture f;
		f.setDocument("abc\ndef\nghi");
		f.setCarets({{0, 1}, {1, 1}, {2, 1}});
		f.commands.typeText("X");
		check_equal(f.content(), "aXbc\ndXef\ngXhi");
		check_equal(f.view.selectionCount(), 3);
	}

	it("Multi-cursor typeText one undo restores text and carets")
	{
		EditorFixture f;
		f.setDocument("abc\ndef");
		f.setCarets({{0, 1}, {1, 1}}, 0);
		f.commands.typeText("Z");
		check_equal(f.content(), "aZbc\ndZef");
		check_equal(f.view.selectionCount(), 2);

		f.commands.undo();
		check_equal(f.content(), "abc\ndef");
		check_equal(f.view.selectionCount(), 2);
		check_equal(f.view.selections[0].headRow, 0);
		check_equal(f.view.selections[0].headColumn, 1);
		check_equal(f.view.selections[1].headRow, 1);
		check_equal(f.view.selections[1].headColumn, 1);

		f.commands.redo();
		check_equal(f.content(), "aZbc\ndZef");
		check_equal(f.view.selectionCount(), 2);
	}

	it("Multi-cursor same-line inserts shift later carets")
	{
		EditorFixture f;
		f.setDocument("abcdef");
		f.setCarets({{0, 1}, {0, 4}});
		f.commands.typeText("X");
		check_equal(f.content(), "aXbcdXef");
		// Heads after each insert: col 2 and col 6.
		check_equal(f.view.selectionCount(), 2);
		check_equal(f.view.selections[0].headColumn, 2);
		check_equal(f.view.selections[1].headColumn, 6);
	}

	it("Multi-cursor deleteLeft at each caret")
	{
		// "aXbYc" — carets after X (col 2) and after Y (col 4); backspace removes X and Y.
		EditorFixture f;
		f.setDocument("aXbYc");
		f.setCarets({{0, 2}, {0, 4}});
		f.commands.deleteLeft();
		check_equal(f.content(), "abc");
	}

	it("Multi-cursor replace ranges with typeText")
	{
		EditorFixture f;
		f.setDocument("one two three");
		// Select "one" and "three"
		Selection a;
		a.anchorRow = 0;
		a.anchorColumn = 0;
		a.headRow = 0;
		a.headColumn = 3;
		Selection b;
		b.anchorRow = 0;
		b.anchorColumn = 8;
		b.headRow = 0;
		b.headColumn = 13;
		f.view.setSelections({a, b}, 0);
		f.commands.typeText("X");
		check_equal(f.content(), "X two X");

		f.commands.undo();
		check_equal(f.content(), "one two three");
		check_equal(f.view.selectionCount(), 2);
		check(f.view.hasSelection());
	}

	it("Single caret still coalesces adjacent inserts")
	{
		EditorFixture f;
		f.setDocument("");
		f.commands.typeText("a");
		f.commands.typeText("b");
		f.commands.typeText("c");
		check_equal(f.content(), "abc");
		f.commands.undo();
		check_equal(f.content(), "");
	}

	it("Selection replace is one undo group")
	{
		EditorFixture f;
		f.setDocument("abcdef");
		f.setSelection(0, 1, 0, 4); // "bcd"
		f.commands.typeText("Z");
		check_equal(f.content(), "aZef");
		f.commands.undo();
		check_equal(f.content(), "abcdef");
	}

	it("collapseSelection drops secondary carets")
	{
		EditorFixture f;
		f.setDocument("a\nb\nc");
		f.setCarets({{0, 0}, {1, 0}, {2, 0}}, 1);
		check_equal(f.view.selectionCount(), 3);
		f.commands.collapseSelection();
		check_equal(f.view.selectionCount(), 1);
		check_equal(f.view.row, 1);
		check_equal(f.view.column, 0);
	}

	it("Nav moves every caret")
	{
		EditorFixture f;
		f.setDocument("aa\nbb\ncc");
		f.setCarets({{0, 0}, {1, 0}});
		f.commands.moveRight(false);
		check_equal(f.view.selections[0].headColumn, 1);
		check_equal(f.view.selections[1].headColumn, 1);
	}

	it("Plain move does not create a selection")
	{
		EditorFixture f;
		f.setDocument("abcdef");
		f.setCaret(0, 2);
		f.commands.moveRight(false);
		check_false(f.view.hasSelection());
		check(f.view.primary().empty());
		check_equal(f.view.column, 3);
		f.commands.moveLeft(false);
		f.commands.moveDown(false); // still one line — no selection either way
		check_false(f.view.hasSelection());
	}

	it("Shift-move extends selection; plain move clears it")
	{
		EditorFixture f;
		f.setDocument("abcdef");
		f.setCaret(0, 1);
		f.commands.moveRight(true);
		f.commands.moveRight(true);
		check(f.view.hasSelection());
		int sr, sc, er, ec;
		f.view.getOrdered(sr, sc, er, ec);
		check_equal(sc, 1);
		check_equal(ec, 3);

		f.commands.moveRight(false);
		check_false(f.view.hasSelection());
		check_equal(f.view.column, 4);
	}

	it("Multi plain move does not create ranges")
	{
		EditorFixture f;
		f.setDocument("aaa\nbbb");
		f.setCarets({{0, 0}, {1, 0}});
		f.commands.moveRight(false);
		check_false(f.view.hasSelection());
		for (const Selection &s : f.view.selections)
			check(s.empty());
	}

	it("addCursorBelow builds a column of carets")
	{
		EditorFixture f;
		f.setDocument("aaa\nbbb\nccc\nddd");
		f.setCaret(0, 1);
		f.commands.addCursorBelow();
		check_equal(f.view.selectionCount(), 2);
		check_equal(f.view.primary().headRow, 1);
		check_equal(f.view.primary().headColumn, 1);

		f.commands.addCursorBelow();
		check_equal(f.view.selectionCount(), 3);
		check_equal(f.view.primary().headRow, 2);

		// Typing hits every line.
		f.commands.typeText("X");
		check_equal(f.content(), "aXaa\nbXbb\ncXcc\nddd");
	}

	it("addCursorAbove grows column upward; primary follows new caret")
	{
		EditorFixture f;
		f.setDocument("aaa\nbbb\nccc");
		f.setCaret(2, 1);
		f.commands.addCursorAbove();
		check_equal(f.view.selectionCount(), 2);
		check_equal(f.view.primary().headRow, 1);
		f.commands.addCursorAbove();
		check_equal(f.view.selectionCount(), 3);
		check_equal(f.view.primary().headRow, 0);
		// Top edge: no-op.
		f.commands.addCursorAbove();
		check_equal(f.view.selectionCount(), 3);
	}

	it("addCursorBelow no-op when caret already on target line")
	{
		EditorFixture f;
		f.setDocument("aaa\nbbb");
		f.setCarets({{0, 1}, {1, 1}}, 0);
		// Primary on row 0; below would be row 1 which already has a caret.
		f.commands.addCursorBelow();
		check_equal(f.view.selectionCount(), 2);
	}

	it("setSelections from match ranges (find-all spawn shape)")
	{
		EditorFixture f;
		f.setDocument("foo bar foo baz foo");
		// Matches of "foo" at cols 0, 8, 16.
		std::vector<Selection> sels;
		for (int col : {0, 8, 16})
		{
			Selection s;
			s.anchorRow = 0;
			s.anchorColumn = col;
			s.headRow = 0;
			s.headColumn = col + 3;
			sels.push_back(s);
		}
		f.commands.setSelections(std::move(sels), /*primary*/ 1);
		check_equal(f.view.selectionCount(), 3);
		check(f.view.hasSelection());
		check_equal(f.view.primaryIndex, 1);
		check_equal(f.view.primary().anchorColumn, 8);

		f.commands.typeText("X");
		check_equal(f.content(), "X bar X baz X");
		f.commands.undo();
		check_equal(f.content(), "foo bar foo baz foo");
		check_equal(f.view.selectionCount(), 3);
	}
}
