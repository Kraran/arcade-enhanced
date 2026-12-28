// Motorola 6821 PIA: two 8-bit ports with their direction registers, two
// input lines that raise interrupts (C1) and two that can also be outputs
// (C2). The Spiders board has four. Behaviour follows MAME's 6821pia.cpp
// (Couriersud and others: BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

class Pia6821 {
public:
    struct Side {
        uint8_t out = 0, ddr = 0, ctl = 0;
        bool c1 = false, c2 = false;       // the input lines, as last seen
        bool c2_out = false;               // the output, when C2 is one
        bool flag1 = false, flag2 = false; // an edge was seen
    };

    void reset() {
        const bool a1 = a.c1, a2 = a.c2, b1 = b.c1, b2 = b.c2;
        a = b = Side{};
        a.c1 = a1;
        a.c2 = a2;
        b.c1 = b1;
        b.c2 = b2;
    }

    bool data_selected(const Side& s) const { return s.ctl & 0x04; }

    // The registers, 0-3: data or direction A, control A, data or direction B,
    // control B. `pins` is what is wired to the port being read.
    uint8_t read_port_a(uint8_t pins) {
        if (!data_selected(a)) return a.ddr;
        a.flag1 = a.flag2 = false;
        // CA2 as a read strobe.
        if ((a.ctl & 0x30) == 0x20) a.c2_out = a.ctl & 0x08;
        return uint8_t((a.out & a.ddr) | (pins & ~a.ddr));
    }
    uint8_t read_port_b(uint8_t pins) {
        if (!data_selected(b)) return b.ddr;
        if (b.flag1 && (b.ctl & 0x38) == 0x20) b.c2_out = true; // the write strobe ends
        b.flag1 = b.flag2 = false;
        return uint8_t((b.out & b.ddr) | (pins & ~b.ddr));
    }
    static uint8_t read_control(const Side& s) {
        return uint8_t(s.ctl | (s.flag1 ? 0x80 : 0) | (s.flag2 && !(s.ctl & 0x20) ? 0x40 : 0));
    }
    void write_port_a(uint8_t v) { (data_selected(a) ? a.out : a.ddr) = v; }
    void write_port_b(uint8_t v) {
        (data_selected(b) ? b.out : b.ddr) = v;
        // CB2 as a write strobe.
        if (data_selected(b) && (b.ctl & 0x30) == 0x20) b.c2_out = b.ctl & 0x08;
    }
    static void write_control(Side& s, uint8_t v) {
        s.ctl = v & 0x3F;
        if (v & 0x20) s.c2_out = v & 0x10 ? bool(v & 0x08) : true;
    }

    // The levels of the port's pins as outputs; inputs read as `idle`.
    static uint8_t output(const Side& s, uint8_t idle) { return uint8_t((s.out & s.ddr) | (idle & ~s.ddr)); }

    static void set_c1(Side& s, bool on) {
        if (on != s.c1 && on == bool(s.ctl & 0x02)) s.flag1 = true;
        s.c1 = on;
    }
    static void set_c2(Side& s, bool on) {
        if (!(s.ctl & 0x20) && on != s.c2 && on == bool(s.ctl & 0x10)) s.flag2 = true;
        s.c2 = on;
    }

    static bool irq(const Side& s) { return (s.flag1 && (s.ctl & 0x01)) || (s.flag2 && (s.ctl & 0x28) == 0x08); }

    Side a, b;

    static constexpr size_t kStateSize = 8;
    void save(std::vector<uint8_t>& out) const {
        for (const Side* s : {&a, &b}) {
            out.push_back(s->out);
            out.push_back(s->ddr);
            out.push_back(s->ctl);
            out.push_back(uint8_t(int(s->c1) | s->c2 << 1 | s->c2_out << 2 | s->flag1 << 3 | s->flag2 << 4));
        }
    }
    void load(const uint8_t* p) {
        for (Side* s : {&a, &b}) {
            s->out = p[0];
            s->ddr = p[1];
            s->ctl = p[2] & 0x3F;
            s->c1 = p[3] & 1;
            s->c2 = p[3] & 2;
            s->c2_out = p[3] & 4;
            s->flag1 = p[3] & 8;
            s->flag2 = p[3] & 16;
            p += 4;
        }
    }
};

} // namespace ae
