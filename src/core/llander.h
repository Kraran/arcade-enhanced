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
    static constexpr uint16_t kPhase = 0x22;
    static constexpr uint16_t kScore = 0xA4;  // 2 bytes BCD, low byte first
    static constexpr uint16_t kFuel = 0xAD;   // 2 bytes BCD, low byte first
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
    // Switch bank P8: right coin multiplier, language, free play, fuel per
    // coin (MAME's defaults: x1, English, normal, 750).
    uint8_t dsw1 = 0x80;

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);
    bool dvg_busy() const;
    // The lamps (output latch at 0x3200): bit 4 start/select, 3 training,
    // 2 cadet, 1 prime, 0 command mission.
    uint8_t lamps() const { return lamps_; }
    int lines_drawn() const { return int(shown_.size()); }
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

    Dvg dvg_;
    VectorList drawing_, shown_;
    // Smooth motion: the picture before shown_ (drawn the frame before),
    // the lander's exact places (1/64 units) when both were drawn.
    VectorList before_, smooth_;
    struct Place {
        uint16_t x = 0, y = 0;
    };
    Place place_, place_before_;
    uint64_t go_frame_ = 0, go_frame_before_ = 0;
    bool before_ok_ = false;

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
