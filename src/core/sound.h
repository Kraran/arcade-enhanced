// Procedural sound effects for the 8080 arcade board.
//
// The original board makes its sounds with analog circuits, not with the ROM.
// This synthesizer is an original design: it reacts to the same trigger bits
// (ports 3 and 5) with oscillators, noise and envelopes. No samples are used.
#pragma once

#include "machine.h"
#include "stereo.h"

#include <cstdint>
#include <vector>

namespace ae {

class SoundSynth {
public:
    explicit SoundSynth(int sample_rate = 48000);

    // Renders `count` stereo frames (2 * count floats, left then right)
    // covering one emulated frame. Events are
    // placed in time from their cycle stamp (`cycles_per_frame` cycles map to
    // `count` samples), so a slightly faster or slower frame only stretches time.
    void render_frame(const std::vector<SoundEvent>& events, int cycles_per_frame, float* out, int count);

    void reset();

    // Where the effects come from, read from the game after the frame: each
    // effect starting in the next render_frame() is placed there, the saucer
    // follows its position while it flies.
    void set_positions(const SoundPositions& p) { pos_ = p; }

    float stereo = 1.0f; // stereo width: 0 mono (as the board), 1 full left to right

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
        float pan = 0.0f;  // -1 left .. 1 right, glides to `pan_to`
        float pan_to = 0.0f;
    };

    enum Kind { Shot, PlayerDeath, InvaderDeath, ExtraLife, Fleet1, Fleet2, Fleet3, Fleet4, UfoHit, KindCount };

    double sr_;
    uint8_t port3_ = 0, port5_ = 0;
    std::vector<Voice> voices_;
    double ufo_phase_ = 0.0, ufo_lfo_ = 0.0, ufo_level_ = 0.0;
    uint32_t noise_ = 0x12345678u;
    SoundPositions pos_;
    float ufo_pan_ = 0.0f;
    float hp_x_[2] = {}, hp_y_[2] = {}; // DC blocker, per channel
    float amp_ = 0.0f;                // smoothed amplifier enable

    void apply_event(const SoundEvent& e);
    void trigger(int kind);
    float noise();
    float position_of(int kind) const;
    float voice_sample(Voice& v);
};

} // namespace ae
