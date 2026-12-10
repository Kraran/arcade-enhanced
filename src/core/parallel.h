// A small pool of worker threads that runs the pieces of a job at the same
// time: run(n, fn) calls fn(0) .. fn(n-1), on the workers and on the
// calling thread, and returns when all are done. For per-frame work split
// in bands of rows (the vector renderer).
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace ae {

class ParallelFor {
public:
    // `threads`: workers besides the caller; -1: one less than the CPU's
    // hardware threads, at most 7.
    explicit ParallelFor(int threads = -1);
    ~ParallelFor();
    ParallelFor(const ParallelFor&) = delete;
    ParallelFor& operator=(const ParallelFor&) = delete;

    // Threads working on a job, the caller included.
    int width() const { return int(workers_.size()) + 1; }
    void run(int n, const std::function<void(int)>& fn);

private:
    void worker();
    void take();

    std::vector<std::thread> workers_;
    std::mutex m_;
    std::condition_variable wake_, done_;
    const std::function<void(int)>* fn_ = nullptr;
    int n_ = 0;
    std::atomic<int> next_{0};
    int busy_ = 0;          // workers still on the current job
    unsigned generation_ = 0;
    bool stop_ = false;
};

} // namespace ae
