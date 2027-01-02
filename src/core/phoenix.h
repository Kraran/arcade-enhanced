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

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace ae {

// What happened in the last frame, read from the picture and the work RAM.
struct PhoenixEvents {
    bool shot = false;       // the player's shot leaves the cannon
    bool bird_hit = false;   // a bird (small or big) starts blowing up
    bool death = false;      // the player's ship is hit
    bool last_life = false;  // ... and it was the last one
    bool extra_life = false; // a bonus ship
    bool mothership = false; // the mothership's alien is hit: the mothership blows up
    bool any() const { return shot || bird_hit || death || extra_life || mothership; }
};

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

    // Work RAM facts, found on the phoenix ROM (offsets in each page).
    static constexpr int kScore1 = 0x381, kScore2 = 0x385, kHiScore = 0x389; // 3 bytes BCD, high first
    static constexpr int kBooted = 0x38C;  // set up by the attract mode (0 at power on)
    static constexpr int kCredits = 0x38F; // BCD, up to 9
    static constexpr int kLives = 0x390;   // player 1's ships, the one in play included (0: out); player 2's at 0x391
    static constexpr int kPlayers = 0x3A2; // 1 or 2 in a game, 0 in the attract mode
    // The game's phase (in the page of the player up): 1 a ship comes in, 2
    // a wave is set up, 3 play, 4 the ship blows up (96 frames), 5 game over,
    // 6 the mothership blows up (64 frames, its points added), 7 after it.
    static constexpr int kPhase = 0x3A4;
    static constexpr int kPhasePlay = 3, kPhaseDeath = 4, kPhaseMothershipDown = 6;
    // Text: the top line is tile column 1 (the board's left edge), read
    // from row 25 (left) to row 0; digits are tiles 0x20-0x29.
    static constexpr int kHiScoreRow = 15; // its first digit; the next ones at rows 14-10
    static constexpr int kCoinRow = 15;    // "COIN 00" in column 2, rows 15-10
    static constexpr uint8_t kDigit0 = 0x20;

    // The credits ("COIN 00") hidden: the launcher inserts the coins.
    bool hide_credit_text = true;
    // The title's price table is replaced by the current input bindings.
    bool start_prompt() const;
    void set_text_language(int lang) override;
    void set_start_keys(std::string p1, std::string p2);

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
    uint8_t latch_a() const { return latch_a_; } // sound latch A (0x6000) as the CPU left it
    uint8_t latch_b() const { return latch_b_; } // sound latch B (0x6800)
    int palette_bank() const { return palette_bank_; }
    // The foreground at an upright pixel (0 <= x < 208, 0 <= y < 256): the
    // tile's code, and its pixel (1-3, 0 = transparent: the background shows).
    // A letter of ours the font lacks (Cyrillic) goes as an A, for its colour.
    struct FgPixel {
        uint8_t code;
        uint8_t pixel;
    };
    FgPixel fg_pixel(int x, int y) const;
    // The background's colour at an upright pixel (what shows where the
    // foreground is transparent).
    uint32_t bg_rgb(int x, int y) const;
    // The background tile under an upright pixel (scrolled). The stars are
    // 00-3F; the mothership, and the ship's explosion, 80 and over.
    uint8_t bg_code(int x, int y) const;
    // The colour of a foreground pixel (code, pixel 1-3) in the current bank.
    uint32_t fg_rgb(FgPixel f) const { return palette_[size_t((palette_bank_ << 6) | 0x20 | (f.code >> 5) << 2 | f.pixel)]; }
    // The foreground tile under an upright pixel's cell: the tile at upright
    // tile column cx (0-25, left to right) and line cy (0-31, top to bottom).
    uint8_t fg_tile(int cx, int cy) const { return vram_[size_t(page_)][size_t((25 - cx) * 32 + cy)]; }
    uint64_t odd_ops() const { return cpu_.odd_ops; }
    const PhoenixSound& sound() const { return snd_; }

    // Events of the last frame, and where things are (upright pixels). Not
    // saved: after a load, one frame primes them.
    const PhoenixEvents& events() const { return events_; }
    bool shield_on() const { return shield_; }  // the ship is in its force field
    // The background's place in its long strip of space (PhoenixSky): the
    // lines it has scrolled down since it was last put back (the scroll
    // jumps when a wave or the attract mode sets it up). Saved.
    int sky_rows() const { return sky_rows_; }
    // The wave (0-4: 1-2 small birds, 3-4 big birds, 5 the mothership), of
    // the player in play; -1 before the game set it.
    int wave() const;
    // The game's space is on the screen (a wave, or the attract mode's).
    bool sky_wave() const { return booted_ && wave() >= 0; }
    // A background tile that is space (stars, planets, nebulae: codes
    // 01-3F), not a thing drawn in it (the big birds, the mothership, the
    // attract mode's birds and title bird: 40 and up).
    static bool sky_tile(uint8_t code) { return code < 0x40; }
    float ship_x() const { return ship_x_; }    // the ship's centre (last seen)
    // Explosions that started in the last frame: small birds (kind 0), the
    // mothership (1), the player's ship (2), big birds (3).
    struct Blast {
        float x, y;
        int kind;
    };
    const std::vector<Blast>& blasts() const { return blasts_; }
    // An upright x (0-207) to a stereo position (-1 left, 1 right).
    static float stereo_position(float x);
    // Where each part of the sound is heard (-1 to 1, the targets they
    // glide to): effect 1, effect 2, the noise.
    float sound_place(int part) const { return place_[size_t(part)]; }

    // Tiles (foreground codes) of the things the events follow.
    static bool ship_tile(uint8_t c) { return (c >= 0x30 && c < 0x50) || c >= 0xE4; }
    static bool shot_tile(uint8_t c) { return c >= 0x50 && c < 0x60; }
    static bool bird_tile(uint8_t c) { return c >= 0x60 && c < 0xC0; }
    static bool blast_tile(uint8_t c) { return c == 0xC8 || c == 0xCB; } // a bird's explosion, its top left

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
    void watch();
    void render_native(uint32_t* out) const;
    // A display-only copy of the visible foreground. The CPU and sprite
    // tracking still read the unmodified tile numbers from video RAM.
    std::array<uint16_t, kVisibleLines / 8 * 32> shown_fg_{}; // the texts in the game language
    std::u32string extra_;                                    // letters the font lacks: codes from kExtra
    static constexpr uint16_t kExtra = 0x100;
    uint8_t letter_pen_ = 1;
    void translate_foreground();
    uint16_t shown_tile(size_t cell) const;
    uint16_t letter_tile(char32_t c) const;
    // A tile's pixel, by the board's line and bit.
    int tile_pixel(uint16_t code, int line, int bit) const;
    bool coins_hidden() const;
    uint16_t prompt_tile(int col, int line) const;
    std::array<std::string, 2> start_keys_{"1", "2"};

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
    int32_t sky_rows_ = 0;
    uint8_t sky_scroll_ = 0;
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
    double last_[4] = {0.0, 0.0, 0.0, 0.0}; // each part's last output: effect 1, effect 2, noise, melody
    double dc_[2] = {0.0, 0.0}; // the amplifier's coupling (a few hertz), each channel: the noise and the melody are one sided

    // Events and stereo (not saved).
    PhoenixEvents events_;
    std::vector<Blast> blasts_;
    bool watch_valid_ = false;
    int last_phase_ = 0, last_lives_ = 0;
    bool shot_low_ = false;  // a shot just above the cannon in the last frame
    int mothership_wait_ = 0; // frames left to find the mothership's explosion
    struct Site {
        int cx, cy, idle;
        bool burst;  // a small bird's (C8/CB block), not a big bird's halves
        bool sparks; // its sparks (C0-C3) seen: its burst is over
    };
    std::vector<Site> sites_; // explosions in progress (tile cells)
    bool shield_ = false;
    float ship_x_ = kScreenWidth / 2.0f;
    float place_[3] = {0.0f, 0.0f, 0.0f};
    float pan_[3] = {0.0f, 0.0f, 0.0f};
    float stereo_ = 1.0f;
};

} // namespace ae
