// Donkey Kong's 21:9 bezel, alive. The fires, the hammer and what bursts in the
// game light its reliefs, each from the side it is on. Its drawings move: the
// flames of its drums burn, its loads swing, its hearts beat. And they answer
// the game: everything hops and the bezel shakes when Kong lands or falls, its
// Marios jump with Mario, its Kongs thump with Kong, its hammers strike and
// its fireball turns blue while Mario holds the hammer, a red light beats when
// he dies, and the flames go low after the last life.
// Everything but the events is a function of time: a pause holds it still.
// No light of it beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "dkong.h"
#include "dkong_fx.h"
#include "dkong_motion.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class DonkeyKongBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game in it, in the bezel's units.
    static constexpr float kWidth = 8000.0f, kHeight = 3429.0f;
    static constexpr float kGameX = 3174.5f, kGameY = 626.0f, kGameWide = 1641.0f, kGameHigh = 2188.0f;
    enum Kind : uint8_t { Flame, Barrel, Hammer, Heart, Load, Toy, Kong, Mario, Pauline, Fire, BlueFire };
    struct Piece {
        Kind kind;
        int16_t x, y, w, h;   // where it is drawn at rest
        int16_t px, py;       // what it turns about
        int16_t u, v;         // its place in cadre-pieces.png, two units a pixel
        int16_t bu, bv;       // what is behind it, in cadre-fond.png
    };
    // tools/living_dkong.py lists them, the later over the earlier.
    static std::span<const Piece> pieces();

    DonkeyKongBezel() { reset(); }
    void reset();
    // After every emulated frame, and after the effects' update.
    void update(const DonkeyKong& dk);

    // How a piece is held at time t: turned about its point and grown from it, then moved.
    struct Pose {
        float dx = 0.0f, dy = 0.0f, angle = 0.0f, grow = 1.0f;
    };
    Pose pose(size_t piece, double t) const;
    // A flame (the drums' and the fireball's) leans at a height `up` of itself, 0
    // its foot to 1 its tip: how far aside, in units; how much taller it is.
    float lean(size_t piece, float up, double t) const;
    float taller(size_t piece, double t) const;
    // What flies off a drum's flame.
    struct Ember {
        float x, y, size, light;
    };
    static constexpr int kEmbers = 6;
    Ember ember(size_t piece, int n, double t) const;

    // The whole bezel moved, in units.
    struct Shake {
        float x = 0.0f, y = 0.0f;
    };
    Shake shake(double t) const;
    float power(double t) const; // of the flames: 1, low after the last life
    float blue(double t) const;  // 0 to 1: the hammer in his hands
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.80f;
    // What lights it at time t, in game pixels.
    std::vector<BezelLamp> lamps(const DonkeyKongMotion& motion, const DonkeyKongFx& fx, double t) const;

private:
    struct Shock { // Kong hits the ground, a barrel bursts
        double at;
        float strength;
    };
    // The last ones, enough for what overlaps.
    template <size_t N> struct Last {
        std::array<Shock, N> all;
        size_t next = 0;
        void clear() { all.fill({-1.0e6, 0.0f}); }
        void add(double at, float strength) { all[next++ % N] = {at, strength}; }
    };
    float flare(double t) const;

    Last<4> shocks_;  // everything hops
    Last<4> thumps_;  // on Kong's chest
    Last<3> jumps_;   // Mario's
    double dead_, last_dead_, won_, hurry_;
    double held_, dropped_; // the hammer, since when; since when no more
    bool holds_ = false, jumping_ = false;
    int count_ = 0; // of the chest beat
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
