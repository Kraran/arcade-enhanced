// Atari POKEY (C012294) sound chip, as the Atari arcade boards use it: four
// 8-bit audio counters (joinable in pairs), their polynomial noise sources
// (4, 5, 9 and 17 bits), the high-pass filter pairing, the random number
// register and ALLPOT (read by the games as an 8-switch bank). The serial
// port and the keyboard scan are not wired on those boards.
// Ported from MAME's pokey.cpp (BSD-3-Clause; Brad Oliver, Eric Smith,
// Juergen Buchmueller, Couriersud, Mike Saarna), with its RC low-pass
// output stage, so that the sound matches MAME's.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

class Pokey {
public:
    // `clock_hz`: the chip's clock. The output stage: pull-up resistor (ohms),
    // capacitor to ground (farads), reference voltage (MAME's set_output_rc).
    Pokey(double clock_hz, double r_pullup, double cap, double v_ref);

    void reset();
    void write(int reg, uint8_t v);
    uint8_t read(int reg) const;
    // The eight switches read through ALLPOT (inputs of the pot lines).
    uint8_t allpot_inputs = 0;

    // Runs one clock; returns the output stage's voltage (0..1, 1 = silent).
    float step();
    // Each channel alone through the same output stage, as the voltage it
    // takes off the resting level (0 silent), after the last step(): for
    // placing the channels in stereo (their sum is close to the real output).
    const std::array<float, 4>& channel_levels() const { return solo_; }
    // A channel's control register (volume in bits 0-3) and frequency.
    uint8_t audc(int c) const { return ch_[size_t(c & 3)].audc; }
    uint8_t audf(int c) const { return ch_[size_t(c & 3)].audf; }

    static constexpr size_t kStateSize = 64;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* p, size_t n);

private:
    struct Channel {
        uint8_t audf = 0, audc = 0xB0;
        int borrow = 0;
        int counter = 0;
        uint8_t output = 0;
        uint8_t filter_sample = 0;
        void sample() { filter_sample = output; }
        void reset_channel() {
            counter = audf ^ 0xFF;
            borrow = 0;
        }
        void inc(int cycles) {
            counter = (counter + 1) & 0xFF;
            if (counter == 0 && borrow == 0) borrow = cycles;
        }
        bool check_borrow() {
            if (borrow > 0) return --borrow == 0;
            return false;
        }
    };

    void process_channel(int ch);
    void update_raw();

    std::array<Channel, 4> ch_{};
    uint8_t audctl_ = 0, skctl_ = 0;
    uint32_t p4_ = 0, p5_ = 0, p9_ = 0, p17_ = 0;
    int clock_cnt_[2] = {0, 0}; // 64 kHz and 15 kHz prescalers
    uint16_t out_raw_ = 0;      // four 4-bit volumes, the channels that are high
    bool raw_dirty_ = true;
    double filter_ = 0.0;
    std::array<double, 4> solo_filter_{};
    std::array<float, 4> solo_{};

    // Output stage (constant per chip).
    double r_pullup_, cap_, v_ref_, clock_period_;
    std::vector<float> v0_, mult_; // for each out_raw_: target voltage and RC step
};

} // namespace ae
