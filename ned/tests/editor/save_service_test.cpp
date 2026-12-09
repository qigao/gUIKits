/*
	EditorSave unit tests — real disk I/O in a temp directory.
*/

#include "harness/editor_fixture.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#ifdef _WIN32
#include <memory>
#include <windows.h>
#endif

#include <tinytest.hpp>
#include "harness/temp_directory.h"

namespace fs = std::filesystem;
using test::EditorFixture;

namespace {

// Must match FileExplorer::readFileContent notice / EditorSave guard needle.
constexpr const char *kTruncatedMarker = "[File truncated - No Edits - showing first";

std::string readAll(const fs::path &path)
{
	std::ifstream in(path, std::ios::binary);
	std::ostringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

void writeAll(const fs::path &path, const std::string &data)
{
	std::ofstream out(path, std::ios::binary);
	out << data;
}

} // namespace

spec("Editor save service")
{
	it("EditorSave dirty path writes file and clears dirty")
	{
		const test::TempDirectory directory("ned-save-");
		const auto dir = directory.path();
		const fs::path file = dir / "note.txt";
		writeAll(file, "old");

		EditorFixture f;
		f.setDocument("new content");
		f.state.path = file.string();
		f.state.dirty = true;
		f.state.version = 3;

		bool didSave = false;
		f.events.subscribeDidSave([&](const EditorEvents::DidSave &e) {
			didSave = true;
			check(e.path == file.string());
			check_equal(e.version, 3);
		});

		f.save.save();
		check(didSave);
		check_false(f.state.dirty);
		check_equal(readAll(file), "new content");
	}

	it("EditorSave preserves UTF-8 BOM stripped on load")
	{
		const test::TempDirectory directory("ned-save-bom-");
		const auto dir = directory.path();
		const fs::path file = dir / "bom.txt";
		const std::string bom = "\xEF\xBB\xBF";
		writeAll(file, bom + "hello");

		EditorFixture f;
		f.setDocument(bom + "hello");
		check(f.state.utf8Bom);
		check_equal(f.content(), "hello"); // BOM not in buffer
		f.state.path = file.string();
		f.state.dirty = true;

		f.save.save();
		check(readAll(file) == bom + "hello");

		// No BOM on load → no BOM on save
		f.setDocument("plain");
		check_false(f.state.utf8Bom);
		f.state.path = file.string();
		f.state.dirty = true;
		f.save.save();
		check_equal(readAll(file), "plain");
	}

	it("EditorSave creates a new file from multiple chunks")
	{
		const test::TempDirectory directory("ned-save-new-");
		const auto dir = directory.path();
		const fs::path file = dir / "note.txt";
		const std::string contents(128 * 1024 + 1, 'x');
		EditorFixture f;
		f.setDocument(contents);
		f.state.path = file.string();
		f.state.dirty = true;

		f.save.save();
		check_false(f.state.dirty);
		check(readAll(file) == contents);
		check_equal(std::distance(fs::directory_iterator(dir), fs::directory_iterator()), 1);
	}

#ifdef _WIN32
	it("EditorSave retains original and dirty state when replacement is blocked")
	{
		const test::TempDirectory directory("ned-save-locked-");
		const auto dir = directory.path();
		const fs::path file = dir / "note.txt";
		writeAll(file, "original");
		EditorFixture f;
		f.setDocument("edited");
		f.state.path = file.string();
		f.state.dirty = true;
		int saves = 0;
		f.events.subscribeDidSave([&](const EditorEvents::DidSave &) { ++saves; });

		{
			// Allow readers and writers. Deny delete sharing to block atomic replacement.
			const auto handle = CreateFileW(file.c_str(), GENERIC_READ,
				FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
				nullptr);
			check(handle != INVALID_HANDLE_VALUE);
			const std::unique_ptr<void, decltype(&CloseHandle)> openFile(handle, CloseHandle);

			f.save.save();
			check(f.state.dirty);
			check_equal(saves, 0);
			check_equal(readAll(file), "original");
			check_equal(std::distance(fs::directory_iterator(dir), fs::directory_iterator()), 1);
		}

		f.save.save();
		check_false(f.state.dirty);
		check_equal(saves, 1);
		check_equal(readAll(file), "edited");
	}
#else
	it("EditorSave follows a symlink and preserves file permissions")
	{
		const test::TempDirectory directory("ned-save-link-");
		const auto dir = directory.path();
		const fs::path file = dir / "note.txt";
		const fs::path link = dir / "link.txt";
		constexpr auto permissions = fs::perms::owner_read | fs::perms::owner_write;
		writeAll(file, "original");
		fs::permissions(file, permissions);
		fs::create_symlink(file.filename(), link);
		EditorFixture f;
		f.setDocument("edited");
		f.state.path = link.string();
		f.state.dirty = true;

		f.save.save();
		check_false(f.state.dirty);
		check(fs::is_symlink(fs::symlink_status(link)));
		check_equal(readAll(file), "edited");
		check(fs::status(file).permissions() == permissions);
	}
#endif

	it("EditorSave no-op when not dirty")
	{
		const test::TempDirectory directory("ned-save-clean-");
		const auto dir = directory.path();
		const fs::path file = dir / "note.txt";
		writeAll(file, "keep-me");

		EditorFixture f;
		f.setDocument("would-overwrite");
		f.state.path = file.string();
		f.state.dirty = false;

		f.save.save();
		check_equal(readAll(file), "keep-me");
	}

	it("EditorSave no-op when path empty")
	{
		EditorFixture f;
		f.setDocument("x");
		f.state.path.clear();
		f.state.dirty = true;
		f.save.save();
		check(f.state.dirty); // still dirty — nothing to save to
	}

	it("EditorSave refuses truncated buffer (marker guard)")
	{
		const test::TempDirectory directory("ned-save-trunc-");
		const auto dir = directory.path();
		const fs::path file = dir / "big.txt";
		writeAll(file, "ORIGINAL_ON_DISK");

		EditorFixture f;
		// Same shape of notice FileExplorer prepends on open of a large file.
		const std::string notice = std::string("\n\n") + kTruncatedMarker + " 1MB of 5MB]\n";
		f.state.setFromString(notice + "partial body");
		f.state.lineEnding = "\n";
		f.state.path = file.string();
		f.state.dirty = true;

		check_not_equal(f.state.join().find(kTruncatedMarker), std::string::npos);

		f.save.save();
		// Guard must refuse: disk unchanged, still dirty.
		check(f.state.dirty);
		check_equal(readAll(file), "ORIGINAL_ON_DISK");
	}

	it("EditorSave commands.save delegates")
	{
		const test::TempDirectory directory("ned-save-cmd-");
		const auto dir = directory.path();
		const fs::path file = dir / "via-cmd.txt";
		writeAll(file, "");

		EditorFixture f;
		f.setDocument("from-command");
		f.state.path = file.string();
		f.state.dirty = true;
		f.commands.save();
		check_false(f.state.dirty);
		check_equal(readAll(file), "from-command");
	}

	it("EditorSave autosave is idle-debounced")
	{
		const test::TempDirectory directory("ned-save-auto-");
		const auto dir = directory.path();
		const fs::path file = dir / "note.txt";
		writeAll(file, "old");

		EditorFixture f;
		f.setDocument("new");
		f.state.path = file.string();
		f.state.dirty = true;

		int saves = 0;
		f.events.subscribeDidSave([&](const EditorEvents::DidSave &) { ++saves; });

		// Default idle: schedule only — no write yet.
		f.save.onDidEdit();
		f.save.poll();
		check_equal(saves, 0);
		check_equal(readAll(file), "old");

		// Zero idle: poll flushes; explicit save clears pending.
		f.save.setAutosaveIdleMs(0);
		f.save.onDidEdit();
		f.save.poll();
		check_equal(saves, 1);
		check_false(f.state.dirty);
		check_equal(readAll(file), "new");

		f.state.setFromString("again");
		f.state.dirty = true;
		f.save.onDidEdit();
		f.save.save(); // immediate; cancels schedule
		check_equal(saves, 2);
		f.save.poll();
		check_equal(saves, 2);

		// No path: never schedules.
		f.state.path.clear();
		f.state.dirty = true;
		f.save.onDidEdit();
		f.save.poll();
		check(f.state.dirty);
	}
}
