// Moon Cresta: the rocket's stages as an instrument of the supplied 21:9
// bezel. A small screen on the bare metal at the right of the game, between
// "missile-bank B" and the lever, drawn in that wall's perspective with the
// bezel's thick lines. Its pictures are made once for a size, then laid over
// the bezel each frame.
#pragma once

#include "core/parallel.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class StagePlate {
public:
    // The bezel picture the places below are for (Moon_Cresta_21:9).
    static constexpr float kBezelWidth = 2128.0f, kBezelHeight = 912.0f;
    // Its right and bottom edges, in the bezel's pixels. The narrow one is
    // for a 16:9 screen, which shows a little less of the bezel.
    static constexpr float right(bool narrow) { return narrow ? 1542.0f : 1553.0f; }
    static constexpr float kBottom = 757.0f;

    // A part of the plate, ready to lay over the bezel: x, y is its corner
    // from the bezel's corner, in screen pixels. Alpha premultiplied.
    struct Picture {
        int x = 0, y = 0, w = 0, h = 0;
        std::vector<uint32_t> argb;
    };
    // A stage's dots (0xRRGGBB, kNone where none), cut to what is drawn.
    static constexpr uint32_t kNone = 0xFFFFFFFFu;
    struct Dots {
        int w = 0, h = 0;
        std::vector<uint32_t> rgb;
    };
    enum class Look { Docked, Waiting, Lost };

    // `scale`: screen pixels per bezel pixel.
    StagePlate(float scale, bool narrow, std::array<Dots, 3> stages);
    // The plate with its screen and lamps off, `label` (UTF-8) written on it.
    Picture base(const std::string& label) const;
    // One stage on the screen, and its lamp.
    Picture stage(int index, Look look) const;
    // The screen's lit edge, at a docking.
    Picture edge() const;
    // Whether every letter of a label can be written.
    static bool can_write(const std::string& label);

private:
    struct Rgba {
        float r = 0, g = 0, b = 0, a = 0; // 0..255, a 0..1, not premultiplied
    };
    template <class F> Picture render(float x0, float y0, float x1, float y1, F&& at) const;

    mutable ParallelFor workers_; // the pictures are made in rows, side by side
    float scale_;
    std::array<double, 9> to_wall_{};   // bezel pixels to the plate's own units
    std::array<double, 9> to_bezel_{};  // and back
    std::array<Dots, 3> stages_;
    std::array<float, 3> stage_x_{};
};

} // namespace ae
