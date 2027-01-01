#include "core/full_sound.h"

#include <cmath>

namespace ae {

void FullSound::build(int rate) {
    *this = {};
    rate_ = rate;
    const auto pace = [&](float hz) { return 1.0f - std::exp(-6.2831853f * hz / float(rate)); };
    glide_ = pace(40.0f);       // 4 ms
    bass_pace_ = pace(170.0f);  // what is called the bass
    band_pace_ = pace(160.0f);  // what the octave below is made from...
    floor_pace_ = pace(45.0f);
    sub_pace_ = pace(85.0f);    // ...and what is kept of it
    fall_ = pace(6.0f);
    echo_.open(1.0f); // what goes in is chosen here
}

void FullSound::clear() {
    if (rate_) build(rate_);
}

void FullSound::run(float in, bool blast, const float* gains, float width, float* out, int rate) {
    if (rate != rate_) build(rate);
    much_ += ((blast ? 1.0f : 0.0f) - much_) * glide_;
    if (!blast && much_ < 1e-5f) much_ = 0.0f;
    const auto low = [](std::array<float, 2>& two, float v, float pace) {
        two[0] += (v - two[0]) * pace;
        two[1] += (two[0] - two[1]) * pace;
        return two[1];
    };
    const float bass = low(bass_, in, bass_pace_);
    // The octave below: the sign turns over every other time the bass comes
    // up through zero, with the strength the bass has.
    const float band = low(band_, in * much_, band_pace_);
    floor_ += (band - floor_) * floor_pace_;
    const float v = band - floor_;
    loud_ = std::max(std::abs(v), loud_ - loud_ * fall_);
    if (above_ ? v < -0.1f * loud_ : v > 0.1f * loud_ && v > 1e-4f) {
        above_ = !above_;
        if (above_) turn_ = !turn_;
    }
    const float below = low(sub_, turn_ ? loud_ : -loud_, sub_pace_);

    const float now = in + bass * (kWarm + (kDeep - kWarm) * much_) + below * kBelow;
    std::array<float, 2> sent{}, back{};
    for (size_t side = 0; side < 2; ++side) {
        out[side] = now * gains[side];
        sent[side] = in * much_ * kEcho * gains[side];
    }
    echo_.run(sent.data(), back.data(), rate);
    const float middle = 0.5f * (back[0] + back[1]); // mono stays mono
    for (size_t side = 0; side < 2; ++side) out[side] += middle + (back[side] - middle) * width;
    limiter_.run(out, rate);
}

} // namespace ae
