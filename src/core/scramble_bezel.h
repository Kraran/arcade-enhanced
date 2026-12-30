// Scramble's 21:9 bezel, alive: still as its drawing, but when something that
// matters happens in the game, and then only those it is about move. The red
// column beside the screen is the fuel gauge, it blinks when little is left. A
// new sector: the big ship, the little one and the rocket of the seven heads
// surge. A saucer, a rocket in flight or a mystery hit: a soldier fires. The
// ship lost: the tentacles writhe, the seven heads laugh in the dark. The base
// destroyed: gold runs over the drawing, all the soldiers fire. A ship won: the
// flute player plays. What blows up near an edge of the screen lights the
// reliefs from there.
// The rockets on the ground, the player's moves and the time that goes by move
// nothing (Franck's wish for these bezels).
// A function of time but for the events: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "scramble.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class ScrambleBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game in it, in the bezel's units.
    static constexpr float kWidth = 7044.0f, kHeight = 3019.0f;
    static constexpr float kGameX = 2786.0f, kGameY = 607.0f, kGameWide = 1486.0f, kGameHigh = 1981.0f;
    // The recess around it: where its walls start, and its rim (left, top, right, bottom).
    static constexpr float kFloor[4] = {2770.0f, 590.0f, 4288.0f, 2624.0f}, kRim[4] = {2630.0f, 468.0f, 4434.0f, 2852.0f};
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.90f;
    static constexpr uint16_t kFuel = 0x4105; // 255: full
    static constexpr int kLowFuel = 48;

    ScrambleBezel() { reset(); }
    void reset();
    // After every emulated frame.
    void update(const Scramble& s);

    // How bright the drawing is: less while a ship is lost.
    float light(double t) const;
    // What lights the reliefs at time t, in game pixels.
    std::vector<BezelLamp> lamps(double t) const;
    // How much the paint glows at a place of the bezel.
    Rgb glow(float x, float y, double t) const;

    // The column: how full, how much it is a gauge (0: as drawn) and how much its
    // alarm shines.
    struct Gauge {
        float level, shown, alarm, surge;
    };
    Gauge gauge(double t) const;
    static constexpr float kColumnLeft = 5082.0f, kColumnRight = 5196.0f, kColumnTop = 1180.0f, kColumnBottom = 2190.0f;
    static constexpr float kFaceTop = 790.0f, kFaceBottom = 990.0f; // the one on it, above

    // The eyes of the seven heads.
    static constexpr int kHeads = 7;
    struct Eye {
        float x, y, size, much;
    };
    std::array<Eye, 2> eyes(int head, double t) const;

    // The end of a soldier's gun, when he fires.
    static constexpr int kGuns = 3;
    struct Muzzle {
        float x, y, dx, dy, much;
    };
    Muzzle muzzle(int gun, double t) const;

    // The flute's.
    struct Note {
        float x, y, turn, alpha;
        int kind;
    };
    std::vector<Note> notes(double t) const;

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

    // For the tests: what was seen.
    int salvos() const { return salvos_; }
    int surges() const { return surges_; }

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
    struct Burst {
        float x, y; // game pixels
        Scramble::Blast::Kind kind;
        double born;
    };
    float between(double t) const;
    float surge(double t) const;
    float agony(double t) const;
    float joy(double t) const;
    void fire(double now);

    std::vector<Burst> bursts_;
    std::array<Last<2>, size_t(kGuns) + 1> shots_; // the last one: the green one beside the screen
    double sector_, dead_, base_, bonus_, tank_, fired_;
    bool last_ = false; // the ship lost was the last one
    Soft fuel_, shown_, low_;
    int next_gun_ = 0, salvos_ = 0, surges_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
