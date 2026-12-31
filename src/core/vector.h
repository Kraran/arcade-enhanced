// What a vector game draws: lines (and dots, lines of no length) on its
// monitor, in the picture's own units (0..info().width, 0..info().height,
// y down), with their brightness and colour. A vector board fills a list
// of them each frame; VectorRenderer (vector_render.h) draws them at the
// size of the window.
#pragma once

#include <cstdint>
#include <vector>

namespace ae {

struct VectorLine {
    float x0, y0, x1, y1;
    float intensity; // 0..1
    uint32_t rgb;    // 0xRRGGBB at full intensity
    // Where the display list last moved the beam to an absolute place
    // (y << 16 | x, the generator's units): lines drawn after the same move
    // belong to the same object, a line of text for instance.
    uint32_t origin = 0;
    // A piece of an explosion: it goes on past the picture's edge.
    bool burst = false;
};

using VectorList = std::vector<VectorLine>;

// A drawing called by the display list (a letter, for instance).
struct DvgCall {
    uint16_t target;  // its place, in words from the start of the vector memory
    int x, y, scale;  // the beam and the global scale then
    size_t line;      // the lines drawn before it
    uint32_t origin;  // as VectorLine's
};

// Gives a line a colour as seen through a screen tint (an artwork's
// coloured overlay, 1,1,1 without one): divided by the tint, its strongest
// channel full, then as bright through the tint as a white line would be
// (a colour lights fewer of the phosphor's channels; at most x3).
void paint_line(VectorLine& l, uint32_t rgb, const float tint[3]);

// Atari's Digital Vector Generator (DVG, Asteroids, Asteroids Deluxe, Lunar
// Lander): a small processor that runs a display list from vector memory
// (long and short vectors, absolute moves, subroutines, halt). Its
// coordinates go from 0 to 1023, y up; it draws nothing where a counter's
// bit 10 is set. Original implementation from the instruction set; the
// vector lengths follow the 7497 rate multipliers as MAME's model does
// (avgdvg.cpp, BSD-3-Clause), so the end points are the same.
class Dvg {
public:
    // Reads a byte of vector memory, `offset` from its start (0..0x1FFF).
    using Reader = uint8_t (*)(const void* ctx, uint16_t offset);

    // Runs the display list from its start until HALT (or a runaway limit),
    // appending the lines to `out` in DVG units (0..1023, y up). Returns the
    // time it takes on the board, in 12.096 MHz clocks. `calls`: the drawings
    // called, in order.
    int run(Reader read, const void* ctx, std::vector<VectorLine>& out,
            std::vector<DvgCall>* calls = nullptr);
};

} // namespace ae
