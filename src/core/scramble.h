// Emulation of the 1981 Konami "Scramble" board: the video of the Galaxian
// board (a Z80 at 3.072 MHz, 32 x 32 tiles whose columns scroll one by one,
// eight 16 x 16 sprites, eight shots drawn by the hardware) with a blue sky
// that can be switched on, stars that blink instead of drifting, two 8255 for
// the controls, a small protection chip, and Konami's sound board
// (KonamiSound).
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (galaxian.cpp and galaxian_v.cpp by Aaron Giles, Couriersud,
// Stephane Humbert and Robbbert: BSD-3-Clause, see THIRD-PARTY.txt). No ROM
// data is embedded here: the player supplies the ROM set, only its checksums
// are listed.
#pragma once

#include "board.h"
#include "i8255.h"
#include "konami_sound.h"
#include "scramble_text.h"
#include "z80.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ae {

class Scramble : public Board {
public:
    static constexpr double kCpuHz = 18432000.0 / 6.0; // 3.072 MHz
    static constexpr int kCyclesPerLine = 192, kLines = 264;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines;
    static constexpr double kRefreshHz = kCpuHz / kCyclesPerFrame; // ~60.606
    // The beam draws 256 x 224 (lines 16 to 239); the monitor is turned a
    // quarter to the right.
    static constexpr int kBeamWidth = 256, kBeamHeight = 224, kFirstLine = 16;
    static constexpr int kScreenWidth = kBeamHeight, kScreenHeight = kBeamWidth;

    // Loaded image layout: the program, the sound board's, the graphics (two
    // planes), the colours' PROM.
    static constexpr uint32_t kProgram = 0, kSoundRom = 0x4000, kGfx = 0x6000, kColours = 0x7000;
    static constexpr uint32_t kImageSize = 0x7020;

    Scramble();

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
    void mix_sound(float* out, int frames, int rate) override { sound_.mix(out, frames, rate, places_before_, places_, stereo_); }
    void set_stereo(float width) override { stereo_ = std::clamp(width, 0.0f, 1.0f); }
    // The sounds echo in the caves (not in the cabinet).
    bool cave_echo = false;
    bool in_cave() const { return game_running() && (peek(0x4111) & 1); }

    // Over as soon as "GAME OVER" is there for the last player: the game itself
    // plays its tune and waits, six seconds more.
    bool game_running() const override;
    bool speaking() const override { return booted_ && last_game_over(); }
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    void set_score_list(const std::vector<ScoreEntry>& list) override;
    bool booting() const override { return !booted_; }

    // What happened in the last frame, in a game.
    struct Events {
        int hits = 0;            // targets destroyed, without the bases
        int tanks = 0;           // the fuel tanks among them
        bool sector = false;     // on to the next sector
        bool base = false;       // the base destroyed: a new mission
        bool death = false;      // the ship blows up
        bool last_life = false;  // ... and it was the last one
        bool extra_life = false; // for the points
        bool shot = false;       // the ship fires
        bool any() const { return hits || tanks || sector || base || death || extra_life || shot; }
    };
    const Events& events() const { return events_; }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The application puts the coins in itself: their count is not shown.
    bool hide_credit_text = true;

    // The texts in the language set (scramble_text.h). `own`: the program's,
    // whatever the language: the French set is in French.
    void set_text_language(int lang) override;
    void set_own_texts(bool own) override;
    int texts_version() const { return texts_version_; } // changes with their language

    // ---- For the smooth motion and the effects (scramble_motion.h, scramble_fx.h).
    // Places are the upright picture's pixels.
    static constexpr int kSpriteSize = 16, kSpriteSlots = 8, kShotSlots = 8;
    static constexpr int kSpritesTop = 17; // the board shows none of their dots above this line
    struct Sprite {
        int x = 0, y = 0;    // the top left corner
        uint8_t code = 0;    // the drawing, 0 to 63
        uint8_t flips = 0;   // 1: left and right, 2: top and bottom
        uint8_t colour = 0;
        bool shown = false;
    };
    Sprite sprite(int k) const; // 0 on top
    uint8_t sprite_dot(const Sprite& s, int x, int y) const { // 0 to 3, 0 clear
        const int across = kSpriteSize - 1 - x; // the beam goes down the picture, its lines from right to left
        return sprites_[size_t(s.code) * 256 + size_t(s.flips & 1 ? kSpriteSize - 1 - across : across) * 16 + size_t(s.flips & 2 ? kSpriteSize - 1 - y : y)];
    }
    uint32_t colour(int set, uint8_t dot) const { return palette_[size_t(set & 7) * 4 + dot]; }
    // The two dots of a shot, one above the other: the upper one's place.
    struct Shot {
        int x = 0, y = 0;
        bool shown = false;
    };
    Shot shot(int k) const;
    static constexpr uint32_t kShotColour = 0xFFFF00;
    // A row of tiles goes round 256 pixels: its pixel u is shown at u - 16 + shift.
    static constexpr int kRows = 32, kRowLength = 256;
    int row_shift(int row) const { return obj_[size_t(row) * 2]; }
    int row_colour(int row) const { return obj_[size_t(row) * 2 + 1] & 7; }
    bool row_shown(int row) const { return row < rows_shown(); }
    uint8_t row_tile(int row, int column) const { return video_[size_t(31 - column) * 32 + size_t(row)]; } // from left to right
    // The tile shown there: another one in a translated text.
    uint16_t shown_tile(int row, int column) const { return shown_[size_t(31 - column) * 32 + size_t(row)]; }
    uint8_t tile_dot(uint16_t tile, int x, int y) const { return tiles_[size_t(tile) * 64 + size_t(7 - x) * 8 + size_t(y)]; }
    // What is behind everything, upright.
    void sky_picture(std::vector<uint32_t>& out) const;

    // What the drawings are.
    static bool is_blast(uint8_t sprite_code) { return sprite_code >= 56 && sprite_code <= 62; }
    static bool is_blast_tile(uint16_t tile) { return tile < 256 && is_blast(uint8_t(tile / 4)); }

    // What began to blow up in the last frame, in a game or in the demonstration.
    struct Blast {
        enum class Kind { Bomb, Rocket, Tank, Mystery, Base, Flyer, Ship };
        Kind kind;
        float x, y;   // its middle
        uint8_t code; // the drawing it had, and its colours
        uint8_t colour;
    };
    const std::vector<Blast>& blasts() const { return blasts_; }
    bool ship_wrecked() const { return peek(0x4381) & 1; }

    const KonamiSound& sound() const { return sound_; }
    const KonamiSound::Voices& places() const { return places_; } // of the voices, for the tests
    bool sky() const { return sky_on_; }
    bool stars() const { return stars_on_; }
    // Which of the four looks of the blinking stars is on.
    int blink() const;

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t pins(int port) const;
    void protect(uint8_t v);
    void sound_orders();
    void draw_line(int line);
    void show_texts();
    void texts_changed();
    void draw_to(int line);
    void draw_sky(int line, uint32_t* to) const;
    int rows_shown() const;
    bool last_game_over() const;
    void find_blasts();
    void place_sounds();
    uint32_t blowing() const;
    int score_at(uint16_t addr) const;
    void put_score(uint16_t at, int score);
    // The tile at a place of the upright picture, 32 x 32 of them (two columns out of sight on each side).
    static uint16_t tile_at(int column, int row) { return uint16_t(0x4800 + (31 - column) * 32 + row); }
    uint8_t video(int column, int row) const { return peek(tile_at(column, row)); }
    void show_score(int column, int row, int score);
    void watch(uint16_t addr, uint8_t v);
    template <class Ar> void visit(Ar& ar);

    // The time in the frame is counted so that both processors' cycles are
    // whole: 3.072 MHz and 14.318181 / 8 MHz.
    static constexpr int64_t kMainUnit = 14318181, kSoundUnit = 24576000;
    static constexpr int64_t kFrameUnits = kCyclesPerFrame * kMainUnit;

    Z80 cpu_;
    KonamiSound sound_;
    I8255 controls_, link_; // the players' controls; the sound board and the protection
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> tiles_, sprites_; // a byte a pixel; the tiles, then those of the texts
    ScrambleTexts texts_;
    int texts_version_ = 0;
    std::array<uint16_t, 0x400> shown_{}; // video_, its texts translated
    uint32_t stale_rows_ = ~0u;           // of the picture, a bit each: shown_ is to be done again
    std::array<uint32_t, 32> palette_{};
    std::array<uint8_t, 0x800> ram_{};   // 4000
    std::array<uint8_t, 0x400> video_{}; // 4800
    std::array<uint8_t, 0x100> obj_{};   // 5000: scrolls and colours, sprites, shots
    bool nmi_on_ = false, sky_on_ = false, stars_on_ = false;
    uint16_t asked_ = 0;   // the protection's last orders, four bits each
    uint8_t answer_ = 0;
    uint8_t idle_frames_ = 0; // since the program last showed it is alive
    int cycles_ = 0;       // in the frame; what the last instruction ran over stays
    int next_line_ = kFirstLine; // the first line the beam has not drawn yet
    std::vector<uint32_t> picture_; // as the beam goes
    uint64_t frames_ = 0;
    bool booted_ = false;
    static constexpr int kRanked = 10;
    std::vector<int> listed_; // the application's scores, as last given
    Events events_;
    std::vector<Blast> blasts_;
    uint32_t alive_ = 0, blown_ = 0; // the things of find_blasts() a frame ago, a bit each
    float ship_x_ = 0.0f, bomb_x_ = 0.0f, blast_x_ = 0.0f; // pixels
    float stereo_ = 1.0f;
    KonamiSound::Voices places_{}, places_before_{};
    std::array<uint8_t, 6> heard_{}; // the sound each voice was making
};

} // namespace ae
