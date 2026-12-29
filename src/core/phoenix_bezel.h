// Phoenix's 21:9 bezel, alive. Its three birds fly: they beat their wings, hover,
// look at the player's ship, and now and then a small one dives at the player's eyes.
// They answer the game: one is shaken and sheds embers with each bird shot down, all
// shriek and spread their wings when the ship is hit, and when a wave is over they
// burst into flames, burn away and are born again, as the phoenix is. The stars run
// down the bezel with the game's, and rush by between two waves. The logo's glow
// tells the force field, the mothership, a death; the instruction card lights the
// line that says what has just happened. What shines in the game lights them all.
// Everything but the events is a function of time: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "phoenix.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class PhoenixBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game in it, in the bezel's units.
    static constexpr float kWidth = 3738.0f, kHeight = 1602.0f;
    static constexpr float kGameX = 1314.5f, kGameY = 62.0f, kGameWide = 1107.0f, kGameHigh = 1478.0f;
    static constexpr float kWall = 48.0f; // the recess around the game
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.86f;

    PhoenixBezel() { reset(); }
    void reset();
    // After every emulated frame. Times are those of App::display_time(): from
    // the last frame's number to the next one's.
    void update(const Phoenix& p);

    // What lights the bezel at time t, in game pixels.
    std::vector<BezelLamp> lamps(double t) const;

    // A bird: its drawing is bent. Points of it are given from its middle and the
    // top of its head, at the big one's size.
    static constexpr int kBirds = 3; // the first is the big one
    static constexpr float kLeft = -443.0f, kTop = -108.0f, kWide = 886.0f, kHigh = 460.0f; // what is drawn
    static constexpr int kJoints = 24; // of each wing
    struct Pose {
        float x, y, size, roll; // where the top of its head is, at rest
        // Where the wings' line goes, from the shoulder to the tip and beyond.
        std::array<std::array<float, 2>, kJoints + 1> wing;
        float turned;           // of the wing's feathers towards the eye: their height
        float look, nod, tail, claws, open;
        float solid;            // 0: burnt away
        float fire, gold;       // its flames, how much it glows of them
        float eyes;
        Rgb eye_light;
    };
    Pose pose(int bird, double t) const;
    static std::array<float, 2> place(const Pose& p, float u, float v);
    // Its eyes, as above.
    static constexpr float kEyes[2][2] = {{-15.0f, 72.0f}, {8.0f, 72.0f}};
    // Which of the four pictures of the flames, and how much of the next one.
    static float flicker(int bird, double t);

    // Embers and feathers on fire: those of a bird, over the bezel.
    struct Ember {
        float x, y, size, light; // light 0: none
        float heat;              // 1 yellow, 0 red
    };
    static constexpr int kEmbers = 46;
    Ember ember(int bird, int which, double t) const;

    // The stars, over the whole bezel: the drawing's things hide some.
    struct Star {
        float x, y, size, trail;
        Rgb light;
    };
    static constexpr int kStars = 230;
    Star star(int which, double t) const;

    // The light in the logo's glow and in its letters, at a place along it (0 to 1).
    Rgb halo(float along, double t) const;
    Rgb letters(float along, double t) const;

    // The lines of the card that light up.
    enum Line { Start, Ship, Bonus, Barrier, Over, Small, Big, Mothership, kLines };
    struct Row {
        float x, y, w, h;
    };
    static const Row& row(int line);
    Rgb row_light(int line, double t) const;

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
        int kind; // Phoenix::Blast's
        double at;
    };
    float between(double t) const;
    float burning(int bird, double t) const; // how long since it took fire (frames), or under 0
    float shriek(double t) const;

    std::array<Course, kBirds> flap_;
    std::array<std::array<double, 3>, kBirds> hurt_{}; // the last times each was shaken
    std::array<double, kLines> lit_{}; // when what each line says last happened
    std::array<Soft, kLines> lines_{};
    std::vector<Flash> flashes_;
    double shot_, dead_, reborn_, extra_, dive_;
    float shot_x_ = 0.0f;
    int next_ = 0;             // the small bird the next shot shakes
    int diver_ = 1;
    Soft look_, shield_, mother_, playing_, speed_;
    Course sky_, beat_;
    int rows_ = -1, step_ = -1;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
