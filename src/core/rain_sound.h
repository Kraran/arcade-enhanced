// The soft sound of a shower, for Frogger's (frogger_rain.h): the hiss of all
// that falls far away, different on each side, and the drops that fall near,
// each a tiny bubble that rings. Computed at the output's rate, and added
// under the game's sounds: not part of any cabinet.
#pragma once

#include <array>
#include <cstdint>

namespace ae {

class RainSound {
public:
    static constexpr float kHiss = 0.02f, kDrop = 0.03f; // light: the game's own sounds are about five times louder
    static constexpr float kDropsPerSecond = 46.0f;

    // Adds `frames` pairs of samples; `rain`, 0 to 1: how strong it is now. `stereo` 0: the same on both sides.
    void mix(float* out, int frames, int rate, float rain, float stereo);

private:
    struct Drop {
        float phase = 0.0f, pitch = 0.0f, rise = 0.0f; // turns; turns a sample, and how it goes up
        float loud = 0.0f, fade = 0.0f, left = 0.0f, right = 0.0f;
    };
    float random(); // 0 to 1

    std::array<Drop, 24> drops_{};
    std::array<float, 2> low_{}, high_{}, higher_{}, deep_{}; // the filters, a side each
    float now_ = 0.0f;                // follows `rain` without a click
    float gust_ = 0.0f, gust_to_ = 0.0f; // it is never quite even
    int next_ = 0, turns_ = 0; // samples before the next near drop, and the next gust
    uint32_t seed_ = 1;
};

} // namespace ae
