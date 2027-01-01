// Smooth motion for Defender. The program keeps the place of everything to a
// fraction of a pixel and moves it each frame, but its picture memory has no
// sprites: it copies a picture there at the nearest pixel, blanks it, copies
// it at the next place. Those copies (Defender::drawings()) are taken off the
// picture and drawn back on a finer grid, at their exact places, between those
// of the last two turns on a faster display. So are the ground and the stars,
// that slide as the ship flies, the laser beams, and the enemies that gather
// from everywhere or fly to pieces.
#pragma once

#include "defender.h"
#include "defender_poses.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class DefenderScene;

class DefenderMotion {
public:
    static constexpr int kFactor = 4; // sub-steps per pixel, without the pixel smoothing
    static int factor(int level);
    static constexpr int kW = Defender::kScreenWidth, kH = Defender::kScreenHeight;

    bool glide = true;        // off: everything at the game's own places
    bool poses = true;        // the pictures between two of the game's, with the glide
    bool bare = false;        // over a scenery: nothing is left of the stars, nor of the ground's line between two ships
    bool calm = false;        // the board's flashes are left out (defender_warp.h has its own)
    bool hide_top = false;    // the lines above the battle are left clear: drawn by defender_panel.h
    bool hide_blasts = false; // the explosions are drawn by the effects (defender_fx.h)

    void reset();
    // After every emulated frame.
    void update(const Defender& d);
    // The picture, factor(level) times larger, at display time t (in emulated
    // frames, between frame_count() - 1 and frame_count()). Level: the pixel
    // smoothing (scale.h), 0 for none.
    // With a scene, the scenery behind it all, in place of the black, of the
    // stars and of the ground's line, whenever it is shown.
    void compose(const Defender& d, double t, int level, std::vector<uint32_t>& out, DefenderScene* scene = nullptr);
    bool grounded() const { return ground_.there; } // the ground's line is drawn

    struct Place { // in pixels of the picture shown
        double x = 0.0, y = 0.0;
    };
    struct Spot { // where something was for a turn of the program
        uint32_t turn = 0;
        uint16_t across = 0, down = 0;
    };
    struct Thing {
        Defender::Drawing now;
        std::array<Spot, 4> spots{}; // newest first
        int known = 0;
        bool on = false;   // still in the picture memory
        bool lives = true; // not rubbed out by the program for good
        // The picture it had before, until which turn it goes from it to its own.
        uint16_t picture = 0, before = 0;
        uint32_t since = 0;
        int pose = 0;
    };
    const std::vector<Thing>& things() const { return things_; }
    // Seen in this frame; the top left corner of its picture at time t (the ship's without its flame).
    bool shown(const Thing& th) const;
    Place place(const Thing& th, double t) const;
    // How far it has gone from its last picture to this one, 0 to 1.
    double posed(const Thing& th, double t) const;
    double heading(const Thing& th, double t) const; // the ship's: -1 left, 1 right, in between as it goes round
    double view(double t) const; // the picture memory's left in the world, 1/32 of a pixel
    double share(double t) const; // of the way from the turn before the one shown to that one

    // An enemy in pieces: how far apart (1: whole), around its middle.
    struct Cloud {
        uint16_t picture = 0, owner = 0;
        bool gathers = false;  // takes shape; else flies to pieces
        bool fresh = false;    // began in this frame
        float spread = 0.0f, before = 0.0f;
        uint16_t across = 0; // of its middle in the world, 1/32 of a pixel
        int line = 0;        // the same, down the picture memory
        int dx = 0, dy = 0;  // from its picture's corner to its middle: columns of two pixels, lines
        uint16_t state = 0;
        std::vector<uint16_t> blocks; // where they are in the picture memory
    };
    const std::array<Cloud, size_t(Defender::kCloudCount)>& clouds() const { return clouds_; }
    Place middle(const Cloud& c, double t) const;
    // The ship's sparks, where they are now and were a frame before.
    struct Spark {
        float x, y, from_x, from_y;
    };
    const std::vector<Spark>& sparks() const { return sparks_; }
    uint32_t spark_colour() const;
    struct Beam {
        uint16_t owner = 0;
        bool left = false;
        int tip = 0, from = 0, line = 0; // pixels
    };
    const std::vector<Beam>& beams() const { return beams_; }
    double tip(const Beam& b, double t) const; // in pixels of the picture shown

    // What the scanner at the top tells, at time t; places in pixels of the picture shown.
    struct Blip { // the middle of its dot, and the dot's four colours: each kind of enemy has its own
        float x = 0.0f, y = 0.0f;
        uint16_t colours = 0;
    };
    struct Scan {
        bool framed = false; // its frame is there: a battle, not a page of text
        bool there = false;  // what it shows too
        bool ground = false;
        std::vector<Blip> blips; // one at its edge comes twice, once on each side
        Blip ship;
        float left = 0.0f; // where the tops begin, one a pixel
        std::array<float, 2 * size_t(Defender::kScannerColumns) + 2> tops{};
    };
    static constexpr int kTopLines = 35; // of the picture, above the battle
    Scan scan(const Defender& d, double t) const;

    // The picture memory without all that, for the tests: kMemoryWidth x 256 colours.
    static constexpr int kMemoryWidth = 2 * 0x98, kMemoryHeight = 256;
    const std::vector<uint8_t>& under() const { return memory_; }

private:
    bool take_off(const Defender::Drawing& d); // false: it was not there any more
    uint8_t* dot(int x, int y); // of the picture memory, nullptr outside
    void read_clouds(const Defender& d);
    void read_sparks(const Defender& d);
    void read_sky_and_ground(const Defender& d);
    void read_scanner(const Defender& d);
    Place scanner_ship(const Defender& d, double t) const;
    void draw_scanner(const Defender& d, double t, int f, std::vector<uint32_t>& out) const;
    bool draw_pose(const Defender& d, const Thing& th, double t, int f, std::vector<uint32_t>& out);
    // Draws a picture on the finer grid, its colour 0 left out.
    void paint(const uint8_t* v, int w, int h, double x, double y, int level, std::vector<uint32_t>& out);

    std::vector<Thing> things_;
    std::array<Cloud, size_t(Defender::kCloudCount)> clouds_{};
    std::vector<Spark> sparks_;
    std::vector<Beam> beams_;
    struct Star {
        int column = 0, line = 0;
        uint8_t colour = 0;
        bool lit = false;
    };
    std::array<Star, size_t(Defender::kStarCount)> stars_{};
    std::array<std::pair<int, int>, size_t(Defender::kStarCount)> stars_last_{}; // where they were drawn while a ship was there
    struct Ground {
        bool there = false;
        uint16_t view = 0;
        std::array<uint8_t, size_t(Defender::kGroundColumns)> lines{};
    };
    Ground ground_, ground_before_, ground_last_;

    DefenderPoses poses_;
    DefenderPoses::Cel cel_;
    bool framed_ = false;
    int scanner_ = 0; // frames since it was last seen whole, 0: it is not there

    std::array<uint16_t, 3> views_{}; // of the last turn, of the one shown, of the one before
    uint32_t turn_ = 0; // the last one; the one before is on the screen
    uint64_t frame_ = 0;
    bool valid_ = false;

    std::vector<uint8_t> memory_, strip_;
    std::array<uint32_t, 16> shades_{};
    std::vector<uint32_t> small_, back_, patch_, big_;
    uint64_t back_frame_ = ~uint64_t(0);
    int back_level_ = -1;
    bool back_clear_ = false, back_calm_ = false, back_topless_ = false;
};

} // namespace ae
