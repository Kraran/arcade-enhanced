// The sounds of the Lunar Lander board. See lander_sound.h.
#include "core/lander_sound.h"

#include <cmath>
#include <cstring>
#include <numbers>

namespace ae {

namespace {

constexpr double kNoiseHz = 12000.0;
constexpr double kThrustGain = 600.0 / 7.0 * 7.6; // per step of the 3-bit volume
constexpr double kToneAmp = 9.2;
// MAME's DISCRETE_OUTPUT gain, then its 16-bit scale.
constexpr double kOutput = 65534.0 / (9.2 + 9.2 + 600.0 + 1000.0) / 32768.0;

} // namespace

LanderSound::LanderSound(double rate) : rate_(rate) {
    const double dt = 1.0 / rate;
    k_rc_ = 1.0 - std::exp(-dt / (2247.0 * 1e-6));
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
    // DISCRETE_FILTER1 low-pass, 560 Hz.
    {
        const double two_t = 2.0 * rate;
        const double wc = rate * 2.0 * std::tan(std::numbers::pi * 560.0 / rate);
        const double den = wc + two_t;
        lp_a1_ = (wc - two_t) / den;
        lp_b0_ = wc / den;
    }
    reset();
}

void LanderSound::reset_noise() {
    // Reset value 0, then the XNOR of bits 6 and 14 (both 0) on top.
    lfsr_ = 0x10000;
    noise_ = (lfsr_ >> 14 & 1) ? 0.5f : -0.5f;
    noise_left_ = 0.0;
}

void LanderSound::reset() {
    latch_ = 0;
    reset_pending_ = false;
    reset_noise();
    rc_ = 0.0;
    bp_x1_ = bp_x2_ = bp_y1_ = bp_y2_ = 0.0;
    lp_x1_ = lp_y1_ = 0.0;
    // DISCRETE_SQUAREWFIX's reset at phase 0: the flip-flop turns once.
    f3_ = f6_ = false;
    t3_ = 0.5 / 3000.0;
    t6_ = 0.5 / 6000.0;
}

void LanderSound::step(float& noise, float& tones) {
    const double dt = 1.0 / rate_;

    // Noise: clocked at 12 kHz, held in reset for one sample after a write.
    const double cycles = (noise_left_ + dt) * kNoiseHz;
    const int inc = int(cycles);
    noise_left_ = (cycles - inc) / kNoiseHz;
    if (reset_pending_) {
        reset_pending_ = false;
        reset_noise();
    } else if (inc > 0) {
        for (int i = 0; i < inc; ++i) {
            const uint32_t fb = lfsr_ >> 16 & 1;
            lfsr_ = ((lfsr_ << 1) | fb) & 0xFFFF;
            const uint32_t x = ((lfsr_ >> 6) ^ (lfsr_ >> 14)) & 1;
            lfsr_ |= (x ^ 1) << 16;
        }
        noise_ = (lfsr_ >> 14 & 1) ? 0.5f : -0.5f;
    }
    rc_ += (noise_ - rc_) * k_rc_;

    // Thrust: the filtered noise at the program's volume, band-passed; the
    // crash adds the same noise without the band-pass; then a low-pass.
    const double n30 = rc_ * double(latch_ & 7) * kThrustGain;
    const double bp = -bp_a1_ * bp_y1_ - bp_a2_ * bp_y2_ + bp_b0_ * n30 + bp_b2_ * bp_x2_;
    bp_x2_ = bp_x1_;
    bp_x1_ = n30;
    bp_y2_ = bp_y1_;
    bp_y1_ = bp;
    const double sum = bp + ((latch_ & 0x08) ? n30 * (1000.0 / 600.0) : 0.0);
    const double lp = -lp_a1_ * lp_y1_ + lp_b0_ * sum + lp_b0_ * lp_x1_;
    lp_x1_ = sum;
    lp_y1_ = lp;

    // The tones run all the time; their enable bits only let them through.
    auto square = [dt](double& left, bool& ff, double hz) {
        left -= dt;
        while (left <= 0.0) {
            ff = !ff;
            left += 0.5 / hz;
        }
    };
    square(t3_, f3_, 3000.0);
    square(t6_, f6_, 6000.0);
    double t = 0.0;
    if (latch_ & 0x10) t += f3_ ? kToneAmp / 2 : -kToneAmp / 2;
    if (latch_ & 0x20) t += f6_ ? kToneAmp / 2 : -kToneAmp / 2;

    noise = float(lp * kOutput);
    tones = float(t * kOutput);
}

void LanderSound::save(std::vector<uint8_t>& out) const {
    uint8_t s[kStateSize] = {};
    size_t k = 0;
    s[k++] = latch_;
    s[k++] = uint8_t((reset_pending_ ? 1 : 0) | (f3_ ? 2 : 0) | (f6_ ? 4 : 0));
    k += 2;
    std::memcpy(&s[k], &lfsr_, 4);
    k += 4;
    const double f[11] = {noise_left_, double(noise_), rc_, bp_x1_, bp_x2_, bp_y1_, bp_y2_, lp_x1_, lp_y1_, t3_, t6_};
    std::memcpy(&s[k], f, sizeof f);
    out.insert(out.end(), s, s + kStateSize);
}

bool LanderSound::load(const uint8_t* s, size_t n) {
    if (n < kStateSize) return false;
    reset();
    size_t k = 0;
    latch_ = s[k++];
    reset_pending_ = s[k] & 1;
    f3_ = s[k] & 2;
    f6_ = s[k++] & 4;
    k += 2;
    std::memcpy(&lfsr_, &s[k], 4);
    lfsr_ &= 0x1FFFF;
    k += 4;
    double f[11];
    std::memcpy(f, &s[k], sizeof f);
    for (double& v : f)
        if (!std::isfinite(v)) v = 0.0;
    noise_left_ = f[0];
    noise_ = float(f[1]);
    rc_ = f[2];
    bp_x1_ = f[3];
    bp_x2_ = f[4];
    bp_y1_ = f[5];
    bp_y2_ = f[6];
    lp_x1_ = f[7];
    lp_y1_ = f[8];
    t3_ = f[9] > 0.0 ? f[9] : 1e-5;
    t6_ = f[10] > 0.0 ? f[10] : 1e-5;
    return true;
}

} // namespace ae
