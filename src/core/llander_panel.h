// Lunar Lander's 21:9 bezel is the lunar module's instrument panel: here it
// works. Its instruments read the game: thrust, propellant, altitude and rate,
// both speeds (the cross pointer), the lander's attitude (the two balls), the
// time; its computer shows the same numbers as the game under the programs of a
// real descent; the Moon is seen through the window as the lander leans, flies
// and comes down. The caution lights warn of what is really wrong. The contact
// light comes on at a landing; a crash shakes the panel, sets off the alarms and
// cuts the power. The flame and the explosions light its reliefs.
// Everything but the events is a function of time: a pause holds it still.
// Nothing beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "llander.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class LanderPanel {
public:
    using Rgb = std::array<float, 3>;
    // The panel and the game in it, in the bezel's units (tools/lem_bezel).
    static constexpr float kWidth = 5120.0f, kHeight = 2160.0f;
    static constexpr float kGameX = 1260.0f, kGameY = 105.0f, kGameWide = 2600.0f, kGameHigh = 1950.0f;
    // How much of the panel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.82f;

    LanderPanel() : LanderPanel(0) {}
    void reset();
    // After every emulated frame.
    void update(const LunarLander& g);

    // The needles, 0 at the foot of their scale to 1.
    enum Needle { ThrustAsked, ThrustGiven, TempFuel, TempOx, PressFuel, PressOx, Ox, Fuel, RcsA, RcsB, GlycolTemp, GlycolPress, OxygenDescent, OxygenAscent, Weight, kNeedles };
    float needle(int which, double t) const;
    float altitude(double t) const { return altitude_.at(between(t)); }
    float climb(double t) const { return climb_.at(between(t)); } // negative going down
    float drift(double t) const { return drift_.at(between(t)); } // positive to the right

    // How the world turns for the crew (radians, clockwise): the lander leaning
    // left, the horizon goes down on the right.
    float lean(double t) const { return lean_.at(between(t)); }
    struct Attitude {
        float roll, pitch, yaw; // radians
    };
    Attitude attitude(double t) const;
    // The Moon behind the window: how near, how far it went by (bezel units), and
    // how much dust hides it (0 to 1).
    struct Outside {
        float near, along, dust;
    };
    Outside outside(double t) const;

    // The lights, 0 (out) to 1: the 24 of the caution array row by row, the 14 of
    // the computer (its left column, then the right one), the others.
    static constexpr int kTiles = 24, kLegends = 14;
    float tile(int i, double t) const;
    float legend(int i, double t) const;
    float contact(double t) const;
    float abort(double t) const;

    // The computer's display: characters of "0123456789+-", or spaces.
    struct Display {
        std::array<char, 2> program, verb, noun;
        std::array<std::array<char, 6>, 3> lines;
        bool working; // COMP ACTY
    };
    Display display(double t) const;
    // The game's clock, and the time since this lander left: minutes, seconds.
    struct Clock {
        int minutes, seconds;
    };
    Clock game_time() const { return clock_; }
    Clock flight_time() const { return {flight_ / 41 / 60 % 100, flight_ / 41 % 60}; }

    float power(double t) const; // of the instruments' lights and of the panel: 1, less after a crash
    // What lights the reliefs at time t, in the game's picture (LunarLander::kScreenWidth).
    std::vector<BezelLamp> lamps(double t) const;
    float alarm(double t) const; // a red light on the whole panel, 0 to 1
    struct Shake {
        float x, y;
    };
    Shake shake(double t) const; // the panel moved, in its units

private:
    explicit LanderPanel(int);
    // Follows something: its last two values.
    struct Soft {
        float was = 0.0f, now = 0.0f;
        void follow(float to, float share) {
            was = now;
            now += (to - now) * share;
        }
        void jump(float to) { was = now = to; }
        float at(float u) const { return was + (now - was) * u; }
    };
    enum State { Waiting, Choosing, Flying, Landed, Crashed };
    float between(double t) const;
    float beat(double t) const; // 0 to 1 and back, softly, 1.4 times a second
    float testing(double t) const; // every light on, as a mission starts
    bool program_alarm(double t) const;

    State state_ = Waiting;
    std::array<Soft, kNeedles> needles_;
    Soft altitude_, climb_, drift_, lean_, along_, dust_, level_, x_, y_, low_, danger_, tilted_, abort_, power_;
    LanderWatcher watch_;
    int shown_altitude_ = 0, shown_climb_ = 0, shown_drift_ = 0; // on the computer: not at every frame
    int place_x_ = -1, place_y_ = 0;
    float side_ = 1.0f, up_ = -1.0f;
    float heat_ = 0.0f, used_a_ = 0.0f, used_b_ = 0.0f;
    int tank_ = 0; // the most fuel seen in this game
    int fuel_ = 0;
    int flight_ = 0;
    Clock clock_{0, 0};
    double began_, crashed_, landed_, called_; // when the last ones were
    bool alarm_due_ = false;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
