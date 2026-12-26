// The in-between pictures of Galaxian (setting "in-between poses", with the
// smooth motion), for what does not turn: the wings of the swarm, drawn in
// tiles, a new picture every 16 frames; the aliens' explosion, sprites 1C to
// 1F, 4 frames each; the ship's, 4 x 4 tiles C0 to FF, 10 frames each. A
// wing bends into the next drawing (pose_morph.h); each dot of an explosion
// flies to a dot of the next picture. Both take the time the drawing is held.
#pragma once

#include "galaxian.h"
#include "pose_morph.h"

#include <array>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace ae {

class GalaxianPoses {
public:
    static constexpr int kBoom = 0x1C, kLastBoom = 0x1F; // the aliens' explosion sprites
    static constexpr int kWingFrames = 16, kBoomFrames = 4, kShipBoomFrames = 10;

    void reset();
    // After every emulated frame, with the object RAM of this one and the one
    // before; `next` false when it does not follow the last one seen.
    void update(const Galaxian& g, const std::array<uint8_t, 0x100>& before, const std::array<uint8_t, 0x100>& now, bool next);
    // Puts the pictures at display time t in `p` (they stay here, until the
    // next call), k times larger.
    void place(const Galaxian& g, double t, int k, Galaxian::Placement& p);

    // The ship's explosion as place() left it, or as the game draws it (null: none).
    const Galaxian::Placement::TilePicture* ship_boom(const Galaxian& g, int k);

    // Changes of picture seen (for the tests).
    int beats_seen() const { return beats_seen_; }
    int booms_seen() const { return booms_seen_; }
    int ship_booms_seen() const { return ship_booms_seen_; }

private:
    using Key = std::pair<int, int>; // two drawings, by their first tile, or 0x100 + the sprite
    struct Trip { // a dot's way: from, to (pixels), its pen at each end
        int8_t fx, fy, tx, ty;
        uint8_t pen_from, pen_to;
    };
    struct Made {
        std::map<Key, PoseWays> bends;
        std::map<Key, std::vector<Trip>> trips;
    };
    struct Change {
        int from = 0, to = 0; // first tiles; 0: none
        double start = 0.0;
    };
    static PosePicture tiles(const Galaxian& g, int first, int w, int h);
    static Made make(std::vector<std::pair<Key, std::pair<PosePicture, PosePicture>>> bent,
                     std::vector<std::pair<Key, std::pair<PosePicture, PosePicture>>> flown);
    void prepare(const Galaxian& g);
    const Made* made();
    void fly(const std::vector<Trip>& trips, int w, int h, double u, int k, const std::array<uint32_t, 4>& colours,
             std::vector<uint32_t>& out) const;

    std::array<uint8_t, 0x400> cells_{};       // the tiles of the last frame
    std::array<Change, 0x400> wings_{};        // by an alien's first cell
    Change ship_;                              // the ship's explosion
    int ship_row_ = 0;                         // its first line of tiles
    std::array<Change, 8> booms_{};            // the sprites'
    std::vector<uint8_t> hidden_;              // cells drawn here instead
    bool seen_ = false, prepared_ = false;
    std::future<Made> making_;
    std::unique_ptr<const Made> made_;
    std::map<std::array<int, 4>, std::vector<uint32_t>> pictures_; // the wings at t: from, to, colour, how far
    std::vector<uint32_t> ship_picture_;
    Galaxian::Placement::TilePicture ship_shown_{};
    bool ship_between_ = false; // ship_picture_ is an in-between picture
    std::array<std::vector<uint32_t>, 8> boom_pictures_;
    int beats_seen_ = 0, booms_seen_ = 0, ship_booms_seen_ = 0;
};

} // namespace ae
