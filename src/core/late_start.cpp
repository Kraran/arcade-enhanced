#include "core/late_start.h"

#include <algorithm>

namespace ae {

uint64_t LateStart::worst() const { return *std::max_element(work_.begin(), work_.end()); }

uint64_t LateStart::delay(uint64_t period) const {
    if (!sync_ || rest_ > 0 || seen_ < kWindow) return 0;
    const uint64_t used = worst() + margin_;
    return used + 500'000 < period ? period - used : 0; // less than that is not worth a wait
}

void LateStart::shown(uint64_t work, bool missed, uint64_t period) {
    if (!sync_) {
        if (--queue_left_ > 0) return;
        // Another try: what slowed the PC down may be over.
        const int next = std::min(queue_for_ * 2, kQueueBack * 16);
        reset();
        queue_for_ = next;
        return;
    }
    work_[at_] = work;
    at_ = (at_ + 1) % kWindow;
    seen_ = std::min(seen_ + 1, kWindow);
    if (rest_ > 0) --rest_;
    if (missed) {
        ++misses_;
        margin_ = std::min(margin_ + 1'000'000, kWidest);
        rest_ = 30;
        clean_ = 0;
    } else if (++clean_ >= kBlock) {
        clean_ = 0;
        margin_ = std::max(margin_ - 500'000, kMargin);
    }
    // Most pictures fill the refresh: the card must work while the processor does.
    const bool heavy = seen_ == kWindow && at_ == 0 &&
                       size_t(std::count_if(work_.begin(), work_.end(), [&](uint64_t w) { return w > period * 85 / 100; })) > kWindow / 2;
    if (heavy || misses_ >= kTooMany) {
        sync_ = false;
        queue_left_ = queue_for_;
    }
    if (++block_ >= kBlock) block_ = misses_ = 0;
}

} // namespace ae
