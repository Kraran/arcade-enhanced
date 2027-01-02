// Zilog Z80 CPU core, with the undocumented flags (bits 3 and 5), the
// undocumented instructions (IXH/IXL, SLL, DDCB register copies) and the
// internal MEMPTR register, so that it passes zexall.
// Original implementation for Arcade Enhanced. No ROM data is embedded here.
#pragma once

#include "core/kept.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class Z80 {
public:
    struct Bus {
        std::function<uint8_t(uint16_t)> read;
        std::function<void(uint16_t, uint8_t)> write;
        std::function<uint8_t(uint16_t)> in;          // full 16-bit port address (BC or A:n)
        std::function<void(uint16_t, uint8_t)> out;
    };

    explicit Z80(Bus bus);

    void reset();

    // Executes one instruction (or one HALT cycle) and returns its T-states.
    int step();

    // Maskable interrupt: `data` is what the device puts on the bus (the
    // vector low byte in IM 2, an opcode in IM 0, ignored in IM 1).
    // Returns the T-states used, 0 when the CPU did not accept it.
    int interrupt(uint8_t data);
    int nmi();

    // Registers (public on purpose, for machines, tests and save states).
    uint8_t a = 0xFF, f = 0xFF, b = 0, c = 0, d = 0, e = 0, h = 0, l = 0;
    uint8_t a2 = 0, f2 = 0, b2 = 0, c2 = 0, d2 = 0, e2 = 0, h2 = 0, l2 = 0; // shadow set
    uint16_t ix = 0xFFFF, iy = 0xFFFF, sp = 0xFFFF, pc = 0;
    uint16_t wz = 0;      // MEMPTR, shows in the undocumented flags of a few instructions
    uint8_t i = 0, r = 0;
    bool iff1 = false, iff2 = false;
    int im = 0;
    bool halted = false;
    bool ei_delay = false; // no interrupt right after EI
    uint64_t cycles = 0;

    uint16_t af() const { return uint16_t(a << 8 | f); }
    uint16_t bc() const { return uint16_t(b << 8 | c); }
    uint16_t de() const { return uint16_t(d << 8 | e); }
    uint16_t hl() const { return uint16_t(h << 8 | l); }
    void set_af(uint16_t v) { a = uint8_t(v >> 8); f = uint8_t(v); }
    void set_bc(uint16_t v) { b = uint8_t(v >> 8); c = uint8_t(v); }
    void set_de(uint16_t v) { d = uint8_t(v >> 8); e = uint8_t(v); }
    void set_hl(uint16_t v) { h = uint8_t(v >> 8); l = uint8_t(v); }

    // Every register, for save states (a fixed size: kStateSize bytes).
    static constexpr size_t kStateSize = 38;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* p, size_t n);

    // Flag bits.
    static constexpr uint8_t CF = 0x01, NF = 0x02, PF = 0x04, XF = 0x08, HF = 0x10, YF = 0x20, ZF = 0x40, SF = 0x80;

private:
    Kept<Bus> bus_;
    int t_ = 0; // T-states of the instruction under way

    uint8_t rb(uint16_t addr) { return bus_.read(addr); }
    void wb(uint16_t addr, uint8_t v) { bus_.write(addr, v); }
    uint16_t rw(uint16_t addr) { return uint16_t(rb(addr) | rb(uint16_t(addr + 1)) << 8); }
    void ww(uint16_t addr, uint16_t v) { wb(addr, uint8_t(v)); wb(uint16_t(addr + 1), uint8_t(v >> 8)); }
    uint8_t fetch() { return rb(pc++); }
    uint8_t fetch_op() { r = uint8_t((r & 0x80) | ((r + 1) & 0x7F)); return rb(pc++); }
    uint16_t fetch16() { uint16_t v = rw(pc); pc = uint16_t(pc + 2); return v; }
    void push(uint16_t v) { sp = uint16_t(sp - 2); ww(sp, v); }
    uint16_t pop() { uint16_t v = rw(sp); sp = uint16_t(sp + 2); return v; }

    // Register by its 3-bit code (6 = (HL) is handled by the callers); with
    // an index prefix, H and L mean the index register's halves.
    uint8_t reg(int code, int prefix);
    void set_reg(int code, int prefix, uint8_t v);
    uint16_t& index(int prefix) { return prefix == 0xDD ? ix : iy; }
    uint16_t rp(int code, int prefix);         // BC DE HL SP
    void set_rp(int code, int prefix, uint16_t v);
    bool cond(int code) const;

    // Arithmetic and logic, setting the flags.
    void add8(uint8_t v, int carry);
    void sub8(uint8_t v, int carry);
    void cp8(uint8_t v);
    void and8(uint8_t v);
    void xor8(uint8_t v);
    void or8(uint8_t v);
    void alu(int op, uint8_t v);
    uint8_t inc8(uint8_t v);
    uint8_t dec8(uint8_t v);
    uint16_t add16(uint16_t x, uint16_t y);
    void adc16(uint16_t v);
    void sbc16(uint16_t v);
    uint8_t rot(int op, uint8_t v); // CB rotations and shifts: RLC RRC RL RR SLA SRA SLL SRL
    void daa();

    void exec_main(uint8_t op, int prefix);
    void exec_cb();
    void exec_index_cb(int prefix);
    void exec_ed();
};

} // namespace ae
