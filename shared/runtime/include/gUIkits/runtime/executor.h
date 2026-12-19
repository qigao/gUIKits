#pragma once

#include <cstddef>
#include <functional>
#include <memory>

namespace gUIkits::runtime {

enum class Admission { Accepted, Full, Closed, Invalid, NoMemory };

// Process-owned. Stop producers before destruction. A single worker is FIFO.
class Executor final {
public:
    Executor(std::size_t workers, std::size_t capacity);
    ~Executor();
    Executor(const Executor &) = delete;
    Executor &operator=(const Executor &) = delete;

    Admission try_post(std::function<void()> task);
    void close();
    bool wait_idle();
    std::size_t failures() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

Executor &compute_executor();
Executor &serial_io_executor();

} // namespace gUIkits::runtime
