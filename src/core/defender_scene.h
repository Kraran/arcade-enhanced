// A realistic scenery for Defender, behind the game: a deep sky with its
// planet, two ranges of mountains far away and, in place of the line the board
// draws, the relief of the ground, modelled on that very line. There are three
// worlds, one drawn at random for each game: icy mountains under a ringed
// planet, a red desert at dusk, the Moon with the Earth in its sky.
//
// When the last human is lost the program blows its planet up and the ground's
// line goes: here the relief breaks into pieces in a blaze, and the battle
// goes on in empty space among a few of them, until the program gives the
// planet back. The board's coloured stars are not drawn over it: some of the
// sky's own twinkle.
//
// The pictures are files (artwork/defender_hd), four times the game's pixels.
#pragma once

#include "defender.h"
#include "parallel.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace ae {

class DefenderMotion;

class DefenderScene {
public:
    static constexpr int kWidth = Defender::kScreenWidth, kHeight = Defender::kScreenHeight;
    static constexpr int kMaster = 4; // the files' pixels per game pixel
    static constexpr int kScanner = 33; // lines above the battle: nearly black
    // What the picture holds where the scenery is to be seen: no colour of the board's uses the top byte.
    static constexpr uint32_t kClear = 0x01000000u;

    enum class World : uint8_t { Ice, Desert, Moon };
    static constexpr int kWorlds = 3;
    enum class Sheet : uint8_t { Sky, Space, Far, Middle, Ground }; // Space: the sky once the planet is gone
    static constexpr int kSheets = 5;
    static const char* file(World world, Sheet sheet); // null: this world has none
    static int width(Sheet sheet);                     // game pixels: the ranges close with the world, 2048 pixels round
    static int height(Sheet sheet);

    explicit DefenderScene(uint32_t seed = std::random_device{}());
    // False if its size is not the right one (4 bytes a pixel, ARGB8888). On any thread, before the rest.
    bool install(World world, Sheet sheet, const uint32_t* pixels, int w, int h);
    bool complete() const;
    // The long part of the first picture, ahead of time; on any thread, before paint.
    void prepare(int k);

    void reset(); // the world stays
    // After every emulated frame, and after the motion's update.
    void update(const Defender& d, const DefenderMotion& motion);
    World world() const { return world_; }
    bool chosen() const { return chosen_; }
    // A replay's: this one rather than one at random. -1: at random again.
    void follow(int world);
    size_t twinkling(World world) const { return glints_[size_t(world)].size(); } // stars

    bool shown() const { return shown_; }   // a battle; else a page of text
    bool planet() const { return planet_; } // still there
    bool blowing(double t) const { return !planet_ && t - blown_ < kBlaze; }
    // The scenery at display time t wherever `out`, the picture k times
    // larger, is kClear. View: the picture memory's left in the world
    // (pixels). Sky: the board's colour 0, black but for its flashes.
    void paint(double view, double t, int k, uint32_t sky, std::vector<uint32_t>& out);
    // A line of the scenery alone, as last painted.
    const uint32_t* line(int y) const { return &scene_[size_t(y) * size_t(ow_)]; }

private:
    static constexpr double kBlaze = 190.0;  // frames, until only the rubble is left
    static constexpr double kReturn = 40.0;  // the planet coming back
    struct Plane { // alpha first, its colours multiplied by it
        int w = 0, h = 0;
        std::vector<uint32_t> px;
    };
    using Set = std::array<Plane, size_t(kSheets)>;
    struct Shard {
        float x, y;           // its middle, in the layer (pixels, from its top)
        float vx, vy, turn;   // how far it ends, how much it turns
        float delay, grow;
        float reach;          // from its middle to its farthest pixel
        uint16_t id;
        bool stays;           // a piece of the rubble
    };
    struct Broken { // the ground in pieces: who owns each of its pixels, two to one of the game's
        int w = 0, h = 0;
        std::vector<uint16_t> owner;
        std::vector<Shard> shards;
    };
    struct Glint { // a star of the sky which twinkles
        float x, y;                 // its middle, game pixels
        float slow, quick, at, as;  // its two rhythms (radians a frame), where they begin
    };
    void find_stars(World world);
    void twinkle(double t);
    void shatter(int cell, uint32_t seed);
    const Plane& plane(Sheet s) const;
    void pick();
    // A layer, lower by `down` and weaker as it sinks.
    void lay(const Plane& p, double left, int down, uint32_t part, int from, int to);
    void draw_shards(double view, double t, int from, int to);
    void blaze(double view, double t);
    void shadows(const std::vector<uint32_t>& out, int k);
    void in_bands(int lines, const std::function<void(int, int)>& fn);

    std::array<Set, size_t(kWorlds)> files_, fitted_;
    std::array<std::vector<Glint>, size_t(kWorlds)> glints_;
    Broken broken_;
    int k_ = 0, ow_ = 0, oh_ = 0; // of the picture being made
    std::mt19937 random_;
    World world_ = World::Ice;
    bool chosen_ = false, playing_ = false, shown_ = false, planet_ = true;
    int follow_ = -1;
    uint8_t status_ = 0xFF;
    bool jumping_ = false;
    uint64_t frame_ = 0;
    bool valid_ = false;
    double blown_ = -1e9, back_ = -1e9, centre_ = 0.0;
    std::vector<uint32_t> scene_;
    std::vector<uint8_t> lit_, near_lit_, shade_; // a cell a game pixel
    std::vector<float> fire_;
    ParallelFor workers_;
};

} // namespace ae
