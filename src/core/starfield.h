// A parallax star field, drawn at the resolution of the screen behind a
// game's picture: three planes of stars scrolling down at 1, 2 and 3 pixels
// per frame (at 60 Hz), the nearer ones with bigger, brighter stars, each
// plane sliding sideways against the player's ship, the nearer ones more.
// The characteristics (planes, speeds, star counts, sizes, colours, gamma,
// side drift) are those of the star field of Swarm Attack, Franck's own
// game. Original implementation for Arcade Enhanced.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class ParallaxStars {
public:
    static constexpr int kTile = 2048;                     // the sky repeats every kTile texels, both ways
    static constexpr int kLayers = 3;                      // far, middle, near
    static constexpr std::array<int, 3> kSpeed = {1, 2, 3}; // texels per frame at 60 Hz
    static constexpr double kReferenceHz = 60.0;
    static constexpr std::array<int, 3> kCount = {740, 470, 170};
    static constexpr std::array<double, 3> kDriftTexels = {14.0, 30.0, 52.0}; // with the ship at an edge
    static constexpr double kDriftRate = 3.0;              // per second: how fast the sky catches up
    static constexpr uint32_t kBackground = 0x000102u;     // almost black, a hint of blue

    ParallaxStars();

    // The planes' places for a time in seconds (the same speed at any refresh
    // rate; positions are whole texels, the stars stay sharp).
    void set_time(double seconds);
    // target from -1 (ship at the left) to 1 (right): the planes slide the
    // other way, gliding there over `seconds`.
    void steer(float target, double seconds);

    // The sky into `out` (w x h, XRGB), one texel per `scale` x `scale` pixels.
    void render(uint32_t* out, int w, int h, int scale) const;

    // Texel size for a screen of that many lines: one texel per pixel up to
    // 1440 lines, then doubled (4K), so that stars keep their apparent size.
    static int texel_scale(int screen_lines);

    std::array<int, 3> scroll() const { return scroll_; }
    std::array<int, 3> drift() const { return drift_px_; }

    struct Dot {
        int8_t dx, dy;
        uint8_t level; // 1-63
    };
    struct Star {
        int16_t x, y;
        uint8_t layer, hue; // hue: 0 blue, 1 white, 2 yellow, 3 orange red
        std::vector<Dot> dots;
    };
    const std::vector<Star>& stars() const { return stars_; }
    // A star dot's colour (hue 0-3, level 0-63), gamma 0.75 applied.
    static uint32_t colour(int hue, int level);

private:
    std::vector<Star> stars_;
    std::array<int, 3> scroll_{}, drift_px_{};
    std::array<double, 3> drift_{};
};

} // namespace ae
