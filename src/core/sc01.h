// Votrax SC-01 speech synthesizer: 64 phonemes, each a line of settings in
// a small ROM inside the chip (how long it lasts, how loud the voice and the
// breath are, where the formants sit), smoothed from one to the next and sent
// to a chain of switched capacitor filters.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour of the die (votrax.cpp by Olivier Galibert: BSD-3-Clause, see
// THIRD-PARTY.txt).
//
// The chip's own ROM (sc01.bin, in MAME's votrsc01.zip) is the player's, like
// the games'. Without it, a table made for this project from the general
// phonetics of English gives the voice: clear enough to be followed, but not the
// cabinet's exact voice.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class Sc01 {
public:
    static constexpr size_t kRomSize = 0x200;
    // Times are in 1/2^20 of a tick of the board's pixel clock.
    static constexpr int kTimeShift = 20;

    // `board_hz`: the clock the times are counted in.
    explicit Sc01(double board_hz);

    void set_rom(const uint8_t* rom);          // 64 lines of 8 bytes, little endian
    void set_builtin_rom();                    // the project's own table
    bool own_rom() const { return own_rom_; }  // the chip's real ROM was given
    static std::vector<uint8_t> builtin_rom(); // in the chip's format

    void reset();
    // At the time run() went to: the chip's clock, its two intonation bits,
    // and a phoneme to say.
    void set_clock(double hz);
    void set_inflection(uint8_t v);
    void write(uint8_t phoneme);
    // High when the chip is ready for the next phoneme.
    bool request() const { return state_.request; }

    // Runs up to `time` (excluded for the samples).
    void run(int64_t time);
    float output() const { return state_.out; }
    // The same words, easier to follow: the same voice and pitch, with the
    // breath of the consonants whole (see clear_sample). Only when asked for.
    bool clear = false;
    float clear_output() const { return clear_out_; }
    // The time origin moves on by one frame.
    void rebase(int64_t by);

    struct State {
        double clock = 756000.0;
        int64_t next_sample = 0, timer = -1; // timer: -1 when none runs
        uint8_t timer_kind = 0;              // 0 commit, 1 end of the phoneme
        bool request = true;
        uint8_t phone = 0x3F, inflection = 0, half = 0;
        uint8_t line = 0;                    // the ROM line of the phoneme said
        // Interpolated settings (8 bits), and those the filters use now.
        std::array<uint8_t, 7> cur{}, filt{};
        uint16_t phone_tick = 0;
        uint8_t ticks = 0, pitch = 0, closure = 0, update = 0;
        bool cur_closure = true, cur_noise = false;
        uint16_t noise = 0;
        // The filters' past samples: 11 taps, 4 each.
        std::array<std::array<double, 4>, 11> h{};
        float out = 0.0f;
    };
    State& state() { return state_; }
    const State& state() const { return state_; }
    // After state() was changed from outside: false when it is not possible.
    bool restored();

private:
    enum { Fa, Fc, Va, F1, F2, F2q, F3 };
    struct Line {
        uint8_t phone = 0;
        std::array<uint8_t, 7> target{};
        uint8_t closure_delay = 0, voice_delay = 0, duration = 0;
        bool closure = false;
    };
    struct Filter {
        std::array<double, 4> a{}, b{};
    };
    void commit();
    void tick();
    double analog();
    float clear_sample(double voice, double raw_noise);
    void update_filters(); // takes the interpolated settings
    void build_filters(bool f1, bool f2, bool f3, bool fixed);
    int64_t ticks_time(int ticks) const; // clock ticks as a time
    Filter standard(double c1t, double c1b, double c2t, double c2b, double c3, double c4) const;

    double board_hz_;
    int64_t sample_period_ = 0;
    int64_t now_ = 0; // where run() went to
    bool own_rom_ = false;
    std::array<Line, 64> lines_{};
    State state_;
    Filter f1_, f2_, f3_, f4_, fx_, fn_;

    // The clearer voice's own path. Not part of a saved state: it only
    // follows the chip, and settles in a few milliseconds.
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        enum Kind { LowPass, HighPass, BandPass, Peak };
        void set(Kind kind, double hz, double q, double db, double rate); // keeps the past
        double run(double x);
    };
    std::array<std::array<double, 4>, 4> clear_h_{};
    Biquad hiss_, burst_, release_, low_cut_, presence_, top_;
    uint8_t said_ = 0x3F;                     // the phoneme before
    double released_ = 0.0, fading_ = 0.0;    // a stop let go: its breath, what is left of it each sample
    float clear_out_ = 0.0f;
};

} // namespace ae
