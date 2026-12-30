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
#include "z80.h"

#include <array>
#include <cstdint>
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

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override { sound_.mix(out, frames, rate); }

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

    // What happened in the last frame, in a game.
    struct Events {
        int hits = 0;            // targets destroyed, without the bases
        int tanks = 0;           // the fuel tanks among them
        bool sector = false;     // on to the next sector
        bool base = false;       // the base destroyed: a new mission
        bool death = false;      // the ship blows up
        bool last_life = false;  // ... and it was the last one
        bool extra_life = false; // for the points
        bool any() const { return hits || tanks || sector || base || death || extra_life; }
    };
    const Events& events() const { return events_; }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The application puts the coins in itself: their count is not shown.
    bool hide_credit_text = true;

    const KonamiSound& sound() const { return sound_; }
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
    void draw_to(int line);
    void draw_sky(int line, uint32_t* to) const;
    int score_at(uint16_t addr) const;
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
    std::vector<uint8_t> tiles_, sprites_; // a byte a pixel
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
    Events events_;
};

} // namespace ae
