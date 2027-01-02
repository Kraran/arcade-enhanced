// Emulation of the 1980 Namco "Pac-Man" / "Puck Man" board: Z80 at
// 3.072 MHz, 36 x 28 tile playfield, eight 16 x 16 sprites, colour PROMs
// and the 3-voice Namco waveform sound generator (WSG).
// Original implementation for Arcade Enhanced. No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "game_text.h"
#include "z80.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace ae {

// Operator settings (DIP switches on the real board). Coinage stays at one
// coin, one credit: the launcher inserts the coins.
struct PacManDips {
    int lives = 3;          // 1, 2, 3 or 5
    int bonus = 10000;      // 10000, 15000, 20000, or 0 for none
    bool hard = false;      // difficulty jumper
    bool alt_names = false; // the other ghost names in the attract mode
    uint8_t value() const;  // the DSW1 byte the game reads
};

// What happens in the game, seen from its work RAM between two frames, for the
// vibration, the light bar and the flash of the application.
struct PacManEvents {
    bool death = false;      // Pac-Man is caught: the dying animation starts
    bool last_life = false;  // ... and it is the last life of the game
    bool ghost_eaten = false;
    bool extra_life = false; // the bonus life
    bool any() const { return death || ghost_eaten || extra_life; }
};

class PacMan;

// Watches a PacMan from frame to frame. Nothing is reported while no game is
// played (the attract mode, whose Pac-Man dies too, stays silent), on the
// first frame seen after reset() (a state loaded, a rewind: what changed is
// not an event) or when the player up changes (the game then swaps the lives).
class PacManWatcher {
public:
    void reset() { valid_ = false; }
    PacManEvents update(const PacMan& pac);

private:
    bool valid_ = false;
    uint8_t death_ = 0, lives_ = 0, eaten_ = 0, player_ = 0;
};

class PacMan : public Board {
public:
    static constexpr double kCpuClockHz = 18432000.0 / 6.0;           // 3.072 MHz
    static constexpr int kCyclesPerFrame = 384 * 264 / 2;            // 50688
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~60.606
    static constexpr int kSoundDivider = 32;                          // WSG clock: CPU / 32 = 96 kHz
    static constexpr double kSoundRate = kCpuClockHz / kSoundDivider;

    // The monitor is rotated: the native raster is 288 x 224, shown upright.
    static constexpr int kNativeWidth = 288, kNativeHeight = 224;
    static constexpr int kScreenWidth = 224, kScreenHeight = 288;

    // Loaded image layout (one block for every chip of the set).
    static constexpr uint32_t kProgram = 0x0000, kProgramSize = 0x4000;
    static constexpr uint32_t kGfx = 0x4000, kGfxSize = 0x2000;      // tiles, then sprites
    static constexpr uint32_t kColours = 0x6000;                     // 32 x 8 bits palette PROM
    static constexpr uint32_t kLookup = 0x6020;                      // 256 x 4 bits lookup PROM
    static constexpr uint32_t kWaves = 0x6120;                       // 256 x 4 bits waveform PROM
    static constexpr uint32_t kImageSize = 0x6220;

    // Work RAM of the game program (read by the application).
    static constexpr uint16_t kState = 0x4E00;        // 3: a game is played
    static constexpr uint16_t kPlayerUp = 0x4E09;     // 0 or 1
    static constexpr uint16_t kLives = 0x4E14;
    static constexpr uint16_t kEnergizer = 0x4DA6;    // 1 while the ghosts are blue
    static constexpr int kDeathFirstCode = 0x34, kDeathLastCode = 0x3F; // Pac-Man's dying pictures
    static constexpr uint16_t kDeath = 0x4DA5;        // Pac-Man's dying animation: 0 alive, then 1 to 12
    static constexpr uint16_t kGhostsEaten = 0x4DD0;  // ghosts eaten since the last energizer (0-4)
    static constexpr uint16_t kOtherLives = 0x4E42;   // the lives of the player not up (the game swaps 4E0A-4E37 with 4E38-4E66)
    static constexpr uint16_t kWaveVoice1 = 0x4ECC;   // tune to play on voice 1 (bit mask), 0 when none
    static constexpr uint16_t kWaveVoice2 = 0x4EDC;   // same on voice 2
    static constexpr uint16_t kCredits = 0x4E6E;      // BCD, FF on free play
    static constexpr uint16_t kTwoPlayers = 0x4E70;
    static constexpr uint16_t kScore1 = 0x4E80;       // 3 bytes BCD, low byte first
    static constexpr uint16_t kScore2 = 0x4E84;
    static constexpr uint16_t kHiScore = 0x4E88;

