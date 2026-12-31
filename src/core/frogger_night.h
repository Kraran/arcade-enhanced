// Day and night on Frogger's realistic scene (frogger_scene.h): dusk falls
// once the third frog of a board is home, and the sun rises over the next
// board. At night everything is darker, the ground more than what moves on it,
// so that nothing is lost; the scores, the time left and the texts on the
// banks stay as they are, the player's frog nearly so, and the cars' lamps (frogger_fx.h) show the ground
// in its colours of the day.
// Each player has their own hour. It follows the game alone: a pause stops it.
#pragma once

#include "frogger.h"
#include "frogger_garden.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class FroggerNight {
public:
    static constexpr int kDuskAt = 3;             // frogs home
    static constexpr float kTurnFrames = 480.0f;  // from day to night, eight seconds
    static constexpr int kTop = FroggerGarden::kHedgeFrom, kEnd = 240; // pixels: under the scores, to the time left
    // What the motion says of a dot, in its top byte: the ground if nothing.
    static constexpr uint32_t kThing = 1u << 24, kText = 2u << 24, kFrog = 3u << 24;

    // After every emulated frame.
    void update(const Frogger& s);
    float dark() const; // 0 by day, 1 at night

    // The picture k times larger, in the light of that hour. `light`: that of the lamps, a byte a
    // dot, on the lines `lit_from` to `lit_end` (excluded). The marks go.
    // `clouds`, 0 to 1: they take some more of it.
    static void darken(float dark, float clouds, int k, const std::vector<uint8_t>& light, int lit_from, int lit_end, std::vector<uint32_t>& out);
    // The same for what is drawn alone, out of the picture: as the ground, its top byte kept.
    static void darken_layer(float dark, float clouds, std::vector<uint32_t>& out);

private:
    struct Hour {
        float now = 0.0f;   // 0 day to 1 night
        bool dusk = false;  // where it goes: the night lasts until the next board, or to the end of the game
        int board = 0;
    };
    std::array<Hour, 2> hours_{}; // each player's
    int player_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
