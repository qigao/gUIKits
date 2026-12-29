#include <openui/agent_stream.h>

#include <algorithm>

namespace openui {
namespace {
using Clock = AgentStreamSession::QueryClock;

bool same_query(const OpenUIRequest& a, const OpenUIRequest& b) {
  return a.kind == b.kind && a.name == b.name && a.tool == b.tool &&
         a.arguments == b.arguments && a.dependencies == b.dependencies;
}
} // namespace

void AgentStreamSession::sync_openui_queries(const AgentSnapshot& next) {
  // Reconcile on every publication, not just on polls. A -> B -> A between
  // polls must still retire the first A ticket. Independent reads can finish
  // in either order, even if the first response publishes a new revision.
  std::vector<QuerySlot> slots;
  for (std::size_t i = 0; i < next.requests.size(); ++i) {
    const auto& request = next.requests[i];
    if (request.kind != OpenUIRequest::Kind::Query) continue;
    QuerySlot slot{i, {}};
    for (const auto& previous : queries_) {
      if (!same_query(visible_->requests[previous.index], request)) continue;
      slot.last = previous.last;
      slot.active = previous.active;
      slot.requested = previous.requested;
      break;
    }
    if (next.pending_effect && slot.active) {
      slot.active = 0;
      slot.last.reset();
    }
    slots.push_back(slot);
  }
  queries_.swap(slots);
}

std::optional<Clock::time_point> AgentStreamSession::query_due(const QuerySlot& slot) const {
  if (slot.active || visible_->pending_effect) return {};
  const auto& request = visible_->requests[slot.index];
  if (!slot.requested && request.refresh_seconds == 0 && (slot.last || request.has_result)) return {};
  for (const auto& name : request.dependencies) {
    for (const auto& other : queries_) {
      const auto& dependency = visible_->requests[other.index];
      if (dependency.name == name && (other.active || !dependency.has_result)) return {};
    }
  }
  if (slot.requested || !slot.last) return Clock::time_point::min();
  const auto period = std::chrono::ceil<Clock::duration>(
      std::chrono::duration<double>(request.refresh_seconds));
  if (*slot.last > Clock::time_point::max() - period) return {};
  return *slot.last + period;
}

std::optional<Clock::time_point> AgentStreamSession::next_openui_refresh() const {
  std::optional<Clock::time_point> earliest;
  for (const auto& slot : queries_) {
    auto due = query_due(slot);
    if (due && (!earliest || *due < *earliest)) earliest = due;
  }
  return earliest;
}

std::vector<OpenUIQueryCall> AgentStreamSession::poll_openui_queries(Clock::time_point now) {
  std::vector<OpenUIQueryCall> calls;
  if (evaluating_) return calls;
  // The evaluator emits dependencies before their readers. Mark each due
  // read active immediately so a reader cannot run against its old value.
  for (auto& slot : queries_) {
    auto due = query_due(slot);
    if (!due || now < *due) continue;
    calls.push_back({generation_, next_query_++, visible_->requests[slot.index]});
    slot.active = calls.back().sequence;
    slot.requested = false;
    slot.last = now; // coalesce missed ticks instead of replaying a backlog
  }
  return calls;
}

bool AgentStreamSession::request_openui_refresh(const AgentSnapshot& basis, std::string_view name) {
  if (!editable_openui(basis)) return false;
  for (auto& slot : queries_) {
    if (basis.requests[slot.index].name != name) continue;
    slot.requested = true;
    return true;
  }
  return false;
}

bool AgentStreamSession::complete_openui_query(const OpenUIQueryCall& call,
                                               std::optional<std::string_view> result) {
  if (evaluating_ || call.generation != generation_ || !call.sequence) return false;
  for (auto& slot : queries_) {
    if (slot.active != call.sequence) continue;
    const auto& request = visible_->requests[slot.index];
    if (!same_query(request, call.request)) return false;
    slot.active = 0;
    // The response is consumed even if invalid. Keep the last usable data
    // in that case and let a periodic query try again on its next tick.
    return !result || store_openui_result(request, *result, true);
  }
  return false;
}

void AgentStreamSession::cancel_openui_queries() {
  if (evaluating_) return;
  for (auto& slot : queries_) {
    slot.active = 0;
    slot.last.reset();
    slot.requested = false;
  }
}
} // namespace openui
