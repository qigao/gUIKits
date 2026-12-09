#include "document_file.h"

#include <algorithm>
#include <fstream>
#include <vector>

namespace ned {
namespace fs = std::filesystem;

bool read_document_file(const fs::path &path, std::string &raw, bool *readOnly)
{
	raw.clear();
	if (readOnly)
		*readOnly = false;
	try
	{
		if (!fs::exists(path) || !fs::is_regular_file(path))
			return false;

		std::error_code ec;
		const uintmax_t fileSize = fs::file_size(path, ec);
		if (ec)
			return false;

		const bool truncated = fileSize > maximum_document_bytes;
		std::ifstream file(path, std::ios::binary);
		if (!file)
			return false;

		const size_t readSize = truncated ? maximum_document_bytes : static_cast<size_t>(fileSize);
		std::vector<char> buffer(readSize);
		file.read(buffer.data(), static_cast<std::streamsize>(readSize));
		if (file.bad())
			return false;

		if (file.gcount() > 0)
			raw.assign(buffer.data(), static_cast<size_t>(file.gcount()));

		const size_t checkSize = std::min(raw.size(), size_t{1024});
		int junk = 0;
		for (size_t i = 0; i < checkSize; ++i)
		{
			const unsigned char c = static_cast<unsigned char>(raw[i]);
			if (c == 0 || (c < 32 && c != '\n' && c != '\r' && c != '\t'))
				++junk;
		}
		if (checkSize > 0 && junk > static_cast<int>(checkSize / 10))
		{
			raw = "Error: File appears to be binary and cannot be displayed.";
			return false;
		}

		if (truncated)
		{
			if (readOnly)
				*readOnly = true;
			const std::string notice = "\n\n[File truncated - No Edits - showing first " +
									   std::to_string(maximum_document_bytes / (1024 * 1024)) +
									   "MB of " +
									   std::to_string(fileSize / (1024 * 1024)) + "MB]\n";
			raw = notice + raw;
		}

		return true;
	} catch (const std::exception &)
	{
		return false;
	}
}

} // namespace ned
