// When to read the player's hands for the next picture: as late as the
// screen allows.
//
// A picture begun right after a refresh is ready long before the next one,
// and shows hands as they were a whole refresh ago. Begun later, by what is
// left once the picture's own work is done, it shows fresher ones at the same
// refresh. How late is learnt from the last two seconds' work, with a margin
// that widens when a refresh is missed.
//
// To know that work, and for the driver not to keep finished pictures in a
// queue (each one a refresh of delay), the application waits for the graphics
// card at each picture. A PC too slow for that gets its queue back: smooth
// first.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace ae {

class LateStart {
public:
    void reset() { *this = LateStart{}; }

    // Wait for the graphics card at each picture (else leave the driver its queue).
    bool sync() const { return sync_; }
    // How long to wait after a refresh before the next picture, nanoseconds.
    uint64_t delay(uint64_t period) const;
    // A picture was shown: the time it took, from the hands read to ready,
    // and whether a refresh went by without one.
    void shown(uint64_t work, bool missed, uint64_t period);

    uint64_t margin() const { return margin_; }
    uint64_t worst() const; // the longest picture of the window

    static constexpr size_t kWindow = 120;              // pictures: two seconds at 60 Hz
    static constexpr uint64_t kMargin = 3'000'000;      // at best
    static constexpr uint64_t kWidest = 7'000'000;
    static constexpr int kBlock = 600;                  // pictures over which the misses are counted
    static constexpr int kTooMany = 12;                 // misses in a block: the queue is given back
    static constexpr int kQueueBack = 1800;             // for so many pictures, then twice as many...

private:
    std::array<uint64_t, kWindow> work_{};
    size_t at_ = 0, seen_ = 0;
    uint64_t margin_ = kMargin;
    int rest_ = 0;             // pictures left without any delay, after a miss
    int clean_ = 0;            // pictures since the last miss, or since the margin last shrank
    int block_ = 0, misses_ = 0;
    bool sync_ = true;
    int queue_left_ = 0, queue_for_ = kQueueBack;
};

} // namespace ae
