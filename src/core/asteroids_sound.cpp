// Thrust and explosion sounds of the Asteroids boards. See asteroids_sound.h.
#include "core/asteroids_sound.h"

#include <cmath>
#include <cstring>
#include <numbers>

namespace ae {

namespace {

constexpr double kNoiseHz = 12000.0;
// MAME's DISCRETE_OUTPUT gain for Asteroids Deluxe, then its 16-bit scale.
constexpr double kOutput = 65534.0 / (1000.0 + 600.0) / 32768.0;

} // namespace

AsteroidsSound::AsteroidsSound(double rate) : rate_(rate) {
    const double dt = 1.0 / rate;
    k71_ = 1.0 - std::exp(-dt / (2200.0 * 1e-6));
    k_explode_ = 1.0 - std::exp(-dt / (3042.0 * 1e-6));
    // DISCRETE_FILTER2 band-pass, 89.5 Hz, damping 1/7.6 (bilinear, pre-warped).
    {
        const double two_t = 2.0 * rate;
        const double wc = rate * 2.0 * std::tan(std::numbers::pi * 89.5 / rate);
        const double d = 1.0 / 7.6;
        const double den = two_t * two_t + d * wc * two_t + wc * wc;
        bp_a1_ = 2.0 * (-two_t * two_t + wc * wc) / den;
        bp_a2_ = (two_t * two_t - d * wc * two_t + wc * wc) / den;
        bp_b0_ = d * wc * two_t / den;
        bp_b2_ = -bp_b0_;
    }
    // DISCRETE_FILTER1 low-pass, 160 Hz.
    {
        const double two_t = 2.0 * rate;
        const double wc = rate * 2.0 * std::tan(std::numbers::pi * 160.0 / rate);
        const double den = wc + two_t;
        lp_a1_ = (wc - two_t) / den;
        lp_b0_ = wc / den;
    }
    reset();
}

void AsteroidsSound::reset() {
    thrust_on_ = false;
    explode_volume_ = 0;
    explode_pitch_ = 12;
    reset_pending_ = false;
    lfsr_ = 0x10000; // reset value 0, then the XNOR of two zeros on top
    noise_left_ = 0.0;
    noise_ = 0.5f;
    rc71_ = 0.0;
    bp_x1_ = bp_x2_ = bp_y1_ = bp_y2_ = 0.0;
    lp_x1_ = lp_y1_ = 0.0;
    sq_left_ = 0.0;
    sq_flip_ = true;
    sq_last_ = -1.0f;
    held_ = 0.0f;
    rc_explode_ = 0.0;
    // The pitch clock's start, as MAME's reset: phase 0 flips it at once.
    const double t_off = 1.0 / (kNoiseHz / explode_pitch_);
    const double t_on = t_off * (100.0 / explode_pitch_ / 100.0);
    sq_left_ = 0.0;
    while (sq_left_ <= 0.0) {
        sq_flip_ = !sq_flip_;
        sq_left_ += sq_flip_ ? t_on : t_off - t_on;
    }
}

void AsteroidsSound::set_explosion(uint8_t v) {
    explode_volume_ = (v & 0x3C) >> 2;
    static constexpr int kDivider[4] = {12, 6, 3, 5};
    explode_pitch_ = kDivider[v >> 6];
}

void AsteroidsSound::step(float& thrust, float& explosion) {
    const double dt = 1.0 / rate_;

    // Noise: clocked at 12 kHz, held in reset for one sample after a write.
    const double cycles = (noise_left_ + dt) * kNoiseHz;
    const int inc = int(cycles);
    noise_left_ = (cycles - inc) / kNoiseHz;
    if (reset_pending_) {
        reset_pending_ = false;
        lfsr_ = 0x10000;
        noise_ = 0.5f;
        noise_left_ = 0.0;
    } else {
        for (int i = 0; i < inc; ++i) {
            const uint32_t fb = lfsr_ >> 16 & 1;
            lfsr_ = ((lfsr_ << 1) | fb) & 0xFFFF;
            const uint32_t x = ((lfsr_ >> 6) ^ (lfsr_ >> 14)) & 1;
            lfsr_ |= (x ^ 1) << 16;
        }
        if (inc > 0) noise_ = (lfsr_ >> 16 & 1) ? 0.5f : -0.5f;
    }

    // Thrust.
    rc71_ += (noise_ * 1000.0 * 7.6 - rc71_) * k71_;
    const double in72 = thrust_on_ ? rc71_ : 0.0;
    const double bp = -bp_a1_ * bp_y1_ - bp_a2_ * bp_y2_ + bp_b0_ * in72 + bp_b2_ * bp_x2_;
    bp_x2_ = bp_x1_;
    bp_x1_ = in72;
    bp_y2_ = bp_y1_;
    bp_y1_ = bp;
    const double lp = -lp_a1_ * lp_y1_ + lp_b0_ * bp + lp_b0_ * lp_x1_;
    lp_x1_ = bp;
    lp_y1_ = lp;

    // Explosion: the noise sampled on each rising edge of the pitch clock.
    sq_left_ -= dt;
    const double t_period = 1.0 / (kNoiseHz / explode_pitch_);
    const double t_on = t_period * (100.0 / explode_pitch_ / 100.0);
    while (sq_left_ <= 0.0) {
        sq_flip_ = !sq_flip_;
        sq_left_ += sq_flip_ ? t_on : t_period - t_on;
    }
    const float clock = sq_flip_ ? 1.0f : 0.0f;
    if (clock > sq_last_) held_ = noise_;
    sq_last_ = clock;
    rc_explode_ += (held_ * explode_volume_ * (1000.0 / 15.0) - rc_explode_) * k_explode_;

    thrust = float(lp * kOutput);
    explosion = float(rc_explode_ * kOutput);
}

void AsteroidsSound::save(std::vector<uint8_t>& out) const {
    uint8_t s[kStateSize] = {};
    size_t k = 0;
    s[k++] = uint8_t((thrust_on_ ? 1 : 0) | (reset_pending_ ? 2 : 0) | (sq_flip_ ? 4 : 0));
    s[k++] = uint8_t(explode_volume_);
    s[k++] = uint8_t(explode_pitch_);
    s[k++] = 0;
    std::memcpy(&s[k], &lfsr_, 4);
    k += 4;
    const float f[9] = {float(rc71_), float(bp_x1_), float(bp_x2_), float(bp_y1_), float(bp_y2_),
                        float(lp_x1_), float(lp_y1_), held_, float(rc_explode_)};
    std::memcpy(&s[k], f, sizeof f);
    k += sizeof f;
    out.insert(out.end(), s, s + kStateSize);
}

bool AsteroidsSound::load(const uint8_t* s, size_t n) {
    if (n < kStateSize) return false;
    reset();
    size_t k = 0;
    thrust_on_ = s[k] & 1;
    reset_pending_ = s[k] & 2;
    sq_flip_ = s[k++] & 4;
    explode_volume_ = s[k++] & 15;
    explode_pitch_ = s[k++];
    if (explode_pitch_ != 12 && explode_pitch_ != 6 && explode_pitch_ != 3 && explode_pitch_ != 5) explode_pitch_ = 12;
    ++k;
    std::memcpy(&lfsr_, &s[k], 4);
    lfsr_ &= 0x1FFFF;
    k += 4;
    float f[9];
    std::memcpy(f, &s[k], sizeof f);
    for (float& v : f)
        if (!std::isfinite(v)) v = 0.0f;
    rc71_ = f[0];
    bp_x1_ = f[1];
    bp_x2_ = f[2];
    bp_y1_ = f[3];
    bp_y2_ = f[4];
    lp_x1_ = f[5];
    lp_y1_ = f[6];
    held_ = f[7];
    rc_explode_ = f[8];
    return true;
}

} // namespace ae
