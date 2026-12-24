#include "core/clear_speech.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace ae {

namespace {

enum Kind : uint8_t { Pause, Vowel, Glide, Nasal, Hiss, Buzz, Stop, VoicedStop, Affricate, VoicedAffricate, Breath };
enum Place : uint8_t { None, Lips, Teeth, Ridge, Palate, Velum };

struct Sound {
    Kind kind;
    Place place;
    double f1, f2, f3; // the resonances aimed at (vowels, glides, nasals)
    double voice;
};
// The usual values for a man's English, in the chip's order.
constexpr Sound kSounds[64] = {
    /* EH3 */ {Vowel, None, 530, 1800, 2480, 0.95}, /* EH2 */ {Vowel, None, 530, 1820, 2480, 1},
    /* EH1 */ {Vowel, None, 540, 1840, 2490, 1},    /* PA0 */ {Pause, None, 500, 1500, 2500, 0},
    /* DT  */ {VoicedStop, Ridge, 0, 0, 0, 0.3},    /* A1  */ {Vowel, None, 480, 1980, 2580, 1},
    /* A2  */ {Vowel, None, 460, 2020, 2600, 1},    /* ZH  */ {Buzz, Palate, 0, 0, 0, 0.5},
    /* AH2 */ {Vowel, None, 720, 1120, 2450, 1},    /* I3  */ {Vowel, None, 390, 1980, 2560, 0.95},
    /* I2  */ {Vowel, None, 390, 1990, 2560, 1},    /* I1  */ {Vowel, None, 390, 2000, 2560, 1},
    /* M   */ {Nasal, Lips, 270, 1000, 2200, 0.7},  /* N   */ {Nasal, Ridge, 270, 1500, 2550, 0.7},
    /* B   */ {VoicedStop, Lips, 0, 0, 0, 0.10},    /* V   */ {Buzz, Lips, 0, 0, 0, 0.6},
    /* CH  */ {Affricate, Palate, 0, 0, 0, 0},      /* SH  */ {Hiss, Palate, 0, 0, 0, 0},
    /* Z   */ {Buzz, Ridge, 0, 0, 0, 0.45},         /* AW1 */ {Vowel, None, 590, 880, 2450, 1},
    /* NG  */ {Nasal, Velum, 270, 2100, 2700, 0.7}, /* AH1 */ {Vowel, None, 730, 1100, 2450, 1},
    /* OO1 */ {Vowel, None, 440, 1050, 2280, 1},    /* OO  */ {Vowel, None, 440, 1030, 2260, 1},
    /* L   */ {Glide, None, 340, 1050, 2800, 0.8},  /* K   */ {Stop, Velum, 0, 0, 0, 0},
    /* J   */ {VoicedAffricate, Palate, 0, 0, 0, 0.12}, /* H */ {Breath, None, 500, 1500, 2500, 0},
    /* G   */ {VoicedStop, Velum, 0, 0, 0, 0.10},   /* F   */ {Hiss, Lips, 0, 0, 0, 0},
    /* D   */ {VoicedStop, Ridge, 0, 0, 0, 0.10},   /* S   */ {Hiss, Ridge, 0, 0, 0, 0},
    /* A   */ {Vowel, None, 450, 2050, 2620, 1},    /* AY  */ {Vowel, None, 350, 2200, 2800, 0.95},
    /* Y1  */ {Glide, None, 280, 2250, 3000, 0.9},  /* UH3 */ {Vowel, None, 520, 1300, 2450, 0.9},
    /* AH  */ {Vowel, None, 740, 1100, 2450, 1},    /* P   */ {Stop, Lips, 0, 0, 0, 0},
    /* O   */ {Vowel, None, 500, 860, 2420, 1},     /* I   */ {Vowel, None, 390, 2000, 2560, 1},
    /* U   */ {Vowel, None, 310, 900, 2250, 1},     /* Y   */ {Glide, None, 270, 2280, 3050, 0.9},
    /* T   */ {Stop, Ridge, 0, 0, 0, 0},            /* R   */ {Glide, None, 340, 1150, 1550, 0.85},
    /* E   */ {Vowel, None, 275, 2280, 3000, 1},    /* W   */ {Glide, None, 290, 650, 2250, 0.85},
    /* AE  */ {Vowel, None, 670, 1740, 2430, 1},    /* AE1 */ {Vowel, None, 670, 1740, 2430, 1},
    /* AW2 */ {Vowel, None, 570, 860, 2440, 1},     /* UH2 */ {Vowel, None, 600, 1220, 2430, 1},
    /* UH1 */ {Vowel, None, 620, 1210, 2420, 1},    /* UH  */ {Vowel, None, 630, 1200, 2420, 1},
    /* O2  */ {Vowel, None, 470, 870, 2400, 1},     /* O1  */ {Vowel, None, 500, 870, 2420, 1},
    /* IU  */ {Vowel, None, 320, 1500, 2350, 1},    /* U1  */ {Vowel, None, 330, 950, 2250, 1},
    /* THV */ {Buzz, Teeth, 0, 0, 0, 0.6},          /* TH  */ {Hiss, Teeth, 0, 0, 0, 0},
    /* ER  */ {Vowel, None, 480, 1330, 1680, 1},    /* EH  */ {Vowel, None, 540, 1840, 2490, 1},
    /* E1  */ {Vowel, None, 280, 2260, 2980, 1},    /* AW  */ {Vowel, None, 590, 880, 2450, 1},
    /* PA1 */ {Pause, None, 500, 1500, 2500, 0},    /* STOP*/ {Pause, None, 500, 1500, 2500, 0},
};
constexpr uint8_t kFlap = 0x04;

const Sound& of(uint8_t p) { return kSounds[p & 0x3F]; }
bool shut(Kind k) { return k == Stop || k == VoicedStop || k == Affricate || k == VoicedAffricate; }
bool open(Kind k) { return k == Vowel || k == Glide || k == Nasal; }
bool obstruent(Kind k) { return shut(k) || k == Hiss || k == Buzz; }

// Where the resonances point to when the mouth closes at a place, next to a
// sound whose second one is at `f2`.
std::array<double, 3> locus(Place p, double f2) {
    switch (p) {
    case Lips: return {250, std::clamp(0.45 * f2 + 380, 700.0, 1350.0), 2250};
    case Teeth: return {300, 1350, 2550};
    case Ridge: return {250, 1750, 2650};
    case Palate: return {270, 2000, 2550};
    case Velum: return {250, f2 > 1500 ? f2 + 150 : f2 + 250, f2 > 1500 ? 2550.0 : 2150.0};
    default: return {500, 1500, 2500};
    }
}

struct HissShape {
    double hz[3], width[3], gain[3], flat;
};
HissShape hiss_of(Place p, double f2, bool burst) {
    if (burst && p == Lips) return {{700, 1300, 3000}, {500, 800, 2500}, {0.8, 0.35, 0.08}, 0.02};
    switch (p) {
    case Lips: return {{1400, 4500, 7500}, {1500, 3000, 3000}, {0.10, 0.12, 0.14}, 0.10};
    case Teeth: return {{1500, 5500, 7800}, {1500, 2500, 2500}, {0.06, 0.14, 0.16}, 0.08};
    case Ridge: return {{4300, 5800, 7600}, {900, 1100, 1800}, {0.30, 0.90, 0.60}, 0.02};
    case Palate: return {{2500, 3500, 5200}, {450, 800, 1800}, {0.75, 0.70, 0.30}, 0.02};
    case Velum: return {{std::clamp(f2 + 200, 1200.0, 2500.0), 3400, 5000}, {350, 1200, 2500}, {1.1, 0.25, 0.10}, 0.03};
    default: return {{1500, 2500, 3500}, {800, 800, 800}, {0.2, 0.2, 0.2}, 0.05};
    }
}
double loudness(uint8_t p) { // of its hiss
    const Sound& s = of(p);
    switch (s.place) {
    case Lips: return 0.50;
    case Teeth: return 0.45;
    case Ridge: return 0.50;
    case Palate: return 0.65;
    default: return 0.6;
    }
}

constexpr double kSlower = 1.18, kOnset = 42.0, kGlide = 45.0;
constexpr double kMost = 2500.0;
constexpr double kHead = 260.0; // heard this long after the chip, so that the next sound is known

} // namespace

