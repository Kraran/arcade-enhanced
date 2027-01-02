// Emulation of the 1979 Atari "Lunar Lander" board: 6502 at 1.512 MHz,
// the Digital Vector Generator drawing on an X-Y monitor, analog sounds
// (thrust, crash, two tones) and an analog thrust lever.
// Original implementation for Arcade Enhanced. No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "lander_sound.h"
#include "m6502.h"
#include "vector.h"
#include "vector_text.h"

#include <array>
#include <utility>
#include <cstdint>
#include <vector>

namespace ae {

class LunarLander : public Board {
public:
    static constexpr double kMasterHz = 12096000.0;
    static constexpr double kCpuClockHz = kMasterHz / 8.0;            // 1.512 MHz
    static constexpr int kCyclesPerNmi = 4096 * 12 / 8;               // 3 kHz / 12: 6144 cycles
    static constexpr int kNmisPerFrame = 6;                           // the game draws every 6 NMIs
    static constexpr int kCyclesPerFrame = kCyclesPerNmi * kNmisPerFrame;
    static constexpr double kRefreshHz = kCpuClockHz / kCyclesPerFrame; // ~41.0
    // The picture, in DVG units, as MAME frames it (x from -10 to 1034, y
    // from 782 down to -18), about 4:3.
    static constexpr int kScreenWidth = 1044, kScreenHeight = 800, kLeftX = -10, kTopY = 782;
    static constexpr double kSoundRate = 48000.0;
    static constexpr uint32_t kImageSize = 0x8000;

    LunarLander();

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
    const VectorList* vectors() const override { return &shown_; }
    // The lines between the last two pictures (alpha 0 the one before, 1
    // the last): each object (lines after the same absolute move) glides
    // from where it was to where it is, the lander at its exact place in
    // RAM (1/64 units). Jumps (a new view, a zoom) are not glided.
    const VectorList* smooth_vectors(float alpha) override;
    // The thrust and the crash (the noise) come from the lander's place on
    // the screen, the beeps from the centre; width 0 is the board's mono.
    void mix_sound(float* out, int frames, int rate) override;
    void set_stereo(float width) override { stereo_ = width < 0.0f ? 0.0f : width > 1.0f ? 1.0f : width; }
    // The lander's place as a stereo position (-1 left .. 1 right).
    float lander_pan() const;

    // The enhanced drawing (llander_fx.cpp), on the lines smooth_vectors
    // (or vectors) gives: nothing here changes the game.
    // Colours: the lander's cabin silver blue, its descent stage gold, the
    // landing sites (and their multipliers) green, the crash's debris
    // yellow turning orange then red. Off: the game's white everywhere, the
    // flame and the crash's sparks included. The screen's tint (an
    // artwork's coloured overlay) is taken into account.
    bool colors = true;
    void set_screen_tint(float r, float g, float b);
    void colorize(VectorList& lines) const;
    // A livelier thrust flame: in place of the game's V (the same length
    // whatever the thrust), a flame as long as the lever is pushed, that
    // flickers (an outer flame, a hot core, side tongues) and blows sparks.
    void add_thrust_flame(VectorList& lines, float alpha) const;
    // The crash: the game's debris (moved every other frame) glide on
    // their straight lines; a flash, a ring of dust and sparks falling back
    // in the moon's gravity; the debris smoulder.
    void add_crash(VectorList& lines, float alpha) const;
    // The scenery (llander_fx.cpp), each part on or off:
    // - stars: a faint, twinkling starry sky on three far layers (parallax
    //   as the lander moves and the close view scrolls), hidden behind the
    //   relief;
    // - pads_glow: the landing sites lit, a glow rising from each pad and
    //   beacons at its ends, the multipliers pulsing;
    // - dust: the flame raises dust where it blows on the ground (set before
    //   run_frame: the dust is thrown there);
    // - fuel_alert: under the game's own alarm (kFuelLow), the FUEL line
    //   blinks red (brighter and dimmer in the original white).
    // `time` in seconds, for the pulses and the twinkling.
    bool stars = true, pads_glow = true, dust = true, fuel_alert = true;
    void add_scenery(VectorList& lines, float alpha, double time) const;
    // Fuel under 100 units while flying: the game beeps and says LOW ON FUEL.
    static constexpr int kFuelLow = 100;
    bool fuel_low() const;
    int dust_particles() const;
    // The fuel bonus: a mission landed (not crashed) adds fuel_bonus times
    // the points it scored (the pad's multiplier and the landing's quality
    // are in them) to the fuel, up to 9999, so a good pilot flies on
    // without a coin. 0 = the original game (fuel only from coins).
    // Added on the frame the game counts the points, at most kBonusWait
    // frames after it shows the landing.
    int fuel_bonus = 0;
    static constexpr int kBonusWait = 30;
    // The last bonus added (fuel units) and the frame it was added on.
    int last_bonus() const { return last_bonus_; }
    uint64_t last_bonus_frame() const { return bonus_frame_; }
    bool crashing() const { return crash_.on; }
    bool flame_shown() const { return flame_.found; }

