/*
	Git module tests: GitRepo + line_diff (real git fixture for repo).
*/

#include "editor/editor_state.h"
#include "editor/services/git/git_repo.h"
#include "editor/services/git/line_diff.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <tinytest.hpp>
#include "harness/temp_directory.h"

namespace fs = std::filesystem;

namespace {

bool run(const std::string &cmd) { return std::system(cmd.c_str()) == 0; }

bool makeDirtyRepo(const fs::path &root)
{
	const std::string r = root.string();
	if (!run("git -C \"" + r + "\" init -q"))
		return false;
	if (!run("git -C \"" + r + "\" config user.email \"ned-test@example.com\""))
		return false;
	if (!run("git -C \"" + r + "\" config user.name \"ned-test\""))
		return false;

	{
		std::ofstream out(root / "README");
		out << "line1\n";
	}
	if (!run("git -C \"" + r + "\" add README"))
		return false;
	if (!run("git -C \"" + r + "\" commit -q -m init"))
		return false;

	{
		std::ofstream out(root / "README");
		out << "line1\nline2-modified\n";
	}
	return true;
}

} // namespace

spec("Git integration")
{
	it("GitRepo open fails on non-repo")
	{
		const test::TempDirectory directory("ned-git-");
		GitRepo repo;
		check_false(repo.open(directory.path().string()));
	}

	it("GitRepo modifiedPaths detects dirty worktree")
	{
		const test::TempDirectory directory("ned-git-");
		const auto dir = directory.path();
		check(makeDirtyRepo(dir), "Could not create the Git test repository");

		GitRepo repo;
		check(repo.open(dir.string()));
		check_equal(repo.modifiedPaths().count("README"), 1);

		check(run("git -C \"" + dir.string() + "\" checkout -q -- README"));
		check_equal(repo.modifiedPaths().count("README"), 0);
	}

	it("GitRepo headLines then line_diff sees buffer edits")
	{
		const test::TempDirectory directory("ned-git-");
		const auto dir = directory.path();
		check(makeDirtyRepo(dir), "Could not create the Git test repository");
		check(run("git -C \"" + dir.string() + "\" checkout -q -- README"));

		GitRepo repo;
		check(repo.open(dir.string()));

		std::vector<std::string> head;
		check((repo.headLines("README", head)));
		check_greater_equal(head.size(), 1);

		// Unsaved buffer: second line changed (editor stores lines without terminators).
		std::vector<std::string> buf = head;
		if (buf.size() == 1)
			buf.push_back("unsaved");
		else
			buf[1] = "unsaved";

		const LineDiff d = diffLines(head, buf);
		check_greater(d.additions, 0);
		check_not_empty(d.addedLines);
	}

	it("diffLines pure unit")
	{
		const std::vector<std::string> a{"a", "b", "c"};
		const std::vector<std::string> b{"a", "x", "c"};
		const LineDiff d = diffLines(a, b);
		check_equal(d.additions, 1);
		check_equal(d.deletions, 1);
		check_equal(d.addedLines.count(2), 1);
	}

	it("diffLines single inserted blank marks only that line")
	{
		std::vector<std::string> a;
		for (int i = 0; i < 20; ++i)
			a.push_back("content-" + std::to_string(i));
		std::vector<std::string> b = a;
		b.insert(b.begin() + 5, "");
		const LineDiff d = diffLines(a, b);
		check_equal(d.additions, 1);
		check_equal(d.deletions, 0);
		check_size(d.addedLines, 1);
		check_equal(d.addedLines.count(6), 1); // 1-based index of the blank
	}

	it("diffLines single insert in large file does not mark every later line")
	{
		// Old fallback was index-aligned: after one insert, a[i]!=b[i] for all i
		// past the hole, so the whole suffix lit up in the gutter.
		std::vector<std::string> a;
		a.reserve(3000);
		for (int i = 0; i < 3000; ++i)
			a.push_back("unique-line-body-" + std::to_string(i));
		std::vector<std::string> b = a;
		b.insert(b.begin() + 100, "ONLY-NEW-LINE");
		const LineDiff d = diffLines(a, b);
		check_equal(d.additions, 1);
		check_equal(d.deletions, 0);
		check_size(d.addedLines, 1);
		check_equal(d.addedLines.count(101), 1);
	}
}
