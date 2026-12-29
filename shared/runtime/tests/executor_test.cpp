#include <gUIkits/runtime/latest_task.h>
#include <atomic>
#include <future>
#include <vector>
#include <tinytest.hpp>

using namespace gUIkits::runtime;

spec("Bounded runtime") {
    it("serializes accepted writes and rejects excess work and shutdown submissions") {
        Executor io(1, 2);
        std::promise<void> started, release;
        auto gate = release.get_future();
        std::vector<int> order;
        check(io.try_post([&] { started.set_value(); gate.wait(); order.push_back(1); }) == Admission::Accepted);
        started.get_future().wait();
        const auto second = io.try_post([&] { order.push_back(2); });
        const auto third = io.try_post([&] { order.push_back(3); });
        const auto extra = io.try_post([&] { order.push_back(4); });
        release.set_value();
        io.close();
        check(io.wait_idle());
        check(second == Admission::Accepted);
        check(third == Admission::Accepted);
        check(extra == Admission::Full);
        check(order == std::vector<int>({1, 2, 3}));
        check(io.try_post([] {}) == Admission::Closed);
    }

    it("replaces queued revisions and never publishes an obsolete running result") {
        Executor pool(2, 4);
        std::atomic<int> signals{0};
        LatestTask<int> task(pool, [&] { ++signals; });
        std::promise<void> started, release;
        auto gate = release.get_future();
        const auto owner = std::this_thread::get_id();
        std::atomic<bool> wrong_thread{false};
        task.submit([&] {
            try { task.take(); } catch (const std::logic_error &) { wrong_thread = true; }
            started.set_value();
            gate.wait();
            return 1;
        });
        started.get_future().wait();
        task.submit([]() -> int { throw std::logic_error("superseded"); });
        task.submit([&] { return std::this_thread::get_id() != owner ? 3 : -1; });
        release.set_value();
        check(pool.wait_idle());
        auto result = task.take();
        check(wrong_thread.load());
        check(result && result->value == 3 && result->revision == 3);
        check(signals == 1);
        check(!task.take());
    }

    it("pauses admission to workers, delivers errors on resume and drains without a view") {
        Executor pool(1, 4);
        int signals = 0;
        LatestTask<int> task(pool, [&] { ++signals; });
        task.set_active(false);
        task.submit([]() -> int { throw std::runtime_error("parse failed"); });
        check(pool.wait_idle());
        check(!task.take() && signals == 0);
        task.set_active(true);
        check(pool.wait_idle());
        auto result = task.take();
        check(result && result->error && !result->value);
        check(signals == 1);
        task.submit([] { return 9; });
        check(pool.wait_idle());
        task.set_active(false);
        check(!task.take());
        task.set_active(true);
        auto resumed = task.take();
        check(resumed && resumed->value == 9);
    }

    it("holds a result completed during suspension until the owner returns") {
        Executor pool(1, 2);
        int signals = 0;
        LatestTask<int> task(pool, [&] { ++signals; });
        std::promise<void> started, release;
        auto gate = release.get_future();
        task.submit([&] { started.set_value(); gate.wait(); return 4; });
        started.get_future().wait();
        task.set_active(false);
        release.set_value();
        check(pool.wait_idle());
        check(!task.take() && signals == 0);
        task.set_active(true);
        auto ready = task.take();
        check(ready && ready->value == 4);
        task.close();
        check(task.submit([] { return 1; }) == Admission::Closed);
    }

    it("releases the screen without waiting for running work or invoking a late wake") {
        Executor pool(1, 4);
        std::promise<void> started, release;
        auto gate = release.get_future();
        int signals = 0;
        {
            LatestTask<int> task(pool, [&] { ++signals; });
            task.submit([&] { started.set_value(); gate.wait(); return 1; });
            started.get_future().wait();
            task.submit([&] { ++signals; return 2; });
        }
        release.set_value();
        check(pool.wait_idle());
        check(signals == 0);
    }
}
