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
    // `ground`: how much is taken from what shines all along an edge (a sky, a
    // landscape), 0 to 1, for the lights to stand out.
    void update(const uint32_t* pixels, int w, int h, int k, const std::vector<Flame>& flames = {}, float ground = 0.0f);

    // A finer picture (from_w x from_h, any size) brought to w x h cells of 2 x 2
    // dots, each the brightest it covers: thin lines stay. Only near the edges.
    static void gather(const uint32_t* from, int from_w, int from_h, int w, int h, std::vector<uint32_t>& out);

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
        // While it is worked out.
        std::vector<Rgb> seen, sharp, soft;
        std::vector<float> level;
        std::vector<Flame> close;
    };
    void reflect(Side s, const uint32_t* pixels, int w, int h, int k, const std::vector<Flame>& flames, float ground);
    std::array<Wall, kSides> walls_;
};

} // namespace ae
