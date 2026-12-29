#pragma once

#include <gUIkits/export.h>

#include "gUIkits/application_command.h"
#include "gUIkits/application_service.h"
#include "gUIkits/service_registry.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace gUIkits {

enum class ApplicationServiceRequestState {
  Accepting,
  Closed,
};

struct ApplicationServiceControlResult {
  std::size_t cancelled = 0;
  ApplicationServiceError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

/// Owner-thread read-only breakdown of trusted component-origin leases.
/// Inspecting never cancels or frees a request or its host work.
struct ApplicationServiceScopeLeases {
  std::size_t reserved = 0;
  std::size_t published = 0;
  std::size_t in_flight = 0;
  bool quiesced = false;
  ApplicationServiceError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
  std::size_t total() const noexcept { return reserved + published + in_flight; }
};

/// Quiesces exactly one trusted compiled-handler scope within this queue
/// generation. Published, unsubmitted commands are cancelled; in-flight host
/// commands remain owned until their result arrives, but cannot call script.
/// This is NOT cancellation of a running service endpoint or safe unmount.
struct ApplicationServiceScopeQuiesceResult {
  std::size_t cancelled_published = 0;
  std::size_t suppressed_in_flight = 0;
  ApplicationServiceError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

struct ApplicationServiceRequestQueueCreateResult;
class PreparedApplicationServiceRequests;

/// Owner-thread command queue and pending-token fact source.
class GUIKITS_API ApplicationServiceRequestQueue final : public IApplicationCommandQueue {
public:
  static ApplicationServiceRequestQueueCreateResult
  create(std::uint64_t initial_generation,
         ApplicationServiceRequestLimits limits = {},
         std::shared_ptr<const ApplicationServiceRegistry> registry = {},
         ApplicationCapabilityManifest manifest = {});

  ~ApplicationServiceRequestQueue() override;

  ApplicationServiceRequestQueue(const ApplicationServiceRequestQueue &) = delete;
  ApplicationServiceRequestQueue &operator=(const ApplicationServiceRequestQueue &) = delete;
  ApplicationServiceRequestQueue(ApplicationServiceRequestQueue &&) = delete;
  ApplicationServiceRequestQueue &operator=(ApplicationServiceRequestQueue &&) = delete;

  ApplicationCommandReserveResult reserve(const ApplicationCommandBatch &batch) override;

  ApplicationServiceRequestResult try_receive_request();
  ApplicationServiceResolveResult
  resolve_service(const ApplicationServiceRequest &request) const;
  ApplicationServiceCompletionResult resolve_completion(ApplicationCompletion completion);
  /// Origin-scoped leases are retained through in-flight host execution.
  ApplicationServiceScopeLeases inspect_scope_leases(std::string_view scope) const;
  /// A pending Prepared command reservation for the same scope is a hard
  /// rejection. The staged scope gate and queue edits otherwise publish
  /// without further allocation; unrelated FIFO entries retain their order.
  ApplicationServiceScopeQuiesceResult quiesce_scope_requests(std::string_view scope);
  ApplicationServiceScopeJoinResult join_scoped_resources(
      std::string_view scope, std::chrono::milliseconds timeout) const;

  /// Validates the fallible part before the mailbox generation changes.
  ApplicationServiceControlResult validate_generation_reset(std::uint64_t next_generation) const;
  /// Commits a previously validated reset without allocation or failure.
  void reset_generation(std::uint64_t next_generation) noexcept;
  ApplicationServiceControlResult close();

  std::uint64_t generation() const noexcept;
  std::size_t capacity() const noexcept;
  ApplicationServiceRequestState state() const noexcept;
  ApplicationServiceStatistics statistics() const noexcept;

private:
  using ReservationKey = std::pair<std::size_t, std::uint64_t>;

  struct Impl;
  explicit ApplicationServiceRequestQueue(std::unique_ptr<Impl> impl);

  void publish_reservation(const std::vector<ReservationKey> &reservation) noexcept;
  void discard_reservation(const std::vector<ReservationKey> &reservation) noexcept;

  std::unique_ptr<Impl> impl_;

  friend class PreparedApplicationServiceRequests;
};

struct ApplicationServiceRequestQueueCreateResult {
  std::unique_ptr<ApplicationServiceRequestQueue> queue;
  ApplicationServiceError error;

  explicit operator bool() const noexcept { return queue != nullptr && !static_cast<bool>(error); }
};

} // namespace gUIkits
