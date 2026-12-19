#include "core/galaxian_sound.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr double kDt = 1.0 / GalaxianSound::kRate;
constexpr double kPi = 3.14159265358979323846;
constexpr double kTtl = 4.0; // a TTL output, high
// The swarm hum (the background "wah-wah") at half its level on the board,
// -6 dB against the other sounds: asked by the player, it covered them.
constexpr double kHumLevel = 0.5;

// Charge fraction of an RC over one sample.
double charge(double rc) { return 1.0 - std::exp(-kDt / rc); }
double par(double a, double b) { return a * b / (a + b); }

// The explosion's multiple feedback band-pass filter: R35 150 k and R36 22 k
// in, R37 470 k feedback, C22 = C23 = 10 nF, biased at 2 V (R38 33 k, R39 22 k).
struct BandPass {
    double a1, a2, b0;
};
const BandPass& band_pass() {
    static const BandPass bp = [] {
        const double r_in = par(150e3, 22e3), rf = 470e3, c1 = 0.01e-6, c2 = 0.01e-6;
        const double fc = 1.0 / (2 * kPi * std::sqrt(r_in * rf * c1 * c2));
        const double d = (c1 + c2) / std::sqrt(rf / r_in * c1 * c2);
        const double gain = -rf / r_in * c2 / (c1 + c2);
        const double two_t = 2.0 * GalaxianSound::kRate;
        const double wc = GalaxianSound::kRate * 2.0 * std::tan(kPi * fc / GalaxianSound::kRate);
        const double den = two_t * two_t + d * wc * two_t + wc * wc;
        BandPass b;
        b.a1 = 2.0 * (wc * wc - two_t * two_t) / den;
        b.a2 = (two_t * two_t - d * wc * two_t + wc * wc) / den;
        b.b0 = d * wc * two_t / den * gain;
        return b;
    }();
    return bp;
}

} // namespace

void GalaxianSound::reset() {
    const bool moon = moon_cresta; // the board's model stays
    *this = GalaxianSound{};
    moon_cresta = moon;
    // Power on silently: let the capacitors reach their idle levels first.
    for (int i = 0; i < kRate / 2; ++i) step();
}

void GalaxianSound::write(int reg, uint8_t value) {
    if (reg >= 0 && reg < 8) latch_[size_t(reg)] = value & 1;
    else if (reg == kLfo) lfo_ = value & 0x0F;
    else if (reg == kPitch) pitch_ = value;
}

void GalaxianSound::astable(Astable555& s, bool run, double r1, double r2, double c, double cv, double high,
                            bool energy) {
    if (!run) {
        s = Astable555{};
        return;
    }
    if (cv < 0.25) return; // out of range: the output holds
    const double threshold = cv, trigger = cv / 2.0, v_charge = 5.0;
    const double t_charge = (r1 + r2) * c, t_discharge = r2 * c;
    bool ff = s.ff;
    int toggles = 0;
    if (s.v_cap >= threshold) {
        ff = false;
        ++toggles;
    } else if (s.v_cap <= trigger) {
        ff = true;
        ++toggles;
    }
    double v = s.v_cap, dt = kDt, x_time = 0.0;
    do {
        double next;
        if (ff) {
            next = v + (v_charge - v) * (1.0 - std::exp(-dt / t_charge));
            dt = 0.0;
            if (next >= threshold) {
                dt = t_charge * std::log(1.0 / (1.0 - (next - threshold) / (v_charge - v)));
                x_time = dt;
                next = threshold;
                ff = false;
                ++toggles;
            }
        } else {
            next = v - v * (1.0 - std::exp(-dt / t_discharge));
            dt = 0.0;
            if (next <= trigger) {
                if (next < trigger) dt = t_discharge * std::log(1.0 / (1.0 - (trigger - next) / v));
                x_time = dt;
                next = trigger;
                ff = true;
                ++toggles;
            }
        }
        v = next;
    } while (dt > 0.0);
    s.v_cap = v;
    x_time /= kDt;
    if (energy) {
        if (x_time == 0.0) x_time = 1.0;
        s.out = high * (ff ? x_time : 1.0 - x_time);
    } else {
        s.out = toggles >= 2 ? (s.ff ? 0.0 : high) : (ff ? high : 0.0);
    }
    s.ff = ff;
}

float GalaxianSound::step() {
    float v[kVoices];
    step(v);
    return v[kTone] + v[kHum] + v[kHit] + v[kShot];
}

