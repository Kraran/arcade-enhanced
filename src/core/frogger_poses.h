// The in-between pictures of Frogger, for the smooth motion. The game shows
// its next drawing at once, then holds it for 8 to 64 frames: here the first
// one bends into the second (pose_morph.h), a frog that turns goes round, and
// what appears or goes away grows or shrinks. The dots and their colours are
// the game's own.
#pragma once

#include "frogger.h"
#include "pose_morph.h"

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ae {

class FroggerPoses {
public:
    static constexpr int kMargin = 2; // pixels around a drawing
    static constexpr int kWide = Frogger::kSpriteSize + 2 * kMargin;
    static constexpr int kNothing = -1; // instead of a drawing
    static constexpr int kSteps = 24;   // pictures from one drawing to the next, at most

    // For how many frames the drawing `from`, held for `held`, goes to the
    // drawing `to` (sprites' codes, or four tiles side by side). 0: at once.
    static int length(int from, int to, int held);
    // From one to the other, u from 0 to 1, k times larger, kWide * k on a side, 0 where it is clear.
    // It is kept: the same reference for the same picture, until the next call.
    const std::vector<uint32_t>& between(const Frogger& s, int from, uint8_t from_flips, int to, uint8_t flips, uint8_t colour, double u, int k);
    void clear();

    // A crocodile's head in a bay: how far it has come out, `out` pixels of its 16.
    static void emerge(const std::vector<uint32_t>& whole, double out, int k, std::vector<uint32_t>& cel);
    static constexpr int kJaws = 52;

private:
    PosePicture picture(const Frogger& s, int code, uint8_t colour) const; // no flips
    std::unordered_map<int, PoseWays> ways_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> kept_;
    int k_ = 0;
};

} // namespace ae
