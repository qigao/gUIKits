/*
	TextBuffer / EditorState document storage tests.
	Mutations go through EditorState + EditorOperations (buffer mutators are private).
*/

#include "editor/buffer/text_buffer.h"
#include "editor/editor_operations.h"
#include "editor/editor_state.h"

#include <string>
#include <vector>

#include <tinytest.hpp>

namespace {

void insertAt(EditorState &state, EditorOperations &ops, int row, int col, std::string text)
{
	TextOp op;
	op.kind = OpKind::Insert;
	op.row = row;
	op.column = col;
	op.text = std::move(text);
	check(ops.apply(op).ok);
}

void eraseAt(EditorState &state, EditorOperations &ops, int row, int col, int length)
{
	TextOp op;
	op.kind = OpKind::Delete;
	op.row = row;
	op.column = col;
	op.length = length;
	check(ops.apply(op).ok);
}

} // namespace

spec("Text buffer")
{
	it("TextBuffer empty defaults")
	{
		EditorState state;
		check_equal(state.byteSize(), 0);
		check_equal(state.lineCount(), 1);
		check_empty(state.line(0));
		check_empty(state.join());
		check_equal(state.lineLength(0), 0);
		check_equal(state.offsetFromRowCol(0, 0), 0);
	}

	it("TextBuffer assign single line")
	{
		EditorState state;
		state.setFromString("hello");
		check_equal(state.byteSize(), 5);
		check_equal(state.lineCount(), 1);
		check_equal(state.line(0), "hello");
		check_equal(state.join(), "hello");
		check_equal(state.lineLength(0), 5);
	}

	it("TextBuffer multi-line LF")
	{
		EditorState state;
		state.setFromString("aa\nbbb\nc");
		check_equal(state.lineCount(), 3);
		check_equal(state.line(0), "aa");
		check_equal(state.line(1), "bbb");
		check_equal(state.line(2), "c");
		check_equal(state.join(), "aa\nbbb\nc");
		check_equal(state.lineLength(0), 2);
		check_equal(state.lineLength(1), 3);
		check_equal(state.lineLength(2), 1);
	}

	it("TextBuffer multi-line CRLF")
	{
		EditorState state;
		state.setFromString("aa\r\nbbb\r\nc");
		check_equal(state.lineCount(), 3);
		check_equal(state.line(0), "aa");
		check_equal(state.line(1), "bbb");
		check_equal(state.line(2), "c");
		check_equal(state.join(), "aa\r\nbbb\r\nc");
	}

	it("TextBuffer lineInto reuses buffer and caps bytes")
	{
		EditorState state;
		state.setFromString("hello world\nnext");
		std::string out = "garbage";
		state.lineInto(0, out, 5);
		check_equal(out, "hello");
		state.lineInto(0, out);
		check_equal(out, "hello world");
		state.lineInto(1, out, 2);
		check_equal(out, "ne");
		state.lineInto(0, out, 0);
		check_empty(out);

		state.setFromString("hello\r\nnext");
		state.lineInto(0, out, 5);
		check_equal(out, "hello");
		state.lineInto(0, out);
		check_equal(out, "hello");
	}

	it("TextBuffer large CRLF file keeps line bodies after load")
	{
		// Force multi-leaf rope (kMaxLeafBytes == 128) with many CRLF lines.
		std::string raw;
		std::vector<std::string> expect;
		for (int i = 0; i < 40; ++i)
		{
			const std::string body = "line-" + std::to_string(i) + "-xxxxxxxx";
			expect.push_back(body);
			raw += body;
			raw += "\r\n";
		}
		raw += "tail";
		expect.push_back("tail");

		EditorState state;
		state.setFromString(raw);
		check_equal(state.lineCount(), static_cast<int>(expect.size()));
		for (size_t i = 0; i < expect.size(); ++i)
			check(state.line(static_cast<int>(i)) == expect[i]);
	}

	it("TextBuffer insert newline mid-file preserves later lines")
	{
		std::string raw;
		for (int i = 0; i < 30; ++i)
		{
			raw += "row" + std::to_string(i) + "abcdef";
			raw += (i + 1 < 30) ? "\n" : "";
		}
		// Ensure multi-leaf.
		while (raw.size() < 300)
			raw += "padding-line\n";

		EditorState state;
		EditorOperations ops(state);
		state.setFromString(raw);
		const int linesBefore = state.lineCount();
		check_greater(linesBefore, 5);

		const std::string line3 = state.line(3);
		const std::string line4 = state.line(4);
		const std::string last = state.line(linesBefore - 1);

		// Press Enter at start of line 3 (same as insertNewline at col 0).
		insertAt(state, ops, 3, 0, "\n");
		check(state.lineCount() == linesBefore + 1);
		check_empty(state.line(3));
		check(state.line(4) == line3);
		check(state.line(5) == line4);
		check(state.line(state.lineCount() - 1) == last);
	}

	it("TextBuffer insert CRLF mid large CRLF file preserves later lines")
	{
		std::string raw;
		std::vector<std::string> bodies;
		for (int i = 0; i < 40; ++i)
		{
			bodies.push_back("L" + std::to_string(i) + "-yyyyyyyy");
			raw += bodies.back();
			raw += "\r\n";
		}

		EditorState state;
		EditorOperations ops(state);
		state.setFromString(raw);
		state.lineEnding = "\r\n";
		const int n = state.lineCount();
		check_greater_equal(n, 40);

		const std::string keep = state.line(10);
		insertAt(state, ops, 10, 0, "\r\n");
		check_empty(state.line(10));
		check(state.line(11) == keep);
		// Spot-check a few later lines still match original bodies.
		check(state.line(20) == bodies[static_cast<size_t>(19)]);
	}

	it("TextBuffer trailing newline yields empty last line")
	{
		EditorState state;
		state.setFromString("x\n");
		check_equal(state.lineCount(), 2);
		check_equal(state.line(0), "x");
		check_empty(state.line(1));
	}

	it("TextBuffer offset/rowCol round-trip LF")
	{
		EditorState state;
		state.setFromString("aa\nbbb\nc");
		for (size_t off = 0; off <= state.byteSize(); ++off)
		{
			int row = 0, col = 0;
			state.rowColFromOffset(off, row, col);
			const size_t back = state.offsetFromRowCol(row, col);
			check(back <= state.byteSize());
			int r2 = 0, c2 = 0;
			state.rowColFromOffset(back, r2, c2);
			check(r2 == row);
			check(c2 == col);
		}
	}

	it("TextBuffer offsetFromRowCol known positions")
	{
		EditorState state;
		state.setFromString("aa\nbbb\nc");
		check_equal(state.offsetFromRowCol(0, 0), 0);
		check_equal(state.offsetFromRowCol(0, 2), 2);
		check_equal(state.offsetFromRowCol(1, 0), 3);
		check_equal(state.offsetFromRowCol(1, 3), 6);
		check_equal(state.offsetFromRowCol(2, 0), 7);
		check_equal(state.offsetFromRowCol(2, 1), 8);
	}

	it("TextBuffer insert mid-line via ops")
	{
		EditorState state;
		state.setFromString("hello");
		EditorOperations ops(state);
		insertAt(state, ops, 0, 5, "!");
		check_equal(state.join(), "hello!");
		insertAt(state, ops, 0, 0, "X");
		check_equal(state.join(), "Xhello!");
		insertAt(state, ops, 0, 2, "y");
		check_equal(state.join(), "Xhyello!");
	}

	it("TextBuffer insert multi-line via ops")
	{
		EditorState state;
		state.setFromString("ab");
		state.lineEnding = "\n";
		// setFromString already set LE from content; re-set content with LF
		state.setFromString("ab");
		EditorOperations ops(state);
		insertAt(state, ops, 0, 1, "x\ny");
		check_equal(state.join(), "ax\nyb");
		check_equal(state.lineCount(), 2);
		check_equal(state.line(0), "ax");
		check_equal(state.line(1), "yb");
	}

	it("TextBuffer erase via ops")
	{
		EditorState state;
		state.setFromString("hello world");
		EditorOperations ops(state);
		eraseAt(state, ops, 0, 5, 1);
		check_equal(state.join(), "helloworld");
		eraseAt(state, ops, 0, 0, 5);
		check_equal(state.join(), "world");
		eraseAt(state, ops, 0, 0, static_cast<int>(state.byteSize()));
		check_empty(state.join());
		check_equal(state.lineCount(), 1);
	}

	it("TextBuffer erase across lines")
	{
		EditorState state;
		state.setFromString("aa\nbbb\nc");
		EditorOperations ops(state);
		// Delete "\nbbb\n" from after "aa" → "aac"
		eraseAt(state, ops, 0, 2, 5);
		check_equal(state.join(), "aac");
		check_equal(state.lineCount(), 1);
	}

	it("TextBuffer copyBytes")
	{
		EditorState state;
		state.setFromString("hello world");
		char tmp[6] = {};
		state.copyBytes(6, 5, tmp);
		check_equal(std::string(tmp, 5), "world");
	}

	it("TextBuffer snapshot is stable across later edits")
	{
		EditorState state;
		state.setFromString("hello");
		auto snap = state.snapshot();
		check_equal(snap.str(), "hello");
		check_size(snap, 5);

		EditorOperations ops(state);
		insertAt(state, ops, 0, 5, " world");
		check_equal(state.join(), "hello world");
		check_equal(snap.str(), "hello");
		check_size(snap, 5);
	}

	it("TextBuffer large assign and edit")
	{
		std::string big;
		big.reserve(4000);
		for (int i = 0; i < 100; ++i)
		{
			big += "line ";
			big += std::to_string(i);
			big += '\n';
		}
		EditorState state;
		state.setFromString(big);
		check(state.join() == big);
		check_equal(state.lineCount(), 101);

		EditorOperations ops(state);
		insertAt(state, ops, 0, 0, "HEAD\n");
		check_equal(state.line(0), "HEAD");
		check_equal(state.join().substr(0, 5), "HEAD\n");

		eraseAt(state, ops, 0, 0, 5);
		check(state.join() == big);
	}

	it("TextBuffer many small inserts stay coherent")
	{
		EditorState state;
		EditorOperations ops(state);
		for (int i = 0; i < 200; ++i)
			insertAt(state, ops, 0, static_cast<int>(state.byteSize()), "x");
		check_equal(state.byteSize(), 200);
		check_equal(state.join(), std::string(200, 'x'));
		check_equal(state.lineCount(), 1);
	}

	it("TextBuffer lineStarts and containsByte")
	{
		EditorState state;
		state.setFromString("aa\nbbb\nc");
		std::vector<uint32_t> starts;
		state.lineStarts(starts);
		check_size(starts, 3);
		check_equal(starts[0], 0);
		check_equal(starts[1], 3);
		check_equal(starts[2], 7);
		check_false(state.containsByte('\t'));

		EditorOperations ops(state);
		insertAt(state, ops, 0, 1, "\t");
		check(state.containsByte('\t'));

		std::string line;
		state.lineInto(1, line);
		check_equal(line, "bbb");
		state.lineInto(1, line);
		check_equal(line, "bbb");
	}

	it("EditorState setLineEnding rebuilds rope")
	{
		EditorState state;
		state.setFromString("a\nb");
		check_equal(state.lineEnding, "\n");
		state.setLineEnding("\r\n");
		check_equal(state.lineEnding, "\r\n");
		check_equal(state.join(), "a\r\nb");
		check_equal(state.lineCount(), 2);
	}
}
