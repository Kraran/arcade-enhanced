// SSi TSI S14001A speech chip (Berzerk's voice board): a delta modulation
// player that reads its words from its own 4 KiB ROM. Clocked externally;
// each call to clock() is one edge of that clock (one output sample).
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour of the chip (s14001a.cpp, BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include "core/kept.h"

#include <cstdint>
#include <vector>

namespace ae {

class S14001A {
public:
    // The speech ROM (up to 4 KiB, read through 12 address bits).
    void set_rom(const uint8_t* rom, size_t size) {
        rom_.set(rom);
        rom_size_ = size;
    }
    void reset() { s_ = State{}; }

    void set_word(uint8_t w) { s_.word = uint8_t(w & 0x3F); }
    void set_start(bool on) {
        if (on && !s_.start) s_.state_p1 = kWordWait;
        s_.start = on;
    }
    bool busy() const { return s_.busy_p1; }

    // One clock edge; returns the output, -7 to 8 (0 = silence).
    int clock();

    // The whole state, plain bytes (for save states).
    struct State {
        bool phase1 = false;
        uint8_t state_p1 = 0, state_p2 = 0;
        uint8_t pad0 = 0; // explicit, so that a saved state has no stray bytes
        uint16_t dar_hi_p1 = 0, dar_hi_p2 = 0; // DAR bits 13-5
        uint16_t dar_lo_p1 = 0, dar_lo_p2 = 0; // DAR bits 4-0
        uint16_t cwar_p1 = 0, cwar_p2 = 0;
        bool stop_p1 = false, stop_p2 = false;
        bool voiced_p1 = false, voiced_p2 = false;
        bool silence_p1 = false, silence_p2 = false;
        uint8_t length_p1 = 0, length_p2 = 0;
        uint8_t xrepeat_p1 = 0, xrepeat_p2 = 0;
        uint8_t delta_old_p1 = 0, delta_old_p2 = 0;
        uint8_t output_p1 = 7, output_p2 = 7;
        bool dar_carry_p2 = false, ppq_carry_p2 = false, repeat_carry_p2 = false, length_carry_p2 = false;
        uint16_t rom_addr_p1 = 0, rom_addr_p2 = 0;
        bool busy_p1 = false;
        bool start = false;
        uint8_t word = 0;
        uint8_t pad1 = 0;
    };
    State& state() { return s_; }
    const State& state() const { return s_; }

private:
    enum : uint8_t { kIdle = 0, kWordWait, kCwarMsb, kCwarLsb, kDarMsb, kCtrlBits, kPlay, kDelay };
    uint8_t mem(uint16_t a) const {
        a &= 0xFFF;
        return a < rom_size_ ? rom_[a] : 0;
    }
    void step();

    KeptPointer<const uint8_t> rom_;
    size_t rom_size_ = 0;
    State s_;
};

} // namespace ae
