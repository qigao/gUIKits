#include "lsp/types.h"
#include <lsp/json/json.h>
#include <lsp/serialization.h>

#include <tinytest.hpp>


spec("LSP definition result")
{
	it("Definition result accepts an array of normal Locations")
	{
		auto payload = lsp::json::parse(R"([
	        {
	            "uri": "file:///tmp/example.cpp",
	            "range": {
	                "start": { "line": 3, "character": 5 },
	                "end": { "line": 3, "character": 8 }
	            }
	        }
	    ])");

		lsp::TextDocument_DefinitionResult result;
		lsp::fromJson(std::move(payload), result);

		check_false(result.isNull());
		check(std::holds_alternative<lsp::Definition>(result.value()));
		const auto &definition = std::get<lsp::Definition>(result.value());
		check(std::holds_alternative<lsp::Array<lsp::Location>>(definition));
		const auto &locations = std::get<lsp::Array<lsp::Location>>(definition);
		check_size(locations, 1);
		check_equal(locations.front().range.start.line, 3);
	}
}
