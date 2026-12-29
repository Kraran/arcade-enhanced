// Light effects for Berzerk, drawn over the game's own picture on a grid
// kFactor times finer: robots bursting into sparks when hit, a flash when
// the player is electrocuted, walls crackling near the player and arcing
// into them on contact, a soft halo around Evil Otto and the shots; the
// room changes made smooth (the old room glides out at an even pace instead
// of the game's 8-pixel steps, the rooms fade in and, after a death, out).
// Also counts the robots left in the room for a display beside the game.
// Everything comes from the work RAM (see Berzerk's RAM facts) and the
// picture; the game itself is untouched.
#pragma once

#include "berzerk.h"
#include "berzerk_motion.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class BerzerkFx {
public:
    static constexpr int kFactor = 4;
    static constexpr double kSparkFrames = 34.0; // a robot's sparks, at most
    static constexpr double kFlashFrames = 26.0; // the player's death flash
    static constexpr double kFadeInFrames = 16.0;  // a new room appearing
    static constexpr double kFadeOutFrames = 9.0;  // the room going dark after a death
    static constexpr int kMazeHeight = 208;        // lines of the room (below: score and lives)
    static constexpr int kRobotPoints = 10;        // the room's bonus, per robot, when all are destroyed

    using Rgb = std::array<float, 3>;

    bool explosions = true; // robots' sparks, the player's death flash
    bool glow = true;       // halo around Evil Otto and the shots
    bool rooms = true;      // smooth room changes (glide, fades)
    bool motion = false;    // everybody glides between the game's steps (BerzerkMotion)
    bool poses = true;      // with motion: the in-between pictures (BerzerkPoses)

    void reset();
    // After each frame of the game.
    void update(const Berzerk& b);
    // The picture at time t (in frames, as frame_count()), kFactor times larger.
    void compose(const Berzerk& b, double t, std::vector<uint32_t>& out) const;

    // What of the explosions leaves the picture at time t, as MoonCrestaFx::spill.
    bool spill(double t, std::vector<uint32_t>& out, SpillBox& box) const;

    // Evil Otto's record, if on screen (-1: none). Found by the picture it is
    // drawn with (berzerkf: its frames are at 0x1230-0x12AF).
    static int otto_record(const Berzerk& b);
    const BerzerkMotion& things() const { return motion_; }
    size_t sparks() const { return sparks_.size(); }
    size_t flashes() const { return flashes_.size(); }
    size_t zaps() const { return zaps_.size(); }
    bool electrocuted() const { return electro_.on; }

    // The room change in progress, if any.
    enum class Room { None, Slide, FadeOut, FadeIn };
    Room room_change() const { return room_; }
    // The old room's offset at time t while it glides out (game pixels).
    double slide_offset(double t) const;
    // The same as a share of the whole way, 0 to 1, and which way it goes: 0
    // up, 1 down, 2 left, 3 right.
    float slide_share(double t) const;
    int slide_way() const { return slide_dir_; }

    // The last robots blown up, wherever the player's settings have them shown.
    struct Burst {
        float x, y;
        Rgb light;
        double born;
    };
    const std::vector<Burst>& bursts() const { return bursts_; }
    // What shines in the picture at time t, for the bezel around it, in game
    // pixels: the light is 1 at most, 0 once it is over.
    struct Shine {
        enum Kind { Shot, Burst, Zap, Shock, Otto };
        Kind kind;
        float x, y;
        Rgb light;
    };
    std::vector<Shine> shines(const Berzerk& b, double t) const;

    // The robots: left in the room (not counting Evil Otto), and how many
    // the room had (0 until known); the bonus is kRobotPoints for each when
    // none is left. room_known() is false between rooms and out of a game.
    int robots_left() const { return robots_; }
    int room_robots() const { return room_total_; }
    bool room_known() const { return room_known_; }
    // The robots' colour in this room (it changes with the level).
    uint32_t robot_colour() const { return robot_colour_; }
    // The robot's picture from the game's ROM: 11 rows of 8 pixels, bit 7
    // at the left (empty if not found).
    static std::vector<uint8_t> robot_picture(const Berzerk& b);

private:
    void draw_explosions(SpillCanvas& to, double t) const;
    struct Spark {
        float x, y;   // start, game pixels
        float vx, vy; // pixels per frame at the start (slowing down)
        uint32_t colour;
        double born;
        float life;   // frames
    };
    struct Flash {
        float x, y;
        double born;
    };
    struct Zap { // a wall crackling near the player
        float x, y;   // the wall pixel
        float tx, ty; // towards the player
        double born;
        float life;
        uint32_t seed;
    };
    struct Electro { // the player stuck to a wall, arcs between them
        bool on = false;
        double start = 0.0, end = 0.0;
        std::vector<std::pair<uint8_t, uint8_t>> wall; // wall pixels around the contact
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;           // the player's box
    };
    std::vector<Spark> sparks_;
    std::vector<Flash> flashes_;
    std::vector<Zap> zaps_;
    std::vector<Burst> bursts_;
    struct Shock { // the player, electrocuted
        float x = 0, y = 0;
        double born = -1e9;
    } shock_;
    Electro electro_;
    BerzerkMotion motion_;
    // Room changes.
    Room room_ = Room::None;
    std::vector<uint32_t> snap_;   // the old room (glide, fade out)
    std::vector<uint32_t> stable_; // the last steady picture of the room
    std::vector<uint8_t> walls_;   // the room's walls, learnt from its pictures
    uint32_t wall_colour_ = 0;
    int stable_lit_ = 0, lit_prev_ = 0;
    int slide_dir_ = 0;            // 0 up, 1 down, 2 left, 3 right (the old room's way)
    int slide_steps_ = 0;          // the game's 8-pixel steps
    int count_ = -1;               // the game's step counter, once seen
    double count_t_ = 0.0, room_t_ = 0.0;
    double slide_was_ = 0.0, slide_now_ = 0.0, slide_f_ = 0.0; // the glide, on the last two frames
    bool blank_ = false;
    int robots_ = 0, room_total_ = 0;
    bool room_known_ = false;
    uint32_t robot_colour_ = 0xC8C800;
    int last_px_ = 0, last_py_ = 0, last_lives_ = -1;
    std::array<double, Berzerk::kObjectCount> seen_{}; // when each robot was last on screen

    double slide_target(double f) const;
    void touch_wall(int px, int py, double f);
    void crackle(const Berzerk& b, int player, double f);
    void learn_walls(const std::vector<uint32_t>& cur);
    void track_rooms(const Berzerk& b, const std::vector<uint32_t>& cur, int lit, int px, int py, double f);
    std::vector<uint32_t> prev_; // the last frame's picture (the robot before it was hit)
    std::array<uint8_t, Berzerk::kObjectCount> flags_{};
    std::array<uint8_t, Berzerk::kObjectCount> xs_{}, ys_{}; // and places, of the last frame (a hit record moves to its explosion picture)
    bool valid_ = false;
};

} // namespace ae
