#include "core/sc01.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr double kPi = 3.14159265358979323846;

// The chip's ROM keeps each value's bits apart: the place of each one, the
// high bit first.
template <size_t N> int gather(uint64_t v, const int (&bits)[N]) {
    int r = 0;
    for (int b : bits) r = r << 1 | int(v >> b & 1);
    return r;
}
template <size_t N> uint64_t scatter(int value, const int (&bits)[N]) {
    uint64_t v = 0;
    for (size_t k = 0; k < N; ++k)
        if (value >> (N - 1 - k) & 1) v |= uint64_t(1) << bits[k];
    return v;
}
constexpr int kClosureDelayBits[] = {34, 32, 30, 28}, kVoiceDelayBits[] = {35, 33, 31, 29};
constexpr int kDurationBits[] = {37, 38, 39, 40, 41, 42, 43};
constexpr int kTargetBits[7][4] = {
    // breath, breath in F2, voice, F1, F2, F2's width, F3
    {6, 13, 20, 27}, {3, 10, 17, 24}, {1, 8, 15, 22}, {0, 7, 14, 21}, {2, 9, 16, 23}, {4, 11, 18, 25}, {5, 12, 19, 26},
};

// The glottal pulse: a dip, a jump, a slope down, then nothing (9 steps of 8).
constexpr double kPulse[9] = {0, -4 / 7.0, 7 / 7.0, 6 / 7.0, 5 / 7.0, 4 / 7.0, 3 / 7.0, 2 / 7.0, 1 / 7.0};

// Capacitor areas switched in by the bits of a value, low bit first.
template <size_t N> double caps(int v, const double (&c)[N]) {
    double t = 0;
    for (size_t k = 0; k < N; ++k)
        if (v >> k & 1) t += c[k];
    return t;
}
constexpr double kF1Caps[] = {2546, 4973, 9861, 19724};
constexpr double kF2Caps[] = {833, 1663, 3164, 6327, 12654};
constexpr double kF2qCaps[] = {1390, 2965, 5875, 11297};
constexpr double kF3Caps[] = {2226, 4485, 9056, 18111};

void push(std::array<double, 4>& h, double v) {
    h[3] = h[2];
    h[2] = h[1];
    h[1] = h[0];
    h[0] = v;
}

double apply(const std::array<double, 4>& x, const std::array<double, 4>& y, const std::array<double, 4>& a,
             const std::array<double, 4>& b) {
    double t = 0;
    for (size_t k = 0; k < 4; ++k) t += x[k] * a[k];
    for (size_t k = 1; k < 4; ++k) t -= y[k - 1] * b[k];
    return t / b[0];
}

