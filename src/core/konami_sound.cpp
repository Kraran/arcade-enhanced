#include "core/konami_sound.h"

#include "core/stereo.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

// A voice: the chip's own resistance to 5 V and 1 kohm, 1 kohm more, then 5
// kohm to the amplifier. Two capacitors can be put between that point and the
// ground, each through a switch.
constexpr double kSupply = 5.0;
constexpr double kInner = 1000.0, kOuter = 5000.0, kSwitch = 270.0;
constexpr std::array<double, 2> kFarads = {0.22e-6, 0.047e-6};
constexpr double kFeedback = 2200.0; // of the amplifier: it adds up the voices

struct Divider {
    float supply; // the voltage of the point without the capacitors
    float share;  // what each capacitor switched on adds of its own
};

// For each volume, and each way to set the two switches.
const std::array<std::array<Divider, 4>, 16>& dividers() {
    static const auto table = [] {
        std::array<std::array<Divider, 4>, 16> t{};
        for (size_t v = 0; v < 16; ++v)
            for (size_t f = 0; f < 4; ++f) {
                const double in = 1.0 / (Ay8910::kOhms[v] + kInner);
                const double all = in + 1.0 / kOuter + double((f & 1) + (f >> 1)) / kSwitch;
                t[v][f] = {float(kSupply * in / all), float(1.0 / kSwitch / all)};
            }
        return t;
    }();
    return table;
}

// How much of the way a capacitor goes in one sample of the chips.
const std::array<float, 2>& paces() {
    static const std::array<float, 2> p = [] {
        std::array<float, 2> r{};
        for (size_t k = 0; k < 2; ++k)
            r[k] = float(1.0 - std::exp(-Ay8910::kClocksPerSample / KonamiSound::kClockHz / (kSwitch * kFarads[k])));
        return r;
    }();
    return p;
}

// Volts to full scale: in play about as loud as Pac-Man.
constexpr float kGain = 0.62f, kGainOne = 1.15f; // half the voices: louder, as in MAME
constexpr float kFull = 0.95f; // the most that goes out

// The filter the samples are read through, at kPhases places between two of
// them: a sine cardinal under Kaiser's window. Flat to 18 kHz, nothing left from 26 kHz.
constexpr size_t kTapCount = 64, kPhases = 32;
using Taps = std::array<float, kTapCount>;
const std::array<Taps, kPhases + 1>& reader() {
    static const auto table = [] {
        constexpr double kPi = 3.14159265358979, kBeta = 5.65;
        constexpr double cut = 22000.0 / (KonamiSound::kClockHz / (Ay8910::kClocksPerSample * KonamiSound::kTicksPerSample));
        const auto bessel = [](double x) {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k) sum += term *= (x / (2 * k)) * (x / (2 * k));
            return sum;
        };
        std::array<Taps, kPhases + 1> t{};
        for (size_t p = 0; p <= kPhases; ++p) {
            std::array<double, kTapCount> h{};
            double all = 0.0;
            for (size_t k = 0; k < kTapCount; ++k) {
                const double x = double(k) - (double(kTapCount) / 2.0 - 1.0) - double(p) / double(kPhases);
                const double r = x / (double(kTapCount) / 2.0), a = 2.0 * cut * kPi * x;
                h[k] = std::abs(r) >= 1.0 ? 0.0 : (std::abs(a) < 1e-9 ? 1.0 : std::sin(a) / a) * bessel(kBeta * std::sqrt(1.0 - r * r));
                all += h[k];
            }
            for (size_t k = 0; k < kTapCount; ++k) t[p][k] = float(h[k] / all);
        }
        return t;
    }();
    return table;
}

} // namespace

KonamiSound::KonamiSound(Chips chips)
    : kind_(chips), cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [this](uint16_t p) { return in(uint8_t(p)); },
          [this](uint16_t p, uint8_t v) { out(uint8_t(p), v); },
      }) {}

void KonamiSound::load_rom(const uint8_t* rom) { std::copy(rom, rom + kRomSize, rom_.begin()); }

void KonamiSound::reset() {
    cpu_.reset();
    ram_.fill(0);
    for (Ay8910& c : chips_) c.reset();
    order_ = control_ = 0;
    interrupt_ = false;
    filters_ = 0;
    charge_ = {};
    cycles_ = t_ = 0;
    next_tick_ = tick_units();
    ticks_ = 0;
    sum_ = {};
    samples_.clear();
    quiet();
    loud_ = 0.0f;
}

// Nothing was heard before.
void KonamiSound::quiet() {
    slow_ = {};
    settled_ = false;
    wait_ = {};
    room_.fill(1.0f);
    wait_at_ = 0;
    held_ = 1.0f;
    turned_ = double(kAhead);
    echo_.clear();
}

