#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace tango_demo {

struct BuildOptions {
    bool release = false;
    int workers = 2;
    bool verify = true;
};

class BuildQueue {
public:
    enum class State { Idle, Running, Paused, Complete };

    struct Job {
        const char* name;
        int work;
        int done = 0;
    };

    static constexpr std::size_t job_count = 4;

    BuildQueue() { reset({}); }

    void reset(BuildOptions options) {
        jobs_ = {{{"Prepare", 8}, {"Compile", options.release ? 56 : 32},
                  {"Verify", options.verify ? 20 : 0}, {"Package", 12}}};
        workers_ = std::clamp(options.workers, 1, 4);
        active_ = 0;
        state_ = State::Idle;
    }

    void start(BuildOptions options) {
        reset(options);
        state_ = State::Running;
    }

    void pause() {
        if (state_ == State::Running) state_ = State::Paused;
    }

    void resume() {
        if (state_ == State::Paused) state_ = State::Running;
    }

    void tick() {
        if (state_ != State::Running) return;
        auto& job = jobs_[active_];
        job.done = std::min(job.done + workers_, job.work);
        if (job.done < job.work) return;

        do {
            ++active_;
        } while (active_ < jobs_.size() && jobs_[active_].work == 0);
        if (active_ == jobs_.size()) state_ = State::Complete;
    }

    State state() const { return state_; }
    std::size_t active_job() const { return active_; }
    const std::array<Job, job_count>& jobs() const { return jobs_; }

    int percent() const {
        int total = 0;
        int done = 0;
        for (const auto& job : jobs_) {
            total += job.work;
            done += job.done;
        }
        return 100 * done / total;
    }

    const char* job_status(std::size_t index) const {
        const auto& job = jobs_[index];
        if (job.work == 0) return "Skipped";
        if (job.done == job.work) return "Done";
        if (index == active_) {
            if (state_ == State::Running) return "Running";
            if (state_ == State::Paused) return "Paused";
        }
        return "Queued";
    }

private:
    std::array<Job, job_count> jobs_{};
    State state_ = State::Idle;
    std::size_t active_ = 0;
    int workers_ = 2;
};

} // namespace tango_demo
