#include "core/mcs48.h"

#include <cstring>
#include <utility>

namespace ae {

MCS48::MCS48(Bus bus) : bus_(std::move(bus)) {}

void MCS48::reset() {
    pc_ = prev_pc_ = 0;
    psw_ &= kCarry | kAux;
    f1_ = a11_ = false;
    timer_irq_enabled_ = irq_enabled_ = false;
    counting_ = kStopped;
    timer_flag_ = timer_overflow_ = in_irq_ = irq_polled_ = false;
    p1_ = p2_ = 0xFF; // both ports are inputs
    bus_.port_write(1, p1_);
    bus_.port_write(2, p2_);
}

void MCS48::burn(int cycles) {
    used_ += cycles;
    if (counting_ == kStopped) return;
    bool over = false;
    if (counting_ == kTimer) {
        prescaler_ = uint8_t(prescaler_ + cycles);
        if (prescaler_ >= 32) {
            prescaler_ &= 31;
            over = ++timer_ == 0;
        }
    } else {
        // The counter: T1 looked at once a cycle, counted when it falls.
        for (int k = 0; k < cycles; ++k) {
            t1_history_ = uint8_t(t1_history_ << 1 | (bus_.test(1) ? 1 : 0));
            if ((t1_history_ & 3) == 2 && ++timer_ == 0) over = true;
        }
    }
    if (over) {
        timer_flag_ = true;
        if (timer_irq_enabled_) timer_overflow_ = true;
    }
}

void MCS48::add(uint8_t v, int carry) {
    const int sum = a_ + v + carry, half = (a_ & 0x0F) + (v & 0x0F) + carry;
    psw_ &= uint8_t(~(kCarry | kAux));
    if (half > 0x0F) psw_ |= kAux;
    if (sum > 0xFF) psw_ |= kCarry;
    a_ = uint8_t(sum);
}

void MCS48::jump(uint16_t address) { pc_ = uint16_t(address | (a11_ && !in_irq_ ? 0x800 : 0)); }

void MCS48::call(uint16_t address) {
    const int sp = psw_ & 7;
    ram_[size_t(8 + 2 * sp)] = uint8_t(pc_);
    ram_[size_t(9 + 2 * sp)] = uint8_t(((pc_ >> 8) & 0x0F) | (psw_ & 0xF0));
    psw_ = uint8_t((psw_ & 0xF0) | ((sp + 1) & 7));
    jump(address);
}

void MCS48::pull(bool with_psw) {
    const int sp = (psw_ - 1) & 7;
    const uint8_t low = ram_[size_t(8 + 2 * sp)], high = ram_[size_t(9 + 2 * sp)];
    pc_ = uint16_t((low | high << 8) & (in_irq_ ? 0x7FF : 0xFFF));
    psw_ = uint8_t(((with_psw ? high : psw_) & 0xF0) | sp);
}

void MCS48::jump_if(bool taken) {
    const uint16_t page = pc_ & 0xF00;
    const uint8_t offset = fetch();
    if (taken) pc_ = page | offset;
}

void MCS48::take_interrupts() {
    if (in_irq_) return;
    if (irq_ && irq_enabled_) {
        burn(2);
        in_irq_ = true;
        // An interrupt that comes as JNI looks at the pin: the jump is taken
        // (as MAME does, programs count on it).
        if (irq_polled_) {
            pc_ = uint16_t(((prev_pc_ + 1) & 0x7FF) | (prev_pc_ & 0x800));
            jump_if(true);
        }
        call(0x003);
    } else if (timer_overflow_ && timer_irq_enabled_) {
        burn(2);
        in_irq_ = true;
        call(0x007);
        timer_overflow_ = false;
    }
}

int MCS48::step() {
    used_ = 0;
    take_interrupts();
    irq_polled_ = false;
    prev_pc_ = pc_;
    const uint8_t op = fetch();
    const int r = op & 7; // the register of the xxxx1rrr instructions

    // Accumulator with a register (xxxx1rrr), @R0 or @R1 (xxxx000r), or the
    // next byte (xxxx0011).
    auto source = [&]() -> uint8_t { return op & 8 ? reg(r) : at(op & 1); };

    switch (op >> 4 << 4 | (op & 8 ? 8 : op & 7)) {
    // ---- registers
    case 0x18: burn(1); ++reg(r); return used_;                       // INC Rr
    case 0x28: burn(1); std::swap(a_, reg(r)); return used_;          // XCH A,Rr
    case 0x48: burn(1); a_ |= reg(r); return used_;                   // ORL A,Rr
    case 0x58: burn(1); a_ &= reg(r); return used_;                   // ANL A,Rr
    case 0x68: burn(1); add(reg(r), 0); return used_;                 // ADD A,Rr
    case 0x78: burn(1); add(reg(r), psw_ >> 7); return used_;         // ADDC A,Rr
    case 0xA8: burn(1); reg(r) = a_; return used_;                    // MOV Rr,A
    case 0xB8: burn(2); reg(r) = fetch(); return used_;               // MOV Rr,#n
    case 0xC8: burn(1); --reg(r); return used_;                       // DEC Rr
    case 0xD8: burn(1); a_ ^= reg(r); return used_;                   // XRL A,Rr
    case 0xE8: burn(2); jump_if(--reg(r) != 0); return used_;         // DJNZ Rr
    case 0xF8: burn(1); a_ = reg(r); return used_;                    // MOV A,Rr

    // ---- memory
    case 0x10: case 0x11: burn(1); ++at(op & 1); return used_;        // INC @Rr
    case 0x20: case 0x21: burn(1); std::swap(a_, at(op & 1)); return used_;
    case 0x30: case 0x31: {                                           // XCHD A,@Rr
        burn(1);
        uint8_t& m = at(op & 1);
        const uint8_t old = m;
        m = uint8_t((old & 0xF0) | (a_ & 0x0F));
        a_ = uint8_t((a_ & 0xF0) | (old & 0x0F));
        return used_;
    }
    case 0x40: case 0x41: burn(1); a_ |= source(); return used_;
    case 0x50: case 0x51: burn(1); a_ &= source(); return used_;
    case 0x60: case 0x61: burn(1); add(source(), 0); return used_;
    case 0x70: case 0x71: burn(1); add(source(), psw_ >> 7); return used_;
    case 0x80: case 0x81: burn(2); a_ = bus_.ext_read(reg(op & 1)); return used_;  // MOVX A,@Rr
    case 0x90: case 0x91: burn(2); bus_.ext_write(reg(op & 1), a_); return used_;  // MOVX @Rr,A
    case 0xA0: case 0xA1: burn(1); at(op & 1) = a_; return used_;
    case 0xB0: case 0xB1: burn(2); at(op & 1) = fetch(); return used_;
    case 0xD0: case 0xD1: burn(1); a_ ^= source(); return used_;
    case 0xF0: case 0xF1: burn(1); a_ = source(); return used_;

    // ---- immediate
    case 0x03: burn(2); add(fetch(), 0); return used_;
    case 0x13: burn(2); add(fetch(), psw_ >> 7); return used_;
    case 0x23: burn(2); a_ = fetch(); return used_;
    case 0x43: burn(2); a_ |= fetch(); return used_;
    case 0x53: burn(2); a_ &= fetch(); return used_;
    case 0xD3: burn(2); a_ ^= fetch(); return used_;

    // ---- jumps
    case 0x04: case 0x24: case 0x44: case 0x64: case 0x84: case 0xA4: case 0xC4: case 0xE4: // JMP
        burn(2);
        jump(uint16_t((op & 0xE0) << 3 | fetch()));
        return used_;
    case 0x14: case 0x34: case 0x54: case 0x74: case 0x94: case 0xB4: case 0xD4: case 0xF4: // CALL
        burn(2);
        call(uint16_t((op & 0xE0) << 3 | fetch()));
        return used_;
    case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2: // JBb
        burn(2);
        jump_if((a_ >> (op >> 5)) & 1);
        return used_;
    case 0x16: burn(2); jump_if(timer_flag_); timer_flag_ = false; return used_; // JTF
    case 0x26: burn(2); jump_if(!bus_.test(0)); return used_;
    case 0x36: burn(2); jump_if(bus_.test(0)); return used_;
    case 0x46: burn(2); jump_if(!bus_.test(1)); return used_;
    case 0x56: burn(2); jump_if(bus_.test(1)); return used_;
    case 0x76: burn(2); jump_if(f1_); return used_;
    case 0x86: burn(2); irq_polled_ = !irq_; jump_if(irq_); return used_; // JNI
    case 0x96: burn(2); jump_if(a_ != 0); return used_;
    case 0xB6: burn(2); jump_if(psw_ & kF0); return used_;
    case 0xC6: burn(2); jump_if(a_ == 0); return used_;
    case 0xE6: burn(2); jump_if(!(psw_ & kCarry)); return used_;
    case 0xF6: burn(2); jump_if(psw_ & kCarry); return used_;
    case 0xB3: burn(2); pc_ = uint16_t((pc_ & 0xF00) | bus_.program(uint16_t((pc_ & 0xF00) | a_))); return used_; // JMPP
    case 0x83: burn(2); pull(false); return used_;                                       // RET
    case 0x93: burn(2); in_irq_ = false; pull(true); return used_;                       // RETR

    // ---- accumulator and flags
    case 0x07: burn(1); --a_; return used_;
    case 0x17: burn(1); ++a_; return used_;
    case 0x27: burn(1); a_ = 0; return used_;
    case 0x37: burn(1); a_ = uint8_t(~a_); return used_;
    case 0x47: burn(1); a_ = uint8_t(a_ << 4 | a_ >> 4); return used_;
    case 0x57: // DA A
        burn(1);
        if ((a_ & 0x0F) > 9 || (psw_ & kAux)) {
            if (a_ > 0xF9) psw_ |= kCarry;
            a_ = uint8_t(a_ + 0x06);
        }
        if ((a_ & 0xF0) > 0x90 || (psw_ & kCarry)) {
            a_ = uint8_t(a_ + 0x60);
            psw_ |= kCarry;
        }
        return used_;
    case 0x67: { // RRC A
        burn(1);
        const uint8_t carry = a_ & 1;
        a_ = uint8_t(a_ >> 1 | (psw_ & kCarry));
        psw_ = uint8_t((psw_ & ~kCarry) | carry << 7);
        return used_;
    }
    case 0x77: burn(1); a_ = uint8_t(a_ >> 1 | a_ << 7); return used_;
    case 0xE7: burn(1); a_ = uint8_t(a_ << 1 | a_ >> 7); return used_;
    case 0xF7: { // RLC A
        burn(1);
        const uint8_t carry = a_ & 0x80;
        a_ = uint8_t(a_ << 1 | psw_ >> 7);
        psw_ = uint8_t((psw_ & ~kCarry) | carry);
        return used_;
    }
    case 0x85: burn(1); psw_ &= uint8_t(~kF0); return used_;
    case 0x95: burn(1); psw_ ^= kF0; return used_;
    case 0x97: burn(1); psw_ &= uint8_t(~kCarry); return used_;
    case 0xA7: burn(1); psw_ ^= kCarry; return used_;
    case 0xA5: burn(1); f1_ = false; return used_;
    case 0xB5: burn(1); f1_ = !f1_; return used_;
    case 0xC7: burn(1); a_ = psw_ | 0x08; return used_;
    case 0xD7: burn(1); psw_ = uint8_t(a_ & ~0x08); return used_;
    case 0xC5: burn(1); psw_ &= uint8_t(~kBank); return used_;
    case 0xD5: burn(1); psw_ |= kBank; return used_;
    case 0xE5: burn(1); a11_ = false; return used_;
    case 0xF5: burn(1); a11_ = true; return used_;
    case 0x00: burn(1); return used_;

    // ---- program memory
    case 0xA3: burn(2); a_ = bus_.program(uint16_t((pc_ & 0xF00) | a_)); return used_;
    case 0xE3: burn(2); a_ = bus_.program(uint16_t(0x300 | a_)); return used_;

    // ---- timer and interrupts
    case 0x05: burn(1); irq_enabled_ = true; return used_;
    case 0x15: burn(1); irq_enabled_ = false; return used_;
    case 0x25: burn(1); timer_irq_enabled_ = true; return used_;
    case 0x35: burn(1); timer_irq_enabled_ = timer_overflow_ = false; return used_;
    case 0x42: burn(1); a_ = timer_; return used_;
    case 0x62: burn(1); timer_ = a_; return used_;
    case 0x45: // STRT CNT
        burn(1);
        if (counting_ != kCounter) t1_history_ = bus_.test(1) ? 1 : 0;
        counting_ = kCounter;
        return used_;
    case 0x55: burn(1); counting_ = kTimer; prescaler_ = 0; return used_;
    case 0x65: burn(1); counting_ = kStopped; return used_;
    case 0x75: burn(1); return used_; // ENT0 CLK: nothing listens to it

    // ---- ports
    case 0x02: burn(2); bus_.ext_write(0, a_); return used_; // OUTL BUS,A
    default: break;
    }

    switch (op) {
    case 0x08: burn(2); a_ = bus_.ext_read(0); return used_;                 // INS A,BUS
    case 0x09: burn(2); a_ = bus_.port_read(1) & p1_; return used_;
    case 0x0A: burn(2); a_ = bus_.port_read(2) & p2_; return used_;
    case 0x39: burn(2); bus_.port_write(1, p1_ = a_); return used_;
    case 0x3A: burn(2); bus_.port_write(2, p2_ = a_); return used_;
    case 0x88: burn(2); bus_.ext_write(0, bus_.ext_read(0) | fetch()); return used_;
    case 0x89: burn(2); bus_.port_write(1, p1_ |= fetch()); return used_;
    case 0x8A: burn(2); bus_.port_write(2, p2_ |= fetch()); return used_;
    case 0x98: burn(2); bus_.ext_write(0, bus_.ext_read(0) & fetch()); return used_;
    case 0x99: burn(2); bus_.port_write(1, p1_ &= fetch()); return used_;
    case 0x9A: burn(2); bus_.port_write(2, p2_ &= fetch()); return used_;
    case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x3C: case 0x3D: case 0x3E: case 0x3F: // MOVD
    case 0x8C: case 0x8D: case 0x8E: case 0x8F: case 0x9C: case 0x9D: case 0x9E: case 0x9F: // ORLD, ANLD
        burn(2);
        ++odd_ops_;
        return used_;
    default: // not an instruction of the chip
        burn(1);
        ++odd_ops_;
        return used_;
    }
}

void MCS48::save(std::vector<uint8_t>& out) const {
    out.insert(out.end(), ram_.begin(), ram_.end());
    auto flags = [](std::initializer_list<bool> bits) {
        uint8_t v = 0;
        int k = 0;
        for (bool b : bits) v = uint8_t(v | (b ? 1 : 0) << k++);
        return v;
    };
    const uint8_t tail[kStateSize - kRamSize] = {
        uint8_t(pc_), uint8_t(pc_ >> 8), a_, psw_, p1_, p2_, timer_, prescaler_, t1_history_, uint8_t(counting_),
        flags({f1_, a11_, irq_, in_irq_, irq_enabled_, timer_irq_enabled_, timer_overflow_, timer_flag_}),
        uint8_t(prev_pc_), uint8_t(prev_pc_ >> 8 | (irq_polled_ ? 0x80 : 0)),
    };
    out.insert(out.end(), std::begin(tail), std::end(tail));
}

bool MCS48::load(const uint8_t* p, size_t n) {
    if (n < kStateSize) return false;
    const uint8_t* t = p + kRamSize;
    if (t[1] > 0x0F || t[7] > 31 || t[9] > kCounter || (t[12] & 0x7F) > 0x0F) return false;
    std::memcpy(ram_.data(), p, kRamSize);
    pc_ = uint16_t(t[0] | t[1] << 8);
    a_ = t[2];
    psw_ = t[3];
    p1_ = t[4];
    p2_ = t[5];
    timer_ = t[6];
    prescaler_ = t[7];
    t1_history_ = t[8];
    counting_ = t[9];
    f1_ = t[10] & 0x01;
    a11_ = t[10] & 0x02;
    irq_ = t[10] & 0x04;
    in_irq_ = t[10] & 0x08;
    irq_enabled_ = t[10] & 0x10;
    timer_irq_enabled_ = t[10] & 0x20;
    timer_overflow_ = t[10] & 0x40;
    timer_flag_ = t[10] & 0x80;
    prev_pc_ = uint16_t(t[11] | (t[12] & 0x0F) << 8);
    irq_polled_ = t[12] & 0x80;
    return true;
}

} // namespace ae
