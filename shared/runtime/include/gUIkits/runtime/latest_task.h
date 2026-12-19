#pragma once

#include "executor.h"
#include <cstdint>
#include <exception>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>

namespace gUIkits::runtime {

// One owner submits and consumes. Work and wake run on a worker and must
// own their inputs. Wake only signals the owner and may race screen close.
template<class T>
class LatestTask final {
    static_assert(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>,
                  "LatestTask results must transfer without throwing");

public:
    using Work = std::function<T()>;
    using Wake = std::function<void()>;
    struct Result {
        std::uint64_t revision;
        std::optional<T> value;
        std::exception_ptr error;
    };

    LatestTask(Executor &executor, Wake wake)
        : executor_(executor), state_(std::make_shared<State>(std::move(wake))) {}
    ~LatestTask() { close(); }
    LatestTask(const LatestTask &) = delete;
    LatestTask &operator=(const LatestTask &) = delete;

    Admission submit(Work work) {
        require_owner();
        if (!work) return Admission::Invalid;
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->closed) return Admission::Closed;
        ++state_->revision;
        state_->ready.reset();
        state_->pending = std::move(work);
        return start_locked();
    }

    Admission set_active(bool active) {
        require_owner();
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->closed) return Admission::Closed;
        state_->active = active;
        return start_locked();
    }

    std::optional<Result> take() {
        require_owner();
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->active || state_->closed) return {};
        return std::exchange(state_->ready, std::nullopt);
    }

    void close() {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->closed = true;
        state_->pending = {};
        state_->ready.reset();
    }

private:
    struct State {
        explicit State(Wake signal) : wake(std::move(signal)) {}
        const Wake wake;
        std::mutex mutex;
        std::uint64_t revision = 0;
        bool active = true, running = false, closed = false;
        Work pending;
        std::optional<Result> ready;
    };

    void require_owner() const {
        if (owner_ != std::this_thread::get_id())
            throw std::logic_error("LatestTask called outside its owner thread");
    }

    Admission start_locked() {
        if (state_->running || !state_->active || !state_->pending) return Admission::Accepted;
        const auto admission = executor_.try_post([state = state_] { run(*state); });
        state_->running = admission == Admission::Accepted;
        if (!state_->running) state_->pending = {};
        return admission;
    }

    static void run(State &state) {
        for (;;) {
            std::unique_lock<std::mutex> lock(state.mutex);
            if (state.closed || !state.active || !state.pending) {
                state.running = false;
                return;
            }
            auto work = std::exchange(state.pending, Work{});
            Result result{state.revision, {}, {}};
            lock.unlock();
            try {
                result.value.emplace(work());
            } catch (...) {
                result.error = std::current_exception();
            }
            lock.lock();
            if (state.closed || result.revision != state.revision) {
                lock.unlock();
                continue;
            }
            state.ready.emplace(std::move(result));
            state.running = false;
            const bool notify = state.active;
            lock.unlock();
            if (notify && state.wake) state.wake();
            return;
        }
    }

    const std::thread::id owner_ = std::this_thread::get_id();
    Executor &executor_;
    std::shared_ptr<State> state_;
};

} // namespace gUIkits::runtime
