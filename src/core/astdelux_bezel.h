// Asteroids Deluxe's bezel, alive: its painting and its lines. Behind the game, the
// painted rocks float, the near ones more than the far ones, and slide with the ship.
// The painted fighter does what the player's does: it leans into its turns, its engines
// burn, it fires, a halo surrounds it with the shield. The painted explosion flares at
// each hit, a shock pushes the rocks around, and what shines in the game lights them.
// The two other ships come forward while a saucer is there. On the bezel, a pulse of
// light climbs the rails at each shot, another leaves from the height of each hit, the
// crossing bars follow the game's beat, the eight signs are the controls and the
// dangers, and the two rockets at the foot of the rails are launched when all the rocks
// are gone. Ship lost: a shock, a red alarm; the last one: the power goes down.
// Everything but the events is a function of time: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "astdelux.h"
#include "bezel_light.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class AstdeluxBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel, the game in it and the painting behind, in the pixels of its drawing.
    static constexpr float kWidth = 4000.0f, kHeight = 3030.0f;
    static constexpr float kGameX = 720.0f, kGameY = 260.0f, kGameWide = 2560.0f, kGameHigh = 1920.0f;
    static constexpr float kPaintX = 379.0f, kPaintY = 145.0f, kPaintWide = 3242.0f, kPaintHigh = 2027.0f;
    static constexpr float kPaintColumns = 1574.0f, kPaintRows = 984.0f; // its own pixels
    static constexpr float kPaint = 0.30f; // how bright the painting is behind the game
    // The lines: two rails on each side (the left ones, the right ones mirror them),
    // four bars across them, from the edge of the bezel to the opening.
    static constexpr float kRails[2][2] = {{106.0f, 127.0f}, {218.0f, 239.0f}};
    static constexpr float kBars[4][2] = {{1188.0f, 1207.0f}, {1230.0f, 1250.0f}, {1272.0f, 1292.0f}, {1314.0f, 1334.0f}};
    static constexpr float kBarEnd = 379.0f, kRailFoot = 2150.0f;
    static constexpr float kPadFoot = 2294.0f; // where the rocket stands

    // What the painting holds, back to front (astdelux_bezel_pieces.h, made by
    // tools/living_astdelux.py), in its pixels: Edge never moves.
    enum Kind { Rock, Edge, Blast, Raider, Ship };
    struct Piece {
        Kind kind;
        float depth; // 0 far to 1 near
        int x, y, w, h, u, v;
    };
    struct Star {
        float x, y, half;
        Rgb light;
    };
    struct Sign { // on the bezel; then its place in cadre.png
        int x, y, w, h, u, v;
    };
    static std::span<const Piece> pieces();
    static std::span<const Star> stars();
    static constexpr int kSigns = 8; // left then right, from the top
    enum SignName { TurnRight, Fire, Shield, Thrust, Extra, Saucer, Mine, TurnLeft };
    static const Sign& sign(int i); // kSigns: the rocket, on the left

    AstdeluxBezel() { reset(); }
    void reset();
    // After every emulated frame. Times are those of App::display_time(): from
    // the last frame's number to the next one's.
    void update(const AsteroidsDeluxe& a);

    // What shines in the game at time t, in game pixels.
    std::vector<BezelLamp> lamps(double t) const;
    // Where the game is on the bezel: smaller than its opening, as the player has it.
    void place(float x, float y, float w, float h) { game_ = {x, y, w, h}; }
    // Game pixels to the bezel's, to the painting's.
    std::array<float, 2> placed(float x, float y) const;
    std::array<float, 2> painted(float x, float y) const;

    // How a piece of the painting is moved, turned (radians, about its middle), sized
    // and lit (1: as painted).
    struct Pose {
        float dx = 0.0f, dy = 0.0f, turn = 0.0f, size = 1.0f, light = 1.0f;
    };
    Pose pose(size_t piece, double t) const;
    // What the lamps add to the light of the painting at a place of it: 2 at most.
    Rgb flash(const std::vector<BezelLamp>& lamps, float x, float y) const;
    float twinkle(size_t star, double t) const;
    std::array<float, 2> drift(float depth, double t) const; // of all that is that far

    // On the painted fighter, 0 to 1: its engines' fire (and its flicker), its halo.
    float burn(double t) const;
    float flicker(int engine, double t) const;
    float halo(double t) const;
    float chase(double t) const; // the other two ships come forward
    // Its shots, from a gun (0, 1) to the painted explosion: how far, 0 to 1.
    struct Bolt {
        int gun;
        float along;
    };
    std::vector<Bolt> bolts(double t) const;
    // The rings that leave the painted explosion: radius (pixels), strength, colour.
    struct Ring {
        float radius, much;
        Rgb light;
    };
    std::vector<Ring> rings(double t) const;

    // The bezel. How bright its white and orange are left, 0 to 1.
    float dim(double t) const;
    // What is added to them: a rail at a height, a bar at a place across (from the edge
    // of the bezel), a sign, a box of the table of points (0 to 7: the three rocks, the two
    // saucers, the three sizes of mines), a rocket's pad.
    Rgb rail(int side, float y, double t) const;
    Rgb bar(int side, int which, float x, double t) const;
    Rgb lit(int sign, double t) const;
    float points(int box, double t) const;
    // The rockets: how far up from the pad, and how much its engine burns. Then the
    // next one, coming up from below (as far down as `next`; 0: it is there).
    struct Launch {
        float up = 0.0f, fire = 0.0f, next = 0.0f;
        bool gone = false;
    };
    Launch launch(int side, double t) const;
    float power(double t) const; // 0 to 1: it goes down after the last ship
    // For tests.
    int hits() const { return hits_; }
    int launches() const { return launches_; }
    int beats() const { return beats_; }

private:
    // Follows something softly: its last two values.
    struct Soft {
        float was = 0.0f, now = 0.0f;
        void follow(float to, float share) {
            was = now;
            now += (to - now) * share;
        }
        float at(float u) const { return was + (now - was) * u; }
    };
    struct Hit {
        float x, y, size; // game pixels; 0 to 1, over it for the ship
        Rgb light;
        double at;
    };
    struct Glow { // something that shines as it goes: its last two places
        float x0, y0, x1, y1, much, reach;
        Rgb light;
    };
    float between(double t) const;
    float alarm(double t) const;

    std::array<float, 4> game_{kGameX, kGameY, kGameWide, kGameHigh};
    std::vector<Hit> hits_seen_;
    std::vector<double> shots_, beat_at_;
    std::vector<Glow> glows_;
    std::array<uint8_t, AsteroidsDeluxe::kObjects> status_{};
    std::array<std::array<float, 2>, AsteroidsDeluxe::kObjects> at_{};
    std::array<double, 8> points_at_{};
    std::array<float, 2> slide_was_{}, slide_{};
    double dead_, launch_, extra_, started_, turned_[2]; // turned_: last frame it turned right, left
    bool over_ = false, running_ = false, ringing_ = false;
    int hits_ = 0, fired_ = 0, launches_ = 0, beats_ = 0, rocks_ = 0, heading_ = 0, player_ = -1;
    Soft lean_, burn_, halo_, chase_, dark_;
    std::array<Soft, kSigns> signs_{};
    AsteroidsWatcher watch_;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
