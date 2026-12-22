// The analog sound of the Donkey Kong board (TKG-04), simulated part by part
// from its schematics at 48 kHz: the walk and the jump (4049 inverter
// oscillators bending the control voltage of a 555, shaped by a capacitor),
// the stomp (noise from a 24-bit shift register through a counter), the DAC
// the sound processor plays its tunes on, with its decay circuit and its
// low-pass filter, then the resistor mixer and the amplifier. The circuit
// and the component models follow MAME's dkong_a.cpp by Couriersud and its
// discrete sound core (disc_*.hxx by K.Wilkins, D.Renaud and Couriersud:
// BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class DonkeyKongSound {
public:
    static constexpr int kRate = 48000; // the circuit is stepped at this rate

    // Power on, the capacitors already at their idle levels (no thump).
    void reset();

    // The effects' lines (the board's latch 6H, bits 0-2): 0 the walk, 1 the
    // jump, 2 the stomp.
    void set_effect(int k, bool on) { effect_[k] = on; }
    // The sound processor's ports: P1 the sample, P2 bit 7 the decay (low:
    // the level falls).
    void set_dac(uint8_t v) { dac_ = v; }
    void set_sustain(bool on) { sustain_ = on; }

    // One sample, in MAME's speaker units (-1 to 1).
    float step();

    // The parts of the last sample, before the mixer: 0-2 the effects as
    // above, 3 the sound processor's (tunes and the other noises).
    static constexpr int kVoices = 4;
    const std::array<double, kVoices>& voices() const { return voices_; }

    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t*& p, const uint8_t* end);

private:
    struct Astable { // a 555 whose control voltage moves
        double v_cap = 0.0, out = 0.0;
        bool high = true;
    };
    struct Oscillator { // three 4049 inverters
        double v_cap = 0.0, v_g2 = 0.0;
    };
    struct Integrator { // a transistor charging a capacitor
        double v_cap = 0.0, v_ce = 0.0;
    };

    bool effect_[3] = {false, false, false};
    uint8_t dac_ = 0xFF;
    bool sustain_ = true;

    // Noise.
    uint32_t lfsr_ = 0;
    double lfsr_left_ = 0.0;
    int lfsr_out_ = 0, noise_count_ = 0;

    // Stomp.
    double stomp_trigger_ = 0.0, stomp_level_ = 0.0;
    Integrator stomp_;
    // Jump.
    Oscillator jump_osc_;
    double jump_cv_ = 0.0, jump_trigger_ = 0.0, jump_level_ = 0.0;
    Astable jump_555_;
    Integrator jump_;
    // Walk.
    Oscillator walk_osc_;
    double walk_cv_ = 0.0, walk_trigger_ = 0.0, walk_couple_ = 0.0;
    Astable walk_555_;
    // DAC.
    bool decaying_ = false;
    double decay_t_ = 0.0, decay_out_ = 0.0;
    double fx1_ = 0.0, fx2_ = 0.0, fy1_ = 0.0, fy2_ = 0.0;
    // Mixer and amplifier.
    double mix_low_ = 0.0, mix_couple_ = 0.0;
    Integrator amp_;
    double out1_ = 0.0, out2_ = 0.0;
    std::array<double, kVoices> voices_{}; // (made again at each sample, not part of the state)

    double sample();
    // Calls f(value&) for every value of the state, in a fixed order.
    template <class S, class F> static void visit(S& s, F&& f);
};

// The cabinet has one speaker: its sound, each part moved to a place between
// the left and the right. What a part adds at the speaker is worked out with
// a straight-line model of the mixer and the amplifier; what the model leaves
// out (under 4 %) stays in the middle, so that every part in the middle gives
// back the cabinet's own sound exactly.
class DonkeyKongStereo {
public:
    void reset() { settled_ = false; }
    // The next sample: the whole sound, its parts, where each goes (-1 left, 1 right).
    void step(float mono, const std::array<double, DonkeyKongSound::kVoices>& voices,
              const std::array<float, DonkeyKongSound::kVoices>& places, float& left, float& right);

private:
    struct Path { // the filters' memories, and the place, reached in a few milliseconds
        double mix = 0.0, low = 0.0, bass = 0.0, couple = 0.0, place = 0.0;
    };
    std::array<Path, DonkeyKongSound::kVoices> paths_{};
    bool settled_ = false;
};

} // namespace ae
