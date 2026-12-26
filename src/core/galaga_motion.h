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
#include "spill.h"

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace ae {

class GalagaMotion {
public:
    static constexpr int kFactor = 4;    // sub-steps per pixel
    static constexpr int kMaxStep = 8;   // farther in one frame: a jump (a new sprite, a reused entry)
    static constexpr int kMaxTurnFrames = 4; // a turn that begins is shown over this many frames
    static constexpr int kSlowTurnFrames = 12;  // a slow turn (a boss leaving, a captured fighter), at most
    static constexpr int kStraightFrames = 24;  // a picture held longer: it was not turning
    static constexpr int kBeatFrames = 32;   // the game's wing beat: a picture shown this long
    static constexpr double kEmberFrames = 40.0; // the fighter's explosion dying out, at most

    void reset() {
        frames_ = 0;
        turns_ = {};
        morphs_ = {};
        last_change_ = {};
        bursts_.clear();
        reset_fx();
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
    // What of the explosions leaves the picture at time t, as
    // MoonCrestaFx::spill (their dots hide what is under them).
    bool spill(const Galaga& g, double t, std::vector<uint32_t>& out, SpillBox& box) const;
    // How many pose changes were turns, and how many of those were matched.
    int turns_seen() const { return turns_seen_; }
    int turns_matched() const { return turns_matched_; }
    // Wing beats seen (for tests).
    int beats_seen() const { return beats_seen_; }
    // Explosion steps and finished explosions seen (for tests).
    int blast_steps() const { return blast_steps_; }
    int bursts_seen() const { return bursts_seen_; }
    // Smooth turning and wing beats on (setting "in-between poses").
    bool turning = true;
    // Animated explosions on (setting "explosions").
    bool explosions = true;
    // Light effects on (setting "light effects", galaga_fx.cpp): the
    // tractor beam glowing and growing smoothly, the shots' trails, the
    // scores rising and fading, a flash when the captured fighter docks,
    // the texts (stage, ready, game over...) fading in and out.
    bool effects = true;
    // Dockings of a rescued fighter seen (for tests).
    int dockings_seen() const { return dockings_seen_; }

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
    struct Morph {
        uint64_t frame = 0; // the frame the new picture came (0: none)
        double period = kBeatFrames;
        const std::vector<Galaga::MorphPixel>* trips = nullptr;
        int colour_from = 0;
        bool blast = false; // an explosion step (else a wing beat)
    };
    // The dots of a finished explosion, flying on.
    struct Dot {
        double x, y;   // place relative to the centre
        double vx, vy; // speed, native pixels per frame
        double life;   // frames
        uint32_t rgb;
    };
    struct Burst {
        double t0;       // display time it starts
        double cx, cy;   // centre, native pixels
        double duration; // frames
        bool soft;       // the fighter's: glowing embers that slow, cool and fade
        std::vector<Dot> dots;
    };
    void place_bursts(double t, std::vector<Galaga::Placement::Spark>& sparks) const;
    static int blast_index(int code, int flips);
    // The pixels' trips from one picture to the other, in a 32 x 32 frame (cached).
    const std::vector<Galaga::MorphPixel>* trips(const Galaga& g, int code_a, int flips_a, int code_b, int flips_b);
    // The angle that turns the new picture into the old one (0: not a turn).
    double turn_between(const Galaga& g, int code_a, int flips_a, int code_b, int flips_b);

    std::array<Turn, 64> turns_{};
    double turn_left(size_t i, double t) const;
    std::array<Morph, 64> morphs_{};
    std::vector<Burst> bursts_;
    std::map<int, std::vector<Galaga::MorphPixel>> trips_;
    int beats_seen_ = 0, blast_steps_ = 0, bursts_seen_ = 0;
    std::array<uint64_t, 64> last_change_{};
    int turns_seen_ = 0, turns_matched_ = 0;
    Snapshot prev_, cur_;
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 2)

    // Light effects (galaga_fx.cpp).
    void reset_fx();
    void update_fx(const Galaga& g, uint64_t f);
    void place_fx(double t, Galaga::Placement& p) const;
    static constexpr int kTileFirst = 0x40, kTileEnd = 0x3C0; // the playfield's cells
    static constexpr uint8_t kBlankTile = 0x24;
    struct TileState {
        uint8_t code = kBlankTile, colour = 0;
        uint64_t since = 0; // frame it appeared (0: no fade in)
    };
    struct TileGhost {
        int offs;
        uint8_t code, colour;
        uint64_t gone; // frame it went
    };
    std::array<TileState, 0x400> tiles_{};
    std::vector<TileGhost> tile_ghosts_;
    bool tiles_known_ = false;
    struct ShotPoint {
        uint64_t frame;
        double x, y; // centre
    };
    std::array<std::vector<ShotPoint>, 64> shot_trail_{};
    std::map<int, uint32_t> shot_colour_; // code * 64 + colour -> mean colour
    std::array<uint64_t, 64> score_since_{};
    struct ScoreGhost {
        double x, y;  // corner when it went
        uint64_t gone;
        std::vector<Galaga::Placement::Spark> dots; // relative to the corner
    };
    std::vector<ScoreGhost> score_ghosts_;
    bool docked_ = false;
    uint64_t dock_frame_ = 0;
    int dockings_seen_ = 0;
};

} // namespace ae
