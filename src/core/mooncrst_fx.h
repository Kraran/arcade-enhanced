// Light effects for Moon Cresta, drawn over the Galaxian board's picture on
// the smooth motion's grid (GalaxianMotion, kFactor times finer): an alien
// hit bursts into sparks of its own colours, the rocket blowing up lights the
// screen, shock waves, burning pieces and embers fly, the stages docking give a ring of light and a pulse,
// the shots glow and leave a short trail, the rocket's flame burns (a hot
// core, a flickering plume bent by the rocket's sideways motion, exhaust). Everything comes from the object
// RAM, the tiles and the picture (see Moon Cresta's facts in galaxian.cpp);
// the game itself is untouched.
#pragma once

#include "galaxian.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class MoonCrestaFx {
public:
    static constexpr double kSparkFrames = 30.0;  // an alien's sparks, at most
    static constexpr double kFlashFrames = 30.0;  // the rocket's flash
    static constexpr double kChunkFrames = 70.0;  // its burning pieces, at most
    static constexpr double kEmberFrames = 60.0;  // its embers, at most
    static constexpr double kDockFrames = 90.0;   // the docking ring and pulse
    static constexpr double kCometFrames = 22.0;  // a comet's flash and shock wave

    bool explosions = true; // aliens' sparks, the rocket's flash and embers
    bool glow = true;       // shots, docking
    bool flame = true;      // the rocket's flame: drawn here in place of the game's (Placement::hide_flame)

    void reset();
    // After each frame of the game.
    void update(const Galaxian& g);
    // Adds the effects at time t (in frames, as frame_count()) to `out`, the
    // picture k times larger, the moving things at `p` (the same placement
    // the picture was drawn with).
    void draw(const Galaxian& g, const Galaxian::Placement& p, double t, int k, std::vector<uint32_t>& out) const;

    // What of the explosions leaves the picture at time t: false when nothing
    // does. Else `out` is the part `box`, light to be added to what is around
    // the picture (premultiplied colours that hide nothing: top byte 0). The
    // part of the box within the picture is what draw() already shows.
    bool spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    size_t sparks() const { return sparks_.size(); }
    size_t bursts() const { return rocket_booms_; } // the rocket seen blowing up (for tests)
    size_t chunks() const { return chunks_.size(); }
    size_t dockings() const { return docks_.size(); }
    size_t puffs() const { return puffs_.size(); }
    size_t grinds() const { return grinds_.size(); }
    int comets_hit() const { return comets_hit_; } // comets seen bursting (for tests)
    int enemies_hit() const { return enemies_hit_; } // other aliens seen bursting with a flash (for tests)
    // Twin aliens parting (two sprites at one place, mirrored, moving apart)
    // seen (for tests).
    int partings() const { return partings_; }
    // The rocket's flame as the board has it: the top of its tiles (picture
    // y) and their column (-1: no flame on the screen).
    static int flame_column(const Galaxian& g);
    // The flames drawn as sprites (a rocket arriving, the two docking): the
    // top of each (picture pixels), its size; with the sprites at sy, sx.
    struct Nozzle { // a flame drawn as sprites: its top, its size
        float x, y, scale;
        bool descending; // the stage coming down to dock
    };
    std::vector<Nozzle> sprite_flames(const Galaxian& g, const std::array<double, 8>& sy, const std::array<double, 8>& sx) const;

    // The rocket's stages docked together (1 to 3; 0: none drawn).
    static int stages(const Galaxian& g);

private:
    template <class C> void draw_explosions(C& to, double t, float F) const;

    struct Spark {
        float x, y;   // start, picture pixels
        float vx, vy; // pixels per frame at the start (slowing down)
        uint32_t colour;
        double born;
        float life; // frames
        bool ember; // the rocket's: cools from white to dark red
        float fall = 0.0f; // pixels a frame², downward
    };
    struct Burst { // the rocket's flash: the main one (scale 1), then smaller blasts going off around it
        float x, y;
        double born;
        float scale = 1.0f;
    };
    struct Chunk { // a hot piece of the rocket: thrown out, falling, trailing fire
        float x, y, vx, vy;
        double born;
        float life;
    };
    std::vector<Chunk> chunks_;
    struct Dock {
        float x, y;
        double born;
    };
    std::vector<Spark> sparks_;
    std::vector<Burst> bursts_;
    struct Blast { // an enemy hit: a flash and a shock wave of its colour
        float x, y;
        double born;
        float scale;       // 1 a comet, smaller for the other aliens
        float r, g, b;     // the flash's tint
    };
    std::vector<Blast> comets_; // enemies hit: flash and shock wave
    std::vector<Dock> docks_;
    struct Puff { // the flame's exhaust: a hot speck blown down and away
        float x, y, vx, vy;
        double born;
        float life;
    };
    std::vector<Puff> puffs_;
    // Twin aliens: two alien sprites drawn at the very same place (a picture
    // and its mirror, one alien twice as big) for a while, then moving
    // apart: sparks fly from the seam, as metal scraping on metal.
    static constexpr int kJoinedFrames = 20; // together this long: twins
    static constexpr float kPartDistance = 14.0f; // apart this far: the scraping stops
    struct Grind { // a spark scraped off: a short streak, falling
        float x, y, vx, vy;
        double born;
        float life;
    };
    std::vector<Grind> grinds_;
    struct Seam { // where twins still touch: hot for a moment
        float x, y;
        double born;
        float heat; // 1 just parted, 0 apart
    };
    std::vector<Seam> seams_;
    std::array<std::array<int, 8>, 8> joined_{};   // frames each pair of sprites has been at one place
    std::array<std::array<int, 8>, 8> parting_{};  // frames since each twin pair began to part (0: not parting)
    int partings_ = 0;
    int comets_hit_ = 0, enemies_hit_ = 0;
    size_t rocket_booms_ = 0;
    int desc_slot_ = -1;                       // the stage coming down to dock: its sprite (-1: none)
    float desc_x_ = 0.0f, desc_y_ = 0.0f;      // its place last frame
    float desc_vx_ = 0.0f;                     // its sideways speed, smoothed
    double desc_moved_ = -1.0;                 // the frame it last moved
    int rocket_still_ = 0;                     // frames the rocket waiting for it (sprite 12) has not moved
    float ship_last_ = -1.0f; // the flame's x last frame (-1: none)
    float ship_vx_ = 0.0f;    // its sideways speed, smoothed (pixels a frame)
    float flicker_ = 0.0f;    // the flame's length, wandering (0..1)
    std::vector<uint32_t> prev_; // the last frame's picture (the alien before it was hit)
    std::array<uint8_t, 0x100> obj_{}; // and its object RAM
    std::array<int, 8> shot_dir_{};    // each shot's last step (its x byte)
    bool valid_ = false;
    int64_t dock_seen_ = -1; // the board's last docking frame already ringed
};

} // namespace ae
