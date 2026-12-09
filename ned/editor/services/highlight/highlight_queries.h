#pragma once

#include <initializer_list>
#include <string_view>

#include <tree_sitter/api.h>

namespace ned::highlight {

struct Query
{
	std::initializer_list<std::string_view> languageIds;
	const TSLanguage *(*language)();
	const char *fileName; // Used for explicit host overrides.
	std::string_view source;
	const Query *inlineQuery = nullptr;
};

extern const std::initializer_list<Query> kQueries;
const Query *findQuery(std::string_view id);

} // namespace ned::highlight
