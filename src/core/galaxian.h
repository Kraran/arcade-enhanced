// Emulation of the 1979 Namco "Galaxian" board, and of its 1980 Nichibutsu
// variant for Moon Cresta (Variant::MoonCresta: the same parts at other
// addresses, twice the graphics in banks, another mix of the sound): Z80 at 3.072 MHz, a 32 x 32
// tile playfield whose columns scroll one by one, eight 16 x 16 sprites,
// eight shots drawn by the hardware, the star field and the analog sound
// (GalaxianSound: a tone generator, the swarm hum, the shot and the
// explosion), each source placed in the stereo field where it comes from.
// Original implementation for Arcade Enhanced. No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "game_text.h"
#include "galaxian_sound.h"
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

// What happens in the game, seen from its work RAM and sound latches between
// two frames, for the vibration, the light bar and the flash of the application.
struct GalaxianEvents {
    bool shot = false;       // the player fires
    bool death = false;      // the player's ship blows up
    bool last_life = false;  // ... and it was the last ship of the game
    bool extra_life = false; // the bonus ship
    bool any() const { return shot || death || extra_life; }
};

class Galaxian;

// Watches a Galaxian from frame to frame. Nothing is reported while no game is
// played (the attract mode), on the first frame seen after reset() (a state
// loaded, a rewind) or when the player up changes.
class GalaxianWatcher {
public:
    void reset() {
        valid_ = false;
        reloading_ = false;
    }
    GalaxianEvents update(const Galaxian& g);

private:
    bool valid_ = false;
    bool reloading_ = false; // the ships were cleared for the other player's
    uint8_t latch_ = 0, lives_ = 0, player_ = 0;
};

class Galaxian : public Board {
public:
    enum class Variant { Galaxian, MoonCresta };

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
    // Graphics: two bit planes, of 2 KiB each on Galaxian (the second at
    // kGfx + 0x800), of 4 KiB on Moon Cresta (at kGfx + 0x1000).
    static constexpr uint32_t kGfx = 0x4000, kGfxSize = 0x2000;
    static constexpr uint32_t kColours = 0x6000;                // 32 x 8 bits palette PROM
    static constexpr uint32_t kImageSize = 0x6020;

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
    static constexpr uint16_t kSavedLives1 = 0x4195; // player 1's ships, kept there while player 2 plays
    static constexpr uint16_t kSavedLives2 = 0x41B5; // player 2's, while player 1 plays
    static constexpr int kSwarmFirstColumn = 4, kSwarmLastColumn = 12; // tile columns of the swarm
    static constexpr int kShipColumn = 26;           // the player's ship: tiles of columns 26-29, moved by their scroll

    // The work RAM facts of each variant. Moon Cresta's (mouncrst, checked
    // on the real ROM) differ: `state` is 1 while a game or the attract
    // mode's demo plays, a game being played when `playing` is 1 too; `boot`
    // is set once its start-up is over. Its player blocks swap: score1 and
    // lives are the player up's, saved_lives1/2 the other's (score2 unused).
    // Its scores are BCD with the high byte first; while a player plays,
    // the other's score is kept at saved_score1 (player 1's) or 2.
    struct Facts {
        uint16_t credits, state, player_up, two_players, score1, score2, hi_score, lives, saved_lives1, saved_lives2;
        uint16_t saved_score1, saved_score2;
        uint16_t boot, playing;
        bool swapped_blocks, high_first;
    };
    static constexpr Facts kGalaxianFacts = {kCredits, kState, kPlayerUp, kTwoPlayers, kScore1, kScore2,
                                             kHiScore, kLives, kSavedLives1, kSavedLives2, 0, 0, kState, 0, false, false};
    static const Facts kMoonCrestaFacts;
    const Facts& facts() const { return variant_ == Variant::MoonCresta ? kMoonCrestaFacts : kGalaxianFacts; }

    explicit Galaxian(Variant v = Variant::Galaxian);
    Variant variant() const { return variant_; }
    bool moon_cresta() const { return variant_ == Variant::MoonCresta; }

    static const GameInfo kInfo;
    static const GameInfo kMoonCrestaInfo;
    const GameInfo& info() const override { return moon_cresta() ? kMoonCrestaInfo : kInfo; }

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
    // Read by the game at power on only: they take effect at the next reset().
    void set_galaxian_dips(const GalaxianDips& d) override { dips = d; }
    void set_stereo(float width) override { stereo_ = width < 0.0f ? 0.0f : width > 1.0f ? 1.0f : width; }

