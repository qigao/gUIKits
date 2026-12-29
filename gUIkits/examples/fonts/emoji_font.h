#pragma once

#include <gUIkits/core/box.h>
#include <gUIkits/text_util.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace example_fonts {

// The bitmap font and the table must come from the same generator run.
// Keep the system font fallback for deployments without the sample assets.
inline bool load_emoji(gUIkits::Box& box, const std::filesystem::path& assets) {
  namespace fs = std::filesystem;
  std::error_code ec;
  try {
    auto path = assets / "studio-emoji.ttf";
    std::ifstream input(assets / "studio-emoji.tsv",std::ios::binary | std::ios::ate);
    if (input && fs::is_regular_file(path, ec)) {
      const auto size = input.tellg();
      if (size > 0 && size <= 1024 * 1024) {
        std::string table(static_cast<std::size_t>(size),'\0');
        if (input.seekg(0).read(table.data(),static_cast<std::streamsize>(size)) &&
            box.register_emoji_font(path.string(),table)) return true;
      }
      std::cerr << "Could not register the bundled emoji sequences\n";
    }
  } catch (const std::runtime_error& error) {
    std::cerr << "Bundled emoji font unavailable: " << error.what() << '\n';
  }
  fs::path fallback;
#ifdef _WIN32
  if (const char* windows = std::getenv("WINDIR")) fallback = fs::path(windows) / "Fonts/seguiemj.ttf";
#elif defined(__APPLE__)
  fallback = "/System/Library/Fonts/Apple Color Emoji.ttc";
#else
  fallback = "/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf";
#endif
  if (fs::is_regular_file(fallback,ec)) {
    try {
      box.register_font(gUIkits::get_emoji_font_name(),fallback.string());
    } catch (const std::runtime_error& error) {
      std::cerr << "System emoji font unavailable: " << error.what() << '\n';
    }
  }
  return false;
}
} // namespace example_fonts
