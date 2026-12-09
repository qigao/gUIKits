#pragma once

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <stdexcept>

#include <tinytest.hpp>

namespace test {

class TempDirectory {
public:
	explicit TempDirectory(const char *prefix) : name(tt_make_temp_dir(prefix), std::free)
	{
		if (!name)
			throw std::runtime_error("Could not create a temporary test directory");
	}

	~TempDirectory() { tt_remove_tree(name.get()); }

	std::filesystem::path path() const { return name.get(); }

private:
	std::unique_ptr<char, decltype(&std::free)> name;
};

} // namespace test
