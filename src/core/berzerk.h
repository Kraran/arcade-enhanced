// Emulation of the 1980 Stern "Berzerk" board: Z80 at 2.5 MHz, a 256 x 256
// one bit bitmap (224 lines shown) with its "magic RAM" shifter, flipper
// and 74181 ALU for drawing, a colour RAM giving one of 16 colours to each
// 4 x 4 pixel block, the 6840 timer sound effects board and the S14001A
// speech chip ("Intrus alerte ! Intrus alerte !").
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (berzerk.cpp, exidysound.cpp, s14001a.cpp: BSD-3-Clause, see
// THIRD-PARTY.txt). No ROM data is embedded here: the player supplies the
// ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "s14001a.h"
#include "z80.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class Berzerk : public Board {
public:
    static constexpr double kCpuClockHz = 2500000.0;            // 10 MHz / 4
    static constexpr int kCyclesPerLine = 160;                  // 320 pixels at 5 MHz
    static constexpr int kLines = 262;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines; // 41920
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~59.64
    static constexpr int kFirstLine = 32, kScreenWidth = 256, kScreenHeight = 224;

    // The 6840 sound board's sample clock, as MAME runs it: 3.579545 MHz / 2.
    static constexpr int64_t kSfxNum = 3579545, kSfxDen = 5000000; // samples per CPU cycle

    // Loaded image layout.
    static constexpr uint32_t kProgram = 0x0000, kProgramSize = 0x4000; // 0x3800-0x3FFF: empty socket (FF)
    static constexpr uint32_t kSpeech = 0x4000, kSpeechSize = 0x1000;
    static constexpr uint32_t kImageSize = 0x5000;

    Berzerk();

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
    void set_text_language(int lang) override;

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    // Power on tests the RAM (the hidden lines of the bitmap included) for
    // about four seconds: nothing may be written there before the attract
    // mode starts.
    bool booting() const override { return !booted_; }

    // The best scores are the application's (its top 10, its initials
    // page): the game's table of ten is held to the application's list in
    // the attract mode (its "Meilleur Score" page shows them), and full of
    // 999990 during a game, so that the game never asks for initials itself.
    void set_score_list(const std::vector<ScoreEntry>& list) override;

    // Work RAM facts, found on the berzerkf ROM (RC31F). The program keeps
    // its variables in the 32 hidden lines at the top of the bitmap.
    static constexpr uint16_t kTable = 0x4302;     // 10 x (score 3 bytes BCD high first, 3 ASCII letters)
    static constexpr int kTableEntries = 10, kTableEntry = 6;
    static constexpr uint16_t kScores = 0x433E;    // player 1, then player 2: 3 bytes BCD, high first
    static constexpr uint16_t kPlayerUp = 0x4344;  // 1 or 2: the block of the player up (lives at +5)
    static constexpr uint16_t kLives = 0x4349;     // of the player up, the one in play included
    static constexpr uint16_t kOtherLives = 0x4355;
    static constexpr uint16_t kPlayers = 0x4376;   // 1 or 2 in a game
    // High byte of a return address the main loop leaves on the stack:
    // 0x16 in the attract mode (demo, tables, coins), 0x18 in a game (to
    // the end of the initials page).
    static constexpr uint16_t kMode = 0x42F9;
    static constexpr uint8_t kModeAttract = 0x16, kModeGame = 0x18;
    // Credits, kept in the 4-bit battery backed RAM: tens in the high
    // nibble of 0x08A4, units in that of 0x08A5.
    static constexpr uint16_t kCreditTens = 0x08A4, kCreditUnits = 0x08A5;

    // Operator switches (MAME's F2 to F6 banks, active as read by the CPU).
    uint8_t dip_f2 = 0xFC; // colour test off, bonus lives at 5000 and 10000
    uint8_t dip_f3 = 0xBC; // tests off, language French (the berzerkf set)

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The samples of the last frame (6840 clock / 2), for tests.
    const std::vector<float>& frame_sound() const { return sound_; }
    bool speech_busy() const { return speech_.busy(); }
    bool led() const { return led_; }

    // The 6840 timer board (Exidy's design, also on Berzerk).
    struct Sfx {
        struct Timer {
            uint8_t cr = 0;
            uint8_t state = 0;
            uint8_t leftovers = 0;
            uint16_t timer = 0;
            uint16_t counter = 0;
            int32_t clocks = 0;
        };
        Timer t[3];
        int32_t volume[3] = {0, 0, 0};
        uint8_t msb_latch = 0, lsb_latch = 0;
        uint8_t sfxctrl = 0;
        uint8_t phase = 1; // the 6840 clocks every other sample
        uint32_t lfsr_oldxor = 0;
        uint32_t lfsr[4] = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
    };

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in(uint8_t port);
    void out(uint8_t port, uint8_t v);
    void magic_write(uint16_t offset, uint8_t data);
    int vpos() const;           // the line the beam is on now
    void sound_to(int64_t t);   // runs the sound up to this cycle of the frame
    int sfx_sample();
    int noise(int clocks);
    void audio_write(int reg, uint8_t v);
    uint8_t audio_read(int reg);
    void hold_table();

    Z80 cpu_;
    std::vector<uint8_t> rom_;
    std::array<uint8_t, 0x400> ram_{};    // 0x0800-0x0BFF, battery backed
    std::array<uint8_t, 0x2000> video_{}; // 0x4000-0x5FFF
    std::array<uint8_t, 0x800> colour_{}; // 0x8000-0x87FF
    uint8_t magic_control_ = 0, last_shift_ = 0;
    bool intercept_ = false;
    bool irq_enabled_ = false, nmi_enabled_ = false, irq_line_ = false;
    bool led_ = false;
    bool booted_ = false;
    // The application's best scores, as the game's table holds them.
    std::array<uint8_t, kTableEntries * kTableEntry> table_{};
    int64_t t_ = 0;          // cycle of the frame the CPU is at
    uint8_t f4_ = 0xF0, f5_ = 0xF0, f6_ = 0xF0; // coinage: one coin, one credit
    int64_t cycle_debt_ = 0;
    uint64_t frames_ = 0;

    // Sound.
    Sfx sfx_;
    S14001A speech_;
    float speech_gain_ = 0.0f;
    int speech_divisor_ = 16;
    // Times in 1/kSfxNum cycles of the frame: one cycle is kSfxNum, one
    // 6840 sample kSfxDen.
    int64_t sfx_next_ = 0;    // the next 6840 sample
    int64_t speech_next_ = 0; // the next clock edge of the speech chip
    int speech_out_ = 0;
    std::vector<float> sound_;
};

} // namespace ae
