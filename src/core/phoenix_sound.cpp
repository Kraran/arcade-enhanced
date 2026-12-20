#include "core/phoenix_sound.h"

#include <cmath>
#include <cstring>

namespace ae {

namespace {

constexpr double kEffectDt = 1.0 / PhoenixSound::kEffectRate;

double rc_exp(double rc) { return 1.0 - std::exp(-kEffectDt / rc); }
double rc_exp_dt(double rc, double dt) { return 1.0 - std::exp(-dt / rc); }
double parallel(double a, double b) { return 1.0 / (1.0 / a + 1.0 / b); }

// The MM6221AA's tunes, as MAME's tms36xx.cpp writes them: frequencies in
// 1/1024 of the chip's clock (372 Hz), six harmonics per note.
constexpr int kFscale = 1024;
#define C(n) (int)((kFscale << (n - 1)) * 1.18921)
#define Cx(n) (int)((kFscale << (n - 1)) * 1.25992)
#define D(n) (int)((kFscale << (n - 1)) * 1.33484)
#define Dx(n) (int)((kFscale << (n - 1)) * 1.41421)
#define E(n) (int)((kFscale << (n - 1)) * 1.49831)
#define F(n) (int)((kFscale << (n - 1)) * 1.58740)
#define Fx(n) (int)((kFscale << (n - 1)) * 1.68179)
#define G(n) (int)((kFscale << (n - 1)) * 1.78180)
#define Gx(n) (int)((kFscale << (n - 1)) * 1.88775)
#define A(n) (int)((kFscale << n))
#define Ax(n) (int)((kFscale << n) * 1.05946)
#define B(n) (int)((kFscale << n) * 1.12246)

// Tune 1: an "alarm" MAME made up (never heard on a board).
// Tune 2: "Für Elise". Tune 3: the theme ("Jeux interdits").
// 32 notes, the rest silent.
const int kTune1[96 * 6] = {
    C(3), 0, 0, C(2), 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, C(4), 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, C(2), 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, C(4), 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
    C(3), 0, 0, 0, 0, 0,
    G(3), 0, 0, 0, 0, 0,
};

// 48 notes, the rest silent.
const int kTune2[96 * 6] = {
    D(3), D(4), D(5), 0, 0, 0,
    Cx(3), Cx(4), Cx(5), 0, 0, 0,
    D(3), D(4), D(5), 0, 0, 0,
    Cx(3), Cx(4), Cx(5), 0, 0, 0,
    D(3), D(4), D(5), 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    C(3), C(4), C(5), 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    D(1), D(2), D(3), 0, 0, 0,
    G(1), G(2), G(3), 0, 0, 0,
    Ax(1), Ax(2), Ax(3), 0, 0, 0,
    D(2), D(3), D(4), 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    D(1), D(2), D(3), 0, 0, 0,
    A(1), A(2), A(3), 0, 0, 0,
    D(2), D(3), D(4), 0, 0, 0,
    Fx(2), Fx(3), Fx(4), 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    D(1), D(2), D(3), 0, 0, 0,
    G(1), G(2), G(3), 0, 0, 0,
    Ax(1), Ax(2), Ax(3), 0, 0, 0,
    D(3), D(4), D(5), 0, 0, 0,
    Cx(3), Cx(4), Cx(5), 0, 0, 0,
    D(3), D(4), D(5), 0, 0, 0,
    Cx(3), Cx(4), Cx(5), 0, 0, 0,
    D(3), D(4), D(5), 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    C(3), C(4), C(5), 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    D(1), D(2), D(3), 0, 0, 0,
    G(1), G(2), G(3), 0, 0, 0,
    Ax(1), Ax(2), Ax(3), 0, 0, 0,
    D(2), D(3), D(4), 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    D(1), D(2), D(3), 0, 0, 0,
    A(1), A(2), A(3), 0, 0, 0,
    D(2), D(3), D(4), 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, G(2), G(3), G(4),
    D(1), D(2), D(3), 0, 0, 0,
    G(1), G(2), G(3), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
};

// 96 notes, the rest silent.
const int kTune3[96 * 6] = {
    A(2), A(3), A(4), D(1), D(2), D(3),
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), A(1), A(2), A(3),
    0, 0, 0, 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), F(1), F(2), F(3),
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), F(1), F(2), F(3),
    0, 0, 0, 0, 0, 0,
    D(2), D(3), D(4), F(1), F(2), F(3),
    0, 0, 0, 0, 0, 0,
    D(2), D(3), D(4), A(1), A(2), A(3),
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    D(3), D(4), D(5), D(1), D(2), D(3),
    0, 0, 0, 0, 0, 0,
    0, 0, 0, D(1), D(2), D(3),
    0, 0, 0, F(1), F(2), F(3),
    0, 0, 0, A(1), A(2), A(3),
    0, 0, 0, D(2), D(2), D(2),
    D(3), D(4), D(5), D(1), D(2), D(3),
    0, 0, 0, 0, 0, 0,
    C(3), C(4), C(5), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    Ax(2), Ax(3), Ax(4), Ax(1), Ax(2), Ax(3),
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    G(2), G(3), G(4), G(1), G(2), G(3),
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), A(1), A(2), A(3),
    0, 0, 0, 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    Cx(3), Cx(4), Cx(5), A(1), A(2), A(3),
    0, 0, 0, 0, 0, 0,
    Ax(2), Ax(3), Ax(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), F(1), F(2), F(3),
    0, 0, 0, 0, 0, 0,
    G(2), G(3), G(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), D(1), D(2), D(3),
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    D(2), D(3), D(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), E(1), E(2), E(3),
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), Ax(1), Ax(2), Ax(3),
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    E(2), E(3), E(4), F(1), F(2), F(3),
    0, 0, 0, 0, 0, 0,
    D(2), D(3), D(4), D(1), D(2), D(3),
    0, 0, 0, 0, 0, 0,
    F(2), F(3), F(4), A(1), A(2), A(3),
    0, 0, 0, 0, 0, 0,
    A(2), A(3), A(4), F(1), F(2), F(3),
    0, 0, 0, 0, 0, 0,
    D(3), D(4), D(5), D(1), D(2), D(3),
    0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0,
};
#undef C
#undef Cx
#undef D
#undef Dx
#undef E
#undef F
#undef Fx
#undef G
#undef Gx
#undef A
#undef Ax
#undef B

