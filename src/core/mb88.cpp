#include "core/mb88.h"

namespace ae {

namespace {
constexpr int kTimerPrescale = 32;
constexpr int kSerialDisable = 1000;
constexpr uint8_t kIntSerial = 0x01, kIntTimer = 0x02, kIntExternal = 0x04;
} // namespace

MB88::MB88(Ports ports, const uint8_t* program, size_t program_size, size_t data_size)
    : ports_(std::move(ports)), program_(program), program_size_(program_size), ram_(data_size, 0) {
    reset();
}

void MB88::reset() {
    pc_ = pa_ = 0;
    sp_.fill(0);
    si_ = a_ = x_ = y_ = 0;
    st_ = 1;
    zf_ = cf_ = vf_ = sf_ = 0;
    pio_ = th_ = tl_ = tp_ = sb_ = 0;
    sb_count_ = 0;
    pending_irq_ = 0;
    in_irq_ = false;
}

void MB88::set_irq(bool state) {
    // Rising edge (logical level) with the external interrupt enabled.
    if (!if_ && state && (pio_ & kIntExternal)) pending_irq_ |= kIntExternal;
    if_ = state ? 1 : 0;
}

void MB88::set_tc(bool state) {
    // A falling edge counts, when the external clock drives the timer.
    if (ctr_ && !state && (pio_ & 0x40)) increment_timer();
    ctr_ = state ? 1 : 0;
}

void MB88::write_pla(uint8_t index) {
    const uint8_t shift = (index & 0x10) ? 4 : 0;
    const uint8_t mask = uint8_t(0x0F << shift);
    o_output_ = uint8_t((o_output_ & ~mask) | ((index << shift) & mask));
    if (ports_.write_o) ports_.write_o(o_output_, mask);
}

void MB88::pio_enable(uint8_t v) {
    if ((pio_ ^ v) & 0x30) sb_count_ = 0;
    pio_ = v;
}

void MB88::increment_timer() {
    tl_ = (tl_ + 1) & 0x0F;
    if (tl_ == 0) {
        th_ = (th_ + 1) & 0x0F;
        if (th_ == 0) {
            vf_ = 1;
            pending_irq_ |= kIntTimer;
        }
    }
}

void MB88::serial_tick() {
    // The serial clock: one bit a machine cycle; nothing is wired to SI.
    if (sb_count_ >= kSerialDisable) return;
    ++sb_count_;
    if (!sf_) {
        sb_ = uint8_t(sb_ >> 1);
        if (sb_count_ >= 4) {
            sf_ = 1;
            pending_irq_ |= kIntSerial;
        }
    }
}

int MB88::burn(int cycles) {
    int used = cycles;
    if (pio_ & 0x80) {
        tp_ = uint8_t(tp_ + cycles);
        while (tp_ >= kTimerPrescale) {
            tp_ = uint8_t(tp_ - kTimerPrescale);
            increment_timer();
        }
    }
    if ((pio_ & 0x30) == 0x20)
        for (int k = 0; k < cycles; ++k) serial_tick();
    if (!in_irq_ && (pending_irq_ & pio_)) {
        in_irq_ = true;
        sp_[si_] = uint16_t(pc() | (cf_ & 1) << 15 | (zf_ & 1) << 14 | (st_ & 1) << 13);
        si_ = (si_ + 1) & 3;
        if (pending_irq_ & pio_ & kIntExternal)
            pc_ = 0x02;
        else if (pending_irq_ & pio_ & kIntTimer)
            pc_ = 0x04;
        else
            pc_ = 0x06;
        pa_ = 0;
        st_ = 1;
        pending_irq_ = 0;
        used += burn(3);
    }
    return used;
}

int MB88::step() {
    const uint8_t opcode = op(pc());
    inc_pc();
    int oc = 1;
    uint8_t arg;
    auto st_c = [&](int v) { st_ = (v & 0x10) ? 0 : 1; };
    auto st_z = [&](int v) { st_ = v == 0 ? 0 : 1; };
    auto upd_cf = [&](int v) { cf_ = (v & 0x10) ? 1 : 0; };
    auto upd_zf = [&](int v) { zf_ = v != 0 ? 0 : 1; };
    auto rr = [&](int port) { return ports_.read_r ? uint8_t(ports_.read_r(port) & 0x0F) : uint8_t(0); };
    auto wrr = [&](int port, uint8_t v) {
        if (ports_.write_r) ports_.write_r(port, v & 0x0F);
    };

    switch (opcode) {
    case 0x00: st_ = 1; break;                                     // nop
    case 0x01: write_pla(uint8_t((cf_ & 1) << 4 | a_)); st_ = 1; break; // outO
    case 0x02: if (ports_.write_p) ports_.write_p(a_); st_ = 1; break;   // outP
    case 0x03: wrr(y_ & 3, a_); st_ = 1; break;                   // outR
    case 0x04: y_ = a_; st_ = 1; break;                           // tay
    case 0x05: th_ = a_; st_ = 1; break;                          // tath
    case 0x06: tl_ = a_; st_ = 1; break;                          // tatl
    case 0x07: sb_ = a_; st_ = 1; break;                          // tas
    case 0x08: { int v = y_ + 1; st_c(v); y_ = v & 0x0F; upd_zf(y_); break; } // icy
    case 0x09: { int v = rd(ea()) + 1; st_c(v); v &= 0x0F; upd_zf(v); wr(ea(), uint8_t(v)); break; } // icm
    case 0x0A: { wr(ea(), a_); int v = y_ + 1; st_c(v); y_ = v & 0x0F; upd_zf(y_); break; } // stic
    case 0x0B: arg = rd(ea()); wr(ea(), a_); a_ = arg; upd_zf(a_); st_ = 1; break; // x
    case 0x0C: { int v = (a_ << 1) | (cf_ & 1); st_c(v); cf_ = st_ ^ 1; a_ = v & 0x0F; upd_zf(a_); break; } // rol
    case 0x0D: a_ = rd(ea()); upd_zf(a_); st_ = 1; break;         // l
    case 0x0E: { int v = rd(ea()) + a_ + (cf_ & 1); st_c(v); cf_ = st_ ^ 1; a_ = v & 0x0F; upd_zf(a_); break; } // adc
    case 0x0F: a_ &= rd(ea()); upd_zf(a_); st_ = zf_ ^ 1; break;  // and
    case 0x10: { int v = a_; if ((cf_ & 1) || v > 9) v += 6; st_c(v); cf_ = st_ ^ 1; a_ = v & 0x0F; break; } // daa
    case 0x11: { int v = a_; if ((cf_ & 1) || v > 9) v += 10; st_c(v); cf_ = st_ ^ 1; a_ = v & 0x0F; break; } // das
    case 0x12: a_ = ports_.read_k ? uint8_t(ports_.read_k() & 0x0F) : 0; upd_zf(a_); st_ = 1; break; // inK
    case 0x13: a_ = rr(y_ & 3); upd_zf(a_); st_ = 1; break;      // inR
    case 0x14: a_ = y_; upd_zf(a_); st_ = 1; break;               // tya
    case 0x15: a_ = th_; upd_zf(a_); st_ = 1; break;              // ttha
    case 0x16: a_ = tl_; upd_zf(a_); st_ = 1; break;              // ttla
    case 0x17: a_ = sb_; upd_zf(a_); st_ = 1; break;              // tsa
    case 0x18: { int v = int(y_) - 1; st_c(v & 0xFF); y_ = v & 0x0F; break; } // dcy
    case 0x19: { int v = rd(ea()) - 1; st_c(v & 0xFF); v &= 0x0F; upd_zf(v); wr(ea(), uint8_t(v)); break; } // dcm
    case 0x1A: { wr(ea(), a_); int v = int(y_) - 1; st_c(v & 0xFF); y_ = v & 0x0F; upd_zf(y_); break; } // stdc
    case 0x1B: arg = x_; x_ = a_; a_ = arg; upd_zf(a_); st_ = 1; break; // xx
    case 0x1C: { int v = a_ | (cf_ & 1) << 4; st_c(v << 4); cf_ = st_ ^ 1; a_ = (v >> 1) & 0x0F; upd_zf(a_); break; } // ror
    case 0x1D: wr(ea(), a_); st_ = 1; break;                      // st
    case 0x1E: { int v = rd(ea()) - a_ - (cf_ & 1); st_c(v & 0xFF); cf_ = st_ ^ 1; a_ = v & 0x0F; upd_zf(a_); break; } // sbc
    case 0x1F: a_ |= rd(ea()); upd_zf(a_); st_ = zf_ ^ 1; break;  // or
    case 0x20: arg = rr(y_ >> 2); wrr(y_ >> 2, uint8_t(arg | 1 << (y_ & 3))); st_ = 1; break; // setR
    case 0x21: cf_ = 1; st_ = 1; break;                           // setc
    case 0x22: arg = rr(y_ >> 2); wrr(y_ >> 2, uint8_t(arg & ~(1 << (y_ & 3)))); st_ = 1; break; // rstR
    case 0x23: cf_ = 0; st_ = 1; break;                           // rstc
    case 0x24: arg = rr(y_ >> 2); st_ = (arg & (1 << (y_ & 3))) ? 0 : 1; break; // tstr
    case 0x25: st_ = if_ ^ 1; break;                              // tsti
    case 0x26: st_ = vf_ ^ 1; vf_ = 0; break;                     // tstv
    case 0x27: st_ = sf_ ^ 1; if (sf_) sb_count_ = 0; sf_ = 0; break; // tsts
    case 0x28: st_ = cf_ ^ 1; break;                              // tstc
    case 0x29: st_ = zf_ ^ 1; break;                              // tstz
    case 0x2A: wr(ea(), sb_); upd_zf(sb_); st_ = 1; break;        // sts
    case 0x2B: sb_ = rd(ea()); upd_zf(sb_); st_ = 1; break;       // ls
    case 0x2C:                                                     // rts
        si_ = (si_ - 1) & 3;
        pc_ = sp_[si_] & 0x3F;
        pa_ = (sp_[si_] >> 6) & 0x1F;
        st_ = 1;
        break;
    case 0x2D: a_ = uint8_t((~a_ + 1) & 0x0F); st_z(a_); break;   // neg
    case 0x2E: { int v = rd(ea()) - a_; upd_cf(v & 0xFF); v &= 0x0F; st_z(v); zf_ = st_ ^ 1; break; } // c
    case 0x2F: a_ ^= rd(ea()); st_z(a_); zf_ = st_ ^ 1; break;    // eor
    case 0x30: case 0x31: case 0x32: case 0x33:                    // sbit
        wr(ea(), uint8_t(rd(ea()) | 1 << (opcode & 3))); st_ = 1; break;
    case 0x34: case 0x35: case 0x36: case 0x37:                    // rbit
        wr(ea(), uint8_t(rd(ea()) & ~(1 << (opcode & 3)))); st_ = 1; break;
    case 0x38: case 0x39: case 0x3A: case 0x3B:                    // tbit
        st_ = (rd(ea()) & (1 << (opcode & 3))) ? 0 : 1; break;
    case 0x3C:                                                     // rti
        in_irq_ = false;
        si_ = (si_ - 1) & 3;
        pc_ = sp_[si_] & 0x3F;
        pa_ = (sp_[si_] >> 6) & 0x1F;
        st_ = (sp_[si_] >> 13) & 1;
        zf_ = (sp_[si_] >> 14) & 1;
        cf_ = (sp_[si_] >> 15) & 1;
        break;
    case 0x3D: pa_ = op(pc()) & 0x1F; pc_ = uint8_t(a_ * 4); ++oc; st_ = 1; break; // jpa
    case 0x3E: pio_enable(uint8_t(pio_ | op(pc()))); inc_pc(); ++oc; st_ = 1; break; // en
    case 0x3F: pio_enable(uint8_t(pio_ & ~op(pc()))); inc_pc(); ++oc; st_ = 1; break; // dis
    case 0x40: case 0x41: case 0x42: case 0x43:                    // setD
        wrr(0, uint8_t(rr(0) | 1 << (opcode & 3))); st_ = 1; break;
    case 0x44: case 0x45: case 0x46: case 0x47:                    // rstD
        wrr(0, uint8_t(rr(0) & ~(1 << (opcode & 3)))); st_ = 1; break;
    case 0x48: case 0x49: case 0x4A: case 0x4B:                    // tstD
        st_ = (rr(2) & (1 << (opcode & 3))) ? 0 : 1; break;
    case 0x4C: case 0x4D: case 0x4E: case 0x4F:                    // tba
        st_ = (a_ & (1 << (opcode & 3))) ? 0 : 1; break;
    case 0x50: case 0x51: case 0x52: case 0x53:                    // xd
        arg = rd(opcode & 3); wr(opcode & 3, a_); a_ = arg; upd_zf(a_); st_ = 1; break;
    case 0x54: case 0x55: case 0x56: case 0x57:                    // xyd
        arg = rd((opcode & 3) + 4); wr((opcode & 3) + 4, y_); y_ = arg; upd_zf(y_); st_ = 1; break;
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F: // lxi
        x_ = opcode & 7; upd_zf(x_); st_ = 1; break;
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67: // call
        arg = op(pc());
        inc_pc();
        ++oc;
        if (st_ & 1) {
            sp_[si_] = pc();
            si_ = (si_ + 1) & 3;
            pc_ = arg & 0x3F;
            pa_ = uint8_t((opcode & 7) << 2 | arg >> 6);
        }
        st_ = 1;
        break;
    case 0x68: case 0x69: case 0x6A: case 0x6B: case 0x6C: case 0x6D: case 0x6E: case 0x6F: // jpl
        arg = op(pc());
        inc_pc();
        ++oc;
        if (st_ & 1) {
            pc_ = arg & 0x3F;
            pa_ = uint8_t((opcode & 7) << 2 | arg >> 6);
        }
        st_ = 1;
        break;
    default:
        if (opcode >= 0x70 && opcode <= 0x7F) { // ai
            const int v = (opcode & 0x0F) + a_;
            st_c(v);
            cf_ = st_ ^ 1;
            a_ = v & 0x0F;
            upd_zf(a_);
        } else if (opcode >= 0x80 && opcode <= 0x8F) { // lyi
            y_ = opcode & 0x0F;
            upd_zf(y_);
            st_ = 1;
        } else if (opcode >= 0x90 && opcode <= 0x9F) { // li
            a_ = opcode & 0x0F;
            upd_zf(a_);
            st_ = 1;
        } else if (opcode >= 0xA0 && opcode <= 0xAF) { // cyi
            int v = (opcode & 0x0F) - y_;
            upd_cf(v & 0xFF);
            v &= 0x0F;
            st_z(v);
            zf_ = st_ ^ 1;
        } else if (opcode >= 0xB0 && opcode <= 0xBF) { // ci
            int v = (opcode & 0x0F) - a_;
            upd_cf(v & 0xFF);
            v &= 0x0F;
            st_z(v);
            zf_ = st_ ^ 1;
        } else { // jmp
            if (st_ & 1) pc_ = opcode & 0x3F;
            st_ = 1;
        }
        break;
    }
    return burn(oc);
}

void MB88::save(std::vector<uint8_t>& out) const {
    std::vector<uint8_t> s(kStateSize, 0);
    for (size_t k = 0; k < 64 && k < ram_.size(); ++k) s[k] = ram_[k];
    uint8_t* p = s.data() + 64;
    *p++ = pc_; *p++ = pa_;
    for (uint16_t v : sp_) { *p++ = uint8_t(v); *p++ = uint8_t(v >> 8); }
    *p++ = si_; *p++ = a_; *p++ = x_; *p++ = y_;
    *p++ = st_; *p++ = zf_; *p++ = cf_; *p++ = vf_; *p++ = sf_; *p++ = if_;
    *p++ = pio_; *p++ = th_; *p++ = tl_; *p++ = tp_; *p++ = ctr_; *p++ = sb_;
    *p++ = uint8_t(sb_count_); *p++ = uint8_t(sb_count_ >> 8);
    *p++ = o_output_; *p++ = pending_irq_; *p++ = in_irq_ ? 1 : 0;
    out.insert(out.end(), s.begin(), s.end());
}

bool MB88::load(const uint8_t* s, size_t n) {
    if (n < kStateSize) return false;
    for (size_t k = 0; k < 64 && k < ram_.size(); ++k) ram_[k] = s[k] & 0x0F;
    const uint8_t* p = s + 64;
    pc_ = *p++; pa_ = *p++;
    for (uint16_t& v : sp_) { v = uint16_t(p[0] | p[1] << 8); p += 2; }
    si_ = *p++; a_ = *p++; x_ = *p++; y_ = *p++;
    st_ = *p++; zf_ = *p++; cf_ = *p++; vf_ = *p++; sf_ = *p++; if_ = *p++;
    pio_ = *p++; th_ = *p++; tl_ = *p++; tp_ = *p++; ctr_ = *p++; sb_ = *p++;
    sb_count_ = uint16_t(p[0] | p[1] << 8); p += 2;
    o_output_ = *p++; pending_irq_ = *p++; in_irq_ = *p++ != 0;
    return true;
}

} // namespace ae
