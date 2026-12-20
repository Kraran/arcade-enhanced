// Emulation of the 1980 Amstar "Phoenix" board: an 8085 at 2.75 MHz, two
// 32 x 32 layers of 8 x 8 tiles (a background scrolled by one register, a
// foreground over it), two pages of video RAM (one per player), colours
// from two PROMs, and the sound board: two effect generators, a noise
// generator and the MM6221AA melody chip (core/phoenix_sound.h).
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (phoenix.cpp, phoenix_v.cpp by Richard Davies: BSD-3-Clause, see
// THIRD-PARTY.txt). No ROM data is embedded here: the player supplies the
// ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "i8080.h"
#include "phoenix_sound.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class Phoenix : public Board {
public:
    static constexpr double kPixelClockHz = 5500000.0;                  // 11 MHz / 2
    static constexpr double kCpuClockHz = kPixelClockHz / 2.0;           // the 8085 halves its clock
    static constexpr int kCyclesPerLine = 352 / 2;                       // 176
    static constexpr int kLines = 256, kVisibleLines = 208;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines;      // 45056
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame;  // ~61.04
    // The monitor turned a quarter: 256 x 208 on the board, 208 x 256 upright.
    static constexpr int kNativeWidth = 256, kNativeHeight = kVisibleLines;
    static constexpr int kScreenWidth = kNativeHeight, kScreenHeight = kNativeWidth;

    // Loaded image layout.
    static constexpr uint32_t kProgram = 0x0000, kProgramSize = 0x4000;
    static constexpr uint32_t kBgTiles = 0x4000, kFgTiles = 0x5000; // 2 x 2 KiB each (two bit planes)
    static constexpr uint32_t kProms = 0x6000;                       // 2 x 256 x 4 bits
    static constexpr uint32_t kImageSize = 0x6200;

    Phoenix();

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    RomLoadResult load_roms(const std::string& path) override;
    void load_image(const std::vector<uint8_t>& image);
    void reset() override;
    void run_frame() override;
    uint64_t frame_count() const override { return frames_; }

    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override;

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return !booted_; }

    // Work RAM facts, found on the phoenix ROM (offsets in each page).
    static constexpr int kScore1 = 0x381, kScore2 = 0x385, kHiScore = 0x389; // 3 bytes BCD, high first
    static constexpr int kBooted = 0x38C;  // set up by the attract mode (0 at power on)
    static constexpr int kCredits = 0x38F; // BCD, up to 9
    static constexpr int kLives = 0x390;   // of the player up, the one in play included (0: out)
    static constexpr int kPlayers = 0x3A2; // 1 or 2 in a game, 0 in the attract mode
    // Text: the top line is tile column 1 (the board's left edge), read
    // from row 25 (left) to row 0; digits are tiles 0x20-0x29.
    static constexpr int kHiScoreRow = 15; // its first digit; the next ones at rows 14-10
    static constexpr int kCoinRow = 15;    // "COIN 00" in column 2, rows 15-10
    static constexpr uint8_t kDigit0 = 0x20;

    // The credits ("COIN 00") hidden: the launcher inserts the coins.
    bool hide_credit_text = true;

    // Operator switches (MAME's DSW0, bits 0-6): 3 ships, bonus at 3000 and
    // 30000, one coin one credit.
    uint8_t dsw = 0x60;

    // The video RAM page the CPU sees (and the screen shows): 0 or 1.
    int page() const { return page_; }
    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);
    // A page's byte, 0x000-0xFFF (0x000-0x33F the foreground's tiles,
    // 0x800-0xB3F the background's; the rest is work RAM).
    uint8_t page_byte(int page, int offset) const { return vram_[size_t(page)][size_t(offset & 0xFFF)]; }
    uint8_t scroll() const { return scroll_; }
    int palette_bank() const { return palette_bank_; }
    uint64_t odd_ops() const { return cpu_.odd_ops; }
    const PhoenixSound& sound() const { return snd_; }

    // The board's 256 colours (bank, layer, colour group, pixel), as MAME
    // computes them from the PROMs.
    const std::array<uint32_t, 256>& palette() const { return palette_; }

    // The level of the sound in the frame's mix (MAME's speaker level = 1).
    static constexpr float kSoundGain = 1.0f;

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0() const;
    int vpos() const;
    void build_palette();
    void render_native(uint32_t* out) const;

    I8080 cpu_;
    std::vector<uint8_t> rom_;
    std::array<std::array<uint8_t, 0x1000>, 2> vram_{};
    int page_ = 0, palette_bank_ = 0;
    uint8_t scroll_ = 0;
    uint8_t latch_a_ = 0, latch_b_ = 0;
    std::array<uint32_t, 256> palette_{};
    int64_t t_ = 0;          // cycle of the frame the CPU is at (0: the vertical blank starts)
    uint64_t frames_ = 0;
    bool booted_ = false;
    mutable std::vector<uint32_t> picture_; // the last frame, native

    // Sound: the latches as the frame began, and the frame's writes.
    struct SoundWrite {
        int cycle;
        uint8_t latch; // 0: A (0x6000), 1: B (0x6800)
        uint8_t value;
    };
    std::vector<SoundWrite> sound_writes_;
    uint8_t snd_a_ = 0, snd_b_ = 0;
    PhoenixSound snd_;
    double effect_step_ = 0.0, noise_step_ = 0.0, melody_step_ = 0.0;
    double last_[3] = {0.0, 0.0, 0.0}; // each part's last output sample
    double dc_ = 0.0; // the amplifier's coupling (a few hertz): the noise and the melody are one sided
};

} // namespace ae
