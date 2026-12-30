// Galaxian's 21:9 bezel, alive. The drawing is in black and white and stays so: its
// colours only come from the game. Its planets turn, lit by the screen, which is
// their sun: dots all around them come out where there is light. An explosion lights
// the side they turn to it, in its colour. Each alien that leaves the swarm sends a
// comet of its colour along one of the drawn trails, on its side. A flagship shot
// down sends a golden wave through the stars, a new swarm launches all the comets
// and the stars rush by. When the ship is lost, a wave shakes the planets and their
// sun goes out; it rises again with the next ship. The stars run down with the game's.
// Everything but the events is a function of time: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "galaxian.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class GalaxianBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game in it, in the pixels of its drawing.
    static constexpr float kWidth = 4096.0f, kHeight = 1755.0f;
    static constexpr float kGameX = 1519.0f, kGameY = 295.3f, kGameWide = 1066.2f, kGameHigh = 1421.8f;
    static constexpr float kEdge = 38.0f; // the recess around the opening, its lip included
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.90f;

    // What the drawing holds (galaxian_bezel_pieces.h, made by tools/living_galaxian.py).
    struct Planet {
        float x, y, r;
        float ring, ring_wide, slope; // half the ring's length and width (0: none), radians
    };
    struct Surface { // of a planet, in planetes.png
        float r, x, y, w, h, turn;
    };
    static constexpr int kJoints = 28;
    struct Trail { // of a comet: its place in cometes.png, its line from the foot to the tip
        float top, length, half;
        std::array<std::array<float, 2>, kJoints> line;
    };
    static std::span<const Planet> planets();
    static std::span<const Trail> trails();

    GalaxianBezel() { reset(); }
    void reset();
    // After every emulated frame. Times are those of App::display_time(): from
    // the last frame's number to the next one's.
    void update(const Galaxian& g);

    // What shines in the game and lights the bezel at time t, in game pixels.
    std::vector<BezelLamp> lamps(double t) const;

    // A planet: where it is, how far it has turned (0 to 1), and what lights it:
    // directions towards each light (x right, y down, z to the eye).
    static constexpr int kLayers = 5; // of its surface's dots
    struct Light {
        float x, y, z;
        Rgb light;
    };
    struct Ball {
        float x, y, r, turned;
        std::vector<Light> lights;
    };
    Ball ball(size_t planet, double t, const std::vector<BezelLamp>& lamps) const;
    // The light on a point of its surface that faces (x, y, z).
    static Rgb lit(const Ball& b, float x, float y, float z);
    // The grey of its body under the dots.
    static Rgb shade(const Ball& b, float x, float y, float z);
    // How much of each layer's dots that light brings out.
    static std::array<float, kLayers> dots(const Rgb& light);
    // A ring's light, at an angle on it (0 to a turn).
    Rgb ring(size_t planet, float angle, double t, const std::vector<BezelLamp>& lamps) const;

    // The light of a trail at a place along it (0: its foot, 1: its tip).
    Rgb trail(size_t which, float along, double t) const;
    // The comets under way: where, how bright, their colour.
    struct Comet {
        size_t trail;
        float along, much;
        Rgb light;
    };
    std::vector<Comet> comets(double t) const;

    // The stars, over the whole bezel.
    struct Star {
        float x, y, size, tail;
        Rgb light;
    };
    static constexpr int kStars = 4800;
    Star star(int which, double t) const;

    // How much of the planets' sun is out (1: none of it is left).
    float eclipse(double t) const;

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
    // Something that goes on, faster or slower.
    struct Course {
        double was = 0.0, now = 0.0;
        void go(double step) {
            was = now;
            now += step;
        }
        double at(float u) const { return was + (now - was) * double(u); }
    };
    struct Flash {
        float x, y;
        Rgb light;
        int kind; // 0 an alien, 1 a flagship, 2 the ship
        double at;
    };
    struct Flight {
        size_t trail;
        double at;
        float frames, much;
        Rgb light;
    };
    // A wave that runs through the bezel from a place in it.
    struct Wave {
        float x, y, force;
        Rgb light;
        double at;
    };
    static float wave_at(const Wave& w, float x, float y, double t); // 0 to 1: it is passing there
    float between(double t) const;
    void launch(size_t trail, double at, const Rgb& light, float frames, float much);
    size_t free_trail(float x) const; // on that side (game pixels), the one unused for longest

    std::vector<Flash> flashes_;
    std::vector<Flight> flights_;
    std::vector<Wave> waves_;
    std::vector<double> last_flight_;
    std::array<int, 8> codes_{}, sets_{}; // of the sprites, a frame ago (-1: none)
    std::array<std::array<float, 2>, 8> places_{};
    double shot_, dead_, new_swarm_, extra_, wander_;
    float shot_x_ = 112.0f;
    bool over_ = false;   // the ship lost was the last one
    int aliens_ = -1;
    bool cleared_ = false;
    Soft speed_, sun_;    // of the stars, the planets' sun gone (0 to 1)
    Course sky_, spin_;
    GalaxianWatcher watch_;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
