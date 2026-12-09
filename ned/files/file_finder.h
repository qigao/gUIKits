#pragma once

#include "imgui.h"
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

class FileExplorer;
class Settings;

struct FileEntry
{
	std::string fullPath;
	std::string relativePath;
	std::string relativePathLower; // precomputed for filtering
	std::string filenameLower;	   // for dotfile skip rule
};

// Fuzzy-ish project file picker (Ctrl+P): background scan + filter.
// Opens the selected file only on Enter (no live preview — embed multi-tab
// would otherwise spawn a tab per arrow key).
class FileFinder
{
  public:
	FileExplorer *fileExplorer = nullptr;
	Settings *settings = nullptr;

	bool showFFWindow = false;

	FileFinder();
	~FileFinder();

	void startBackgroundThread();
	void setProjectDirectory(const std::string &directory);
	void toggleWindow();
	void renderWindow();

  private:
	static constexpr size_t INPUT_CAP = 256;
	static constexpr int SCAN_INTERVAL_SEC = 3;

	char searchBuffer[INPUT_CAP] = {};
	std::string previousSearch;

	std::vector<FileEntry> fileList;	 // full project list (worker)
	std::vector<FileEntry> filteredList; // search results (UI thread)
	int selectedIndex = 0;

	// Background scanner
	std::thread workerThread;
	std::mutex scanMutex;
	std::condition_variable scanWake;
	bool stopThread = false;
	std::string projectDirectory;
	std::uint64_t projectRevision = 0;
	std::uint64_t fileListRevision = 0;
	std::uint64_t filteredProjectRevision = 0; // UI thread

	void backgroundRefresh();
	void refreshFileListBackground(const std::string &projectDir, std::uint64_t revision);
	void updateFilteredList(bool force = false);

	void commitSelection(); // Enter: open selected file, close
	void cancelAndClose();	// Esc / click-outside: close without opening

	void renderHeader();
	bool renderSearchInput();
	void renderFileList();

	ImVec4 dimmedBackground() const;
};
