// MOS 6502 CPU core (NMOS), as in the Atari vector games (Asteroids,
// Asteroids Deluxe, Lunar Lander, Tempest, Battlezone...): every documented
// instruction with its exact cycle count (page crossings, taken branches),
// the NMOS decimal mode (including its flags for invalid BCD digits), the
// JMP (xxFF) page wrap, and the undocumented opcodes as no-ops of the right
// length so that a stray one does not derail the program.
// Original implementation for Arcade Enhanced. No ROM data is embedded here.
#pragma once

#include "core/kept.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class M6502 {
public:
    struct Bus {
        std::function<uint8_t(uint16_t)> read;
        std::function<void(uint16_t, uint8_t)> write;
    };

    explicit M6502(Bus bus);

    // Reads the reset vector at FFFC; I set, S = FD (after the three dummy pushes).
    void reset();

    // Executes one instruction and returns its cycles (pending NMI / IRQ are
    // taken before it, their 7 cycles counted in).
    int step();

    // Edge-triggered NMI: taken before the next instruction.
    void nmi() { nmi_pending_ = true; }
    // Level-triggered IRQ line: taken while asserted and I is clear.
    void set_irq(bool asserted) { irq_line_ = asserted; }

    uint8_t a = 0, x = 0, y = 0, s = 0xFD;
    uint8_t p = 0x24; // NV-BDIZC, bit 5 always reads 1
    uint16_t pc = 0;
    uint64_t cycles = 0;

    static constexpr uint8_t CF = 0x01, ZF = 0x02, IF = 0x04, DF = 0x08, BF = 0x10, UF = 0x20, VF = 0x40, NF = 0x80;

    // Every register and the pending interrupts (kStateSize bytes).
    static constexpr size_t kStateSize = 16;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* data, size_t size);

private:
    Kept<Bus> bus_;
    bool nmi_pending_ = false;
    bool irq_line_ = false;
    int extra_ = 0; // page-crossing and branch cycles of the instruction under way

    uint8_t rb(uint16_t addr) { return bus_.read(addr); }
    void wb(uint16_t addr, uint8_t v) { bus_.write(addr, v); }
    uint8_t fetch() { return rb(pc++); }
    uint16_t fetch16() {
        const uint8_t lo = fetch();
        return uint16_t(lo | fetch() << 8);
    }
    uint16_t rw(uint16_t addr) { return uint16_t(rb(addr) | rb(uint16_t(addr + 1)) << 8); }
    // Zero page pointer: the high byte wraps inside page zero.
    uint16_t rw_zp(uint8_t addr) { return uint16_t(rb(addr) | rb(uint8_t(addr + 1)) << 8); }
    void push(uint8_t v) { wb(uint16_t(0x100 | s--), v); }
    uint8_t pull() { return rb(uint16_t(0x100 | ++s)); }

    void nz(uint8_t v) { p = uint8_t((p & ~(NF | ZF)) | (v & NF) | (v == 0 ? ZF : 0)); }
    void flag(uint8_t f, bool on) { p = on ? uint8_t(p | f) : uint8_t(p & ~f); }

    // Effective addresses; `penalty` adds the page-crossing cycle of reads.
    uint16_t ea_abs_idx(uint8_t idx, bool penalty);
    uint16_t ea_ind_y(bool penalty);

    void interrupt(uint16_t vector, bool brk);
    void branch(bool take);
    void adc(uint8_t v);
    void sbc(uint8_t v);
    void cmp(uint8_t reg, uint8_t v);
    uint8_t asl(uint8_t v);
    uint8_t lsr(uint8_t v);
    uint8_t rol(uint8_t v);
    uint8_t ror(uint8_t v);
};

} // namespace ae