void ClearSpeech::Resonator::set(double hz, double width, double rate) {
    hz = std::min(hz, rate * 0.45);
    const double r = std::exp(-std::numbers::pi * width / rate);
    c = -r * r;
    b = 2 * r * std::cos(2 * std::numbers::pi * hz / rate);
    a = 1 - b - c;
}

double ClearSpeech::Resonator::run(double x) {
    const double y = a * x + b * y1 + c * y2;
    y2 = y1;
    y1 = y;
    return y;
}

void ClearSpeech::reset() { *this = ClearSpeech{}; }

void ClearSpeech::say(uint8_t phoneme, double ms) {
    phoneme &= 0x3F;
    const bool pause = of(phoneme).kind == Pause;
    if (!queue_.empty()) {
        Segment& last = queue_.back();
        if (pause && of(last.phoneme).kind == Pause) { // one pause
            last.ms = std::min(400.0, last.ms + ms);
            return;
        }
        // A tap right after a stop is only its release.
        if (phoneme == kFlap && shut(of(last.phoneme).kind)) {
            last.ms += ms * 0.3;
            return;
        }
    } else if (pause && !playing_) {
        return;
    }
    double held = 0;
    for (const Segment& s : queue_) held += s.ms;
    if (held > kMost) queue_.clear(); // nobody listens, or the game runs fast
    queue_.push_back({phoneme, pause ? ms : std::max(ms, 45.0) * kSlower});
}

