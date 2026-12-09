/*
	Text-model query tests: ranges, lengths, value extraction.
*/
#include "monaco/text_model.h"

#include <tinytest.hpp>

using monaco::EndOfLinePreference;
using monaco::Position;
using monaco::Range;
using monaco::TextModel;

spec("Text model")
{
	it("TextModel getValueLengthInRange CRLF")
	{
		auto m = TextModel::create("My First Line\r\nMy Second Line\r\nMy Third Line");
		check_equal(m.getValueLengthInRange(Range(1, 1, 1, 1)), 0);
		check_equal(m.getValueLengthInRange(Range(1, 1, 1, 2)), 1);	// 'M'
		check_equal(m.getValueLengthInRange(Range(1, 2, 1, 3)), 1);	// 'y'
		check_equal(m.getValueLengthInRange(Range(1, 1, 1, 14)), 13); // full first line
		check((m.getValueLengthInRange(Range(1, 1, 2, 1)) ==
				static_cast<int>(std::string("My First Line\r\n").size())));
		check((m.getValueLengthInRange(Range(1, 2, 2, 1)) ==
				static_cast<int>(std::string("y First Line\r\n").size())));
		check((m.getValueLengthInRange(Range(1, 2, 2, 2)) ==
				static_cast<int>(std::string("y First Line\r\nM").size())));
		check((m.getValueLengthInRange(Range(1, 2, 2, 1000)) ==
				static_cast<int>(std::string("y First Line\r\nMy Second Line").size())));
		check((m.getValueLengthInRange(Range(1, 2, 3, 1)) ==
				static_cast<int>(std::string("y First Line\r\nMy Second Line\r\n").size())));
		check((m.getValueLengthInRange(Range(1, 2, 3, 1000)) ==
				static_cast<int>(
					std::string("y First Line\r\nMy Second Line\r\nMy Third Line").size())));
		check((m.getValueLengthInRange(Range(1, 1, 1000, 1000)) ==
				static_cast<int>(
					std::string("My First Line\r\nMy Second Line\r\nMy Third Line").size())));
	}

	it("TextModel getValueLengthInRange LF")
	{
		auto m = TextModel::create("My First Line\nMy Second Line\nMy Third Line");
		check_equal(m.getValueLengthInRange(Range(1, 1, 1, 1)), 0);
		check_equal(m.getValueLengthInRange(Range(1, 1, 1, 2)), 1);
		check_equal(m.getValueLengthInRange(Range(1, 1, 1, 14)), 13);
		check((m.getValueLengthInRange(Range(1, 1, 2, 1)) ==
				static_cast<int>(std::string("My First Line\n").size())));
		check((m.getValueLengthInRange(Range(1, 2, 2, 1)) ==
				static_cast<int>(std::string("y First Line\n").size())));
		check((m.getValueLengthInRange(Range(1, 2, 2, 2)) ==
				static_cast<int>(std::string("y First Line\nM").size())));
		check((m.getValueLengthInRange(Range(1, 1, 1000, 1000)) ==
				static_cast<int>(
					std::string("My First Line\nMy Second Line\nMy Third Line").size())));
	}

	it("TextModel getValueLengthInRange different EOL")
	{
		{
			auto m = TextModel::create("My First Line\r\nMy Second Line\r\nMy Third Line");
			check((m.getValueLengthInRange(Range(1, 1, 2, 1),
											EndOfLinePreference::TextDefined) ==
					static_cast<int>(std::string("My First Line\r\n").size())));
			check((m.getValueLengthInRange(Range(1, 1, 2, 1), EndOfLinePreference::CRLF) ==
					static_cast<int>(std::string("My First Line\r\n").size())));
			check((m.getValueLengthInRange(Range(1, 1, 2, 1), EndOfLinePreference::LF) ==
					static_cast<int>(std::string("My First Line\n").size())));
			check((
				m.getValueLengthInRange(Range(1, 1, 1000, 1000), EndOfLinePreference::LF) ==
				static_cast<int>(
					std::string("My First Line\nMy Second Line\nMy Third Line").size())));
		}
		{
			auto m = TextModel::create("My First Line\nMy Second Line\nMy Third Line");
			check((m.getValueLengthInRange(Range(1, 1, 2, 1),
											EndOfLinePreference::TextDefined) ==
					static_cast<int>(std::string("My First Line\n").size())));
			check((m.getValueLengthInRange(Range(1, 1, 2, 1), EndOfLinePreference::LF) ==
					static_cast<int>(std::string("My First Line\n").size())));
			check((m.getValueLengthInRange(Range(1, 1, 2, 1), EndOfLinePreference::CRLF) ==
					static_cast<int>(std::string("My First Line\r\n").size())));
		}
	}

	it("TextModel validatePosition")
	{
		auto m = TextModel::create("line one\nline two");

		check((m.validatePosition(Position{0, 0}) == Position{1, 1}));
		check((m.validatePosition(Position{0, 1}) == Position{1, 1}));

		check((m.validatePosition(Position{1, 1}) == Position{1, 1}));
		check((m.validatePosition(Position{1, 2}) == Position{1, 2}));
		check((m.validatePosition(Position{1, 30}) == Position{1, 9}));

		check((m.validatePosition(Position{2, 0}) == Position{2, 1}));
		check((m.validatePosition(Position{2, 1}) == Position{2, 1}));
		check((m.validatePosition(Position{2, 2}) == Position{2, 2}));
		check((m.validatePosition(Position{2, 30}) == Position{2, 9}));

		check((m.validatePosition(Position{3, 0}) == Position{2, 9}));
		check((m.validatePosition(Position{3, 1}) == Position{2, 9}));
		check((m.validatePosition(Position{3, 30}) == Position{2, 9}));
		check((m.validatePosition(Position{30, 30}) == Position{2, 9}));
	}

	it("TextModel validatePosition around multi-byte UTF-8 (emoji)")
	{
		// Columns are UTF-8 byte offsets; snap off continuation bytes.
		// "a📚b" = a + 4-byte emoji + b → valid columns 1,2,6,7
		auto m = TextModel::create("a📚b");

		check((m.validatePosition(Position{1, 1}) == Position{1, 1}));
		check((m.validatePosition(Position{1, 2}) == Position{1, 2})); // start of emoji
		// Mid-emoji byte → snap back to emoji start (col 2)
		check((m.validatePosition(Position{1, 3}) == Position{1, 2}));
		check((m.validatePosition(Position{1, 4}) == Position{1, 2}));
		check((m.validatePosition(Position{1, 5}) == Position{1, 2}));
		check((m.validatePosition(Position{1, 6}) == Position{1, 6})); // after emoji
		check((m.validatePosition(Position{1, 7}) == Position{1, 7})); // after 'b'
		check((m.validatePosition(Position{1, 30}) == Position{1, 7}));
	}

	it("TextModel modifyPosition")
	{
		auto m = TextModel::create("line one\nline two");
		check((m.modifyPosition(Position{1, 1}, 0) == Position{1, 1}));
		check((m.modifyPosition(Position{0, 0}, 0) == Position{1, 1}));
		check((m.modifyPosition(Position{30, 1}, 0) == Position{2, 9}));

		check((m.modifyPosition(Position{1, 1}, 17) == Position{2, 9}));
		check((m.modifyPosition(Position{1, 1}, 1) == Position{1, 2}));
		check((m.modifyPosition(Position{1, 1}, 3) == Position{1, 4}));
		check((m.modifyPosition(Position{1, 2}, 10) == Position{2, 3}));
		check((m.modifyPosition(Position{1, 5}, 13) == Position{2, 9}));
		check((m.modifyPosition(Position{1, 2}, 16) == Position{2, 9}));

		check((m.modifyPosition(Position{2, 9}, -17) == Position{1, 1}));
		check((m.modifyPosition(Position{1, 2}, -1) == Position{1, 1}));
		check((m.modifyPosition(Position{1, 4}, -3) == Position{1, 1}));
		check((m.modifyPosition(Position{2, 3}, -10) == Position{1, 2}));
		check((m.modifyPosition(Position{2, 9}, -13) == Position{1, 5}));
		check((m.modifyPosition(Position{2, 9}, -16) == Position{1, 2}));

		check((m.modifyPosition(Position{1, 2}, 17) == Position{2, 9}));
		check((m.modifyPosition(Position{1, 2}, 100) == Position{2, 9}));
		check((m.modifyPosition(Position{1, 2}, -2) == Position{1, 1}));
		check((m.modifyPosition(Position{1, 2}, -100) == Position{1, 1}));
		check((m.modifyPosition(Position{2, 2}, -100) == Position{1, 1}));
		check((m.modifyPosition(Position{2, 9}, -18) == Position{1, 1}));
	}

	it("TextModel getLineFirstNonWhitespaceColumn")
	{
		auto m = TextModel::createFromLines({
			"asd",
			" asd",
			"\tasd",
			"  asd",
			"\t\tasd",
			" ",
			"  ",
			"\t",
			"\t\t",
			"  \tasd",
			"",
			"",
		});

		check_equal(m.getLineFirstNonWhitespaceColumn(1), 1);
		check_equal(m.getLineFirstNonWhitespaceColumn(2), 2);
		check_equal(m.getLineFirstNonWhitespaceColumn(3), 2);
		check_equal(m.getLineFirstNonWhitespaceColumn(4), 3);
		check_equal(m.getLineFirstNonWhitespaceColumn(5), 3);
		check_equal(m.getLineFirstNonWhitespaceColumn(6), 0);
		check_equal(m.getLineFirstNonWhitespaceColumn(7), 0);
		check_equal(m.getLineFirstNonWhitespaceColumn(8), 0);
		check_equal(m.getLineFirstNonWhitespaceColumn(9), 0);
		check_equal(m.getLineFirstNonWhitespaceColumn(10), 4);
		check_equal(m.getLineFirstNonWhitespaceColumn(11), 0);
		check_equal(m.getLineFirstNonWhitespaceColumn(12), 0);
	}

	it("TextModel getLineLastNonWhitespaceColumn")
	{
		auto m = TextModel::createFromLines({
			"asd",
			"asd ",
			"asd\t",
			"asd  ",
			"asd\t\t",
			" ",
			"  ",
			"\t",
			"\t\t",
			"asd  \t",
			"",
			"",
		});

		check_equal(m.getLineLastNonWhitespaceColumn(1), 4);
		check_equal(m.getLineLastNonWhitespaceColumn(2), 4);
		check_equal(m.getLineLastNonWhitespaceColumn(3), 4);
		check_equal(m.getLineLastNonWhitespaceColumn(4), 4);
		check_equal(m.getLineLastNonWhitespaceColumn(5), 4);
		check_equal(m.getLineLastNonWhitespaceColumn(6), 0);
		check_equal(m.getLineLastNonWhitespaceColumn(7), 0);
		check_equal(m.getLineLastNonWhitespaceColumn(8), 0);
		check_equal(m.getLineLastNonWhitespaceColumn(9), 0);
		check_equal(m.getLineLastNonWhitespaceColumn(10), 4);
		check_equal(m.getLineLastNonWhitespaceColumn(11), 0);
		check_equal(m.getLineLastNonWhitespaceColumn(12), 0);
	}

	it("TextModel getValueInRange invalid range (#50471)")
	{
		auto m = TextModel::create("My First Line\r\nMy Second Line\r\nMy Third Line");
		// NaN not representable as int — use extreme/zero as stand-in
		check_equal(m.getValueInRange(Range(1, 1, 1, 3)), "My");
	}

	it("TextModel setValue resets buffer")
	{
		auto m = TextModel::create("hello world!");
		m.setValue("Hello,\nזוהי עובדה מבוססת שדעתו");
		check_equal(m.getLineCount(), 2);
		m.setValue("hello world!");
		check_equal(m.getLineCount(), 1);
		check_equal(m.getValue(), "hello world!");
	}
}
