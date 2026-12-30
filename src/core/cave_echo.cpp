#include "core/cave_echo.h"

#include <algorithm>
#include <cmath>

namespace ae {

void CaveEcho::build(int rate) {
    rate_ = rate;
    const auto make = [&](Line& l, float seconds) { l = {std::vector<float>(size_t(std::max(1.0f, seconds * float(rate)))), 0}; };
    make(walls_[0], kSeconds);
    make(walls_[1], kSeconds * kFar);
    // Times that do not fall in step, or the rock would ring like a string.
    make(rock_[0][0], 0.0113f);
    make(rock_[0][1], 0.0041f);
    make(rock_[1][0], 0.0127f);
    make(rock_[1][1], 0.0037f);
    const auto pace = [&](float hz) { return 1.0f - std::exp(-6.2831853f * hz / float(rate)); };
    pace_ = pace(1.2f);       // to enter or leave the cave
    low_pace_ = pace(2600.0f); // the rock keeps the treble...
    high_pace_ = pace(140.0f); // ...and the hum must not pile up
    dull_ = deep_ = {};
    sent_ = 0.0f;
    quiet_ = rate + 1;
}

void CaveEcho::clear() {
    if (rate_) build(rate_);
}

void CaveEcho::run(const float* in, float* out, int rate) {
    if (rate != rate_) build(rate);
    sent_ += (wanted_ - sent_) * pace_;
    if (wanted_ == 0.0f && sent_ < 1e-4f) sent_ = 0.0f;
    const std::array<float, 2> back = {walls_[0].oldest(), walls_[1].oldest()};
    float loudest = 0.0f;
    for (size_t side = 0; side < 2; ++side) {
        // What comes from the other wall crosses the cave to this one.
        float v = in[side] * sent_ + back[1 - side] * kBack;
        for (Line& l : rock_[side]) {
            const float old = l.oldest(), now = v + 0.55f * old;
            l.put(now);
            v = old - 0.55f * now;
        }
        dull_[side] += (v - dull_[side]) * low_pace_;
        deep_[side] += (dull_[side] - deep_[side]) * high_pace_;
        v = dull_[side] - deep_[side];
        if (std::abs(v) < 1e-9f) v = 0.0f;
        walls_[side].put(v);
        out[side] += back[side] * kWet;
        loudest = std::max({loudest, std::abs(v), std::abs(in[side] * sent_)});
    }
    quiet_ = loudest > 1e-5f ? 0 : std::min(quiet_ + 1, rate_ + 1);
}

} // namespace ae
