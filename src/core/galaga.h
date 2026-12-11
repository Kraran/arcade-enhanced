// Emulation of the 1981 Namco "Galaga" board: three Z80s at 3.072 MHz
// sharing the video and work RAM, the Namco custom chips (06xx bus
// interface, 51xx coins and controls and 54xx noise sounds, both MB88xx
// microcontrollers run from their own ROM, 05xx star field), a 36 x 28
// tile playfield over 64 sprites, colour PROMs, the 3-voice waveform sound
// generator (WSG) and the 54xx's filters.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (BSD-3-Clause, see THIRD-PARTY.txt). No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "mb88.h"
#include "z80.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace ae {

// Operator settings (the two DIP switch banks). Coinage stays at one coin,
// one credit: the launcher inserts the coins.
struct GalagaDips {
    int lives = 3;      // 2, 3, 4 or 5
    int bonus = 2;      // the bonus life table index: MAME's DSWB bits 3-5 (2: 20K, 70K, every 70K)
    int difficulty = 0; // 0 easy (factory), 1 medium, 2 hard, 3 hardest
    bool demo_sounds = true;
    uint8_t dswa() const;
    uint8_t dswb() const;
};

class Galaga : public Board {
public:
    static constexpr double kCpuClockHz = 18432000.0 / 6.0;            // 3.072 MHz
    static constexpr int kCyclesPerLine = 192;
    static constexpr int kLines = 264;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines;    // 50688
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~60.606
    static constexpr int kSoundRate = 48000;                           // output: CPU / 64
    static constexpr int kSamplesPerFrame = kCyclesPerFrame / 64;     // 792

    static constexpr int kNativeWidth = 288, kNativeHeight = 224;
    static constexpr int kScreenWidth = 224, kScreenHeight = 288;

    // Loaded image layout.
    static constexpr uint32_t kMain = 0x0000;      // 16 KiB
    static constexpr uint32_t kSub = 0x4000;       // 4 KiB
    static constexpr uint32_t kSub2 = 0x5000;      // 4 KiB
    static constexpr uint32_t kTiles = 0x6000;     // 4 KiB
    static constexpr uint32_t kSprites = 0x7000;   // 8 KiB
    static constexpr uint32_t kColours = 0x9000;   // 32 x 8 bits
    static constexpr uint32_t kTileLut = 0x9020;   // 256 x 4 bits
    static constexpr uint32_t kSpriteLut = 0x9120; // 256 x 4 bits
    static constexpr uint32_t kWaves = 0x9220;     // 256 x 4 bits
    static constexpr uint32_t kTiming = 0x9320;    // not used
    static constexpr uint32_t kMcu51 = 0x9420;     // 1 KiB
    static constexpr uint32_t kMcu54 = 0x9820;     // 1 KiB
    static constexpr uint32_t kImageSize = 0x9C20;

    Galaga();
    ~Galaga() override;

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
    // The game's own table of the five best scores and initials, kept in
    // RAM (lost at power off on the real board): saved here as the "NVRAM"
    // so that it comes back, and the game asks for the initials itself.
    std::vector<ScoreEntry> score_table() const override;
    std::vector<uint8_t> nvram() const override;
    bool set_nvram(const std::vector<uint8_t>& data) override;

    // Work RAM of the game program (verified on the real ROM).
    static constexpr uint16_t kState = 0x9201;        // 0 power on, 1 attract, 2 credit, 3 a game is played
    static constexpr uint16_t kCredits = 0x99B8;      // binary
    static constexpr uint16_t kTwoPlayers = 0x99B3;   // 1 in a two player game
    static constexpr uint16_t kReserve = 0x9820;      // ships in reserve of the player up, FF when out
    static constexpr uint16_t kPlayerUp = 0x9840;     // 0 or 1 (the player blocks swap: 9820-985F up, 9860-989F waiting)
    static constexpr uint16_t kOtherReserve = 0x9860;
    static constexpr uint16_t kTable = 0x8A20;        // 5 x 6 score cells (units first), then 5 x 3 initials
    static constexpr int kTableSize = 45;
    // Video RAM cells (units first, 0x24 blank).
    static constexpr uint16_t kScore1Units = 0x3F8, kScore2Units = 0x3E3, kHiScoreUnits = 0x3ED;
    bool booting() const override { return !booted_; }
    int coin_count_frames() const override { return 20; }

    GalagaDips dips;
    // The application handles the coins: "CREDIT n" at the bottom of the
    // screen is not drawn.
    bool hide_credit_text = true;

