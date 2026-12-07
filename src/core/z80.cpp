#include "z80.h"

#include <array>
#include <cstring>

namespace ae {

namespace {

// Sign, zero and the two undocumented bits of a result.
constexpr std::array<uint8_t, 256> make_sz53() {
    std::array<uint8_t, 256> t{};
    for (int v = 0; v < 256; ++v) t[size_t(v)] = uint8_t((v & (Z80::SF | Z80::YF | Z80::XF)) | (v == 0 ? Z80::ZF : 0));
    return t;
}
constexpr std::array<uint8_t, 256> make_parity() {
    std::array<uint8_t, 256> t{};
    for (int v = 0; v < 256; ++v) {
        int bits = 0;
        for (int k = 0; k < 8; ++k) bits += (v >> k) & 1;
        t[size_t(v)] = (bits & 1) ? 0 : Z80::PF;
    }
    return t;
}
constexpr auto kSZ53 = make_sz53();
constexpr auto kParity = make_parity();
inline uint8_t sz53p(uint8_t v) { return uint8_t(kSZ53[v] | kParity[v]); }

// T-states of the unprefixed opcodes (conditional jumps, calls and returns
// add the taken cost themselves).
constexpr uint8_t kCycles[256] = {
    4, 10, 7, 6, 4, 4, 7, 4, 4, 11, 7, 6, 4, 4, 7, 4,      //
    8, 10, 7, 6, 4, 4, 7, 4, 12, 11, 7, 6, 4, 4, 7, 4,     //
    7, 10, 16, 6, 4, 4, 7, 4, 7, 11, 16, 6, 4, 4, 7, 4,    //
    7, 10, 13, 6, 11, 11, 10, 4, 7, 11, 13, 6, 4, 4, 7, 4, //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    7, 7, 7, 7, 7, 7, 4, 7, 4, 4, 4, 4, 4, 4, 7, 4,        //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,        //
    5, 10, 10, 10, 10, 11, 7, 11, 5, 10, 10, 0, 10, 17, 7, 11, //
    5, 10, 10, 11, 10, 11, 7, 11, 5, 4, 10, 11, 10, 0, 7, 11,  //
    5, 10, 10, 19, 10, 11, 7, 11, 5, 4, 10, 4, 10, 0, 7, 11,   //
    5, 10, 10, 4, 10, 11, 7, 11, 5, 6, 10, 4, 10, 0, 7, 11,    //
};

// Opcodes that read or write (HL), so (IX+d) under a DD / FD prefix.
bool uses_hl_memory(uint8_t op) {
    if (op == 0x34 || op == 0x35 || op == 0x36) return true;
    if (op >= 0x40 && op < 0x80 && op != 0x76) return (op & 7) == 6 || ((op >> 3) & 7) == 6;
    if (op >= 0x80 && op < 0xC0) return (op & 7) == 6;
    return false;
}

} // namespace

Z80::Z80(Bus bus) : bus_(std::move(bus)) {}

void Z80::reset() {
    pc = 0;
    i = r = 0;
    iff1 = iff2 = false;
    im = 0;
    halted = false;
    ei_delay = false;
    sp = 0xFFFF;
    a = f = 0xFF;
    wz = 0;
}

// ------------------------------------------------------------ registers

uint8_t Z80::reg(int code, int prefix) {
    switch (code) {
    case 0: return b;
    case 1: return c;
    case 2: return d;
    case 3: return e;
    case 4: return prefix ? uint8_t(index(prefix) >> 8) : h;
    case 5: return prefix ? uint8_t(index(prefix)) : l;
    case 7: return a;
    default: return 0;
    }
}

void Z80::set_reg(int code, int prefix, uint8_t v) {
    switch (code) {
    case 0: b = v; break;
    case 1: c = v; break;
    case 2: d = v; break;
    case 3: e = v; break;
    case 4: if (prefix) index(prefix) = uint16_t((index(prefix) & 0x00FF) | v << 8); else h = v; break;
    case 5: if (prefix) index(prefix) = uint16_t((index(prefix) & 0xFF00) | v); else l = v; break;
    case 7: a = v; break;
    default: break;
    }
}

uint16_t Z80::rp(int code, int prefix) {
    switch (code) {
    case 0: return bc();
    case 1: return de();
    case 2: return prefix ? index(prefix) : hl();
    default: return sp;
    }
}

void Z80::set_rp(int code, int prefix, uint16_t v) {
    switch (code) {
    case 0: set_bc(v); break;
    case 1: set_de(v); break;
    case 2: if (prefix) index(prefix) = v; else set_hl(v); break;
    default: sp = v; break;
    }
}

bool Z80::cond(int code) const {
    switch (code) {
    case 0: return !(f & ZF);
    case 1: return f & ZF;
    case 2: return !(f & CF);
    case 3: return f & CF;
    case 4: return !(f & PF);
    case 5: return f & PF;
    case 6: return !(f & SF);
    default: return f & SF;
    }
}

// ------------------------------------------------------------ arithmetic

void Z80::add8(uint8_t v, int carry) {
    const int res = a + v + carry;
    const uint8_t r8 = uint8_t(res);
    f = uint8_t(kSZ53[r8] | ((a ^ v ^ res) & HF) | (res > 0xFF ? CF : 0) |
                (((a ^ ~v) & (a ^ res) & 0x80) ? PF : 0));
    a = r8;
}

void Z80::sub8(uint8_t v, int carry) {
    const int res = a - v - carry;
    const uint8_t r8 = uint8_t(res);
    f = uint8_t(kSZ53[r8] | NF | ((a ^ v ^ res) & HF) | (res < 0 ? CF : 0) | (((a ^ v) & (a ^ res) & 0x80) ? PF : 0));
    a = r8;
}

void Z80::cp8(uint8_t v) {
    const int res = a - v;
    const uint8_t r8 = uint8_t(res);
    f = uint8_t((kSZ53[r8] & (SF | ZF)) | (v & (YF | XF)) | NF | ((a ^ v ^ res) & HF) | (res < 0 ? CF : 0) |
                (((a ^ v) & (a ^ res) & 0x80) ? PF : 0));
}

void Z80::and8(uint8_t v) { a &= v; f = uint8_t(sz53p(a) | HF); }
void Z80::xor8(uint8_t v) { a ^= v; f = sz53p(a); }
void Z80::or8(uint8_t v) { a |= v; f = sz53p(a); }

void Z80::alu(int op, uint8_t v) {
    switch (op) {
    case 0: add8(v, 0); break;
    case 1: add8(v, f & CF); break;
    case 2: sub8(v, 0); break;
    case 3: sub8(v, f & CF); break;
    case 4: and8(v); break;
    case 5: xor8(v); break;
    case 6: or8(v); break;
    default: cp8(v); break;
    }
}

uint8_t Z80::inc8(uint8_t v) {
    const uint8_t res = uint8_t(v + 1);
    f = uint8_t((f & CF) | kSZ53[res] | ((v ^ res) & HF) | (v == 0x7F ? PF : 0));
    return res;
}

uint8_t Z80::dec8(uint8_t v) {
    const uint8_t res = uint8_t(v - 1);
    f = uint8_t((f & CF) | kSZ53[res] | NF | ((v ^ res) & HF) | (v == 0x80 ? PF : 0));
    return res;
}

uint16_t Z80::add16(uint16_t x, uint16_t y) {
    const uint32_t res = uint32_t(x) + y;
    wz = uint16_t(x + 1);
    f = uint8_t((f & (SF | ZF | PF)) | ((res >> 8) & (YF | XF)) | (((x ^ y ^ res) >> 8) & HF) | (res > 0xFFFF ? CF : 0));
    return uint16_t(res);
}

void Z80::adc16(uint16_t v) {
    const uint16_t x = hl();
    const uint32_t res = uint32_t(x) + v + (f & CF);
    wz = uint16_t(x + 1);
    const uint16_t r16 = uint16_t(res);
    f = uint8_t(((r16 >> 8) & (SF | YF | XF)) | (r16 == 0 ? ZF : 0) | (((x ^ v ^ res) >> 8) & HF) |
                (res > 0xFFFF ? CF : 0) | ((((x ^ ~v) & (x ^ res)) & 0x8000) ? PF : 0));
    set_hl(r16);
}

void Z80::sbc16(uint16_t v) {
    const uint16_t x = hl();
    const int32_t res = int32_t(x) - v - (f & CF);
    wz = uint16_t(x + 1);
    const uint16_t r16 = uint16_t(res);
    f = uint8_t(((r16 >> 8) & (SF | YF | XF)) | (r16 == 0 ? ZF : 0) | NF | (((x ^ v ^ res) >> 8) & HF) |
                (res < 0 ? CF : 0) | ((((x ^ v) & (x ^ res)) & 0x8000) ? PF : 0));
    set_hl(r16);
}

uint8_t Z80::rot(int op, uint8_t v) {
    uint8_t res = 0, carry = 0;
    switch (op) {
    case 0: carry = v >> 7; res = uint8_t(v << 1 | carry); break;              // RLC
    case 1: carry = v & 1; res = uint8_t(v >> 1 | carry << 7); break;          // RRC
    case 2: carry = v >> 7; res = uint8_t(v << 1 | (f & CF)); break;           // RL
    case 3: carry = v & 1; res = uint8_t(v >> 1 | (f & CF) << 7); break;      // RR
    case 4: carry = v >> 7; res = uint8_t(v << 1); break;                      // SLA
    case 5: carry = v & 1; res = uint8_t((v >> 1) | (v & 0x80)); break;        // SRA
    case 6: carry = v >> 7; res = uint8_t(v << 1 | 1); break;                  // SLL (undocumented)
    default: carry = v & 1; res = uint8_t(v >> 1); break;                      // SRL
    }
    f = uint8_t(sz53p(res) | carry);
    return res;
}

void Z80::daa() {
    uint8_t diff = 0;
    const uint8_t lo = a & 0x0F;
    bool carry = f & CF;
    if ((f & HF) || lo > 9) diff = 0x06;
    if (carry || a > 0x99) {
        diff |= 0x60;
        carry = true;
    }
    const bool half = (f & NF) ? ((f & HF) && lo < 6) : lo > 9;
    a = (f & NF) ? uint8_t(a - diff) : uint8_t(a + diff);
    f = uint8_t(sz53p(a) | (f & NF) | (half ? HF : 0) | (carry ? CF : 0));
}

// ------------------------------------------------------------ execution

int Z80::step() {
    t_ = 0;
    ei_delay = false;
    if (halted) {
        r = uint8_t((r & 0x80) | ((r + 1) & 0x7F));
        cycles += 4;
        return 4;
    }
    uint8_t op = fetch_op();
    int prefix = 0;
    while (op == 0xDD || op == 0xFD) {
        // A prefix followed by another one is a 4 T-state no-op.
        prefix = op;
        t_ += 4;
        op = fetch_op();
    }
    if (op == 0xED) {
        t_ += 0; // ED's own T-states are counted by exec_ed
        exec_ed();
    } else if (op == 0xCB) {
        if (prefix) exec_index_cb(prefix);
        else exec_cb();
    } else {
        exec_main(op, prefix);
    }
    cycles += uint64_t(t_);
    return t_;
}

int Z80::interrupt(uint8_t data) {
    if (!iff1 || ei_delay) return 0;
    if (halted) {
        halted = false;
        ++pc;
    }
    iff1 = iff2 = false;
    r = uint8_t((r & 0x80) | ((r + 1) & 0x7F));
    int t = 0;
    switch (im) {
    case 2: {
        push(pc);
        const uint16_t vec = uint16_t(i << 8 | data);
        pc = rw(vec);
        t = 19;
        break;
    }
    case 1:
        push(pc);
        pc = 0x38;
        t = 13;
        break;
    default:
        // IM 0: the opcode on the bus runs; arcade boards place an RST.
        if ((data & 0xC7) == 0xC7) {
            push(pc);
            pc = uint16_t(data & 0x38);
        }
        t = 13;
        break;
    }
    wz = pc;
    cycles += uint64_t(t);
    return t;
}

int Z80::nmi() {
    if (halted) {
        halted = false;
        ++pc;
    }
    iff2 = iff1;
    iff1 = false;
    r = uint8_t((r & 0x80) | ((r + 1) & 0x7F));
    push(pc);
    pc = 0x66;
    wz = pc;
    cycles += 11;
    return 11;
}

void Z80::exec_main(uint8_t op, int prefix) {
    t_ += kCycles[op];
    // Memory operand: (HL), or (IX+d) / (IY+d) under a prefix.
    uint16_t addr = hl();
    if (prefix && uses_hl_memory(op)) {
        const int8_t disp = int8_t(fetch());
        addr = uint16_t(index(prefix) + disp);
        wz = addr;
        t_ += op == 0x36 ? 5 : 8;
    }
    // Under a prefix, (IX+d) forms use the real H and L as the other register.
    const int rp_prefix = (prefix && uses_hl_memory(op)) ? 0 : prefix;

    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1, q = y & 1;
    switch (x) {
    case 1:
        if (op == 0x76) { // HALT
            halted = true;
            --pc;
            return;
        }
        if (z == 6) set_reg(y, 0, rb(addr));
        else if (y == 6) wb(addr, reg(z, 0));
        else set_reg(y, prefix, reg(z, prefix));
        return;
    case 2:
        alu(y, z == 6 ? rb(addr) : reg(z, prefix));
        return;
    default: break;
    }

    if (x == 0) {
        switch (z) {
        case 0:
            switch (y) {
            case 0: return; // NOP
            case 1: { // EX AF,AF'
                std::swap(a, a2);
                std::swap(f, f2);
                return;
            }
            case 2: { // DJNZ
                const int8_t dd = int8_t(fetch());
                if (--b) {
                    pc = uint16_t(pc + dd);
                    wz = pc;
                    t_ += 5;
                }
                return;
            }
            case 3: { // JR
                const int8_t dd = int8_t(fetch());
                pc = uint16_t(pc + dd);
                wz = pc;
                return;
            }
            default: { // JR cc
                const int8_t dd = int8_t(fetch());
                if (cond(y - 4)) {
                    pc = uint16_t(pc + dd);
                    wz = pc;
                    t_ += 5;
                }
                return;
            }
            }
        case 1:
            if (q == 0) set_rp(p, prefix, fetch16());
            else set_rp(2, prefix, add16(rp(2, prefix), rp(p, prefix)));
            return;
        case 2:
            switch (y) {
            case 0: wb(bc(), a); wz = uint16_t(((bc() + 1) & 0xFF) | a << 8); return;
            case 1: a = rb(bc()); wz = uint16_t(bc() + 1); return;
            case 2: wb(de(), a); wz = uint16_t(((de() + 1) & 0xFF) | a << 8); return;
            case 3: a = rb(de()); wz = uint16_t(de() + 1); return;
            case 4: { const uint16_t nn = fetch16(); ww(nn, rp(2, prefix)); wz = uint16_t(nn + 1); return; }
            case 5: { const uint16_t nn = fetch16(); set_rp(2, prefix, rw(nn)); wz = uint16_t(nn + 1); return; }
            case 6: { const uint16_t nn = fetch16(); wb(nn, a); wz = uint16_t(((nn + 1) & 0xFF) | a << 8); return; }
            default: { const uint16_t nn = fetch16(); a = rb(nn); wz = uint16_t(nn + 1); return; }
            }
        case 3:
            if (q == 0) set_rp(p, prefix, uint16_t(rp(p, prefix) + 1));
            else set_rp(p, prefix, uint16_t(rp(p, prefix) - 1));
            return;
        case 4:
            if (y == 6) wb(addr, inc8(rb(addr)));
            else set_reg(y, prefix, inc8(reg(y, prefix)));
            return;
        case 5:
            if (y == 6) wb(addr, dec8(rb(addr)));
            else set_reg(y, prefix, dec8(reg(y, prefix)));
            return;
        case 6: {
            const uint8_t n = fetch();
            if (y == 6) wb(addr, n);
            else set_reg(y, prefix, n);
            return;
        }
        default:
            switch (y) {
            case 0: { const uint8_t cy = a >> 7; a = uint8_t(a << 1 | cy); f = uint8_t((f & (SF | ZF | PF)) | (a & (YF | XF)) | cy); return; }
            case 1: { const uint8_t cy = a & 1; a = uint8_t(a >> 1 | cy << 7); f = uint8_t((f & (SF | ZF | PF)) | (a & (YF | XF)) | cy); return; }
            case 2: { const uint8_t cy = a >> 7; a = uint8_t(a << 1 | (f & CF)); f = uint8_t((f & (SF | ZF | PF)) | (a & (YF | XF)) | cy); return; }
            case 3: { const uint8_t cy = a & 1; a = uint8_t(a >> 1 | (f & CF) << 7); f = uint8_t((f & (SF | ZF | PF)) | (a & (YF | XF)) | cy); return; }
            case 4: daa(); return;
            case 5: a = uint8_t(~a); f = uint8_t((f & (SF | ZF | PF | CF)) | HF | NF | (a & (YF | XF))); return;
            case 6: f = uint8_t((f & (SF | ZF | PF)) | (a & (YF | XF)) | CF); return;
            default: f = uint8_t(((f & (SF | ZF | PF | CF)) | ((f & CF) ? HF : 0) | (a & (YF | XF))) ^ CF); return;
            }
        }
    }

    // x == 3
    (void)rp_prefix;
    switch (z) {
    case 0: // RET cc
        if (cond(y)) {
            pc = pop();
            wz = pc;
            t_ += 6;
        }
        return;
    case 1:
        if (q == 0) {
            const uint16_t v = pop();
            if (p == 3) set_af(v);
            else set_rp(p, prefix, v);
            return;
        }
        switch (p) {
        case 0: pc = pop(); wz = pc; return; // RET
        case 1: // EXX
            std::swap(b, b2); std::swap(c, c2); std::swap(d, d2);
            std::swap(e, e2); std::swap(h, h2); std::swap(l, l2);
            return;
        case 2: pc = rp(2, prefix); return; // JP (HL)
        default: sp = rp(2, prefix); return; // LD SP,HL
        }
    case 2: { // JP cc,nn
        const uint16_t nn = fetch16();
        wz = nn;
        if (cond(y)) pc = nn;
        return;
    }
    case 3:
        switch (y) {
        case 0: pc = fetch16(); wz = pc; return; // JP nn
        case 2: { // OUT (n),A
            const uint8_t n = fetch();
            bus_.out(uint16_t(a << 8 | n), a);
            wz = uint16_t(((n + 1) & 0xFF) | a << 8);
            return;
        }
        case 3: { // IN A,(n)
            const uint8_t n = fetch();
            const uint16_t port = uint16_t(a << 8 | n);
            a = bus_.in(port);
            wz = uint16_t(port + 1);
            return;
        }
        case 4: { // EX (SP),HL
            const uint16_t v = rw(sp);
            ww(sp, rp(2, prefix));
            set_rp(2, prefix, v);
            wz = v;
            return;
        }
        case 5: { // EX DE,HL (never IX)
            const uint16_t v = de();
            set_de(hl());
            set_hl(v);
            return;
        }
        case 6: iff1 = iff2 = false; return; // DI
        case 7: iff1 = iff2 = true; ei_delay = true; return; // EI
        default: return; // CB, handled before
        }
    case 4: { // CALL cc,nn
        const uint16_t nn = fetch16();
        wz = nn;
        if (cond(y)) {
            push(pc);
            pc = nn;
            t_ += 7;
        }
        return;
    }
    case 5:
        if (q == 0) {
            push(p == 3 ? af() : rp(p, prefix));
            return;
        }
        if (p == 0) { // CALL nn
            const uint16_t nn = fetch16();
            push(pc);
            pc = nn;
            wz = nn;
        }
        return; // DD, ED, FD handled before
    case 6:
        alu(y, fetch());
        return;
    default: // RST
        push(pc);
        pc = uint16_t(y * 8);
        wz = pc;
        return;
    }
}

void Z80::exec_cb() {
    const uint8_t op = fetch_op();
    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7;
    if (z == 6) {
        const uint16_t addr = hl();
        uint8_t v = rb(addr);
        if (x == 1) { // BIT n,(HL): bits 3 and 5 come from MEMPTR
            t_ += 12;
            const uint8_t bit = v & (1 << y);
            f = uint8_t((f & CF) | HF | (bit ? 0 : (ZF | PF)) | (y == 7 && bit ? SF : 0) | ((wz >> 8) & (YF | XF)));
            return;
        }
        t_ += 15;
        if (x == 0) v = rot(y, v);
        else if (x == 2) v = uint8_t(v & ~(1 << y));
        else v = uint8_t(v | (1 << y));
        wb(addr, v);
        return;
    }
    t_ += 8;
    uint8_t v = reg(z, 0);
    if (x == 1) {
        const uint8_t bit = v & (1 << y);
        f = uint8_t((f & CF) | HF | (bit ? 0 : (ZF | PF)) | (y == 7 && bit ? SF : 0) | (v & (YF | XF)));
        return;
    }
    if (x == 0) v = rot(y, v);
    else if (x == 2) v = uint8_t(v & ~(1 << y));
    else v = uint8_t(v | (1 << y));
    set_reg(z, 0, v);
}

// DD CB d op / FD CB d op: the displacement comes before the opcode, which
// is not an M1 fetch (R does not count it).
void Z80::exec_index_cb(int prefix) {
    const int8_t disp = int8_t(fetch());
    const uint8_t op = fetch();
    const uint16_t addr = uint16_t(index(prefix) + disp);
    wz = addr;
    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7;
    uint8_t v = rb(addr);
    if (x == 1) {
        t_ += 16; // with the prefix's 4: 20
        const uint8_t bit = v & (1 << y);
        f = uint8_t((f & CF) | HF | (bit ? 0 : (ZF | PF)) | (y == 7 && bit ? SF : 0) | ((addr >> 8) & (YF | XF)));
        return;
    }
    t_ += 19; // 23
    if (x == 0) v = rot(y, v);
    else if (x == 2) v = uint8_t(v & ~(1 << y));
    else v = uint8_t(v | (1 << y));
    wb(addr, v);
    if (z != 6) set_reg(z, 0, v); // undocumented: the result is also copied to a register
}

void Z80::exec_ed() {
    const uint8_t op = fetch_op();
    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1, q = y & 1;
    if (x == 1) {
        switch (z) {
        case 0: { // IN r,(C)
            t_ += 12;
            const uint8_t v = bus_.in(bc());
            wz = uint16_t(bc() + 1);
            f = uint8_t((f & CF) | sz53p(v));
            if (y != 6) set_reg(y, 0, v);
            return;
        }
        case 1: // OUT (C),r
            t_ += 12;
            bus_.out(bc(), y == 6 ? 0 : reg(y, 0));
            wz = uint16_t(bc() + 1);
            return;
        case 2:
            t_ += 15;
            if (q == 0) sbc16(rp(p, 0));
            else adc16(rp(p, 0));
            return;
        case 3: {
            t_ += 20;
            const uint16_t nn = fetch16();
            if (q == 0) ww(nn, rp(p, 0));
            else set_rp(p, 0, rw(nn));
            wz = uint16_t(nn + 1);
            return;
        }
        case 4: { // NEG
            t_ += 8;
            const uint8_t v = a;
            a = 0;
            sub8(v, 0);
            return;
        }
        case 5: // RETN / RETI
            t_ += 14;
            iff1 = iff2;
            pc = pop();
            wz = pc;
            return;
        case 6:
            t_ += 8;
            im = (y & 3) == 0 || (y & 3) == 1 ? 0 : (y & 3) == 2 ? 1 : 2;
            return;
        default:
            switch (y) {
            case 0: t_ += 9; i = a; return;
            case 1: t_ += 9; r = a; return;
            case 2: t_ += 9; a = i; f = uint8_t((f & CF) | kSZ53[a] | (iff2 ? PF : 0)); return;
            case 3: t_ += 9; a = r; f = uint8_t((f & CF) | kSZ53[a] | (iff2 ? PF : 0)); return;
            case 4: { // RRD
                t_ += 18;
                const uint8_t m = rb(hl());
                wb(hl(), uint8_t((a << 4) | (m >> 4)));
                a = uint8_t((a & 0xF0) | (m & 0x0F));
                f = uint8_t((f & CF) | sz53p(a));
                wz = uint16_t(hl() + 1);
                return;
            }
            case 5: { // RLD
                t_ += 18;
                const uint8_t m = rb(hl());
                wb(hl(), uint8_t((m << 4) | (a & 0x0F)));
                a = uint8_t((a & 0xF0) | (m >> 4));
                f = uint8_t((f & CF) | sz53p(a));
                wz = uint16_t(hl() + 1);
                return;
            }
            default: t_ += 8; return; // NOP
            }
        }
    }
    if (x == 2 && z <= 3 && y >= 4) {
        const bool dec = y & 1, repeat = y & 2;
        t_ += 16;
        switch (z) {
        case 0: { // LDI LDD LDIR LDDR
            const uint8_t v = rb(hl());
            wb(de(), v);
            set_hl(uint16_t(hl() + (dec ? -1 : 1)));
            set_de(uint16_t(de() + (dec ? -1 : 1)));
            set_bc(uint16_t(bc() - 1));
            const uint8_t n = uint8_t(v + a);
            f = uint8_t((f & (SF | ZF | CF)) | (n & XF) | ((n << 4) & YF) | (bc() ? PF : 0));
            if (repeat && bc()) {
                pc = uint16_t(pc - 2);
                wz = uint16_t(pc + 1);
                t_ += 5;
            }
            return;
        }
        case 1: { // CPI CPD CPIR CPDR
            const uint8_t v = rb(hl());
            const uint8_t res = uint8_t(a - v);
            const bool half = ((a ^ v ^ res) & HF) != 0;
            set_hl(uint16_t(hl() + (dec ? -1 : 1)));
            set_bc(uint16_t(bc() - 1));
            const uint8_t n = uint8_t(res - (half ? 1 : 0));
            f = uint8_t((f & CF) | (kSZ53[res] & (SF | ZF)) | (half ? HF : 0) | NF | (n & XF) | ((n << 4) & YF) |
                        (bc() ? PF : 0));
            wz = uint16_t(wz + (dec ? -1 : 1));
            if (repeat && bc() && res != 0) {
                pc = uint16_t(pc - 2);
                wz = uint16_t(pc + 1);
                t_ += 5;
            }
            return;
        }
        case 2: { // INI IND INIR INDR
            const uint8_t v = bus_.in(bc());
            wz = uint16_t(bc() + (dec ? -1 : 1));
            wb(hl(), v);
            b = uint8_t(b - 1);
            set_hl(uint16_t(hl() + (dec ? -1 : 1)));
            const int k = v + uint8_t(c + (dec ? -1 : 1));
            f = uint8_t(kSZ53[b] | ((v & 0x80) ? NF : 0) | (k > 0xFF ? (HF | CF) : 0) | kParity[uint8_t((k & 7) ^ b)]);
            if (repeat && b) {
                pc = uint16_t(pc - 2);
                t_ += 5;
            }
            return;
        }
        default: { // OUTI OUTD OTIR OTDR
            const uint8_t v = rb(hl());
            b = uint8_t(b - 1);
            wz = uint16_t(bc() + (dec ? -1 : 1));
            bus_.out(bc(), v);
            set_hl(uint16_t(hl() + (dec ? -1 : 1)));
            const int k = v + l;
            f = uint8_t(kSZ53[b] | ((v & 0x80) ? NF : 0) | (k > 0xFF ? (HF | CF) : 0) | kParity[uint8_t((k & 7) ^ b)]);
            if (repeat && b) {
                pc = uint16_t(pc - 2);
                t_ += 5;
            }
            return;
        }
        }
    }
    t_ += 8; // every other ED opcode does nothing
}

// ------------------------------------------------------------ state

void Z80::save(std::vector<uint8_t>& out) const {
    const uint8_t regs[] = {a, f, b, c, d, e, h, l, a2, f2, b2, c2, d2, e2, h2, l2,
                            uint8_t(ix), uint8_t(ix >> 8), uint8_t(iy), uint8_t(iy >> 8),
                            uint8_t(sp), uint8_t(sp >> 8), uint8_t(pc), uint8_t(pc >> 8),
                            uint8_t(wz), uint8_t(wz >> 8), i, r,
                            uint8_t((iff1 ? 1 : 0) | (iff2 ? 2 : 0) | (halted ? 4 : 0) | (ei_delay ? 8 : 0)),
                            uint8_t(im)};
    static_assert(sizeof(regs) + 8 == kStateSize);
    out.insert(out.end(), regs, regs + sizeof regs);
    for (int k = 0; k < 8; ++k) out.push_back(uint8_t(cycles >> (8 * k)));
}

bool Z80::load(const uint8_t* p, size_t n) {
    if (n < kStateSize) return false;
    a = p[0]; f = p[1]; b = p[2]; c = p[3]; d = p[4]; e = p[5]; h = p[6]; l = p[7];
    a2 = p[8]; f2 = p[9]; b2 = p[10]; c2 = p[11]; d2 = p[12]; e2 = p[13]; h2 = p[14]; l2 = p[15];
    ix = uint16_t(p[16] | p[17] << 8);
    iy = uint16_t(p[18] | p[19] << 8);
    sp = uint16_t(p[20] | p[21] << 8);
    pc = uint16_t(p[22] | p[23] << 8);
    wz = uint16_t(p[24] | p[25] << 8);
    i = p[26];
    r = p[27];
    iff1 = p[28] & 1;
    iff2 = p[28] & 2;
    halted = p[28] & 4;
    ei_delay = p[28] & 8;
    im = p[29];
    cycles = 0;
    for (int k = 0; k < 8; ++k) cycles |= uint64_t(p[30 + k]) << (8 * k);
    return true;
}

} // namespace ae