    // Stereo. The board is mono; each of its four sources is placed where
    // what makes it is on the screen: the shot and the explosion (the
    // player's ship blowing up) at the ship, the swarm hum at the middle of
    // the aliens still in the swarm, the tone generator with the diving
    // aliens while it whistles their dive, where an alien blew up for the
    // tune of its explosion, in the middle for the other tunes. Positions from -1 (left) to 1 (right).
    struct SoundPlaces {
        std::array<float, GalaxianSound::kVoices> voice{}; // where each source is heard
        float ship = 0.0f;
        float swarm = 0.0f;
        int aliens = 0; // aliens counted in the swarm (0: none, the hum then in the middle)
        float divers = 0.0f;
        int diving = 0;       // aliens out of the swarm on the screen (0: none, divers where last seen)
        bool whistle = false; // the tone generator whistles a dive
        float boom = 0.0f;
        bool booming = false; // an alien explosion's tune: the tone where it blew up
    };
    SoundPlaces sound_places() const;
    SoundPlaces moon_cresta_places(SoundPlaces p) const;
    // Moon Cresta: the rocket's stages drawn in tiles (1 to 3; 0: none).
    int rocket_stages() const;
    // Which stages (bit 0: the first, tiles 40-43; bit 1: 44-4B; bit 2: 4C-53).
    int rocket_stage_mask() const;
    // What became of each stage (I, II, III) of the player up's rocket, as
    // the game keeps it: right at any time, also when no tile shows the
    // rocket (it blew up, arrives, docks).
    enum class RocketStage : uint8_t {
        Lost = 0,
        InPlay = 1,  // in the rocket the player flies
        Moving = 2,  // flying in or out, or coming down to dock
        Waiting = 3, // not used yet, or left over from a rocket hit
    };
    std::array<RocketStage, 3> rocket_stage_states() const;
    // A sprite's picture, upright, 16 x 16 (kClear where none), in a colour
    // set: its pixels as the board draws it unflipped.
    std::array<uint32_t, 256> sprite_picture(int code, int colour) const;
    // A sprite code (object RAM bits 0-5) as the picture drawn (Moon
    // Cresta's banks), and that picture's pens (16 x 16, native).
    int shown_sprite(int code) const { return sprite_code(code); }
    // A tile's pens (8 x 8, native), the code of a cell of the video RAM (line
    // * 32 + column), the colour set of a column, and a colour of a set.
    const uint8_t* tile_pens(int code) const { return &tiles_[size_t(code) * 64]; }
    uint8_t cell_code(int cell) const { return vram_[size_t(cell)]; }
    int column_colour(int col) const { return obj_[size_t(col) * 2 + 1] & 7; }
    uint32_t colour(int set, int pen) const { return palette_[size_t(set * 4 + pen)]; }
    const uint8_t* sprite_pens(int shown) const { return &sprites_[size_t(shown) * 256]; }
    // Moon Cresta: a metallic clunk when a stage docks (the board has none;
    // the application's setting), heard where the rocket is.
    bool dock_clunk = true;
    // Frames since the last docking, the moment the stage coming down
    // touches the rocket (-1: none yet, or a state loaded).
    int frames_since_docking() const { return docked_at_ < 0 ? -1 : int(frame_count() - uint64_t(docked_at_)); }
    int64_t docked_at() const { return docked_at_; }
    // One sample of the clunk, t seconds after the docking (0 after its end).
    static float clunk_sample(double t, uint32_t& noise);
    static constexpr double kClunkSeconds = 0.7;
    // Centre x of the player's ship, upright, in picture pixels.
    float ship_centre_x() const;
    // Picture x to a position (clamped): the ship's centre goes from 5 to 216.
    static float stereo_position(float centre_x);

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

    GalaxianDips dips;
    // The application handles the coins: "CREDIT n" at the bottom of the
    // screen is not drawn, nor, while a game is played, "JEUTEL" beside it
    // (Moon Cresta, mouncrst).
    bool hide_credit_text = true;
    // false: the board's star field is not drawn (the application draws its
    // own behind the picture); stars_on() still tells when the game shows it.
    bool draw_stars = true;

