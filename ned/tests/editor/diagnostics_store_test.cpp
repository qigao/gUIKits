#include "services/diagnostics/diagnostics_store.h"

#include <tinytest.hpp>

spec("Diagnostics store")
{
	it("LSPDiagnostics replace and query by line")
	{
		LSPDiagnostics store;
		DiagnosticItem err;
		err.startLine = 2;
		err.endLine = 2;
		err.startCharacter = 0;
		err.endCharacter = 4;
		err.severity = 1;
		err.message = "undeclared";
		err.source = "clang";

		DiagnosticItem warn;
		warn.startLine = 2;
		warn.endLine = 3;
		warn.severity = 2;
		warn.message = "unused";

		store.replace("/tmp/a.cpp", {err, warn});
		const auto sev = store.maxSeverityByLine("/tmp/a.cpp", 5);
		check_size(sev, 5);
		check_equal(sev[2], 1);
		check_equal(sev[3], 2);
		check_equal(sev[0], 0);
		check_size(store.forLine("/tmp/a.cpp", 2), 2);

		store.clear("/tmp/a.cpp");
		check_equal(store.maxSeverityByLine("/tmp/a.cpp", 5)[2], 0);
	}

	it("LSPDiagnostics rejects stale versions")
	{
		LSPDiagnostics store;
		DiagnosticItem err;
		err.message = "v2";
		store.replace("/tmp/stale.cpp", {err}, 2);
		check_size(store.forLine("/tmp/stale.cpp", 0), 1);

		DiagnosticItem older;
		older.message = "v1";
		store.replace("/tmp/stale.cpp", {older}, 1); // slow server, older version
		const auto items = store.forLine("/tmp/stale.cpp", 0);
		check_size(items, 1);
		check_equal(items[0].message, "v2");

		DiagnosticItem newer;
		newer.message = "v3";
		store.replace("/tmp/stale.cpp", {newer}, 3);
		check_equal(store.forLine("/tmp/stale.cpp", 0)[0].message, "v3");
	}

	it("LSPDiagnostics version-less publishes do not block updates")
	{
		LSPDiagnostics store;
		DiagnosticItem err;
		err.message = "anon";
		store.replace("/tmp/anon.cpp", {err}); // server omitted version
		check_size(store.forLine("/tmp/anon.cpp", 0), 1);

		DiagnosticItem next;
		next.message = "v1";
		store.replace("/tmp/anon.cpp", {next}, 1);
		check_equal(store.forLine("/tmp/anon.cpp", 0)[0].message, "v1");
	}
}
