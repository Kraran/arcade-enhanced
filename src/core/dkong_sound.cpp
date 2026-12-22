#include "core/dkong_sound.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <type_traits>

namespace ae {

namespace {

constexpr double kDt = 1.0 / DonkeyKongSound::kRate;
constexpr double kPi = 3.14159265358979323846;
constexpr double kV = 5.0;       // the supply
constexpr double kDiode = 0.4;   // 1N5553

double par(double a, double b) { return a * b / (a + b); }
// What is left of an RC's difference after one sample.
double left(double rc) { return std::exp(-kDt / rc); }
double left(double rc, double dt) { return std::exp(-dt / rc); }

// The trigger capacitors (MAME dst_rcdisc_mod): the line, inverted, drives
// C through R1 + R2 (R2 alone when high) into R4, R3 beside it while the
// modulation is high.
struct Trigger {
    double low[2], high[4], drop[4], gain[2];
    Trigger(double r1, double r2, double r3, double r4, double c) {
        const double rc[2] = {std::max(1.0, r1 + r2), std::max(1.0, r2)};
        const double load[2] = {r4, par(r3, r4)};
        for (int k = 0; k < 2; ++k) {
            low[k] = left(c * rc[k]);
            gain[k] = r4 / (rc[k] + r4);
            for (int m = 0; m < 2; ++m) {
                high[m * 2 + k] = left(c * (rc[k] + load[m]));
                drop[m * 2 + k] = load[m] / (rc[k] + load[m]);
            }
        }
    }
    double step(double& v_cap, bool line_high, bool modulation) const {
        const double u = line_high ? 0.0 : kV;
        const int k = line_high ? 1 : 0, state = (modulation ? 2 : 0) + k;
        double diff = u - v_cap;
        if (diff * drop[state] < -0.6) { // the transistor's base clamps
            diff = u + 0.6 - v_cap;
            v_cap += diff - diff * low[k];
            return modulation ? 0.0 : -0.6;
        }
        v_cap += diff - diff * high[state];
        return modulation ? 0.0 : (u - v_cap) * gain[k];
    }
};

// A capacitor charged by a transistor, read across it (dst_rcintegrate,
// type 1) or at the collector (type 3, the amplifier).
struct Charger {
    double r1, r2, r3, gain, f, left0, left1, c0, c1;
    Charger(double r1_, double r2_, double r3_, double c) : r1(r1_), r2(r2_), r3(r3_) {
        gain = r2 / (r1 + r2);
        f = r2 / (r3 + r2);
        const double e0 = -(r1 / r2 * r3 + r1 + r3) * f * c, e1 = -(r1 + r2) * c;
        left0 = std::exp(kDt / e0);
        left1 = std::exp(kDt / e1);
        c0 = c / e0 * left0;
        c1 = c / e1 * left1;
    }
    static double collector_current(double v) { return 0.99 * 7e-15 * std::exp(v / 0.026 - 1.0); }
    // Returns the collector's current through R3.
    double step(double& v_cap, double& v_ce, double u) const {
        double iq = 0.0, rg = 0.0, ve = 0.0;
        if (u - 0.7 < v_cap * gain) {
            const double diff = 0.0 - v_cap;
            const double ic = c1 * diff;
            v_cap += diff - diff * left1;
            ve = v_cap * gain;
            rg = ve / ic;
        } else {
            const double diff = (kV - v_ce) * f - v_cap;
            const double ic = 0.0 - c0 * diff;
            v_cap += diff - diff * left0;
            iq = ic + (ic * r1 + v_cap) / r2;
            rg = (kV - v_ce) / iq;
            ve = (rg - r3) / rg * (kV - v_ce);
        }
        static const double full = collector_current(0.7);
        double iqc = full;
        if (u > 0.7 + ve) ve = u - 0.7;
        else iqc = collector_current(u - ve);
        const double next = kV - rg * iqc;
        v_ce = next < kV - 0.1 ? next : kV - 0.1; // (also when rg is not a number: nothing charged yet)
        v_ce = std::max(v_ce, 0.1);
        v_ce = 0.1 * v_ce + 0.9 * (kV - ve - iq * r3);
        return iq;
    }
};

// The 4049's transfer curve, from its datasheet (dss_inverter_osc).
double inverter(double v) {
    static const std::array<double, 500> table = [] {
        const double high = std::log(-std::log(0.98)), low = std::log(-std::log(0.02));
        const double b = (low - high) / std::log(3.5 / 1.5);
        const double a = std::exp(low - b * std::log(3.5 / kV));
        std::array<double, 500> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            const double x = double(i) / double(t.size() - 1);
            t[i] = x > 0.0 ? kV * std::exp(-a * std::pow(x, b)) : kV;
        }
        return t;
    }();
    if (v < 0.0) return kV;
    if (v > kV) return table.back();
    return table[size_t(double(table.size() - 1) * v / kV)];
}

struct InverterOsc {
    double w, wc, ratio;
    bool three; // three inverters in a row, else two
    InverterOsc(double rc, double rp, double c, bool three_)
        : w(left(rc * c)), wc(left(par(rc, rp) * c)), ratio(rp / (rp + rc)), three(three_) {}
    double step(double& v_cap, double& v_g2) const {
        double vi = v_cap + v_g2, g2, g3;
        if (three) {
            g2 = inverter(inverter(vi));
            g3 = inverter(g2);
        } else {
            g3 = inverter(vi);
            g2 = inverter(g3);
        }
        const double clamped = std::clamp(vi, -0.1, kV + 0.1);
        double diff;
        if (clamped != vi) {
            diff = g3 * ratio - (v_cap + g2) + clamped * (1.0 - ratio);
            diff -= diff * wc;
        } else {
            diff = g3 - (v_cap + g2);
            diff -= diff * w;
        }
        v_cap += diff;
        v_g2 = g2;
        return g3;
    }
};

// The 555's control voltage: the line and the oscillator through resistors,
// a capacitor, and the 555's own divider (dkong_custom_mixer).
struct ControlVoltage {
    double r3, current[2], total[2], charge[2];
    ControlVoltage(double r1, double r2, double r3_, double r4, double c) : r3(r3_) {
        const double in[2] = {par(r1 + r2, r3), par(r2, r3)};
        current[0] = kV / (r1 + r2);
        current[1] = 0.0;
        for (int k = 0; k < 2; ++k) {
            total[k] = par(in[k] + r4, par(5e3, 10e3));
            charge[k] = 1.0 - left(total[k] * c);
        }
    }
    double step(double& v, bool line_high, double osc) const {
        const int k = line_high ? 1 : 0;
        const double i = kV / 5e3 + current[k] + osc / r3;
        return v += (i * total[k] - v) * charge[k];
    }
};

struct Vco { // 47 k, 27 k
    double t_charge, t_discharge, charge, discharge;
    explicit Vco(double c)
        : t_charge((47e3 + 27e3) * c), t_discharge(27e3 * c), charge(1.0 - left(t_charge)),
          discharge(1.0 - left(t_discharge)) {}
    // The output's mean over the sample (dsd_555_astbl, energy output).
    double step(double& v_cap, double& out, bool& high, double cv) const {
        constexpr double kHigh = kV - 0.5;
        if (cv < 0.25) return out; // out of range: it holds
        const double threshold = cv, trigger = cv / 2.0;
        if (v_cap >= threshold) high = false;
        else if (v_cap <= trigger) high = true;
        double v = v_cap, dt = kDt, x = 0.0;
        bool whole = true;
        do {
            if (high) {
                double next = v + (kV - v) * (whole ? charge : 1.0 - left(t_charge, dt));
                dt = 0.0;
                if (next >= threshold) {
                    dt = t_charge * std::log(1.0 / (1.0 - (next - threshold) / (kV - v)));
                    x = dt;
                    next = threshold;
                    high = false;
                    whole = false;
                }
                v = next;
            } else {
                double next = v - v * (whole ? discharge : 1.0 - left(t_discharge, dt));
                dt = 0.0;
                if (next <= trigger) {
                    if (next < trigger) dt = t_discharge * std::log(1.0 / (1.0 - (trigger - next) / v));
                    x = dt;
                    next = trigger;
                    high = true;
                    whole = false;
                }
                v = next;
            }
        } while (dt > 0.0);
        v_cap = v;
        x /= kDt;
        if (x == 0.0) x = 1.0;
        return out = kHigh * (high ? x : 1.0 - x);
    }
};

// A series capacitor into a resistor: what passes.
double couple(double& v_cap, double in, double charge) {
    const double out = in - v_cap;
    v_cap += out * charge;
    return out;
}

// The DAC's Sallen-Key low-pass filter: 5.6 k twice, 22 nF and 10 nF.
struct LowPass {
    double a1, a2, b0;
    LowPass() {
        const double r = 5.6e3, c1 = 22e-9, c2 = 10e-9, root = std::sqrt(c1 * c2 * r * r);
        const double fc = 1.0 / (2.0 * kPi * root), d = c2 * (r + r) / root;
        const double two_t = 2.0 / kDt, wc = two_t * std::tan(kPi * fc * kDt);
        const double den = two_t * two_t + d * wc * two_t + wc * wc;
        a1 = 2.0 * (wc * wc - two_t * two_t) / den;
        a2 = (two_t * two_t - d * wc * two_t + wc * wc) / den;
        b0 = wc * wc / den;
    }
};

// The parts, by their schematic values.
struct Circuit {
    // Stomp: R10, R9, C21; R7, R8, C20; R5, R4 + R3 beside R6, C19.
    Trigger stomp_trigger{10e3, 0.0, 0.0, 10e3, 1e-6};
    double stomp_rise = left(110e3 * 3.3e-6), stomp_fall = left(10e3 * 3.3e-6);
    Charger stomp{750.0, par(2e3 + 5.1e3, 4.7e3), 0.0, 1e-6};
    // Jump: R38, R39, C26; R32, R50, R51, R49, C24; C 47 nF; R31, C18; R29, R30, C17; R27, R28, C16.
    InverterOsc jump_osc{18e3, 3.3e6, 3.3e-6, true};
    ControlVoltage jump_cv{10e3, 10e3, 10e3, 1.2e3, 10e-6};
    Vco jump_555{47e-9};
    Trigger jump_trigger{10e3, 0.0, 0.0, 10e3, 1e-6};
    double jump_rise = left(110e3 * 4.7e-6), jump_fall = left(10e3 * 4.7e-6);
    Charger jump{150.0, par(4.7e3, 2e3 + 5.1e3), 0.0, 1e-6};
    // Walk: R47, R48, C30; R36, R45, R46, R44, C29; C 33 nF; R36, R18, R35, R17, C25; R15 + R16, C23.
    InverterOsc walk_osc{4.3e3, 43e3, 10e-6, false};
    ControlVoltage walk_cv{1e3, 10e3, 12e3, 1.2e3, 3.3e-6};
    Vco walk_555{33e-9};
    Trigger walk_trigger{1e3, 4.7e3, 1e3, 10e3, 3.3e-6};
    double walk_couple = 1.0 - left((5.6e3 + 5.6e3) * 4.7e-6);
    LowPass dac;
    // Mixer: 47 k each, 10 k to ground, C159, C12; amplifier: 150, 1 k, 33 uF.
    double mix_r = 1.0 / (4.0 / 47e3 + 1.0 / 10e3);
    double mix_low = 1.0 - left(mix_r * 100e-9), mix_couple = 1.0 - left(100e3 * 1e-6);
    Charger amp{0.0, 150.0, 1000.0, 33e-6};
    double out1 = 1.0 - left(50e3 * 33e-6), out2 = 1.0 - left(1e3 * 4.7e-6);
};

const Circuit& circuit() {
    static const Circuit c;
    return c;
}

} // namespace