// The project's own phonemes: the length in milliseconds (the chip's data
// sheet), the formants in hertz (usual values for a man's English), the
// loudness of the voice and of the breath (0-15), the breath's share in the
// second formant, and the closure before a stop consonant.
struct Sound {
    int ms;
    int f1, f2, f3;
    int voice, breath, hiss;
    bool stop;
};
constexpr Sound kSounds[64] = {
    /* EH3 */ {59, 530, 1700, 2450, 12, 0, 0, false},
    /* EH2 */ {71, 530, 1750, 2450, 12, 0, 0, false},
    /* EH1 */ {121, 530, 1800, 2480, 13, 0, 0, false},
    /* PA0 */ {47, 500, 1500, 2400, 0, 0, 0, false},
    /* DT  */ {47, 300, 1700, 2600, 6, 4, 6, true},
    /* A1  */ {103, 480, 1950, 2550, 13, 0, 0, false},
    /* A2  */ {71, 430, 2050, 2600, 12, 0, 0, false},
    /* ZH  */ {90, 300, 1700, 2400, 6, 6, 9, false},
    /* AH2 */ {71, 700, 1150, 2440, 13, 0, 0, false},
    /* I3  */ {55, 400, 1850, 2500, 11, 0, 0, false},
    /* I2  */ {80, 400, 1900, 2550, 12, 0, 0, false},
    /* I1  */ {121, 390, 1950, 2550, 12, 0, 0, false},
    /* M   */ {103, 280, 1000, 2200, 8, 0, 0, false},
    /* N   */ {80, 280, 1550, 2500, 8, 0, 0, false},
    /* B   */ {71, 250, 850, 2200, 8, 1, 3, true},
    /* V   */ {71, 280, 1150, 2300, 8, 2, 3, false},
    /* CH  */ {71, 300, 1850, 2500, 0, 11, 12, true},
    /* SH  */ {121, 300, 1850, 2500, 0, 10, 12, false},
    /* Z   */ {71, 280, 1650, 2600, 6, 6, 0, false},
    /* AW1 */ {146, 600, 900, 2400, 13, 0, 0, false},
    /* NG  */ {121, 280, 2050, 2600, 8, 0, 0, false},
    /* AH1 */ {146, 720, 1120, 2440, 14, 0, 0, false},
    /* OO1 */ {103, 440, 1020, 2240, 12, 0, 0, false},
    /* OO  */ {185, 440, 1000, 2240, 12, 0, 0, false},
    /* L   */ {103, 360, 1000, 2700, 10, 0, 0, false},
    /* K   */ {80, 300, 1900, 2400, 0, 9, 13, true},
    /* J   */ {47, 280, 1850, 2500, 6, 8, 10, true},
    /* H   */ {71, 500, 1500, 2450, 0, 6, 14, false},
    /* G   */ {71, 270, 1900, 2400, 7, 4, 10, true},
    /* F   */ {103, 300, 1200, 2300, 0, 5, 3, false},
    /* D   */ {55, 270, 1700, 2600, 8, 3, 4, true},
    /* S   */ {90, 300, 1650, 2600, 0, 10, 0, false},
    /* A   */ {185, 460, 2000, 2560, 13, 0, 0, false},
    /* AY  */ {65, 380, 2100, 2650, 12, 0, 0, false},
    /* Y1  */ {80, 290, 2150, 2800, 10, 0, 0, false},
    /* UH3 */ {47, 560, 1200, 2400, 11, 0, 0, false},
    /* AH  */ {250, 730, 1100, 2440, 14, 0, 0, false},
    /* P   */ {103, 300, 900, 2200, 0, 7, 8, true},
    /* O   */ {185, 500, 900, 2350, 13, 0, 0, false},
    /* I   */ {185, 390, 1980, 2550, 12, 0, 0, false},
    /* U   */ {185, 310, 880, 2240, 12, 0, 0, false},
    /* Y   */ {103, 280, 2200, 2850, 10, 0, 0, false},
    /* T   */ {71, 300, 1750, 2600, 0, 11, 5, true},
    /* R   */ {90, 340, 1150, 1650, 11, 0, 0, false},
    /* E   */ {185, 280, 2250, 2900, 12, 0, 0, false},
    /* W   */ {80, 290, 700, 2200, 10, 0, 0, false},
    /* AE  */ {185, 660, 1700, 2410, 14, 0, 0, false},
    /* AE1 */ {103, 660, 1700, 2410, 14, 0, 0, false},
    /* AW2 */ {90, 570, 850, 2400, 12, 0, 0, false},
    /* UH2 */ {71, 600, 1200, 2400, 12, 0, 0, false},
    /* UH1 */ {103, 620, 1200, 2400, 13, 0, 0, false},
    /* UH  */ {185, 640, 1190, 2400, 13, 0, 0, false},
    /* O2  */ {80, 460, 850, 2350, 12, 0, 0, false},
    /* O1  */ {121, 490, 880, 2350, 13, 0, 0, false},
    /* IU  */ {59, 310, 1500, 2300, 11, 0, 0, false},
    /* U1  */ {90, 310, 900, 2240, 12, 0, 0, false},
    /* THV */ {80, 280, 1350, 2500, 8, 2, 2, false},
    /* TH  */ {71, 300, 1400, 2500, 0, 5, 2, false},
    /* ER  */ {146, 480, 1300, 1700, 12, 0, 0, false},
    /* EH  */ {185, 530, 1840, 2480, 13, 0, 0, false},
    /* E1  */ {121, 280, 2200, 2850, 12, 0, 0, false},
    /* AW  */ {250, 590, 880, 2400, 13, 0, 0, false},
    /* PA1 */ {185, 500, 1500, 2400, 0, 0, 0, false},
    /* STOP*/ {47, 500, 1500, 2400, 0, 0, 0, true},
};

// The value whose filter peaks the nearest to `hz`.
template <class F> int nearest(double hz, int count, F peak) {
    int best = 0;
    for (int v = 1; v < count; ++v)
        if (std::fabs(peak(v) - hz) < std::fabs(peak(best) - hz)) best = v;
    return best;
}

