/*
	Native op tests — invert, measure, multi-line insert, offsets.
	Complements the 1-based text-model suites.
*/
#include "editor/editor_operations.h"
#include "editor/editor_state.h"

#include <tinytest.hpp>

spec("Editor operations")
{
	it("EditorOperations insert/delete invert round-trip")
	{
		EditorState state;
		state.setFromString("hello world");
		EditorOperations ops(state);

		TextOp del;
		del.kind = OpKind::Delete;
		del.row = 0;
		del.column = 5;
		del.length = 1;
		const auto r = ops.apply(del);
		check(r.ok);
		check_equal(state.join(), "helloworld");

		const TextOp inv = EditorOperations::invert(del, r.deletedText);
		check(ops.apply(inv).ok);
		check_equal(state.join(), "hello world");
	}

	it("EditorOperations multi-line insert")
	{
		EditorState state;
		state.setFromString("ab");
		state.lineEnding = "\n";
		EditorOperations ops(state);

		TextOp ins;
		ins.kind = OpKind::Insert;
		ins.row = 0;
		ins.column = 1;
		ins.text = "x\ny";
		const auto r = ops.apply(ins);
		check(r.ok);
		check_eq_container(state.lines(), (std::vector<std::string>{"ax", "yb"}));
	}

	it("EditorOperations pending edit records UTF-16 range")
	{
		EditorState state;
		state.setFromString("caf\xC3\xA9 x");
		state.lineEnding = "\n";
		EditorOperations ops(state);

		TextOp ins;
		ins.kind = OpKind::Insert;
		ins.row = 0;
		ins.column = 5; // after é (5 UTF-8 bytes == 4 UTF-16)
		ins.text = "y";
		check(ops.apply(ins).ok);
		check_size(ops.pendingEdits(), 1);
		const PendingEdit &edit = ops.pendingEdits().front();
		check_equal(edit.rangeStartLine, 0);
		check_equal(edit.rangeStartCharacter, 4);
		check_equal(edit.rangeEndLine, 0);
		check_equal(edit.rangeEndCharacter, 4);
		check_equal(edit.op.text, "y");
	}

	it("EditorOperations pending delete spans UTF-16 range")
	{
		EditorState state;
		state.setFromString("hello");
		EditorOperations ops(state);

		TextOp del;
		del.kind = OpKind::Delete;
		del.row = 0;
		del.column = 1;
		del.length = 3;
		check(ops.apply(del).ok);
		check_size(ops.pendingEdits(), 1);
		const PendingEdit &edit = ops.pendingEdits().front();
		check_equal(edit.rangeStartLine, 0);
		check_equal(edit.rangeStartCharacter, 1);
		check_equal(edit.rangeEndLine, 0);
		check_equal(edit.rangeEndCharacter, 4);
	}

	it("EditorState offset/rowCol round-trip")
	{
		EditorState state;
		state.setFromString("aa\nbbb\nc");
		for (size_t off = 0; off <= state.join().size(); ++off)
		{
			int row = 0, col = 0;
			state.rowColFromOffset(off, row, col);
			check((state.offsetFromRowCol(row, col) == off));
		}
	}
}
