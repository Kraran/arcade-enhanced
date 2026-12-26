// The in-between pictures of Berzerk's animations, for the smooth motion. The
// game has a few drawings of each thing and holds each for 2 to 24 frames:
//  - a robot: its eye slides along the visor, its legs bend into the next step;
//  - the player: walking, raising the arm that fires; the electrocution's
//    drawings fade into each other;
//  - Evil Otto: eleven heights, 16 pixels apart near the ground, make one bounce,
//    and Otto flattens and grows progressively;
//  - a robot blowing up: every bit flies to its place in the next drawing.
// Drawings are known by their address in berzerkf's ROM; with another set
// ready() is false, and the game's own drawings are shown.
#pragma once

#include "berzerk.h"
#include "pose_morph.h"

#include <cstdint>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace ae {

class BerzerkPoses {
public:
    static constexpr int kFactor = 4; // fine pixels per game pixel
    enum class Kind { Other, Robot, Burst, Player, Dying, Otto };

    struct Cel {                // how much of each fine pixel is lit, 0 to 255
        int w = 0, h = 0;
        int x = 0, y = 0;       // its corner, in fine pixels from the thing's place
        std::vector<uint8_t> a;
    };

    static constexpr uint16_t kBurstLast = 0x1208; // nothing left of the robot
    // Evil Otto's drawings: appearing, then flattened on the ground, then higher
    // and higher; the way down is the same backwards.
    static constexpr int kOttoBirth = 6, kOttoTop = 5, kOttoPeriod = 10;
    static constexpr int kOttoFall = 32; // pixels between the top and the ground

    void prepare(const Berzerk& b);
    bool ready() const { return ready_; }

    static Kind kind(uint16_t picture);
    // How far below a thing's place this drawing is: two bytes before each of
    // Otto's, but the highest one.
    static int drop(const Berzerk& b, uint16_t picture);

    // From one drawing to the next, u from 0 to 1.
    const Cel& between(uint16_t from, uint16_t to, double u);
    // Otto's step after `last`: -6 to -1 appearing, 0 on the ground, 5 at the
    // top, 10 on the ground again... The step of a drawing first seen: last < -6.
    static int otto_step(uint16_t picture, int last);
    // Otto between two steps; y: how far below its place Otto is.
    const Cel& otto(double step, double& y);
    // The height alone (pixels below its place).
    static double otto_drop(double step);

private:
    struct Drawing {
        int w = 0, h = 0;
        std::vector<uint8_t> on;
        bool at(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && on[size_t(y * w + x)]; }
    };
    static constexpr int kSteps = 32; // in-between pictures of a pair, at most

    const Drawing& drawing(uint16_t picture);
    Cel bent(uint16_t from, uint16_t to, double u);
    Cel ball(uint16_t from, uint16_t to, double u);
    Cel robot(uint16_t from, uint16_t to, double u);
    Cel burst(uint16_t from, uint16_t to, double u);
    Cel faded(uint16_t from, uint16_t to, double u);

    std::vector<uint8_t> rom_;
    bool ready_ = false;
    std::map<uint16_t, Drawing> drawings_;
    std::map<std::pair<uint16_t, uint16_t>, PoseWays> ways_; // from, to
    std::map<std::pair<uint16_t, uint16_t>, std::vector<std::pair<int, int>>> flights_; // a bit of the burst: from, to
    std::map<std::tuple<uint16_t, uint16_t, int>, Cel> cels_;
};

} // namespace ae
