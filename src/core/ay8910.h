// General Instrument AY-3-8910 sound generator: three square waves, one noise
// and one envelope, and two output ports.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (ay8910.cpp by Couriersud: BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class Ay8910 {
public:
    static constexpr int kClocksPerSample = 8;
    using Levels = std::array<float, 3>; // of its three outputs, 0 silent to 1

    void reset();
    void select(uint8_t v) { chosen_ = v; }
    uint8_t selected() const { return chosen_; }
    void write(uint8_t v);
    uint8_t read() const;

    // The next sample, kClocksPerSample clocks after the one before.
    Levels sample();
    // The same as volumes, 0 (off) to 15, for the boards where each output
    // goes on through a circuit of its own.
    using Volumes = std::array<uint8_t, 3>;
    Volumes sample_volumes();
    // What each volume is on the chip: a resistance, in ohms.
    static const std::array<double, 16> kOhms;

    // What the two ports put out (all ones while they are inputs).
    uint8_t port_a() const { return regs_[7] & 0x40 ? regs_[14] : uint8_t(0xFF); }
    uint8_t port_b() const { return regs_[7] & 0x80 ? regs_[15] : uint8_t(0xFF); }
    const std::array<uint8_t, 16>& registers() const { return regs_; }

    // The level of a volume, 0 to 15, as measured on the chip (then 0 to 1).
    static float level(int volume);

    static constexpr size_t kStateSize = 48;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* p, size_t n);

private:
    int tone_period(int k) const { return regs_[size_t(2 * k)] | (regs_[size_t(2 * k + 1)] & 0x0F) << 8; }

    std::array<uint8_t, 16> regs_{};
    uint8_t chosen_ = 0; // the register, no register of this chip above 15
    std::array<uint16_t, 3> tone_count_{};
    std::array<uint8_t, 3> tone_out_{};
    uint8_t noise_count_ = 0, noise_half_ = 0;
    uint32_t noise_ = 1; // 17 bits
    uint32_t envelope_count_ = 0;
    int8_t envelope_step_ = 0;
    uint8_t envelope_flip_ = 0, envelope_hold_ = 0, envelope_alternate_ = 0, envelope_held_ = 0;
};

} // namespace ae
