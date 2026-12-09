#include "../../editor/services/highlight/highlight_queries.h"

#include <tinytest.hpp>

spec("Highlight queries")
{
	it("compiles all built-in Tree-sitter queries")
	{
		const auto compile = [](const ned::highlight::Query &entry) {
			info("query: %s", entry.fileName);
			check_false(entry.source.empty());
			auto *language = entry.language();
			check_not_null(language);

			uint32_t errorOffset = 0;
			TSQueryError errorType{};
			TSQuery *query = ts_query_new(
				language, entry.source.data(), entry.source.size(), &errorOffset, &errorType);
			check(query != nullptr, "ts_query_new failed for %s with error %d at byte %u",
				  entry.fileName, static_cast<int>(errorType), errorOffset);
			ts_query_delete(query);
		};
		for (const auto &entry : ned::highlight::kQueries)
		{
			compile(entry);
			if (entry.inlineQuery)
				compile(*entry.inlineQuery);
		}
	}
}