void KonamiSound::begin_frame() {
    if (samples_.size() >= kPast) std::copy(samples_.end() - std::ptrdiff_t(kPast), samples_.end(), past_.begin());
    else if (!samples_.empty()) past_.fill(samples_.back());
    samples_.clear();
    first_ = next_tick_ + (kTicksPerSample - 1 - ticks_) * tick_units();
}

void KonamiSound::control(uint8_t v) {
    if ((control_ & 0x08) && !(v & 0x08)) interrupt_ = true;
    control_ = v;
}

uint8_t KonamiSound::read(uint16_t addr) const {
    if (one()) {
        addr &= 0x7FFF;
        if ((addr & 0x6000) == 0x4000) return ram_[addr & 0x3FF];
        return addr < kRomSize ? rom_[addr] : uint8_t(0xFF);
    }
    if (addr < kRomSize) return rom_[addr];
    if ((addr & 0x9000) == 0x8000) return ram_[addr & 0x3FF];
    return 0xFF;
}

void KonamiSound::write(uint16_t addr, uint8_t v) {
    if (one()) {
        if ((addr & 0x6000) == 0x4000) ram_[addr & 0x3FF] = v;
        else if ((addr & 0x6000) == 0x6000) filters_ = addr & 0xFFF;
        return;
    }
    if ((addr & 0x9000) == 0x8000) ram_[addr & 0x3FF] = v;
    else if ((addr & 0x9000) == 0x9000) filters_ = addr & 0xFFF; // the address is what counts
}

// A chain of counters on the processor's clock, seen by the program to keep
// its tempo.
uint8_t KonamiSound::timer() const {
    int n = int(cycles_ * 8 % 40960);
    const bool half = n >= 20480;
    if (half) n -= 20480;
    const int eighth = n >> 11 & 1;
    if (one()) return uint8_t((half ? 0x80 : 0) | (n >> 14 & 1) << 6 | 0x20 | eighth << 4 | (n >> 13 & 1) << 3 | 0x06); // two of its wires crossed
    return uint8_t((half ? 0x80 : 0) | (n >> 14 & 1) << 6 | (n >> 13 & 1) << 5 | eighth << 4 | 0x0E);
}

uint8_t KonamiSound::in(uint8_t port) const {
    uint8_t v = 0xFF;
    if (!one() && (port & 0x20)) v &= chips_[1].read();
    if (port & (one() ? 0x40 : 0x80)) {
        // What the game asks, and the counters, on the first chip's ports.
        const int r = chips_[0].selected();
        v &= r == 14 ? order_ : r == 15 ? timer() : chips_[0].read();
    }
    return v;
}

void KonamiSound::out(uint8_t port, uint8_t v) {
    if (one()) {
        if (port & 0x40) chips_[0].write(v);
        else if (port & 0x80) chips_[0].select(v);
        return;
    }
    if (port & 0x10) chips_[1].select(v);
    else if (port & 0x20) chips_[1].write(v);
    if (port & 0x40) chips_[0].select(v);
    else if (port & 0x80) chips_[0].write(v);
}

// Each voice's part of the amplifier's output, turned over so that more is higher.
KonamiSound::Voices KonamiSound::tick() {
    Voices own;
    const auto& table = dividers();
    const auto& pace = paces();
    constexpr float kGiven = float(kFeedback / kOuter);
    for (size_t k = 0; k < 2; ++k) {
        const Ay8910::Volumes loud = chips_[k].sample_volumes();
        for (size_t v = 0; v < 3; ++v) {
            const size_t f = size_t(filters_ >> (2 * v + (k == 0 ? 6 : 0)) & 3);
            const Divider& d = table[loud[v]][f];
            std::array<float, 2>& held = charge_[3 * k + v];
            float at = d.supply;
            for (size_t c = 0; c < 2; ++c)
                if (f >> c & 1) at += d.share * held[c];
            for (size_t c = 0; c < 2; ++c)
                if (f >> c & 1) held[c] += (at - held[c]) * pace[c];
            own[3 * k + v] = at * kGiven;
        }
    }
    return own;
}

void KonamiSound::run_to(int64_t t) {
    while (t_ < t) {
        int used = interrupt_ ? cpu_.interrupt(0xFF) : 0;
        if (used) interrupt_ = false;
        else used = cpu_.step();
        cycles_ += used;
        t_ += used * unit_;
        for (; next_tick_ <= t_; next_tick_ += tick_units()) {
            const Voices now = tick();
            for (size_t v = 0; v < now.size(); ++v) sum_[v] += now[v];
            if (++ticks_ < kTicksPerSample) continue;
            for (float& v : sum_) v /= float(kTicksPerSample);
            samples_.push_back(sum_);
            sum_ = {};
            ticks_ = 0;
        }
    }
}

