/*
	UTF-8 helper unit tests (EditorUtils) — encode path used by character input.

	Expected sequences use hex escapes only (not u8"…" / source glyphs) so MSVC
	matches clang/gcc even if a TU is compiled without /utf-8.
*/

#include "editor/util/editor_text_utils.h"
#include "editor/util/utf8.h"

#include <string>

#include <tinytest.hpp>

spec("UTF-8 utilities")
{
	it("AppendUtf8Codepoint ASCII")
	{
		std::string out;
		check_equal(EditorUtils::AppendUtf8Codepoint(out, 'A'), 1);
		check_equal(out, "A");
	}

	it("AppendUtf8Codepoint 2-byte (é U+00E9)")
	{
		std::string out;
		check_equal(EditorUtils::AppendUtf8Codepoint(out, 0x00E9), 2);
		// U+00E9 → C3 A9
		check_equal(out, std::string("\xC3\xA9", 2));
	}

	it("AppendUtf8Codepoint 3-byte (€ U+20AC)")
	{
		std::string out;
		check_equal(EditorUtils::AppendUtf8Codepoint(out, 0x20AC), 3);
		// U+20AC → E2 82 AC
		check_equal(out, std::string("\xE2\x82\xAC", 3));
	}

	it("AppendUtf8Codepoint 4-byte emoji")
	{
		std::string out;
		// U+1F4DA 📚 → F0 9F 93 9A
		check_equal(EditorUtils::AppendUtf8Codepoint(out, 0x1F4DA), 4);
		check_equal(out, std::string("\xF0\x9F\x93\x9A", 4));
	}

	it("AppendUtf8Codepoint rejects invalid")
	{
		std::string out;
		check_equal(EditorUtils::AppendUtf8Codepoint(out, 0x110000), 0);
		check_empty(out);
	}

	it("SnapToUtf8CharBoundary mid-sequence")
	{
		// a | F0 9F 93 9A | b
		const std::string s = "a" + std::string("\xF0\x9F\x93\x9A", 4) + "b";
		check_equal(EditorUtils::SnapToUtf8CharBoundary(s, 0), 0);
		check_equal(EditorUtils::SnapToUtf8CharBoundary(s, 1), 1);
		check_equal(EditorUtils::SnapToUtf8CharBoundary(s, 2), 1);
		check_equal(EditorUtils::SnapToUtf8CharBoundary(s, 3), 1);
		check_equal(EditorUtils::SnapToUtf8CharBoundary(s, 4), 1);
		check_equal(EditorUtils::SnapToUtf8CharBoundary(s, 5), 5);
	}

	it("Utf8/Utf16 column conversion ASCII")
	{
		const std::string s = "hello";
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 0), 0);
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 5), 5);
		check_equal(EditorUtils::Utf16ToUtf8ByteOffset(s, 3), 3);
	}

	it("Utf8/Utf16 column conversion BMP")
	{
		// café — é is 2 UTF-8 bytes, 1 UTF-16 unit
		const std::string s = "caf\xC3\xA9";
		check_size(s, 5);
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 3), 3);
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 5), 4);
		check_equal(EditorUtils::Utf16ToUtf8ByteOffset(s, 4), 5);
		check_equal(EditorUtils::Utf16ToUtf8ByteOffset(s, 3), 3);
	}

	it("Utf8/Utf16 column conversion supplementary plane")
	{
		// a + 📚 (U+1F4DA, 4 UTF-8 bytes, 2 UTF-16 units) + b
		const std::string s = "a" + std::string("\xF0\x9F\x93\x9A", 4) + "b";
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 1), 1);
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 5), 3);
		check_equal(EditorUtils::Utf8ByteOffsetToUtf16(s, 6), 4);
		check_equal(EditorUtils::Utf16ToUtf8ByteOffset(s, 1), 1);
		check_equal(EditorUtils::Utf16ToUtf8ByteOffset(s, 3), 5);
		check_equal(EditorUtils::Utf16ToUtf8ByteOffset(s, 4), 6);
	}
}