void DonkeyKongSound::reset() {
    // Two silent seconds: the capacitors reach their idle levels.
    static const DonkeyKongSound idle = [] {
        DonkeyKongSound s;
        s.dac_ = 0;
        for (int i = 0; i < 2 * kRate; ++i) s.step();
        return s;
    }();
    *this = idle;
}

float DonkeyKongSound::step() { return float(sample()); }

double DonkeyKongSound::sample() {
    const Circuit& k = circuit();

    // Noise: the shift register, clocked at 4 kHz (2VF), counts a 3-bit
    // counter up; its last bit is the stomp's rumble.
    {
        constexpr double kClock = 1.0 / 4000.0;
        const double cycles = (lfsr_left_ + kDt) / kClock;
        const int inc = int(cycles);
        lfsr_left_ = (cycles - inc) * kClock;
        const int before = lfsr_out_;
        for (int i = 0; i < inc; ++i) {
            lfsr_ = (lfsr_ << 1 | uint32_t(lfsr_out_ ^ 1)) & 0xFFFFFF;
            lfsr_out_ = int((lfsr_ >> 10 ^ lfsr_ >> 23) & 1);
        }
        if (lfsr_out_ && !before) noise_count_ = (noise_count_ + 1) & 7;
    }
    const double rumble = noise_count_ > 3 ? kV : 0.0;

    // Stomp.
    double level = k.stomp_trigger.step(stomp_trigger_, !effect_[2], false) > 0.6 ? 0.0 : kV;
    stomp_level_ += (level - stomp_level_) * (1.0 - (level > 0.0 ? k.stomp_rise : k.stomp_fall));
    k.stomp.step(stomp_.v_cap, stomp_.v_ce, std::max({0.0, stomp_level_ - kDiode, rumble - 2.0 * kDiode}));
    const double stomp = stomp_.v_cap * 5.1 / 7.1;

    // Jump.
    const double jump_osc = k.jump_osc.step(jump_osc_.v_cap, jump_osc_.v_g2);
    const double jump_tone = k.jump_555.step(jump_555_.v_cap, jump_555_.out, jump_555_.high,
                                             k.jump_cv.step(jump_cv_, !effect_[1], jump_osc));
    level = k.jump_trigger.step(jump_trigger_, !effect_[1], false) > 0.6 ? 0.0 : kV;
    jump_level_ += (level - jump_level_) * (1.0 - (level > 0.0 ? k.jump_rise : k.jump_fall));
    k.jump.step(jump_.v_cap, jump_.v_ce, std::max({0.0, jump_level_ - kDiode, jump_tone - 2.0 * kDiode}));
    const double jump = jump_.v_cap * 5.1 / 7.1;

    // Walk.
    const double walk_osc = k.walk_osc.step(walk_osc_.v_cap, walk_osc_.v_g2);
    const double walk_tone = k.walk_555.step(walk_555_.v_cap, walk_555_.out, walk_555_.high,
                                             k.walk_cv.step(walk_cv_, !effect_[0], walk_osc));
    const double walk =
        couple(walk_couple_, k.walk_trigger.step(walk_trigger_, !effect_[0], walk_tone > 0.6), k.walk_couple) * 0.5;

    // DAC: while the processor lets go of the level it falls (R20, C32:
    // 0.1 s), then the low-pass filter and the volume (VR2, 90 % as MAME).
    const bool falling = !sustain_;
    if (!decaying_) {
        if (falling) {
            decaying_ = true;
            decay_t_ = 0.0;
        }
        decay_out_ = 0.0;
    } else if (falling) {
        decay_out_ = std::exp(-decay_t_ / (10e3 * 10e-6));
        decay_t_ += kDt;
    } else {
        decaying_ = false;
    }
    const double x = dac_ * (kV / 256.0) * ((falling ? 0.0 : 1.0) + decay_out_);
    const double y = -k.dac.a1 * fy1_ - k.dac.a2 * fy2_ + k.dac.b0 * (x + 2.0 * fx1_ + fx2_);
    fx2_ = fx1_;
    fx1_ = x;
    fy2_ = fy1_;
    fy1_ = y;
    const double dac = y * 0.9;

    // Mixer and amplifier.
    voices_ = {walk, jump, stomp, dac};
    mix_low_ += ((stomp + jump + dac + walk) / 47e3 * k.mix_r - mix_low_) * k.mix_low;
    mix_couple_ += (mix_low_ - mix_couple_) * k.mix_couple;
    const double in = mix_low_ - mix_couple_ + kV * 43.0 / 143.0;
    const double iq = k.amp.step(amp_.v_cap, amp_.v_ce, in);
    const double amp = std::max(0.0, kV - iq * k.amp.r3);
    return couple(out2_, couple(out1_, amp, k.out1), k.out2) * (3.41 / kV * 0.9);
}