void ClearSpeech::next_segment() {
    first_ = earlier_;
    earlier_ = before_.phoneme;
    before_ = now_;
    if (queue_.empty()) {
        now_ = {0x3F, 60};
        playing_ = of(before_.phoneme).kind != Pause;
        after_ = {0x3F, 60};
    } else {
        now_ = queue_.front();
        queue_.pop_front();
        after_ = queue_.empty() ? Segment{0x3F, 60} : queue_.front();
        // Late behind the chip: the pauses give the time back.
        if (of(now_.phoneme).kind == Pause) {
            double late = 0;
            for (const Segment& s : queue_) late += s.ms;
            now_.ms = std::max(70.0, now_.ms - std::max(0.0, late - kHead));
        }
    }
    if (of(now_.phoneme).kind == Pause && now_.ms > 150) phrase_ = 0;
    t_ = 0;
}

ClearSpeech::Shape ClearSpeech::shape(double t) const {
    const Sound &s = of(now_.phoneme), &p = of(before_.phoneme), &n = of(after_.phoneme);
    const double d = now_.ms;
    auto aim = [](const Sound& x, const Sound& beside) -> std::array<double, 3> {
        if (obstruent(x.kind)) return locus(x.place, open(beside.kind) ? beside.f2 : 1500.0);
        if (x.kind == Breath || x.kind == Pause) return open(beside.kind) ? std::array{beside.f1, beside.f2, beside.f3} : std::array{500.0, 1500.0, 2500.0};
        if (x.kind == Nasal && x.place == Velum && open(beside.kind)) return {x.f1, locus(Velum, beside.f2)[1], locus(Velum, beside.f2)[2]};
        return {x.f1, x.f2, x.f3};
    };
    // At the edge of two sounds.
    auto edge = [&](const Sound& a, const Sound& b) {
        const auto x = aim(a, b), y = aim(b, a);
        double w = 0.5; // how much of b
        if (obstruent(a.kind) && open(b.kind)) w = 0.4;
        else if (open(a.kind) && obstruent(b.kind)) w = 0.6;
        std::array<double, 3> r;
        for (size_t i = 0; i < 3; ++i) r[i] = x[i] + (y[i] - x[i]) * w;
        return r;
    };
    Shape out;
    const auto left = edge(p, s), right = edge(s, n);
    auto mid = open(s.kind) ? std::array{s.f1, s.f2, s.f3} : std::array{(left[0] + right[0]) / 2, (left[1] + right[1]) / 2, (left[2] + right[2]) / 2};
    if (s.kind == Nasal && s.place == Velum) mid = {s.f1, left[1], left[2]};
    const double g = std::min(d * 0.5, s.kind == Vowel || s.kind == Glide ? kGlide : 30.0);
    const double in = shut(p.kind) ? std::min(g, p.place == Lips ? 26.0 : 36.0) : g; // let go, quickly
    auto ease = [](double u) { return u * u * (3 - 2 * u); };
    for (size_t i = 0; i < 3; ++i) {
        if (t < in) out.f[i] = left[i] + (mid[i] - left[i]) * ease(t / in);
        else if (t > d - g) out.f[i] = mid[i] + (right[i] - mid[i]) * ease((t - d + g) / g);
        else out.f[i] = mid[i];
    }
    out.voice = s.voice;
    out.hisser = now_.phoneme;
    out.nose = s.kind == Nasal ? 1.0 : 0.0;
    switch (s.kind) {
    case Hiss:
    case Buzz: out.hiss = loudness(now_.phoneme) * (s.kind == Buzz ? 0.55 : 1.0); break;
    case Breath: out.breath = 0.5; break;
    case Stop:
    case VoicedStop: {
        const double burst = s.place == Velum ? 22.0 : s.place == Lips ? 7.0 : 10.0;
        if (t > d - burst) {
            if (!shut(n.kind)) out.hiss = (s.kind == Stop ? 1.1 : 0.85) * (s.place == Lips ? 1.5 : s.place == Velum ? 1.35 : 1.0);
            if (s.kind == Stop) out.breath = 0.2;
        }
        break;
    }
    case Affricate:
    case VoicedAffricate:
        out.hiss = t > d * 0.35 ? loudness(now_.phoneme) * (s.kind == Affricate ? 1.0 : 0.6) : 0.0;
        break;
    default: break;
    }
    // After T, K or P the voice waits, breath comes first; not after S.
    if (p.kind == Stop && !obstruent(s.kind)) {
        // (as in "space"; inside a phrase the S may end a word)
        const bool after_hiss = of(earlier_).kind == Hiss && of(first_).kind == Pause;
        const double wait = std::min(s.kind == Pause ? 60.0 : after_hiss ? 8.0 : of(before_.phoneme).place == Velum ? kOnset + 8 : kOnset, d * 0.45);
        if (t < wait) {
            out.voice = 0;
            out.breath = (s.kind == Pause ? 0.28 : 0.45) * (1 - 0.5 * t / wait);
            if (t < 14) {
                out.hiss = 0.35 * (1 - t / 14);
                out.hisser = before_.phoneme;
            }
        }
    }
    return out;
}

