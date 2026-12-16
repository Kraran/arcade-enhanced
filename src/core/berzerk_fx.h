// Light effects for Berzerk, drawn over the game's own picture on a grid
// kFactor times finer: robots bursting into sparks when hit, a flash when
// the player is electrocuted, a soft halo around Evil Otto and the shots.
// Everything comes from the work RAM (see Berzerk's RAM facts) and the
// picture; the game itself is untouched.
#pragma once

#include "berzerk.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class BerzerkFx {
public:
    static constexpr int kFactor = 4;
    static constexpr double kSparkFrames = 34.0; // a robot's sparks, at most
    static constexpr double kFlashFrames = 26.0; // the player's death flash

    bool explosions = true; // robots' sparks, the player's death flash
    bool glow = true;       // halo around Evil Otto and the shots

    void reset();
    // After each frame of the game.
    void update(const Berzerk& b);
    // The picture at time t (in frames, as frame_count()), kFactor times larger.
    void compose(const Berzerk& b, double t, std::vector<uint32_t>& out) const;

    // Evil Otto's record, if on screen (-1: none). Found by the picture it is
    // drawn with (berzerkf: its frames are at 0x1230-0x12AF).
    static int otto_record(const Berzerk& b);
    size_t sparks() const { return sparks_.size(); }
    size_t flashes() const { return flashes_.size(); }

private:
    struct Spark {
        float x, y;   // start, game pixels
        float vx, vy; // pixels per frame at the start (slowing down)
        uint32_t colour;
        double born;
        float life;   // frames
    };
    struct Flash {
        float x, y;
        double born;
    };
    std::vector<Spark> sparks_;
    std::vector<Flash> flashes_;
    std::vector<uint32_t> prev_; // the last frame's picture (the robot before it was hit)
    std::array<uint8_t, Berzerk::kObjectCount> flags_{};
    std::array<uint8_t, Berzerk::kObjectCount> xs_{}, ys_{}; // and places, of the last frame (a hit record moves to its explosion picture)
    bool valid_ = false;
};

} // namespace ae
