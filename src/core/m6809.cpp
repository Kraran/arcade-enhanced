// Motorola 6809 CPU core. See m6809.h.
#include "core/m6809.h"

#include <utility>

namespace ae {

namespace {

constexpr uint16_t kSwi3 = 0xFFF2, kSwi2 = 0xFFF4, kFirq = 0xFFF6, kIrq = 0xFFF8, kSwi = 0xFFFA, kNmi = 0xFFFC, kReset = 0xFFFE;

} // namespace

M6809::M6809(Bus bus) : bus_(std::move(bus)) {}

void M6809::reset() {
    a = b = dp = 0;
    x = y = u = s = 0;
    cc = uint8_t(IF | FF);
    nmi_ = nmi_armed_ = false;
    wait_ = Running;
    pc = rw(kReset);
}

// ---------------------------------------------------------------- addressing

uint16_t M6809::indexed() {
    const uint8_t post = fetch();
    uint16_t* const regs[4] = {&x, &y, &u, &s};
    uint16_t& r = *regs[post >> 5 & 3];
    if (!(post & 0x80)) {
        used_ += 1;
        return uint16_t(r + ((post & 0x0F) - (post & 0x10)));
    }
    uint16_t at = 0;
    switch (post & 0x0F) {
    case 0x0: at = r; r = uint16_t(r + 1); used_ += 2; break;
    case 0x1: at = r; r = uint16_t(r + 2); used_ += 3; break;
    case 0x2: r = uint16_t(r - 1); at = r; used_ += 2; break;
    case 0x3: r = uint16_t(r - 2); at = r; used_ += 3; break;
    case 0x4: at = r; break;
    case 0x5: at = uint16_t(r + int8_t(b)); used_ += 1; break;
    case 0x6: at = uint16_t(r + int8_t(a)); used_ += 1; break;
    case 0x8: at = uint16_t(r + int8_t(fetch())); used_ += 1; break;
    case 0x9: at = uint16_t(r + fetch16()); used_ += 4; break;
    case 0xB: at = uint16_t(r + d()); used_ += 4; break;
    case 0xC: {
        const int8_t n = int8_t(fetch());
        at = uint16_t(pc + n);
        used_ += 1;
        break;
    }
    case 0xD: {
        const uint16_t n = fetch16();
        at = uint16_t(pc + n);
        used_ += 5;
        break;
    }
    case 0xF: at = fetch16(); used_ += 2; break;
    default: break; // not a mode of the chip
    }
    if (post & 0x10) {
        at = rw(at);
        used_ += 3;
    }
    return at;
}

uint16_t M6809::address(int mode) {
    if (mode == 1) return uint16_t(dp << 8 | fetch());
    if (mode == 2) return indexed();
    return fetch16();
}

uint8_t M6809::operand8(int mode) { return mode ? rb(address(mode)) : fetch(); }
uint16_t M6809::operand16(int mode) { return mode ? rw(address(mode)) : fetch16(); }

// ---------------------------------------------------------------- arithmetic

uint8_t M6809::add8(uint8_t l, uint8_t r, int carry) {
    const int t = l + r + carry;
    const uint8_t v = uint8_t(t);
    nz8(v);
    flag(VF, (l ^ v) & (r ^ v) & 0x80);
    flag(CF, t > 0xFF);
    flag(HF, (l ^ r ^ v) & 0x10);
    return v;
}

uint8_t M6809::sub8(uint8_t l, uint8_t r, int carry) {
    const int t = l - r - carry;
    const uint8_t v = uint8_t(t);
    nz8(v);
    flag(VF, (l ^ r) & (l ^ v) & 0x80);
    flag(CF, t < 0);
    return v;
}

uint16_t M6809::add16(uint16_t l, uint16_t r) {
    const uint32_t t = uint32_t(l) + r;
    const uint16_t v = uint16_t(t);
    nz16(v);
    flag(VF, (l ^ v) & (r ^ v) & 0x8000);
    flag(CF, t > 0xFFFF);
    return v;
}

uint16_t M6809::sub16(uint16_t l, uint16_t r) {
    const uint16_t v = uint16_t(l - r);
    nz16(v);
    flag(VF, (l ^ r) & (l ^ v) & 0x8000);
    flag(CF, l < r);
    return v;
}

uint8_t M6809::modify(int op, uint8_t v) {
    if (op == 0x2) op = cc & CF ? 0x3 : 0x0; // undocumented: NEG or COM
    switch (op) {
    case 0x0: case 0x1: return sub8(0, v, 0); // NEG
    case 0x3:                                 // COM
        v = uint8_t(~v);
        nz8(v);
        cc |= CF;
        return v;
    case 0x4: case 0x5: { // LSR
        const bool c = v & 1;
        v = uint8_t(v >> 1);
        const uint8_t keep = cc & VF;
        nz8(v);
        cc |= keep;
        flag(CF, c);
        return v;
    }
    case 0x6: { // ROR
        const bool c = v & 1;
        v = uint8_t(v >> 1 | (cc & CF ? 0x80 : 0));
        const uint8_t keep = cc & VF;
        nz8(v);
        cc |= keep;
        flag(CF, c);
        return v;
    }
    case 0x7: { // ASR
        const bool c = v & 1;
        v = uint8_t(v >> 1 | (v & 0x80));
        const uint8_t keep = cc & VF;
        nz8(v);
        cc |= keep;
        flag(CF, c);
        return v;
    }
    case 0x8: case 0x9: { // ASL, ROL
        const uint8_t r = uint8_t(v << 1 | (op == 0x9 && (cc & CF) ? 1 : 0));
        nz8(r);
        flag(VF, (v ^ r) & 0x80);
        flag(CF, v & 0x80);
        return r;
    }
    case 0xB: flag(CF, v != 0); [[fallthrough]]; // undocumented: DEC and a carry
    case 0xA:                                    // DEC
        nz8(uint8_t(v - 1));
        flag(VF, v == 0x80);
        return uint8_t(v - 1);
    case 0xC: // INC
        nz8(uint8_t(v + 1));
        flag(VF, v == 0x7F);
        return uint8_t(v + 1);
    case 0xD: nz8(v); return v; // TST
    case 0xE:                   // undocumented (accumulators): CLR, C kept
        nz8(0);
        return 0;
    default: // CLR
        nz8(0);
        flag(CF, false);
        return 0;
    }
}

bool M6809::condition(int n) const {
    const bool c = cc & CF, z = cc & ZF, v = cc & VF, neg = cc & NF;
    bool r = true;
    switch (n >> 1) {
    case 0: r = true; break;
    case 1: r = !(c || z); break;
    case 2: r = !c; break;
    case 3: r = !z; break;
    case 4: r = !v; break;
    case 5: r = !neg; break;
    case 6: r = neg == v; break;
    case 7: r = !z && neg == v; break;
    }
    return (n & 1) ? !r : r;
}

// ---------------------------------------------------------------- registers and stacks

uint16_t M6809::get_register(int n, bool wide_first) const {
    switch (n) {
    case 0: return d();
    case 1: return x;
    case 2: return y;
    case 3: return u;
    case 4: return s;
    case 5: return pc;
    case 8: return uint16_t(0xFF00 | a);
    case 9: return uint16_t(0xFF00 | b);
    case 10: return uint16_t((wide_first ? 0xFF : cc) << 8 | cc);
    case 11: return uint16_t((wide_first ? 0xFF : dp) << 8 | dp);
    default: return 0xFFFF;
    }
}

void M6809::set_register(int n, uint16_t v) {
    switch (n) {
    case 0: set_d(v); break;
    case 1: x = v; break;
    case 2: y = v; break;
    case 3: u = v; break;
    case 4: s = v; break;
    case 5: pc = v; break;
    case 8: a = uint8_t(v); break;
    case 9: b = uint8_t(v); break;
    case 10: cc = uint8_t(v); break;
    case 11: dp = uint8_t(v); break;
    default: break;
    }
}

void M6809::push(uint16_t& stack, uint8_t mask) {
    auto byte = [&](uint8_t v) {
        stack = uint16_t(stack - 1);
        wb(stack, v);
        ++used_;
    };
    auto word = [&](uint16_t v) {
        byte(uint8_t(v));
        byte(uint8_t(v >> 8));
    };
    if (mask & 0x80) word(pc);
    if (mask & 0x40) word(&stack == &s ? u : s);
    if (mask & 0x20) word(y);
    if (mask & 0x10) word(x);
    if (mask & 0x08) byte(dp);
    if (mask & 0x04) byte(b);
    if (mask & 0x02) byte(a);
    if (mask & 0x01) byte(cc);
}

void M6809::pull(uint16_t& stack, uint8_t mask) {
    auto byte = [&] {
        ++used_;
        const uint8_t v = rb(stack);
        stack = uint16_t(stack + 1);
        return v;
    };
    auto word = [&] {
        const uint8_t hi = byte();
        return uint16_t(hi << 8 | byte());
    };
    if (mask & 0x01) cc = byte();
    if (mask & 0x02) a = byte();
    if (mask & 0x04) b = byte();
    if (mask & 0x08) dp = byte();
    if (mask & 0x10) x = word();
    if (mask & 0x20) y = word();
    if (mask & 0x40) {
        const uint16_t v = word();
        (&stack == &s ? u : s) = v;
    }
    if (mask & 0x80) pc = word();
}

void M6809::vector(uint16_t at, uint8_t masks) {
    cc |= masks;
    pc = rw(at);
    used_ += 4;
}

bool M6809::take_interrupt() {
    uint16_t at = 0;
    if (nmi_) at = kNmi;
    else if (firq_ && !(cc & FF)) at = kFirq;
    else if (irq_ && !(cc & IF)) at = kIrq;
    if (!at) return false;
    const uint8_t masks = at == kIrq ? IF : uint8_t(IF | FF);
    if (at == kNmi) nmi_ = false;
    if (wait_ == Cwai) { // everything is on the stack already
        wait_ = Running;
        vector(at, masks);
        return true;
    }
    wait_ = Running;
    used_ += 3;
    if (at == kFirq) {
        cc &= uint8_t(~EF);
        push(s, 0x81);
    } else {
        cc |= EF;
        push(s, 0xFF);
    }
    vector(at, masks);
    return true;
}

// ---------------------------------------------------------------- instructions

// 00-0F direct, 40-4F A, 50-5F B, 60-6F indexed, 70-7F extended.
void M6809::one_operand(uint8_t op) {
    const int what = op & 0x0F, where = op >> 4;
    if (where == 4 || where == 5) {
        uint8_t& r = where == 4 ? a : b;
        used_ += 2;
        const uint8_t v = modify(what, r);
        if (what != 0xD) r = v;
        return;
    }
    const int mode = where == 0 ? 1 : where == 6 ? 2 : 3;
    const uint16_t at = address(mode);
    if (what == 0xE) { // JMP
        used_ += mode == 3 ? 4 : 3;
        pc = at;
        return;
    }
    used_ += mode == 3 ? 7 : 6;
    const uint8_t v = modify(what, rb(at));
    if (what != 0xD) wb(at, v);
}

// 80-FF: A, D, X in the lower half, B, D, U in the upper one.
void M6809::two_operands(uint8_t op) {
    static constexpr int kExtra[4] = {0, 2, 2, 3}; // over the immediate form
    const bool upper = op & 0x40;
    const int mode = op >> 4 & 3, what = op & 0x0F;
    uint8_t& r = upper ? b : a;
    used_ += 2 + kExtra[mode];
    switch (what) {
    case 0x0: r = sub8(r, operand8(mode), 0); break;
    case 0x1: sub8(r, operand8(mode), 0); break;
    case 0x2: {
        const uint8_t v = operand8(mode);
        r = sub8(r, v, cc & CF);
        break;
    }
    case 0x3: {
        used_ += 2;
        const uint16_t v = operand16(mode);
        set_d(upper ? add16(d(), v) : sub16(d(), v));
        break;
    }
    case 0x4: r &= operand8(mode); nz8(r); break;
    case 0x5: nz8(uint8_t(r & operand8(mode))); break;
    case 0x6: r = operand8(mode); nz8(r); break;
    case 0x7: // ST (the immediate form is not an instruction: skipped)
        if (!mode) {
            fetch();
            break;
        }
        wb(address(mode), r);
        nz8(r);
        break;
    case 0x8: r ^= operand8(mode); nz8(r); break;
    case 0x9: {
        const uint8_t v = operand8(mode);
        r = add8(r, v, cc & CF);
        break;
    }
    case 0xA: r |= operand8(mode); nz8(r); break;
    case 0xB: r = add8(r, operand8(mode), 0); break;
    case 0xC:
        if (upper) { // LDD
            used_ += 1;
            set_d(operand16(mode));
            nz16(d());
        } else { // CMPX
            used_ += 2;
            const uint16_t v = operand16(mode); // before X is read: it may move it
            sub16(x, v);
        }
        break;
    case 0xD:
        if (upper) { // STD
            if (!mode) break;
            used_ += 1;
            const uint16_t at = address(mode);
            nz16(d());
            ww(at, d());
        } else if (!mode) { // BSR
            const int8_t n = int8_t(fetch());
            used_ += 3; // 7 with the two bytes pushed
            push(s, 0x80);
            pc = uint16_t(pc + n);
        } else { // JSR: 7, 7+, 8
            const uint16_t at = address(mode);
            used_ += 1;
            push(s, 0x80);
            pc = at;
        }
        break;
    case 0xE: {
        used_ += 1;
        uint16_t& w = upper ? u : x;
        w = operand16(mode);
        nz16(w);
        break;
    }
    default: {
        used_ += 1;
        if (!mode) {
            fetch16();
            break;
        }
        const uint16_t at = address(mode), v = upper ? u : x;
        nz16(v);
        ww(at, v);
        break;
    }
    }
}

// 10 and 11: the other 16-bit registers, the long branches, SWI2 and SWI3.
void M6809::page(uint8_t prefix) {
    uint8_t op = fetch();
    used_ += 1;
    while (op == 0x10 || op == 0x11) { // more prefixes: the first one counts
        op = fetch();
        used_ += 1;
    }
    if (prefix == 0x10 && (op & 0xF0) == 0x20) {
        const uint16_t n = fetch16();
        used_ += 4;
        if (condition(op & 0x0F)) {
            pc = uint16_t(pc + n);
            ++used_;
        }
        return;
    }
    if (op == 0x3F) {
        cc |= EF;
        used_ += 3;
        push(s, 0xFF);
        vector(prefix == 0x10 ? kSwi2 : kSwi3, 0);
        return;
    }
    static constexpr int kExtra[4] = {0, 2, 2, 3};
    const int mode = op >> 4 & 3;
    const uint8_t what = op & 0xCF;
    if (what == 0x83 || what == 0x8C) { // CMPD, CMPY; CMPU, CMPS
        used_ += 4 + kExtra[mode];
        const uint16_t v = operand16(mode); // before the register is read: it may move it
        sub16(what == 0x83 ? (prefix == 0x10 ? d() : u) : (prefix == 0x10 ? y : s), v);
        return;
    }
    if (prefix == 0x10 && (what == 0x8E || what == 0xCE)) { // LDY, LDS
        used_ += 3 + kExtra[mode];
        const uint16_t v = operand16(mode);
        nz16(v);
        if (what == 0x8E) {
            y = v;
        } else {
            s = v;
            nmi_armed_ = true;
        }
        return;
    }
    if (prefix == 0x10 && mode && (what == 0x8F || what == 0xCF)) { // STY, STS
        used_ += 3 + kExtra[mode];
        const uint16_t at = address(mode), v = what == 0x8F ? y : s;
        nz16(v);
        ww(at, v);
        return;
    }
    // Not on this page: the chip ignores the prefix.
    if (op < 0x10 || (op >= 0x40 && op < 0x80)) one_operand(op);
    else if (op >= 0x80) two_operands(op);
    else misc(op);
}

// 10-3F.
void M6809::misc(uint8_t op) {
    if ((op & 0xF0) == 0x20) {
        const int8_t n = int8_t(fetch());
        used_ += 3;
        if (condition(op & 0x0F)) pc = uint16_t(pc + n);
        return;
    }
    switch (op) {
    case 0x10: case 0x11: page(op); break;
    case 0x13: used_ += 2; wait_ = Sync; break;
    case 0x16: { // LBRA
        const uint16_t n = fetch16();
        used_ += 5;
        pc = uint16_t(pc + n);
        break;
    }
    case 0x17: { // LBSR
        const uint16_t n = fetch16();
        used_ += 7;
        push(s, 0x80);
        pc = uint16_t(pc + n);
        break;
    }
    case 0x19: { // DAA
        const uint8_t hi = a & 0xF0, lo = a & 0x0F;
        int fix = 0;
        if (lo > 0x09 || (cc & HF)) fix |= 0x06;
        if ((hi > 0x80 && lo > 0x09) || hi > 0x90 || (cc & CF)) fix |= 0x60;
        const int t = a + fix;
        a = uint8_t(t);
        nz8(a);
        if (t > 0xFF) cc |= CF;
        used_ += 2;
        break;
    }
    case 0x1A: cc |= fetch(); used_ += 3; break;
    case 0x1C: cc &= fetch(); used_ += 3; break;
    case 0x1D: // SEX
        a = b & 0x80 ? 0xFF : 0x00;
        { const uint8_t keep = cc & VF; nz16(d()); cc |= keep; }
        used_ += 2;
        break;
    case 0x1E: { // EXG
        const uint8_t r = fetch();
        const bool wide_first = !(r & 0x80);
        const uint16_t one = get_register(r >> 4, wide_first), two = get_register(r & 0x0F, wide_first);
        set_register(r & 0x0F, one);
        set_register(r >> 4, two);
        used_ += 8;
        break;
    }
    case 0x1F: { // TFR
        const uint8_t r = fetch();
        set_register(r & 0x0F, get_register(r >> 4, false));
        if ((r & 0x0F) == 4) nmi_armed_ = true;
        used_ += 6;
        break;
    }
    case 0x30: x = indexed(); flag(ZF, x == 0); used_ += 4; break;
    case 0x31: y = indexed(); flag(ZF, y == 0); used_ += 4; break;
    case 0x32: s = indexed(); nmi_armed_ = true; used_ += 4; break;
    case 0x33: u = indexed(); used_ += 4; break;
    case 0x34: { const uint8_t m = fetch(); used_ += 5; push(s, m); break; }
    case 0x35: { const uint8_t m = fetch(); used_ += 5; pull(s, m); break; }
    case 0x36: { const uint8_t m = fetch(); used_ += 5; push(u, m); break; }
    case 0x37: { const uint8_t m = fetch(); used_ += 5; pull(u, m); break; }
    case 0x39: used_ += 3; pull(s, 0x80); break; // RTS
    case 0x3A: x = uint16_t(x + b); used_ += 3; break;
    case 0x3B: // RTI
        used_ += 3;
        pull(s, 0x01);
        pull(s, cc & EF ? 0xFE : 0x80);
        break;
    case 0x3C: // CWAI
        cc &= fetch();
        cc |= EF;
        used_ += 4;
        push(s, 0xFF);
        wait_ = Cwai;
        break;
    case 0x3D: { // MUL
        const uint16_t v = uint16_t(a * b);
        set_d(v);
        flag(ZF, v == 0);
        flag(CF, v & 0x80);
        used_ += 11;
        break;
    }
    case 0x3F: // SWI
        cc |= EF;
        used_ += 3;
        push(s, 0xFF);
        vector(kSwi, uint8_t(IF | FF));
        break;
    default: used_ += 2; break; // NOP, and what is not an instruction
    }
}

int M6809::step() {
    used_ = 0;
    if (wait_ == Sync && (nmi_ || firq_ || irq_)) wait_ = Running; // masked or not
    if (!take_interrupt()) {
        if (wait_ != Running) {
            used_ = 1;
        } else {
            const uint8_t op = fetch();
            if (op >= 0x80) two_operands(op);
            else if (op < 0x10 || op >= 0x40) one_operand(op);
            else misc(op);
        }
    }
    cycles += uint64_t(used_);
    return used_;
}

// ---------------------------------------------------------------- state

void M6809::save(std::vector<uint8_t>& out) const {
    const uint8_t regs[kStateSize] = {
        a, b, dp, cc,
        uint8_t(x), uint8_t(x >> 8), uint8_t(y), uint8_t(y >> 8), uint8_t(u), uint8_t(u >> 8),
        uint8_t(s), uint8_t(s >> 8), uint8_t(pc), uint8_t(pc >> 8),
        uint8_t(int(irq_) | firq_ << 1 | nmi_ << 2 | nmi_armed_ << 3), wait_,
        uint8_t(cycles), uint8_t(cycles >> 8), uint8_t(cycles >> 16), uint8_t(cycles >> 24),
        uint8_t(cycles >> 32), uint8_t(cycles >> 40), uint8_t(cycles >> 48),
    };
    out.insert(out.end(), regs, regs + kStateSize);
}

bool M6809::load(const uint8_t* p, size_t size) {
    if (size < kStateSize || p[14] > 15 || p[15] > Sync) return false;
    auto w = [p](int at) { return uint16_t(p[at] | p[at + 1] << 8); };
    a = p[0]; b = p[1]; dp = p[2]; cc = p[3];
    x = w(4); y = w(6); u = w(8); s = w(10); pc = w(12);
    irq_ = p[14] & 1;
    firq_ = p[14] & 2;
    nmi_ = p[14] & 4;
    nmi_armed_ = p[14] & 8;
    wait_ = p[15];
    cycles = 0;
    for (int i = 6; i >= 0; --i) cycles = cycles << 8 | p[16 + i];
    return true;
}

} // namespace ae
