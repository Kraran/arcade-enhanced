// Intel MCS-48 microcontroller (8035, and the Fujitsu MB8884 of Donkey
// Kong's sound board): 8-bit accumulator, 64 bytes of RAM with two register
// banks and the stack in it, a timer / counter, external program memory.
// Behaviour follows MAME's MCS-48 core by Aaron Giles (BSD-3-Clause, see
// THIRD-PARTY.txt): the same instruction timings, timer and interrupts. The
// 8243 expander instructions, which no supported board uses, do nothing.
// No ROM data is embedded here.
#pragma once

#include "core/kept.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class MCS48 {
public:
    struct Bus {
        std::function<uint8_t(uint16_t)> program;    // 12-bit address
        std::function<uint8_t(uint8_t)> ext_read;     // MOVX A,@R (INS A,BUS reads at 0)
        std::function<void(uint8_t, uint8_t)> ext_write;
        std::function<uint8_t(int)> port_read;        // the pins of P1 or P2
        std::function<void(int, uint8_t)> port_write; // P1 or P2
        std::function<bool(int)> test;                // T0, T1
    };

    explicit MCS48(Bus bus);

    void reset();
    // One instruction, the interrupts taken before it: the machine cycles
    // used (one cycle = 15 clocks).
    int step();

    // The /INT input (logical level: true = asserted).
    void set_irq(bool state) { irq_ = state; }

    uint16_t pc() const { return pc_; }
    uint64_t odd_ops() const { return odd_ops_; } // instructions the chip does not have

    static constexpr size_t kRamSize = 64;
    void save(std::vector<uint8_t>& out) const;
    static constexpr size_t kStateSize = kRamSize + 13;
    bool load(const uint8_t* p, size_t n);

private:
    static constexpr uint8_t kCarry = 0x80, kAux = 0x40, kF0 = 0x20, kBank = 0x10;

    uint8_t fetch() {
        const uint8_t v = bus_.program(pc_);
        pc_ = uint16_t(((pc_ + 1) & 0x7FF) | (pc_ & 0x800));
        return v;
    }
    uint8_t& reg(int n) { return ram_[size_t((psw_ & kBank ? 24 : 0) + n)]; }
    uint8_t& at(int n) { return ram_[size_t(reg(n) & (kRamSize - 1))]; } // @R0, @R1
    void burn(int cycles);
    void add(uint8_t v, int carry);
    void jump(uint16_t address);
    void call(uint16_t address);
    void jump_if(bool taken);
    void pull(bool with_psw);
    void take_interrupts();

    Kept<Bus> bus_;
    std::array<uint8_t, kRamSize> ram_{};
    uint16_t pc_ = 0;
    uint8_t a_ = 0, psw_ = 0, p1_ = 0xFF, p2_ = 0xFF;
    uint8_t timer_ = 0, prescaler_ = 0, t1_history_ = 0;
    enum : uint8_t { kStopped = 0, kTimer = 1, kCounter = 2 };
    uint8_t counting_ = kStopped;
    bool f1_ = false, a11_ = false;
    bool irq_ = false, in_irq_ = false, irq_enabled_ = false;
    bool timer_irq_enabled_ = false, timer_overflow_ = false, timer_flag_ = false;
    uint16_t prev_pc_ = 0;
    bool irq_polled_ = false; // JNI just looked at /INT (see take_interrupts)
    int used_ = 0;
    uint64_t odd_ops_ = 0;
};

} // namespace ae
