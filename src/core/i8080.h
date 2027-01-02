// Intel 8080 CPU core, and its successor the 8085 (set `i8085`: its own
// timings, RIM / SIM and the undocumented instructions MAME knows).
// Original implementation for Arcade Enhanced. No ROM data is embedded here.
#pragma once

#include "core/kept.h"

#include <cstdint>
#include <functional>

namespace ae {

class I8080 {
public:
    // Bus callbacks supplied by the machine.
    struct Bus {
        std::function<uint8_t(uint16_t)> read;
        std::function<void(uint16_t, uint8_t)> write;
        std::function<uint8_t(uint8_t)> in;
        std::function<void(uint8_t, uint8_t)> out;
    };

    explicit I8080(Bus bus);

    void reset();

    // Executes one instruction and returns the number of cycles used.
    int step();

    // Requests a hardware interrupt that places `opcode` (normally an RST)
    // on the data bus. Returns true if the CPU accepted it.
    bool interrupt(uint8_t opcode);

    // Registers (public on purpose: the machine, tests and debug tools use them).
    uint8_t a = 0, b = 0, c = 0, d = 0, e = 0, h = 0, l = 0;
    uint16_t sp = 0, pc = 0;
    bool fs = false, fz = false, fac = false, fp = false, fcy = false;
    bool inte = false;
    bool halted = false;
    uint64_t cycles = 0;
    // 8085 mode (Phoenix): cycle counts of the 8085, RIM / SIM, AC set by
    // ANA, and its undocumented instructions (DSUB, ARHL, RDEL, LDHI, LDSI,
    // SHLX, LHLX). Its V and K flags are not kept: RSTV, JNX5 and JX5 are
    // counted in `odd_ops` (taken as with both flags clear).
    bool i8085 = false;
    uint8_t im = 0;        // 8085 interrupt masks, as RIM reads them (IE apart)
    uint64_t odd_ops = 0;  // 8085 instructions run whose result needs V or K

    uint16_t bc() const { return uint16_t(b << 8 | c); }
    uint16_t de() const { return uint16_t(d << 8 | e); }
    uint16_t hl() const { return uint16_t(h << 8 | l); }
    void set_bc(uint16_t v) { b = uint8_t(v >> 8); c = uint8_t(v); }
    void set_de(uint16_t v) { d = uint8_t(v >> 8); e = uint8_t(v); }
    void set_hl(uint16_t v) { h = uint8_t(v >> 8); l = uint8_t(v); }

    // Interrupt-delay latch after EI, needed to save and restore the exact state.
    bool ei_pending() const { return ei_pending_; }
    void set_ei_pending(bool v) { ei_pending_ = v; }

    uint8_t flags() const;
    void set_flags(uint8_t f);

private:
    Kept<Bus> bus_;
    int extra_cycles_ = 0;
    int base_cycles(uint8_t op) const;
    bool ei_pending_ = false;

    uint8_t rb(uint16_t addr) { return bus_.read(addr); }
    void wb(uint16_t addr, uint8_t v) { bus_.write(addr, v); }
    uint16_t rw(uint16_t addr) { return uint16_t(rb(addr) | rb(uint16_t(addr + 1)) << 8); }
    void ww(uint16_t addr, uint16_t v) { wb(addr, uint8_t(v)); wb(uint16_t(addr + 1), uint8_t(v >> 8)); }
    uint8_t next_byte() { return rb(pc++); }
    uint16_t next_word() { uint16_t v = rw(pc); pc = uint16_t(pc + 2); return v; }
    void push(uint16_t v) { sp = uint16_t(sp - 2); ww(sp, v); }
    uint16_t pop() { uint16_t v = rw(sp); sp = uint16_t(sp + 2); return v; }

    uint8_t get_reg(int idx);
    void set_reg(int idx, uint8_t v);
    bool condition(int idx) const;
    void set_szp(uint8_t v);

    void add(uint8_t v, bool carry_in);
    void sub(uint8_t v, bool carry_in);
    void ana(uint8_t v);
    void xra(uint8_t v);
    void ora(uint8_t v);
    void cmp(uint8_t v);
    void alu(int op, uint8_t v);
    uint8_t inr(uint8_t v);
    uint8_t dcr(uint8_t v);
    void dad(uint16_t v);
    void daa();

    void execute(uint8_t opcode);
    void execute_8085(uint8_t opcode);
};

} // namespace ae
