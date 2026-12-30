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
constexpr double kFeedback = 2200.0; // of the amplifier: it adds up the voices...
constexpr double kLowest = 4.0;      // ...and goes no lower than this many volts under 0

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
constexpr float kGain = 0.75f;

} // namespace

KonamiSound::KonamiSound()
    : cpu_(Z80::Bus{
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
    slow_ = {};
    settled_ = false;
    loud_ = 0.0f;
}

void KonamiSound::control(uint8_t v) {
    if ((control_ & 0x08) && !(v & 0x08)) interrupt_ = true;
    control_ = v;
}

uint8_t KonamiSound::read(uint16_t addr) const {
    if (addr < kRomSize) return rom_[addr];
    if ((addr & 0x9000) == 0x8000) return ram_[addr & 0x3FF];
    return 0xFF;
}

void KonamiSound::write(uint16_t addr, uint8_t v) {
    if ((addr & 0x9000) == 0x8000) ram_[addr & 0x3FF] = v;
    else if ((addr & 0x9000) == 0x9000) filters_ = addr & 0xFFF; // the address is what counts
}

// A chain of counters on the processor's clock, seen by the program to keep
// its tempo.
uint8_t KonamiSound::timer() const {
    int n = int(cycles_ * 8 % 40960);
    const bool half = n >= 20480;
    if (half) n -= 20480;
    return uint8_t((half ? 0x80 : 0) | (n >> 14 & 1) << 6 | (n >> 13 & 1) << 5 | (n >> 11 & 1) << 4 | 0x0E);
}

uint8_t KonamiSound::in(uint8_t port) const {
    uint8_t v = 0xFF;
    if (port & 0x20) v &= chips_[1].read();
    if (port & 0x80) {
        // What the game asks, and the counters, on the first chip's ports.
        const int r = chips_[0].selected();
        v &= r == 14 ? order_ : r == 15 ? timer() : chips_[0].read();
    }
    return v;
}

void KonamiSound::out(uint8_t port, uint8_t v) {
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
    float volts = 0.0f;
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
            volts += at;
            own[3 * k + v] = at;
        }
    }
    // The amplifier goes no lower: all of them are held back.
    constexpr float kGiven = float(kFeedback / kOuter);
    const float much = volts * kGiven > float(kLowest) ? float(kLowest) / volts : kGiven;
    for (float& v : own) v *= much;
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
    t_ -= units;
    next_tick_ -= units;
}

void KonamiSound::mix(float* out, int frames, int rate, const Voices& from, const Voices& to, float width) {
    const size_t n = samples_.size();
    if (!n || frames <= 0 || rate <= 0) return;
    if (!settled_) std::copy(samples_.front().begin(), samples_.front().end(), slow_.begin());
    settled_ = true;
    const double step = double(n) / frames;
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
        const double at = j * step;
        const size_t k = std::min(size_t(at), n - 1), next = std::min(k + 1, n - 1);
        const float part = float(at - double(k)), gone = float(j) / float(frames), gain = kGain * (before + (loud - before) * gone);
        for (size_t v = 0; v < 6; ++v) {
            const float level = samples_[k][v] + (samples_[next][v] - samples_[k][v]) * part;
            slow_[v] += (double(level) - slow_[v]) * pace;
            const float s = float(double(level) - slow_[v]) * gain;
            for (size_t side = 0; side < 2; ++side) out[2 * j + int(side)] += s * (start[v][side] + (end[v][side] - start[v][side]) * gone);
        }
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
    settled_ = false;
}

} // namespace ae
