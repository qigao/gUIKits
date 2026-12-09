/*
	applyEdits suite: multi-op inserts/deletes and undo invert path.
	Fixtures use LF-joined lines unless noted.
*/
#include "monaco/text_model.h"

#include <tinytest.hpp>

using monaco::editOp;
using monaco::SingleEditOperation;
using monaco::TextModel;

namespace {

void testApplyEditsWithSyncedModels(const std::vector<std::string> &original,
									const std::vector<SingleEditOperation> &edits,
									const std::vector<std::string> &expected)
{
	auto model = TextModel::createFromLines(original);
	model.setEOL("\n");

	const auto inverse = model.applyEdits(edits, true);

	check_equal(model.getLineCount(), static_cast<int>(expected.size()));
	for (size_t i = 0; i < expected.size(); ++i)
		check_equal(model.getLineContent(static_cast<int>(i) + 1), expected[i]);

	// Apply inverse → back to original
	model.applyEdits(inverse, false);
	check_equal(model.getLineCount(), static_cast<int>(original.size()));
	for (size_t i = 0; i < original.size(); ++i)
		check_equal(model.getLineContent(static_cast<int>(i) + 1), original[i]);
}

} // namespace

spec("Editable text model")
{
	it("applyEdits insert empty text")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 1, 1, {""})},
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits insert text without newline 1")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 1, 1, {"foo "})},
			{"foo My First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits insert text without newline 2")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 3, 1, 3, {" foo"})},
			{"My foo First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits insert one newline")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 4, 1, 4, {"", ""})},
			{"My ", "First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits insert text with one newline")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 3, 1, 3, {" new line", "No longer"})},
			{"My new line",
			 "No longer First Line",
			 "\t\tMy Second Line",
			 "    Third Line",
			 "",
			 "1"});
	}

	it("applyEdits insert text with two newlines")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 3, 1, 3, {" new line", "One more line in the middle", "No longer"})},
			{"My new line",
			 "One more line in the middle",
			 "No longer First Line",
			 "\t\tMy Second Line",
			 "    Third Line",
			 "",
			 "1"});
	}

	it("applyEdits insert text with many newlines")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 3, 1, 3, {"", "", "", "", ""})},
			{"My", "", "", "", " First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits delete text from one line")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 1, 2, {""})},
			{"y First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits delete text from one line 2")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 1, 3, {"a"})},
			{"a First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits delete all text from a line")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 1, 14, {""})},
			{"", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits delete text from two lines")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 4, 2, 6, {""})},
			{"My Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits delete text from many lines")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 4, 3, 5, {""})},
			{"My Third Line", "", "1"});
	}

	it("applyEdits delete everything")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 5, 2, {""})},
			{""});
	}

	it("applyEdits two unrelated edits")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "123"},
			{editOp(2, 1, 2, 3, {"\t"}), editOp(3, 1, 3, 5, {""})},
			{"My First Line", "\tMy Second Line", "Third Line", "", "123"});
	}

	it("applyEdits two edits on one line")
	{
		testApplyEditsWithSyncedModels({"\t\tfirst\t    ",
										"\t\tsecond line",
										"\tthird line",
										"fourth line",
										"\t\t<!@#fifth#@!>\t\t"},
									   {editOp(5, 3, 5, 7, {""}), editOp(5, 12, 5, 16, {""})},
									   {"\t\tfirst\t    ",
										"\t\tsecond line",
										"\tthird line",
										"fourth line",
										"\t\tfifth\t\t"});
	}

	it("applyEdits Bug 19872 Undo is funky")
	{
		testApplyEditsWithSyncedModels({"something", " A", "", " B", "something else"},
									   {editOp(2, 1, 2, 2, {""}), editOp(3, 1, 4, 2, {""})},
									   {"something", "A", "B", "something else"});
	}

	it("applyEdits Bug 19872 Undo is funky (2)")
	{
		testApplyEditsWithSyncedModels(
			{"something", "A", "B", "something else"},
			{editOp(2, 1, 2, 1, {" "}), editOp(3, 1, 3, 1, {"", " "})},
			{"something", " A", "", " B", "something else"});
	}

	it("applyEdits last op is no-op")
	{
		testApplyEditsWithSyncedModels(
			{"My First Line", "\t\tMy Second Line", "    Third Line", "", "1"},
			{editOp(1, 1, 1, 2, {""}), editOp(4, 1, 4, 1, {""})},
			{"y First Line", "\t\tMy Second Line", "    Third Line", "", "1"});
	}

	it("applyEdits many edits")
	{
		// Edits use original coordinates; apply bottom-up for non-overlapping ops.
		testApplyEditsWithSyncedModels({"{\"x\" : 1}"},
									   {editOp(1, 2, 1, 2, {"", "  "}),
										editOp(1, 5, 1, 6, {""}),
										editOp(1, 9, 1, 9, {"", ""})},
									   {"{", "  \"x\": 1", "}"});
	}

	it("applyEdits many edits reversed")
	{
		testApplyEditsWithSyncedModels(
			{"{", "  \"x\": 1", "}"},
			{editOp(1, 2, 2, 3, {""}), editOp(2, 6, 2, 6, {" "}), editOp(2, 9, 3, 1, {""})},
			{"{\"x\" : 1}"});
	}

	it("applyEdits high-low surrogates / multi-byte UTF-8 1")
	{
		// Insert before emoji: column 2 is the start of the multi-byte sequence.
		testApplyEditsWithSyncedModels({"📚some", "very nice", "text"},
									   {editOp(1, 2, 1, 2, {"a"})},
									   {"a📚some", "very nice", "text"});
	}

	it("applyEdits high-low surrogates / multi-byte UTF-8 2")
	{
		// Replace whole emoji at line start: UTF-8 cols 1..5 (4-byte emoji, col 5 = 's').
		// editOp(1,1,1,3) replaces the first multi-byte character.
		testApplyEditsWithSyncedModels({"📚some", "very nice", "text"},
									   {editOp(1, 1, 1, 5, {"a"})},
									   {"asome", "very nice", "text"});
	}

	it("applyEdits issue #47733 Undo mangles unicode")
	{
		testApplyEditsWithSyncedModels({"'👁'"}, {editOp(1, 1, 1, 1, {"a"})}, {"a'👁'"});
	}
}