// Peak of a two amplifier filter, at the chip's usual clock (720 kHz / 36).
double peak_hz(double c1b, double c2b, double c3, double c4) {
    return 720000.0 / 36.0 / (2 * kPi) * std::sqrt(c1b * c3 / (c4 * c2b));
}

// The clearer voice: how much of the breath, high (S, T, F) and around the
// second formant (K, G, H, SH), and the lift where consonants are told apart.
constexpr double kHissGain = 0.8, kBurstGain = 1.2, kPresenceDb = 5.0;
// The stops: as the chip has it, all is quiet until the next sound's own
// voice, and T, K and P are the same. Let go, each has its puff of breath.
struct Release {
    uint8_t phoneme;
    double hz, q, gain, ms;
};
constexpr Release kReleases[] = {
    {0x2A, 4200, 0.9, 0.50, 14}, {0x19, 1900, 1.8, 0.80, 16}, {0x25, 950, 0.8, 0.45, 9}, // T, K, P
    {0x1E, 3600, 0.9, 0.28, 6},  {0x1C, 1800, 1.8, 0.45, 8},  {0x0E, 800, 0.8, 0.28, 5}, // D, G, B
};

} // namespace

std::vector<uint8_t> Sc01::builtin_rom() {
    std::vector<uint8_t> rom(kRomSize);
    for (int p = 0; p < 64; ++p) {
        const Sound& s = kSounds[p];
        int target[7];
        target[Fa] = s.breath;
        target[Fc] = s.hiss;
        target[Va] = s.voice;
        target[F1] = nearest(s.f1, 16, [](int v) { return peak_hz(11797, 52067, 2280 + caps(v, kF1Caps), 166272); });
        // Four bits only: the chip's fifth comes from the smoothing.
        target[F2] = nearest(s.f2, 16, [](int v) { return peak_hz(29154, 38180, 2352 + caps(v * 2, kF2Caps), 34270); });
        target[F2q] = 4;
        target[F3] = nearest(s.f3, 16, [](int v) { return peak_hz(17594, 18828, 8480 + caps(v, kF3Caps), 50019); });
        const int duration = std::clamp(int(std::lround((s.ms / 0.8 - 1) / 4)), 1, 127);
        uint64_t v = uint64_t(p) << 56;
        for (int k = 0; k < 7; ++k) v |= scatter(target[k], kTargetBits[k]);
        // A stop is held shut for the first half, then let go.
        v |= scatter(s.stop ? 8 : 1, kClosureDelayBits) | scatter(s.stop ? 7 : 1, kVoiceDelayBits);
        v |= uint64_t(s.stop && p != 0x3F ? 0 : (p == 0x3F ? 1 : 0)) << 36;
        v |= scatter(~duration & 0x7F, kDurationBits);
        for (int k = 0; k < 8; ++k) rom[size_t(p * 8 + k)] = uint8_t(v >> (8 * k));
    }
    return rom;
}

Sc01::Sc01(double board_hz) : board_hz_(board_hz) {
    set_builtin_rom();
    reset();
}

void Sc01::set_builtin_rom() {
    const std::vector<uint8_t> rom = builtin_rom();
    set_rom(rom.data());
    own_rom_ = false;
}

void Sc01::set_rom(const uint8_t* rom) {
    for (size_t i = 0; i < 64; ++i) {
        uint64_t v = 0;
        for (size_t k = 0; k < 8; ++k) v |= uint64_t(rom[i * 8 + k]) << (8 * k);
        Line& l = lines_[i];
        l.phone = uint8_t(v >> 56 & 0x3F);
        for (size_t k = 0; k < 7; ++k) l.target[k] = uint8_t(gather(v, kTargetBits[k]));
        l.closure_delay = uint8_t(gather(v, kClosureDelayBits));
        l.voice_delay = uint8_t(gather(v, kVoiceDelayBits));
        l.closure = v >> 36 & 1;
        l.duration = uint8_t(gather(~v, kDurationBits));
    }
    own_rom_ = true;
}

void Sc01::reset() {
    state_ = State{};
    now_ = 0;
    sample_period_ = 0;
    clear_h_ = {};
    for (Biquad* f : {&hiss_, &burst_, &release_, &low_cut_, &presence_, &top_}) f->z1 = f->z2 = 0.0;
    clear_out_ = 0.0f;
    said_ = 0x3F;
    released_ = 0.0;
    set_clock(state_.clock);
    commit();
}