    bool game_running() const override;
    int credits() const override;
    int players() const override { return 1; }
    int current_player() const override { return 0; }
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return !booted_; }
    // The four missions, picked with the select button before the start
    // (its lamps: training, cadet, prime, command).
    int missions() const override { return 4; }
    int coin_count_frames() const override { return 40; }
    int mission() const override;
    int output(const std::string& name) const override;
    // Fuel left, units (0 ends the game).
    int fuel() const;

    // Work RAM of the game program (read by the application), checked on
    // the real ROM (rev 2).
    // The game's phase: 0 attract mode or game over, 0x20 mission select,
    // 0x40 flying, 0x80 landed or crashed (the result shown). (0x02, which
    // looked like one, is the lander's heading.)
    static constexpr uint16_t kLanguage = 0x21; // 0 English, 1 French, 2 Spanish, 3 German
    static constexpr uint16_t kPhase = 0x22;
    static constexpr uint16_t kScore = 0xA4;  // 2 bytes BCD, low byte first
    static constexpr uint16_t kFuel = 0xAD;   // 2 bytes BCD, low byte first
    static constexpr uint16_t kAltitude = 0xAF; // 2 bytes BCD, low byte first: the ALTITUDE shown
    static constexpr uint16_t kHeading = 0x02;  // the lander's heading: 8 upright, 0 lying on its left side
    // The two speeds shown, without their sign (the arrows), 2 bytes BCD, low
    // byte first; the TIME of the game, BCD.
    static constexpr uint16_t kDriftSpeed = 0xA6, kSinkSpeed = 0xA9, kSeconds = 0x9C, kMinutes = 0x9D;
    // The lander's place on the screen in 1/64 DVG units, 2 bytes low
    // first (>> 6: the absolute move the game draws it from), in the
    // normal and in the close (zoomed) view.
    static constexpr uint16_t kLanderX = 0x07;
    static constexpr uint16_t kLanderY = 0x09;

    // The thrust lever, 0 (none) to 254 (full), read by the program at
    // 0x2C00 (a pedal in MAME: the circuit never reaches 255). Set from
    // inputs.pedal at each frame, or from the thrust button (full or none)
    // when the pedal is -1.
    uint8_t thrust = 0;
    // What the program reads at 0x2C00: the cabinet's counter, which climbs
    // or falls towards the lever's voltage a step at a time (here 16 per
    // NMI: the whole travel in 65 ms). The program ignores a fall of more
    // than about 128 between two reads (its subtraction wraps), so a lever
    // let go at once would keep full thrust (checked on the ROM; MAME reads
    // the pedal as it is).
    static constexpr int kLeverStep = 16;
    uint8_t lever() const { return lever_; }
    // The attract mode's "INSERT COINS" and "N FUEL UNITS PER COIN" lines
    // (DVG y coordinates, same in all four languages): hidden by default.
    bool hide_credit_text = true;
    static constexpr int kInsertCoinsY = 576, kFuelPerCoinY = 528;

    // Switch bank P8: right coin multiplier, language, free play, fuel per
    // coin (MAME's defaults: x1, English, normal, 750).
    uint8_t dsw1 = 0x80;
    // The language switches (P8 3-4): English, French, Spanish, German; the
    // others are drawn in place of the English texts (vector_text.h).
    void set_text_language(int lang) override;

