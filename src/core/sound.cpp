#include "sound.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr double kTwoPi = 6.283185307179586;

double tri(double phase) { // phase in [0,1) -> [-1,1]
    return phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase;
}

double square(double phase, double duty = 0.5) { return phase < duty ? 1.0 : -1.0; }

void advance(double& phase, double freq, double sr) {
    phase += freq / sr;
    phase -= std::floor(phase);
}

// Lengths of the one-shot effects, in seconds.
constexpr double kLength[] = {0.32, 1.30, 0.28, 0.90, 0.16, 0.16, 0.16, 0.16, 1.00};
// Fleet march: four low notes, descending.
constexpr double kFleetHz[4] = {65.4, 58.3, 51.9, 49.0}; // C2, A#1, G#1, G1

} // namespace

SoundSynth::SoundSynth(int sample_rate) : sr_(sample_rate), voices_(KindCount) {}

void SoundSynth::reset() {
    port3_ = port5_ = 0;
    for (auto& v : voices_) v = Voice{};
    ufo_phase_ = ufo_lfo_ = ufo_level_ = 0.0;
    hp_x_ = hp_y_ = 0.0f;
    amp_ = 0.0f;
}

float SoundSynth::noise() {
    // xorshift32, white noise in [-1, 1]
    noise_ ^= noise_ << 13;
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return float(int32_t(noise_)) / 2147483648.0f;
}

void SoundSynth::trigger(int kind) {
    Voice& v = voices_[size_t(kind)];
    if (v.kind == kind) {
        // Retrigger while still sounding: keep oscillator, filters and level
        // continuous so the restart does not click.
        v.t = 0.0;
        return;
    }
    v = Voice{};
    v.kind = kind;
}

void SoundSynth::apply_event(const SoundEvent& e) {
    if (e.port == 3) {
        uint8_t rise = uint8_t(e.value & ~port3_);
        if (rise & 0x02) trigger(Shot);
        if (rise & 0x04) trigger(PlayerDeath);
        if (rise & 0x08) trigger(InvaderDeath);
        if (rise & 0x10) trigger(ExtraLife);
        port3_ = e.value;
    } else if (e.port == 5) {
        uint8_t rise = uint8_t(e.value & ~port5_);
        if (rise & 0x01) trigger(Fleet1);
        if (rise & 0x02) trigger(Fleet2);
        if (rise & 0x04) trigger(Fleet3);
        if (rise & 0x08) trigger(Fleet4);
        if (rise & 0x10) trigger(UfoHit);
        port5_ = e.value;
    }
}

float SoundSynth::voice_sample(Voice& v) {
    const double t = v.t;
    double s = 0.0;
    switch (v.kind) {
    case Shot: {
        double f = 250.0 + 1150.0 * std::exp(-t * 12.0);
        advance(v.phase, f, sr_);
        v.lp += 0.35f * (noise() - v.lp);
        s = (0.30 * square(v.phase) + 0.45 * v.lp) * std::exp(-t * 9.0);
        break;
    }
    case PlayerDeath: {
        float a = float(0.04 + 0.40 * std::exp(-t * 2.0));
        v.lp += a * (noise() - v.lp);
        advance(v.phase, 55.0 * (1.0 + 0.1 * std::sin(kTwoPi * 7.0 * t)), sr_);
        s = (1.4 * v.lp + 0.18 * square(v.phase)) * std::exp(-t * 2.2);
        break;
    }
    case InvaderDeath: {
        double f = 120.0 + 1000.0 * std::exp(-t * 18.0);
        advance(v.phase, f, sr_);
        v.lp += 0.30f * (noise() - v.lp);
        s = (0.35 * square(v.phase) + 0.40 * v.lp) * std::exp(-t * 12.0);
        break;
    }
    case ExtraLife: {
        double tb = std::fmod(t, 0.30);
        advance(v.phase, 1050.0, sr_);
        s = tb < 0.18 ? 0.40 * std::sin(kTwoPi * v.phase) * std::exp(-tb * 10.0) : 0.0;
        break;
    }
    case Fleet1: case Fleet2: case Fleet3: case Fleet4: {
        // Deep, round thump: sine fundamental plus a square wave filtered
        // twice around 300 Hz, so no bright harmonics remain.
        advance(v.phase, kFleetHz[v.kind - Fleet1], sr_);
        v.lp += 0.04f * (float(square(v.phase)) - v.lp);
        v.lp2 += 0.04f * (v.lp - v.lp2);
        double env = std::exp(-t * 18.0);
        v.env += 0.02f * (float(env) - v.env); // ~1 ms smoothing: soft attack, no jump on retrigger
        s = (0.40 * std::sin(kTwoPi * v.phase) + 0.60 * v.lp2) * v.env;
        break;
    }
    case UfoHit: {
        double f = (900.0 + 400.0 * std::sin(kTwoPi * 12.0 * t)) * (1.0 - 0.3 * t);
        advance(v.phase, f, sr_);
        s = 0.35 * tri(v.phase) * std::exp(-t * 2.5);
        break;
    }
    default: break;
    }
    // Fade out over the last 20 ms so no effect ends on a non-zero sample.
    double remaining = kLength[v.kind] - t;
    if (remaining < 0.02) s *= std::max(0.0, remaining / 0.02);
    v.t += 1.0 / sr_;
    if (v.t >= kLength[v.kind]) v.kind = -1;
    return float(s);
}

void SoundSynth::render_frame(const std::vector<SoundEvent>& events, int cycles_per_frame, float* out, int count) {
    size_t next = 0;
    for (int i = 0; i < count; ++i) {
        while (next < events.size() &&
               int64_t(events[next].cycle) * count / cycles_per_frame <= i) {
            apply_event(events[next++]);
        }
        if (i == count - 1)
            while (next < events.size()) apply_event(events[next++]);

        double mix = 0.0;
        for (auto& v : voices_)
            if (v.kind >= 0) mix += voice_sample(v);

        // Saucer: warbling tone held as long as its bit is set.
        double ufo_target = (port3_ & 0x01) ? 1.0 : 0.0;
        ufo_level_ += (ufo_target - ufo_level_) * (1.0 - std::exp(-1.0 / (0.01 * sr_)));
        if (ufo_level_ > 1e-4) {
            advance(ufo_lfo_, 6.0, sr_);
            advance(ufo_phase_, 420.0 + 340.0 * (0.5 + 0.5 * tri(ufo_lfo_)), sr_);
            mix += 0.28 * tri(ufo_phase_) * ufo_level_;
        }

        // Port 3 bit 5 enables the amplifier (off in attract mode).
        float amp_target = (port3_ & 0x20) ? 1.0f : 0.0f;
        amp_ += (amp_target - amp_) * 0.002f;

        float x = float(mix) * amp_;
        // DC blocker, then soft clip.
        float y = x - hp_x_ + 0.995f * hp_y_;
        hp_x_ = x;
        hp_y_ = y;
        float v = muted ? 0.0f : std::tanh(y * volume * 1.2f);
        out[i] = v;
    }
}

} // namespace ae
