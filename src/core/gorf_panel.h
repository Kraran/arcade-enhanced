// Gorf's 21:9 bezel is a dashboard: here it works. What shines in the game
// (explosions, lasers, force fields, the Space Warp, the first mission's sky)
// lights its reliefs, each from the side it is on. Its keys, lights and gauges
// live their own life, and answer the game: a few keys light up at each hit, a
// red alarm when a ship is lost, the power goes down after the last one, a wave
// of light for a mission won, three when the flagship is destroyed.
// Everything but the events is a function of time: a pause holds it still.
// None of its pieces blinks more than three times a second.
#pragma once

#include "bezel_light.h"
#include "gorf.h"
#include "gorf_fx.h"
#include "gorf_motion.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class GorfPanel {
public:
    using Rgb = std::array<float, 3>;
    // The dashboard, in the bezel's units (tools/living_gorf.py lists it).
    static constexpr float kWidth = 8000.0f, kHeight = 3429.0f;
    enum Kind : uint8_t { Key, Bar, Led, Gauge, Ship };
    enum Colour : uint8_t { Red, Yellow, Blue, White, Grey };
    struct Piece {
        int16_t x, y, w, h;
        Kind kind;
        Colour colour;
    };
    static std::span<const Piece> pieces();

    GorfPanel();
    void reset();
    // After every emulated frame, and after the effects' update.
    void update(const Gorf& g, const GorfMotion& motion);
    // What lights the reliefs at display time t.
    std::vector<BezelLamp> lamps(const Gorf& g, const GorfMotion& motion, const GorfFx& fx, double t) const;
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.76f;
    // How a piece is lit from behind at time t, 0 (dark) to 1.
    Rgb lit(size_t piece, double t) const;
    // The beam that turns in a gauge: its angle in radians, clockwise from
    // the right; negative for the gauges without one.
    float beam(size_t piece, double t) const;
    float power(double t) const; // 0 to 1: it goes down after the last ship

private:
    struct Beam { // a laser of mission 2, by its head
        float x, y;
        Rgb light;
        double seen;
    };
    struct Meter { // the small bars at the sides of the fighters: their place in the column, from 0 at its foot
        float place = -1.0f;
        uint32_t column = 0;
    };
    float idle(size_t piece, double t) const;

    std::vector<Meter> meters_;
    std::vector<Beam> beams_;
    std::array<double, 4> hits_{}; // when the last ones were
    uint32_t hit_count_ = 0;
    double alarm_, dead_, wave_, blown_; // when they began
    int waves_ = 1;
    float field_ = 0.0f, field_before_ = 0.0f, warp_ = 0.0f, warp_before_ = 0.0f;
    float warp_x_ = 120.0f, warp_y_ = 150.0f;
    Rgb warp_light_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