const int* const kTunes[] = {nullptr, kTune1, kTune2, kTune3};

constexpr int kVmax = 0x7FFF;
// Voices enabled by the board's decays (16' 0.50 s and 4' 1.05 s), each
// twice (the two banks that alternate notes).
constexpr int kEnable = 0x249, kVoices = 4;
constexpr int kDecay16 = int(kVmax / 0.50), kDecay4 = int(kVmax / 1.05);
constexpr int kTuneSpeed = int(kVmax / 0.21);
constexpr int kBaseFreq = 372;

// The noise's 18-bit shift register, 32 bits per entry (MAME m_poly18).
struct Poly18 {
    uint32_t bits[1u << 13];
    Poly18() {
        uint32_t shiftreg = 0;
        for (uint32_t i = 0; i < (1u << 13); ++i) {
            uint32_t b = 0;
            for (int j = 0; j < 32; ++j) {
                b = (b >> 1) | (shiftreg << 31);
                if (((shiftreg >> 16) & 1) == ((shiftreg >> 17) & 1)) shiftreg = (shiftreg << 1) | 1;
                else shiftreg <<= 1;
            }
            bits[i] = b;
        }
    }
};
const Poly18& poly18() {
    static const Poly18 p;
    return p;
}

constexpr int32_t kNoiseVmax = 32767;

} // namespace

void PhoenixSound::reset() {
    *this = PhoenixSound{};
}

// ------------------------------------------------------------- effects

