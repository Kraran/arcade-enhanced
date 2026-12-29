// Berzerk's 21:9 bezel, alive. What shines in the game (shots, robots blowing
// up, electric walls, Evil Otto) lights its reliefs, each from the side it is
// on. Its drawing plays the scene it shows: an eye slides along the visor of
// each of its robots, in the colour of the room's, and goes out as they are
// destroyed; the hero's laser fires with the player's; the robot it hits
// recoils and the rays burst when one blows up; those far away walk; the big
// fist strikes when the player dies; the man's eyes follow the player. When
// Evil Otto comes, all the robots look at the player and walk faster.
// Everything but the events is a function of time: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "berzerk.h"
#include "berzerk_fx.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class BerzerkBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game in it, in the bezel's units.
    static constexpr float kWidth = 8000.0f, kHeight = 3429.0f;
    static constexpr float kGameX = 2756.0f, kGameY = 788.0f, kGameWide = 2520.0f, kGameHigh = 1890.0f;
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.78f;

    BerzerkBezel() { reset(); }
    void reset();
    // After every emulated frame, and after the effects' update.
    void update(const Berzerk& b, const BerzerkFx& fx);

    // What lights the reliefs at time t, in game pixels.
    std::vector<BezelLamp> lamps(const Berzerk& b, const BerzerkFx& fx, double t) const;
    // How much the rays, the fire and the explosion of the drawing glow at a
    // place of the bezel.
    Rgb glow(float x, float y, double t) const;

    // The eye behind a robot's visor.
    struct Eye {
        float x, y, size;
        Rgb light;
    };
    static constexpr int kEyes = 5;
    Eye eye(int robot, double t) const;

    // The hero's laser, from the gun to the robot: where the shot is on it, 0
    // to 1 (over: gone), and how much its end shines.
    static constexpr float kGun[2] = {2508.0f, 2050.0f}, kTarget[2] = {2088.0f, 760.0f};
    static constexpr float kGunWide = 58.0f, kTargetWide = 11.0f; // of the drawn ray
    float shot(double t) const;
    float impact(double t) const;

    // The drawing is moved here and there: pulls, each on what is around its
    // middle, whole up to `firm` of its reach, less and less further.
    struct Pull {
        float x, y, rx, ry, firm;
        float dx = 0.0f, dy = 0.0f, grow = 0.0f, turn = 0.0f;
    };
    std::vector<Pull> pulls(double t) const;
    // Where a point of the drawing goes.
    static std::array<float, 2> moved(const std::vector<Pull>& pulls, float x, float y);
    // The parts of the bezel where something may move, and how finely.
    struct Patch {
        float x, y, w, h;
        int columns, rows;
    };
    static std::span<const Patch> patches();

private:
    // The last ones, enough for what overlaps.
    template <size_t N> struct Last {
        std::array<double, N> at;
        size_t next = 0;
        void clear() { at.fill(-1.0e6); }
        void add(double t) { at[next++ % N] = t; }
    };
    // Follows something softly: its last two values.
    struct Soft {
        float was = 0.0f, now = 0.0f;
        void follow(float to, float share) {
            was = now;
            now += (to - now) * share;
        }
        float at(float u) const { return was + (now - was) * u; }
    };
    float between(double t) const;
    float voice(double t) const;

    Last<4> shots_, left_hits_, right_hits_, robot_shots_;
    double dead_, last_dead_, cleared_;
    std::array<Soft, kEyes> eyes_;
    Soft otto_, speech_, wall_, look_x_, look_y_;
    double walk_ = 0.0, walk_was_ = 0.0; // steps of the far robots
    Rgb colour_{};                       // the room's robots'
    int robots_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
