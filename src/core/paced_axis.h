// One coordinate of something a game moves by whole pixels, at its own pace:
// every frame, every other one... Shown at the mean of its places over its
// pace's length, it glides at a constant speed.
#pragma once

#include <array>
#include <cstddef>

namespace ae {

struct PacedAxis {
    static constexpr int kMaxPace = 8; // frames
    static constexpr int kPast = 2 * kMaxPace + 2;
    static constexpr double kPaceChange = 0.25; // a frame: the pace changes without a jolt

    std::array<int, size_t(kPast)> at{}; // the last places, newest first
    double pace = 1.0;

    void start(int v);
    // One frame later, d farther; glide false: a jump cut.
    void move(int d, bool glide);
    // The same, in the frame of the last place: it takes that place's stead.
    void amend(int d, bool glide);
    // Where it is shown, `age` frames (0 to 1) before the last place.
    double mean(double age) const;
    int target() const; // the pace of the last steps, 0: unknown
};

} // namespace ae
