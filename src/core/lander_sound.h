// The sounds of the Lunar Lander board, all analog: the thrust (12 kHz
// noise, its volume set by the program in 8 steps, through a band-pass and
// a low-pass), the crash (the same noise, unfiltered by the band-pass) and
// two tones, 3 kHz and 6 kHz, for the beeps.
// Ported from MAME's discrete model of the circuit (asteroid.cpp,
// llander_discrete, BSD-3-Clause, B. Oliver, B. Wiebelt, A. van der Bas),
// node by node, at the same sample rate.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

class LanderSound {
public:
    explicit LanderSound(double rate);

    void reset();
    // The byte written to the sound latch: thrust volume in bits 0-2,
    // explosion bit 3, 3 kHz tone bit 4, 6 kHz tone bit 5.
    void write(uint8_t v) { latch_ = v; }
    uint8_t latch() const { return latch_; }
    // A write to the noise reset address restarts the noise generator.
    void noise_reset() { reset_pending_ = true; }

    // One sample, in MAME's output units (full scale +-1): the thrust and
    // crash noise, and the two tones.
    void step(float& noise, float& tones);

    static constexpr size_t kStateSize = 96;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* p, size_t n);

private:
    double rate_;
    uint8_t latch_ = 0;
    bool reset_pending_ = false;
    // 12 kHz noise: 16-bit LFSR, XNOR of bits 6 and 14, output bit 14.
    uint32_t lfsr_ = 0;
    double noise_left_ = 0.0;
    float noise_ = 0.0f;
    double rc_ = 0.0; // RC low-pass, 2247 ohm 1 uF
    double bp_x1_ = 0, bp_x2_ = 0, bp_y1_ = 0, bp_y2_ = 0;
    double lp_x1_ = 0, lp_y1_ = 0;
    // The tones: time left in the half period, flip-flop.
    double t3_ = 0.0, t6_ = 0.0;
    bool f3_ = true, f6_ = true;
    double k_rc_;
    double bp_a1_, bp_a2_, bp_b0_, bp_b2_;
    double lp_a1_, lp_b0_;
    void reset_noise();
};

} // namespace ae
