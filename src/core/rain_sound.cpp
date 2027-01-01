#include "core/rain_sound.h"

#include <algorithm>
#include <cmath>

namespace ae {

float RainSound::random() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return float(seed_ >> 8) / float(1 << 24);
}

void RainSound::mix(float* out, int frames, int rate, float rain, float stereo) {
    if (rain <= 0.0f && now_ < 1e-4f) {
        now_ = 0.0f;
        for (Drop& d : drops_) d.loud = 0.0f;
        return;
    }
    constexpr float kTurn = 6.2831853f;
    const float r = float(rate);
    const auto pace = [&](float hz) { return 1.0f - std::exp(-kTurn * hz / r); };
    const float low = pace(700.0f), high = pace(3800.0f), deep = pace(260.0f), follow = pace(4.0f), breathe = pace(0.35f);
    stereo = std::clamp(stereo, 0.0f, 1.0f);
    for (int i = 0; i < frames; ++i) {
        now_ += (rain - now_) * follow;
        if (--turns_ <= 0) {
            turns_ = int(r * (0.8f + 1.6f * random()));
            gust_to_ = random() * 2.0f - 1.0f;
        }
        gust_ += (gust_to_ - gust_) * breathe;
        std::array<float, 2> side{};
        for (size_t s = 0; s < 2; ++s) {
            const float white = random() * 2.0f - 1.0f;
            low_[s] += (white - low_[s]) * low;
            high_[s] += (white - low_[s] - high_[s]) * high;
            higher_[s] += (high_[s] - higher_[s]) * high;
            deep_[s] += (white - deep_[s]) * deep;
            side[s] = (higher_[s] * 3.4f + deep_[s] * 1.6f) * (1.0f + 0.22f * gust_) * kHiss;
        }
        if (--next_ <= 0) { // the more it rains, the more of them
            next_ = 1 + int(-std::log(1.0f - 0.999f * random()) * r / (kDropsPerSecond * std::max(0.05f, now_)));
            for (Drop& d : drops_) {
                if (d.loud > 1e-4f) continue;
                const float near = random(), where = random();
                d.phase = 0.0f;
                d.pitch = (1100.0f + 2900.0f * random() * random()) / r;
                d.rise = d.pitch * (0.2f + 0.8f * random()) / (0.03f * r);
                d.loud = kDrop * (0.15f + 0.85f * near * near * near);
                d.fade = std::exp(-1.0f / ((0.003f + 0.009f * random()) * r));
                d.left = std::cos(where * kTurn / 4.0f);
                d.right = std::sin(where * kTurn / 4.0f);
                break;
            }
        }
        for (Drop& d : drops_) {
            if (d.loud <= 1e-4f) continue;
            const float v = std::sin(d.phase * kTurn) * d.loud;
            side[0] += v * d.left;
            side[1] += v * d.right;
            d.phase += d.pitch;
            d.phase -= std::floor(d.phase);
            d.pitch += d.rise;
            d.loud *= d.fade;
        }
        const float middle = (side[0] + side[1]) * 0.7071f;
        for (size_t s = 0; s < 2; ++s) out[2 * i + int(s)] += (middle + (side[s] - middle) * stereo) * now_;
    }
}

} // namespace ae
