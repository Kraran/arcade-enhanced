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
#include "game_text.h"
#include "mb88.h"
#include "z80.h"

#include <algorithm>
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

struct GalagaEvents {
    bool shot = false;       // the player fires
    bool death = false;      // the fighter blows up
    bool last_life = false;  // ... and it was the last one of the game
    bool extra_life = false; // a bonus fighter
    bool any() const { return shot || death || extra_life; }
};

class Galaga;

// Watches a Galaga from frame to frame, through the sound effects the game
// asks for (the shot, the fighter's explosion) and the reserve of fighters.
// Nothing is reported while no game is played.
class GalagaWatcher {
public:
    void reset() { valid_ = false; }
    GalagaEvents update(const Galaga& g);

private:
    bool valid_ = false;
    uint8_t reserve_ = 0, player_ = 0;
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
    // The best scores are the application's (its top 10, its initials
    // page): the game's own table of five is held above any score, so the
    // game never asks for initials itself; the high score shown is ours.
    // The table that earlier versions saved (nvram.bin: the game's 45
    // bytes), read back for the application's table, the game's own
    // default entries left out.
    std::vector<ScoreEntry> import_nvram(const std::vector<uint8_t>& data) const override;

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
    // The playfield's tile code and colour at `offs` (0-0x3FF) as drawn: the
    // texts in the game language (codes 0x80 on: letters the font lacks).
    uint8_t shown_code(int offs) const { return uint8_t(shown_text().first[size_t(offs)]); }
    uint8_t shown_colour(int offs) const { return vram_[0x400 + size_t(shown_text().second[size_t(offs)])]; }
    void poke(uint16_t addr, uint8_t v);

    // The sound of the last frame at kSoundRate, mono, for tests: the
    // waveform generator and the 54xx's filters, apart.
    const std::vector<float>& frame_wsg() const { return wsg_out_; }
    const std::vector<float>& frame_noise() const { return noise_out_; }
    // The 54xx's three outputs (4 bits each), as last written.
    std::array<uint8_t, 3> noise_outputs() const { return n54_out_; }
    // Stereo. The board is mono; the game asks its sound CPU for each
    // effect through flags at 9AA0-9ABF (verified on the ROM: 9AAF the
    // fighter's shot, on voice 3; 9AA1-9AA4 an enemy hit, on voice 2; 9AB9
    // the fighter's explosion, on the 54xx). Each voice is placed where its
    // effect happens for as long as the effect lasts, then back to the
    // middle (tunes, the first voice).
    // Horizontal positions from -1 (left) to 1 (right), 0 being the middle.
    struct SoundPlaces {
        std::array<float, 3> voice{}; // where each voice of the generator is heard
        float noise = 0.0f;           // the 54xx
        float fighter = 0.0f;         // the fighter's last place
    };
    SoundPlaces sound_places() const { return places_; }
    static constexpr uint16_t kSoundFlags = 0x9AA0;
    static constexpr int kShotFlag = 0x0F, kDeathFlag = 0x19, kFirstHitFlag = 0x01, kLastHitFlag = 0x04;
    // The flags the main and sub CPUs raised during the last frame.
    const std::array<bool, 32>& sound_requests() const { return sound_req_; }
    // A sprite's first coordinate byte (RAM 9380 + 2 x slot) to a position.
    static float stereo_position(int x_byte);
    // Where the 64 sprites are drawn, in native pixels (288 x 224, before
    // the quarter turn): placement() as the hardware does; smooth motion
    // gives places between two frames.
    // A pixel of a picture travelling to a pixel of the next one (sprite
    // pixels, flips applied), with its pen at each end.
    struct MorphPixel {
        int8_t fx, fy, tx, ty;
        uint8_t pen_from, pen_to;
    };
    struct Placement {
        std::array<double, 64> x{}, y{};
        std::array<double, 64> angle{}; // radians: the picture turned about its centre (smooth rotation)
        // In-between pose (the wing beat): the pixels drawn at `morph_t`
        // (0 the old picture, 1 the new one) of their trips instead of the picture.
        // The pixels are placed in a 32 x 32 frame whose corner is (x, y)
        // (a single size picture in its middle); the old picture's pens are
        // coloured with morph_colour, the new one's with the sprite's colour.
        std::array<const std::vector<MorphPixel>*, 64> morph{};
        std::array<double, 64> morph_t{};
        std::array<int, 64> morph_colour{};
        // Loose pixels (the pieces of a finished explosion), drawn over the
        // sprites: native place and colour.
        struct Spark {
            double x, y;
            uint32_t rgb;
            float radius = 0.0f; // 0: a pixel (k x k block); else a soft round glow, added to what is under
            float alpha = 1.0f;  // its strength (soft glows)
        };
        std::vector<Spark> sparks;
        // Playfield tiles drawn see-through (alpha 0..1): fading in, or gone
        // from the video RAM and fading out (then drawn from code and colour).
        struct TileFade {
            int offs; // video RAM cell, 0x040-0x3BF
            uint8_t code, colour;
            float alpha;
        };
        std::vector<TileFade> tile_fades;
        // The tractor beam's tiles (0x4E-0x7F) lit with a soft glow of this strength (0: none).
        float beam_glow = 0.0f;
    };
    // A sprite picture's pen as drawn (flips, double sizes as the hardware
    // puts the four parts), at (x, y) of its 16 or 32 pixel square.
    int drawn_pen(int code, int flips, int x, int y) const;
    // A sprite pen's colour; false when transparent.
    bool pen_rgb(int colour, int pen, uint32_t& rgb) const;
    // A 16 x 16 sprite picture as drawn (flips applied), sampled at (u, v)
    // in picture pixels, turned about its centre by the angle whose cosine
    // and sine are given: the pen, or -1 outside the picture.
    int turned_pen(int code, bool fx, bool fy, double cos_a, double sin_a, double u, double v) const;
    Placement placement() const;
    // The picture, upright, k times larger (kScreenWidth * k wide), the
    // sprites at `pl` on a grid 1/k pixel fine, the stars moved back along
    // their lines by star_shift pixels.
    void render_scaled(uint32_t* out, int k, const Placement& pl, double star_shift) const;
    // The 128 sprite pictures, 16 x 16 two-bit pens each (code * 256 + y * 16 + x).
    const std::vector<uint8_t>& sprite_pictures() const { return sprites_; }
    // The waveform generator's registers (6800-681F, 4 bits each).
    const std::array<uint8_t, 32>& sound_registers() const { return sound_regs_; }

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
    void hold_table();
    void show_high_score();
    void advance_stars();

