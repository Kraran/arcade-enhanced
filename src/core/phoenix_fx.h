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
#include "phoenix_motion.h"
#include "phoenix_sky.h"
#include "spill.h"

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
    // Smooth motion (PhoenixMotion): birds glide and beat their wings
    // between the game's pictures, the background scrolls smoothly.
    bool motion = true;
    // The game's space (its background, or in waves 3-5 its stars) left
    // out for a painted sky (built kFactor pixels per game pixel), put
    // where the picture is black (paint_sky).
    bool sky = false;
    const PhoenixSky* sky_picture = nullptr;

    void reset();
    // After each frame of the game.
    void update(const Phoenix& p);
    // The picture at time t (in frames, as frame_count()), kFactor times
    // larger; with sky, where the painted sky goes (1) in sky_mask.
    void compose(const Phoenix& p, double t, std::vector<uint32_t>& out, std::vector<uint8_t>* sky_mask = nullptr) const;
    // The painted sky (sky_picture) put in there, at time t (after any
    // persistence: the trails over it let it through).
    void paint_sky(std::vector<uint32_t>& out, const std::vector<uint8_t>& mask, double t) const;

    // What of the explosions leaves the picture at time t, as
    // MoonCrestaFx::spill (the halves of a big bird hide what is under them).
    bool spill(double t, std::vector<uint32_t>& out, SpillBox& box) const;

    size_t sparks() const { return sparks_.size(); }
    size_t blasts() const { return blasts_.size(); }
    size_t halves() const { return halves_.size(); } // big birds' halves parting
    // Things between two pictures at time t.
    int gliding(double t) const { return motion_.moving(t); }
    const PhoenixMotion& smooth() const { return motion_; }
    // The painted sky's place at time t (Phoenix::sky_rows, gliding at a
    // steady speed between the game's steps, half a line behind).
    double sky_rows(double t) const;

    // Tiles of the game's own explosions, hidden with ours: a bird's burst
    // and its sparks, and in the ship's lines while it blows up, its debris.
    static bool hidden_tile(uint8_t code, int line, bool ship_dying);

private:
    void draw_explosions(SpillCanvas& to, double t) const;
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
    // A big bird's two halves (the game's tiles C4-C5/D4-D5 and C6-C7/D6-D7,
    // jumping 8 pixels apart every 4 frames): ours, taken from the game's
    // picture as they appear, glide apart, tilt, burn along the tear and
    // crumble into embers, the torn edge first.
    struct Half {
        float x0, y0;   // centre at the start, game pixels
        int dir;        // -1 left, +1 right
        double born;
        int w, h;
        std::vector<uint32_t> rgb;  // 0 where empty
        std::vector<float> edge;    // pixels from the torn edge
        std::vector<float> breaks;  // age (frames) the pixel crumbles at
    };
    static constexpr double kHalfFrames = 46.0;
    static void half_place(const Half& h, double age, float& x, float& y, float& angle);
    void split(const Phoenix& p, float x, float y, double t);
    std::vector<Half> halves_;
    std::vector<Spark> sparks_;
    std::vector<Blast> blasts_;
    std::vector<uint32_t> prev_;     // the last frame's picture
    std::vector<uint8_t> prev_code_; // its foreground codes (0 where transparent)
    uint64_t seed_ = 0x5EEDu;
    double ship_t_ = -1e9; // when the ship blew up (the screen flash)
    // The force field (with the light effects): the game flickers between
    // the green shielded ship (E4-E7) and the red one, and draws its rings
    // (E8-FF) every other 4 frames. Ours: the red ship (as last seen), in
    // a steady bubble of energy that opens, shimmers and bursts.
    bool shield_was_ = false;
    double shield_t0_ = -1e9;            // when it came up
    std::vector<uint32_t> ship_pic_;     // the ship's lines (26-29) last seen unshielded (0: nothing)
    float shield_x_ = 0.0f;

    void burst(const Phoenix& p, float x, float y, int kind, double t);
    void shield_bubble(std::vector<uint32_t>& out, double t) const;
    static constexpr float kShieldRadius = 15.0f; // game pixels

    PhoenixMotion motion_;
    // The sky's glide: a place moving at a steady speed (lines a frame),
    // drawn gently to the game's (whose steps come every 1 or 2 frames).
    int sky_rows_ = -1;
    double sky_t_ = 0.0, sky_e_ = 0.0, sky_v_ = 0.0;
    double sky_pace_ = 0.0;  // the game's steps, lines a frame
    double sky_err_ = 0.0;   // how far behind it, smoothed
    bool sky_own_ = false;   // drifting on its own (waves 3-5)
    static constexpr double kSkyDrift = 0.25; // lines a frame, waves 3-5
    static constexpr double kSkyPaceGain = 0.03, kSkyPull = 0.08;
};

} // namespace ae
