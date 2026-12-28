// Emulation of the 1981 Sigma Enterprises "Spiders" board: 6809 at 0.7 MHz
// (2.8 MHz crystal divided by the chip), 48 KB of RAM holding two pictures of
// three one-bit planes that the program draws itself, a 6845 for the beam,
// graphics ROMs read byte by byte through a PIA, and a sound board with a 6802
// and discrete circuits.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (spiders.cpp by K.Wilkins and Zsolt Vasvari, spiders_a.cpp by
// Derrick Renaud and Hans Andersson: BSD-3-Clause, see THIRD-PARTY.txt).
// No ROM data is embedded here: the player supplies the ROM set, only its
// checksums are listed.
#pragma once

#include "board.h"
#include "m6800.h"
#include "m6809.h"
#include "pia6821.h"
#include "spiders_sound.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class Spiders : public Board {
public:
    // Times are in cycles of the main processor, which are also the beam's
    // characters (8 pixels).
    static constexpr double kCpuHz = 700000.0;
    static constexpr int kCharsPerLine = 45, kLines = 276, kVisibleLines = 224;
    static constexpr int kCyclesPerFrame = kCharsPerLine * kLines; // 12420
    static constexpr double kRefreshHz = kCpuHz / kCyclesPerFrame; // ~56.36
    // The beam draws 256 x 224; the monitor is turned.
    static constexpr int kScreenWidth = 224, kScreenHeight = 256;

    // Loaded image layout: the program (C000-FFFF), the graphics, the sound
    // board's program.
    static constexpr uint32_t kGraphics = 0x4000, kGraphicsSize = 0x7000, kSoundRom = 0xB000;
    static constexpr uint32_t kImageSize = 0xB800;

    Spiders();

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
    bool booting() const override { return !booted_; }

    // Operator switches, at their factory settings (MAME's DSW1-3): one coin a
    // play, 3 ships, a bonus at 15,000 points.
    std::array<uint8_t, 3> dips = {0xFF, 0x7F, 0x00};

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // Where the game keeps things (found by reading the ROM and by playing).
    // Player 1's record is followed by player 2's: the wave's number (BCD, one
    // more as it begins), 3 bytes on the ships in reserve, 5 on the score.
    static constexpr uint16_t kStep = 0x1C00; // 0 attract mode, 1 waits for start, 2 between two ships, 3 and more in play
    static constexpr uint16_t kFreePlay = 0x1C0C, kPlaysPerCoin = 0x1C0D, kCredits = 0x1C12, kHighScore = 0x1C13;
    static constexpr uint16_t kPlayerUp = 0x1C1E, kTwoPlayers = 0x1C1F, kKilled = 0x1C23, kPlayer = 0x1C24;
    static constexpr uint16_t kPlayerSize = 0x13, kReserve = 3, kScore = 5;

    // What happened in the last frame.
    struct Events {
        bool death = false;      // the ship, or the web closed round the garden
        bool extra_life = false;
        bool wave = false;       // a wave was cleared
        int spiders = 0;         // shot down
    };
    const Events& events() const { return events_; }

    // The sound of the last frame, one sample every 15 cycles.
    static constexpr int kCyclesPerSample = 3 * SpidersSound::kStepsPerSample;
    static constexpr int kSamplesPerFrame = kCyclesPerFrame / kCyclesPerSample; // 828, exactly
    const std::vector<SpidersSound::Voices>& samples() const { return samples_; }
    SpidersSound& sound() { return sound_; }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t sound_read(uint16_t addr);
    void sound_write(uint16_t addr, uint8_t v);
    uint8_t buttons() const;
    uint8_t stick() const;
    void update_lines(); // the interrupts of the main processor
    void send_command(); // what the sound board's PIA receives
    void run_sound_to(int64_t t);
    void draw();
    void watch();
    uint16_t record(int player) const { return uint16_t(kPlayer + (player ? kPlayerSize : 0)); }
    template <class Ar> void visit(Ar& ar);
    bool possible() const;

    M6809 cpu_;
    M6800 sound_cpu_;
    std::vector<uint8_t> rom_;
    std::array<uint8_t, 0xC000> ram_{};
    std::array<uint8_t, 8> nvram_{}; // the operator's coin counts
    std::array<uint8_t, 128> sound_ram_{};
    Pia6821 inputs_pia_, video_pia_, control_pia_, sound_pia_;

    // The 6845: the program sets the usual picture once, then only moves its start.
    uint8_t crtc_index_ = 0;
    std::array<uint8_t, 18> crtc_{};
    uint16_t graphics_at_ = 0; // the next graphics byte

    std::array<uint8_t, size_t(kScreenWidth) * kScreenHeight> picture_{}; // colours 0-7, upright
    int64_t t_ = 0;       // in the frame, 0 as the vertical blank starts
    int64_t sound_t_ = 0; // the sound board's time, in 14ths of a cycle
    int sampled_ = 0;     // samples made in this frame
    uint64_t frames_ = 0;
    bool booted_ = false;

    SpidersSound sound_;
    std::vector<SpidersSound::Voices> samples_;
    Events events_;
    struct Seen { // what the last frame left in the game's memory
        uint8_t step = 0, reserves = 0, wave = 0, killed = 0, player = 0;
    } seen_;
    bool out_ = false;  // the current player's ship has left the reserve
    bool over_ = false; // the last ship is lost
    // The amplifier's coupling: what is constant is not heard.
    double bass_ = 0.0;
};

} // namespace ae
