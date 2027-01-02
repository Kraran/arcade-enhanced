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
#include "shollow_text.h"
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
    bool copy_from(const Board& other) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override;
    // Each voice comes from what it is the sound of; what comes from nowhere
    // (the tunes) stays where the cabinet has it: an amplifier for each
    // AY-3-8910, one on the left, the other on the right. 0: all in the middle.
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
    void set_text_language(int lang) override;
    // The key or button that starts a game, in capitals (GorfTexts::start_text);
    // it takes the place of "INSERT COIN". Without it, English is the game's own.
    void set_start_key(const std::string& name);

    // What the player up has done in the game.
    int flags() const;   // battles won: as many flags fly on the castle
    int barrels() const; // the ship's guns: 1 to 3, one more each time Satan is beaten in his land
    // The battle under way. Satan first comes alone over the valley; the real
    // one waits past the bridge.
    enum class Scene : uint8_t { None, Demons, Satan, Land };
    Scene scene() const;
    bool shield_on() const { return game_running() && thing(sprite(kShipSlot + 1).code) == Thing::Shield; }

    // What happened in the last frame of a game, for the statistics.
    struct Events {
        int demons = 0;          // shot down, eggs and rocks not counted
        int satans = 0;          // Satan's heads shot, over the valley or in his land
        bool crossed = false;    // the bridge is finished, on to Satan's land
        bool castle = false;     // Satan beaten there
        bool flag = false;       // a battle won
        bool death = false;      // the ship blows up
        bool last_life = false;  // ... and it was the last one
        bool shot = false;       // fired
        bool extra_life = false;
        bool any() const { return demons || satans || crossed || castle || flag || death || shot || extra_life; }
    };
    const Events& events() const { return events_; }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // What the board draws over the background: 128 pictures of 32 x 32, in this order.
    static constexpr int kSlots = 128, kSpriteSize = 32;
    static constexpr int kShipSlot = 64;
    struct Sprite {
        uint8_t code = 0; // 6 bits, then turned over upside down (40) and sideways (80)
        int x = 0, y = 0; // upright, its top left corner
        int picture() const { return code & 0x3F; }
        bool shown() const { return picture() != 0 && x > -kSpriteSize; }
    };
    Sprite sprite(int slot) const;
    // Dot x, y of a picture, upright: 0 to 15, 0 lets everything through.
    uint8_t sprite_dot(uint8_t code, int x, int y) const {
        return sprites_[size_t(code & 0x3F) * 1024 + size_t((31 - x) ^ (code & 0x80 ? 31 : 0)) * 32 + size_t(y ^ (code & 0x40 ? 31 : 0))];
    }
    // What the pictures of the game are of.
    enum class Thing : uint8_t { None, Other, Demon, RedDemon, Blast, Shot, Bomb, Egg, Spear, Satan, Flame, Shield, Ship, Debris, Points };
    static Thing thing(uint8_t code);
    // The background alone, upright, a byte a pixel: its colours, and the
    // sixteen that a sprite takes there (their first one).
    void background(std::vector<uint8_t>& colours, std::vector<uint8_t>& banks) const;
    std::array<uint32_t, 64> palette() const;
    // The background's tiles as they are shown, upright, the texts translated.
    ShollowTexts::Page page() const;
    // The palette's entry for a sprite's dot at a place of the picture.
    uint8_t dot_colour(uint8_t dot, int x, int y) const;
    bool turned_over() const { return control_ & 0x40; }

    // The sound of the last frame at 50 kHz: the six voices, three a chip.
    static constexpr int kTicksPerSample = 5; // of the AY-3-8910's own samples
    using Voices = std::array<float, 6>;
    const std::vector<Voices>& samples() const { return samples_; }
    const Ay8910& chip(int k) const { return chips_[size_t(k)]; }
    // Where each voice is heard, -1 on the left to 1 on the right.
    const std::array<float, 6>& places() const { return places_; }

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
    void draw_background(std::vector<uint8_t>& colours, std::vector<uint8_t>& banks) const;
    void draw();
    void watch();
    void listen();
    void look();
    void place_sounds();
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
    std::vector<uint8_t> tiles_, sprites_; // a byte a pixel; the tiles, then those of the texts
    std::string start_key_;
    std::u32string start_text_;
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
    static constexpr std::array<float, 6> kChipSides = {-1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, 6> places_ = kChipSides, places_before_ = kChipSides;
    std::array<uint8_t, 6> heard_{}; // the sound each voice was making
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
    // Where things were last seen, in the picture: what the sounds come from.
    float ship_at_ = kScreenWidth / 2.0f, hit_at_ = ship_at_, bomb_at_ = ship_at_, satan_at_ = ship_at_;
    std::array<Sprite, size_t(kSlots)> looked_{};
    bool known_program_ = false; // the one the addresses are for
};

} // namespace ae
