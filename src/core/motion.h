// Smooth motion: the 1978 game moves its sprites in coarse steps (an invader
// moves 2 pixels once every 55 frames or so, the shots and the saucer every
// third frame). This module finds the moving sprites in each frame, takes them
// out of the picture and draws them back at a position that glides between
// their steps, on a finer grid than the game's pixels.
//
// Sprites are found by matching the picture against the bitmaps the game is
// drawing (read from the user's ROM at run time), near the positions the game
// keeps in its RAM. Anything that does not match exactly is left untouched,
// so the game itself always stays exact: only the picture changes.
#pragma once

#include "machine.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ae {

// Minimum cost assignment of every row to a distinct column (rows <= cols,
// Hungarian algorithm): the column of each row. Shared with Pac-Man's poses.
std::vector<int> min_cost_assignment(const std::vector<std::vector<double>>& cost);

class MotionSmoother {
public:
    static constexpr int kW = Machine::kScreenWidth;
    static constexpr int kH = Machine::kScreenHeight;

    // Tracked objects: 55 invaders, 3 invader shots, the saucer, the player
    // and the player's shot.
    static constexpr int kInvaders = 55;
    static constexpr int kSlots = kInvaders + 6;
    static constexpr int kMaxW = 24, kMaxH = 8;

    void reset();

    // In-between poses: an invader changing pose (legs in, legs out) is
    // shown morphing from one to the other while it glides, each lit pixel
    // travelling to a pixel of the new pose. On by default.
    void set_morph(bool on) { morph_ = on; }

    // Explosions, animated (invaders, the player's cannon, the saucer, the
    // shots' impacts, pieces knocked off the shields): the
    // sprite turns into the explosion, which then bursts into debris that fly
    // apart and fade. The cannon's two explosion pictures morph into each
    // other and throw sparks; the saucer's score dissolves in. On by default.
    void set_bursts(bool on) { bursts_ = on; }
    enum BurstKind {
        kBurstInvader,
        kBurstPlayer,
        kBurstSaucer,
        kBurstPlayerShot, // the player's shot blowing up (top of the screen, a shield, a shot)
        kBurstShot0,      // the three invader shots blowing up
        kBurstShot1,
        kBurstShot2,
        kBurstKinds
    };
    // Pieces of shield knocked off, flying (for tests).
    int shield_debris() const { return int(debris_.size()); }
    // True while an explosion is being animated (for tests).
    bool burst_active(double t) const;
    bool burst_active(double t, int kind) const;

    // Call after every emulated frame, with the picture from render_mono().
    void update(const Machine& m, const uint8_t* image);

    // Picture shown at display time `t`, counted in emulated frames:
    // frame_count() shows the latest frame, frame_count() - 1 + a shows a
    // point between the last two (a in 0..1). `out` gets a picture
    // canvas_factor(level) times larger than the game, one byte per pixel,
    // with the pixel smoothing `smooth_level` applied (see scale.h).
    void compose(const uint8_t* image, double t, int smooth_level, std::vector<uint8_t>& out);

    // What of the explosions left the picture just composed, as
    // MoonCrestaFx::spill (light only), for the same `smooth_level`.
    // `colour` gives the light of the picture's pixel (x, y): a piece has
    // that of the nearest one.
    bool spill(int smooth_level, uint32_t (*colour)(int palette, int x, int y), int palette, std::vector<uint32_t>& out,
               SpillBox& box) const;

    // Size of the composed picture: at least 3 to 4 sub-steps per game pixel.
    static int canvas_factor(int smooth_level);

    // Number of sprites found in the last frame (for tests and statistics).
    int found() const;

    struct Pos {
        double x, y;
    };
    // Where slot `i` is drawn at time t (top-left corner, game pixels), and
    // where the game has it. For tests.
    bool seen(int i) const { return tracks_[size_t(i)].seen; }
    Pos shown_at(int i, double t) const { return tracks_[size_t(i)].at(t); }
    Pos true_pos(int i) const {
        return {double(tracks_[size_t(i)].x), double(tracks_[size_t(i)].y)};
    }

