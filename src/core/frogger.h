// Emulation of the 1981 Konami "Frogger" board: a sister of Scramble's
// (scramble.h), so of Galaxian's: a Z80 at 3.072 MHz, 32 x 32 tiles whose
// columns scroll one by one, eight 16 x 16 sprites. It has no shots nor stars,
// but the upper half of the picture is blue (the river), two 8255 for the
// controls, and Konami's sound board with a single chip (KonamiSound).
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (galaxian.cpp and galaxian_v.cpp by Aaron Giles, Couriersud,
// Stephane Humbert and Robbbert: BSD-3-Clause, see THIRD-PARTY.txt). No ROM
// data is embedded here: the player supplies the ROM set, only its checksums
// are listed.
#pragma once

#include "board.h"
#include "frogger_text.h"
#include "i8255.h"
#include "konami_sound.h"
#include "z80.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class Frogger : public Board {
public:
    static constexpr double kCpuHz = 18432000.0 / 6.0; // 3.072 MHz
    static constexpr int kCyclesPerLine = 192, kLines = 264;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines;
    static constexpr double kRefreshHz = kCpuHz / kCyclesPerFrame; // ~60.606
    // The beam draws 256 x 224 (lines 16 to 239); the monitor is turned a
    // quarter to the right.
    static constexpr int kBeamWidth = 256, kBeamHeight = 224, kFirstLine = 16;
    static constexpr int kScreenWidth = kBeamHeight, kScreenHeight = kBeamWidth;
    static constexpr int kRiver = 128; // the picture is blue down to there
    static constexpr uint32_t kWater = 0x000047;

    // Loaded image layout: the program, the sound board's, the graphics (two
    // planes), the colours' PROM.
    static constexpr uint32_t kProgram = 0, kSoundRom = 0x4000, kGfx = 0x6000, kColours = 0x7000;
    static constexpr uint32_t kImageSize = 0x7020;

    Frogger();

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    RomLoadResult load_roms(const std::string& path) override;
    void load_image(const std::vector<uint8_t>& image); // as in the chips, their wires still crossed
    void reset() override;
    void run_frame() override;
    uint64_t frame_count() const override { return frames_; }

    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;
    bool copy_from(const Board& other) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override { sound_.mix(out, frames, rate, places_before_, places_, stereo_); }
    void set_stereo(float width) override { stereo_ = width; }
    void set_text_language(int lang) override;
    void set_own_texts(bool own) override;
    // The key or button that starts a game, in capitals (GorfTexts::start_text).
    void set_start_key(const std::string& name);
    bool playing() const; // a game is on, up to the pages that follow it
    int homes_filled(int player) const; // of the board they are on; none as soon as the fifth is
    int board_number(int player) const; // from 1 on; the next one once the five frogs are counted
    int texts_version() const { return texts_version_; } // changes with their words

    // Over as soon as "GAME OVER" is there for the last player.
    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    void set_score_list(const std::vector<ScoreEntry>& list) override;
    bool booting() const override { return !booted_; }
    bool speaking() const override { return booted_ && last_game_over(); } // its last tune

    // What happened in the last frame, in a game.
    struct Events {
        int homes = 0;           // frogs in their bay
        int flies = 0;           // ... with a fly in it
        int ladies = 0;          // ... with the lady frog on their back
        int bay = 0;             // the last one's, 0 to 4
        bool level = false;      // the five bays are filled
        bool death = false;      // the frog dies
        bool last_life = false;  // ... and it was the last one of the game
        bool extra_life = false; // for the points
        bool any() const { return homes || flies || ladies || level || death || extra_life; }
    };
    const Events& events() const { return events_; }

    // For the effects: what the picture is made of, upright.
    static constexpr int kSpriteSlots = 8, kSpriteSize = 16, kSpritesTop = 17;
    static constexpr int kRows = 32, kRowLength = 256; // rows of tiles go round this many pixels
    static constexpr int kBays = 5;
    static constexpr float bay_x(int bay) { return 15.0f + 48.0f * float(bay); } // its middle
    struct Sprite {
        int x = 0, y = 0; // the top left corner
        uint8_t code = 0, flips = 0, colour = 0; // flips: 1 left to right, 2 top to bottom
        bool shown = false;
    };
    Sprite sprite(int k) const;
    uint8_t sprite_dot(const Sprite& s, int x, int y) const; // 0: clear
    // The players' frogs have their own slot; the drawings of one alive.
    static constexpr int kFrogSlot = 1;
    static constexpr uint8_t kTwoHundred = 0x19; // the points of a fly or of a lady, for a while
    static constexpr bool is_frog(uint8_t code) { return code == 28 || code == 30 || code == 31 || code == 33; }
    // Its death's drawings, before the skull: in the water, on the road.
    static constexpr bool is_drowning(uint8_t code) { return code >= 34 && code <= 36; }
    static constexpr bool is_crushed(uint8_t code) { return code >= 57 && code <= 59; }
    uint32_t colour(uint8_t set, uint8_t dot) const { return palette_[size_t(set) * 4 + dot]; }
    // The row's first tile shows this many pixels to the right of its place, 16 pixels left of the picture.
    int row_shift(int row) const;
    uint8_t row_colour(int row) const;
    uint16_t shown_tile(int row, int column) const { return shown_[size_t(31 - column) * 32 + size_t(row)]; }
    uint8_t tile_dot(uint16_t tile, int x, int y) const { return tiles_[size_t(tile) * 64 + size_t(7 - x) * 8 + size_t(y)]; }
    int rows_shown() const { return hide_credit_text && credit_row() ? 31 : 32; }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The application puts the coins in itself: their count is not shown.
    bool hide_credit_text = true;

    const KonamiSound& sound() const { return sound_; }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t pins(int port) const;
    void sound_orders();
    void draw_line(int line);
    void draw_to(int line);
    bool credit_row() const;
    bool last_game_over() const;
    int score_at(uint16_t addr) const;
    void put_score(uint16_t at, int score);
    void watch(uint16_t addr, uint8_t v);
    void show_texts();
    void texts_changed();
    void place_sounds();
    template <class Ar> void visit(Ar& ar);

    // The time in the frame is counted so that both processors' cycles are
    // whole: 3.072 MHz and 14.318181 / 8 MHz.
    static constexpr int64_t kMainUnit = 14318181, kSoundUnit = 24576000;
    static constexpr int64_t kFrameUnits = kCyclesPerFrame * kMainUnit;

    Z80 cpu_;
    KonamiSound sound_{KonamiSound::Chips::One};
    I8255 controls_, link_; // the players' controls; the sound board
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> tiles_, sprites_; // a byte a pixel
    std::array<uint32_t, 32> palette_{};
    std::array<uint8_t, 0x800> ram_{};   // 8000
    std::array<uint8_t, 0x400> video_{}; // A800
    std::array<uint8_t, 0x100> obj_{};   // B000: scrolls and colours, sprites
    bool nmi_on_ = false;
    uint8_t idle_frames_ = 0; // since the program last showed it is alive
    int cycles_ = 0;       // in the frame; what the last instruction ran over stays
    int next_line_ = kFirstLine; // the first line the beam has not drawn yet
    std::vector<uint32_t> picture_; // as the beam goes
    uint64_t frames_ = 0;
    bool booted_ = false;
    bool placing_ = false; // a frog has just left the reserve: it is on the board one frame later
    std::vector<int> listed_; // the application's scores, as last given
    std::array<std::string, 5> names_; // and who made the first ones
    Events events_;
    // The tiles as they are shown, their texts in the player's language.
    std::array<uint16_t, 0x400> shown_{};
    uint32_t stale_rows_ = ~0u; // written since
    int texts_version_ = 0;
    std::string start_key_;
    std::u32string start_text_;
    // Where each voice of the sound board is heard, and what it plays there.
    KonamiSound::Voices places_{}, places_before_{};
    std::array<uint8_t, 3> heard_{};
    float stereo_ = 0.0f, frog_x_ = 0.0f, fly_x_ = 0.0f;
};

} // namespace ae