    // false: the 05xx star field is not drawn (the application draws its
    // own sky behind the picture); stars_on() still tells when it is shown.
    bool draw_stars = true;
    bool stars_on() const { return booted_ && star_enable_; }
    // The 05xx speed setting (0-7) and how far its stars have moved down the
    // screen since power on, in game pixels (a whole number each frame).
    int star_speed() const { return video_[2] << 2 | video_[1] << 1 | video_[0]; }
    int64_t star_scroll() const { return star_scroll_; }
    // Stars' speed down the screen for a speed setting, game pixels per
    // frame (measured: 6 = 1 while playing, 7 = still; negative = up).
    static int star_step(int speed);
    // How far the stars moved during the last frame.
    int last_star_step() const { return last_star_step_; }
    // The player's fighter across the screen, -1 (left edge) to 1 (right
    // edge), or nothing when no fighter is on the screen.
    std::optional<float> fighter_place() const;
    static constexpr uint16_t kFighterX = 0x9362; // 0x11 left edge to 0xE1 right edge, 0 = no fighter
    // The stars of the last frame, native layout (288 x 224, 0xFF = none).
    const std::vector<uint16_t>& star_pixels() const { return star_frame_; }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The sound of the last frame at kSoundRate, mono, for tests: the
    // waveform generator and the 54xx's filters, apart.
    const std::vector<float>& frame_wsg() const { return wsg_out_; }
    const std::vector<float>& frame_noise() const { return noise_out_; }
    // The 54xx's three outputs (4 bits each), as last written.
    std::array<uint8_t, 3> noise_outputs() const { return n54_out_; }

private:
    struct Filters; // the 54xx's DACs, band-pass filters and mixer

    uint8_t read(int cpu, uint16_t addr);
    void write(int cpu, uint16_t addr, uint8_t v);
    void misc_latch(int bit, bool v);
    void n06_control(uint8_t v);
    void n06_tick();
    void n06_data_write(uint8_t v);
    uint8_t n06_data_read() const;
    void vblank(bool on);
    uint8_t in0() const;
    uint8_t in1() const;
    void sound_tick_wsg();
    void sound_tick_out();
    void paint_stars(uint32_t* native) const;
    void restore_table();
    void advance_stars();

    std::array<std::unique_ptr<Z80>, 3> cpu_;
    std::unique_ptr<MB88> mcu51_, mcu54_;
    std::vector<uint8_t> rom_;
    std::array<uint8_t, 0x800> vram_{};             // 0x8000-0x87FF: tiles, then colours
    std::array<std::array<uint8_t, 0x400>, 3> ram_{}; // 0x8800, 0x9000, 0x9800
    std::array<uint8_t, 8> misc_{};                 // 0x6820-0x6827
    std::array<uint8_t, 8> video_{};                // 0xA000-0xA007
    std::array<uint8_t, 32> sound_regs_{};          // 0x6800-0x681F, 4 bits each
    std::array<uint32_t, 3> voice_acc_{};
    std::array<int64_t, 5> cpu_time_{};             // cycles done in this frame (Z80 units)
    std::array<bool, 2> irq_{};                     // main, sub IRQ lines
    bool vblank_ = false;

    // 06xx.
    uint8_t n06_control_ = 0;
    bool n06_state_ = false;
    bool n06_stretch_ = false;
    int64_t n06_next_ = -1;   // absolute cycle of the next timer edge
    int64_t n06_period_ = 0;
    // 51xx and 54xx.
    uint8_t n51_port_o_ = 0;
    uint8_t n51_rw_ = 0;
    uint8_t n54_cmd_ = 0;
    std::array<uint8_t, 3> n54_out_{};

    // 05xx star field.
    uint16_t lfsr_ = 0x7FFF;
    uint8_t star_enable_ = 0, star_set_a_ = 0, star_set_b_ = 0;
    uint16_t star_pre_ = 0, star_post_ = 0;
    int64_t star_scroll_ = 0;
    int last_star_step_ = 0;
    std::vector<uint16_t> star_frame_; // the LFSR at each visible pixel of the last frame (0 = no star)

    std::array<uint8_t, 45> table_{}; // the score table, kept across resets
    bool table_valid_ = false;

    int64_t now_ = 0; // absolute cycles
    uint64_t frames_ = 0;
    bool booted_ = false;

    // Decoded graphics and colours.
    std::vector<uint8_t> tiles_;   // 256 x 64 two-bit pixels
    std::vector<uint8_t> sprites_; // 128 x 256
    std::array<uint32_t, 32> palette_{};
    std::array<uint32_t, 64> star_palette_{};

    std::unique_ptr<Filters> filters_;
    float wsg_acc_ = 0.0f;
    int wsg_count_ = 0;
    std::vector<float> wsg_out_, noise_out_;
};

} // namespace ae
