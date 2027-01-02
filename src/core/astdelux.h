// Emulation of the 1980 Atari "Asteroids Deluxe" board: 6502 at 1.512 MHz,
// the Digital Vector Generator drawing on an X-Y monitor, a POKEY for most
// sounds (and the random numbers), the analog thrust and explosion sounds
// of Asteroids, and the ER2055 EAROM that keeps the high score table.
// Original implementation for Arcade Enhanced. No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "asteroids_sound.h"
#include "m6502.h"
#include "pokey.h"
#include "vector.h"
#include "vector_text.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace ae {

// What happens in the game, seen from its work RAM between two frames, for
// the vibration and the light bar of the application.
struct AsteroidsEvents {
    bool shot = false;       // the player fires
    bool death = false;      // the player's ship blows up
    bool last_life = false;  // ... and it was the last ship of the game
    bool extra_life = false; // a bonus ship
    bool any() const { return shot || death || extra_life; }
};

class AsteroidsDeluxe;

// Watches an Asteroids Deluxe from frame to frame. Nothing is reported while
// no game is played, on the first frame after reset() (a state loaded, a
// rewind) or when the player up changes.
class AsteroidsWatcher {
public:
    void reset() { valid_ = false; }
    AsteroidsEvents update(const AsteroidsDeluxe& a);

private:
    bool valid_ = false;
    uint8_t ship_ = 0, lives_ = 0, player_ = 0;
    uint8_t shots_[4] = {};
};

class AsteroidsDeluxe : public Board {
public:
    static constexpr double kMasterHz = 12096000.0;
    static constexpr double kCpuClockHz = kMasterHz / 8.0;            // 1.512 MHz
    static constexpr int kCyclesPerNmi = 4096 * 12 / 8;               // 3 kHz / 12: 6144 cycles
    static constexpr int kCyclesPerFrame = kCyclesPerNmi * 4;         // the game draws every 4 NMIs
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~61.52
    // The picture, in DVG units: what the monitor shows of the DVG's square
    // of 1024, as MAME frames it (x from -10 to 1034, y from 906 down to
    // 118), 4:3.
    static constexpr int kScreenWidth = 1044, kScreenHeight = 788, kLeftX = -10, kTopY = 906;
    // Sound samples: the POKEY's clock / 32.
    static constexpr int kSoundDivider = 32;
    static constexpr double kSoundRate = kCpuClockHz / kSoundDivider; // 47250 Hz

    // Loaded image: the program and vector ROMs where the CPU sees them;
    // the DVG's state PROM (not needed by this model) at 0.
    static constexpr uint32_t kImageSize = 0x8000;

    // Work RAM of the game program (read by the application), checked on
    // the real ROM (rev 3).
    static constexpr uint16_t kPlayers = 0x22;  // 0: no game, else 1 or 2
    static constexpr uint16_t kCredits = 0x8C;  // binary
    static constexpr uint16_t kScore1 = 0x62;   // 3 bytes BCD, low byte first
    static constexpr uint16_t kScore2 = 0x65;
    static constexpr uint16_t kLives1 = 0x6F;   // ships, the one in play included
    static constexpr uint16_t kLives2 = 0x70;
    // The current player's objects (the page at 0x200, swapped with RAMSEL):
    // a status byte each (0 free, bit 7 set while it blows up), then
    // tables of 33 with the speeds and the position (high and low bytes, in
    // 1/8 of the DVG's units: x 0..1023, y 128..895 once added 128).
    // The shield (verified on rev 3): its state shifts in ones from bit 7
    // while the button is held (0x80, 0xA0... 0xAA), then right once it is
    // let go or empty; its energy, 255 for each new ship, loses one every
    // four frames of use (about 17 s in all), 0 = no more shield.
    static constexpr uint16_t kShieldState = 0x73, kShieldEnergy = 0x2EF;
    // The ship's heading: 0 to the right, counterclockwise, 256 a turn.
    static constexpr uint16_t kHeading = 0x79;
    static constexpr uint16_t kStatus = 0x200;
    static constexpr int kObjects = 0x21;
    static constexpr int kShip = 0x19, kSaucer = 0x1A, kSaucerShot = 0x1B, kShipShot = 0x1D; // indices
    static constexpr uint16_t kXSpeed = 0x221, kYSpeed = 0x242; // signed, 1/8 unit a frame
    static constexpr uint16_t kXHigh = 0x263, kYHigh = 0x284, kXLow = 0x2A5, kYLow = 0x2C6;
    // The EAROM holds the high score table: entries of 7 bytes (score BCD
    // low byte first, three letters, a check byte), best first.
    static constexpr int kEaromEntry = 7;
    // The game's working table (verified on rev 3), read from the EAROM at
    // power on: ten scores (3 bytes BCD, low byte first, best first), then
    // their initials (3 letters each: 0 space, 1..10 digits, 0x0B A..0x24 Z),
    // and each player's place in it once the game is over (0xFF: none),
    // which makes the game ask for the initials.
    static constexpr uint16_t kTableScores = 0x23, kTableInitials = 0x44, kTableRank = 0x42;

