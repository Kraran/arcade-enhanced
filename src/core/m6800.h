// Motorola 6800 CPU core, as in the 6802 of the Spiders sound board (whose
// 128 bytes of RAM belong to the board here): every documented instruction
// with its cycle count, IRQ, NMI and WAI.
// Original implementation for Arcade Enhanced, checked against MAME's 6800 by
// Aaron Giles and others (BSD-3-Clause, see THIRD-PARTY.txt). No ROM data is
// embedded here.
#pragma once

#include "core/kept.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class M6800 {
public:
    struct Bus {
        std::function<uint8_t(uint16_t)> read;
        std::function<void(uint16_t, uint8_t)> write;
    };

    explicit M6800(Bus bus);

    // Reads the reset vector at FFFE; interrupts masked.
    void reset();

    // Executes one instruction, or takes an interrupt, and returns its cycles.
    // Waiting (WAI) takes one cycle at a time.
    int step();

    void nmi() { nmi_ = true; }          // edge-triggered
    void set_irq(bool on) { irq_ = on; } // level-triggered

    uint8_t a = 0, b = 0, cc = 0xD0;
    uint16_t x = 0, s = 0, pc = 0;
    uint64_t cycles = 0;

    static constexpr uint8_t CF = 0x01, VF = 0x02, ZF = 0x04, NF = 0x08, IF = 0x10, HF = 0x20;

    // Every register and the pending interrupts (kStateSize bytes).
    static constexpr size_t kStateSize = 18;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* data, size_t size);

private:
    Kept<Bus> bus_;
    bool irq_ = false, nmi_ = false, waiting_ = false;
    bool hold_ = false; // CLI and TAP: no interrupt before the next instruction

    uint8_t rb(uint16_t at) { return bus_.read(at); }
    void wb(uint16_t at, uint8_t v) { bus_.write(at, v); }
    uint16_t rw(uint16_t at) {
        const uint8_t hi = rb(at);
        return uint16_t(hi << 8 | rb(uint16_t(at + 1)));
    }
    uint8_t fetch() { return rb(pc++); }
    uint16_t fetch16() {
        const uint8_t hi = fetch();
        return uint16_t(hi << 8 | fetch());
    }
    void push(uint8_t v) { wb(s--, v); }
    uint8_t pull() { return rb(++s); }
    void push16(uint16_t v) {
        push(uint8_t(v));
        push(uint8_t(v >> 8));
    }
    uint16_t pull16() {
        const uint8_t hi = pull();
        return uint16_t(hi << 8 | pull());
    }
    void push_all();

    void flag(uint8_t f, bool on) { cc = on ? uint8_t(cc | f) : uint8_t(cc & ~f); }
    void nz(uint8_t v) { cc = uint8_t((cc & ~(NF | ZF | VF)) | (v & 0x80 ? NF : 0) | (v ? 0 : ZF)); }
    void nz16(uint16_t v) { cc = uint8_t((cc & ~(NF | ZF | VF)) | (v & 0x8000 ? NF : 0) | (v ? 0 : ZF)); }

    uint16_t address(int mode); // 1 direct, 2 indexed, 3 extended
    uint8_t add(uint8_t l, uint8_t r, int carry);
    uint8_t sub(uint8_t l, uint8_t r, int carry);
    uint8_t modify(int op, uint8_t v);
    void one_operand(uint8_t op);
    void two_operands(uint8_t op);
    void misc(uint8_t op);
};

} // namespace ae
