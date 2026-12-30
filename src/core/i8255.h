// Intel 8255 PPI: three 8-bit ports, the third in two halves, each of the
// four set as inputs or outputs by a control word. Only its plain mode (0),
// the one Konami's boards use. Behaviour follows MAME's i8255.cpp (Curt Coder:
// BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstdint>

namespace ae {

class I8255 {
public:
    // What each port puts out: all ones where it is an input.
    uint8_t a() const { return control_ & 0x10 ? uint8_t(0xFF) : out_[0]; }
    uint8_t b() const { return control_ & 0x02 ? uint8_t(0xFF) : out_[1]; }
    uint8_t c() const { return uint8_t(out_[2] | c_inputs()); }

    void reset() { set_mode(0x9B); } // three inputs

    // Registers 0-3: ports A, B, C, control. `pins` is what is wired to the port.
    uint8_t read(int reg, uint8_t pins) const {
        switch (reg & 3) {
        case 0: return control_ & 0x10 ? pins : out_[0];
        case 1: return control_ & 0x02 ? pins : out_[1];
        case 2: return uint8_t((pins & c_inputs()) | (out_[2] & ~c_inputs()));
        default: return control_;
        }
    }

    void write(int reg, uint8_t v) {
        reg &= 3;
        if (reg < 3) out_[size_t(reg)] = v;
        else if (v & 0x80) set_mode(v);
        else out_[2] = uint8_t((out_[2] & ~(1 << (v >> 1 & 7))) | (v & 1) << (v >> 1 & 7)); // one bit of port C
    }

    template <class Ar> void visit(Ar& ar) {
        ar.number(control_, 1);
        for (uint8_t& v : out_) ar.number(v, 1);
    }

private:
    uint8_t c_inputs() const { return uint8_t((control_ & 0x08 ? 0xF0 : 0) | (control_ & 0x01 ? 0x0F : 0)); }
    void set_mode(uint8_t v) {
        control_ = v;
        out_ = {}; // a new mode clears the outputs
    }

    uint8_t control_ = 0x9B;
    std::array<uint8_t, 3> out_{};
};

} // namespace ae
