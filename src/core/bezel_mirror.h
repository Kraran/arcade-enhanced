// What shines in a game's picture near its edges, seen again on the walls of
// the recess it is at the bottom of: a dull mirror. Each wall shows the edge it
// starts from, turned over: what is close to the edge near the screen, what is
// further in nearer the rim, softer and fainter; and a halo around it.
// Worked out from the picture itself: whatever shines there does it, the
// engines, the shots, the explosions, the scores.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class BezelMirror {
public:
    using Rgb = std::array<float, 3>;
    enum Side { Left, Right, Top, Bottom };
    static constexpr int kSides = 4;
    static constexpr int kDeep = 12;   // steps from the screen to the rim
    static constexpr int kStep = 2;    // game pixels from a knot to the next, along the edge
    static constexpr int kReach = 19;  // game pixels: the furthest that is mirrored, at the rim

    // A flame, small in the picture and strong: it counts more than its dots.
    struct Flame {
        float x, y, size; // game pixels
        Rgb light;
    };
    // The picture, w x h game pixels, each of them k x k in `pixels` (0xRRGGBB).
    void update(const uint32_t* pixels, int w, int h, int k, const std::vector<Flame>& flames = {});

    // Knots along a wall, from the top or from the left.
    int along(Side s) const { return walls_[size_t(s)].knots; }
    // The light there, 0 to 1, as shown; `deep` 0 (at the screen) to kDeep (at the rim).
    const Rgb& at(Side s, int i, int deep) const { return walls_[size_t(s)].light[size_t(i * (kDeep + 1) + deep)]; }
    // The most on a whole wall: nothing to draw at 0.
    float most(Side s) const { return walls_[size_t(s)].most; }

private:
    struct Wall {
        int knots = 0;
        float most = 0.0f;
        std::vector<Rgb> light;
    };
    std::array<Wall, kSides> walls_;
    std::vector<Rgb> sharp_, soft_;
    std::vector<Flame> close_;
};

} // namespace ae
