// Konami's sound board of 1981: a Z80 at 1.79 MHz, two AY-3-8910 (Scramble) or
// a single one (Frogger), whose voices each go through a filter the program
// sets, and the amplifier that adds them up. The cabinet's amplifier cuts the tops off as
// soon as two or three voices are loud; here it has all the room it needs.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (galaxian.cpp by Aaron Giles, nl_konami.cpp by Couriersud: see
// THIRD-PARTY.txt).
#pragma once

#include "ay8910.h"
#include "cave_echo.h"
#include "z80.h"

#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace ae {

class KonamiSound {
public:
    static constexpr double kClockHz = 14318181.0 / 8.0;
    static constexpr size_t kRomSize = 0x2000;

    // One: the first chip only, elsewhere in the processor's memory.
    enum class Chips { Two, One };
    explicit KonamiSound(Chips chips = Chips::Two);

    void load_rom(const uint8_t* rom); // kRomSize bytes
    void reset();

    // The time is counted in units the game's board chooses: a cycle of this
    // processor lasts `units`.
    void set_cycle_units(int64_t units) { unit_ = units; }
    void run_to(int64_t t);
    // The frame ends, `units` long: the next one starts at 0.
    void end_frame(int64_t units);

    // From the game's processor, after run_to().
    void order(uint8_t v) { order_ = v; }
    void control(uint8_t v); // bit 3 falling: an interrupt; bit 4: silence

    // Each voice's sound since begin_frame(), in volts, kTicksPerSample chip samples each.
    static constexpr int kTicksPerSample = 2; // about 112 kHz
    using Voices = std::array<float, 6>; // the first chip's three, then the second's
    void begin_frame();
    const std::vector<Voices>& samples() const { return samples_; }
    // Where each voice is heard, -1 (left) to 1, at the frame's start and at its end: the
    // game's board knows what each one is the sound of. `width` 0: mono, as the cabinet.
    void mix(float* out, int frames, int rate, const Voices& from, const Voices& to, float width);
    // Whether the sounds are made in a cave (0 no, 1 yes), and how much of each voice echoes there.
    void set_cave(float much, const Voices& echoes) {
        echo_.open(much);
        echoes_ = echoes;
    }

    const Ay8910& chip(int k) const { return chips_[size_t(k)]; }
    uint8_t peek(uint16_t addr) const { return ram_[addr & 0x3FF]; }
    bool muted() const { return control_ & 0x10; }

    template <class Ar> void visit(Ar& ar) {
        ar.part(cpu_);
        for (Ay8910& c : chips_) ar.part(c);
        for (uint8_t& v : ram_) ar.number(v, 1);
        ar.number(order_, 1);
        ar.number(control_, 1);
        ar.number(interrupt_, 1);
        ar.number(filters_, 2);
        ar.number(ticks_, 1);
        ar.number(cycles_, 8);
        ar.number(t_, 8);
        ar.number(next_tick_, 8);
        for (auto& voice : charge_)
            for (float& v : voice) {
                uint32_t bits = std::bit_cast<uint32_t>(v);
                ar.number(bits, 4);
                v = std::bit_cast<float>(bits);
            }
    }
    // After a state is read: whether the board can be so.
    bool possible() const;
    void loaded();

private:
    uint8_t read(uint16_t addr) const;
    void write(uint16_t addr, uint8_t v);
    uint8_t in(uint8_t port) const;
    void out(uint8_t port, uint8_t v);
    bool one() const { return kind_ == Chips::One; }
    uint8_t timer() const;
    Voices tick();

    void quiet();
    void limit(float* sample, int rate);

    int64_t tick_units() const { return Ay8910::kClocksPerSample * unit_; }

    Chips kind_;
    Z80 cpu_;
    std::array<uint8_t, kRomSize> rom_{};
    std::array<uint8_t, 0x400> ram_{};
    std::array<Ay8910, 2> chips_{};
    uint8_t order_ = 0, control_ = 0;
    bool interrupt_ = false;
    uint16_t filters_ = 0;                          // two bits a voice, the first chip's in 6-11
    std::array<std::array<float, 2>, 6> charge_{};  // of the two capacitors of each filter

    int64_t unit_ = 1;
    int64_t cycles_ = 0; // since the start: the timer the program reads
    int64_t t_ = 0, next_tick_ = 0;
    uint8_t ticks_ = 0;  // in the sample being made
    Voices sum_{};
    std::vector<Voices> samples_;
    // Read through a filter that keeps what can be heard and nothing above: a
    // chip's square waves would leave false notes behind otherwise.
    static constexpr size_t kTaps = 64;
    static constexpr size_t kPast = kTaps + 8;
    std::array<Voices, kPast> past_{}; // the end of the frame before
    // When this frame's first sample is made, and the frame's length: read at
    // their true times, the samples follow each other evenly from a frame to the next.
    int64_t first_ = 0, length_ = 0;
    std::vector<Voices> read_;         // it, then this frame's
    // Never past full scale: turned down ahead of the peak, then back up slowly.
    static constexpr size_t kAhead = 96;
    std::array<std::array<float, 2>, kAhead> wait_{};
    std::array<float, kAhead> room_{};
    size_t wait_at_ = 0;
    float held_ = 1.0f;
    double turned_ = double(kAhead);
    CaveEcho echo_;
    Voices echoes_{};
    std::array<double, 6> slow_{}; // what is constant is not heard
    bool settled_ = false;
    float loud_ = 0.0f;  // 0 while the board is silenced
};

} // namespace ae