double PhoenixSound::astable(Astable& s, double r1, double r2, double c, double cv, bool out_energy, double high,
                             double prev_out) {
    int count_f = 0;
    double x_time = 0.0;
    double v_cap = s.v_cap;
    int flip_flop = s.flip_flop;
    double threshold = 5.0 * 2.0 / 3.0, trigger = 5.0 / 3.0;
    if (cv >= 0.0) {
        // Under 0.25 V the circuit would run far out of range: MAME leaves it.
        if (cv < 0.25) return prev_out;
        threshold = cv;
        trigger = cv / 2.0;
        if (v_cap >= threshold) {
            flip_flop = 0;
            ++count_f;
        } else if (v_cap <= trigger) {
            flip_flop = 1;
        }
    }
    const double v_charge = 5.0;
    if (c != s.last_c) {
        s.t_charge = (r1 + r2) * c;
        s.t_discharge = r2 * c;
        s.exp_charge = rc_exp(s.t_charge);
        s.exp_discharge = rc_exp(s.t_discharge);
        s.last_c = c;
    }
    double dt = kEffectDt;
    bool update_exponent = false;
    double v_next = 0.0;
    do {
        if (flip_flop) {
            const double e = update_exponent ? rc_exp_dt(s.t_charge, dt) : s.exp_charge;
            v_next = v_cap + (v_charge - v_cap) * e;
            dt = 0.0;
            if (v_next >= threshold) {
                dt = s.t_charge * std::log(1.0 / (1.0 - ((v_next - threshold) / (v_charge - v_cap))));
                x_time = dt;
                v_next = threshold;
                flip_flop = 0;
                ++count_f;
                update_exponent = true;
            }
        } else {
            const double e = update_exponent ? rc_exp_dt(s.t_discharge, dt) : s.exp_discharge;
            v_next = v_cap - v_cap * e;
            dt = 0.0;
            if (v_next <= trigger) {
                if (v_next < trigger) dt = s.t_discharge * std::log(1.0 / (1.0 - ((trigger - v_next) / v_cap)));
                x_time = dt;
                v_next = trigger;
                flip_flop = 1;
                update_exponent = true;
            }
        }
        v_cap = v_next;
    } while (dt != 0.0);
    s.v_cap = v_cap;
    s.flip_flop = flip_flop;
    x_time /= kEffectDt;
    if (out_energy) {
        if (x_time == 0.0) x_time = 1.0;
        return high * (flip_flop ? x_time : (1.0 - x_time));
    }
    return count_f ? count_f + x_time : 0.0;
}

double PhoenixSound::note(Note& s, double clock, int data) {
    const int inc = int(clock);
    double x_time = clock - inc;
    const int last_count2 = s.count2;
    if (data != 0x0F) {
        for (int k = 0; k < inc; ++k) {
            if (++s.count1 > 0x0F) {
                s.count1 = data;
                if (++s.count2 > 1) s.count2 = 0;
            }
        }
    }
    double v = s.count2;
    if (s.count2 != last_count2) {
        if (x_time == 0.0) x_time = 1.0;
        v = last_count2;
        if (s.count2 > last_count2) v += (s.count2 - last_count2) * x_time;
        else v -= (last_count2 - s.count2) * x_time;
    }
    return v;
}

void PhoenixSound::effects_write(int latch, uint8_t v) {
    if (latch == 0) {
        e2_data_ = v & 0x0F;
        e2_freq_ = uint8_t((v & 0x30) >> 4);
    } else {
        e1_data_ = v & 0x0F;
        e1_filt_ = (v & 0x20) != 0;
        e1_freq_ = (v & 0x10) != 0;
    }
}

