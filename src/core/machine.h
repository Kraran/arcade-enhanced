// Emulation of the 1978 8080 "invaders" arcade board (Midway/Taito hardware).
// The program ROM is never embedded: it is supplied at runtime by the user.
#pragma once

#include "board.h"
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

// Operator settings (DIP switches on the real board).
struct DipSwitches {
    int lives = 3;            // 3, 4, 5 or 6
    bool bonus_at_1000 = false; // false: extra life at 1500 points
    bool coin_info = true;      // show coin info in attract mode
};

class Machine : public Board {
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

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    // `rom` must be exactly 8 KiB, mapped at 0x0000.
    void load_rom(const std::vector<uint8_t>& rom);
    RomLoadResult load_roms(const std::string& path) override;
    void reset() override;

    // Runs one complete video frame (both interrupts).
    void run_frame() override;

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
    int high_score() const override;
    void set_high_score(int score) override;

    // Work RAM read by the application (side panel, launcher, scores).
    static constexpr uint16_t kGameMode = 0x20EF;   // 0: attract mode, 1: game running
    static constexpr uint16_t kCredits = 0x20EB;    // BCD
    static constexpr uint16_t kTwoPlayers = 0x20CE; // non zero: 2 player game
    static constexpr uint16_t kPlayerUp = 0x2067;   // 0x21: player 1, 0x22: player 2
    static constexpr uint16_t kScore1 = 0x20F8;     // BCD, low byte first
    static constexpr uint16_t kScore2 = 0x20FC;
    static constexpr uint16_t kReserve1 = 0x21FF;   // cannons still to come out
    static constexpr uint16_t kReserve2 = 0x22FF;
    bool game_running() const override { return peek(kGameMode) != 0; }
    int credits() const override;
    int players() const override { return peek(kTwoPlayers) ? 2 : 1; }
    int current_player() const override { return peek(kPlayerUp) == 0x22 ? 1 : 0; }
    int score(int player) const override;
    // The RAM holds the reserve cannons; the one in play counts as one more.
    int lives() const override { return reserve(current_player()) + 1; }
    int reserve(int player) const { return peek(player ? kReserve2 : kReserve1); }

    // Full machine state (RAM, CPU, video latch, I/O). ROM is not included.
    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;
    bool copy_from(const Board& other) override;

    // White on black: the application colours the picture itself (render_mono).
    void render_rgb(uint32_t* out) const override;

    // Converts the last displayed frame (VRAM as the beam saw it, row by row)
    // to an upright 224x256 image, one byte per pixel (0 or 1).
    void render_mono(std::array<uint8_t, kScreenWidth * kScreenHeight>& out) const;

    uint64_t frame_count() const override { return frames_; }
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
