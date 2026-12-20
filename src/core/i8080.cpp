#include "i8080.h"

#include <utility>

namespace ae {

namespace {

// Base cycle counts per opcode. Conditional CALL/RET add 6 cycles when taken.
constexpr uint8_t kCycles[256] = {
    4, 10, 7,  5,  5,  5,  7,  4,  4, 10, 7,  5,  5,  5,  7, 4,
    4, 10, 7,  5,  5,  5,  7,  4,  4, 10, 7,  5,  5,  5,  7, 4,
    4, 10, 16, 5,  5,  5,  7,  4,  4, 10, 16, 5,  5,  5,  7, 4,
    4, 10, 13, 5,  10, 10, 10, 4,  4, 10, 13, 5,  5,  5,  7, 4,
    5, 5,  5,  5,  5,  5,  7,  5,  5, 5,  5,  5,  5,  5,  7, 5,
    5, 5,  5,  5,  5,  5,  7,  5,  5, 5,  5,  5,  5,  5,  7, 5,
    5, 5,  5,  5,  5,  5,  7,  5,  5, 5,  5,  5,  5,  5,  7, 5,
    7, 7,  7,  7,  7,  7,  7,  7,  5, 5,  5,  5,  5,  5,  7, 5,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    5, 10, 10, 10, 11, 11, 7,  11, 5, 10, 10, 10, 11, 17, 7, 11,
    5, 10, 10, 10, 11, 11, 7,  11, 5, 10, 10, 10, 11, 17, 7, 11,
    5, 10, 10, 18, 11, 11, 7,  11, 5, 5,  10, 4,  11, 17, 7, 11,
    5, 10, 10, 4,  11, 11, 7,  11, 5, 5,  10, 4,  11, 17, 7, 11,
};

// The 8085's (MAME's lut_cycles_8085): conditional jumps add 3 cycles when
// taken, conditional calls 9, conditional returns 6.
constexpr uint8_t kCycles8085[256] = {
    4, 10, 7,  6,  4,  4,  7,  4,  10, 10, 7,  6,  4,  4,  7, 4,
    7, 10, 7,  6,  4,  4,  7,  4,  10, 10, 7,  6,  4,  4,  7, 4,
    4, 10, 16, 6,  4,  4,  7,  4,  10, 10, 16, 6,  4,  4,  7, 4,
    4, 10, 13, 6,  10, 10, 10, 4,  10, 10, 13, 6,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    7, 7,  7,  7,  7,  7,  5,  7,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    4, 4,  4,  4,  4,  4,  7,  4,  4, 4,  4,  4,  4,  4,  7, 4,
    6, 10, 7,  7,  9,  12, 7,  12, 6, 10, 7,  6,  9,  9,  7, 12,
    6, 10, 7,  10, 9,  12, 7,  12, 6, 10, 7,  10, 9,  7,  7, 12,
    6, 10, 7,  16, 9,  12, 7,  12, 6, 6,  7,  4,  9,  10, 7, 12,
    6, 10, 7,  4,  9,  12, 7,  12, 6, 6,  7,  4,  9,  7,  7, 12,
};

bool parity(uint8_t v) {
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return (v & 1) == 0;
}

} // namespace

I8080::I8080(Bus bus) : bus_(std::move(bus)) {}

int I8080::base_cycles(uint8_t op) const { return i8085 ? kCycles8085[op] : kCycles[op]; }

void I8080::reset() {
    pc = 0;
    im = 0;
    inte = false;
    halted = false;
    ei_pending_ = false;
}

uint8_t I8080::flags() const {
    return uint8_t((fs ? 0x80 : 0) | (fz ? 0x40 : 0) | (fac ? 0x10 : 0) |
                   (fp ? 0x04 : 0) | 0x02 | (fcy ? 0x01 : 0));
}

void I8080::set_flags(uint8_t f) {
    fs = f & 0x80;
    fz = f & 0x40;
    fac = f & 0x10;
    fp = f & 0x04;
    fcy = f & 0x01;
}

uint8_t I8080::get_reg(int idx) {
    switch (idx) {
    case 0: return b;
    case 1: return c;
    case 2: return d;
    case 3: return e;
    case 4: return h;
    case 5: return l;
    case 6: return rb(hl());
    default: return a;
    }
}

void I8080::set_reg(int idx, uint8_t v) {
    switch (idx) {
    case 0: b = v; break;
    case 1: c = v; break;
    case 2: d = v; break;
    case 3: e = v; break;
    case 4: h = v; break;
    case 5: l = v; break;
    case 6: wb(hl(), v); break;
    default: a = v; break;
    }
}

bool I8080::condition(int idx) const {
    switch (idx) {
    case 0: return !fz;  // NZ
    case 1: return fz;   // Z
    case 2: return !fcy; // NC
    case 3: return fcy;  // C
    case 4: return !fp;  // PO
    case 5: return fp;   // PE
    case 6: return !fs;  // P
    default: return fs;  // M
    }
}

void I8080::set_szp(uint8_t v) {
    fs = v & 0x80;
    fz = v == 0;
    fp = parity(v);
}

void I8080::add(uint8_t v, bool carry_in) {
    unsigned r = unsigned(a) + v + (carry_in ? 1 : 0);
    fac = ((a ^ v ^ r) & 0x10) != 0;
    fcy = r > 0xFF;
    a = uint8_t(r);
    set_szp(a);
}

void I8080::sub(uint8_t v, bool carry_in) {
    // The 8080 subtracts by adding the complement; AC follows that addition.
    add(uint8_t(~v), !carry_in);
    fcy = !fcy;
}

void I8080::ana(uint8_t v) {
    uint8_t r = a & v;
    fcy = false;
    fac = i8085 || ((a | v) & 0x08) != 0;
    a = r;
    set_szp(a);
}

void I8080::xra(uint8_t v) {
    a ^= v;
    fcy = false;
    fac = false;
    set_szp(a);
}

void I8080::ora(uint8_t v) {
    a |= v;
    fcy = false;
    fac = false;
    set_szp(a);
}

void I8080::cmp(uint8_t v) {
    uint8_t saved = a;
    sub(v, false);
    a = saved;
}

void I8080::alu(int op, uint8_t v) {
    switch (op) {
    case 0: add(v, false); break;
    case 1: add(v, fcy); break;
    case 2: sub(v, false); break;
    case 3: sub(v, fcy); break;
    case 4: ana(v); break;
    case 5: xra(v); break;
    case 6: ora(v); break;
    default: cmp(v); break;
    }
}

uint8_t I8080::inr(uint8_t v) {
    uint8_t r = uint8_t(v + 1);
    fac = (r & 0x0F) == 0;
    set_szp(r);
    return r;
}

uint8_t I8080::dcr(uint8_t v) {
    uint8_t r = uint8_t(v - 1);
    fac = (r & 0x0F) != 0x0F;
    set_szp(r);
    return r;
}

void I8080::dad(uint16_t v) {
    uint32_t r = uint32_t(hl()) + v;
    fcy = r > 0xFFFF;
    set_hl(uint16_t(r));
}

void I8080::daa() {
    bool carry = fcy;
    uint8_t correction = 0;
    uint8_t lsb = a & 0x0F;
    uint8_t msb = a >> 4;
    if (fac || lsb > 9) correction += 0x06;
    if (fcy || msb > 9 || (msb >= 9 && lsb > 9)) {
        correction += 0x60;
        carry = true;
    }
    add(correction, false);
    fcy = carry;
}

bool I8080::interrupt(uint8_t opcode) {
    if (!inte || ei_pending_) return false;
    inte = false;
    halted = false;
    extra_cycles_ = 0;
    execute(opcode);
    cycles += uint64_t(base_cycles(opcode) + extra_cycles_);
    return true;
}

int I8080::step() {
    ei_pending_ = false;
    if (halted) {
        cycles += 4;
        return 4;
    }
    uint8_t opcode = next_byte();
    extra_cycles_ = 0;
    execute(opcode);
    int used = base_cycles(opcode) + extra_cycles_;
    cycles += uint64_t(used);
    return used;
}

void I8080::execute(uint8_t op) {
    // MOV r, r' (0x40-0x7F) except HLT.
    if (op >= 0x40 && op <= 0x7F) {
        if (op == 0x76) {
            halted = true;
            return;
        }
        set_reg((op >> 3) & 7, get_reg(op & 7));
        return;
    }
    // ALU A, r (0x80-0xBF).
    if (op >= 0x80 && op <= 0xBF) {
        alu((op >> 3) & 7, get_reg(op & 7));
        return;
    }

    switch (op) {
    // NOP and undocumented NOPs (the 8085's own instructions there).
    case 0x00:
        break;
    case 0x08: case 0x10: case 0x18: case 0x20: case 0x28: case 0x30: case 0x38:
        if (i8085) execute_8085(op);
        break;

    // LXI rp, d16
    case 0x01: set_bc(next_word()); break;
    case 0x11: set_de(next_word()); break;
    case 0x21: set_hl(next_word()); break;
    case 0x31: sp = next_word(); break;

    // STAX / LDAX
    case 0x02: wb(bc(), a); break;
    case 0x12: wb(de(), a); break;
    case 0x0A: a = rb(bc()); break;
    case 0x1A: a = rb(de()); break;

    // INX / DCX
    case 0x03: set_bc(uint16_t(bc() + 1)); break;
    case 0x13: set_de(uint16_t(de() + 1)); break;
    case 0x23: set_hl(uint16_t(hl() + 1)); break;
    case 0x33: sp = uint16_t(sp + 1); break;
    case 0x0B: set_bc(uint16_t(bc() - 1)); break;
    case 0x1B: set_de(uint16_t(de() - 1)); break;
    case 0x2B: set_hl(uint16_t(hl() - 1)); break;
    case 0x3B: sp = uint16_t(sp - 1); break;

    // INR / DCR / MVI r
    case 0x04: case 0x0C: case 0x14: case 0x1C:
    case 0x24: case 0x2C: case 0x34: case 0x3C: {
        int r = (op >> 3) & 7;
        set_reg(r, inr(get_reg(r)));
        break;
    }
    case 0x05: case 0x0D: case 0x15: case 0x1D:
    case 0x25: case 0x2D: case 0x35: case 0x3D: {
        int r = (op >> 3) & 7;
        set_reg(r, dcr(get_reg(r)));
        break;
    }
    case 0x06: case 0x0E: case 0x16: case 0x1E:
    case 0x26: case 0x2E: case 0x36: case 0x3E:
        set_reg((op >> 3) & 7, next_byte());
        break;

    // Rotates
    case 0x07: fcy = a & 0x80; a = uint8_t(a << 1 | (fcy ? 1 : 0)); break;               // RLC
    case 0x0F: fcy = a & 0x01; a = uint8_t(a >> 1 | (fcy ? 0x80 : 0)); break;            // RRC
    case 0x17: { bool c0 = fcy; fcy = a & 0x80; a = uint8_t(a << 1 | (c0 ? 1 : 0)); break; }    // RAL
    case 0x1F: { bool c0 = fcy; fcy = a & 0x01; a = uint8_t(a >> 1 | (c0 ? 0x80 : 0)); break; } // RAR

    // DAD
    case 0x09: dad(bc()); break;
    case 0x19: dad(de()); break;
    case 0x29: dad(hl()); break;
    case 0x39: dad(sp); break;

    // Direct addressing
    case 0x22: ww(next_word(), hl()); break;      // SHLD
    case 0x2A: set_hl(rw(next_word())); break;    // LHLD
    case 0x32: wb(next_word(), a); break;         // STA
    case 0x3A: a = rb(next_word()); break;        // LDA

    case 0x27: daa(); break;
    case 0x2F: a = uint8_t(~a); break;            // CMA
    case 0x37: fcy = true; break;                 // STC
    case 0x3F: fcy = !fcy; break;                 // CMC

    // Conditional returns
    case 0xC0: case 0xC8: case 0xD0: case 0xD8:
    case 0xE0: case 0xE8: case 0xF0: case 0xF8:
        if (condition((op >> 3) & 7)) {
            pc = pop();
            extra_cycles_ = 6;
        }
        break;

    // POP / PUSH
    case 0xC1: set_bc(pop()); break;
    case 0xD1: set_de(pop()); break;
    case 0xE1: set_hl(pop()); break;
    case 0xF1: { uint16_t v = pop(); a = uint8_t(v >> 8); set_flags(uint8_t(v)); break; }
    case 0xC5: push(bc()); break;
    case 0xD5: push(de()); break;
    case 0xE5: push(hl()); break;
    case 0xF5: push(uint16_t(a << 8 | flags())); break;

    // Conditional jumps
    case 0xC2: case 0xCA: case 0xD2: case 0xDA:
    case 0xE2: case 0xEA: case 0xF2: case 0xFA: {
        uint16_t addr = next_word();
        if (condition((op >> 3) & 7)) {
            pc = addr;
            if (i8085) extra_cycles_ = 3;
        }
        break;
    }

    // JMP (0xCB is an undocumented alias; RSTV on the 8085)
    case 0xC3:
        pc = next_word();
        if (i8085) extra_cycles_ = 3; // 7 + 3 as a jump taken
        break;
    case 0xCB:
        if (i8085) { ++odd_ops; break; } // RSTV, V clear: not taken
        pc = next_word();
        break;

    // Conditional calls
    case 0xC4: case 0xCC: case 0xD4: case 0xDC:
    case 0xE4: case 0xEC: case 0xF4: case 0xFC: {
        uint16_t addr = next_word();
        if (condition((op >> 3) & 7)) {
            push(pc);
            pc = addr;
            extra_cycles_ = i8085 ? 9 : 6;
        }
        break;
    }

    // CALL (0xDD, 0xED, 0xFD are undocumented aliases; on the 8085 JNX5,
    // LHLX and JX5)
    case 0xDD: case 0xED: case 0xFD:
        if (i8085) {
            execute_8085(op);
            break;
        }
        [[fallthrough]];
    case 0xCD: {
        uint16_t addr = next_word();
        push(pc);
        pc = addr;
        if (i8085) extra_cycles_ = 9; // 9 + 9 as a call taken
        break;
    }

    // RET (0xD9 is an undocumented alias; SHLX on the 8085)
    case 0xD9:
        if (i8085) {
            execute_8085(op);
            break;
        }
        pc = pop();
        break;
    case 0xC9: pc = pop(); break;

    // Immediate ALU
    case 0xC6: case 0xCE: case 0xD6: case 0xDE:
    case 0xE6: case 0xEE: case 0xF6: case 0xFE:
        alu((op >> 3) & 7, next_byte());
        break;

    // RST n
    case 0xC7: case 0xCF: case 0xD7: case 0xDF:
    case 0xE7: case 0xEF: case 0xF7: case 0xFF:
        push(pc);
        pc = uint16_t(op & 0x38);
        break;

    case 0xD3: { uint8_t port = next_byte(); bus_.out(port, a); break; } // OUT
    case 0xDB: { uint8_t port = next_byte(); a = bus_.in(port); break; } // IN

    case 0xE3: { uint16_t v = rw(sp); ww(sp, hl()); set_hl(v); break; } // XTHL
    case 0xE9: pc = hl(); break;                                        // PCHL
    case 0xEB: { uint16_t v = de(); set_de(hl()); set_hl(v); break; }   // XCHG
    case 0xF9: sp = hl(); break;                                        // SPHL

    case 0xF3: inte = false; break;                                     // DI
    case 0xFB: inte = true; ei_pending_ = true; break;                  // EI

    default: break;
    }
}

// The 8085's instructions where the 8080 has undocumented aliases (MAME's
// i8085.cpp).
void I8080::execute_8085(uint8_t op) {
    switch (op) {
    case 0x08: { // DSUB: HL -= BC
        const int lo = int(l) - int(c);
        const int hi = int(h) - int(b) - (lo < 0 ? 1 : 0);
        fac = ((h ^ uint8_t(hi) ^ b) & 0x10) != 0;
        fcy = hi < 0;
        l = uint8_t(lo);
        h = uint8_t(hi);
        fs = h & 0x80;
        fz = (h | l) == 0;
        break;
    }
    case 0x10: // ARHL: HL arithmetic shift right
        fcy = l & 1;
        set_hl(uint16_t((hl() & 0x8000) | (hl() >> 1)));
        break;
    case 0x18: { // RDEL: DE rotated left through the carry
        const bool c0 = fcy;
        fcy = d & 0x80;
        set_de(uint16_t(de() << 1 | (c0 ? 1 : 0)));
        break;
    }
    case 0x20: a = uint8_t((im & 0xF7) | (inte ? 0x08 : 0)); break; // RIM
    case 0x30: // SIM
        if (a & 0x08) im = uint8_t((im & ~0x37) | (a & 0x07));
        if (a & 0x10) im = uint8_t(im & ~0x40);
        break;
    case 0x28: set_de(uint16_t(hl() + next_byte())); break; // LDHI
    case 0x38: set_de(uint16_t(sp + next_byte())); break;   // LDSI
    case 0xD9: ww(de(), hl()); break;                       // SHLX
    case 0xED: set_hl(rw(de())); break;                     // LHLX
    case 0xDD: // JNX5 (K clear: taken)
        ++odd_ops;
        pc = next_word();
        extra_cycles_ = 3;
        break;
    case 0xFD: // JX5 (K clear: not taken)
        ++odd_ops;
        next_word();
        break;
    default: break;
    }
}

} // namespace ae
