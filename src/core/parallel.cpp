// Worker pool. See parallel.h.
#include "core/parallel.h"

#include <algorithm>

namespace ae {

ParallelFor::ParallelFor(int threads) {
    if (threads < 0) threads = std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 7);
    for (int i = 0; i < threads; ++i) workers_.emplace_back([this] { worker(); });
}

ParallelFor::~ParallelFor() {
    {
        std::lock_guard<std::mutex> lock(m_);
        stop_ = true;
    }
    wake_.notify_all();
    for (std::thread& t : workers_) t.join();
}

void ParallelFor::take() {
    for (int i = next_.fetch_add(1); i < n_; i = next_.fetch_add(1)) (*fn_)(i);
}

void ParallelFor::worker() {
    unsigned seen = 0;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(m_);
            wake_.wait(lock, [&] { return stop_ || generation_ != seen; });
            if (stop_) return;
            seen = generation_;
        }
        take();
        {
            std::lock_guard<std::mutex> lock(m_);
            if (--busy_ == 0) done_.notify_one();
        }
    }
}

void ParallelFor::run(int n, const std::function<void(int)>& fn) {
    if (n <= 0) return;
    if (workers_.empty() || n == 1) {
        for (int i = 0; i < n; ++i) fn(i);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_);
        fn_ = &fn;
        n_ = n;
        next_.store(0);
        busy_ = int(workers_.size());
        ++generation_;
    }
    wake_.notify_all();
    take();
    std::unique_lock<std::mutex> lock(m_);
    done_.wait(lock, [&] { return busy_ == 0; });
    fn_ = nullptr;
}

} // namespace ae
