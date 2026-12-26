// Smooth motion for Berzerk, on BerzerkFx's finer grid. The game moves
// everybody by one pixel at a time: the player every other frame, a robot
// every 6 to 12 frames (the more robots, the slower), Evil Otto in between.
// Each one is taken out of the picture and drawn again on its way from its
// last place to the new one, over a bit more than the time its steps take:
// up to a step and a half behind the game, never beyond it. The shots move at every frame: on a
// display that is not in step with the game, they are shown between their
// places of the last two frames.
//
// Between two drawings, each one is shown bending into the next
// (berzerk_poses.h), over the time the game holds them. Evil Otto's bounce is
// known beforehand, so each of its heights is reached in the middle of the time
// the game holds it: never more than half a step from where the game has Otto.
//
// The game redraws a thing up to a step after it changed its record, so the
// place is checked against the picture: a thing not found there exactly is
// left as the game drew it. It draws by inverting what is under: over a wall
// (Evil Otto goes through them, a burst reaches them) the wall's pixels are dark.
#pragma once

#include "berzerk.h"
#include "berzerk_poses.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class BerzerkMotion {
public:
    static constexpr int kW = Berzerk::kScreenWidth, kH = Berzerk::kScreenHeight;
    static constexpr int kMaxStep = 3;        // farther at once: another room, a record used again
    static constexpr double kFarthest = 1.5;  // pixels behind the game, at most
    static constexpr double kLongestStep = 16.0; // frames; a longer wait was a rest
    // The cabinet's processor is often late with a step. A glide takes a bit
    // longer than the steps do on average, so that the next one is there before
    // it ends: nobody stops on the way, and the game keeps its speed.
    static constexpr double kPaceWeight = 0.15, kSpare = 1.0, kSpareShare = 1.25;

    static constexpr double kFirstPose = 6.0;    // frames, before a thing's pace is known
    static constexpr double kPlayerPose = 2.0;   // the player's drawings change that often
    static constexpr double kArmPose = 4.0;      // the arm rising to fire
    static constexpr double kBurstEnd = 12.0;    // a robot's last bits fading

    bool poses = true; // the in-between pictures; without: the game's drawings, gliding

    void reset();
    // After each frame of the game, with its picture (render_rgb()) and the
    // room's walls (1 for each of their pixels, from the top; may be shorter).
    void update(const Berzerk& b, const std::vector<uint32_t>& picture, const std::vector<uint8_t>& walls, uint32_t wall_colour);

    // A thing taken out of the picture: its pixels, and how far from the
    // game's place they are drawn (game pixels); or its in-between picture.
    struct Pixel {
        uint8_t x, y;
        uint32_t rgb;
    };
    struct Shown {
        std::vector<Pixel> pixels;
        const BerzerkPoses::Cel* cel = nullptr;
        uint32_t rgb = 0;            // the cel's
        float x = 0.0f, y = 0.0f;    // the cel's place
        float dx = 0.0f, dy = 0.0f;  // the pixels' way
    };
    // At time t (in frames, as frame_count()): takes the things out of the
    // picture of the last frame that are not drawn just where the game has them.
    std::vector<Shown> lift(double t, std::vector<uint32_t>& picture) const;
    // How far record i is drawn from the game's place; false if not followed.
    bool offset(int i, double t, float& dx, float& dy) const;
    // The same for a shot (slot of Berzerk::kShots).
    void shot_offset(int s, double t, float& dx, float& dy) const;
    // The place (left, top) the game's picture has record i at; false if not followed.
    bool drawn(int i, int& x, int& y) const;
    // Evil Otto as shown at time t: its picture, its place and its colour.
    // still: as the game has it instead. Null: not on screen.
    const BerzerkPoses::Cel* otto(double t, bool still, float& x, float& y, uint32_t& rgb) const;
    // How many things are between two drawings at time t.
    int in_between(double t) const;

private:
    struct Place {
        int x = 0, y = 0;
        uint16_t picture = 0; // address in the ROM: width in bytes, rows, then the rows
        bool operator==(const Place&) const = default;
    };
    struct Glide {
        double start = 0.0, frames = 1.0;
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        double x(double t) const;
        double y(double t) const;
    };
    struct Thing {
        bool known = false; // found in the picture at `at`
        Place at;
        // What the record says, then what it said before, the newest first: it
        // changes up to three times (drawing, across, down) before the game draws.
        std::array<Place, 5> records;
        int record_count = 0;
        Glide now, before;    // the step being shown, and the one before it
        double stepped = 0.0; // the last step's frame
        double pace = 0.0;    // frames between the last steps (0: not known yet)
        bool resting = true;
        // The drawings: from one to the other, since the frame `posed`.
        BerzerkPoses::Kind kind = BerzerkPoses::Kind::Other;
        uint16_t from = 0;
        double posed = 0.0, pose_frames = 1.0;
        double pose_pace = 0.0; // frames between the last changes (0: not known yet)
        uint32_t rgb = 0;
        // Evil Otto's bounce: the game's step, shown from step0 to otto + 1/2.
        int otto = 0;
        int drop = 0; // of its drawing
        double step0 = 0.0;
        double pose(double t) const;
        double step(double t) const;
    };
    struct Shot {
        bool on = false;
        int x = 0, y = 0, tail_x = 0, tail_y = 0;
        int dx = 0, dy = 0; // the last frame's move
    };
    bool wall(int x, int y) const { return size_t(y) * kW + size_t(x) < walls_.size() && walls_[size_t(y) * kW + size_t(x)]; }
    // How much of thing i is in the picture at this place, 0 to 1, whoever may
    // be there with it.
    double found(const Berzerk& b, int i, const Place& p, const std::vector<uint32_t>& picture) const;
    bool alone(int i) const; // nobody else within a block of colour
    void follow(Thing& th, const Place& at, double f);
    const BerzerkPoses::Cel* shown(int i, double t, float& x, float& y) const;
    std::array<Thing, Berzerk::kObjectCount> things_{};
    std::array<std::vector<Pixel>, Berzerk::kObjectCount> pixels_; // of its drawing, this frame; as the game shows them
    std::vector<uint8_t> walls_;
    uint32_t wall_colour_ = 0;
    mutable BerzerkPoses cels_;
    std::array<Shot, Berzerk::kShotCount> shots_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
