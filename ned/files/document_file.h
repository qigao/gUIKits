#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace ned {

inline constexpr std::size_t maximum_document_bytes = 1024 * 1024;

// Reads text in binary mode to preserve the original byte sequence and line endings.
// Binary content is rejected and oversized documents carry the read-only marker.
bool read_document_file(const std::filesystem::path &path, std::string &raw,
						bool *readOnly = nullptr);

} // namespace ned
