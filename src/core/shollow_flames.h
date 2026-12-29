// The flames drawn in the corners of Satan's Hollow's 21:9 bezel, burning: the
// same tongues, in the same gold and black, that sway, stretch and let go of
// their tips. A function of time only.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

// The flames of the left corner; the right one is its mirror image.
class ShollowFlames {
public:
    // The part of the bezel they are in, in the bezel's units.
    static constexpr float kLeft = 0.0f, kTop = 2150.0f, kWide = 1884.0f, kBottom = 3329.0f;

    // At time t (in emulated frames), `scale` pixels per unit. `heat`: 0 as
    // drawn, up to 1 higher and livelier. Premultiplied ARGB, w x h.
    void draw(double t, float scale, float heat, std::vector<uint32_t>& out, int& w, int& h);

private:
    static constexpr int kRows = 3;
    struct Point {
        float x, y, r;
    };
    void trace(const Point* points, int n, float scale, std::vector<float>& row) const;
    void lay(int row, float scale, double t, std::vector<uint32_t>& out) const;

    int w_ = 0, h_ = 0;
    std::array<std::vector<float>, size_t(kRows)> rows_; // how deep inside a flame, in units; negative outside
};

} // namespace ae