double PhoenixSound::effects_step() {
    constexpr double kLogic1 = 3.4; // DEFAULT_TTL_V_LOGIC_1

    // Effect 1 (shield, a bird blowing up, the sirens, the mothership):
    // C7 charged through the open collector inverter (R22 470, R23 100 k,
    // R24 33 k) sets the control voltage of a 555 (R25, R26 47 k, C8 1 nF)
    // clocking the preset counter IC13 and the flip-flop IC21.
    {
        static const double kV = 12.0 - 0.5;
        static const double kR = parallel(470.0, 33e3);
        static const double kV1 = kV / (100e3 + kR) * kR + 0.5;
        static const double kExp1 = rc_exp(parallel(100e3, kR) * 6.8e-6);
        static const double kV0 = kV / (100e3 + 33e3) * 33e3 + 0.5;
        static const double kExp0 = rc_exp(parallel(100e3, 33e3) * 6.8e-6);
        rc4_v_ += ((e1_freq_ ? kV1 : kV0) - rc4_v_) * (e1_freq_ ? kExp1 : kExp0);
        rc4_v_ = std::fmin(std::fmax(rc4_v_, 0.0), 12.0 - 1.5);
    }
    n21_ = astable(a21_, 47e3, 47e3, 0.001e-6, rc4_v_, false, 0.0, n21_);
    const double n22 = note(note22_, n21_, e1_data_);
    const double n23 = e1_filt_ ? kLogic1 * 100e3 / (10e3 + 100e3) : kLogic1;
    const double n24 = n22 * n23;
    static const double kExp25 = rc_exp(parallel(10e3, 100e3) * 0.047e-6);
    rc25_ += (n24 - rc25_) * kExp25;
    snd1_ = e1_filt_ ? rc25_ : n24;

    // Effect 2 (birds flying, hits): IC44 (R40 47 k, R41 100 k, C16-C18
    // picked by bits 4-5) and the slow IC51 (510 k, 510 k, 1 uF) mixed on
    // C22 into the control voltage of IC50 (R47, R48 20 k, C23 1 nF), which
    // clocks IC14 and the other half of IC21.
    const double n30 = 0.01e-6 + ((e2_freq_ & 1) ? 0.47e-6 : 0.0) + ((e2_freq_ & 2) ? 1e-6 : 0.0);
    const double n32 = (e2_freq_ & 2) ? kLogic1 / 2.0 : kLogic1;
    n33_ = astable(a33_, 47e3, 100e3, n30, -1.0, true, 4.0, n33_);
    n34_ = astable(a34_, 510e3, 510e3, 1e-6, -1.0, true, 4.0, n34_);
    static const double kR35 = 1.0 / (1.0 / 10e3 + 1.0 / 10.2e3 + 1.0 / 5e3 + 1.0 / 10e3);
    const double n35 = (n33_ / 10e3 + n34_ / 10.2e3 + 5.0 / 5e3) * kR35;
    const double n36 = (n34_ + n35) / 2.0;
    static const double kExp37 =
        rc_exp(1.0 / (1.0 / 5.1e3 + (1.0 / (5.1e3 + 1.0 / (1.0 / 10e3 + 1.0 / 5e3 + 1.0 / 10e3)))) * 100e-6);
    rc37_ += (n36 - rc37_) * kExp37;
    static const double kR38 = 1.0 / (1.0 / 10e3 + 1.0 / 5.1e3 + 1.0 / 5e3 + 1.0 / 10e3);
    const double n38 = (n33_ / 10e3 + rc37_ / 5.1e3 + 5.0 / 5e3) * kR38;
    n39_ = astable(a39_, 20e3, 20e3, 0.001e-6, n38, false, 0.0, n39_);
    snd2_ = note(note40_, n39_, e2_data_) * n32;

    // The output mixer: R19+R21 57 k and R38+R47 30 k through C6 and C31
    // (10 uF), VR1 10 k to ground, then C32 to the amplifier (MAME's 100 k).
    static const double kRTotal = 1.0 / (1.0 / 57e3 + 1.0 / 30e3 + 1.0 / 20e3 + 1.0 / 20e3 + 1.0 / 10e3);
    static const double kExpC0 = rc_exp(parallel(57e3, 10e3) * 10e-6);
    static const double kExpC1 = rc_exp(parallel(30e3, 10e3) * 10e-6);
    static const double kExpAmp = rc_exp(100e3 * 10e-6);
    mix_cap_[0] += (snd1_ - mix_cap_[0]) * kExpC0;
    mix_cap_[1] += (snd2_ - mix_cap_[1]) * kExpC1;
    // The two effects apart (the mixer is linear: their sum is the board's
    // output), each through its share of the amplifier's capacitor.
    const double v1 = (snd1_ - mix_cap_[0]) / 57e3 * kRTotal, v2 = (snd2_ - mix_cap_[1]) / 30e3 * kRTotal;
    mix_amp_[0] += (v1 - mix_amp_[0]) * kExpAmp;
    mix_amp_[1] += (v2 - mix_amp_[1]) * kExpAmp;
    constexpr double kGain = 40000.0 / 32768.0;
    out1_ = (v1 - mix_amp_[0]) * kGain;
    out2_ = (v2 - mix_amp_[1]) * kGain;
    return out1_ + out2_;
}

// ---------------------------------------------------------------- noise

