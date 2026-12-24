// The sound half of Bally's custom I/O chip (Astrocade, Gorf): a master
// oscillator, shaken by a vibrato or by noise, clocking three square tones,
// and the noise itself.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (astrocde.cpp by Aaron Giles and Frank Palazzolo: BSD-3-Clause,
// see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace ae {

class AstrocadeSound {
public:
    void write(int reg, uint8_t v) { s_.reg[size_t(reg & 7)] = v; }
    // Runs `clocks` of the chip (1.79 MHz): the sum of its level (0 to 60)
    // over them.
    int run(int clocks);

    struct State {
        std::array<uint8_t, 8> reg{};
        uint8_t master = 0, noise_clock = 0;
        uint8_t a = 0, b = 0, c = 0;    // tone counters
        bool a_on = false, b_on = false, c_on = false;
        uint16_t vibrato = 0, noise = 0;
    };
    State& state() { return s_; }
    const State& state() const { return s_; }

private:
    State s_;
};

} // namespace ae
