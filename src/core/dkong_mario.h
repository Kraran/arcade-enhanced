// Mario's in-between pictures, for Donkey Kong's smooth motion. The game has
// a dozen drawings of him and shows a new one every 3 frames as he walks,
// every 10 up a ladder. Between two drawings, each part of him (a foot, a
// hand, the cap) is moved along: the parts are matched once, dot by dot,
// into a flow, then either drawing is bent along it, whichever is the nearer,
// so that every picture is a whole Mario on a grid finer than the game's.
// The hammer, which the game shows up or in front only, swings in an arc with
// his arm; his legs go on walking meanwhile. When he dies he spins without steps.
#pragma once

#include "dkong.h"

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace ae {

class DonkeyKongMario {
public:
    static constexpr int kSlot = 19;           // his sprite in the game's list
    static constexpr double kSwingFrames = 5.0; // the hammer's, of the 8 the game holds it up or down
    static constexpr uint32_t kClear = 0x01000000u;

    void reset() { valid_ = false; }
    // After every emulated frame, with the frame's sprites.
    void update(const DonkeyKong& dk, const DonkeyKong::SpriteList& list);

    // Whether slot i is the hammer in his hands, drawn with him.
    bool holds(int i) const { return valid_ && i == hammer_slot_; }

    // Draws him with his top left corner at x, y (pixels), at display time t,
    // into the picture k times larger. False: not a drawing known here.
    bool draw(const DonkeyKong& dk, double x, double y, double t, int k,
              std::vector<uint32_t>& out);

    // Then the hammer in his hands, and his arm as it swings: his x, y again,
    // drawn in its own turn, over or under the other sprites as the game has it.
    void draw_hammer(const DonkeyKong& dk, const DonkeyKong::SpriteList& list, double x, double y, double t, int k,
                     std::vector<uint32_t>& out) const;

    // Between two drawings, or swinging, at time t (for the tests).
    bool between(double t) const { return valid_ && (part(pose_, t) < 1.0 || part(swing_, t) < 1.0); }
    // The hammer: 0 up, 1 in front.
    double swing(double t) const;

private:
    using Picture = std::array<uint32_t, 256>;
    struct Flow { // for each dot, where it goes in the other drawing
        std::array<float, 256> x{}, y{};
    };
    struct Pair {
        Flow there, back;
    };
    struct Track { // from one state to another, over some frames
        int from = 0, to = 0;
        double start = -1000.0, length = 1.0;
    };
    static double part(const Track& a, double t);

    Picture picture(const DonkeyKong& dk, int code) const;
    const Pair& pair(const DonkeyKong& dk, int from, int to);
    static Pair match(const Picture& a, const Picture& b);
    static uint32_t bent(const Picture& p, const Flow& f, double u, double x, double y);
    void prepare(const DonkeyKong& dk);
    // One dot of the finer grid, fx, fy from his top left corner, in his drawing facing left.
    void dot(double x, double y, int k, int fx, int fy, uint32_t v, std::vector<uint32_t>& out) const;

    bool valid_ = false;
    bool mirror_ = false;
    int code_ = 0;
    int hammer_slot_ = -1;
    Track pose_, swing_;
    double swing_from_ = 0.0;
    std::map<int, Pair> pairs_;
    size_t prepared_ = 0;
};

} // namespace ae
