#include <gUIkits/runtime/executor.h>
#include <cflow/executor.h>

#include <atomic>
#include <exception>
#include <new>
#include <stdexcept>
#include <utility>

namespace gUIkits::runtime {

struct Executor::Impl {
    cflow_executor pool{};
    std::atomic<std::size_t> failures{0};

    struct Job {
        Impl &owner;
        std::function<void()> fn;
    };

    static void run(void *arg) noexcept {
        auto &job = *static_cast<Job *>(arg);
        try {
            job.fn();
        } catch (...) {
            ++job.owner.failures;
        }
    }
    static void release(void *arg) noexcept { delete static_cast<Job *>(arg); }
};

Executor::Executor(std::size_t workers, std::size_t capacity) : impl_(std::make_unique<Impl>()) {
    if (!workers || !capacity) throw std::invalid_argument("Empty executor");
    const bool ok = workers == 1
        ? cflow_executor_serial_init_with_capacity(&impl_->pool, capacity)
        : cflow_executor_worker_init_with_capacity(&impl_->pool, workers, capacity);
    if (!ok) throw std::runtime_error("Cannot start CFlow executor");
}

Executor::~Executor() {
    close();
    if (!wait_idle()) std::terminate();
    cflow_executor_destroy(&impl_->pool);
}

Admission Executor::try_post(std::function<void()> fn) {
    if (!fn) return Admission::Invalid;
    auto *job = new (std::nothrow) Impl::Job{*impl_, std::move(fn)};
    if (!job) return Admission::NoMemory;
    const cflow_executor_task task{Impl::run, nullptr, Impl::release, job};
    const auto result = cflow_executor_try_post_task(&impl_->pool, &task);
    if (result == CFLOW_ADMISSION_ACCEPTED) return Admission::Accepted;
    delete job;
    switch (result) {
    case CFLOW_ADMISSION_FULL: return Admission::Full;
    case CFLOW_ADMISSION_CLOSED: return Admission::Closed;
    case CFLOW_ADMISSION_ALLOCATION_FAILED: return Admission::NoMemory;
    default: return Admission::Invalid;
    }
}

void Executor::close() { cflow_executor_shutdown(&impl_->pool); }
bool Executor::wait_idle() { return cflow_executor_wait_idle(&impl_->pool); }
std::size_t Executor::failures() const { return impl_->failures.load(); }

Executor &compute_executor() {
    static Executor pool(2, 32);
    return pool;
}

Executor &serial_io_executor() {
    static Executor writes(1, 8);
    return writes;
}

} // namespace gUIkits::runtime
