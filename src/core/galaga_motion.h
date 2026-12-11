// Smooth motion for Galaga: the board moves its sprites (the fighter, the
// enemies in formation and diving, the shots) by whole pixels once per frame
// (60.61 Hz), and the stars along their lines. On a display that is not in
// step with it (timer pacing, 75, 120, 144 Hz), each refresh shows them
// between their places of the last two frames, on a grid k times finer.
// Shown one frame late, as the other games' smooth motion: nothing goes
// beyond where the game has it. Tiles and pictures are the game's own.
//
// Turning: a diving enemy (or the fighter) turns by steps of 15 degrees,
// the game picking one of 7 pictures (and their flips) every 1 to 3
// frames. Between two steps, the new picture is drawn turned back toward
// the old one, then brought to its own angle over the time the last step
// took: the sprite turns smoothly, both ends exactly the game's pictures.
#pragma once

#include "galaga.h"

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace ae {

class GalagaMotion {
public:
    static constexpr int kFactor = 4;    // sub-steps per pixel
    static constexpr int kMaxStep = 8;   // farther in one frame: a jump (a new sprite, a reused entry)
    static constexpr int kMaxTurnFrames = 4; // a slower turn is shown over this many frames
    static constexpr int kBeatFrames = 32;   // the game's wing beat: a picture shown this long

    void reset() {
        frames_ = 0;
        turns_ = {};
        beats_ = {};
        last_change_ = {};
    }
    // After every emulated frame.
    void update(const Galaga& g);

    // Where the sprites are drawn at display time t (in emulated frames:
    // frame_count() is the latest frame, frame_count() - 1 + a between the
    // last two), and how far the stars are drawn back along their lines.
    Galaga::Placement placement(double t, double* star_shift = nullptr) const;

    // The picture at time t, upright, kFactor times larger.
    // exact: the game's own pictures, unturned (a screenshot).
    void compose(const Galaga& g, double t, std::vector<uint32_t>& out, bool exact = false) const;
    // How many pose changes were turns, and how many of those were matched.
    int turns_seen() const { return turns_seen_; }
    int turns_matched() const { return turns_matched_; }
    // Wing beats seen (for tests).
    int beats_seen() const { return beats_seen_; }
    // Smooth turning and wing beats on (setting "in-between poses").
    bool turning = true;

private:
    struct Snapshot {
        Galaga::Placement places;
        std::array<uint8_t, 64> colour{}; // the same sprite keeps its colour
        std::array<uint8_t, 64> code{}, flips{};
        int star_step = 0;
    };
    struct Turn {
        uint64_t frame = 0;  // the frame the new picture came
        double angle = 0.0;  // the new picture turned by this looks like the old one
        double period = 1.0; // frames the turn takes
    };
    struct Beat {
        uint64_t frame = 0; // the frame the new picture came (0: none)
        double period = kBeatFrames;
        const std::vector<Galaga::MorphPixel>* trips = nullptr;
    };
    // The pixels' trips from one picture to the other (cached).
    const std::vector<Galaga::MorphPixel>* trips(const Galaga& g, int code_a, int code_b, int flips);
    // The angle that turns the new picture into the old one (0: not a turn).
    double turn_between(const Galaga& g, int code_a, int flips_a, int code_b, int flips_b);

    std::array<Turn, 64> turns_{};
    std::array<Beat, 64> beats_{};
    std::map<int, std::vector<Galaga::MorphPixel>> trips_;
    int beats_seen_ = 0;
    std::array<uint64_t, 64> last_change_{};
    int turns_seen_ = 0, turns_matched_ = 0;
    Snapshot prev_, cur_;
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 2)
};

} // namespace ae
