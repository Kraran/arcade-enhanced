// The fire Satan breathes in Satan's Hollow, down to the ground where it
// spreads, in place of the game's few drawings of it.
//
// A fire is a map of heat, two points per game pixel, made anew for each
// picture from the time alone: a pause holds it still, a rewind goes back
// through it. The heat climbs from line to line, is blown aside and cools
// down, more or less, through a turbulence that itself goes up: the tongues
// come out of that. Then each heat has its colour, from dark red to white.
#pragma once

#include "parallel.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class ShollowFire {
public:
    ShollowFire();

    static constexpr int kFine = 2; // points of heat per game pixel

    // An empty fire over this part of the picture (game pixels).
    void start(int x, int y, int w, int h);
    // Something burns there: game pixels.
    void burn(int x, int y, float heat = 1.0f);
    // The flames climb from all that burns, up to about `high` pixels.
    void rise(double t, float high);
    // A breath of fire straight down from (x, top) to bottom, as wide as the
    // game's; it ends in a point, or on the ground.
    void breath(double t, float x, float top, float bottom, bool ground);
    // The foot of a fire that lies on the ground from left to right: soft and
    // round, the picture's last lines.
    void settle(double t, float left, float right, float ground);
    // Over the picture, k times the game's pixels.
    void paint(int k, int w, int h, std::vector<uint32_t>& out) const;
    // Embers that fly up from around (x, y), up to `wide` pixels on each side.
    static void embers(double t, float x, float y, float wide, float high, int many, int k, int w, int h, std::vector<uint32_t>& out);

    float heat(int x, int y) const; // at a game pixel, for the tests

private:
    void in_bands(int from, int to, const std::function<void(int, int)>& fn) const;

    int x_ = 0, y_ = 0, w_ = 0, h_ = 0; // the first two in game pixels, the size in points
    std::vector<float> heat_, burns_;
    mutable ParallelFor workers_;
};

} // namespace ae
