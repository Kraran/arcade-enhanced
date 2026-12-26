// Draws a vector game's lines (vector.h) at any size, as a vector monitor
// shows them: thin anti-aliased lines whose light adds up where they cross,
// brighter dots where the beam stops (the shots), a soft glow around them,
// and a gentle roll-off instead of a hard clip when it all gets bright. It
// makes no attempt to copy a raster picture: it is drawn at the window's own
// resolution, for every vector game (Asteroids Deluxe first).
#pragma once

#include "core/parallel.h"
#include "core/spill.h"
#include "core/vector.h"

#include <cstdint>
#include <vector>

namespace ae {

class VectorRenderer {
public:
    // `threads`: workers besides the caller, -1 for the CPU's cores (parallel.h).
    explicit VectorRenderer(int threads = -1) : pool_(threads) {}

    struct Style {
        float width = 0.0f;     // line width in output pixels; 0: from the picture height
        float glow = 0.35f;     // halo around the lines, 0 (none) to 1
        float gain = 1.0f;      // overall brightness
        float dot_gain = 2.5f;  // a dot (the beam standing still) is that much brighter
        uint32_t tint = 0xFFFFFF; // monitor colour, multiplied with each line's own
        int afterglow = 0;      // phosphor persistence level (persistence.h), 0 off; needs a trail
        // Seconds since the picture in the trail was drawn: the afterglow
        // fades with time, the same at any refresh rate (0: no fading, a
        // redraw of the same moment).
        float dt = 1.0f / 60.0f;
    };

    // Draws `lines` (in a picture of pic_w x pic_h units) into `out`, w x h
    // XRGB8888 pixels, which it fills entirely. With an afterglow, `trail`
    // keeps the last output: each pixel keeps the brighter of the new light
    // and the old one faded like a white (P4) phosphor, whose blue dies out
    // first: the trails turn a little warmer as they fade. The work is split
    // in bands of rows over the CPU's cores.
    void render(const VectorList& lines, float pic_w, float pic_h, uint32_t* out, int w, int h, const Style& style,
                std::vector<uint32_t>* trail = nullptr);

    // Around the picture: the `burst` lines that leave it. The picture is
    // w x h pixels, drawn in this style; as MoonCrestaFx::spill (light only),
    // up to `margin` pixels away.
    bool render_spilt(const VectorList& lines, float pic_w, float pic_h, int w, int h, int margin, Style style,
                      std::vector<uint32_t>& out, SpillBox& box);

private:
    void line(float x0, float y0, float x1, float y1, const float* rgb, float half_width, int row0, int row1);
    static float half_width(const Style& style, int h);
    ParallelFor pool_;
    VectorList spilt_;                     // render_spilt()'s
    std::vector<std::vector<float>> rows_; // a glow row per band
    std::vector<float> acc_;   // linear light, one value (all lines of one colour) or RGB per pixel
    std::vector<float> small_; // the glow, at a quarter of the size
    std::vector<float> tmp_;
    std::vector<int> col_x0_;   // the glow's columns for each pixel column,
    std::vector<float> col_w_;  // kept while the width stays the same
    int cols_w_ = 0;
    std::vector<int> dirty_;   // rows touched last time (cleared at the next call)
    int w_ = 0, h_ = 0, ch_ = 1;
};

} // namespace ae
