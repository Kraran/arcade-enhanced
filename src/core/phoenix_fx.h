// Light effects for Phoenix, drawn over the game's own picture on a grid
// kFactor times finer: birds bursting into sparks of their own colours with
// a flash and a shock ring, big birds and the mothership blowing up in
// several bursts, the ship's explosion (a flash over the screen, a fireball,
// its pieces falling, embers); halos around the shots, the birds' bombs and
// the force field. With the explosions, the game's own bursts (tiles C0-C3,
// C8-CD, D8-DD, the ship's debris) are hidden: ours replace them.
// Everything comes from the picture and the work RAM (Phoenix::watch); the
// game itself is untouched.
#pragma once

#include "phoenix.h"

#include <cstdint>
#include <vector>

namespace ae {

class PhoenixFx {
public:
    static constexpr int kFactor = 4;
    static constexpr double kSparkFrames = 36.0;  // a spark's longest life
    static constexpr double kBlastFrames = 26.0;  // a bird's flash and ring
    static constexpr double kShipFrames = 70.0;   // the ship's explosion
    static constexpr double kMotherFrames = 64.0; // the mothership's (the game's phase 6)

    bool explosions = true; // bursts, the game's own hidden
    bool glow = true;       // halos: shots, bombs, force field
    // Smooth motion: the game moves its birds and bombs by steps of 2 to 4
    // pixels every 2 to 8 frames (the shot and the ship move every frame).
    // A thing that keeps stepping at a steady pace glides from one place to
    // the next over the time of a step, a quarter pixel at a time (it is
    // shown at most one step behind).
    bool motion = true;

    void reset();
    // After each frame of the game.
    void update(const Phoenix& p);
    // The picture at time t (in frames, as frame_count()), kFactor times larger.
    void compose(const Phoenix& p, double t, std::vector<uint32_t>& out) const;

    size_t sparks() const { return sparks_.size(); }
    size_t blasts() const { return blasts_.size(); }
    // Things gliding at time t, and the offset of the one under an upright
    // pixel (game pixels; 0 if none).
    int gliding(double t) const;
    bool glide_offset(int x, int y, double t, float& ox, float& oy) const;

    // Tiles of the game's own explosions, hidden with ours: a bird's burst
    // and its sparks, and in the ship's lines while it blows up, its debris.
    static bool hidden_tile(uint8_t code, int line, bool ship_dying);

private:
    struct Spark {
        float x, y;   // start, game pixels
        float vx, vy; // pixels per frame at the start (slowing down)
        uint32_t colour;
        double born;
        float life;   // frames
        float size;   // radius, game pixels
        float fall;   // pixels per frame² (pieces falling)
    };
    struct Blast {
        float x, y;
        double born;
        int kind;     // as Phoenix::Blast (0 small bird, 1 mothership, 2 ship, 3 big bird)
        float scale;
        uint32_t colour; // the flash's tint (the bird's colours)
    };
    std::vector<Spark> sparks_;
    std::vector<Blast> blasts_;
    std::vector<uint32_t> prev_;     // the last frame's picture
    std::vector<uint8_t> prev_code_; // its foreground codes (0 where transparent)
    uint64_t seed_ = 0x5EEDu;
    double ship_t_ = -1e9; // when the ship blew up (the screen flash)

    void burst(const Phoenix& p, float x, float y, int kind, double t);

    // The things on screen (groups of foreground pixels), followed from
    // frame to frame.
    struct Track {
        float x = 0, y = 0;  // centre of its pixels
        int n = 0;           // its pixels
        double step_t = -1e9; // when it last moved
        float dx = 0, dy = 0, pdx = 0, pdy = 0; // its last two steps
        int period = 0, prev_period = 0;        // frames between them
    };
    std::vector<Track> tracks_;
    std::vector<int16_t> owner_; // for each pixel of this frame, its track (-1: none)
    bool glides(const Track& k, double t) const;
    void follow(const Phoenix& p, double t);
};

} // namespace ae