    // A sprite found in the picture: top-left corner (y down) and bitmap.
    struct Found {
        bool ok = false;
        int x = 0, y = 0, w = 0, h = 0;
        std::array<uint8_t, kMaxW * kMaxH> bits{};
    };

private:
    struct Track {
        bool seen = false;
        uint64_t frame = 0; // last frame where it was found
        int x = 0, y = 0, w = 0, h = 0;
        std::array<uint8_t, kMaxW * kMaxH> bits{};
        // Glide from (fx, fy) at time t0 to (tx, ty) at t0 + dur.
        double fx = 0, fy = 0, tx = 0, ty = 0, t0 = 0, dur = 1;
        uint64_t last_move = 0;
        // Pose change: from `from_bits` to `bits` between m0 and m0 + mdur.
        bool morphing = false;
        std::array<uint8_t, kMaxW * kMaxH> from_bits{};
        double m0 = 0, mdur = 1;
        // Last time it was seen: frame and where it was shown then.
        uint64_t lost_frame = 0;
        Pos lost_pos{0, 0};

        Pos at(double t) const;
    };

    // A pixel's trip from one pose to the other, in sprite pixels.
    struct Trip {
        int8_t fx, fy, tx, ty;
    };
    const std::vector<Trip>& trips(const uint8_t* from, const uint8_t* to, int w, int h);

    // An invader explosion: born at frame `start` where the game draws it,
    // shown by the game until `gone` (0 while it is still there).
    // `bits` is the picture the game shows now; when it swaps pictures, the
    // previous one is `prev_bits`, swapped at frame `changed`.
    struct Burst {
        bool active = false, in_game = false, has_from = false;
        uint64_t start = 0, gone = 0, last = 0, changed = 0;
        double change_dur = 5.0;
        int x = 0, y = 0, w = 0, h = 0;
        std::array<uint8_t, kMaxW * kMaxH> bits{}, first_bits{}, prev_bits{}, from_bits{};
        Pos from{0, 0};
    };
    std::array<Burst, kBurstKinds> bursts_list_{};
    bool bursts_ = true;
    void update_bursts(const Machine& m, const uint8_t* image, uint64_t frame);
    void update_burst(int kind, const Found& f, uint64_t frame, int from_slot, int to_slot);
    void draw_burst(int kind, double t, int smooth_level, std::vector<uint8_t>& out);
    void dissolve_score(double t);
    void morph_into(const uint8_t* from, const uint8_t* to, int w, int h, double a);

    // Shields: how long each pixel has been lit, to tell a shield pixel
    // knocked off from a sprite passing by; and the pieces flying off.
    struct Debris {
        float x, y;
        uint64_t born;
        uint32_t seed;
    };
    std::vector<uint8_t> lit_age_;
    std::vector<Debris> debris_;
    void update_shields(const uint8_t* image, uint64_t frame);
    void draw_shield_debris(double t, int K, std::vector<uint8_t>& out);
    void stamp(const uint8_t* bits, int w, int h, Pos p, int smooth_level, std::vector<uint8_t>& out);
    void dot(double x, double y, int K, std::vector<uint8_t>& out);
    std::vector<Pos> spilt_; // pieces that left the picture just composed

    std::array<Track, kSlots> tracks_{};
    bool morph_ = true;
    std::array<uint8_t, kMaxW * kMaxH> mid_{};
    std::map<std::string, std::vector<Trip>> trips_; // by pair of poses
    std::vector<uint8_t> background_, smoothed_, sprite_, sprite_smoothed_;

    // Glides last the time between the object's last two steps, within
    // [min_interval, max_interval]; first_interval for its first step.
    void track(int slot, const Found& f, uint64_t frame, int first_interval, int min_interval, int max_interval);
};

} // namespace ae
