#include <gUIkits/application_completion.h>

#include <tinytest.hpp>

#include <atomic>
#include <cstdint>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

struct WakeProbe {
  std::atomic<std::uint64_t> calls{0};
  std::atomic<bool> release{true};
};

void record_wakeup(void *context) noexcept {
  auto &probe = *static_cast<WakeProbe *>(context);
  probe.calls.fetch_add(1, std::memory_order_release);
  while (!probe.release.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
}

gUIkits::ApplicationCompletion completion(
    std::uint64_t id, std::uint64_t generation,
    gUIkits::ApplicationCompletionStatus status = gUIkits::ApplicationCompletionStatus::Succeeded,
    std::string payload = {}) {
  gUIkits::ApplicationCompletion value;
  value.token = {id, generation};
  value.status = status;
  value.payload = std::move(payload);
  if (status == gUIkits::ApplicationCompletionStatus::Failed) {
    value.error_code = "service-failed";
    value.error_message = "service operation failed";
  }
  return value;
}

} // namespace

spec("gUIkits application completion mailbox") {
  it("rejects invalid generation and non-power-of-two capacity") {
    auto invalid_generation = gUIkits::ApplicationCompletionMailbox::create(0);
    check_false(static_cast<bool>(invalid_generation));
    check(invalid_generation.error.code ==
          gUIkits::ApplicationCompletionErrorCode::InvalidGeneration);

    gUIkits::ApplicationCompletionLimits limits;
    limits.capacity = 3;
    auto invalid_capacity = gUIkits::ApplicationCompletionMailbox::create(1, limits);
    check_false(static_cast<bool>(invalid_capacity));
    check(invalid_capacity.error.code == gUIkits::ApplicationCompletionErrorCode::InvalidCapacity);

    limits.capacity = std::uint64_t{1} << 63;
    auto overflowing_capacity = gUIkits::ApplicationCompletionMailbox::create(1, limits);
    check_false(static_cast<bool>(overflowing_capacity));
    check(overflowing_capacity.error.code ==
          gUIkits::ApplicationCompletionErrorCode::InvalidCapacity);

    WakeProbe probe;
    auto invalid_wakeup = gUIkits::ApplicationCompletionMailbox::create(
        1, {}, {nullptr, &probe});
    check_false(static_cast<bool>(invalid_wakeup));
    check(invalid_wakeup.error.code ==
          gUIkits::ApplicationCompletionErrorCode::InvalidWakeup);
  }

  it("notifies only after successful completion publication") {
    WakeProbe probe;
    gUIkits::ApplicationCompletionLimits limits;
    limits.capacity = 1;
    auto created = gUIkits::ApplicationCompletionMailbox::create(
        4, limits, {record_wakeup, &probe});
    check(created);

    check(created.mailbox->try_post(completion(1, 4)));
    check_equal(probe.calls.load(std::memory_order_acquire), std::uint64_t{1});

    auto full = created.mailbox->try_post(completion(2, 4));
    check_false(static_cast<bool>(full));
    check(full.error.code == gUIkits::ApplicationCompletionErrorCode::QueueFull);
    auto invalid = created.mailbox->try_post(completion(0, 4));
    check_false(static_cast<bool>(invalid));
    check_equal(probe.calls.load(std::memory_order_acquire), std::uint64_t{1});

    check(created.mailbox->try_receive());
    auto advanced = created.mailbox->advance_generation(5);
    check(advanced);
    auto stale = created.mailbox->try_post(completion(3, 4));
    check_false(static_cast<bool>(stale));
    check_equal(probe.calls.load(std::memory_order_acquire), std::uint64_t{1});

    check(created.mailbox->try_post(completion(4, 5)));
    check_equal(probe.calls.load(std::memory_order_acquire), std::uint64_t{2});
    check(created.mailbox->close());
    auto closed = created.mailbox->try_post(completion(5, 5));
    check_false(static_cast<bool>(closed));
    check_equal(probe.calls.load(std::memory_order_acquire), std::uint64_t{2});
  }

  it("quiesces an active wakeup callback before close returns") {
    WakeProbe probe;
    probe.release.store(false, std::memory_order_release);
    auto created = gUIkits::ApplicationCompletionMailbox::create(
        6, {}, {record_wakeup, &probe});
    check(created);

    gUIkits::ApplicationCompletionPostResult posted;
    std::thread publisher([&] {
      posted = created.mailbox->try_post(completion(1, 6));
    });
    while (probe.calls.load(std::memory_order_acquire) == 0) {
      std::this_thread::yield();
    }

    std::atomic<bool> close_returned{false};
    std::atomic<bool> observed_closing{false};
    std::atomic<bool> returned_before_release{false};
    std::thread releaser([&] {
      while (created.mailbox->state() !=
             gUIkits::ApplicationCompletionMailboxState::Closing) {
        std::this_thread::yield();
      }
      observed_closing.store(true, std::memory_order_release);
      returned_before_release.store(
          close_returned.load(std::memory_order_acquire),
          std::memory_order_release);
      probe.release.store(true, std::memory_order_release);
    });

    auto closed = created.mailbox->close();
    close_returned.store(true, std::memory_order_release);
    publisher.join();
    releaser.join();

    check(posted);
    check(closed);
    check_true(observed_closing.load(std::memory_order_acquire));
    check_false(returned_before_release.load(std::memory_order_acquire));
    check_equal(closed.cancelled, std::uint64_t{1});
  }

  it("validates token status and owning string budgets before publication") {
    gUIkits::ApplicationCompletionLimits limits;
    limits.capacity = 2;
    limits.max_payload_bytes = 4;
    limits.max_error_code_bytes = 8;
    limits.max_error_message_bytes = 8;
    limits.max_total_string_bytes = 12;
    auto created = gUIkits::ApplicationCompletionMailbox::create(7, limits);
    check(created);

    auto invalid_token = created.mailbox->try_post(completion(0, 7));
    check_false(static_cast<bool>(invalid_token));
    check(invalid_token.error.code == gUIkits::ApplicationCompletionErrorCode::InvalidToken);

    auto invalid_success = completion(1, 7);
    invalid_success.error_code = "failure";
    auto invalid_shape = created.mailbox->try_post(std::move(invalid_success));
    check_false(static_cast<bool>(invalid_shape));
    check(invalid_shape.error.code == gUIkits::ApplicationCompletionErrorCode::InvalidCompletion);

    auto oversized = created.mailbox->try_post(
        completion(2, 7, gUIkits::ApplicationCompletionStatus::Succeeded, "12345"));
    check_false(static_cast<bool>(oversized));
    check(oversized.error.code == gUIkits::ApplicationCompletionErrorCode::StringLimitExceeded);
    check_equal(created.mailbox->statistics().current_depth, std::uint64_t{0});
  }

  it("delivers FIFO records and rejects the entry beyond fixed capacity") {
    gUIkits::ApplicationCompletionLimits limits;
    limits.capacity = 2;
    auto created = gUIkits::ApplicationCompletionMailbox::create(4, limits);
    check(created);

    check(created.mailbox->try_post(
        completion(1, 4, gUIkits::ApplicationCompletionStatus::Succeeded, "one")));
    check(created.mailbox->try_post(
        completion(2, 4, gUIkits::ApplicationCompletionStatus::Succeeded, "two")));
    const auto rejected_source =
        completion(3, 4, gUIkits::ApplicationCompletionStatus::Succeeded, "kept");
    auto full = created.mailbox->try_post(rejected_source);
    check_false(static_cast<bool>(full));
    check(full.error.code == gUIkits::ApplicationCompletionErrorCode::QueueFull);
    check_equal(rejected_source.token.id, std::uint64_t{3});
    check_equal(rejected_source.payload, std::string("kept"));

    auto first = created.mailbox->try_receive();
    check(first.status == gUIkits::ApplicationCompletionReceiveStatus::Ready);
    check(first.completion.has_value());
    check_equal(first.completion->token.id, std::uint64_t{1});
    check_equal(first.completion->payload, std::string("one"));

    auto second = created.mailbox->try_receive();
    check(second.status == gUIkits::ApplicationCompletionReceiveStatus::Ready);
    check(second.completion.has_value());
    check_equal(second.completion->token.id, std::uint64_t{2});

    auto empty = created.mailbox->try_receive();
    check(empty.status == gUIkits::ApplicationCompletionReceiveStatus::Empty);
    check_false(empty.completion.has_value());

    const auto stats = created.mailbox->statistics();
    check_equal(stats.published, std::uint64_t{2});
    check_equal(stats.consumed, std::uint64_t{2});
    check_equal(stats.queue_full, std::uint64_t{1});
    check_equal(stats.peak_depth, std::uint64_t{2});
    check_equal(stats.current_depth, std::uint64_t{0});
  }

  it("restricts consumption and lifecycle control to the owner thread") {
    auto created = gUIkits::ApplicationCompletionMailbox::create(1);
    check(created);
    check(created.mailbox->try_post(completion(1, 1)));

    gUIkits::ApplicationCompletionReceiveResult received;
    gUIkits::ApplicationCompletionControlResult closed;
    std::thread foreign([&] {
      received = created.mailbox->try_receive();
      closed = created.mailbox->close();
    });
    foreign.join();

    check(received.error.code == gUIkits::ApplicationCompletionErrorCode::WrongThread);
    check(closed.error.code == gUIkits::ApplicationCompletionErrorCode::WrongThread);
    check(created.mailbox->state() == gUIkits::ApplicationCompletionMailboxState::Accepting);
    check(created.mailbox->try_receive().completion.has_value());
  }

  it("cancels queued records and rejects old tokens across generation change") {
    auto created = gUIkits::ApplicationCompletionMailbox::create(5);
    check(created);
    check(created.mailbox->try_post(completion(1, 5)));
    check(created.mailbox->try_post(completion(2, 5)));

    auto advanced = created.mailbox->advance_generation(6);
    check(advanced);
    check_equal(advanced.cancelled, std::uint64_t{2});
    check_equal(created.mailbox->generation(), std::uint64_t{6});
    check(created.mailbox->state() == gUIkits::ApplicationCompletionMailboxState::Accepting);

    auto stale = created.mailbox->try_post(completion(3, 5));
    check_false(static_cast<bool>(stale));
    check(stale.error.code == gUIkits::ApplicationCompletionErrorCode::StaleGeneration);
    check(created.mailbox->try_post(completion(4, 6)));
    auto current = created.mailbox->try_receive();
    check(current.completion.has_value());
    check_equal(current.completion->token.id, std::uint64_t{4});

    auto non_monotonic = created.mailbox->advance_generation(6);
    check_false(static_cast<bool>(non_monotonic));
    check(non_monotonic.error.code == gUIkits::ApplicationCompletionErrorCode::InvalidGeneration);
  }

  it("closes idempotently after cancelling published records") {
    auto created = gUIkits::ApplicationCompletionMailbox::create(2);
    check(created);
    check(created.mailbox->try_post(completion(1, 2)));

    auto closed = created.mailbox->close();
    check(closed);
    check_equal(closed.cancelled, std::uint64_t{1});
    check(created.mailbox->state() == gUIkits::ApplicationCompletionMailboxState::Closed);

    auto late = created.mailbox->try_post(completion(2, 2));
    check_false(static_cast<bool>(late));
    check(late.error.code == gUIkits::ApplicationCompletionErrorCode::Closed);
    auto polled = created.mailbox->try_receive();
    check(polled.status == gUIkits::ApplicationCompletionReceiveStatus::Closed);

    auto repeated = created.mailbox->close();
    check(repeated);
    check_equal(repeated.cancelled, std::uint64_t{0});
  }

  it("quiesces concurrent non-blocking producers before close returns") {
    gUIkits::ApplicationCompletionLimits limits;
    limits.capacity = 64;
    auto created = gUIkits::ApplicationCompletionMailbox::create(9, limits);
    check(created);

    constexpr std::size_t kProducerCount = 4;
    std::atomic<std::size_t> ready{0};
    std::atomic<bool> start{false};
    std::atomic<std::uint64_t> attempts{0};
    std::atomic<std::uint64_t> unexpected{0};
    std::vector<std::thread> producers;
    producers.reserve(kProducerCount);
    for (std::size_t producer = 0; producer < kProducerCount; ++producer) {
      producers.emplace_back([&, producer] {
        ready.fetch_add(1, std::memory_order_release);
        while (!start.load(std::memory_order_acquire)) {
          std::this_thread::yield();
        }
        std::uint64_t sequence = 1;
        for (;;) {
          const auto id = static_cast<std::uint64_t>(producer + 1) * 1'000'000 + sequence++;
          auto posted = created.mailbox->try_post(completion(id, 9));
          attempts.fetch_add(1, std::memory_order_relaxed);
          if (posted) {
            continue;
          }
          if (posted.error.code == gUIkits::ApplicationCompletionErrorCode::QueueFull) {
            std::this_thread::yield();
            continue;
          }
          if (posted.error.code == gUIkits::ApplicationCompletionErrorCode::Closed) {
            break;
          }
          unexpected.fetch_add(1, std::memory_order_relaxed);
          break;
        }
      });
    }

    while (ready.load(std::memory_order_acquire) != kProducerCount) {
      std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);
    while (attempts.load(std::memory_order_relaxed) < 256) {
      std::this_thread::yield();
    }

    auto closed = created.mailbox->close();
    check(closed);
    for (auto &producer : producers) {
      producer.join();
    }

    check_equal(unexpected.load(std::memory_order_relaxed), std::uint64_t{0});
    const auto stats = created.mailbox->statistics();
    check_equal(stats.current_depth, std::uint64_t{0});
    check_equal(stats.published, stats.cancelled);
    check_true(stats.rejected_closed >= kProducerCount);
  }
}