void ClearSpeech::control(double rate) {
    target_ = shape(t_);
    const Sound& s = of(now_.phoneme);
    mouth_[0].set(target_.f[0], target_.voice > 0 ? 65 + target_.nose * 20 : 200, rate);
    mouth_[1].set(target_.f[1], 90 + target_.nose * 160, rate);
    mouth_[2].set(target_.f[2], 130 + target_.nose * 150, rate);
    mouth_[3].set(3450, 230, rate);
    mouth_[4].set(4300, 320, rate);
    const HissShape h = hiss_of(of(target_.hisser).place, open(of(after_.phoneme).kind) ? of(after_.phoneme).f2 : 1500.0,
                                 shut(of(target_.hisser).kind));
    for (size_t i = 0; i < 3; ++i) {
        hiss_filters_[i].set(h.hz[i], h.width[i], rate);
        // The same loudness whatever the place on the scale: a resonator's
        // gain at its peak grows with its height.
        const double w = 2 * std::numbers::pi * h.hz[i] / rate, bw = 1 - std::exp(-std::numbers::pi * h.width[i] / rate);
        const double peak = hiss_filters_[i].a / std::max(1e-6, bw * std::sqrt(1 + (1 - bw) * (1 - bw) - 2 * (1 - bw) * std::cos(2 * w)));
        hiss_gains_[i] = h.gain[i] / std::max(1e-6, peak);
    }
    hiss_flat_ = h.flat;
    // The melody: down along the phrase, a little up on the long vowels.
    const double lift = s.kind == Vowel && now_.ms > 110 ? 9.0 * std::sin(std::numbers::pi * std::min(1.0, t_ / now_.ms)) : 0.0;
    const double aim = 122 - 26 * std::min(1.0, phrase_ / 1800) + lift;
    pitch_ += (aim - pitch_) * 0.04;
}

