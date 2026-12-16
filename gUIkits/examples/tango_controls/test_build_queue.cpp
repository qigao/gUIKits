#include "build_queue.h"

#include <tinytest.hpp>

using tango_demo::BuildQueue;

spec("Tango build queue") {
    it("preserves progress across pause and clears it on reset") {
        BuildQueue queue;
        queue.start({false, 2, true});
        queue.tick();
        queue.pause();
        const int paused = queue.percent();
        queue.tick();
        check_equal(queue.percent(), paused);
        check_equal(queue.job_status(0), "Paused");

        queue.resume();
        queue.tick();
        check(queue.percent() > paused);
        queue.reset({false, 3, false});
        queue.tick();
        check_equal(queue.percent(), 0);
        check_equal(queue.job_status(0), "Queued");
        check_equal(queue.job_status(2), "Skipped");
    }

    it("skips verification and starts a fresh plan for the next run") {
        BuildQueue queue;
        queue.start({false, 4, false});
        for (int i = 0; i < 10; ++i) queue.tick();
        check_equal(queue.active_job(), std::size_t{3});
        check_equal(queue.job_status(3), "Running");
        for (int i = 0; i < 3; ++i) queue.tick();
        check(queue.state() == BuildQueue::State::Complete);
        check_equal(queue.percent(), 100);
        check_equal(queue.job_status(2), "Skipped");
        check_equal(queue.job_status(3), "Done");

        queue.start({true, 1, true});
        check_equal(queue.percent(), 0);
        check_equal(queue.jobs()[1].work, 56);
        check_equal(queue.job_status(2), "Queued");
        queue.tick();
        check_equal(queue.jobs()[0].done, 1);
    }
}