void Sc01::set_clock(double hz) {
    if (hz == state_.clock && sample_period_) return;
    if (state_.timer >= 0) {
        // The same number of clock ticks left.
        const int64_t left = state_.timer - now_;
        state_.timer = now_ + int64_t(double(left) * state_.clock / hz);
    }
    state_.clock = hz;
    sample_period_ = int64_t(18.0 * board_hz_ / hz * double(int64_t(1) << kTimeShift));
    update_filters();
    build_filters(true, true, true, true);
}

void Sc01::set_inflection(uint8_t v) { state_.inflection = v & 3; }

int64_t Sc01::ticks_time(int ticks) const {
    return int64_t(double(ticks) * board_hz_ / state_.clock * double(int64_t(1) << kTimeShift));
}

void Sc01::write(uint8_t phoneme) {
    state_.phone = phoneme & 0x3F;
    state_.request = false;
    if (state_.timer < 0 || state_.timer_kind != 0) {
        state_.timer = now_ + ticks_time(72);
        state_.timer_kind = 0;
    }
}

void Sc01::commit() {
    if (state_.phone != said_)
        for (const Release& r : kReleases)
            if (r.phoneme == said_) {
                const double fs = state_.clock / 18.0;
                release_.set(Biquad::BandPass, r.hz, r.q, 0.0, fs);
                released_ = r.gain;
                fading_ = std::exp(-1000.0 / (r.ms * fs));
            }
    said_ = state_.phone;
    state_.phone_tick = 0;
    state_.ticks = 0;
    for (size_t i = 0; i < 64; ++i)
        if (lines_[i].phone == state_.phone) {
            state_.line = uint8_t(i);
            if (lines_[i].closure_delay == 0) state_.cur_closure = lines_[i].closure;
            return;
        }
}

void Sc01::run(int64_t time) {
    for (;;) {
        const bool timer_first = state_.timer >= 0 && state_.timer <= state_.next_sample;
        const int64_t next = timer_first ? state_.timer : state_.next_sample;
        if (next >= time) break;
        now_ = next;
        if (timer_first) {
            if (state_.timer_kind == 0) {
                commit();
                state_.timer_kind = 1;
                state_.timer = now_ + ticks_time(16 * (lines_[state_.line].duration * 4 + 1) * 36 + 2);
            } else {
                state_.request = true;
                state_.timer = -1;
            }
            continue;
        }
        state_.half ^= 1;
        if (state_.half) tick();
        state_.out = float(analog());
        state_.next_sample += sample_period_;
    }
    now_ = time;
}

void Sc01::rebase(int64_t by) {
    state_.next_sample -= by;
    now_ -= by;
    if (state_.timer >= 0) state_.timer = std::max<int64_t>(0, state_.timer - by);
}

// One step of the digital part (42 kHz / 2).
void Sc01::tick() {
    State& s = state_;
    const Line& l = lines_[s.line];
    // A phoneme is 16 steps of its duration.
    if (s.ticks != 16) {
        ++s.phone_tick;
        if (s.phone_tick == ((l.duration << 2) | 1)) {
            s.phone_tick = 0;
            ++s.ticks;
            if (s.ticks == l.closure_delay) s.cur_closure = l.closure;
        }
    }
    if (++s.update == 48) s.update = 0;
    // Each value goes an eighth of the way to its target.
    auto glide = [&](int k) { s.cur[size_t(k)] = uint8_t(s.cur[size_t(k)] - (s.cur[size_t(k)] >> 3) + (l.target[size_t(k)] << 1)); };
    const bool pause = s.phone == 0x03 || s.phone == 0x3E;
    if (s.update == 40 && (!pause || !(s.filt[Fa] || s.filt[Va])))
        for (int k : {Fc, F1, F2, F2q, F3}) glide(k);
    if (!(s.update & 15)) {
        if (s.ticks >= l.voice_delay) glide(Fa);
        if (s.ticks >= l.closure_delay) glide(Va);
    }
    if (!s.cur_closure && (s.filt[Fa] || s.filt[Va])) s.closure = 0;
    else if (s.closure != 7 << 2) ++s.closure;
    ++s.pitch;
    if (s.pitch == (0xE0 ^ (s.inflection << 5) ^ (s.filt[F1] << 1)) + 2) s.pitch = 0;
    if ((s.pitch & 0xF9) == 0x08) update_filters();
    // 15 bit noise.
    const bool in = s.cur_noise && s.noise != 0x7FFF;
    s.noise = uint16_t((s.noise << 1 & 0x7FFE) | (in ? 1 : 0));
    s.cur_noise = !((s.noise >> 14 ^ s.noise >> 13) & 1);
}

