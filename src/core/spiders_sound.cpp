#include "core/spiders_sound.h"

#include <cmath>
#include <cstring>
#include <type_traits>

namespace ae {

namespace {

constexpr double kDt = 1.0 / SpidersSound::kStepHz;
constexpr double kTtl = 3.4;          // a TTL output, high
constexpr double kDiode = 0.7;
constexpr double kClock = 6000000.0;
constexpr double kNoteHz = kClock / 21.0, kNoiseHz = kClock / 1000.0, kHoldHz = kClock / 1600.0;

double charge(double rc) { return 1.0 - std::exp(-kDt / rc); }

// The resistors of the counter's outputs: R21, R31, R30, R50.
constexpr double kLadder[4] = {68e3, 47e3, 33e3, 33e3};

// A 555 oscillator: R1 and R2 charge C up to `threshold`, R2 empties it down
// to half of it (at once when there is no R2).
struct TimerParts {
    double charge_rc, discharge_rc;
    double up, down; // the part of the way done in a step
    TimerParts(double r1, double r2, double c)
        : charge_rc((r1 + r2) * c), discharge_rc(r2 * c), up(charge(charge_rc)), down(r2 > 0.0 ? charge(discharge_rc) : 1.0) {}
};

template <class T> void run_timer(T& t, const TimerParts& parts, double threshold) {
    if (threshold < 0.25) return; // it would run away
    const double trigger = threshold / 2.0;
    if (t.cap >= threshold) t.high = false;
    else if (t.cap <= trigger) t.high = true;
    double left = kDt;
    for (int turns = 0; left > 0.0 && turns < 8; ++turns) {
        const bool whole = left == kDt;
        if (t.high) {
            const double part = whole ? parts.up : 1.0 - std::exp(-left / parts.charge_rc);
            const double next = t.cap + (5.0 - t.cap) * part;
            left = 0.0;
            if (next >= threshold) {
                left = parts.charge_rc * std::log(1.0 / (1.0 - (next - threshold) / (5.0 - t.cap)));
                t.cap = threshold;
                t.high = false;
            } else {
                t.cap = next;
            }
        } else if (parts.discharge_rc <= 0.0) {
            t.cap = trigger;
            t.high = true;
        } else {
            const double part = whole ? parts.down : 1.0 - std::exp(-left / parts.discharge_rc);
            const double next = t.cap - t.cap * part;
            left = 0.0;
            if (next <= trigger) {
                if (next < trigger) left = parts.discharge_rc * std::log(1.0 / (1.0 - (trigger - next) / t.cap));
                t.cap = trigger;
                t.high = true;
            } else {
                t.cap = next;
            }
        }
    }
}

} // namespace

void SpidersSound::reset() {
    const bool lines = straight_lines;
    *this = SpidersSound{};
    straight_lines = lines;
}

void SpidersSound::step(std::array<double, kVoices>& sum) {
    // The note: a counter from the value given to 255, then over again; each
    // turn advances the four outputs. At 255 it stands still.
    note_left_ += kNoteHz * kDt;
    while (note_left_ >= 1.0) {
        note_left_ -= 1.0;
        if (note_ == 255) continue;
        if (++count_ > 255) {
            count_ = note_;
            phase_ = (phase_ + 1) & 15;
        }
    }
    static const std::array<double, 16> ladder = [] {
        std::array<double, 16> v{};
        double all = 0.0;
        for (double r : kLadder) all += 1.0 / r;
        for (int k = 0; k < 16; ++k)
            for (int i = 0; i < 4; ++i)
                if (k >> i & 1) v[size_t(k)] += kTtl / kLadder[i] / all;
        return v;
    }();
    const int open = straight_lines ? 1 | tone_ << 1 : 1 | (tone_ & 1) << 1 | (tone_ & 2) << 2;
    sum[Note] += ladder[size_t(phase_ & open)];

    // The noise, taken at 3.75 kHz.
    noise_left_ += kNoiseHz * kDt;
    while (noise_left_ >= 1.0) {
        noise_left_ -= 1.0;
        shift_ = (shift_ << 1 | uint32_t((shift_ >> 4 & 1) ^ (~shift_ >> 16 & 1))) & 0x1FFFF;
    }
    held_left_ += 2.0 * kHoldHz * kDt;
    if (held_left_ >= 1.0) {
        held_left_ -= 1.0;
        held_clock_ = !held_clock_;
        if (held_clock_) held_ = !(shift_ >> 16 & 1);
    }

    const bool shot = effects_ & 0x10, blast = effects_ & 0x08, web_blast = effects_ & 0x04, web = effects_ & 0x02,
               other = effects_ & 0x01;

    // The shot: a 555 whose control voltage follows the noise (through R29 and
    // the 555's own divider, on C100) and falls as C11 charges.
    static const double shot_noise_part = charge(1.0 / (1.0 / 10e3 + 1.0 / 5e3 + 1.0 / 10e3) * 100e-9);
    static const double shot_level_part = charge(2.2e3 * 47e-6);
    static const TimerParts shot_parts(10e3, 22e3, 100e-9);
    constexpr double kR10 = 1.0 / 10e3, kR5 = 1.0 / 5e3;
    shot_noise_ += ((5.0 * kR5 + (held_ ? kTtl * kR10 : 0.0)) / (2.0 * kR10 + kR5) - shot_noise_) * shot_noise_part;
    shot_level_ += ((shot ? kTtl : 0.0) - shot_level_) * shot_level_part;
    run_timer(shot_, shot_parts, shot_noise_ - shot_level_ * 2.5 / 24.5);
    if (shot && shot_.high) sum[Shot] += kTtl - kDiode;

    // The explosion: the noise opens a CD4066 on C8, which empties.
    static const double fade = charge(1e6 * 0.47e-6);
    auto fades = [](double& level, bool on) {
        const double top = on ? kTtl - kDiode : 0.0;
        level += level > top ? (top - level) * fade : top - level;
    };
    fades(blast_level_, blast);
    if (held_) sum[Blast] += blast_level_;

    // The web's explosion: a 555 shaken by the noise, opens another on C9.
    static const double web_noise_part = charge(1.0 / (1.0 / 10e3 + 1.0 / 1527.8 + 1.0 / 10e3) * 0.01e-6);
    static const TimerParts web_blast_parts(10e3, 22e3, 22e-9);
    constexpr double kR49 = 7.2 / (5e3 * 2.2);
    web_noise_ += ((5.0 * kR49 + (held_ ? kTtl * kR10 : 0.0)) / (2.0 * kR10 + kR49) - web_noise_) * web_noise_part;
    run_timer(web_blast_, web_blast_parts, web_noise_);
    fades(web_blast_level_, web_blast);
    if (web_blast_.high) sum[WebBlast] += web_blast_level_;

    // The web and the last effect: two 555 swept up again and again by a slow
    // third one; what is heard is the voltage on their capacitors.
    static const TimerParts sweep_parts(330e3, 0.0, 1e-6), web_parts(100e3, 330e3, 0.01e-6), other_parts(100e3, 470e3, 47e-9);
    run_timer(sweep_, sweep_parts, 10.0 / 3.0);
    auto swept = [&](Timer& t, const TimerParts& parts, bool on) {
        if (!on) {
            t = Timer{};
            return 0.0;
        }
        run_timer(t, parts, sweep_.cap);
        return t.cap;
    };
    sum[Web] += swept(web_, web_parts, web);
    sum[Other] += swept(other_, other_parts, other);
}

SpidersSound::Voices SpidersSound::sample() {
    std::array<double, kVoices> sum{};
    for (int k = 0; k < kStepsPerSample; ++k) step(sum);
    Voices v;
    for (size_t k = 0; k < v.size(); ++k) v[k] = float(sum[k] / kStepsPerSample);
    return v;
}

// ---------------------------------------------------------------- state

template <class S, class F, class G> void SpidersSound::visit(S& s, F&& f, G&& g) {
    g(s.note_, 1);
    g(s.tone_, 1);
    g(s.effects_, 1);
    g(s.count_, 2);
    g(s.phase_, 1);
    g(s.shift_, 3);
    g(s.held_, 1);
    g(s.held_clock_, 1);
    for (auto* v : {&s.note_left_, &s.noise_left_, &s.held_left_, &s.shot_noise_, &s.shot_level_, &s.web_noise_,
                    &s.blast_level_, &s.web_blast_level_})
        f(*v);
    for (auto* t : {&s.shot_, &s.web_blast_, &s.sweep_, &s.web_, &s.other_}) {
        f(t->cap);
        g(t->high, 1);
    }
}

void SpidersSound::save(std::vector<uint8_t>& out) const {
    auto number = [&](uint64_t v, int bytes) {
        for (int k = 0; k < bytes; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    visit(*this,
          [&](const double& v) {
              uint64_t bits = 0;
              std::memcpy(&bits, &v, sizeof bits);
              number(bits, 8);
          },
          [&](const auto& v, int bytes) { number(uint64_t(v), bytes); });
}

bool SpidersSound::load(const uint8_t* data) {
    auto number = [&](int bytes) {
        uint64_t v = 0;
        for (int k = 0; k < bytes; ++k) v |= uint64_t(*data++) << (8 * k);
        return v;
    };
    bool ok = true;
    visit(*this,
          [&](double& v) {
              const uint64_t bits = number(8);
              std::memcpy(&v, &bits, sizeof bits);
              if (!(v >= 0.0 && v <= 5.0)) ok = false; // volts, and parts of a turn
          },
          [&](auto& v, int bytes) { v = static_cast<std::remove_reference_t<decltype(v)>>(number(bytes)); });
    tone_ &= 7;
    effects_ &= 0x1F;
    return ok && count_ <= 255 && phase_ <= 15 && shift_ <= 0x1FFFF;
}

} // namespace ae
