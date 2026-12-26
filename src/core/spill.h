// What of a game's explosions leaves its picture, to be drawn over what is
// around it.
#pragma once

#include <algorithm>
#include <cmath>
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

// Where a game's explosions are drawn: its picture, or a part of it and of
// what is around it. Places are in fine pixels from the picture's corner.
struct SpillCanvas {
    std::vector<uint32_t>& out;
    int w, h;
    int left = 0, top = 0; // its corner
    // Around the picture: the top byte is how much it hides what it will be
    // laid on (the colours are already multiplied by it; light hides nothing).
    bool layer = false;
    SpillBox* reach = nullptr; // nothing drawn: only where it would be, out of the picture
    int pw = 0, ph = 0;        // around the picture: the picture's size (what stays within it is left out)

    uint32_t& at(int x, int y) { return out[size_t(y - top) * size_t(w) + size_t(x - left)]; }
    // The part x0..x1, y0..y1 (included), cut to the canvas; false when there
    // is nothing to draw there.
    bool cut(int& x0, int& y0, int& x1, int& y1) const {
        x0 = std::max(x0, left);
        y0 = std::max(y0, top);
        x1 = std::min(x1, left + w - 1);
        y1 = std::min(y1, top + h - 1);
        if (x0 > x1 || y0 > y1) return false;
        if (!layer) return true;
        if (x0 >= 0 && y0 >= 0 && x1 < pw && y1 < ph) return false;
        if (reach) reach->add(x0, y0, x1 + 1, y1 + 1);
        return !reach;
    }
    // The same for the square around a point.
    bool cut(float cx, float cy, float r, int& x0, int& y0, int& x1, int& y1) const {
        x0 = int(std::floor(cx - r));
        y0 = int(std::floor(cy - r));
        x1 = int(std::ceil(cx + r));
        y1 = int(std::ceil(cy + r));
        return cut(x0, y0, x1, y1);
    }
    // Hides what is there.
    void set(int x, int y, uint32_t rgb) { at(x, y) = (layer ? 0xFF000000u : 0u) | (rgb & 0xFFFFFFu); }
    void block(int x, int y, int side, uint32_t rgb) {
        int x0 = x, y0 = y, x1 = x + side - 1, y1 = y + side - 1;
        if (!cut(x0, y0, x1, y1)) return;
        for (int j = y0; j <= y1; ++j)
            for (int i = x0; i <= x1; ++i) set(i, j, rgb);
    }
    // A soft round spot of light: weight (1 - d²/r²)², times strength.
    void light(float cx, float cy, float r, float red, float green, float blue, float strength) {
        int x0, y0, x1, y1;
        if (strength <= 0.0f || r <= 0.0f || !cut(cx, cy, r, x0, y0, x1, y1)) return;
        const float inv = 1.0f / (r * r);
        for (int y = y0; y <= y1; ++y) {
            const float dy = float(y) + 0.5f - cy;
            for (int x = x0; x <= x1; ++x) {
                const float dx = float(x) + 0.5f - cx, q = 1.0f - (dx * dx + dy * dy) * inv;
                if (q <= 0.0f) continue;
                const float weight = q * q * strength;
                uint32_t& p = at(x, y);
                auto add = [&](int shift, float v) { return uint32_t(std::min(255, int(p >> shift & 255) + int(v * weight))) << shift; };
                p = (p & 0xFF000000u) | add(16, red) | add(8, green) | add(0, blue);
            }
        }
    }
};

// Fades what goes the farthest (`light`, the part `box` around a picture of
// w x h pixels), over the last third of the margin, rather than cut it there.
void fade_spilt(std::vector<uint32_t>& light, const SpillBox& box, int w, int h, int margin);

// What `draw` (given a canvas) puts out of a picture of w x h fine pixels, k
// per game pixel: false when nothing leaves it. Else `out` is the part `box`.
template <class Draw> bool draw_spilt(int w, int h, int k, std::vector<uint32_t>& out, SpillBox& box, Draw&& draw) {
    box = {};
    const int m = kSpillMargin * k - 1;
    SpillCanvas all{out, w + 2 * m, h + 2 * m, -m, -m, true, &box, w, h};
    draw(all);
    if (box.empty()) return false;
    // One clear pixel all round, for the filtering when it is enlarged.
    box = {box.x0 - 1, box.y0 - 1, box.x1 + 1, box.y1 + 1};
    out.assign(size_t(box.width()) * size_t(box.height()), 0);
    SpillCanvas part{out, box.width(), box.height(), box.x0, box.y0, true, nullptr, w, h};
    draw(part);
    fade_spilt(out, box, w, h, kSpillMargin * k);
    return true;
}

// The afterglow (persistence.h) of what leaves a picture of w x h fine
// pixels, up to `margin` pixels away: it fades there as it does in the picture, and with
// it how much it hides.
class SpillGlow {
public:
    void clear();
    // `light` is the part `box` (empty: nothing lit now); both grow to what
    // still fades. `level` and `dt` are the picture's. False: all is dark.
    bool apply(std::vector<uint32_t>& light, SpillBox& box, int w, int h, int margin, int level, float dt);

private:
    std::vector<uint32_t> trail_, rest_;           // the picture and its margins
    std::vector<uint32_t> hides_, hides_rest_;     // the top bytes' own (empty: light alone so far)
    std::vector<uint32_t> wider_, row_;            // work areas
    SpillBox lit_;                               // where the trail is not dark
    int w_ = 0;
};

} // namespace ae
