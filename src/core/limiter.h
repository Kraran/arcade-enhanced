// A sound kept under full scale: turned down ahead of a peak, then back up
// slowly, without a step. What goes in comes out kAhead samples later.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace ae {

class Limiter {
public:
    static constexpr float kFull = 0.95f; // the most that goes out
    static constexpr size_t kAhead = 96;

    Limiter() { clear(); }
    void clear() {
        wait_ = {};
        room_.fill(1.0f);
        at_ = 0;
        held_ = 1.0f;
        turned_ = double(kAhead);
    }
    // Both sides of a sample; replaced by the one of kAhead samples ago.
    void run(float* sample, int rate) {
        const float peak = std::max(std::abs(sample[0]), std::abs(sample[1]));
        const float need = peak > kFull ? kFull / peak : 1.0f;
        held_ = std::min(need, held_ + (1.0f - held_) * (8.0f / float(rate))); // back up in an eighth of a second
        turned_ += double(held_) - double(room_[at_]);
        room_[at_] = held_;
        std::array<float, 2>& slot = wait_[at_];
        if (++at_ == kAhead) at_ = 0;
        const std::array<float, 2> now = {sample[0], sample[1]};
        // The average of the gains over the wait: none is a step.
        const float gain = std::min(1.0f, float(turned_ / double(kAhead)));
        for (size_t side = 0; side < 2; ++side) sample[side] = std::clamp(slot[side] * gain, -1.0f, 1.0f);
        slot = now;
    }

private:
    std::array<std::array<float, 2>, kAhead> wait_{};
    std::array<float, kAhead> room_{};
    size_t at_ = 0;
    float held_ = 1.0f;
    double turned_ = double(kAhead);
};

} // namespace ae
