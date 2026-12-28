// Painted landscapes for Satan's Hollow: the valley and Satan's land in high
// definition, in place of the tiles of the game's own.
//
// The game keeps the same drawings from the first battle to the last and only
// changes their colours, a step every two seconds as night falls and day
// comes back. So the pictures are not finished ones but what the light does
// to the landscape, a picture for each light (the sun, the sky, the lava), and
// they are put together here with the colours of the moment. From one step of
// the game to the next, the picture goes smoothly.
//
// The lava flows, the waterfall falls and the lake shimmers. What the game
// writes or builds in the same tiles (scores, shield, flags, bridge) stays its
// own, over the landscape.
#pragma once

#include "parallel.h"
#include "shollow.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class ShollowScene {
public:
    ShollowScene();

    static constexpr int kWidth = SatansHollow::kScreenWidth, kHeight = SatansHollow::kScreenHeight;
    static constexpr int kMaster = 3;    // the files' pixels per game pixel
    static constexpr int kSkyWidth = 720, kSkyHeight = 768;
    static constexpr int kRiverTop = 384; // where the pictures of a wider river begin
    // Fine pixels per game pixel, by level of pixel smoothing (scale.h).
    static int factor(int level);

    enum class Land : uint8_t { None, Valley, Satan };
    struct View {
        Land land = Land::None;
        int river = 0; // the lava, dug wider the first two times the bridge is crossed: 0 to 2
        bool operator==(const View&) const = default;
    };
    // What the board shows. None: a page of text, or a landscape half drawn.
    static View view(const SatansHollow& s);
    // A tile the game writes or builds over the landscape, and which of its dots are its own.
    static bool written(uint32_t tile);
    static bool own_dot(uint32_t tile, uint8_t colour);

    // The lights and colours of the moment, from the game's own palette (linear).
    struct Light {
        using Rgb = std::array<float, 3>;
        Rgb zenith{}, horizon{}, cloud{}, shade{}; // the sky
        Rgb sun{}, sky{}, haze{};                  // on the land
        float stars = 0.0f;
        bool operator==(const Light&) const = default;
    };
    static Light light(const std::array<uint32_t, 64>& palette);
    // The same under a storm: Satan is there, and stands out against it.
    static Light stormy(const Light& l);

    // The files of a landscape, 4 bytes a pixel (ARGB8888).
    enum class Sheet : uint8_t { Sun, Sky, Lava, Masks, Zones, Clouds, River1, River2 };
    static constexpr int kSheets = 8;
    static const char* file(Land land, Sheet sheet); // null: this landscape has none
    // False if its size is not the right one. Can run on another thread, before anything else.
    bool install(Land land, Sheet sheet, const uint32_t* pixels, int w, int h);
    bool complete() const; // every file is there
    // The long part of the first picture, ahead of time; on any thread, before paint.
    void prepare(int k);

    // The landscape at display time t (in emulated frames), k times the game's
    // pixels, with the tiles the game writes over it (level: the pixel smoothing, for them).
    // False: not ready, or nothing to show.
    bool paint(const SatansHollow& s, double t, int k, int level, std::vector<uint32_t>& out);
    void reset() { valid_ = false; }
    bool storms = true; // the sky darkens while Satan is there

    // For the tests: true while it goes from the colours of a step to the next.
    bool changing() const { return valid_ && (built_ < rows_ || fade_ < 1.0); }

private:
    struct Plane { // 8 bits a channel, three channels
        int w = 0, h = 0;
        std::vector<uint8_t> px;
        void resize(int to_w, int to_h, Plane& out) const;
    };
    struct Moving { // a pixel that moves by itself
        uint32_t at;
        uint8_t much;
        float vx, vy; // how it flows (pixels a frame), or for water: how far, at what moment
    };
    struct Fitted { // a view at the size of the picture
        View view;
        int k = 0;
        Plane sun, sky, lava, masks, clouds, zones;
        std::vector<Moving> lava_px, water_px, glow_px;
    };
    void fit(View v, int k);
    void compose(const Light& l, int from, int to, std::vector<uint32_t>& out) const;
    void animate(double t, int part, int parts, std::vector<uint32_t>& out) const;
    void lightning(double t, std::vector<uint32_t>& out);
    void letters(const SatansHollow& s, int k, int level);
    // Lines from..to in bands, side by side.
    void in_bands(int from, int to, const std::function<void(int, int)>& fn);

    std::array<std::array<Plane, size_t(kSheets)>, 2> files_;
    std::array<Plane, 4> joined_; // the land with a wider river
    Fitted fitted_;
    bool valid_ = false;
    Light light_{};                       // the one shown, or being faded to
    double since_ = 0.0, last_ = 0.0;     // when the fade began; the last picture
    double fade_ = 1.0;
    bool storm_ = false;
    double satan_ = 0.0, storm_since_ = 0.0; // when Satan was last seen; when the storm came
    int build_frames_ = 1;
    double fade_frames_ = 1.0;
    int rows_ = 0, built_ = 0;            // lines of the next picture ready
    std::vector<uint32_t> from_, to_, now_;

    struct Mark { // a pixel the game's own tiles change
        uint32_t at, colour;
        uint8_t keep; // of the landscape under it, 0 to 255: letters have a shadow
    };
    std::vector<Mark> marks_;
    std::vector<uint8_t> colours_, seen_, banks_;
    std::array<uint32_t, 64> palette_{};
    int marks_k_ = 0, marks_level_ = 0;
    ParallelFor workers_;
};

} // namespace ae
