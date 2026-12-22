// The in-between pictures of what is neither Mario nor Kong, for Donkey Kong's
// smooth motion: Pauline's dress as she calls for help, the fireballs, the
// fire on the oil drum, the springs, and the wheels of the conveyor belts.
// Each has two to four drawings, held from 2 to 32 frames; the one shown bends
// into the next (pose_morph.h), the wheels turn.
#pragma once

#include "dkong.h"
#include "pose_morph.h"

#include <array>
#include <cstdint>
#include <future>
#include <map>
#include <utility>
#include <vector>

namespace ae {

class DonkeyKongThings {
public:
    static constexpr uint32_t kClear = 0x01000000u;

    void restart() { tracks_.fill({}); }
    // After every emulated frame, with the frame's sprites.
    void update(const DonkeyKong& dk, const DonkeyKong::SpriteList& list);

    // Slot i's picture between two drawings at display time t, k times larger
    // (16k x 16k). False: nothing in between, the game's own.
    bool draw(const DonkeyKong& dk, int i, const uint8_t* s, double t, int k, std::vector<uint32_t>& out) const;

    // Between two drawings at time t (for the tests).
    bool between(int i, double t) const { return tracks_[size_t(i)].from != tracks_[size_t(i)].to && way(i, t) < 1.0; }

private:
    struct Track { // a sprite's code byte, from one drawing to the next
        int from = 0, to = 0; // 0: none
        double start = 0.0, length = 1.0;
    };
    using Ways = std::map<std::pair<int, int>, PoseWays>;
    double way(int i, double t) const;
    void prepare(const DonkeyKong& dk);

    std::array<Track, size_t(DonkeyKong::kSlots)> tracks_{};
    Ways ways_;
    bool prepared_ = false;
    std::future<Ways> making_;
};

} // namespace ae
