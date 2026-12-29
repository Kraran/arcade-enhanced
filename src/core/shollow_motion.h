// Smooth motion for Satan's Hollow. The board shows 60 pictures a second but
// the game moves its things every other one: each is shown at the mean of its
// places over those two pictures, so it glides at a constant speed, a picture
// late on average, on a grid finer than the game's pixels. A display faster
// than 60 Hz gets the places in between.
//
// The demons turn as they fly, a drawing every eighth of a second or so (18
// for a whole turn, 9 of them the others seen in a mirror): between two of
// them, their wings and head go from the one to the other.
#pragma once

#include "paced_axis.h"
#include "pose_morph.h"
#include "shollow.h"
#include "shollow_fire.h"
#include "shollow_scene.h"

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace ae {

class ShollowMotion {
public:
    using Thing = SatansHollow::Thing;
    static constexpr int kMaxStep = 40;  // pixels at once: farther, a jump cut
    static constexpr double kPace = 2.0; // frames between two moves
    static constexpr int kShortestTurn = 2, kLongestTurn = 10; // frames, from one drawing to the next

    // Fine pixels per game pixel: this picture is twice as fine as the other
    // games' already. Level: the pixel smoothing (scale.h), 0 for none.
    static int factor(int level);

    bool glide = true;        // off: the things at the game's own places
    bool poses = true;        // the demons between two drawings, without the pixel smoothing
    bool aura = false;        // a dark line and a halo of fire around Satan, and the fire he breathes (shollow_fire.h)
    bool hide_blasts = false; // the game's explosions are left out: drawn elsewhere (shollow_fx.h)

    void reset();
    // After every emulated frame.
    void update(const SatansHollow& s);

    struct Slot {
        SatansHollow::Sprite now;
        Thing what = Thing::None;
        bool fresh = false;    // it was something else, or nothing, a frame ago
        uint8_t was = 0;       // the drawing before this one
        uint64_t since = 0;    // the frame it changed
        double turn = 0.0;     // frames the change is shown over; 0: at once
        PacedAxis x, y;
    };
    const std::array<Slot, size_t(SatansHollow::kSlots)>& slots() const { return slots_; }
    struct Place {
        double x = 0.0, y = 0.0; // the top left corner, in pixels
    };
    // Where it is drawn at display time t (in emulated frames, between
    // frame_count() - 1 and frame_count()).
    Place place(const Slot& s, double t) const;

    // The picture, factor(level) times larger, upright. With a painted
    // landscape, ShollowScene::factor(level) times: it takes the place of the
    // game's when that is what the board shows.
    void compose(const SatansHollow& s, double t, int level, std::vector<uint32_t>& out, ShollowScene* scene = nullptr);

    // How far apart two drawings of a demon are as it turns, 0 when they are
    // not of the same one: 1 for neighbours.
    static int steps(uint8_t from, uint8_t to);

    // The fire Satan breathes, in game pixels: from his mouth down to `bottom`.
    struct Fire {
        bool on = false, ground = false;
        float x = 0.0f, top = 0.0f, bottom = 0.0f;
    };
    Fire fire() const { return {breath_.on, breath_.ground, breath_.x, breath_.top, breath_.bottom}; }

    int turns() const { return turns_; } // seen since the start, for the tests

private:
    void follow_breath(bool follows);
    void halo(const SatansHollow& s, double t, int level, int k, std::vector<uint32_t>& out);
    void breath(double t, int k, std::vector<uint32_t>& out);
    void lay(const std::vector<uint8_t>& dots, int side, int left, int top, int w, int h, std::vector<uint32_t>& out);
    const std::vector<uint8_t>& drawing(const SatansHollow& s, uint8_t code, int level, int k);

    std::array<Slot, size_t(SatansHollow::kSlots)> slots_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
    int turns_ = 0;

    // The background, enlarged only when it changes.
    std::vector<uint8_t> colours_, banks_, seen_colours_, seen_banks_;
    std::array<uint32_t, 64> palette_{};
    int back_level_ = -1, back_k_ = 0;
    bool back_painted_ = false; // a landscape was shown: back_ may be an old one
    uint64_t back_frame_ = ~uint64_t(0);
    std::vector<uint32_t> small_, back_;
    std::vector<uint8_t> back_banks_, fine_banks_;
    std::vector<float> near_; // around Satan: how far his nearest dot is
    ShollowFire fire_;
    struct Breath {
        bool on = false, ground = false;
        float x = 0.0f, top = 0.0f, bottom = 0.0f, was = 0.0f; // was: its end a frame ago
        int left = 0, right = 0;                              // on the ground
    } breath_;

    std::map<int, std::vector<uint8_t>> drawings_; // enlarged, by size, level and code
    struct Turn {
        PosePicture from, to;
        PoseWays ways;
    };
    std::map<int, Turn> ways_;
    std::vector<uint32_t> between_;
    std::vector<uint8_t> dots_;
};

} // namespace ae
