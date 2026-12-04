// Emulation of the 1978 8080 "invaders" arcade board (Midway/Taito hardware).
// The program ROM is never embedded: it is supplied at runtime by the user.
#pragma once

#include "i8080.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

// A write to a sound port, timestamped in CPU cycles from the start of the frame.
struct SoundEvent {
    uint32_t cycle;
    uint8_t port; // 3 or 5
    uint8_t value;
};

// Logical inputs, independent from keyboard or gamepad.
struct Inputs {
    bool coin = false;
    bool start1 = false;
    bool start2 = false;
    bool p1_left = false, p1_right = false, p1_fire = false;
    bool p2_left = false, p2_right = false, p2_fire = false;
    bool tilt = false;
};

// Operator settings (DIP switches on the real board).
struct DipSwitches {
    int lives = 3;            // 3, 4, 5 or 6
    bool bonus_at_1000 = false; // false: extra life at 1500 points
    bool coin_info = true;      // show coin info in attract mode
};

class Machine {
public:
    // Timing of the original board.
    static constexpr double kCpuClockHz = 19968000.0 / 10.0;   // 1.9968 MHz
    static constexpr int kCyclesPerLine = 128;                 // 320 pixels / 2.5
    static constexpr int kTotalLines = 262;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kTotalLines; // 33536
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame;  // ~59.54
    static constexpr int kMidScreenLine = 96;
    static constexpr int kVblankLine = 224;

    // Display, as seen by the player (monitor rotated 90 degrees).
    static constexpr int kScreenWidth = 224;
    static constexpr int kScreenHeight = 256;

    static constexpr uint16_t kRomSize = 0x2000;

    Machine();

    // `rom` must be exactly 8 KiB, mapped at 0x0000.
    void load_rom(const std::vector<uint8_t>& rom);
    void reset();

    // Runs one complete video frame (both interrupts).
    void run_frame();

    Inputs inputs;
    DipSwitches dips;

    // Sound trigger state, latched from the last writes to ports 3 and 5.
    uint8_t sound_port3() const { return sound3_; }
    uint8_t sound_port5() const { return sound5_; }
    // Every write to ports 3 and 5 during the last frame, in order.
    const std::vector<SoundEvent>& sound_events() const { return sound_events_; }

    // Raw memory access (RAM, VRAM) for renderers and tools. Read only by design.
    uint8_t peek(uint16_t addr) const { return mem_[addr & 0x3FFF]; }
    const uint8_t* vram() const { return &mem_[0x2400]; }
    // Writes RAM (ROM is ignored). Used to restore the saved high score.
    void poke(uint16_t addr, uint8_t v) { write(addr, v); }

    // High score kept by the game in RAM, as 4 BCD digits (0..9990).
    static constexpr uint16_t kHiScoreLo = 0x20F4;
    static constexpr uint16_t kHiScoreHi = 0x20F5;
    int high_score() const;
    void set_high_score(int score);

    // Full machine state (RAM, CPU, video latch, I/O). ROM is not included.
    std::vector<uint8_t> save_state() const;
    bool load_state(const std::vector<uint8_t>& data);

    // Converts the last displayed frame (VRAM as the beam saw it, row by row)
    // to an upright 224x256 image, one byte per pixel (0 or 1).
    void render_mono(std::array<uint8_t, kScreenWidth * kScreenHeight>& out) const;

    uint64_t frame_count() const { return frames_; }
    const I8080& cpu() const { return cpu_; }

private:
    std::array<uint8_t, 0x4000> mem_{};
    I8080 cpu_;
    uint16_t shift_reg_ = 0;
    uint8_t shift_amount_ = 0;
    uint8_t sound3_ = 0, sound5_ = 0;
    uint64_t frames_ = 0;
    int64_t cycle_debt_ = 0;
    std::array<uint8_t, 0x1C00> display_{}; // VRAM rows latched as the beam scanned them
    std::vector<SoundEvent> sound_events_;
    int64_t frame_cycle_ = 0;
    uint8_t pending_irq_ = 0; // RST opcode held on the bus until accepted

    uint8_t read(uint16_t addr) const;
    void write(uint16_t addr, uint8_t v);
    uint8_t port_in(uint8_t port) const;
    void port_out(uint8_t port, uint8_t v);
    void run_until(int64_t target_cycle_in_frame);
};

} // namespace ae