// ----------------------------------------------------------------- stereo

void DonkeyKongStereo::step(float mono, const std::array<double, DonkeyKongSound::kVoices>& voices,
                            const std::array<float, DonkeyKongSound::kVoices>& places, float& left, float& right) {
    // The mixer's low-pass filter, then the amplifier as measured on the
    // circuit above (it turns the signal over): its gain, its high end, and
    // the bass its emitter takes away; then the last coupling.
    static const double mixer = circuit().mix_r / 47e3, mix_low = circuit().mix_low, last = circuit().out2;
    static const double high_end = 1.0 - std::exp(-2.0 * kPi * 697.0 * kDt);
    static const double bass_end = 1.0 - std::exp(-2.0 * kPi * 86.4 * kDt);
    constexpr double kGain = -5.74, kBassTaken = 0.62;
    static const double glide = 1.0 - std::exp(-kDt / 5e-3);
    double l = mono, r = mono;
    for (size_t i = 0; i < voices.size(); ++i) {
        Path& p = paths_[i];
        const double in = voices[i] * mixer;
        if (!settled_) { // as if the level had always been there: no thump
            p.mix = p.low = p.bass = in;
            p.couple = in * (1.0 - kBassTaken);
            p.place = places[i];
        }
        p.mix += (in - p.mix) * mix_low;
        p.low += (p.mix - p.low) * high_end;
        p.bass += (p.low - p.bass) * bass_end;
        const double part = couple(p.couple, p.low - kBassTaken * p.bass, last) * kGain;
        p.place += (places[i] - p.place) * glide;
        const double angle = (1.0 + std::clamp(p.place, -1.0, 1.0)) * kPi / 4.0; // the same power everywhere
        l += part * (std::sqrt(2.0) * std::cos(angle) - 1.0);
        r += part * (std::sqrt(2.0) * std::sin(angle) - 1.0);
    }
    settled_ = true;
    left = float(l);
    right = float(r);
}

