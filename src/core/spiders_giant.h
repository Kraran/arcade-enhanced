// The giant spider of Spiders' attract mode, for the smooth motion. It comes
// down its thread, then grows until its mouth takes the whole screen: 20
// pictures in 15 seconds, from 8 to 224 pixels wide. No picture lies between
// two of them, so it is drawn here with curves, on the finer grid, at any
// size: measured on the game's pictures, which it goes through at their time.
#pragma once

#include "spiders.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class SpidersGiant {
public:
    void reset() { *this = {}; }
    // After every emulated frame.
    void update(const Spiders& s);
    bool showing() const { return clock_ >= 0.0; }
    double clock() const { return clock_; } // frames since the scene began
    // The whole picture, k times larger, `ago` frames before the last one.
    void draw(double ago, int k, std::vector<uint32_t>& out) const;

    // As it is at some moment, in pixels of the game; what is on the body in parts of its
    // half width, from its middle.
    struct Look {
        double wide = 0.0, high = 0.0, y = 0.0;                          // the body: half its size, its middle
        double eye_out = 0.0, eye_in = 0.0, eye_top = 0.0, eye_end = 0.0; // the left eye with its outline
        double line = 0.0;                                               // the outline's width
        double pupil_x = 0.0, pupil_y = 0.0, pupil = 0.0;
        double mouth = 0.0, mouth_top = 0.0, lip = 0.0, corner = 0.0;     // half its width; its top, the lower lip in the middle and at the ends
        double fang_x = 0.0, fang = 0.0, fang_top = 0.0;                  // half its width
        double wrinkle = 0.0;                                            // 0 to 1
    };
    static Look look(double clock);
    static double legs(double clock); // 0 spread, 1 folded

private:
    double clock_ = -1.0;
    int shown_ = -1; // the game's picture
    std::vector<uint32_t> behind_ = std::vector<uint32_t>(size_t(Spiders::kScreenWidth) * size_t(Spiders::kScreenHeight), 0); // the texts
};

} // namespace ae
