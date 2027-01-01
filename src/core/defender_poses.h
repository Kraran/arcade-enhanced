// The in-between pictures of Defender, for the smooth motion. The game shows
// its next drawing at once, then holds it: here the first bends into the
// second (pose_morph.h) while it is held, so that the landers' eyes and the
// baiters' lights go round, the humans walk and the bombers turn; and the
// ship goes round when it reverses. The dots are the game's own.
#pragma once

#include "defender.h"
#include "pose_morph.h"

#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

namespace ae {

class DefenderPoses {
public:
    static constexpr int kMargin = 2; // pixels around a drawing
    static constexpr int kSteps = 24; // pictures from one drawing to the next, at most
    static constexpr uint16_t kShipRight = 0xF9C1, kShipLeft = 0xF9CB;
    static constexpr int kHalfTurn = 10; // frames

    // For how many frames the drawing `from`, held for `held`, goes to `to`. 0: at once.
    static int length(uint16_t from, uint16_t to, int held);
    // From one to the other, u from 0 to 1, k times larger: colours, 0 where it
    // is clear; while one goes out as another comes, both (mix). It is kept: the same reference for the same picture, until the next call.
    struct Cel {
        int w = 0, h = 0;
        std::vector<uint16_t> v;
    };
    static constexpr uint16_t mix(uint8_t a, uint8_t b, int share) { return uint16_t(a | b << 4 | share << 8); } // share of b, 0 to 16
    const Cel& between(const Defender& d, uint16_t from, uint16_t to, double u, int k);
    // A picture squeezed across around the column `axis`, as it goes round: `side` from 1 (flat) to 0.
    static void turned(const std::vector<uint8_t>& v, int w, int h, double axis, double side, int k, Cel& out);
    void clear();

private:
    static bool drawn(const Defender& d, uint16_t from, uint16_t to, double u, int k, Cel& cel);
    std::map<std::pair<uint16_t, uint16_t>, PoseWays> ways_;
    std::map<std::tuple<uint16_t, uint16_t, int>, Cel> kept_;
    int k_ = 0;
};

} // namespace ae
