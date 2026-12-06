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
// Constant-power panning, scaled so that a sound in the middle is as loud as
// in mono: pan -1 is all left, 1 all right.
void pan_gains(float pan, float g[2]) {
    const double a = (double(pan) + 1.0) * kTwoPi / 8.0; // 0 .. pi/2
    g[0] = float(std::cos(a) * 1.4142135623730951);
    g[1] = float(std::sin(a) * 1.4142135623730951);
}
// A change of place glides over about 5 ms: no click when the saucer moves.
constexpr float kPanGlide = 1.0f / 240.0f;

// Fleet march: four low notes, descending.
constexpr double kFleetHz[4] = {65.4, 58.3, 51.9, 49.0}; // C2, A#1, G#1, G1

} // namespace

SoundSynth::SoundSynth(int sample_rate) : sr_(sample_rate), voices_(KindCount) {}

void SoundSynth::reset() {
    port3_ = port5_ = 0;
    for (auto& v : voices_) v = Voice{};
    ufo_phase_ = ufo_lfo_ = ufo_level_ = 0.0;
    for (int c = 0; c < 2; ++c) hp_x_[c] = hp_y_[c] = 0.0f;
    amp_ = 0.0f;
    pos_ = SoundPositions{};
    ufo_pan_ = 0.0f;
}

float SoundSynth::noise() {
    // xorshift32, white noise in [-1, 1]
    noise_ ^= noise_ << 13;
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return float(int32_t(noise_)) / 2147483648.0f;
}

float SoundSynth::position_of(int kind) const {
    switch (kind) {
    case Shot: return pos_.shot;
    case PlayerDeath: return pos_.cannon;
    case InvaderDeath: return pos_.invader;
    case Fleet1: case Fleet2: case Fleet3: case Fleet4: return pos_.fleet;
    case UfoHit: return pos_.saucer;
    default: return 0.0f; // the extra life belongs to no one place
    }
}

void SoundSynth::trigger(int kind) {
    Voice& v = voices_[size_t(kind)];
    // An effect stays where it started, even if its source moves on.
    const float pan = position_of(kind);
    if (v.kind == kind) {
        // Retrigger while still sounding: keep oscillator, filters and level
        // continuous so the restart does not click; the place glides too.
        v.t = 0.0;
        v.pan_to = pan;
        return;
    }
    v = Voice{};
    v.kind = kind;
    v.pan = v.pan_to = pan;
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
    const float width = std::clamp(stereo, 0.0f, 1.0f);
    size_t next = 0;
    for (int i = 0; i < count; ++i) {
        while (next < events.size() &&
               int64_t(events[next].cycle) * count / cycles_per_frame <= i) {
            apply_event(events[next++]);
        }
        if (i == count - 1)
            while (next < events.size()) apply_event(events[next++]);

        double mix[2] = {0.0, 0.0};
        for (auto& v : voices_)
            if (v.kind >= 0) {
                v.pan += (v.pan_to - v.pan) * kPanGlide;
                const float s = voice_sample(v);
                float g[2];
                pan_gains(v.pan * width, g);
                mix[0] += s * g[0];
                mix[1] += s * g[1];
            }

        // Saucer: warbling tone held as long as its bit is set, heard where it flies.
        double ufo_target = (port3_ & 0x01) ? 1.0 : 0.0;
        ufo_level_ += (ufo_target - ufo_level_) * (1.0 - std::exp(-1.0 / (0.01 * sr_)));
        if (ufo_level_ > 1e-4) {
            ufo_pan_ += (pos_.saucer - ufo_pan_) * kPanGlide;
            advance(ufo_lfo_, 6.0, sr_);
            advance(ufo_phase_, 420.0 + 340.0 * (0.5 + 0.5 * tri(ufo_lfo_)), sr_);
            const double s = 0.28 * tri(ufo_phase_) * ufo_level_;
            float g[2];
            pan_gains(ufo_pan_ * width, g);
            mix[0] += s * g[0];
            mix[1] += s * g[1];
        } else {
            ufo_pan_ = pos_.saucer; // the next saucer starts where it appears
        }

        // Port 3 bit 5 enables the amplifier (off in attract mode).
        float amp_target = (port3_ & 0x20) ? 1.0f : 0.0f;
        amp_ += (amp_target - amp_) * 0.002f;

        for (int c = 0; c < 2; ++c) {
            float x = float(mix[c]) * amp_;
            // DC blocker, then soft clip.
            float y = x - hp_x_[c] + 0.995f * hp_y_[c];
            hp_x_[c] = x;
            hp_y_[c] = y;
            out[2 * i + c] = muted ? 0.0f : std::tanh(y * volume * 1.2f);
        }
    }
}

} // namespace ae