Sc01::Filter Sc01::standard(double c1t, double c1b, double c2t, double c2b, double c3, double c4) const {
    // H(s) = (1 + k0 s) / (1 + k1 s + k2 s^2), then the bilinear transform
    // that keeps the peak's place.
    const double fc = state_.clock / 36.0, fs = state_.clock / 18.0;
    const double k0 = c1t / (fc * c1b), k1 = c4 * c2t / (fc * c1b * c3), k2 = c4 * c2b / (fc * fc * c1b * c3);
    const double peak = std::sqrt(std::fabs(k0 * k1 - k2)) / (2 * kPi * k2);
    const double z = 2 * kPi * peak / std::tan(kPi * peak / fs);
    const double m0 = z * k0, m1 = z * k1, m2 = z * z * k2;
    return {{1 + m0, 3 + m0, 3 - m0, 1 - m0}, {1 + m1 + m2, 3 + m1 - m2, 3 - m1 - m2, 1 - m1 + m2}};
}

void Sc01::update_filters() {
    State& s = state_;
    const std::array<uint8_t, 7> old = s.filt;
    for (size_t k = 0; k < 7; ++k) s.filt[k] = uint8_t(s.cur[k] >> (k == F2 ? 3 : 4));
    build_filters(old[F1] != s.filt[F1], old[F2] != s.filt[F2] || old[F2q] != s.filt[F2q], old[F3] != s.filt[F3], false);
}

void Sc01::build_filters(bool f1, bool f2, bool f3, bool fixed) {
    const State& s = state_;
    if (f1) f1_ = standard(11247, 11797, 949, 52067, 2280 + caps(s.filt[F1], kF1Caps), 166272);
    if (f2)
        f2_ = standard(24840, 29154, 829 + caps(s.filt[F2q], kF2qCaps), 38180, 2352 + caps(s.filt[F2], kF2Caps), 34270);
    if (f2) burst_.set(Biquad::BandPass, peak_hz(29154, 38180, 2352 + caps(s.filt[F2], kF2Caps), 34270) * s.clock / 720000.0, 2.5, 0.0, s.clock / 18.0);
    if (f3) f3_ = standard(0, 17594, 868, 18828, 8480 + caps(s.filt[F3], kF3Caps), 50019);
    if (!fixed) return;
    f4_ = standard(0, 28810, 1165, 21457, 8558, 7289);
    const double fc = s.clock / 36.0, fs = s.clock / 18.0;
    hiss_.set(Biquad::HighPass, 2500.0, 0.8, 0.0, fs);
    low_cut_.set(Biquad::HighPass, 140.0, 0.707, 0.0, fs);
    presence_.set(Biquad::Peak, 2300.0, 0.8, kPresenceDb, fs);
    top_.set(Biquad::LowPass, 7000.0, 0.707, 0.0, fs);
    { // the output's low pass, put at 4 kHz as on recordings
        const double k = 23131 / (fc * 1122) * (150.0 / 4000.0);
        const double f = 1 / (2 * kPi * k), m = 2 * kPi * f / std::tan(kPi * f / fs) * k;
        fx_ = {{1, 0, 0, 0}, {1 + m, 1 - m, 0, 0}};
    }
    { // the noise's band pass
        const double c1 = 15500, c2t = 14854, c2b = 8450, c3 = 9523, c4 = 14083;
        const double k0 = c2t * c3 * c2b / c4, k1 = c2t * (fc * c2b), k2 = c1 * c2t * c3 / (fc * c4);
        const double f = std::sqrt(1 / k2) / (2 * kPi), z = 2 * kPi * f / std::tan(kPi * f / fs);
        const double m0 = z * k0, m1 = z * k1, m2 = z * z * k2;
        fn_ = {{m0, 0, -m0, 0}, {1 + m1 + m2, 2 - 2 * m2, 1 - m1 + m2, 0}};
    }
}