void KonamiSound::end_frame(int64_t units) {
    run_to(units);
    length_ = units;
    t_ -= units;
    next_tick_ -= units;
}

// The sample given goes in; the one of kAhead samples ago comes out, turned
// down if anything since then needs it.
void KonamiSound::limit(float* sample, int rate) {
    const float peak = std::max(std::abs(sample[0]), std::abs(sample[1]));
    const float need = peak > kFull ? kFull / peak : 1.0f;
    held_ = std::min(need, held_ + (1.0f - held_) * (8.0f / float(rate))); // back up in an eighth of a second
    turned_ += double(held_) - double(room_[wait_at_]);
    room_[wait_at_] = held_;
    std::array<float, 2>& slot = wait_[wait_at_];
    if (++wait_at_ == kAhead) wait_at_ = 0;
    const std::array<float, 2> now = {sample[0], sample[1]};
    // The average of the gains over the wait: none is a step.
    const float gain = std::min(1.0f, float(turned_ / double(kAhead)));
    for (size_t side = 0; side < 2; ++side) sample[side] = std::clamp(slot[side] * gain, -1.0f, 1.0f);
    slot = now;
}

void KonamiSound::mix(float* out, int frames, int rate, const Voices& from, const Voices& to, float width) {
    const size_t n = samples_.size();
    if (!n || frames <= 0 || rate <= 0) return;
    if (!settled_) {
        std::copy(samples_.front().begin(), samples_.front().end(), slow_.begin());
        past_.fill(samples_.front());
    }
    settled_ = true;
    read_.assign(past_.begin(), past_.end());
    read_.insert(read_.end(), samples_.begin(), samples_.end());
    const auto& taps = reader();
    const double each = double(kTicksPerSample * tick_units());
    const double begin = length_ ? double(kPast) - double(first_) / each : double(kPast);
    const double step = (length_ ? double(length_) / each : double(n)) / frames;
    const double pace = 1.0 - std::exp(-2.0 * 3.14159265358979 * 10.6 / rate);
    const float loud = muted() ? 0.0f : 1.0f, before = loud_;
    loud_ = loud;
    // Each side's gains, at the frame's start and at its end.
    std::array<std::array<float, 2>, 6> start{}, end{};
    for (size_t v = 0; v < 6; ++v) {
        pan_gains(width * from[v], start[v].data());
        pan_gains(width * to[v], end[v].data());
    }
    for (int j = 0; j < frames; ++j) {
        const double at = std::max(begin + j * step, double(kTaps));
        const size_t k = std::min(size_t(at), kPast + n - 1);
        const float part = std::min(float(at - double(k)), 1.0f) * float(kPhases), gone = float(j) / float(frames), gain = (one() ? kGainOne : kGain) * (before + (loud - before) * gone);
        const size_t phase = std::min(size_t(part), kPhases - 1);
        const float rest = part - float(phase);
        const Taps &low = taps[phase], &high = taps[phase + 1];
        const Voices* const first = &read_[k + 1 - kTaps]; // its last one is sample k
        Voices level{};
        for (size_t t = 0; t < kTaps; ++t) {
            const float much = low[t] + (high[t] - low[t]) * rest;
            for (size_t v = 0; v < 6; ++v) level[v] += first[t][v] * much;
        }
        std::array<float, 2> dry{}, sent{};
        for (size_t v = 0; v < 6; ++v) {
            slow_[v] += (double(level[v]) - slow_[v]) * pace;
            const float s = float(double(level[v]) - slow_[v]) * gain;
            for (size_t side = 0; side < 2; ++side) {
                const float heard = s * (start[v][side] + (end[v][side] - start[v][side]) * gone);
                dry[side] += heard;
                sent[side] += heard * echoes_[v];
            }
        }
        if (!echo_.silent()) {
            std::array<float, 2> back{};
            echo_.run(sent.data(), back.data(), rate);
            const float middle = 0.5f * (back[0] + back[1]); // mono stays mono
            for (size_t side = 0; side < 2; ++side) dry[side] += middle + (back[side] - middle) * width;
        }
        limit(dry.data(), rate);
        for (size_t side = 0; side < 2; ++side) out[2 * j + int(side)] += dry[side];
    }
}

bool KonamiSound::possible() const {
    const int64_t longest = 64 * unit_; // more than any instruction
    if (t_ < 0 || t_ > longest || next_tick_ < 0 || next_tick_ > longest + tick_units()) return false;
    if (cycles_ < 0 || cycles_ > int64_t(1) << 56 || ticks_ >= kTicksPerSample) return false;
    for (const auto& voice : charge_)
        for (float v : voice)
            if (!(v >= 0.0f && v <= float(kSupply))) return false;
    return true;
}

void KonamiSound::loaded() {
    sum_ = {};
    samples_.clear();
    quiet();
}

} // namespace ae
