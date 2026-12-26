// What of a game's explosions leaves its picture, to be drawn over what is
// around it (Gorf, Moon Cresta).
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace ae {

// They go on up to this many game pixels away from the picture.
inline constexpr int kSpillMargin = 96;

struct SpillBox { // in fine pixels from the picture's top left corner
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0; // x1, y1 excluded
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int width() const { return x1 - x0; }
    int height() const { return y1 - y0; }
    void add(int ax0, int ay0, int ax1, int ay1) {
        if (empty()) *this = {ax0, ay0, ax1, ay1};
        else *this = {std::min(x0, ax0), std::min(y0, ay0), std::max(x1, ax1), std::max(y1, ay1)};
    }
};

// The afterglow (persistence.h) of light that leaves a picture of w x h fine
// pixels, k a game pixel: it fades there as it does in the picture.
class SpillGlow {
public:
    void clear();
    // `light` is the part `box` (empty: nothing lit now); both grow to what
    // still fades. `level` and `dt` are the picture's. False: all is dark.
    bool apply(std::vector<uint32_t>& light, SpillBox& box, int w, int h, int k, int level, float dt);

private:
    std::vector<uint32_t> trail_, rest_, wider_; // the picture and its margins; the last a work area
    SpillBox lit_;                               // where the trail is not dark
    int w_ = 0;
};

} // namespace ae