    AsteroidsDeluxe();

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

    // A plain picture of the vectors (one pixel lines), for screenshots
    // without the application's renderer and for the tests.
    void render_rgb(uint32_t* out) const override;
    const VectorList* vectors() const override { return &shown_; }
    const VectorList* smooth_vectors(float alpha) override;
    // Rocks' picture changes seen (same lines, same player) and those turned
    // smoothly by smooth_vectors, since the start (for the tests).
    struct SpinStats {
        int steps = 0, turned = 0;
    };
    SpinStats spin_stats() const { return spin_stats_; }
    // Explosions (with smooth_vectors, astdelux_fx.cpp): the game's dots fade
    // out, a hit rock or saucer breaks into shards that fly off turning and
    // fade, a spark at each hit, the ship's pieces glide and turn.
    bool explosions = true;
    int shards_alive() const { return int(shards_.size()); }
    // The shield: up (while the ship flies), and the energy left, 0..1.
    bool shield_on() const;
    float shield_energy() const;
    // A halo around the game's shield, pulsing with time (seconds), added
    // to `lines` where they show the shield's octagon around the ship.
    void add_shield_halo(VectorList& lines, double seconds) const;
    // A livelier thrust flame (astdelux_fx.cpp): in place of the game's
    // small V, drawn on some frames only, a flame that flickers every frame
    // (an outer flame, a hot core, side tongues) and throws sparks; it
    // grows as the thrust starts and dies down after. `lines` is the list
    // smooth_vectors (or vectors) gave, alpha its place between frames.
    void add_thrust_flame(VectorList& lines, float alpha) const;
    bool thrusting() const { return flame_.thrust; }
    // Colours (astdelux_fx.cpp): the ship light cyan, its shots paler, the
    // saucer green and its shots red, the mines (death star pieces, status
    // bit 6) magenta, and explosions yellow turning orange then red as they
    // die. Off: the game's white everywhere, the flame and halo included.
    bool colors = false;
    // The colour the artwork lays over the screen (a multiply overlay): the
    // colours are chosen through it, so they still read as themselves.
    void set_screen_tint(float r, float g, float b);
    // Colours the game's lines of `lines` (vectors() or smooth_vectors()),
    // before anything else is added to it.
    void colorize(VectorList& lines) const;
    // Varied rocks (astdelux_rocks.cpp): in place of the game's single
    // outline and two speeds, one of eight outlines for each rock, turning
    // its own way at its own speed. The game's rocks are hidden in `lines`
    // (the list vectors() or smooth_vectors() gave, alpha its place between
    // frames; smooth: as smooth_vectors places the objects, else at the
    // game's whole units and by its steps of 1/32 of a turn), the others
    // added after them. Its shards too, when a rock blows up. The game's hits
    // are the same.
    static constexpr int kRockShapes = 8;
    bool varied_rocks = false;
    void vary_rocks(VectorList& lines, float alpha, bool smooth) const;
    // A rock as it is drawn then (for the tests): its outline (-1: no rock),
    // and its turn, radians a frame, counterclockwise if positive.
    int rock_shape(int rock) const { return looks_[size_t(rock)].status ? looks_[size_t(rock)].shape : -1; }
    float rock_turn(int rock) const { return looks_[size_t(rock)].turn; }
    int pieces_smoothed() const { return pieces_smoothed_; }
    // Pictures of the ship drawn at its exact heading (for the tests).
    int ships_turned() const { return ships_turned_; }
    void mix_sound(float* out, int frames, int rate) override;
    void set_stereo(float width) override { stereo_ = width < 0.0f ? 0.0f : width > 1.0f ? 1.0f : width; }

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return !booted_; }
    // The best scores are the application's (its top 10, its initials
    // page): the game's table of ten in RAM is held to the application's
    // list, so the attract mode and the top of the screen show them, and
    // the game never puts a player in it (no initials asked by the game).
    void set_score_list(const std::vector<ScoreEntry>& list) override;
    // The EAROM that earlier versions saved (nvram.bin: 64 bytes), read
    // back for the application's table.
    std::vector<ScoreEntry> import_nvram(const std::vector<uint8_t>& data) const override;

    // Switch bank R5 (language, ships, minimum plays, difficulty, bonus)
    // and L8 (coinage, through the POKEY's pot inputs), as MAME's defaults
    // except 3 ships at start instead of 2.
    uint8_t dsw1 = 0x04;
    // The language switches (R5 1-2): English, German, French, Spanish;
    // the others are drawn in place of the English texts (vector_text.h).
    // "BONUS AT", which Atari left in
    // English everywhere, and the French "JOUER 1" are put right (not in a
    // replay made before: longer texts change the game's random numbers).
    void set_text_language(int lang) override;
    void set_corrected(bool on);
    // The texts of the last picture, as the program printed them.
    std::vector<std::string> printed() const { return texts_.read(calls_); }
    uint8_t dsw2 = 0xFD;

    // Attract mode texts "1 COIN 1 CREDIT" and "CREDITS 0", by where the
    // display list starts them (VectorLine::origin), hidden when set.
    static constexpr uint32_t kCoinageText = 264u << 16 | 360u, kCreditsText = 200u << 16 | 416u;
    bool hide_credit_text = true;

    // With many rocks the board's 6502 does not always end its work in time,
    // and the picture stays the same for a frame. On: it is up to twice as
    // fast during a game, and draws at every frame. The game waits for the
    // interrupts between two pictures, so it goes no faster.
    bool quick = false;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);
    // The EAROM (high score table), 64 bytes, for the save file.
    const std::array<uint8_t, 64>& earom() const { return earom_; }
    void set_earom(const std::array<uint8_t, 64>& d) { earom_ = d; }
    bool dvg_busy() const;
    uint8_t latch() const { return latch_; }
    int lines_drawn() const { return int(shown_.size()); }
    const Pokey& pokey() const { return pokey_; }

    // An object's place in DVG units (x 0..1023), and as a stereo position
    // (-1 left .. 1 right).
    float object_x(int index) const;
    static float stereo_position(float dvg_x) { return std::clamp((dvg_x - 512.0f) / 480.0f, -1.0f, 1.0f); }
    // Where each sound is (-1..1): the POKEY's four channels (player shots,
    // saucer shots, saucer, beat), the thrust and the explosion. Updated
    // every frame from the work RAM.
    enum Source { kFire, kSaucerFire, kSaucerHum, kBeat, kThrust, kExplosion, kSources };
    const std::array<float, kSources>& sound_places() const { return place_; }