    PacMan();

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
    bool copy_from(const Board& other) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override;
    void set_pacman_dips(const PacManDips& d) override { dips = d; }
    void set_stereo(float width) override { stereo_ = std::clamp(width, 0.0f, 1.0f); }

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    // Power on runs the ROM and RAM tests, then clears the RAM: the game
    // turns its sound on only after that (latch 5001), and its work RAM
    // means nothing before.
    bool booting() const override { return !booted_; }

    PacManDips dips;
    // The application handles the coins: "CREDIT n" at the bottom of the
    // screen is not drawn.
    bool hide_credit_text = true;
    // The game prints its high score only when a score beats it: a high
    // score restored into its RAM (the best of the saved table) would stay
    // unseen. When its place under "HIGH SCORE" is blank, it is printed
    // there as the game does (digit tiles 0-9, blank 0x40).
    bool show_high_score = true;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v) { write(addr, v); }

    // The direction sent to the game (IN0 bits: 1 up, 2 left, 4 right, 8 down).
    uint8_t joystick() const { return joy_; }

    // The samples of the last frame, at kSoundRate, for tests.
    const std::vector<float>& frame_sound() const { return sound_; }

    // Stereo. The board is mono, and the game does not tie a voice to what
    // makes the sound, but it always uses them the same way (voice 1: credit
    // and extra life; voice 2: the ghosts' siren, blue ghosts and eyes; voice
    // 3: the dots, the fruit, a ghost eaten and the death), and the first
    // two share the music. Each voice is placed where its source is, read
    // from the sprites the game sends to the video hardware.
    // Horizontal positions from -1 (left) to 1 (right), 0 being the middle.
    struct SoundPlaces {
        std::array<float, 3> voice{}; // where each voice is heard
        float pacman = 0.0f;          // Pac-Man
        float ghosts = 0.0f;          // the middle of the ghosts on screen
        int ghosts_seen = 0;          // how many of the four are on screen
        bool music = false;           // a tune is played (voices 1 and 2 stay in the middle)
    };
    SoundPlaces sound_places() const;
    // Centre x of the sprite `slot` (0-7) as drawn, upright, in picture pixels.
    float sprite_centre_x(int slot) const;
    // Picture x of a sprite centre to a position (clamped).
    static float stereo_position(float centre_x);

    // The eight hardware sprites as the video hardware shows them now: code
    // and flips (4FF0, even bytes), colour (4FF0, odd bytes) and the two
    // coordinates (5060-506F). `swapped`: an energizer lasts, and the game
    // has swapped Pac-Man's (5) and the red ghost's (1) slots.
    struct Sprites {
        std::array<uint8_t, 16> attr{};
        std::array<uint8_t, 16> xy{};
        bool swapped = false;
        int code(int i) const { return attr[size_t(i) * 2] >> 2; }
        int colour(int i) const { return attr[size_t(i) * 2 + 1] & 0x1F; }
        // Top-left corner on the native raster (288 x 224, before the quarter turn).
        int native_x(int i) const { return 272 - xy[size_t(i) * 2 + 1]; }
        int native_y(int i) const { return xy[size_t(i) * 2] - 31 + (i <= 2 ? 1 : 0); }
    };
    Sprites sprites() const;
    // Smooth motion: the picture `k` times larger (upright, kScreenWidth * k
    // wide), the tiles from the RAM, the sprites at `place` (native top-left
    // corners, in 1/k pixels). With k = 1 and the sprites' own places, the
    // same picture as render_rgb().
    using Places = std::array<std::array<int, 2>, 8>;
    // Pictures already k times larger (16 k x 16 k, upright, `clear`
    // transparent) in place of the slots' own, null: the slot's own.
    using Pictures = std::array<const std::vector<uint32_t>*, 8>;
    void render_tiles_scaled(uint32_t* out, int k) const;
    // `pose`: when not null, slot `pose_slot` is drawn from this upright
    // 16 x 16 picture (as sprite_upright() makes it, `clear` transparent)
    // instead of its code: an in-between pose.
    void render_sprites_scaled(uint32_t* out, int k, const Places& place, int pose_slot = -1,
                               const uint32_t* pose = nullptr, uint32_t clear = 0,
                               const Pictures* pictures = nullptr) const;
    // Sprite `slot` alone, upright, 16 x 16 (row r, column c of the picture
    // at the top-left corner): `clear` where it is transparent. For the pixel smoothing.
    void sprite_upright(int slot, uint32_t* out, uint32_t clear) const;
    // The same for any picture (code, flips as the low bits of 4FF0, colour).
    void picture_upright(int code, int flips, int colour, uint32_t* out, uint32_t clear) const;
    // A tile's pixel (native): its colour in a colour set, and whether it is
    // drawn at all (not pen 0).
    uint32_t tile_colour(int code, int colour, int x, int y) const {
        return palette_[rom_[kLookup + size_t(colour & 0x1F) * 4 + tiles_[size_t(code) * 64 + size_t(y * 8 + x)]] & 0x0F];
    }
    bool tile_lit(int code, int x, int y) const { return tiles_[size_t(code) * 64 + size_t(y * 8 + x)] != 0; }