float ClearSpeech::sample(int rate) {
    if (rate <= 0) return 0.0f;
    const double ms = 1000.0 / rate;
    if (!playing_) {
        double held = 0;
        for (const Segment& s : queue_) held += s.ms;
        if (queue_.empty()) {
            waited_ = 0;
        } else if ((waited_ += ms) >= kHead || held > 2 * kHead) {
            waited_ = 0;
            playing_ = true;
            now_ = {0x3F, 100};
            phrase_ = 0;
            pitch_ = 122;
            next_segment();
            to_control_ = 0;
        }
    }
    if (playing_) {
        if ((to_control_ -= ms) <= 0) {
            to_control_ += kStep;
            control(rate);
        }
        t_ += ms;
        phrase_ += ms;
        if (t_ >= now_.ms) next_segment();
    } else {
        target_.voice = target_.breath = target_.hiss = 0;
    }
    auto follow = [&](double& v, double to, double up, double down) { v += (to - v) * (1 - std::exp(-ms / (to > v ? up : down))); };
    follow(voice_, target_.voice, 2.5, 7.0);
    follow(breath_, target_.breath, 2.0, 7.0);
    follow(hiss_, target_.hiss, shut(of(target_.hisser).kind) ? 0.6 : 9.0, shut(of(target_.hisser).kind) ? 3.0 : 8.0);

    noise_ = noise_ * 1664525u + 1013904223u;
    const double noise = double(int32_t(noise_)) / 2147483648.0;
    // The glottal pulse (its slope): open six tenths of the time.
    phase_ += pitch_ / rate;
    if (phase_ >= 1) phase_ -= 1;
    constexpr double kOpen = 0.6;
    double pulse = 0;
    if (phase_ < kOpen) {
        const double u = phase_ / kOpen;
        pulse = 2 * u - 3 * u * u;
    }
    tilt_ += (pulse - tilt_) * (1 - std::exp(-2 * std::numbers::pi * 3200 / rate));
    double x = tilt_ * voice_ + noise * (breath_ * 0.35 + voice_ * (phase_ < kOpen ? 0.03 : 0.0));
    for (Resonator& r : mouth_) x = r.run(x);
    const double hiss = noise * hiss_;
    double y = hiss * hiss_flat_;
    for (size_t i = 0; i < 3; ++i) y += hiss_filters_[i].run(hiss) * hiss_gains_[i];
    // As the lips let it out: the highs more than the lows.
    const double out = x * 0.42 + y * 0.30;
    return float(std::clamp(out, -2.0, 2.0));
}

} // namespace ae