int PhoenixSound::update_c24() {
    // Bit 6 low charges C24 (6.8 uF) through R51 (330) and R49 (1 k); high,
    // R52 (20 k) discharges it.
    constexpr double kC24 = 6.8e-6, kR49 = 1000, kR51 = 330, kR52 = 20000;
    if (latch_a_ & 0x40) {
        if (c24_level_ > 0) {
            c24_counter_ -= int(c24_level_ / (kR52 * kC24));
            if (c24_counter_ <= 0) {
                const int n = -c24_counter_ / kNoiseRate + 1;
                c24_counter_ += n * kNoiseRate;
                if ((c24_level_ -= n) < 0) c24_level_ = 0;
            }
        }
    } else if (c24_level_ < kNoiseVmax) {
        c24_counter_ -= int((kNoiseVmax - c24_level_) / ((kR51 + kR49) * kC24));
        if (c24_counter_ <= 0) {
            const int n = -c24_counter_ / kNoiseRate + 1;
            c24_counter_ += n * kNoiseRate;
            if ((c24_level_ += n) > kNoiseVmax) c24_level_ = kNoiseVmax;
        }
    }
    return kNoiseVmax - c24_level_;
}

int PhoenixSound::update_c25() {
    // Bit 7 high charges C25 (6.8 uF) through R50 (1 k) and R53 (330); low,
    // R54 (47 k) discharges it.
    constexpr double kC25 = 6.8e-6, kR50 = 1000, kR53 = 330, kR54 = 47000;
    if (latch_a_ & 0x80) {
        if (c25_level_ < kNoiseVmax) {
            c25_counter_ -= int((kNoiseVmax - c25_level_) / ((kR50 + kR53) * kC25));
            if (c25_counter_ <= 0) {
                const int n = -c25_counter_ / kNoiseRate + 1;
                c25_counter_ += n * kNoiseRate;
                if ((c25_level_ += n) > kNoiseVmax) c25_level_ = kNoiseVmax;
            }
        }
    } else if (c25_level_ > 0) {
        c25_counter_ -= int(c25_level_ / (kR54 * kC25));
        if (c25_counter_ <= 0) {
            const int n = -c25_counter_ / kNoiseRate + 1;
            c25_counter_ += n * kNoiseRate;
            if ((c25_level_ -= n) < 0) c25_level_ = 0;
        }
    }
    return c25_level_;
}

double PhoenixSound::noise_step() {
    const int vc24 = update_c24();
    const int vc25 = update_c25();
    int sum = 0;
    // The two levels set the rate of a 555 (R 47 k / 1 k, C 0.05 uF: 588 Hz,
    // R71 2.7 k in parallel with R73: 6325 Hz).
    const int level = vc24 < vc25 ? vc24 + (vc25 - vc24) / 2 : vc25 + (vc24 - vc25) / 2;
    const int frequency = 588 + 6325 * level / 32768;
    noise_counter_ -= frequency;
    if (noise_counter_ <= 0) {
        const int n = (-noise_counter_ / kNoiseRate) + 1;
        noise_counter_ += n * kNoiseRate;
        polyoffs_ = (polyoffs_ + n) & 0x3FFFF;
        polybit_ = int((poly18().bits[polyoffs_ >> 5] >> (polyoffs_ & 31)) & 1);
    }
    if (!polybit_) sum += vc24;
    // A crude 400 Hz low pass (MAME's guess).
    lowpass_counter_ -= 400;
    if (lowpass_counter_ <= 0) {
        lowpass_counter_ += kNoiseRate;
        lowpass_polybit_ = polybit_;
    }
    if (!lowpass_polybit_) sum += vc25;
    sum /= 2;
    if (sum > 32768) sum = 32768;
    return sum / 32768.0;
}

// --------------------------------------------------------------- melody

void PhoenixSound::melody_write(uint8_t b) {
    const int tune = (b >> 6) & 3;
    if (tune == tune_num_) return;
    tune_num_ = tune;
    tune_ofs_ = 0;
    tune_max_ = 96;
}

