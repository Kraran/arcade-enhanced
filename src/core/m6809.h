// Motorola 6809 CPU core, the main processor of Sigma's Spiders: every
// documented instruction with its exact cycle count, the three interrupts
// (FIRQ saves only PC and CC), CWAI and SYNC, and the undocumented opcodes
// that repeat a documented one.
// Original implementation for Arcade Enhanced, checked against MAME's 6809 by
// Nathan Woods (BSD-3-Clause, see THIRD-PARTY.txt). No ROM data is embedded
// here.
#pragma once

#include "core/kept.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class M6809 {
public:
    struct Bus {
        std::function<uint8_t(uint16_t)> read;
        std::function<void(uint16_t, uint8_t)> write;
    };

    explicit M6809(Bus bus);

    // Reads the reset vector at FFFE; interrupts masked, DP = 0. The other
    // registers are not touched by the chip; they start at 0 here.
    void reset();

    // Executes one instruction, or takes an interrupt, and returns its cycles.
    // Waiting (CWAI, SYNC) takes one cycle at a time.
    int step();

    // Edge-triggered NMI, ignored until S is loaded (as the chip does).
    void nmi() { nmi_ = nmi_armed_; }
    // Level-triggered lines.
    void set_irq(bool on) { irq_ = on; }
    void set_firq(bool on) { firq_ = on; }

    // The next step takes an interrupt instead of the instruction at pc.
    bool interrupted() const { return nmi_ || (firq_ && !(cc & FF)) || (irq_ && !(cc & IF)); }

    uint8_t a = 0, b = 0, dp = 0, cc = 0x50;
    uint16_t x = 0, y = 0, u = 0, s = 0, pc = 0;
    uint64_t cycles = 0;

    static constexpr uint8_t CF = 0x01, VF = 0x02, ZF = 0x04, NF = 0x08, IF = 0x10, HF = 0x20, FF = 0x40, EF = 0x80;

    uint16_t d() const { return uint16_t(a << 8 | b); }

    // Every register and the pending interrupts (kStateSize bytes).
    static constexpr size_t kStateSize = 23;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* data, size_t size);

private:
    enum Wait : uint8_t { Running = 0, Cwai = 1, Sync = 2 };

    Kept<Bus> bus_;
    bool irq_ = false, firq_ = false, nmi_ = false, nmi_armed_ = false;
    uint8_t wait_ = Running;
    int used_ = 0; // cycles of the instruction under way

    uint8_t rb(uint16_t at) { return bus_.read(at); }
    void wb(uint16_t at, uint8_t v) { bus_.write(at, v); }
    uint16_t rw(uint16_t at) {
        const uint8_t hi = rb(at);
        return uint16_t(hi << 8 | rb(uint16_t(at + 1)));
    }
    void ww(uint16_t at, uint16_t v) {
        wb(at, uint8_t(v >> 8));
        wb(uint16_t(at + 1), uint8_t(v));
    }
    uint8_t fetch() { return rb(pc++); }
    uint16_t fetch16() {
        const uint8_t hi = fetch();
        return uint16_t(hi << 8 | fetch());
    }
    void set_d(uint16_t v) {
        a = uint8_t(v >> 8);
        b = uint8_t(v);
    }

    void flag(uint8_t f, bool on) { cc = on ? uint8_t(cc | f) : uint8_t(cc & ~f); }
    void nz8(uint8_t v) { cc = uint8_t((cc & ~(NF | ZF | VF)) | (v & 0x80 ? NF : 0) | (v ? 0 : ZF)); }
    void nz16(uint16_t v) { cc = uint8_t((cc & ~(NF | ZF | VF)) | (v & 0x8000 ? NF : 0) | (v ? 0 : ZF)); }

    uint16_t indexed();               // adds its cycles to used_
    uint16_t address(int mode);       // 1 direct, 2 indexed, 3 extended
    uint8_t operand8(int mode);       // 0 immediate, or as above
    uint16_t operand16(int mode);
    uint8_t add8(uint8_t l, uint8_t r, int carry);
    uint8_t sub8(uint8_t l, uint8_t r, int carry);
    uint16_t add16(uint16_t l, uint16_t r);
    uint16_t sub16(uint16_t l, uint16_t r);
    uint8_t modify(int op, uint8_t v); // the one operand instructions
    bool condition(int n) const;
    uint16_t get_register(int n, bool wide_first) const;
    void set_register(int n, uint16_t v);
    void push(uint16_t& stack, uint8_t mask);
    void pull(uint16_t& stack, uint8_t mask);
    void vector(uint16_t at, uint8_t masks);
    bool take_interrupt();
    void one_operand(uint8_t op);
    void two_operands(uint8_t op);
    void misc(uint8_t op);
    void page(uint8_t prefix);
};

} // namespace ae
