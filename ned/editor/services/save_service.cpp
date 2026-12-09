#include "save_service.h"
#include "../editor_events.h"
#include "../editor_state.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace {
namespace fs = std::filesystem;

// Must match the notice prepended by FileExplorer::readFileContent when truncating.
constexpr const char *kTruncatedMarker = "[File truncated - No Edits - showing first";
constexpr size_t kWriteChunk = 64 * 1024;

struct PendingSave
{
	fs::path directory;
	fs::path file;

	~PendingSave()
	{
		std::error_code ignored;
		if (!file.empty())
			fs::remove(file, ignored);
		if (!directory.empty())
			fs::remove(directory, ignored);
	}
};

bool stageBeside(const fs::path &destination, PendingSave &pending, std::error_code &error)
{
	static std::atomic<std::uint64_t> sequence{0};
	const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
	for (int attempt = 0; attempt < 16; ++attempt)
	{
		const auto id = sequence.fetch_add(1, std::memory_order_relaxed);
		fs::path directory = destination.parent_path() /
			(".ned-save-" + std::to_string(now) + "-" + std::to_string(id));
		// Reserve the staging name atomically so concurrent saves own distinct files.
		if (fs::create_directory(directory, error))
		{
			pending.directory = std::move(directory);
#ifndef _WIN32
			fs::permissions(pending.directory, fs::perms::owner_all, error);
			if (error)
				return false;
#endif
			pending.file = pending.directory / "contents";
			return true;
		}
		if (error && error != std::errc::file_exists)
			return false;
	}
	error = std::make_error_code(std::errc::file_exists);
	return false;
}

bool saveDocument(const EditorState &state, std::error_code &error)
{
	fs::path destination = fs::absolute(fs::u8path(state.path), error);
	if (error)
		return false;

	auto status = fs::symlink_status(destination, error);
	if (error == std::errc::no_such_file_or_directory)
		error.clear();
	if (error)
		return false;
	if (fs::is_symlink(status))
	{
		// Save through an existing link so replacing the file preserves the link.
		destination = fs::canonical(destination, error);
		if (error)
			return false;
		status = fs::status(destination, error);
		if (error)
			return false;
	}
	const bool replacing = fs::exists(status);
	if (replacing)
	{
		if (!fs::is_regular_file(status))
		{
			error = std::make_error_code(std::errc::invalid_argument);
			return false;
		}
#ifdef _WIN32
		constexpr auto writeBits = fs::perms::owner_write | fs::perms::group_write |
			fs::perms::others_write;
		const bool writable = (status.permissions() & writeBits) != fs::perms::none;
#else
		const bool writable = ::access(destination.c_str(), W_OK) == 0;
#endif
		if (!writable)
		{
			error = std::make_error_code(std::errc::permission_denied);
			return false;
		}
	}

	PendingSave pending;
	if (!stageBeside(destination, pending, error))
		return false;

	std::ofstream file(pending.file, std::ios::binary);
	if (state.utf8Bom)
		file << "\xEF\xBB\xBF";

	const size_t total = state.byteSize();
	std::string buf(std::min(kWriteChunk, total), '\0');
	for (size_t off = 0; file && off < total;)
	{
		const size_t n = std::min(kWriteChunk, total - off);
		state.copyBytes(off, n, buf.data());
		file.write(buf.data(), static_cast<std::streamsize>(n));
		off += n;
	}
	file.close();
	if (!file)
	{
		error = std::make_error_code(std::errc::io_error);
		return false;
	}

	if (replacing)
	{
		fs::permissions(pending.file, status.permissions() & fs::perms::all, error);
		if (error)
			return false;
	}
	fs::rename(pending.file, destination, error);
	return !error;
}
} // namespace

void EditorSave::setAutosaveIdleMs(int ms) { autosaveIdleMs = std::max(0, ms); }

void EditorSave::save()
{
	// Explicit or timed flush: drop the schedule either way.
	autosavePending = false;

	if (!state || !events || state->path.empty() || !state->dirty)
		return;

	// Truncated-open marker sits at the file start; check a short prefix only.
	{
		const size_t n = std::min(state->byteSize(), size_t{96});
		std::string prefix(n, '\0');
		if (n > 0)
			state->copyBytes(0, n, prefix.data());
		if (prefix.find(kTruncatedMarker) != std::string::npos)
		{
			std::cerr << "Cannot save truncated file content" << std::endl;
			return;
		}
	}

	std::error_code error;
	if (!saveDocument(*state, error))
	{
		std::cerr << "Unable to save " << state->path << ": " << error.message() << '\n';
		return;
	}

	state->markSaved();
	events->emitDidSave({state->path, state->version});
}

void EditorSave::onDidEdit()
{
	if (!state || state->path.empty() || !state->dirty)
		return;

	autosavePending = true;
	lastEditTime = std::chrono::steady_clock::now();
}

void EditorSave::poll()
{
	if (!autosavePending)
		return;

	if (!state || state->path.empty() || !state->dirty)
	{
		autosavePending = false;
		return;
	}

	const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
							 std::chrono::steady_clock::now() - lastEditTime)
							 .count();
	if (elapsed < autosaveIdleMs)
		return;

	save();
}
