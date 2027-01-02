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

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

// What happens in the game, for the vibrations, the light bar and the flash.
struct DonkeyKongEvents {
    bool death = false;      // Mario is hit, burnt or falls
    bool last_life = false;  // ... and it was the last one (of both players)
    bool smash = false;      // the hammer hits a barrel or a fireball
    bool kong_falls = false; // the last rivet pulled: Kong hits the ground
    bool kong_lands = false; // from each of his jumps before the game, the girders bending
    bool hurry = false;      // time nearly up: a beat of the alarm, as the bonus blinks back
    bool stage_won = false;  // Mario reaches Pauline, or pulls the last rivet
    bool extra_life = false; // a bonus Mario
    bool any() const { return death || smash || kong_falls || kong_lands || hurry || stage_won || extra_life; }
};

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
    bool copy_from(const Board& other) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override;
    void set_stereo(float width) override { stereo_ = std::clamp(width, 0.0f, 1.0f); }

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
    // Under 1000 points of bonus, where the game's own hurried tune starts: its
    // digits blink, faster under 400 and at 0. The events' beats, in any case.
    bool time_alert = false;
    // How near the end is: 0 not yet, 1 under 1000, 2 under 400, 3 at 0, Mario about to die.
    int time_alarm() const;
    // The attract mode asks for a coin now (the keys below are shown).
    bool start_prompt() const;
    // The names of the keys or buttons that start a game (capitals, digits).
    void set_start_keys(const std::string& p1, const std::string& p2);

    // Operator switches (MAME's DSW0): bits 0-1 lives (3-6), 2-3 the extra
    // life (7000, 10000, 15000, 20000), 4-6 coins, 7 upright cabinet.
    uint8_t dsw = 0x80;
    void set_rules(int lives, int bonus); // read by the game as it boots
    // The game counts a screen's bonus, its time, in one byte: 10 x level + 40,
    // 80 at most. From level 22 it goes round: 400 points, and Mario dies in
    // seconds. Repaired, a level past 5 counts as the fifth, 8000 as before.
    // Up to level 21, the same game to the cycle. Used as a screen starts.
    void repair_level_22(bool on);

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
    // The same for each ear, with the stereo at full width, two by two.
    const std::vector<float>& sides() const { return sides_; }
    // Where each part of the sound goes (-1 left, 1 right): the walk, the
    // jump, the stomp, the sound processor.
    const std::array<float, DonkeyKongSound::kVoices>& sound_places() const { return places_; }
    // What the last frame brought.
    const DonkeyKongEvents& events() const { return events_; }

    // For the smooth motion: the picture without its sprites, upright, and
    // the sprites on their own. Slot k is drawn over the slots before it.
    static constexpr int kSlots = 128;
    using SpriteList = std::array<uint8_t, size_t(kSlots) * 4>;
    SpriteList sprite_list() const;
    // The upright place of a sprite's top left corner. The height goes round
    // (0-255); off the screen, x is outside -15 to 223.
    static int sprite_x(const uint8_t* s) { return ((s[0] + 8) & 0xFF) - 31; }
    static int sprite_y(const uint8_t* s) { return (s[3] + 0xF8) & 0xFF; }
    void render_tiles(uint32_t* out);
    // The ring drawn where the hammer smashes something (6A2C, codes 60-63).
    static constexpr int kImpactSlot = 75;
    // The heart over Mario and Pauline (6A20), whole then broken.
    static constexpr int kHeartSlot = 72;
    static bool heart(const uint8_t* s) { return s[0] && ((s[1] & 0x7F) == 0x76 || (s[1] & 0x7F) == 0x77); }
    // The hammer's time left, 1 to 0; 0 without it.
    double hammer_left() const;
    static constexpr int kHammerFrames = 512; // the game's count, stopped while something is smashed
    static bool impact(const uint8_t* s) { return s[0] && (s[1] & 0x7C) == 0x60; }
    // 16 x 16, upright, `clear` where nothing is drawn.
    void sprite_upright(const uint8_t* s, uint32_t* out, uint32_t clear) const;
    // Another text or palette: the tiles must be drawn again even in the same frame.
    int text_language() const { return text_language_; }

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
    void place_sound(int line);
    void watch();
    void forget_watch();
    void blink_bonus(int alarm);
    void draw_tiles(int y, uint32_t* dst);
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

    // The stereo and the events: worked out from the game, not saved.
    float stereo_ = 0.0f;
    DonkeyKongStereo split_;
    std::array<float, DonkeyKongSound::kVoices> places_{};
    int tune_place_frames_ = 0; // left before the sound processor's part goes back to the middle
    bool death_line_ = false;
    std::vector<float> sides_;
    std::array<float, 2> last_sides_{};
    DonkeyKongEvents events_;
    int beat_ = 0; // frames since the alarm's last beat
    bool bonus_out_ = false; // the bonus blinked out
    struct Seen {
        bool valid = false;
        uint8_t alive = 0, step = 0, smash = 0, lives = 0, stomp = 0, bonus = 0;
    } seen_;
};

} // namespace ae