// One sample of the analog part.
double Sc01::analog() {
    State& s = state_;
    auto& h = s.h;
    auto stage = [&](size_t in, size_t out, const Filter& f) {
        const double v = apply(h[in], h[out], f.a, f.b);
        push(h[out], v);
        return v;
    };
    // The voice: the pulse through the first two formants.
    push(h[0], (s.pitch >= 72 ? 0.0 : kPulse[s.pitch >> 3]) * s.filt[Va] / 15.0);
    stage(0, 1, f1_);
    double v = stage(1, 2, f2_);
    // The breath: noise, chopped at the voice's pitch, shaped. (Its way into the
    // second formant is left out, as in MAME: that filter is not stable.)
    push(h[3], ((s.pitch & 0x40) && s.cur_noise ? 1e4 : -1e4) * s.filt[Fa] / 15.0);
    const double n = stage(3, 4, fn_);
    // Together through the third and fourth, more breath in between.
    push(h[5], v);
    v = stage(5, 6, f3_);
    if (clear) clear_out_ = clear_sample(v, s.cur_noise ? 1e4 : -1e4);
    push(h[7], v + n * (5 + (15 ^ s.filt[Fc])) / 20.0);
    v = stage(7, 8, f4_);
    push(h[9], v * (7 ^ (s.closure >> 2)) / 7.0);
    return stage(9, 10, fx_) * 0.35;
}

// `voice`: past the third formant, as on the chip. The chip's breath is weak,
// chopped by the voice even when there is none, and cut above 4 kHz; its share
// in the second formant, which tells a K from a T, is missing altogether.
float Sc01::clear_sample(double voice, double raw_noise) {
    const State& s = state_;
    const double chop = s.filt[Va] == 0 || (s.pitch & 0x40) ? 1.0 : 0.25; // whole when nothing is voiced
    const double breath = raw_noise / 1e4 * chop * std::pow(s.filt[Fa] / 15.0, 0.6); // F, TH and H are too faint
    push(clear_h_[0], voice);
    const double v = apply(clear_h_[0], clear_h_[1], f4_.a, f4_.b);
    push(clear_h_[1], v);
    const double hiss = hiss_.run(breath) * (5 + (15 ^ s.filt[Fc])) / 20.0 * kHissGain;
    const double burst = burst_.run(breath * s.filt[Fc] / 15.0) * kBurstGain;
    const double puff = release_.run(raw_noise / 1e4 * released_);
    released_ = released_ > 1e-4 ? released_ * fading_ : 0.0;
    const double out = (v + hiss + burst) * (7 ^ (s.closure >> 2)) / 7.0 + puff;
    return float(top_.run(presence_.run(low_cut_.run(out))) * 0.35);
}

void Sc01::Biquad::set(Kind kind, double hz, double q, double db, double rate) {
    const double w = 2 * kPi * hz / rate, c = std::cos(w), al = std::sin(w) / (2 * q), g = std::pow(10.0, db / 40.0);
    const double a0 = kind == Peak ? 1 + al / g : 1 + al;
    a1 = -2 * c / a0;
    a2 = (kind == Peak ? 1 - al / g : 1 - al) / a0;
    switch (kind) {
    case LowPass: b1 = (1 - c) / a0; b0 = b2 = b1 / 2; break;
    case HighPass: b1 = -(1 + c) / a0; b0 = b2 = -b1 / 2; break;
    case BandPass: b0 = al / a0; b1 = 0; b2 = -b0; break;
    case Peak: b0 = (1 + al * g) / a0; b1 = a1; b2 = (1 - al * g) / a0; break;
    }
}

double Sc01::Biquad::run(double x) {
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

bool Sc01::restored() {
    const State& s = state_;
    if ((s.clock != 756000.0 && s.clock != 782000.0) || s.phone > 63 || s.line > 63 || s.inflection > 3 || s.half > 1 ||
        s.timer_kind > 1 || s.ticks > 16 || s.update > 47 || s.closure > 28)
        return false;
    constexpr int64_t kLimit = int64_t(1) << 44; // over two seconds
    if (s.next_sample < 0 || s.next_sample > kLimit || s.timer < -1 || s.timer > kLimit || !std::isfinite(s.out)) return false;
    for (const auto& t : s.h)
        for (double v : t)
            if (!std::isfinite(v) || std::fabs(v) > 1e9) return false;
    now_ = 0;
    sample_period_ = int64_t(18.0 * board_hz_ / s.clock * double(int64_t(1) << kTimeShift));
    build_filters(true, true, true, true);
    return true;
}

} // namespace ae
