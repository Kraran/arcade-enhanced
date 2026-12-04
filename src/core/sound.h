// Procedural sound effects for the 8080 arcade board.
//
// The original board makes its sounds with analog circuits, not with the ROM.
// This synthesizer is an original design: it reacts to the same trigger bits
// (ports 3 and 5) with oscillators, noise and envelopes. No samples are used.
#pragma once

#include "machine.h"

#include <cstdint>
#include <vector>

namespace ae {

class SoundSynth {
public:
    explicit SoundSynth(int sample_rate = 48000);

    // Renders `count` mono samples covering one emulated frame. Events are
    // placed in time from their cycle stamp (`cycles_per_frame` cycles map to
    // `count` samples), so a slightly faster or slower frame only stretches time.
    void render_frame(const std::vector<SoundEvent>& events, int cycles_per_frame, float* out, int count);

    void reset();

    float volume = 0.7f; // 0..1
    bool muted = false;

private:
    // One-shot effect started by a rising edge.
    struct Voice {
        int kind = -1;   // -1: inactive
        double t = 0.0;  // seconds since start
        double phase = 0.0;
        double phase2 = 0.0;
        float lp = 0.0f; // one-pole low-pass state for noise
        float lp2 = 0.0f; // second low-pass stage
        float env = 0.0f; // smoothed envelope (fleet notes)
    };

    enum Kind { Shot, PlayerDeath, InvaderDeath, ExtraLife, Fleet1, Fleet2, Fleet3, Fleet4, UfoHit, KindCount };

    double sr_;
    uint8_t port3_ = 0, port5_ = 0;
    std::vector<Voice> voices_;
    double ufo_phase_ = 0.0, ufo_lfo_ = 0.0, ufo_level_ = 0.0;
    uint32_t noise_ = 0x12345678u;
    float hp_x_ = 0.0f, hp_y_ = 0.0f; // DC blocker
    float amp_ = 0.0f;                // smoothed amplifier enable

    void apply_event(const SoundEvent& e);
    void trigger(int kind);
    float noise();
    float voice_sample(Voice& v);
};

} // namespace ae
