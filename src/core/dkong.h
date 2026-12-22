// Emulation of the 1981 Nintendo "Donkey Kong" board (TKG-04): a Z80 at
// 3.072 MHz, a 32 x 32 layer of 8 x 8 tiles, 16 x 16 sprites copied to the
// video board by a DMA chip (8257), colours from three PROMs, and a sound
// board: an 8035 microcontroller playing tunes on a DAC, and three analog
// effects (core/dkong_sound.h).
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (dkong.cpp, dkong_v.cpp, dkong_a.cpp by Couriersud: BSD-3-Clause,
// see THIRD-PARTY.txt). No ROM data is embedded here: the player supplies
// the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "dkong_sound.h"
#include "game_text.h"
#include "mcs48.h"
#include "z80.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class DonkeyKong : public Board {
public:
    static constexpr double kPixelClockHz = 61440000.0 / 10.0;
    static constexpr double kCpuClockHz = kPixelClockHz / 2.0;           // 3.072 MHz
    static constexpr int kCyclesPerLine = 384 / 2;                       // 192
    static constexpr int kLines = 264, kFirstLine = 16, kEndLine = 240;  // the visible ones
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines;      // 50688
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame;  // ~60.61
    // The sound processor: 6 MHz / 15 = 400 kHz, 25 machine cycles for 192 of the Z80.
    static constexpr int kSoundCycles = 25, kSoundPer = 192;
    // The analog circuit: 48 kHz, one sample every 64 cycles, 792 a frame.
    static constexpr int kCyclesPerSample = 64, kSamplesPerFrame = kCyclesPerFrame / kCyclesPerSample;
    // The monitor turned a quarter: 256 x 224 on the board, 224 x 256 upright.
    static constexpr int kNativeWidth = 256, kNativeHeight = kEndLine - kFirstLine;
    static constexpr int kScreenWidth = kNativeHeight, kScreenHeight = kNativeWidth;

    // Loaded image layout.
    static constexpr uint32_t kProgram = 0x0000, kProgramSize = 0x4000;
    static constexpr uint32_t kSoundProgram = 0x4000, kTunes = 0x4800; // 2 KiB each
    static constexpr uint32_t kTiles = 0x5000;                          // 2 x 2 KiB (two bit planes)
    static constexpr uint32_t kSprites = 0x6000;                        // 4 x 2 KiB
    static constexpr uint32_t kProms = 0x8000;                          // palette low, high; tile colours
    static constexpr uint32_t kImageSize = 0x8300;

    DonkeyKong();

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
    // The application's scores, with those the game starts with below them,
    // in the table of the attract mode.
    void set_score_list(const std::vector<ScoreEntry>& list) override;
    void set_text_language(int lang) override;

    // The coins: the launcher inserts them. "CREDIT 00" is hidden, and in the
    // attract mode "INSERT COIN" and its prices become how to start a game.
    bool hide_credit_text = true;
    // The attract mode asks for a coin now (the keys below are shown).
    bool start_prompt() const;
    // The names of the keys or buttons that start a game (capitals, digits).
    void set_start_keys(const std::string& p1, const std::string& p2);

    // Operator switches (MAME's DSW0): bits 0-1 lives (3-6), 2-3 the extra
    // life (7000, 10000, 15000, 20000), 4-6 coins, 7 upright cabinet.
    uint8_t dsw = 0x80;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);
    // The tile at upright column cx (0-27) and line cy (0-31).
    uint8_t tile(int cx, int cy) const { return vram_[cell(cx, cy)]; }
    // The same as shown: the texts hidden, replaced or translated.
    uint16_t shown_tile(int cx, int cy) { return shown_codes()[cell(cx, cy)]; }
    const TileText& texts() const { return text_; }
    const std::array<uint32_t, 256>& palette() const { return palette_; }
    // The sound samples of the last frame (48 kHz), for the tests.
    const std::vector<float>& samples() const { return samples_; }
    uint8_t stick() const { return joy_; } // the direction sent: 1 right, 2 left, 4 up, 8 down
    uint64_t sound_odd_ops() const { return sound_cpu_.odd_ops(); }

private:
    static constexpr size_t cell(int cx, int cy) { return size_t((29 - cx) * 32 + cy); }
    bool reads(int cx, int cy, const char* text) const;
    const std::vector<uint16_t>& shown_codes();
    void refresh_texts();
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0() const;
    uint8_t in2() const;
    void update_joystick();
    void build_palette();
    void dma();
    void run_sound(int64_t until);
    uint8_t tune_byte(uint8_t addr) const;
    uint8_t sound_p2() const;
    void draw_lines(int64_t until);
    void draw_row(int y, uint32_t* dst);
    void draw_all();

    Z80 cpu_;
    MCS48 sound_cpu_;
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> tiles_;   // 256 x 64 pixels, then the letters of text_.extra
    std::vector<uint8_t> sprites_; // 128 x 256 pixels
    std::array<uint32_t, 256> palette_{};
    std::array<uint8_t, 0xC00> ram_{};
    std::array<uint8_t, 0x400> sprite_ram_{};
    std::array<uint8_t, 0x400> vram_{};
    bool nmi_on_ = false;
    int sprite_bank_ = 0, palette_bank_ = 0;
    int64_t t_ = 0; // cycle of the frame the Z80 is at (0: the vertical blank starts)
    uint64_t frames_ = 0;
    std::vector<uint32_t> picture_; // on the board's side, drawn as the beam goes
    int lines_done_ = 0;            // of the frame, from the start of the vertical blank

    // The texts, for the game language (game_text.h), and the codes shown,
    // made again when the video RAM changes.
    TileText text_;
    std::array<std::string, 2> start_keys_{"1", "2"};
    std::vector<uint16_t> codes_, colour_of_;
    bool codes_old_ = true, codes_hidden_ = true;

    bool booted_ = false;
    uint8_t joy_ = 0, joy_held_ = 0; // the 4-way stick: the direction sent, those held

    // The 8257 DMA chip: channel 0 reads the sprites, channel 1 writes them.
    std::array<uint16_t, 4> dma_addr_{}, dma_count_{};
    uint8_t dma_mode_ = 0;
    bool dma_high_ = false, dma_request_ = false;

    // The sound board.
    uint8_t tune_ = 0;         // the command latch (3D)
    uint8_t sound_latch_ = 0;  // 6H: bits 0-2 the effects, 3-5 to the 8035
    uint8_t p2_ = 0xFF;        // the 8035's P2
    int64_t sound_t_ = 0;      // its cycle x 192, on the frame's clock x 25
    int sample_at_ = 0;        // the samples made in this frame
    DonkeyKongSound snd_;
    std::vector<float> samples_;
    float last_sample_ = 0.0f; // of the frame before, for the resampling
};

} // namespace ae
