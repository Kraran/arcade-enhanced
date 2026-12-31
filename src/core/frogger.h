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

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override { sound_.mix(out, frames, rate, {}, {}, 0.0f); }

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
        bool level = false;      // the five bays are filled
        bool death = false;      // the frog dies
        bool last_life = false;  // ... and it was the last one of the game
        bool extra_life = false; // for the points
        bool any() const { return homes || flies || ladies || level || death || extra_life; }
    };
    const Events& events() const { return events_; }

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
    Events events_;
};

} // namespace ae