private:
    void render_tiles(uint32_t* native) const;
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0() const;
    uint8_t in1() const;
    void sound_write(int reg, uint8_t v);
    void sound_tick();
    void update_joystick();
    void print_high_score();

    Z80 cpu_;
    std::vector<uint8_t> rom_;                // the whole loaded image
    std::array<uint8_t, 0x1000> ram_{};       // 0x4000-0x4FFF: video, colour, work RAM, sprite codes
    std::array<uint8_t, 16> sprite_xy_{};     // 0x5060-0x506F, write only
    std::array<uint8_t, 8> latch_{};          // 0x5000-0x5007: IRQ enable, sound enable, flip...
    std::array<uint8_t, 32> sound_regs_{};    // 0x5040-0x505F, 4 bits each
    std::array<uint32_t, 3> voice_acc_{};
    uint8_t irq_vector_ = 0;
    bool irq_line_ = false;
    bool booted_ = false;      // the sound was turned on once: the tests are over
    uint8_t joy_ = 0;          // the one direction sent (4-way stick), IN0 bits
    uint8_t joy_held_ = 0;     // directions held at the last frame
    int sound_cycles_ = 0;
    int64_t cycle_debt_ = 0;
    uint64_t frames_ = 0;

    // Decoded once from the ROM: a 2-bit pixel per byte, colours as XRGB.
    std::vector<uint8_t> tiles_;   // 256 tiles x 64 pixels, then the letters of text_.extra
    std::vector<uint8_t> sprites_; // 64 sprites x 256 pixels
    TileText text_;                // the texts, for the game language (game_text.h)
    std::array<uint32_t, 32> palette_{};

    std::vector<float> sound_; // this frame, at kSoundRate
    // Each voice's samples (volume applied, not yet scaled), for the stereo mix.
    std::array<std::vector<float>, 3> voice_sound_;
    float stereo_ = 1.0f;                // 0 mono, 1 full width
    std::array<float, 3> pan_{};         // where each voice is now, gliding to pan_to_
    std::array<float, 3> pan_to_{};
};

} // namespace ae
