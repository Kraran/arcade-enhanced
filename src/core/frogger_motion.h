// Smooth motion for Frogger. The board moves its logs, turtles and cars by
// whole pixels, one every two frames, every three, every six...: each lane
// glides here at its own mean speed, never more than two pixels away from the
// game's place. A frog that rides a log goes with it; its hops, two pixels a frame,
// are shown between their places of the last two frames. The snakes and the
// otter glide the same way along what carries them, and the lady frog, whom
// the game moves one frame after her log, goes with it.
#pragma once

#include "frogger.h"
#include "frogger_home.h"
#include "frogger_night.h"
#include "frogger_poses.h"
#include "frogger_scene.h"
#include "frogger_sign.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class FroggerMotion {
public:
    static constexpr int kFactor = 4; // fine pixels per game pixel without the pixel smoothing
    static constexpr int kMaxLaneStep = 3, kMaxStep = 8; // pixels at once: farther, a jump cut
    static constexpr double kMaxAhead = 2.0; // of a lane, from the game's place
    static int factor(int level);

    bool glide = true;         // off: everything at the game's own places
    bool poses = false;        // the pictures between the game's drawings (frogger_poses.h), while it glides, without the pixel smoothing
    bool hide_deaths = false;  // what becomes of a frog is drawn elsewhere (frogger_fx.h); its skull stays

    bool marks = false;        // on the scene, the top byte of a dot says what it is, for FroggerNight::darken()
    bool marked() const { return marks && shaded_ && composed_; } // ... in the last picture

    void reset();
    // After every emulated frame.
    void update(const Frogger& s);

private:
    struct Lane {
        int shift = 0;       // the game's
        int step = 0;        // ... of the last frame
        double ahead = 0.0;  // shown that much farther
        double moved = 0.0;  // of what is shown, in the last frame
        double speed = 0.0;
        // Its last steps, with the frames it waited before each one.
        static constexpr int kPast = 24;
        struct Step {
            int wait = 0, d = 0;
        };
        std::array<Step, size_t(kPast)> past{};
        int known = 0, next = 0, idle = 0, longest = 0;
        bool stopped = true;

        void cut(int to);
        void go(int d, int usual = 0); // usual: frames between two steps, before they are known
    };

public:
    struct Slot {
        Frogger::Sprite now;
        double x = 0.0, y = 0.0;                 // where it is shown at the last frame
        double x_before = 0.0, y_before = 0.0;   // ... and at the one before
        bool shown_before = false;
        // The drawing before this one: `length` frames from it to this one, from `since` on (0: at once).
        uint8_t from = 0, from_flips = 0;
        uint64_t since = 0;
        int length = 0;
        Lane own; // of a snake or the otter: along what carries it
    };
    const std::array<Slot, size_t(Frogger::kSpriteSlots)>& slots() const { return slots_; }
    struct Place {
        double x = 0.0, y = 0.0; // the top left corner, in pixels
    };
    // At display time t (in emulated frames, between frame_count() - 1 and frame_count()).
    Place place(const Slot& s, double t) const;
    // Where a row of tiles is shown: see Frogger::row_shift().
    double shift(int row, double t) const;
    double speed(int row) const { return lanes_[size_t(row)].speed; } // pixels a frame, + to the right

    const FroggerSign& sign() const { return sign_; }

    // The picture, factor(level) times larger, upright; `scene`: its river and its road, where they are; `home`:
    // in the scene, its frogs in their bays, of that kind.
    void compose(const Frogger& s, double t, int level, std::vector<uint32_t>& out, FroggerScene* scene = nullptr,
                 FroggerHome* home = nullptr, FrogKind kind = FrogKind::Green);

private:
    double age(double t) const { return glide ? (t >= double(frame_) ? 0.0 : t <= double(frame_) - 1.0 ? 1.0 : double(frame_) - t) : 0.0; }
    double ahead(double y) const; // how far what is there is shown from its place: as the lane it rides
    void shade(const uint32_t* from, int across, int around, int left, int wide, int high, int top, int k, std::vector<uint32_t>& out) const;
    void lay(const std::vector<uint32_t>& cel, double x, double y, int k, std::vector<uint32_t>& out, uint32_t is = FroggerNight::kThing) const;
    const std::vector<uint32_t>& drawing(const Frogger& s, const Frogger::Sprite& p, int level, int k);
    void rows(const Frogger& s, double t, int level, int k, std::vector<uint32_t>& out);

    // A drawing made of four tiles, on the river or in a bay.
    struct Block {
        int code = FroggerPoses::kNothing, from = FroggerPoses::kNothing;
        uint64_t since = 0;
        int length = 0;
        bool blank = false; // nothing there
    };
    static constexpr int kColumns = Frogger::kRowLength / 8, kFirstBlock = 4, kBlockRows = 6; // every other row from the bays on
    void take_blocks(const Frogger& s, bool follows);
    void take_bar(const Frogger& s, bool follows);
    double way(uint64_t since, int length, double t) const { return length ? (t - double(since) + 1.0) / length : 1.0; }
    bool posing() const { return glide && poses && !smoothed_; }
    void blocks(const Frogger& s, double t, int k, std::vector<uint32_t>* out); // null: only says which ones, in posed_
    void bar(const Frogger& s, double t, int k, std::vector<uint32_t>& out) const;
    std::array<Block, size_t(kBlockRows * kColumns)> blocks_{};
    struct Bay { // a crocodile there: how far out, in pixels
        int out = 0, from = 0;
        uint64_t since = 0;
        int length = 0;
    };
    std::array<Bay, size_t(Frogger::kBays)> bays_{};
    struct Bar { // the time left: where it begins
        int at = -1, from = -1;
        uint64_t since = 0;
        int length = 0;
    } bar_;
    std::array<bool, size_t(Frogger::kRows * kColumns)> posed_{}; // tiles drawn by blocks()
    FroggerPoses posing_;
    std::vector<uint32_t> cel_;
    FroggerSign sign_; // the messages of the middle bank, on the scene
    bool smoothed_ = false; // the pixels

    std::array<Lane, size_t(Frogger::kRows)> lanes_{};
    const Lane* under(int y) const; // the lane that carries the creature there; null: the ground
    std::array<Slot, size_t(Frogger::kSpriteSlots)> slots_{};
    uint64_t frame_ = 0;
    bool valid_ = false;

    // Rows of tiles side by side that go together, enlarged only when they change.
    struct Band {
        int first = 0, count = 0;
        std::vector<uint32_t> small, fine; // 0: what is behind shows
    };
    std::vector<Band> bands_;
    int level_ = -1;
    uint8_t homes_ = 0;   // the bays whose frogs are not the board's
    bool composed_ = false; // the last picture is ours, not the board's
    bool shaded_ = false; // on the scene, what moves throws its shadow
    bool board_ = false;  // ... and the scene is the river and the road, not a page of text
    std::vector<uint32_t> work_, wide_;
    struct Drawing {
        int key = -1;
        std::vector<uint32_t> fine;
    };
    std::vector<Drawing> drawings_;
};

} // namespace ae
