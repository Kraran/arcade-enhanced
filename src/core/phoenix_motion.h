// Smooth motion for Phoenix, on PhoenixFx's finer grid. The game moves its
// birds by steps and changes their pictures at the same time: a small bird
// in the formation moves 2 pixels and beats its wings once every 8 frames
// (its four poses are also its four pre-shifted pictures), a diving bird
// steps every 2 to 4 frames, a bomb 4 pixels every 4 frames; the big birds
// of waves 3 and 4 are drawn in the background tiles and step 2 to 4 pixels
// every 2 frames, new wings each time; the whole background (stars, big
// birds, the mothership) scrolls down by 1 pixel every 1 to 4 frames.
//
// Each thing on screen (a group of foreground pixels, or of background
// pixels of tiles 80 and over) is followed from frame to frame. When its
// picture changes (it moved, its wings changed), the move is found (the
// shift that lays most of the old picture on the new one) and the thing
// glides there over the time the old picture stayed, the pixels that
// change (its wings) fading from the old picture into the new one on the
// way: shown at most one step behind the game, exactly the game's pictures
// at both ends. The background glides between its
// scroll positions the same way.
#pragma once

#include "phoenix.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace ae {

class PhoenixMotion {
public:
    static constexpr int kW = Phoenix::kScreenWidth, kH = Phoenix::kScreenHeight;

    void reset();
    // After each frame of the game (t = frame_count()); ship_dying: the
    // ship's explosion drawn in the background's ship lines is not a thing.
    void update(const Phoenix& p, double t, bool ship_dying);

    // A pixel travelling from one picture to the other (game pixels; the
    // background's in its layer, see Shown::y_shift).
    // Pixels on both pictures travel with the whole picture (sx, sy: its
    // move); the ones that change go from (fx, fy) to (tx, ty) (kMorph: the
    // wings beating) or fade out of the old picture or into the new one,
    // moving with it. A new pose (little in common): the old picture moves
    // half way, the new one the rest (kFirstHalf, kSecondHalf).
    enum Kind : uint8_t { kTravel, kFadeOut, kFadeIn, kMorph, kFirstHalf, kSecondHalf };
    struct Trip {
        int16_t fx, fy, tx, ty;
        uint32_t from_rgb, to_rgb;
        int8_t sx, sy;
        uint8_t kind;
    };
    // A thing between two pictures at time t: u in (0, 1) along its trips,
    // its layer, and the pixels of its current picture (to take away).
    struct Shown {
        const std::vector<Trip>* trips;
        float u;
        bool background;
        const std::vector<int32_t>* pixels; // y * kW + x
        float y_shift;                      // to add to the trips' y (the background's scroll)
        float lead_x, lead_y;               // to add to every place (see kLead)
        // A new pose that is the old one turned (a diving bird): the old
        // picture (kFirstHalf) turns by u * turn about its centre (from_cx,
        // from_cy) and the new one (kSecondHalf) from -(1 - u) * turn about
        // its own, the centre gliding from one to the other. 0: no turn.
        float turn;
        float from_cx, from_cy, to_cx, to_cy;
    };
    // A thing glides from where it was to where it is, half a step ahead:
    // as far behind the game as ahead of it (half a step at most) while it
    // keeps going, rather than a whole step behind.
    static constexpr float kLead = 0.5f;
    // The things in between at time t (time as frame_count(); the screen may
    // be up to a frame behind the game).
    std::vector<Shown> shown(double t) const;
    int moving(double t) const;
    // How far the thing under an upright pixel is drawn from where the game
    // has it at time t (game pixels; false if none).
    bool offset(int x, int y, double t, float& ox, float& oy) const;
    // The background's offset at time t (game pixels, down), between its
    // scroll positions.
    float scroll_offset(double t) const;

    static float progress(double t, double start, double frames);

    // The mothership's purple belt (a line of background tiles 60-6F
    // between 5C and 5D): the game turns it by redrawing it 4 pixels on
    // every 8 frames. Its screen lines (y0, 8 of them, before the scroll's
    // glide) and columns (x0 to x1, pixels), and how far it is drawn from
    // the game's place at time t (pixels, right); false if none.
    bool belt(double t, int& y0, int& x0, int& x1, float& offset) const;
    static constexpr int kBeltPeriod = 16; // its pattern: two tiles

private:
    struct Thing {
        std::vector<int32_t> px;   // its pixels (y * kW + x), this frame
        std::vector<uint32_t> rgb; // their colours
        float x = 0, y = 0;        // centre
        int x0 = 0, y0 = 0;        // top-left (the background's: in its layer)
        int lift = 0;              // the layer's y of the screen's top (the scroll)
        uint64_t shape = 0;        // its picture, relative to its top-left
        bool background = false;
        // The change being shown: from the last picture to this one.
        double step_t = -1e9, frames = 0;
        float dx = 0, dy = 0;      // the centre's move
        std::vector<Trip> own;     // the trips, placed
        float turn = 0, from_cx = 0, from_cy = 0, to_cx = 0, to_cy = 0;
    };
    std::vector<Thing> things_;
    static bool showing(const Thing& k, double t);
    std::vector<int16_t> owner_; // each pixel's thing (-1 none)
    // Trips between two pictures, relative to the old one's top-left:
    // cached, the game shows the same few pictures again and again.
    struct Rel {
        int8_t fx, fy, tx, ty;
        uint32_t from_rgb, to_rgb;
        int8_t sx, sy;
        uint8_t kind;
    };
    struct Set {
        std::vector<Rel> rel;
        float turn = 0.0f;                 // radians, a new pose (see Shown::turn)
        float acx = 0, acy = 0, bcx = 0, bcy = 0; // the two pictures' centres (from the old one's top-left)
    };
    std::unordered_map<uint64_t, Set> cache_;
    const Set& rel_trips(const Thing& a, const Thing& b);

    int scroll_ = -1, scroll_from_ = 0;
    struct Belt {
        int row = -1, x0 = 0, x1 = 0;     // layer tile row, pixel columns
        std::vector<uint32_t> pixels;     // its 8 lines as last seen
        uint64_t look = 0;                // its tiles
        double step_t = -1e9, frames = 0;
        int step = 0;                     // its last move (pixels, right)
    } belt_;
    void follow_belt(const Phoenix& p, double t);
    double scroll_t_ = -1e9, scroll_frames_ = 0, scroll_last_ = -1e9;

    std::vector<Thing> find(const Phoenix& p, bool ship_dying) const;
};

} // namespace ae