private:
    void correct_texts();
    bool corrected_ = true;
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0_bit(int bit) const;
    uint8_t in1_bit(int bit) const;
    void dvg_go();
    void earom_control(uint8_t v);
    void step_sound(int cycles);
    void hold_table();

    M6502 cpu_;
    std::vector<uint8_t> rom_;          // the loaded image (0x8000 bytes)
    std::array<uint8_t, 0x400> ram_{};  // 0x0000-0x03FF (0x200 and 0x300 pages swap with RAMSEL)
    std::array<uint8_t, 0x800> vram_{}; // 0x4000-0x47FF vector RAM
    uint8_t latch_ = 0;                 // 0x3C00-0x3C07: start lamps, thrust, RAMSEL, coin counters
    uint64_t cycles_ = 0;               // time since reset, in CPU cycles of the board
    uint64_t next_nmi_ = 0;
    uint64_t dvg_done_ = 0;             // the DVG halts at this cycle
    uint64_t frames_ = 0;
    bool booted_ = false; // the first display list drawn (the RAM test over)

    // EAROM: address and data latches, control lines.
    std::array<uint8_t, 64> earom_{};
    uint8_t earom_addr_ = 0, earom_in_ = 0, earom_out_ = 0, earom_ctrl_ = 0;
    // The application's best scores, as the game's table holds them
    // (scores then initials, as at kTableScores and kTableInitials).
    std::array<uint8_t, 60> table_{};

    // The lines of the last display list, in picture units, and the
    // frame's list being drawn.
    Dvg dvg_;
    std::vector<DvgCall> calls_; // the drawings called in the last picture
    VectorText texts_;
    static constexpr int kTextLeft = 8, kTextRight = 1016;
    VectorList drawing_, shown_;

    // Sound, generated as the CPU runs (the POKEY also gives the random numbers).
    Pokey pokey_;
    AsteroidsSound analog_;
    int sound_phase_ = 0;     // POKEY clocks since the last sample
    float pokey_sum_ = 0.0f;
    struct Sample {
        float pokey, thrust, explosion;
        float ch[4]; // the POKEY's channels alone, for the stereo
    };
    void update_places();
    void keep_positions();
    // The objects' places (1/8 DVG units) at the end of the last three
    // frames (0 the last), and whether each was there (status not 0), with
    // the player whose page it was: the display list of a frame shows the
    // places the frame before left (its absolute moves are those, rounded
    // down to whole units).
    struct Places {
        std::array<int32_t, kObjects> x{}, y{};
        std::array<bool, kObjects> on{};
        std::array<uint8_t, kObjects> status{};
        int heading = 0; // the ship's
        int player = -1;
    };
    std::array<Places, 5> history_{};
    // This frame's groups of lines that are objects (match_groups): lines
    // [begin, end) of shown_, the object, the history entry it matched.
    struct Group {
        size_t begin, end;
        int object, k;
        bool exact = true; // origin = the object's place, rounded down
    };
    std::vector<Group> groups_;
    void match_groups();
    // An object's place in DVG units, from a group's: the exact one, between
    // the last two frames. Unchanged for a group matched inexactly.
    void group_place(const Group& g, float alpha, float& x, float& y) const;
    // A rock's turn between two of the game's pictures (update_spins): line
    // ends relative to its place (x0 y0 x1 y1 per line), picture units.
    static constexpr int kRocks = 0x19;
    static constexpr int kSpins = 0x1B; // rocks, ship (unused), saucer
    struct Spin {
        std::vector<float> from, to; // from empty: no turn, `to` as it is
        float angle = 0.0f;          // radians, from -> to
        int age = 0;                 // frames since `to` appeared
        int period = 4;              // frames the dots' glide takes
        int changed = -1;            // -1 until a step was measured
        int player = -1;
        // A rock: its first picture, turned to `shown` (radians) when drawn;
        // the game's angle (target), its step and pace (frames per step).
        std::vector<float> ref;
        float target = 0.0f, step = 0.0f, shown = 0.0f, shown_before = 0.0f, frames = 0.0f;
        int missing = 0; // display lists in a row without it
    };
    // A rock's own look: outline, mirrored or not, turn (radians a frame) and
    // angle at frame 0. status 0: no rock there.
    struct RockLook {
        uint8_t status = 0;
        int player = -1, age = 0;
        int shape = 0;
        bool mirror = false;
        float turn = 0.0f, phase = 0.0f;
    };
    std::array<RockLook, kRocks> looks_{};
    static bool plain_rock(int object, uint8_t status);
    RockLook make_look(int object) const;
    void update_looks();
    float rock_angle(int rock, float alpha) const;
    void add_rock(VectorList& out, int rock, float x, float y, float angle, float intensity, uint32_t origin) const;
    static constexpr float kSpinPi = 3.14159265f;
    static constexpr float kSpinStep = 2.0f * kSpinPi / 32.0f;
    std::array<Spin, kSpins> spins_{};
    SpinStats spin_stats_;
    void update_spins();
    // A flying line: centre, half of its length (x, y), speed, turn.
    struct Shard {
        float x, y, hx, hy, vx, vy, turn, angle = 0.0f;
        float intensity;
        int age = 0, life;
    };
    std::vector<Shard> shards_;
    // A piece of the exploding ship (its own absolute move each frame): its
    // places fitted by a straight line, for the whole frames it showed.
    struct Piece {
        double n = 0, st = 0, stt = 0, sx = 0, stx = 0, sy = 0, sty = 0;
        float lx = 0, ly = 0; // its line, relative to its start
        float turn = 0.0f;
        int first = 0, last = 0;
    };
    std::vector<Piece> pieces_;
    std::vector<std::pair<size_t, int>> piece_lines_; // shown_ line -> piece
    std::array<VectorList, kSpins> outline_{};          // each live object's last lines
    uint32_t fx_seed_ = 12345;
    int fx_clock_ = 0, pieces_smoothed_ = 0;
    float fx_random();
    void clear_bursts();
    void update_bursts();
    void draw_bursts(float alpha);
    struct Flame {
        bool thrust = false, found = false;
        float level = 0.0f, level_before = 0.0f; // grows in, dies down
        // The flicker: this frame's shape and the one before.
        float len = 0.0f, len_before = 0.0f, wob = 0.0f, wob_before = 0.0f, side = 0.0f;
        size_t begin = 0, end = 0;               // the ship's lines in shown_
        float ax = 0, ay = 0, bx = 0, by = 0;    // its rear corners, from its centre
        float fx = 1, fy = 0;                    // its heading (picture units, y down)
        std::vector<size_t> game_flame;          // the game's own flame lines
    };
    struct Spark {
        float x, y, vx, vy;
        int age = 0, life;
    };
    Flame flame_;
    std::vector<Spark> sparks_;
    uint32_t flame_seed_ = 777;
    float flame_random();
    void update_flame();
    float tint_[3] = {1.0f, 1.0f, 1.0f};
    // Sets a line's colour, its brightness raised to that of a white line
    // (a colour lights fewer of the phosphor's channels), through the tint.
    void paint(VectorLine& l, uint32_t rgb) const;
    bool piece_place(const Piece& p, double t, float& x, float& y) const;
    void spin_points(const Spin& s, float t, float* out) const;
    // The ship turns by 3 units a frame (256 a turn), but the game has a
    // picture every 4 only: the same one comes twice every fourth frame. It
    // is drawn at its exact heading, from the picture of the ship facing one
    // of the screen's sides (the others are rounded to whole units).
    static constexpr size_t kHullLines = 8;
    std::vector<float> hull_; // line ends from its place, facing right; empty until seen
    void learn_hull();
    float hull_side(const Group& g, float angle, float cx, float cy) const;
    float ship_heading(const Group& g, float alpha) const; // units, 256 a turn
    struct Moved { // where smooth_vectors() put the ship: moved, then turned (radians, y down)
        float dx = 0.0f, dy = 0.0f, turn = 0.0f;
    } moved_;
    int ships_turned_ = 0;
    VectorList smooth_;
    std::array<float, kSources> place_{}, pan_{};
    std::array<float, 4> ch_dc_{};
    float env_real_ = 0.0f, env_alone_ = 0.0f; // levels of the real POKEY output and of its channels summed
    std::array<uint8_t, kObjects> last_status_{};
    std::vector<Sample> samples_; // this frame's, at kSoundRate
    std::array<Sample, 2> prev_{}; // the last two of the frame before (for mix_sound)
    bool prev_ok_ = false;
    double mix_pos_ = 0.0;        // read position in samples_ for mix_sound
    float dc_ = 0.98f;            // the POKEY's resting level, removed
    float stereo_ = 1.0f;
};

} // namespace ae
