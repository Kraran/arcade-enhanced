// MOS 6502 CPU core (NMOS). See m6502.h.
#include "core/m6502.h"

namespace ae {

namespace {

enum Mode : uint8_t { IMP, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL };

// Addressing mode of every opcode (the undocumented ones included, so that
// they skip the right number of bytes).
constexpr Mode kMode[256] = {
    /*0*/ IMP, IZX, IMP, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*1*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPX, ZPX, IMP, ABY, IMP, ABY, ABX, ABX, ABX, ABX,
    /*2*/ ABS, IZX, IMP, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*3*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPX, ZPX, IMP, ABY, IMP, ABY, ABX, ABX, ABX, ABX,
    /*4*/ IMP, IZX, IMP, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*5*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPX, ZPX, IMP, ABY, IMP, ABY, ABX, ABX, ABX, ABX,
    /*6*/ IMP, IZX, IMP, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, IND, ABS, ABS, ABS,
    /*7*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPX, ZPX, IMP, ABY, IMP, ABY, ABX, ABX, ABX, ABX,
    /*8*/ IMM, IZX, IMM, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*9*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPY, ZPY, IMP, ABY, IMP, ABY, ABX, ABX, ABY, ABY,
    /*A*/ IMM, IZX, IMM, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*B*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPY, ZPY, IMP, ABY, IMP, ABY, ABX, ABX, ABY, ABY,
    /*C*/ IMM, IZX, IMM, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*D*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPX, ZPX, IMP, ABY, IMP, ABY, ABX, ABX, ABX, ABX,
    /*E*/ IMM, IZX, IMM, IZX, ZP,  ZP,  ZP,  ZP,  IMP, IMM, IMP, IMM, ABS, ABS, ABS, ABS,
    /*F*/ REL, IZY, IMP, IZY, ZPX, ZPX, ZPX, ZPX, IMP, ABY, IMP, ABY, ABX, ABX, ABX, ABX,
};

// Base cycles (NMOS). Reads through abs,X / abs,Y / (zp),Y take one more
// cycle when the index crosses a page; taken branches one more, two when
// they land on another page.
constexpr uint8_t kCycles[256] = {
    /*0*/ 7, 6, 2, 8, 3, 3, 5, 5, 3, 2, 2, 2, 4, 4, 6, 6,
    /*1*/ 2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    /*2*/ 6, 6, 2, 8, 3, 3, 5, 5, 4, 2, 2, 2, 4, 4, 6, 6,
    /*3*/ 2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    /*4*/ 6, 6, 2, 8, 3, 3, 5, 5, 3, 2, 2, 2, 3, 4, 6, 6,
    /*5*/ 2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    /*6*/ 6, 6, 2, 8, 3, 3, 5, 5, 4, 2, 2, 2, 5, 4, 6, 6,
    /*7*/ 2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    /*8*/ 2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4,
    /*9*/ 2, 6, 2, 6, 4, 4, 4, 4, 2, 5, 2, 5, 5, 5, 5, 5,
    /*A*/ 2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4,
    /*B*/ 2, 5, 2, 5, 4, 4, 4, 4, 2, 4, 2, 4, 4, 4, 4, 4,
    /*C*/ 2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6,
    /*D*/ 2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
    /*E*/ 2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6,
    /*F*/ 2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
};

inline bool crosses(uint16_t base, uint16_t addr) { return (base ^ addr) & 0xFF00; }

} // namespace

M6502::M6502(Bus bus) : bus_(std::move(bus)) {}

void M6502::reset() {
    a = x = y = 0;
    s = 0xFD;
    p = uint8_t(UF | IF);
    nmi_pending_ = false;
    pc = rw(0xFFFC);
    cycles += 7;
}

uint16_t M6502::ea_abs_idx(uint8_t idx, bool penalty) {
    const uint16_t base = fetch16();
    const uint16_t addr = uint16_t(base + idx);
    if (penalty && crosses(base, addr)) ++extra_;
    return addr;
}

uint16_t M6502::ea_ind_y(bool penalty) {
    const uint16_t base = rw_zp(fetch());
    const uint16_t addr = uint16_t(base + y);
    if (penalty && crosses(base, addr)) ++extra_;
    return addr;
}

void M6502::interrupt(uint16_t vector, bool brk) {
    push(uint8_t(pc >> 8));
    push(uint8_t(pc));
    push(uint8_t((p | UF) & ~BF) | (brk ? BF : 0));
    p |= IF;
    pc = rw(vector);
}

void M6502::branch(bool take) {
    const int8_t off = int8_t(fetch());
    if (!take) return;
    const uint16_t target = uint16_t(pc + off);
    extra_ += crosses(pc, target) ? 2 : 1;
    pc = target;
}

void M6502::adc(uint8_t v) {
    const int c = p & CF;
    if (p & DF) {
        // NMOS decimal mode, flags as the chip computes them (Z from the
        // binary sum, N and V from the intermediate high digit).
        p &= uint8_t(~(NF | VF | ZF | CF));
        uint8_t al = uint8_t((a & 15) + (v & 15) + c);
        if (al > 9) al = uint8_t(al + 6);
        uint8_t ah = uint8_t((a >> 4) + (v >> 4) + (al > 15));
        if (uint8_t(a + v + c) == 0)
            p |= ZF;
        else if (ah & 8)
            p |= NF;
        if (~(a ^ v) & (a ^ (ah << 4)) & 0x80) p |= VF;
        if (ah > 9) ah = uint8_t(ah + 6);
        if (ah > 15) p |= CF;
        a = uint8_t(ah << 4 | (al & 15));
        return;
    }
    const unsigned sum = unsigned(a) + v + unsigned(c);
    flag(VF, ~(a ^ v) & (a ^ sum) & 0x80);
    flag(CF, sum > 0xFF);
    a = uint8_t(sum);
    nz(a);
}

void M6502::sbc(uint8_t v) {
    const int borrow = (p & CF) ? 0 : 1;
    const unsigned diff = unsigned(a) - v - unsigned(borrow);
    if (p & DF) {
        p &= uint8_t(~(NF | VF | ZF | CF));
        uint8_t al = uint8_t((a & 15) - (v & 15) - borrow);
        if (int8_t(al) < 0) al = uint8_t(al - 6);
        uint8_t ah = uint8_t((a >> 4) - (v >> 4) - (int8_t(al) < 0));
        if (uint8_t(diff) == 0)
            p |= ZF;
        else if (diff & 0x80)
            p |= NF;
        if ((a ^ v) & (a ^ diff) & 0x80) p |= VF;
        if (!(diff & 0xFF00)) p |= CF;
        if (int8_t(ah) < 0) ah = uint8_t(ah - 6);
        a = uint8_t(ah << 4 | (al & 15));
        return;
    }
    flag(VF, (a ^ v) & (a ^ diff) & 0x80);
    flag(CF, !(diff & 0xFF00));
    a = uint8_t(diff);
    nz(a);
}

void M6502::cmp(uint8_t reg, uint8_t v) {
    flag(CF, reg >= v);
    nz(uint8_t(reg - v));
}

uint8_t M6502::asl(uint8_t v) {
    flag(CF, v & 0x80);
    v = uint8_t(v << 1);
    nz(v);
    return v;
}

uint8_t M6502::lsr(uint8_t v) {
    flag(CF, v & 1);
    v = uint8_t(v >> 1);
    nz(v);
    return v;
}

uint8_t M6502::rol(uint8_t v) {
    const int c = p & CF;
    flag(CF, v & 0x80);
    v = uint8_t(v << 1 | c);
    nz(v);
    return v;
}

uint8_t M6502::ror(uint8_t v) {
    const int c = p & CF;
    flag(CF, v & 1);
    v = uint8_t(v >> 1 | c << 7);
    nz(v);
    return v;
}

int M6502::step() {
    if (nmi_pending_) {
        nmi_pending_ = false;
        interrupt(0xFFFA, false);
        cycles += 7;
        return 7;
    }
    if (irq_line_ && !(p & IF)) {
        interrupt(0xFFFE, false);
        cycles += 7;
        return 7;
    }

    const uint8_t op = fetch();
    const Mode mode = kMode[op];
    const int base_cycles = kCycles[op];
    extra_ = 0;

    // Effective address. Reads take the page-crossing cycle (their base
    // count is 4 for abs,X / abs,Y and 5 for (zp),Y); stores and
    // read-modify-write instructions always take the long path.
    uint16_t ea = 0;
    switch (mode) {
    case IMP: case REL: break;
    case IMM: ea = pc++; break;
    case ZP: ea = fetch(); break;
    case ZPX: ea = uint8_t(fetch() + x); break;
    case ZPY: ea = uint8_t(fetch() + y); break;
    case ABS: ea = fetch16(); break;
    case ABX: ea = ea_abs_idx(x, base_cycles == 4); break;
    case ABY: ea = ea_abs_idx(y, base_cycles == 4); break;
    case IND: {
        // JMP (xxFF) reads its high byte from xx00 on the NMOS chip.
        const uint16_t ptr = fetch16();
        ea = uint16_t(rb(ptr) | rb(uint16_t((ptr & 0xFF00) | uint8_t(ptr + 1))) << 8);
        break;
    }
    case IZX: ea = rw_zp(uint8_t(fetch() + x)); break;
    case IZY: ea = ea_ind_y(base_cycles == 5); break;
    }

    switch (op) {
    // Loads and stores.
    case 0xA9: case 0xA5: case 0xB5: case 0xAD: case 0xBD: case 0xB9: case 0xA1: case 0xB1:
        a = rb(ea); nz(a); break;
    case 0xA2: case 0xA6: case 0xB6: case 0xAE: case 0xBE:
        x = rb(ea); nz(x); break;
    case 0xA0: case 0xA4: case 0xB4: case 0xAC: case 0xBC:
        y = rb(ea); nz(y); break;
    case 0x85: case 0x95: case 0x8D: case 0x9D: case 0x99: case 0x81: case 0x91:
        wb(ea, a); break;
    case 0x86: case 0x96: case 0x8E: wb(ea, x); break;
    case 0x84: case 0x94: case 0x8C: wb(ea, y); break;

    // Transfers.
    case 0xAA: x = a; nz(x); break;
    case 0xA8: y = a; nz(y); break;
    case 0x8A: a = x; nz(a); break;
    case 0x98: a = y; nz(a); break;
    case 0xBA: x = s; nz(x); break;
    case 0x9A: s = x; break;

    // Stack.
    case 0x48: push(a); break;
    case 0x08: push(uint8_t(p | BF | UF)); break;
    case 0x68: a = pull(); nz(a); break;
    case 0x28: p = uint8_t((pull() & ~BF) | UF); break;

    // Logic and arithmetic.
    case 0x09: case 0x05: case 0x15: case 0x0D: case 0x1D: case 0x19: case 0x01: case 0x11:
        a |= rb(ea); nz(a); break;
    case 0x29: case 0x25: case 0x35: case 0x2D: case 0x3D: case 0x39: case 0x21: case 0x31:
        a &= rb(ea); nz(a); break;
    case 0x49: case 0x45: case 0x55: case 0x4D: case 0x5D: case 0x59: case 0x41: case 0x51:
        a ^= rb(ea); nz(a); break;
    case 0x69: case 0x65: case 0x75: case 0x6D: case 0x7D: case 0x79: case 0x61: case 0x71:
        adc(rb(ea)); break;
    case 0xE9: case 0xE5: case 0xF5: case 0xED: case 0xFD: case 0xF9: case 0xE1: case 0xF1:
        sbc(rb(ea)); break;
    case 0xC9: case 0xC5: case 0xD5: case 0xCD: case 0xDD: case 0xD9: case 0xC1: case 0xD1:
        cmp(a, rb(ea)); break;
    case 0xE0: case 0xE4: case 0xEC: cmp(x, rb(ea)); break;
    case 0xC0: case 0xC4: case 0xCC: cmp(y, rb(ea)); break;
    case 0x24: case 0x2C: {
        const uint8_t v = rb(ea);
        p = uint8_t((p & ~(NF | VF | ZF)) | (v & (NF | VF)) | ((a & v) ? 0 : ZF));
        break;
    }

    // Increments and decrements.
    case 0xE6: case 0xF6: case 0xEE: case 0xFE: {
        const uint8_t v = uint8_t(rb(ea) + 1);
        wb(ea, v); nz(v); break;
    }
    case 0xC6: case 0xD6: case 0xCE: case 0xDE: {
        const uint8_t v = uint8_t(rb(ea) - 1);
        wb(ea, v); nz(v); break;
    }
    case 0xE8: ++x; nz(x); break;
    case 0xC8: ++y; nz(y); break;
    case 0xCA: --x; nz(x); break;
    case 0x88: --y; nz(y); break;

    // Shifts.
    case 0x0A: a = asl(a); break;
    case 0x4A: a = lsr(a); break;
    case 0x2A: a = rol(a); break;
    case 0x6A: a = ror(a); break;
    case 0x06: case 0x16: case 0x0E: case 0x1E: wb(ea, asl(rb(ea))); break;
    case 0x46: case 0x56: case 0x4E: case 0x5E: wb(ea, lsr(rb(ea))); break;
    case 0x26: case 0x36: case 0x2E: case 0x3E: wb(ea, rol(rb(ea))); break;
    case 0x66: case 0x76: case 0x6E: case 0x7E: wb(ea, ror(rb(ea))); break;

    // Jumps and calls.
    case 0x4C: case 0x6C: pc = ea; break;
    case 0x20: {
        const uint16_t ret = uint16_t(pc - 1);
        push(uint8_t(ret >> 8));
        push(uint8_t(ret));
        pc = ea;
        break;
    }
    case 0x60: {
        const uint8_t lo = pull();
        pc = uint16_t((lo | pull() << 8) + 1);
        break;
    }
    case 0x40: {
        p = uint8_t((pull() & ~BF) | UF);
        const uint8_t lo = pull();
        pc = uint16_t(lo | pull() << 8);
        break;
    }
    case 0x00:
        ++pc; // BRK skips a padding byte
        interrupt(0xFFFE, true);
        break;

    // Branches.
    case 0x10: branch(!(p & NF)); break;
    case 0x30: branch(p & NF); break;
    case 0x50: branch(!(p & VF)); break;
    case 0x70: branch(p & VF); break;
    case 0x90: branch(!(p & CF)); break;
    case 0xB0: branch(p & CF); break;
    case 0xD0: branch(!(p & ZF)); break;
    case 0xF0: branch(p & ZF); break;

    // Flags.
    case 0x18: p &= uint8_t(~CF); break;
    case 0x38: p |= CF; break;
    case 0x58: p &= uint8_t(~IF); break;
    case 0x78: p |= IF; break;
    case 0xB8: p &= uint8_t(~VF); break;
    case 0xD8: p &= uint8_t(~DF); break;
    case 0xF8: p |= DF; break;

    case 0xEA: break; // NOP

    default:
        // Undocumented opcode: its operand bytes were skipped above; the
        // Atari games never use them.
        if (mode == REL) ++pc;
        break;
    }

    const int n = base_cycles + extra_;
    cycles += uint64_t(n);
    return n;
}

void M6502::save(std::vector<uint8_t>& out) const {
    const uint8_t regs[kStateSize] = {
        a, x, y, s, p,
        uint8_t(pc), uint8_t(pc >> 8),
        uint8_t(nmi_pending_), uint8_t(irq_line_),
        uint8_t(cycles), uint8_t(cycles >> 8), uint8_t(cycles >> 16), uint8_t(cycles >> 24),
        uint8_t(cycles >> 32), uint8_t(cycles >> 40), uint8_t(cycles >> 48),
    };
    out.insert(out.end(), regs, regs + kStateSize);
}

bool M6502::load(const uint8_t* d, size_t size) {
    if (size < kStateSize) return false;
    a = d[0]; x = d[1]; y = d[2]; s = d[3]; p = uint8_t(d[4] | UF);
    pc = uint16_t(d[5] | d[6] << 8);
    nmi_pending_ = d[7] != 0;
    irq_line_ = d[8] != 0;
    cycles = 0;
    for (int i = 6; i >= 0; --i) cycles = cycles << 8 | d[9 + i];
    return true;
}

} // namespace ae