void GalaxianSound::step(float* voices) {
    // Noise: the register runs at 2/3 of the master clock / 100, and a
    // flip-flop latches it on each rising edge of 2V (7.92 kHz).
    {
        constexpr double t_clock = 1.0 / (18432000.0 / 3.0 * 2.0 / 100.0);
        const double cycles = (lfsr_left_ + kDt) / t_clock;
        const int inc = int(cycles);
        lfsr_left_ = (cycles - inc) * t_clock;
        for (int k = 0; k < inc; ++k) {
            lfsr_ = (lfsr_ << 1 | uint32_t(lfsr_out_)) & 0x1FFFF;
            lfsr_out_ = int(((lfsr_ >> 4) ^ ~(lfsr_ >> 16)) & 1);
        }
        const double before = sq_phase_;
        sq_phase_ += 60.0 * 264.0 / 2.0 * kDt;
        if (std::floor(sq_phase_) != std::floor(before)) noise_ = lfsr_out_; // rising edge
        if (sq_phase_ >= 1024.0) sq_phase_ -= 1024.0;
    }

    // Swarm hum: the DAC (1 M, 470 k, 220 k, 100 k; 4.4 V through 15 k,
    // 330 k to ground) sets the current source charging C15 (1 uF) through
    // R21 (100 k) and Q2; the 555 discharges it at once at 2/3 of 5 V.
    {
        static constexpr double g[4] = {1.0 / 1000e3, 1.0 / 470e3, 1.0 / 220e3, 1.0 / 100e3};
        double num = 4.4 / 15e3, den = 1.0 / 15e3 + 1.0 / 330e3;
        for (int k = 0; k < 4; ++k) {
            den += g[k];
            if (lfo_ >> k & 1) num += kTtl * g[k];
        }
        const double v_dac = num / den;
        const double limit = v_dac + 0.7;
        const double i = std::max(0.0, (5.0 - limit) / 100e3);
        const double threshold = 5.0 * 2.0 / 3.0, trigger = 5.0 / 3.0, c = 1e-6;
        double dt = kDt, v = cc_cap_;
        bool ff = cc_ff_;
        do {
            if (ff) {
                if (i == 0.0) {
                    v -= v * (1.0 - std::exp(-dt / (10e6 * c)));
                    dt = 0.0;
                } else {
                    v += i * dt / c;
                    v = std::min(v, limit);
                    dt = 0.0;
                    if (v >= threshold) {
                        dt = c * (v - threshold) / i;
                        v = threshold;
                        ff = false;
                    }
                }
            } else { // immediate discharge
                v = trigger;
                ff = true;
            }
        } while (dt > 0.0);
        cc_cap_ = v;
        cc_ff_ = ff;
        // R31, R32 (47 k) and R33 (10 k) around an op-amp.
        const double gain = 10e3 / (1.0 / (1.0 / 47e3 + 1.0 / 47e3 + 1.0 / 10e3));
        const double cv = std::clamp(v * gain - 5.0 * 10e3 / 47e3, 0.0, 5.0);
        static constexpr double kR2[3] = {470e3, 330e3, 220e3};
        double sum = 0.0;
        for (size_t k = 0; k < 3; ++k) {
            astable(fs_[k], latch_[k] != 0, 100e3, kR2[k], 0.01e-6, cv, 4.5, true);
            sum += fs_[k].out;
        }
        // Three 10 k into C20 (0.1 uF).
        fs_mix_ += (sum / 3.0 - fs_mix_) * charge(10e3 / 3.0 * 0.1e-6);
    }

    // Tone generator: clocked at 1.536 MHz, reloaded with the pitch at each
    // overflow, stepping a 4-bit counter. 0xFF stops it.
    if (pitch_ != 0xFF) {
        for (int k = 0; k < 32; ++k) // 1.536 MHz / 48 kHz
            if (++count1_ > 255) {
                count1_ = pitch_;
                count2_ = (count2_ + 1) & 15;
            }
    }
    const double qa = (count2_ & 1) ? kTtl : 0.0, qc = (count2_ & 4) ? kTtl : 0.0, qd = (count2_ & 8) ? kTtl : 0.0;

    // First mixer: QA through R51 (33 k), QC through R50 (22 k) and through
    // R49 (10 k) with VOL1, QD through R52 (15 k) with VOL2, the hum through
    // R34 (5.1 k). The hum is played softer than on the board (kHumLevel).
    double num = qa / 33e3 + qc / 22e3;
    const double hum_num = fs_mix_ * kHumLevel / 5.1e3;
    double den = 1.0 / 33e3 + 1.0 / 22e3 + 1.0 / 5.1e3;
    if (latch_[6]) {
        num += qc / 10e3;
        den += 1.0 / 10e3;
    }
    if (latch_[7]) {
        num += qd / 15e3;
        den += 1.0 / 15e3;
    }
    // The tone and the hum apart (the mixer is linear), for the stereo.
    const double pre_tone = num / den, pre_hum = hum_num / den;

    // Explosion: the noise gates C21 (2.2 uF), charged through a diode from
    // HIT and let go through R35 + R36, into the band-pass filter.
    double hit_in;
    {
        const double u = std::max(0.0, (latch_[3] ? kTtl : 0.0) - 0.7);
        double diff = u - hit_cap_;
        if (noise_) {
            if (diff < 0) diff *= charge((150e3 + 22e3) * 2.2e-6);
            hit_cap_ += diff;
            hit_in = hit_cap_;
        } else {
            if (diff > 0) hit_cap_ = u;
            hit_in = 0.0;
        }
    }
    double hit;
    {
        const BandPass& bp = band_pass();
        constexpr double v_ref = 5.0 * 22e3 / (33e3 + 22e3);
        const double r_in = par(150e3, 22e3);
        const double v = ((hit_in - v_ref) / 150e3 + (0.0 - v_ref) / 22e3) * r_in;
        double out = -bp.a1 * bp_y1_ - bp.a2 * bp_y2_ + bp.b0 * v - bp.b0 * bp_x2_ + v_ref;
        bp_x2_ = bp_x1_;
        bp_x1_ = v;
        bp_y2_ = bp_y1_;
        out = std::clamp(out, 0.0, 5.0 - 1.5); // the op-amp's rails
        bp_y1_ = out - v_ref;
        hit = out;
    }

    // Shot: !FIRE charges C28 (47 uF) through R47 (2.2 k); that voltage and
    // the noise (R48 2.2 k, R46 10 k) are the control voltage of a 555 (R44
    // 10 k, R45 22 k, C27 10 nF), which gates C25 (1 uF), charged from FIRE
    // through a diode and let go through R41 (100 k).
    double shot;
    {
        const double inv = latch_[5] ? 0.0 : kTtl;
        fire_rc_ += (inv - fire_rc_) * charge(2.2e3 * 47e-6);
        const double cv = (noise_ * kTtl / 10e3 + fire_rc_ / 2.2e3) * par(10e3, 2.2e3);
        astable(fire_555_, true, 10e3, 22e3, 0.01e-6, cv, 1.0, false);
        const double u = std::max(0.0, (latch_[5] ? kTtl : 0.0) - 0.7);
        double diff = u - fire_cap_;
        if (fire_555_.out != 0.0) {
            if (diff < 0) diff *= charge(100e3 * 1e-6);
            fire_cap_ += diff;
            shot = fire_cap_;
        } else {
            if (diff > 0) fire_cap_ = u;
            shot = 0.0;
        }
    }

    // Final mixer: R34 (5.1 k), R40 (2.2 k, x0.6 as MAME's volume
    // adjustment), R43 (2.2 k) behind C26 (10 nF), R91 (10 k) to ground,
    // then the coupling capacitor C46 (0.1 uF) into the amplifier.
    const double r40 = 2.2e3 * 0.6;
    fire_hp_ += (shot - fire_hp_) * charge((moon_cresta ? 2.2e3 : par(2.2e3, 10e3)) * 0.01e-6);
    const double shot_ac = shot - fire_hp_;
    double part[kVoices];
    if (moon_cresta) {
        // One mixer: the tone's resistors (den without R34), the hum through
        // 15 k at the board's level, the explosion, the shot.
        const double hum = fs_mix_ / 15e3;
        const double r_total = 1.0 / (den - 1.0 / 5.1e3 + 1.0 / 15e3 + 1.0 / r40 + 1.0 / 2.2e3);
        part[kTone] = num * r_total;
        part[kHum] = hum * r_total;
        part[kHit] = hit / r40 * r_total;
        part[kShot] = shot_ac / 2.2e3 * r_total;
    } else {
        const double r_total = 1.0 / (1.0 / 5.1e3 + 1.0 / r40 + 1.0 / 2.2e3 + 1.0 / 10e3);
        // Each source's share of the output (the mixer and the coupling are
        // linear: their sum is the board's output).
        part[kTone] = pre_tone / 5.1e3 * r_total;
        part[kHum] = pre_hum / 5.1e3 * r_total;
        part[kHit] = hit / r40 * r_total;
        part[kShot] = shot_ac / 2.2e3 * r_total;
    }
    for (int k = 0; k < kVoices; ++k) {
        amp_cap_[size_t(k)] += (part[k] - amp_cap_[size_t(k)]) * charge(100e3 * 0.1e-6);
        voices[k] = float(part[k] - amp_cap_[size_t(k)]);
    }
}

} // namespace ae