// ------------------------------------------------------------------ state

template <class S, class F> void DonkeyKongSound::visit(S& s, F&& f) {
    for (auto& e : s.effect_) f(e);
    f(s.dac_), f(s.sustain_), f(s.lfsr_), f(s.lfsr_left_), f(s.lfsr_out_), f(s.noise_count_);
    f(s.stomp_trigger_), f(s.stomp_level_), f(s.stomp_.v_cap), f(s.stomp_.v_ce);
    f(s.jump_osc_.v_cap), f(s.jump_osc_.v_g2), f(s.jump_cv_), f(s.jump_trigger_), f(s.jump_level_);
    f(s.jump_555_.v_cap), f(s.jump_555_.out), f(s.jump_555_.high), f(s.jump_.v_cap), f(s.jump_.v_ce);
    f(s.walk_osc_.v_cap), f(s.walk_osc_.v_g2), f(s.walk_cv_), f(s.walk_trigger_), f(s.walk_couple_);
    f(s.walk_555_.v_cap), f(s.walk_555_.out), f(s.walk_555_.high);
    f(s.decaying_), f(s.decay_t_), f(s.decay_out_), f(s.fx1_), f(s.fx2_), f(s.fy1_), f(s.fy2_);
    f(s.mix_low_), f(s.mix_couple_), f(s.amp_.v_cap), f(s.amp_.v_ce), f(s.out1_), f(s.out2_);
}