    // The board's memory as its CPU sees it (Moon Cresta: RAM at 0x8000...).
    // Moon Cresta's program turns the interrupt off for a few instructions
    // now and then. When the blank comes just then, the board loses that
    // frame: everything stands still, then goes on. On: the interrupt waits
    // for these few instructions, and no frame is lost.
    bool quick = false;
    static constexpr int kNmiWait = 256; // cycles, at most (at most 41 seen)

    // Moon Cresta speaks French: the other languages, English included, are
    // translations (mooncresta_phrases). One English line left in its
    // program is put in French there.
    void set_text_language(int lang) override;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The sound latches as the game set them last (bits 0-7: FS1, FS2, FS3,
    // HIT, -, FIRE, VOL1, VOL2), the swarm hum speed (4 bits) and the pitch
    // of the tone generator (0xFF: silent).
    uint8_t sound_latch() const;

    // Smooth motion (GalaxianMotion). Where the moving things are, as the
    // object RAM gives them (column scrolls, sprite and shot coordinates),
    // as reals: between two frames they are in between.
    struct Placement {
        std::array<double, 32> scroll{};          // each tile column
        std::array<double, 8> sprite_y{}, sprite_x{}; // sprite bytes 0 and 3
        std::array<double, 8> shot_y{}, shot_x{};     // shot bytes 1 and 3
        bool hide_flame = false; // Moon Cresta: the rocket's flame tiles (54-5F) not drawn (an effect draws its own)
        bool hide_rocket_boom = false; // the player's explosion not drawn, an effect draws its own (Moon Cresta: sprites 30-3F; Galaxian: tiles C0-FF of the ship's columns)
        bool hide_enemy_boom = false;  // the aliens' explosion sprites (1C-1F, Moon Cresta's comets' 60-67) not drawn (same)
        // In-between poses (Moon Cresta's aliens turning or coming closer):
        // the sprite's picture turned about its centre by this (radians, in
        // the native picture), and scaled by `sprite_scale` about
        // `sprite_cx/cy` (native picture pixels, 8 = the middle), drawn
        // with that point at `sprite_ox/oy` in the sprite's 16 x 16 frame.
        std::array<double, 8> sprite_turn{};
        std::array<double, 8> sprite_scale{1, 1, 1, 1, 1, 1, 1, 1};
        std::array<double, 8> sprite_cx{8, 8, 8, 8, 8, 8, 8, 8}, sprite_cy{8, 8, 8, 8, 8, 8, 8, 8};
        std::array<double, 8> sprite_ox{8, 8, 8, 8, 8, 8, 8, 8}, sprite_oy{8, 8, 8, 8, 8, 8, 8, 8};
        // Galaxian's in-between pictures (GalaxianPoses), native, k times
        // larger, kClear where none: a sprite's (16 x 16, as drawn), and
        // those of tiles (w x h of them from column `col`, line `row`), in
        // place of the cells marked in `hidden_cells` (0x400, or null). They
        // stay as they are for the whole frame. Without the pixel smoothing.
        struct TilePicture {
            int col, row, w, h;
            const std::vector<uint32_t>* picture;
        };
        std::array<const std::vector<uint32_t>*, 8> sprite_picture{};
        std::vector<TilePicture> tile_pictures;
        const std::vector<uint8_t>* hidden_cells = nullptr;
    };
    static Placement placement_of(const std::array<uint8_t, 0x100>& obj);
    const std::array<uint8_t, 0x100>& object_ram() const { return obj_; }
    static constexpr uint32_t kClear = 0x01000000u; // a transparent pixel (the colours never use the top byte)
    // The picture, upright, k times larger (kScreenWidth * k wide), the
    // moving things at `pl` on a grid 1/k pixel fine. `level` 1-3: each
    // layer smoothed (Scale2x/3x/4x as scale.h, k must be its factor): the
    // stars, each group of tile columns scrolling together, each sprite.
    // Stars and tiles are this frame's.
    void render_scaled(uint32_t* out, int k, const Placement& pl, int level) const;
    uint8_t lfo() const { return lfo_; }
    uint8_t pitch() const { return pitch_; }
    bool stars_on() const { return stars_on_; }

private:
    // A Moon Cresta address as the Galaxian part at the same place (0xFFFF:
    // nothing there); Galaxian's unchanged.
    uint16_t galaxian_address(uint16_t addr) const;
    // A tile or sprite code after Moon Cresta's graphics banks.
    uint16_t tile_code(uint16_t code) const;
    int sprite_code(int code) const;
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0() const;
    uint8_t in1() const;
    void render_native(uint32_t* native) const;
    uint32_t credit_rows() const; // tile rows of the last column holding "CREDIT n"
    uint32_t maker_rows() const;  // ... and, during a Moon Cresta game, "JEUTEL"
    uint32_t hidden_rows() const { return hide_credit_text ? credit_rows() | maker_rows() : 0; }
    void sound_event(int reg, uint8_t v);

    Variant variant_;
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
    std::array<uint8_t, 3> gfx_bank_{}; // Moon Cresta: 0xA000-0xA002, bit 0 each
    // Moon Cresta: the player up as the game last ran (the game puts player
    // 1 up as it ends, the blocks not swapped back).
    int last_up_ = 0;
    // Moon Cresta: a coin is in and the game waits for start, over its demo.
    // Not saved: such a moment is not a game, and no state is saved then.
    bool awaiting_start_ = false;
    int coins_seen_ = -1, coin_in_seen_ = -1; // credits and `playing` last frame (-1: not known)
    bool booted_ = false;
    uint32_t star_origin_ = 0;          // where the star generator starts this frame
    int frame_cycles_ = 0;              // cycles run in the frame under way
    int64_t cycle_debt_ = 0;
    uint64_t frames_ = 0;
    int boot_frames_ = 0;
    static constexpr int kMaxBootFrames = 250; // fits the state's byte
    // Changes at every reset and loaded state: render_scaled's cache of the
    // stars and tiles cannot mistake a new picture for the one it drew at
    // the same frame count.
    uint64_t picture_epoch_ = 0;

    // Decoded once from the ROM: a 2-bit pixel per byte, colours as XRGB.
    std::vector<uint8_t> tiles_;   // 256 tiles x 64 pixels (Moon Cresta 512), then the letters of text_.extra
    TileText text_;                // the texts, for the game language (game_text.h)
    // The tile codes to draw: the texts translated.
    const std::vector<uint16_t>& shown_codes() const;
    std::vector<uint8_t> sprites_; // 64 sprites x 256 pixels (Moon Cresta 128)
    std::array<uint32_t, 32> palette_{};

    // Sound writes of the frame, at their cycle, played back by mix_sound().
    struct SoundWrite {
        int cycle;
        uint8_t reg; // 0-7 latches, 8 swarm hum speed, 9 pitch
        uint8_t value;
    };
    std::vector<SoundWrite> sound_writes_;
    // The sound board, and the latches as the frame began.
    GalaxianSound snd_;
    std::array<uint8_t, 8> snd_latch_{};
    uint8_t snd_lfo_ = 0, snd_pitch_ = 0xFF;
    double snd_step_ = 0.0; // fraction of a board sample left over
    float stereo_ = 1.0f;   // 0 mono, 1 full width
    bool docking_aligned() const;
    void skip_name_entry();
    void correct_texts();
    static constexpr std::array<uint16_t, 3> kStageStates = {0x8140, 0x8145, 0x814A}; // Moon Cresta: a RocketStage each
    static constexpr uint16_t kDockFlag = 0x8004; // Moon Cresta: 1 at a collision or a docking
    int dock_flag_ = -1;     // kDockFlag last frame (-1: not known, no docking seen on its rise)
    std::array<int, 8> dock_top_{-1, -1, -1, -1, -1, -1, -1, -1}; // docking sprites' tops last frame (-1: none)
    int64_t dock_moved_ = -1; // the last frame a docking sprite moved up or down
    int64_t docked_at_ = -1;  // the frame of the last docking
    int64_t clunk_samples_ = -1;             // samples of the clunk played (-1: none playing)
    uint32_t clunk_noise_ = 1;
    float ship_x_ = 111.5f; // the ship's centre when last seen
    float divers_ = 0.0f;   // the diving aliens' position when last seen
    float boom_ = 0.0f;     // the last alien explosion's position
    bool boom_on_ = false;  // its tune still playing
    std::array<float, GalaxianSound::kVoices> pan_{}, pan_to_{}; // where each source is, gliding to pan_to_
};

} // namespace ae
