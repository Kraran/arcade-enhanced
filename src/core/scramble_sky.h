// A deeper sky for Scramble, in place of its few fixed stars: three planes of
// stars that drift as the ship flies, each slower than the nearer one,
// twinkling, before the Milky Way and its dust; now and then a shooting star.
// It follows what the game does with its own sky: where the board turns it
// blue, dusk falls behind the ground; where it puts the stars out, in the
// caves, the night goes black. Painted on the smooth motion's grid, behind
// everything. Nothing is read from a file: all of it is computed.
#pragma once

#include "scramble.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class ScrambleSky {
public:
    static constexpr int kTile = 512;       // game pixels: the sky begins again, sideways
    static constexpr int kPlanes = 3;       // far, middle, near
    static constexpr std::array<double, 3> kSpeed = {0.05, 0.11, 0.2}; // of the ground's
    static constexpr double kFarSpeed = 0.025; // the Milky Way's
    static constexpr float kFade = 1.0f / 90.0f; // a frame, from a sky to another

    ScrambleSky();
    // After every emulated frame.
    void update(const Scramble& s);
    // The sky at display time t (in frames), the ground having gone `ground`
    // pixels to the left: the whole picture, k times larger.
    void paint(double t, double ground, int k, std::vector<uint32_t>& out);

    float dusk() const { return dusk_; }   // 0 night, 1 dusk
    float light() const { return light_; } // 0 in the caves, 1 under the sky

private:
    struct Star {
        float x, y;       // game pixels
        float size;       // radius, game pixels
        float power;      // 0 to 1
        std::array<float, 3> colour;
        float pace, phase, depth; // how it twinkles
        uint8_t plane;
        bool rays;        // among the brightest
    };
    void make(int k);
    void stars(double t, double ground, int k, std::vector<uint32_t>& out) const;
    void shooting(double t, int k, std::vector<uint32_t>& out) const;

    std::vector<Star> stars_;
    int k_ = 0;
    std::vector<uint32_t> night_, evening_; // kTile wide, k times larger
    float dusk_ = 0.0f, light_ = 1.0f;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
