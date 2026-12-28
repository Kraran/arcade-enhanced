// Emulation of the 1981 Bally Midway "Satan's Hollow" board (their MCR II
// system): Z80 at 2.5 MHz with a CTC for its interrupts, a background of
// 32 x 30 tiles of 8 x 8 pixels, twice as fine sprites of 32 x 32 over a
// picture of 512 x 480, and the "Super Sound I/O" board: a second Z80, two
// AY-3-8910 whose six voices each go through a gate that sets their level.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (mcr.cpp, mcr_v.cpp and midway.cpp by Aaron Giles: BSD-3-Clause,
// see THIRD-PARTY.txt). No ROM data is embedded here: the player supplies the
// ROM set, only its checksums are listed.
#pragma once

#include "ay8910.h"
#include "board.h"
#include "z80.h"
#include "z80_ctc.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class SatansHollow : public Board {
public:
    // The beam draws the 480 lines in two halves, 60 a second: a frame here
    // is one of them. Each shows the whole picture as it is then.
    static constexpr double kCpuHz = 19968000.0 / 8.0; // 2.496 MHz
    static constexpr int kCyclesPerFrame = 41600;
    static constexpr double kRefreshHz = kCpuHz / kCyclesPerFrame; // 60
    static constexpr int kBeamWidth = 512, kBeamHeight = 480;
    // Upright: the monitor is turned a quarter to the right.
    static constexpr int kScreenWidth = kBeamHeight, kScreenHeight = kBeamWidth;

    // Loaded image layout: the program, the sound board's, the tiles, the
    // sprites, the sound board's timing PROM.
    static constexpr uint32_t kSoundRom = 0xC000, kTiles = 0xF000, kSprites = 0x13000, kTiming = 0x1B000;
    static constexpr uint32_t kImageSize = 0x1B020;

    SatansHollow();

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
    // The sound board has an amplifier for each AY-3-8910, one on the left,
    // the other on the right: 0 puts both in the middle.
    void set_stereo(float width) override { stereo_ = std::clamp(width, 0.0f, 1.0f); }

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

    // What the player up has done in the game.
    int flags() const;   // battles won: as many flags fly on the castle
    int barrels() const; // the ship's guns: 1 to 3, one more each time Satan is beaten in his land
    // The battle under way. Satan first comes alone over the valley; the real
    // one waits past the bridge.
    enum class Scene : uint8_t { None, Demons, Satan, Land };
    Scene scene() const;

    // What happened in the last frame of a game, for the statistics.
    struct Events {
        int demons = 0;          // shot down, eggs and rocks not counted
        int satans = 0;          // Satan's heads shot, over the valley or in his land
        bool crossed = false;    // the bridge is finished, on to Satan's land
        bool castle = false;     // Satan beaten there
        bool flag = false;       // a battle won
        bool death = false;      // the ship blows up
        bool extra_life = false;
        bool any() const { return demons || satans || crossed || castle || flag || death || extra_life; }
    };
    const Events& events() const { return events_; }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The sound of the last frame at 50 kHz: the six voices, three a chip.
    static constexpr int kTicksPerSample = 5; // of the AY-3-8910's own samples
    using Voices = std::array<float, 6>;
    const std::vector<Voices>& samples() const { return samples_; }
    const Ay8910& chip(int k) const { return chips_[size_t(k)]; }

private:
    uint8_t read(uint16_t addr) { return peek(addr); }
    void write(uint16_t addr, uint8_t v) { poke(addr, v); }
    uint8_t in(uint16_t port);
    void out(uint16_t port, uint8_t v);
    uint8_t sound_read(uint16_t addr);
    void sound_write(uint16_t addr, uint8_t v);
    void run_sound_to(int64_t t);
    void set_gains();
    void build_gates();
    void unpack_pictures();
    void draw();
    void watch();
    void listen();
    bool sound_ready() const;
    template <class Ar> void visit(Ar& ar);
    bool possible() const;

    // The time in the frame is counted in 125ths of a cycle of the main
    // processor, 156ths of one of the sound board's (2 MHz).
    static constexpr int64_t kMainUnit = 125, kSoundUnit = 156;
    static constexpr int64_t kFrameUnits = kCyclesPerFrame * kMainUnit;
    static constexpr int64_t kTickUnits = Ay8910::kClocksPerSample * kSoundUnit;
    static constexpr int64_t kInterruptUnits = 40 * kSoundUnit; // the counter of its interrupts: 50 kHz

    Z80 cpu_, sound_cpu_;
    Z80Ctc ctc_;
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> tiles_, sprites_; // a byte a pixel
    std::array<uint8_t, 0x800> ram_{};     // C000, kept by a battery
    std::array<uint8_t, 0x200> sprite_ram_{};
    std::array<uint8_t, 0x800> video_{};   // the last 128 bytes also set the colours
    std::array<uint16_t, 64> colours_{};   // 9 bits
    uint8_t control_ = 0;                  // coin counters, picture turned over
    uint8_t idle_frames_ = 0;              // since the program last showed it is alive

    std::array<uint8_t, 0x400> sound_ram_{};
    std::array<uint8_t, 4> orders_{};      // from the program to the sound board
    uint8_t answer_ = 0;                   // and back
    std::array<Ay8910, 2> chips_{};
    uint8_t interrupt_count_ = 0;          // 7 bits, the last one interrupts
    std::array<float, 16> gates_{};
    std::array<float, 6> gains_{};

    int64_t now_ = 0;        // the main processor's cycles since the start
    int64_t t_ = 0;          // units in the frame
    int64_t sound_t_ = 0;    // the sound processor's
    int64_t next_tick_ = 0, next_interrupt_ = 0;
    uint8_t ticks_ = 0;      // in the sample being made
    Voices sum_{};
    std::vector<Voices> samples_;
    float stereo_ = 1.0f;
    std::array<double, 2> bass_{}; // what is constant is not heard

    std::vector<uint8_t> picture_; // colours 0-63, as the beam goes
    std::vector<uint8_t> banks_;   // while drawing: the sprites' colours and pixels
    uint64_t frames_ = 0;
    bool booted_ = false;

    struct Seen {
        bool valid = false;
        int player = 0, reserve = 0, flags = 0, beaten = 0;
        uint8_t ship = 0, scene = 0;
    };
    Seen now_seen() const;
    Seen seen_;
    Events events_;
    bool known_program_ = false; // the one the addresses are for
};

} // namespace ae
