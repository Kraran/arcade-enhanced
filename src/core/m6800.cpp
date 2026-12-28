// Motorola 6800 CPU core. See m6800.h.
#include "core/m6800.h"

#include <utility>

namespace ae {

namespace {

constexpr uint16_t kIrq = 0xFFF8, kSwi = 0xFFFA, kNmi = 0xFFFC, kReset = 0xFFFE;

// What is not an instruction is given 4 cycles, as MAME does.
constexpr uint8_t kCycles[256] = {
    /*0*/ 4, 2, 4, 4, 4, 4, 2, 2, 4, 4, 2, 2, 2, 2, 2, 2,
    /*1*/ 2, 2, 4, 4, 4, 4, 2, 2, 4, 2, 4, 2, 4, 4, 4, 4,
    /*2*/ 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    /*3*/ 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 4, 10, 4, 4, 9, 12,
    /*4*/ 2, 4, 4, 2, 2, 4, 2, 2, 2, 2, 2, 4, 2, 2, 4, 2,
    /*5*/ 2, 4, 4, 2, 2, 4, 2, 2, 2, 2, 2, 4, 2, 2, 4, 2,
    /*6*/ 7, 4, 4, 7, 7, 4, 7, 7, 7, 7, 7, 4, 7, 7, 4, 7,
    /*7*/ 6, 4, 4, 6, 6, 4, 6, 6, 6, 6, 6, 4, 6, 6, 3, 6,
    /*8*/ 2, 2, 2, 4, 2, 2, 2, 3, 2, 2, 2, 2, 3, 8, 3, 4,
    /*9*/ 3, 3, 3, 4, 3, 3, 3, 4, 3, 3, 3, 3, 4, 6, 4, 5,
    /*A*/ 5, 5, 5, 4, 5, 5, 5, 6, 5, 5, 5, 5, 6, 8, 6, 7,
    /*B*/ 4, 4, 4, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 9, 5, 6,
    /*C*/ 2, 2, 2, 4, 2, 2, 2, 3, 2, 2, 2, 2, 4, 4, 3, 4,
    /*D*/ 3, 3, 3, 4, 3, 3, 3, 4, 3, 3, 3, 3, 4, 4, 4, 5,
    /*E*/ 5, 5, 5, 4, 5, 5, 5, 6, 5, 5, 5, 5, 4, 4, 6, 7,
    /*F*/ 4, 4, 4, 4, 4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 5, 6,
};

} // namespace

M6800::M6800(Bus bus) : bus_(std::move(bus)) {}

void M6800::reset() {
    a = b = 0;
    x = s = 0;
    cc = uint8_t(0xC0 | IF);
    irq_ = nmi_ = waiting_ = hold_ = false;
    pc = rw(kReset);
}

uint16_t M6800::address(int mode) {
    if (mode == 1) return fetch();
    if (mode == 2) return uint16_t(x + fetch());
    return fetch16();
}

uint8_t M6800::add(uint8_t l, uint8_t r, int carry) {
    const int t = l + r + carry;
    const uint8_t v = uint8_t(t);
    nz(v);
    flag(VF, (l ^ v) & (r ^ v) & 0x80);
    flag(CF, t > 0xFF);
    flag(HF, (l ^ r ^ v) & 0x10);
    return v;
}

uint8_t M6800::sub(uint8_t l, uint8_t r, int carry) {
    const int t = l - r - carry;
    const uint8_t v = uint8_t(t);
    nz(v);
    flag(VF, (l ^ r) & (l ^ v) & 0x80);
    flag(CF, t < 0);
    return v;
}

uint8_t M6800::modify(int op, uint8_t v) {
    uint8_t r = v;
    bool carry = false;
    switch (op) {
    case 0x0: return sub(0, v, 0); // NEG
    case 0x3:                      // COM
        r = uint8_t(~v);
        nz(r);
        cc |= CF;
        return r;
    case 0x4: r = uint8_t(v >> 1); carry = v & 1; break;                            // LSR
    case 0x6: r = uint8_t(v >> 1 | (cc & CF ? 0x80 : 0)); carry = v & 1; break;     // ROR
    case 0x7: r = uint8_t(v >> 1 | (v & 0x80)); carry = v & 1; break;               // ASR
    case 0x8: r = uint8_t(v << 1); carry = v & 0x80; break;                         // ASL
    case 0x9: r = uint8_t(v << 1 | (cc & CF ? 1 : 0)); carry = v & 0x80; break;     // ROL
    case 0xA:                                                                       // DEC
        nz(uint8_t(v - 1));
        flag(VF, v == 0x80);
        return uint8_t(v - 1);
    case 0xC: // INC
        nz(uint8_t(v + 1));
        flag(VF, v == 0x7F);
        return uint8_t(v + 1);
    case 0xD: // TST
        nz(v);
        flag(CF, false);
        return v;
    case 0xF: // CLR
        nz(0);
        flag(CF, false);
        return 0;
    default: return v; // not an instruction
    }
    // The shifts: V = N xor C.
    nz(r);
    flag(CF, carry);
    flag(VF, bool(r & 0x80) != carry);
    return r;
}

// 40-4F A, 50-5F B, 60-6F indexed, 70-7F extended.
void M6800::one_operand(uint8_t op) {
    const int what = op & 0x0F, where = op >> 4;
    const bool none = what == 1 || what == 2 || what == 5 || what == 0xB; // not an instruction
    if (where < 6) {
        uint8_t& r = where == 4 ? a : b;
        if (!none && what != 0xE) r = modify(what, r);
        return;
    }
    const uint16_t at = address(where - 4);
    if (none) return;
    if (what == 0xE) {
        pc = at;
        return;
    }
    const uint8_t v = modify(what, what == 0xF ? uint8_t(0) : rb(at));
    if (what != 0xD) wb(at, v);
}

// 80-FF: A, S in the lower half, B, X in the upper one.
void M6800::two_operands(uint8_t op) {
    const bool upper = op & 0x40;
    const int mode = op >> 4 & 3, what = op & 0x0F;
    uint8_t& r = upper ? b : a;
    if (what >= 0xC) {
        if (what == 0xD) {
            if (upper) { // not an instruction
                if (mode == 0 || mode == 3) ++pc;
                ++pc;
                return;
            }
            if (mode == 0) { // BSR
                const int8_t n = int8_t(fetch());
                push16(pc);
                pc = uint16_t(pc + n);
            } else { // JSR (the direct form is not an instruction of the 6800)
                const uint16_t at = address(mode);
                push16(pc);
                pc = at;
            }
            return;
        }
        if (what == 0xC && upper) { // not an instruction
            if (mode == 0 || mode == 3) ++pc;
            ++pc;
            return;
        }
        uint16_t& w = upper ? x : s;
        if (what == 0xF) { // STS, STX
            const uint16_t at = mode ? address(mode) : pc;
            if (!mode) pc = uint16_t(pc + 2);
            nz16(w);
            wb(at, uint8_t(w >> 8));
            wb(uint16_t(at + 1), uint8_t(w));
            return;
        }
        const uint16_t v = mode ? rw(address(mode)) : fetch16();
        if (what == 0xE) { // LDS, LDX
            w = v;
            nz16(v);
            return;
        }
        // CPX: N and V from the high bytes alone, C left as it was.
        const uint8_t keep = cc & CF;
        sub(uint8_t(x >> 8), uint8_t(v >> 8), 0);
        flag(ZF, x == v);
        flag(CF, keep);
        return;
    }
    if (what == 0x7) { // STA
        const uint16_t at = mode ? address(mode) : pc++;
        nz(r);
        wb(at, r);
        return;
    }
    const uint8_t v = mode ? rb(address(mode)) : fetch();
    switch (what) {
    case 0x0: r = sub(r, v, 0); break;
    case 0x1: sub(r, v, 0); break;
    case 0x2: r = sub(r, v, cc & CF); break;
    case 0x4: r &= v; nz(r); break;
    case 0x5: nz(uint8_t(r & v)); break;
    case 0x6: r = v; nz(r); break;
    case 0x8: r ^= v; nz(r); break;
    case 0x9: r = add(r, v, cc & CF); break;
    case 0xA: r |= v; nz(r); break;
    case 0xB: r = add(r, v, 0); break;
    default: break; // not an instruction
    }
}

void M6800::push_all() {
    push16(pc);
    push16(x);
    push(a);
    push(b);
    push(cc);
}

// 00-3F.
void M6800::misc(uint8_t op) {
    if ((op & 0xF0) == 0x20) {
        const int8_t n = int8_t(fetch());
        const bool c = cc & CF, z = cc & ZF, v = cc & VF, neg = cc & NF;
        bool r = true;
        switch (op >> 1 & 7) {
        case 0: r = true; break;
        case 1: r = !(c || z); break;
        case 2: r = !c; break;
        case 3: r = !z; break;
        case 4: r = !v; break;
        case 5: r = !neg; break;
        case 6: r = neg == v; break;
        case 7: r = !z && neg == v; break;
        }
        if (r != bool(op & 1)) pc = uint16_t(pc + n);
        return;
    }
    switch (op) {
    case 0x06: cc = uint8_t(a | 0xC0); hold_ = true; break; // TAP
    case 0x07: a = uint8_t(cc | 0xC0); break;               // TPA
    case 0x08: ++x; flag(ZF, x == 0); break;
    case 0x09: --x; flag(ZF, x == 0); break;
    case 0x0A: flag(VF, false); break;
    case 0x0B: flag(VF, true); break;
    case 0x0C: flag(CF, false); break;
    case 0x0D: flag(CF, true); break;
    case 0x0E: hold_ = cc & IF; flag(IF, false); break; // CLI
    case 0x0F: flag(IF, true); break;
    case 0x10: a = sub(a, b, 0); break;
    case 0x11: sub(a, b, 0); break;
    case 0x16: b = a; nz(b); break;
    case 0x17: a = b; nz(a); break;
    case 0x19: { // DAA
        const uint8_t hi = a & 0xF0, lo = a & 0x0F;
        int fix = 0;
        if (lo > 0x09 || (cc & HF)) fix |= 0x06;
        if ((hi > 0x80 && lo > 0x09) || hi > 0x90 || (cc & CF)) fix |= 0x60;
        const int t = a + fix;
        a = uint8_t(t);
        nz(a);
        if (t > 0xFF) cc |= CF;
        break;
    }
    case 0x1B: a = add(a, b, 0); break;
    case 0x30: x = uint16_t(s + 1); break;
    case 0x31: ++s; break;
    case 0x32: a = pull(); break;
    case 0x33: b = pull(); break;
    case 0x34: --s; break;
    case 0x35: s = uint16_t(x - 1); break;
    case 0x36: push(a); break;
    case 0x37: push(b); break;
    case 0x39: pc = pull16(); break;
    case 0x3B: // RTI
        cc = uint8_t(pull() | 0xC0);
        b = pull();
        a = pull();
        x = pull16();
        pc = pull16();
        break;
    case 0x3E: push_all(); waiting_ = true; break;
    case 0x3F:
        push_all();
        flag(IF, true);
        pc = rw(kSwi);
        break;
    default: break; // NOP, and what is not an instruction
    }
}

int M6800::step() {
    int n = 1;
    const bool held = std::exchange(hold_, false);
    if (!held && (nmi_ || (irq_ && !(cc & IF)))) {
        n = 12;
        if (waiting_) n = 4; // everything is on the stack already
        else push_all();
        waiting_ = false;
        flag(IF, true);
        pc = rw(nmi_ ? kNmi : kIrq);
        nmi_ = false;
    } else if (!waiting_) {
        const uint8_t op = fetch();
        n = kCycles[op];
        if (op >= 0x80) two_operands(op);
        else if (op >= 0x40) one_operand(op);
        else misc(op);
    }
    cycles += uint64_t(n);
    return n;
}

void M6800::save(std::vector<uint8_t>& out) const {
    const uint8_t regs[kStateSize] = {
        a, b, cc, uint8_t(x), uint8_t(x >> 8), uint8_t(s), uint8_t(s >> 8), uint8_t(pc), uint8_t(pc >> 8),
        uint8_t(int(irq_) | nmi_ << 1 | waiting_ << 2 | hold_ << 3), 0,
        uint8_t(cycles), uint8_t(cycles >> 8), uint8_t(cycles >> 16), uint8_t(cycles >> 24),
        uint8_t(cycles >> 32), uint8_t(cycles >> 40), uint8_t(cycles >> 48),
    };
    out.insert(out.end(), regs, regs + kStateSize);
}

bool M6800::load(const uint8_t* p, size_t size) {
    if (size < kStateSize || p[9] > 15) return false;
    a = p[0]; b = p[1]; cc = uint8_t(p[2] | 0xC0);
    x = uint16_t(p[3] | p[4] << 8);
    s = uint16_t(p[5] | p[6] << 8);
    pc = uint16_t(p[7] | p[8] << 8);
    irq_ = p[9] & 1;
    nmi_ = p[9] & 2;
    waiting_ = p[9] & 4;
    hold_ = p[9] & 8;
    cycles = 0;
    for (int i = 6; i >= 0; --i) cycles = cycles << 8 | p[11 + i];
    return true;
}

} // namespace ae
