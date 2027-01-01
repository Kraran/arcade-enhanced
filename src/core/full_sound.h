// Defender's sound with more body: the bass of its one small loudspeaker
// brought up, and for the explosions an octave added below and a light echo.
// All of it is made from the board's own sound. Not part of any cabinet.
#pragma once

#include "cave_echo.h"
#include "limiter.h"

#include <array>

namespace ae {

class FullSound {
public:
    static constexpr float kWarm = 0.4f;   // of the bass, added to any noise
    static constexpr float kDeep = 1.5f;   // and to an explosion's
    static constexpr float kBelow = 0.9f;  // the octave below, explosions only
    static constexpr float kEcho = 1.0f;   // of an explosion, sent to the echo

    void clear();
    // One sample of the board's, whether it is of an explosion, and its gains
    // on each side; `width`: the stereo's. What it becomes is put in `out`,
    // Limiter::kAhead samples later.
    void run(float in, bool blast, const float* gains, float width, float* out, int rate);

private:
    void build(int rate);

    int rate_ = 0;
    float much_ = 0.0f; // 1 in an explosion, by way of a few milliseconds
    float glide_ = 0.0f, bass_pace_ = 0.0f, band_pace_ = 0.0f, floor_pace_ = 0.0f, sub_pace_ = 0.0f, fall_ = 0.0f;
    std::array<float, 2> bass_{}, band_{}, sub_{};
    float floor_ = 0.0f, loud_ = 0.0f;
    bool above_ = false, turn_ = false;
    CaveEcho echo_;
    Limiter limiter_;
};

} // namespace ae