void DonkeyKongSound::save(std::vector<uint8_t>& out) const {
    visit(*this, [&](const auto& v) {
        using T = std::remove_cvref_t<decltype(v)>;
        uint64_t bits;
        if constexpr (std::is_same_v<T, double>) bits = std::bit_cast<uint64_t>(v);
        else bits = uint64_t(v);
        const int bytes = std::is_same_v<T, bool> ? 1 : int(sizeof(T));
        for (int k = 0; k < bytes; ++k) out.push_back(uint8_t(bits >> (8 * k)));
    });
}

bool DonkeyKongSound::load(const uint8_t*& p, const uint8_t* end) {
    DonkeyKongSound s;
    bool ok = true;
    visit(s, [&](auto& v) {
        using T = std::remove_cvref_t<decltype(v)>;
        const int bytes = std::is_same_v<T, bool> ? 1 : int(sizeof(T));
        if (!ok || end - p < bytes) {
            ok = false;
            return;
        }
        uint64_t bits = 0;
        for (int k = 0; k < bytes; ++k) bits |= uint64_t(*p++) << (8 * k);
        if constexpr (std::is_same_v<T, double>) {
            v = std::bit_cast<double>(bits);
            ok = std::isfinite(v);
        } else if constexpr (std::is_same_v<T, bool>) {
            v = bits != 0;
        } else {
            v = T(bits);
        }
    });
    if (!ok || s.lfsr_left_ < 0.0 || s.lfsr_left_ > 1.0) return false;
    s.lfsr_out_ &= 1;
    s.noise_count_ &= 7;
    *this = s;
    return true;
}

} // namespace ae
