// Fujitsu MB88xx 4-bit microcontroller (MB8843, MB8844): the core of
// Namco's custom I/O chips (51xx: coins and controls, 54xx: noise sounds).
// Behaviour follows MAME's MB88xx core by Ernesto Corvi (BSD-3-Clause, see
// THIRD-PARTY.txt): the same instruction semantics, timer and interrupt
// handling. No ROM data is embedded here: the chips' programs come from
// the player's ROM set.
#pragma once

#include "core/kept.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class MB88 {
public:
    struct Ports {
        std::function<uint8_t()> read_k;                     // K3-K0
        std::function<void(uint8_t value, uint8_t mask)> write_o; // O7-O0 (mask: the half written)
        std::function<void(uint8_t)> write_p;                 // P3-P0
        std::function<uint8_t(int)> read_r;                   // R port group 0-3, 4 bits
        std::function<void(int, uint8_t)> write_r;
    };

    // `program`: 1 KiB (MB8843 / MB8844), data RAM: 64 nibbles.
    MB88(Ports ports, const uint8_t* program, size_t program_size, size_t data_size = 64);

    void set_program(const uint8_t* program, size_t size) {
        program_.set(program);
        program_size_ = size;
    }
    void reset();
    // One instruction, interrupts taken after it: the machine cycles used
    // (one cycle = 6 clocks).
    int step();

    // The /IRQ input (logical level: true = asserted) and the TC timer input.
    void set_irq(bool state);
    void set_tc(bool state);

    static constexpr size_t kStateSize = 64 + 32;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* p, size_t n);

private:
    uint8_t op(uint16_t a) const { return a < program_size_ ? program_[a] : 0; }
    uint8_t rd(int a) const { return size_t(a) < ram_.size() ? ram_[size_t(a)] & 0x0F : 0; }
    void wr(int a, uint8_t v) {
        if (size_t(a) < ram_.size()) ram_[size_t(a)] = v & 0x0F;
    }
    uint16_t pc() const { return uint16_t(pa_ << 6 | pc_); }
    int ea() const { return x_ << 4 | y_; }
    void inc_pc() {
        if (++pc_ >= 0x40) {
            pc_ = 0;
            ++pa_;
        }
    }
    void write_pla(uint8_t index);
    void pio_enable(uint8_t v);
    void increment_timer();
    int burn(int cycles);
    void serial_tick();

    Kept<Ports> ports_;
    KeptPointer<const uint8_t> program_;
    size_t program_size_;
    std::vector<uint8_t> ram_;

    uint8_t pc_ = 0, pa_ = 0;
    std::array<uint16_t, 4> sp_{};
    uint8_t si_ = 0, a_ = 0, x_ = 0, y_ = 0;
    uint8_t st_ = 1, zf_ = 0, cf_ = 0, vf_ = 0, sf_ = 0, if_ = 0;
    uint8_t pio_ = 0, th_ = 0, tl_ = 0, tp_ = 0, ctr_ = 0, sb_ = 0;
    uint16_t sb_count_ = 0;
    uint8_t o_output_ = 0;
    uint8_t pending_irq_ = 0;
    bool in_irq_ = false;
};

} // namespace ae
