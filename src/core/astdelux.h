// Emulation of the 1980 Atari "Asteroids Deluxe" board: 6502 at 1.512 MHz,
// the Digital Vector Generator drawing on an X-Y monitor, a POKEY for most
// sounds (and the random numbers), the analog thrust and explosion sounds
// of Asteroids, and the ER2055 EAROM that keeps the high score table.
// Original implementation for Arcade Enhanced. No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "asteroids_sound.h"
#include "m6502.h"
#include "pokey.h"
#include "vector.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class AsteroidsDeluxe : public Board {
public:
    static constexpr double kMasterHz = 12096000.0;
    static constexpr double kCpuClockHz = kMasterHz / 8.0;            // 1.512 MHz
    static constexpr int kCyclesPerNmi = 4096 * 12 / 8;               // 3 kHz / 12: 6144 cycles
    static constexpr int kCyclesPerFrame = kCyclesPerNmi * 4;         // the game draws every 4 NMIs
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~61.52
    // The picture, in DVG units: what the monitor shows of the DVG's square
    // of 1024, as MAME frames it (x from -10 to 1034, y from 906 down to
    // 118), 4:3.
    static constexpr int kScreenWidth = 1044, kScreenHeight = 788, kLeftX = -10, kTopY = 906;
    // Sound samples: the POKEY's clock / 32.
    static constexpr int kSoundDivider = 32;
    static constexpr double kSoundRate = kCpuClockHz / kSoundDivider; // 47250 Hz

    // Loaded image: the program and vector ROMs where the CPU sees them;
    // the DVG's state PROM (not needed by this model) at 0.
    static constexpr uint32_t kImageSize = 0x8000;

    // Work RAM of the game program (read by the application), checked on
    // the real ROM (rev 3).
    static constexpr uint16_t kPlayers = 0x22;  // 0: no game, else 1 or 2
    static constexpr uint16_t kCredits = 0x8C;  // binary
    static constexpr uint16_t kScore1 = 0x62;   // 3 bytes BCD, low byte first
    static constexpr uint16_t kScore2 = 0x65;
    static constexpr uint16_t kLives1 = 0x6F;   // ships, the one in play included
    static constexpr uint16_t kLives2 = 0x70;
    // The EAROM holds the high score table: entries of 7 bytes (score BCD
    // low byte first, three letters, a check byte), best first.
    static constexpr int kEaromEntry = 7;

    AsteroidsDeluxe();

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    RomLoadResult load_roms(const std::string& path) override;
    void load_image(const std::vector<uint8_t>& image);
    void reset() override;
    void run_frame() override;
    uint64_t frame_count() const override { return frames_; }

    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;

    // A plain picture of the vectors (one pixel lines), for screenshots
    // without the application's renderer and for the tests.
    void render_rgb(uint32_t* out) const override;
    const VectorList* vectors() const override { return &shown_; }
    void mix_sound(float* out, int frames, int rate) override;
    void set_stereo(float width) override { stereo_ = width < 0.0f ? 0.0f : width > 1.0f ? 1.0f : width; }

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return frames_ < 2; }
    // The game has its own high score table, with the initials, which it
    // keeps in its EAROM: the application saves that memory, and shows the
    // table instead of asking for initials itself.
    std::vector<ScoreEntry> score_table() const override;
    std::vector<uint8_t> nvram() const override { return {earom_.begin(), earom_.end()}; }
    bool set_nvram(const std::vector<uint8_t>& d) override;

    // Switch bank R5 (language, ships, minimum plays, difficulty, bonus)
    // and L8 (coinage, through the POKEY's pot inputs), as MAME's defaults
    // except 3 ships at start instead of 2.
    uint8_t dsw1 = 0x04;
    uint8_t dsw2 = 0xFD;

    // Attract mode texts "1 COIN 1 CREDIT" and "CREDITS 0", by where the
    // display list starts them (VectorLine::origin), hidden when set.
    static constexpr uint32_t kCoinageText = 264u << 16 | 360u, kCreditsText = 200u << 16 | 416u;
    bool hide_credit_text = true;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);
    // The EAROM (high score table), 64 bytes, for the save file.
    const std::array<uint8_t, 64>& earom() const { return earom_; }
    void set_earom(const std::array<uint8_t, 64>& d) { earom_ = d; }
    bool dvg_busy() const;
    uint8_t latch() const { return latch_; }
    int lines_drawn() const { return int(shown_.size()); }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0_bit(int bit) const;
    uint8_t in1_bit(int bit) const;
    void dvg_go();
    void earom_control(uint8_t v);
    void step_sound(int cycles);

    M6502 cpu_;
    std::vector<uint8_t> rom_;          // the loaded image (0x8000 bytes)
    std::array<uint8_t, 0x400> ram_{};  // 0x0000-0x03FF (0x200 and 0x300 pages swap with RAMSEL)
    std::array<uint8_t, 0x800> vram_{}; // 0x4000-0x47FF vector RAM
    uint8_t latch_ = 0;                 // 0x3C00-0x3C07: start lamps, thrust, RAMSEL, coin counters
    uint64_t cycles_ = 0;               // CPU cycles since reset
    uint64_t next_nmi_ = 0;
    uint64_t dvg_done_ = 0;             // the DVG halts at this cycle
    uint64_t frames_ = 0;

    // EAROM: address and data latches, control lines.
    std::array<uint8_t, 64> earom_{};
    uint8_t earom_addr_ = 0, earom_in_ = 0, earom_out_ = 0, earom_ctrl_ = 0;

    // The lines of the last display list, in picture units, and the
    // frame's list being drawn.
    Dvg dvg_;
    VectorList drawing_, shown_;

    // Sound, generated as the CPU runs (the POKEY also gives the random numbers).
    Pokey pokey_;
    AsteroidsSound analog_;
    int sound_phase_ = 0;     // POKEY clocks since the last sample
    float pokey_sum_ = 0.0f;
    struct Sample {
        float pokey, thrust, explosion;
    };
    std::vector<Sample> samples_; // this frame's, at kSoundRate
    double mix_pos_ = 0.0;        // read position in samples_ for mix_sound
    float dc_ = 0.98f;            // the POKEY's resting level, removed
    float stereo_ = 1.0f;
};

} // namespace ae