    // The texts of the last picture, as the program printed them.
    std::vector<std::string> printed() const { return texts_.read(calls_); }

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);
    bool dvg_busy() const;
    // The lamps (output latch at 0x3200): bit 4 start/select, 3 training,
    // 2 cadet, 1 prime, 0 command mission.
    uint8_t lamps() const { return lamps_; }
    int lines_drawn() const { return int(shown_.size()); }
    // How far the lander is drawn from its picture's own angle (radians), at
    // the end of the last frame (for the tests).
    float lander_turn() const { return turn_; }
    // The lander's place (1/64 DVG units) when the last picture was started.
    std::pair<int, int> lander_place() const { return {place_.x, place_.y}; }
    uint64_t dvg_starts() const { return dvg_starts_; }
    const LanderSound& sound() const { return sound_; }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in0() const;
    uint8_t in1_bit(int bit) const;
    void dvg_go();
    void step_sound(int cycles);
    // The lines drawn after the same absolute move: one object.
    struct Group {
        size_t begin, end;
        int x, y; // the absolute move (DVG units)
    };
    static std::vector<Group> groups_of(const VectorList& lines);
    void clear_fx();
    void update_fx();
    void update_bonus();
    float fx_random();

    M6502 cpu_;
    std::vector<uint8_t> rom_;          // the loaded image (0x8000 bytes)
    std::array<uint8_t, 0x100> ram_{};  // 0x0000-0x00FF, mirrored up to 0x1FFF
    std::array<uint8_t, 0x800> vram_{}; // 0x4000-0x47FF vector RAM
    uint8_t lamps_ = 0;
    uint8_t lever_ = 0;
    uint64_t cycles_ = 0;
    uint64_t next_nmi_ = 0;
    uint64_t dvg_done_ = 0;
    uint64_t frames_ = 0, dvg_starts_ = 0;
    bool booted_ = false;
    int best_ = 0; // the game keeps no high score: the application's
    // The fuel bonus: the phase and score the frame before, the score before
    // the landing and the frames left to see its points.
    uint8_t bonus_phase_ = 0;
    int bonus_base_ = 0, bonus_wait_ = 0, last_bonus_ = 0;
    uint64_t bonus_frame_ = 0;

    Dvg dvg_;
    std::vector<DvgCall> calls_; // the drawings called in the last picture
    VectorText texts_;
    static constexpr int kTextLeft = 8, kTextRight = 1016;
    VectorList drawing_, shown_;
    // Smooth motion: the picture before shown_ (drawn the frame before),
    // the lander's exact places (1/64 units) when both were drawn.
    VectorList before_, smooth_;
    struct Place {
        uint16_t x = 0, y = 0;
    };
    Place place_, place_before_;
    // The lander turning: the game has 32 pictures a turn, and shows the next
    // one every four frames while a rotation button is held. The picture is
    // drawn turned back towards the one before (radians, picture units: y
    // down), then brought to its own angle at the game's pace.
    static constexpr float kHeadingStep = 2.0f * 3.14159265f / 32.0f;
    static constexpr float kHeadingFrames = 4.0f;
    int heading_ = -1; // of the last picture (-1: none)
    float turn_ = 0.0f, turn_before_ = 0.0f; // now, and the frame before
    float turn_at(float alpha) const { return turn_before_ + (turn_ - turn_before_) * alpha; }
    void turn_lander();
    // Where smooth_vectors() put the lander: moved, then turned about its place.
    struct Moved {
        float dx = 0.0f, dy = 0.0f, turn = 0.0f;
    } moved_;
    bool smoothed_ = false; // smooth_vectors() was asked for the last frame
    uint64_t go_frame_ = 0, go_frame_before_ = 0;
    bool before_ok_ = false;

    // The enhanced drawing's state, from the last pictures (llander_fx.cpp).
    struct Flame {
        bool found = false;
        size_t begin = 0, end = 0;            // the lander's lines in shown_
        size_t game_a = 0, game_b = 0;        // the game's V
        float ax = 0, ay = 0, bx = 0, by = 0; // the nozzle's sides (picture units)
        float fx = 0, fy = 1;                 // the way the flame blows
        float scale = 1.0f;                   // the lander's size (1 in the normal view)
        float level = 0.0f, level_before = 0.0f;
        // The flicker: this frame's shape and the one before.
        float len = 0.0f, len_before = 0.0f, wob = 0.0f, wob_before = 0.0f, side = 0.0f;
        // The ground it blows on: how far from the nozzle (-1: none within
        // reach), the way of the ground's line there.
        float ground = -1.0f, gx = 1.0f, gy = 0.0f;
    };
    struct Spark {
        float x, y, vx, vy, gravity;
        int age = 0, life;
        uint32_t rgb;
        bool streak; // drawn as a short line along its way, else a dot
        bool crash;  // the crash's (else the flame's)
        bool dust = false; // raised by the flame from the ground
    };
    struct Star {
        float x, y, light, phase, speed;
        uint32_t rgb;
        int layer; // 0 the farthest .. 2 the nearest
    };
    // The sky's three layers glide as a camera following the lander would
    // see them (and with the relief when the close view scrolls), each the
    // slower the farther: the "camera" (picture units), its place for the
    // last two pictures, the relief's objects then (start, line count).
    static constexpr float kLayerSpeed[3] = {0.05f, 0.11f, 0.2f};
    float cam_x_ = 0.0f, cam_y_ = 0.0f, cam_x_before_ = 0.0f, cam_y_before_ = 0.0f, scroll_x_ = 0.0f, scroll_y_ = 0.0f;
    struct Anchor {
        float x, y;
        size_t lines;
    };
    std::vector<Anchor> anchors_;
    void move_camera();
    struct Crash {
        bool on = false;
        int age = 0;                       // game frames since the crash
        float x = 0, y = 0, scale = 1.0f;  // where (picture units), the lander's size
        size_t begin = 0, end = 0;         // the debris in shown_
        VectorList now, before;            // the debris when last moved, and the move before
        int since = 0, period = 2;         // frames since they moved, between their moves
    };
    Flame flame_;
    void turn_flame(Flame& f, float turn) const;
    Crash crash_;
    std::vector<Spark> sparks_;
    size_t cabin_ = 0;                          // the lander's first lines: its cabin
    std::vector<std::pair<size_t, size_t>> pads_; // the landing sites' lines in shown_
    std::vector<std::pair<size_t, size_t>> ground_; // the relief's lines in shown_
    std::vector<Star> stars_;                      // the sky (picture units)
    struct PadMemo {
        float x, y, len; // the pad's line from the start of its object in the relief
        size_t lines;    // that object's lines
    };
    std::vector<PadMemo> pad_memo_;
    struct PadLine {
        size_t anchor;     // a line of shown_ that moves with it
        float x0, x1, y;   // the pad (picture units)
    };
    std::vector<PadLine> pad_lines_; // the pads lit, whether the game shows them or not
    void find_ground();
    void raise_dust(float vx, float vy);
    uint8_t fx_phase_ = 0;
    uint32_t fx_seed_ = 4242;
    float tint_[3] = {1.0f, 1.0f, 1.0f};
    void paint(VectorLine& l, uint32_t rgb) const;

    LanderSound sound_;
    double sound_left_ = 0.0; // CPU cycles until the next sample
    struct Sample {
        float noise, tones;
    };
    std::vector<Sample> samples_;
    std::array<Sample, 2> prev_{};
    bool prev_ok_ = false;
    float stereo_ = 1.0f;
    float pan_ = 0.0f; // the noise's place, gliding to lander_pan()
};

// What the application reacts to (rumble, light bar), from the phase and
// the sound latch, checked on the real ROM: a crash sets the explosion
// bit on the very frame the phase goes from flying (0x40) to its result
// (0x80); a landing changes the phase without it.
struct LanderWatcher {
    struct Events {
        bool crash = false, landed = false;
        bool any() const { return crash || landed; }
    };
    Events update(const LunarLander& game);
    void reset() { phase_ = 0; }

private:
    uint8_t phase_ = 0;
};

} // namespace ae
