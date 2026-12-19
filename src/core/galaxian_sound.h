// The analog sound board of Galaxian, simulated part by part from its
// schematics at 48 kHz: the tone generator (pitch latch, 4-bit counter, VOL1
// and VOL2), the swarm hum (a 4-bit DAC sets the current charging a 555's
// capacitor, whose ramp drives the control voltage of three 555 oscillators
// FS1-FS3), the explosion (noise gated into a capacitor, then the board's
// band-pass op-amp filter) and the shot (a 555 whose control voltage falls
// while FIRE is held, gating a capacitor), then the resistor mixers and the
// output coupling capacitor. The circuit description and the component
// models follow MAME's discrete sound core (galaxian_a.cpp by Couriersud,
// disc_*.hxx by K.Wilkins, BSD-3-Clause, see THIRD-PARTY.txt); the output
// was compared with MAME's over a whole game (band levels within 0.5 dB).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class GalaxianSound {
public:
    static constexpr int kRate = 48000; // the circuit is stepped at this rate

    // Registers: 0-7 the sound latch bits (FS1, FS2, FS3, HIT, -, FIRE, VOL1,
    // VOL2), kLfo the swarm hum DAC (4 bits), kPitch the tone generator.
    static constexpr int kLfo = 8, kPitch = 9;

    // Moon Cresta's board mixes the same sources otherwise: the tone
    // generator's resistors and the hum (15 k) straight into the output
    // mixer, no load resistor there (MAME mooncrst_mixer_desc).
    bool moon_cresta = false;

    void reset();
    void write(int reg, uint8_t value);

    // One sample of the board's output, in volts after the coupling
    // capacitor (about -1 to 1).
    float step();
    // The same, split by source (their sum is step()'s sample): the tone
    // generator, the swarm hum, the explosion and the shot.
    static constexpr int kTone = 0, kHum = 1, kHit = 2, kShot = 3, kVoices = 4;
    void step(float* voices);

private:
    struct Astable555 {
        double v_cap = 0.0;
        bool ff = true;
        double out = 0.0;
    };
    // A 555 astable with its control voltage driven: R1, R2, C, the output
    // high level, `energy`: output spread over the sample when it switches.
    void astable(Astable555& s, bool run, double r1, double r2, double c, double cv, double high, bool energy);

    std::array<uint8_t, 8> latch_{};
    uint8_t lfo_ = 0, pitch_ = 0xFF;

    // Noise: 17-bit shift register at 122.88 kHz, latched at 7.92 kHz.
    uint32_t lfsr_ = 0;
    int lfsr_out_ = 1;
    double lfsr_left_ = 0.0;
    double sq_phase_ = 0.0;
    int noise_ = 0;

    // Swarm hum.
    double cc_cap_ = 0.0;
    bool cc_ff_ = true;
    std::array<Astable555, 3> fs_{};
    double fs_mix_ = 0.0;

    // Tone generator.
    int count1_ = 0xFF, count2_ = 0;

    // Explosion.
    double hit_cap_ = 0.0;
    double bp_x1_ = 0.0, bp_x2_ = 0.0, bp_y1_ = 0.0, bp_y2_ = 0.0;

    // Shot.
    double fire_rc_ = 0.0;
    Astable555 fire_555_{};
    double fire_cap_ = 0.0;

    // Final mixer: the shot's series capacitor, the output coupling.
    double fire_hp_ = 0.0;
    std::array<double, 4> amp_cap_{}; // per source
};

} // namespace ae
