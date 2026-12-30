// Moon Cresta's 21:9 bezel is a cockpit over a planet: here it flies. The landscape
// leans and slides as the rocket moves, the two fighters drawn outside fly as its
// wingmen: they fire with it, and each alien shot down is one that they blow up over
// the plain. The dashboard works: the keys of the missile banks go down at each shot,
// each alien lights a number, the levers push the rocket to its side, the needles
// follow its stages, its shots and the aliens. A ship lost is a red alarm, the
// landscape darkens and the fighters break away until the next one; the power goes
// down after the last. A docking: levers forward, a green wave, both fighters roll.
// What shines in the game lights the cockpit. Everything but the events is a function
// of time: a pause holds it still. No light over a large part of it, nor any of its
// lamps, beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "galaxian.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class MoonCrestaBezel {
public:
    using Rgb = std::array<float, 3>;
    using Point = std::array<float, 2>;
    // The bezel, the game in it and the opening it is seen through, in the
    // pixels of its drawing.
    static constexpr float kWidth = 2128.0f, kHeight = 912.0f;
    static constexpr float kGameX = 872.0f, kGameY = 374.0f, kGameWide = 384.0f, kGameHigh = 512.0f;
    static constexpr float kOpenX = 795.0f, kOpenY = 366.0f, kOpenWide = 538.0f, kOpenHigh = 529.0f;
    // dehors.png shows more of the landscape than the windows: it starts there.
    static constexpr float kOutsideX = -56.0f, kOutsideY = -24.0f;
    static constexpr float kHorizon = 335.0f;

    enum Kind : uint8_t { Fighter, Lever, Key, Cell, Light };
    enum Colour : uint8_t { White, Orange, Yellow, Green, Blue };
    struct Piece {
        Kind kind;
        Colour colour;
        int16_t x, y, w, h; // in the bezel
        int16_t u, v;       // in pieces.png
        float turn_x, turn_y;
    };
    static std::span<const Piece> pieces();
    static Rgb rgb(Colour c);

    MoonCrestaBezel() { reset(); }
    void reset();
    // After every emulated frame. Times are those of App::display_time(): from
    // the frame before the last to the last one's number.
    void update(const Galaxian& g);

    // How much of the bezel the screen shows: its left, its top, its right. Framed
    // on the game, the top window is out of sight: the fighters then fly in the side
    // windows, one on each side, and their explosions are there too.
    void look(float left, float top, float right);

    // What shines in the game and lights the cockpit at time t, in game pixels.
    std::vector<BezelLamp> lamps(double t) const;

    // The landscape: where a point of it is seen, what is left of its light
    // there (1 at most), and what the explosions add to it.
    Point drift(float x, float y, double t) const;
    Rgb daylight(double t) const;
    Rgb flash(float x, float y, double t) const;

    // A fighter (0 the large one, 1 the other): its middle, how it leans
    // (radians), its size (1: as drawn).
    struct Pose {
        float x, y, turn, size;
    };
    Pose fighter(int which, double t) const;
    // The laser bolts under way: from the tail to the head, half as wide there.
    struct Bolt {
        Point tail, head;
        float tail_wide, head_wide;
    };
    std::vector<Bolt> bolts(double t) const;
    // The explosions over the plain.
    struct Blast {
        float x, y, size, age; // age: 0 to 1
        Rgb light;
        uint32_t seed;
    };
    std::vector<Blast> blasts(double t) const;

    // How much a light, a number or a key shines: 0 off, 1 as drawn, up to 2.
    float lit(size_t piece, double t) const;
    float pressed(size_t piece, double t) const;   // a key: 0 to 1
    float pushed(size_t piece, double t) const;    // a lever: how far down, in pixels (up: less than 0)
    static constexpr int kDials = 3;
    struct Needle {
        Point middle, tip;
    };
    Needle needle(int dial, double t) const;
    float power(double t) const; // 0 to 1: it goes down after the last ship
    // For tests.
    int aliens_down() const { return kills_; }

private:
    // Follows something: its last two values. Softly, or as a spring does.
    struct Soft {
        float was = 0.0f, now = 0.0f, speed = 0.0f;
        void follow(float to, float share) {
            was = now;
            now += (to - now) * share;
        }
        void spring(float to, float pull, float hold) {
            was = now;
            speed = (speed + (to - now) * pull) * hold;
            now += speed;
        }
        float at(float u) const { return was + (now - was) * u; }
    };
    struct Shot {
        int fighter;
        double at;
        uint32_t id; // of the alien: where it blows up
        bool aimed; // at an alien: it blows up there
        float size;
        Rgb light;
    };
    struct Flash {
        float x, y, size;
        Rgb light;
        double at;
    };
    float between(double t) const;
    float roll(int which, double t) const;
    Point spot(const Shot& s) const;
    void hit(float x, float y, float size, const Rgb& light);

    // The part of each side window that is seen when framed on the game.
    struct Pane {
        float from = 0.0f, wide = 0.0f, top = 0.0f; // from the screen's edge towards the game
        float place(float u) const { return from + wide * u; }
    };
    std::array<Pane, 2> panes_{};
    bool near_ = false;
    std::vector<Shot> shots_;
    std::vector<Flash> flashes_;
    std::array<int, 8> codes_{}, sets_{}; // of the sprites, a frame ago (-1: none)
    std::array<double, 10> keys_{};       // when each was last pressed
    int fired_ = 0, kills_ = 0, enemies_ = 0;
    int level_ = -1; // the farthest wave of the game (-1: no game)
    double cells_from_, kill_at_;         // the numbers count from there; the last one lit
    int cells_ = 0;
    double shot_, dead_, docked_, extra_, wave_;
    bool over_ = false, docking_ = false;
    float ship_ = 112.0f, death_x_ = 112.0f;
    Soft place_, way_, away_, night_, thrust_, heat_, threat_, forward_, dockside_;
    float hot_ = 0.0f;
    GalaxianWatcher watch_;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