    std::array<OwnedPart<Z80>, 3> cpu_;
    OwnedPart<MB88> mcu51_, mcu54_;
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

    int hi_score_ = 0; // the application's best score, shown under HIGH SCORE

    int64_t now_ = 0; // absolute cycles
    uint64_t frames_ = 0;
    bool booted_ = false;

    // Decoded graphics and colours.
    std::vector<uint8_t> tiles_;   // 256 x 64 two-bit pixels; 0x80 on: the letters of text_.extra
    TileText text_;                // the texts, for the game language (game_text.h)
    mutable std::vector<uint16_t> text_codes_, text_colours_;
    mutable uint64_t text_frame_ = ~uint64_t(0);
    mutable int text_lang_ = -1;
    std::pair<const std::vector<uint16_t>&, const std::vector<uint16_t>&> shown_text() const;
    std::vector<uint8_t> sprites_; // 128 x 256
    std::array<uint32_t, 32> palette_{};
    std::array<uint32_t, 64> star_palette_{};

    OwnedPart<Filters> filters_;
    float wsg_acc_ = 0.0f;
    int wsg_count_ = 0;
    std::vector<float> wsg_out_, noise_out_;
    // Stereo.
    void update_sound_places();
    float stereo_ = 1.0f;
    std::array<float, 3> voice_acc_f_{};
    std::array<std::vector<float>, 3> voice_out_;
    std::array<float, 3> pan_{};
    float noise_pan_ = 0.0f;
    std::array<bool, 32> sound_req_{};
    SoundPlaces places_;
    float shot_place_ = 0.0f, hit_place_ = 0.0f, death_place_ = 0.0f;
    uint64_t shot_frame_ = 0, hit_frame_ = 0, death_frame_ = 0;
    std::array<int, 2> shot_age_{};
    std::array<uint8_t, 2> shot_x_{};     // the player's two shots (sprites 50, 51) last frame, 0 = none
    std::array<uint8_t, 64> sprite_code_{}; // each sprite's code last frame
};

} // namespace ae