double PhoenixSound::melody_step() {
    const int* tune = kTunes[tune_num_];
    if (!tune) return 0.0;
    constexpr int rate = kMelodyRate;
    int sum = 0;
    static const int kDecay[12] = {kDecay16, 0, 0, kDecay4, 0, 0, kDecay16, 0, 0, kDecay4, 0, 0};
    for (int v = 0; v < 12; ++v) {
        if (vol_[size_t(v)] > 0) {
            vol_counter_[size_t(v)] -= kDecay[v];
            while (vol_counter_[size_t(v)] <= 0) {
                vol_counter_[size_t(v)] += rate;
                if (vol_[size_t(v)]-- <= 0) {
                    frequency_[size_t(v)] = 0;
                    vol_[size_t(v)] = 0;
                    break;
                }
            }
        }
    }
    tune_counter_ -= kTuneSpeed;
    if (tune_counter_ <= 0) {
        const int n = (-tune_counter_ / rate) + 1;
        tune_counter_ += n * rate;
        if ((note_counter_ -= n) <= 0) {
            note_counter_ += kVmax;
            if (tune_ofs_ < tune_max_) {
                shift_ ^= 6;
                for (int v = 0; v < 6; ++v) {
                    const int f = tune[tune_ofs_ * 6 + v];
                    if (f) {
                        frequency_[size_t(shift_ + v)] = f * kBaseFreq / kFscale;
                        vol_[size_t(shift_ + v)] = kVmax;
                    }
                }
                ++tune_ofs_;
            }
        }
    }
    for (int v = 0; v < 12; ++v) {
        if ((kEnable & (1 << v)) && frequency_[size_t(v)]) {
            counter_[size_t(v)] -= frequency_[size_t(v)];
            while (counter_[size_t(v)] <= 0) {
                counter_[size_t(v)] += rate;
                output_ ^= 1 << v;
            }
            if (output_ & kEnable & (1 << v)) sum += vol_[size_t(v)];
        }
    }
    return double(sum) / (32768.0 * kVoices);
}

// ---------------------------------------------------------------- state

template <class S, class F> void PhoenixSound::visit(S& s, F&& f) {
    f(s.e1_data_); f(s.e2_data_); f(s.e2_freq_); f(s.e1_freq_); f(s.e1_filt_);
    f(s.rc4_v_);
    for (auto* a : {&s.a21_, &s.a33_, &s.a34_, &s.a39_}) {
        f(a->v_cap); f(a->flip_flop); f(a->last_c); f(a->exp_charge); f(a->exp_discharge); f(a->t_charge);
        f(a->t_discharge);
    }
    f(s.n21_); f(s.n33_); f(s.n34_); f(s.n39_);
    f(s.note22_.count1); f(s.note22_.count2); f(s.note40_.count1); f(s.note40_.count2);
    f(s.rc25_); f(s.rc37_); f(s.mix_cap_[0]); f(s.mix_cap_[1]); f(s.mix_amp_[0]); f(s.mix_amp_[1]);
    f(s.out1_); f(s.out2_); f(s.snd1_); f(s.snd2_);
    f(s.latch_a_);
    f(s.c24_counter_); f(s.c24_level_); f(s.c25_counter_); f(s.c25_level_);
    f(s.noise_counter_); f(s.polyoffs_); f(s.polybit_); f(s.lowpass_counter_); f(s.lowpass_polybit_);
    f(s.tune_num_); f(s.tune_ofs_); f(s.tune_max_); f(s.tune_counter_); f(s.note_counter_); f(s.shift_);
    f(s.output_);
    for (auto* arr : {&s.vol_, &s.vol_counter_, &s.counter_, &s.frequency_})
        for (auto& v : *arr) f(v);
}

void PhoenixSound::save(std::vector<uint8_t>& out) const {
    visit(*this, [&](const auto& v) {
        uint8_t b[sizeof(v)];
        std::memcpy(b, &v, sizeof(v)); // little endian platforms only (as the other boards' states)
        out.insert(out.end(), b, b + sizeof(v));
    });
}

bool PhoenixSound::load(const uint8_t*& p, const uint8_t* end) {
    PhoenixSound s;
    bool ok = true;
    visit(s, [&](auto& v) {
        if (!ok || size_t(end - p) < sizeof(v)) {
            ok = false;
            return;
        }
        std::memcpy(&v, p, sizeof(v));
        p += sizeof(v);
    });
    if (!ok || s.tune_num_ < 0 || s.tune_num_ > 3 || s.shift_ < 0 || s.shift_ > 6 || s.tune_ofs_ < 0 ||
        s.tune_ofs_ > 96 || s.polyoffs_ < 0 || s.polyoffs_ > 0x3FFFF)
        return false;
    *this = s;
    return true;
}

} // namespace ae
