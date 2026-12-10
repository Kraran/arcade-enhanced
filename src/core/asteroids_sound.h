// The analog sounds of the Asteroids boards that are not made by a chip: the
// thrust (filtered noise) and the explosions (noise sampled at a variable
// pitch, at a variable volume). Asteroids Deluxe has only these two; its
// other sounds come from its POKEY.
// Ported from MAME's discrete model of the circuit (asteroid_a.cpp,
// BSD-3-Clause, K. Wilkins), node by node, at the same sample rate.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

class AsteroidsSound {
public:
    explicit AsteroidsSound(double rate);

    void reset();
    void set_thrust(bool on) { thrust_on_ = on; }
    // The byte written to the explosion latch: volume in bits 2-5, pitch in 6-7.
    void set_explosion(uint8_t v);
    // A write to the noise reset address restarts the noise generator.
    void noise_reset() { reset_pending_ = true; }

    // One sample: the thrust and the explosion, in MAME's output units
    // (full scale +-1 once both are summed).
    void step(float& thrust, float& explosion);

    static constexpr size_t kStateSize = 48;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* p, size_t n);

private:
    double rate_;
    // Inputs.
    bool thrust_on_ = false;
    int explode_volume_ = 0; // 0..15
    int explode_pitch_ = 12; // divider of the 12 kHz clock
    bool reset_pending_ = false;
    // 12 kHz noise (16-bit LFSR, XNOR of bits 6 and 14).
    uint32_t lfsr_ = 0;
    double noise_left_ = 0.0;
    float noise_ = 0.0f;
    // Thrust: RC low-pass, Sallen-Key band-pass, active low-pass.
    double rc71_ = 0.0;
    double bp_x1_ = 0, bp_x2_ = 0, bp_y1_ = 0, bp_y2_ = 0;
    double lp_x1_ = 0, lp_y1_ = 0;
    // Explosion: pitch clock, sample and hold, RC low-pass.
    double sq_left_ = 0.0;
    bool sq_flip_ = true;
    float sq_last_ = -1.0f;
    float held_ = 0.0f;
    double rc_explode_ = 0.0;
    // Filter coefficients.
    double k71_, k_explode_;
    double bp_a1_, bp_a2_, bp_b0_, bp_b2_;
    double lp_a1_, lp_b0_;
};

} // namespace ae
