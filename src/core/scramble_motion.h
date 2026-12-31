// Smooth motion for Scramble. The board moves everything by whole pixels, once
// a frame: the ground (the scroll of its rows of tiles), the ship, the shots,
// all shown between their places of the last two frames on a faster display.
// The bombs fall and the saucers dance by uneven steps: they glide at the mean
// of their last few places, on a grid finer than the game's pixels, also on a
// 60 Hz display. Between two drawings of an animation, scramble_poses.h has the
// missing ones.
#pragma once

#include "paced_axis.h"
#include "scramble.h"
#include "scramble_poses.h"
#include "scramble_sky.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class ScrambleMotion {
public:
    enum class Thing { None, Ship, Bomb, Rocket, Saucer, Meteor, Blast, Other };
    static constexpr int kFactor = 4;     // fine pixels per game pixel without the pixel smoothing
    static constexpr int kMaxStep = 8;    // pixels at once: farther, a jump cut
    static constexpr double kUneven = 4.0; // frames the bombs' and the saucers' places are the mean of
    static int factor(int level);
    static Thing thing(uint8_t code);

    bool glide = true;        // off: everything at the game's own places
    bool poses = false;       // the pictures between the game's drawings, while it glides, without the pixel smoothing
    bool lively_flame = false; // the ship's flame, long on its way forward, short on its way back
    bool hide_blasts = false; // the game's explosions are left out: drawn elsewhere (scramble_fx.h)

    void reset();
    // After every emulated frame.
    void update(const Scramble& s);

    struct Slot {
        Scramble::Sprite now;
        Thing what = Thing::None;
        PacedAxis x, y;
        int from = -1;      // the drawing it had before this one; -1: none that leads to it
        uint64_t since = 0; // the frame this one came in
    };
    const std::array<Slot, size_t(Scramble::kSpriteSlots)>& slots() const { return slots_; }
    struct Shot {
        Scramble::Shot now;
        int dx = 0, dy = 0; // its last step
    };
    const std::array<Shot, size_t(Scramble::kShotSlots)>& shots() const { return shots_; }
    struct Place {
        double x = 0.0, y = 0.0; // the top left corner, in pixels
    };
    // Where things are at display time t (in emulated frames, between
    // frame_count() - 1 and frame_count()).
    Place place(const Slot& s, double t) const;
    Place place(const Shot& s, double t) const;
    // How far the ground has gone to the left since the start, in pixels: back again in a rewind.
    double ground(double t) const;
    // The length of the ship's flame, 1 for the game's own.
    static constexpr double kFlameLong = 1.75, kFlameShort = 0.45;
    static constexpr int kNozzle = 13; // where it comes out of the tail's drawing, pixels
    double flame(double t) const;

    // The picture, factor(level) times larger, upright; `sky` takes the place of the board's.
    void compose(const Scramble& s, double t, int level, std::vector<uint32_t>& out, ScrambleSky* sky = nullptr);

private:
    double age(double t) const { return glide ? (t >= double(frame_) ? 0.0 : t <= double(frame_) - 1.0 ? 1.0 : double(frame_) - t) : 0.0; }
    void rows(const Scramble& s, double t, int level, int k, std::vector<uint32_t>& out);
    // How far a drawing is on its way from the one before, 0 to 1; `hold`: how long the game shows it.
    double way(uint64_t since, int hold, double t) const { return hold > 0 ? std::clamp((double(frame_) - age(t) - double(since) + 1.0) / hold, 0.0, 1.0) : 1.0; }
    // `margin`: clear pixels around the drawing; `stretch`: of what is left of the nozzle.
    void lay(const std::vector<uint32_t>& cel, int margin, double x, double y, int k, int first_line, double stretch, std::vector<uint32_t>& out) const;
    void find_ground_blasts(const Scramble& s, bool follows);
    const std::vector<uint32_t>& drawing(const Scramble& s, const Scramble::Sprite& p, int level, int k);

    std::array<Slot, size_t(Scramble::kSpriteSlots)> slots_{};
    std::array<Shot, size_t(Scramble::kShotSlots)> shots_{};
    std::array<int, size_t(Scramble::kRows)> shift_{}, step_{}; // the rows' and their last step
    // The rows' tiles, now and a frame ago: as soon as one is out of sight, the
    // game writes there what comes next on the other side.
    using Tiles = std::array<uint16_t, size_t(Scramble::kRows* Scramble::kRowLength / 8)>;
    Tiles tiles_{}, tiles_before_{};
    int texts_ = 0; // their language when the tiles were taken
    void take_tiles(const Scramble& s);
    uint16_t tile(int row, int column) const;
    double gone_ = 0.0, going_ = 0.0;                           // the ground's
    uint64_t frame_ = 0;
    double push_ = 0.0, pushed_ = 0.0; // the ship's engine, -1 back to 1 forward, now and a frame ago
    // The explosions made of tiles, two by two: the place of the first one.
    struct GroundBlast {
        int row = 0, column = 0;
        uint8_t from = 0, code = 0; // drawings of sprites
        uint64_t since = 0;
    };
    static constexpr int kGroundHold = 17; // frames the game holds each of their drawings
    std::vector<GroundBlast> ground_blasts_, ground_before_;
    std::array<bool, size_t(Scramble::kRows* Scramble::kRowLength / 8)> posed_{}; // tiles drawn that way
    std::vector<uint32_t> cel_;
    bool valid_ = false, seen_ = false;

    // Rows of tiles side by side that go together, enlarged only when they change.
    struct Band {
        int first = 0, count = 0;
        std::vector<uint32_t> small, fine; // 0: what is behind shows
    };
    std::vector<Band> bands_;
    int level_ = -1;
    std::vector<uint32_t> work_, wide_, sky_;
    struct Drawing {
        int key = -1;
        std::vector<uint32_t> fine;
    };
    std::vector<Drawing> drawings_;
};

} // namespace ae
