#include "lsp/lsp_request.h"

#include <string>
#include <vector>

#include <tinytest.hpp>

// LSPRequestState is the seam between the UI thread and LSP response
// callbacks (goto results, hover text). These tests pin the contract that
// the old ad-hoc pending/requestId code got wrong.
spec("LSP request state")
{
	it("LSPRequestState empty result clears pending")
	{
		LSPRequestState<std::vector<int>> state;
		const auto t = state.begin();
		check(state.isPending());
		check_false(state.snapshot().has_value());

		state.deliver(t, std::vector<int>{}); // "no definitions found" is an answer
		check_false(state.isPending());
		check(state.snapshot().has_value());
		check(state.snapshot()->empty());
	}

	it("LSPRequestState drops stale deliveries")
	{
		LSPRequestState<std::string> state;
		const auto first = state.begin();
		const auto second = state.begin(); // supersede before the first replies

		state.deliver(first, std::string("stale"));
		check(state.isPending()); // stale reply must not clear pending

		state.deliver(second, std::string("fresh"));
		check_false(state.isPending());
		check_equal(*state.snapshot(), "fresh");
	}

	it("LSPRequestState cancel invalidates in-flight replies")
	{
		LSPRequestState<std::string> state;
		const auto t = state.begin();
		state.cancel();
		check_false(state.isPending());
		check_false(state.snapshot().has_value());

		state.deliver(t, std::string("late"));
		check_false(state.snapshot().has_value()); // dropped, not resurrected
	}
}
