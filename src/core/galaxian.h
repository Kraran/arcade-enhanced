// Emulation of the 1979 Namco "Galaxian" board: Z80 at 3.072 MHz, a 32 x 32
// tile playfield whose columns scroll one by one, eight 16 x 16 sprites,
// eight shots drawn by the hardware, the star field and the analog sound
// (a tone generator, the swarm hum, the shot and the explosion), the last
// one approximated from the schematics.
// Original implementation for Arcade Enhanced. No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "z80.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

// Operator settings (DIP switches on the real board). Coinage stays at one
// coin, one credit: the launcher inserts the coins.
struct GalaxianDips {
    int lives = 3;       // 2 or 3
    int bonus = 7000;    // 7000, 10000, 12000 or 20000
    uint8_t value() const; // the IN2 byte the game reads
};

class Galaxian : public Board {
public:
    static constexpr double kCpuClockHz = 18432000.0 / 6.0;            // 3.072 MHz
    static constexpr int kCyclesPerFrame = 384 * 264 / 2;             // 50688
    static constexpr int kCyclesPerLine = kCyclesPerFrame / 264;      // 192
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~60.606

    // The monitor is rotated: the native raster is 256 x 224 (lines 16 to
    // 239 of the 264), shown upright.
    static constexpr int kNativeWidth = 256, kNativeHeight = 224, kFirstLine = 16;
    static constexpr int kScreenWidth = 224, kScreenHeight = 256;

    // Loaded image layout (one block for every chip of the set).
    static constexpr uint32_t kProgram = 0x0000, kProgramSize = 0x4000;
    static constexpr uint32_t kGfx = 0x4000, kGfxSize = 0x1000; // two bit planes of 2 KiB
    static constexpr uint32_t kColours = 0x5000;                // 32 x 8 bits palette PROM
    static constexpr uint32_t kImageSize = 0x5020;

    // Work RAM of the game program (read by the application), checked on
    // the real ROM.
    static constexpr uint16_t kCredits = 0x4002;     // binary
    static constexpr uint16_t kState = 0x4005;       // 1 attract, 2 credits in, 3 player 1 plays, 4 player 2
    static constexpr uint16_t kPlayerUp = 0x400D;    // 0 or 1
    static constexpr uint16_t kTwoPlayers = 0x400E;  // 0: one player, 1: two
    static constexpr uint16_t kScore1 = 0x40A2;      // 3 bytes BCD, low byte first
    static constexpr uint16_t kScore2 = 0x40A5;
    static constexpr uint16_t kHiScore = 0x40A8;
    static constexpr uint16_t kLives = 0x421D;       // ships of the player up, the one in play included

    Galaxian();

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    RomLoadResult load_roms(const std::string& path) override;
    // `image` as load_roms() builds it (kImageSize bytes).
    void load_image(const std::vector<uint8_t>& image);
    void reset() override;
    void run_frame() override;
    uint64_t frame_count() const override { return frames_; }

    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override;
    // Read by the game at power on only: they take effect at the next reset().
    void set_galaxian_dips(const GalaxianDips& d) override { dips = d; }

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return !booted_; }

    GalaxianDips dips;
    // The application handles the coins: "CREDIT n" at the bottom of the
    // screen is not drawn.
    bool hide_credit_text = true;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The sound latches as the game set them last (bits 0-7: FS1, FS2, FS3,
    // HIT, -, FIRE, VOL1, VOL2), the swarm hum speed (4 bits) and the pitch
    // of the tone generator (0xFF: silent).
    uint8_t sound_latch() const;
    uint8_t lfo() const { return lfo_; }
    uint8_t pitch() const { return pitch_; }
    bool stars_on() const { return stars_on_; }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0() const;
    uint8_t in1() const;
    void render_native(uint32_t* native) const;
    uint32_t credit_rows() const; // tile rows of the last column holding "CREDIT n"
    void sound_event(int reg, uint8_t v);

    Z80 cpu_;
    std::vector<uint8_t> rom_;          // the whole loaded image
    std::array<uint8_t, 0x400> ram_{};  // 0x4000-0x43FF work RAM
    std::array<uint8_t, 0x400> vram_{}; // 0x5000-0x53FF tiles
    std::array<uint8_t, 0x100> obj_{};  // 0x5800-0x58FF column scroll and colour, sprites, shots
    std::array<uint8_t, 8> sound_{};    // 0x6800-0x6807 latches, bit 0 each
    uint8_t lfo_ = 0;                   // 0x6004-0x6007
    uint8_t pitch_ = 0xFF;              // 0x7800
    bool nmi_on_ = false;               // 0x7001
    bool stars_on_ = false;             // 0x7004
    bool flip_x_ = false, flip_y_ = false; // 0x7006, 0x7007 (cocktail cabinet only)
    bool booted_ = false;
    uint32_t star_origin_ = 0;          // where the star generator starts this frame
    int frame_cycles_ = 0;              // cycles run in the frame under way
    int64_t cycle_debt_ = 0;
    uint64_t frames_ = 0;
    int boot_frames_ = 0;

    // Decoded once from the ROM: a 2-bit pixel per byte, colours as XRGB.
    std::vector<uint8_t> tiles_;   // 256 tiles x 64 pixels
    std::vector<uint8_t> sprites_; // 64 sprites x 256 pixels
    std::array<uint32_t, 32> palette_{};

    // Sound writes of the frame, at their cycle, played back by mix_sound().
    struct SoundWrite {
        int cycle;
        uint8_t reg; // 0-7 latches, 8 swarm hum speed, 9 pitch
        uint8_t value;
    };
    std::vector<SoundWrite> sound_writes_;
    // The sound circuit as mix_sound() last left it.
    struct Analog {
        std::array<uint8_t, 8> latch{};
        uint8_t lfo = 0, pitch = 0xFF;
        double tone_phase = 0.0;   // steps of the 4-bit tone counter, fractional
        int tone_count = 0;        // the counter (0-15)
        double ramp = 1.0 / 3.0;   // swarm hum: the 555's capacitor, in units of 5 V
        std::array<double, 3> fs_phase{};  // the three swarm oscillators, 0-1
        double fs_lp = 0.0;        // their mixing capacitor
        uint32_t lfsr = 0;         // the noise generator
        double noise_clock = 0.0;
        int noise = 0;             // latched noise bit
        double hit_env = 0.0;      // explosion: its capacitor
        double bp1 = 0.0, bp2 = 0.0; // explosion: band-pass filter
        double fire_cv = 0.0;      // shot: falling control voltage (0-1)
        double fire_env = 0.0;     // shot: its capacitor
        double fire_phase = 0.0;   // shot: the 555, 0-1
        double dc = 0.0;           // output coupling capacitor
    } an_;
};

} // namespace ae
