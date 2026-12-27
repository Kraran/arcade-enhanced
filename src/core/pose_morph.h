// From one drawing to another: each part of the first (a foot, a hand, the
// head) is given its way to the second, so that either drawing can be bent
// along it and the pictures between the two are whole ones.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

struct PosePicture {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // w x h
    std::vector<uint8_t> part; // which limb each dot is of, where that is known; or empty
    uint32_t& at(int x, int y) { return px[size_t(y) * size_t(w) + size_t(x)]; }
    uint32_t at(int x, int y) const { return px[size_t(y) * size_t(w) + size_t(x)]; }
};

struct PoseFlow { // for each dot of a drawing, how far it goes in the other
    int w = 0, h = 0;
    std::vector<float> x, y;
};

struct PoseWays {
    PoseFlow there, back; // on the first drawing, on the second
};

// Both drawings of the same size; `clear` where there is nothing. The dots are
// matched in squares of `cell` x `cell` (the time grows with the cube of their
// number); other_colour, other_part: what a change of colour, or going to
// another limb, costs, in cells squared. A limb that is the same in both does not move.
PoseWays match_poses(const PosePicture& a, const PosePicture& b, uint32_t clear, int cell, double other_colour,
                     double other_part = 0.0);

// The place in the drawing that is seen at x, y once its dots have gone the part u of their way.
void pose_source(const PoseFlow& f, double u, double& x, double& y);

// The picture between the two, u from 0 (a) to 1 (b), k times larger: both bent
// to the same shape, one fading into the other around half way; its outline is
// that of the nearer one. fade: how long before and after half way (0: at once).
void blend_poses(const PosePicture& a, const PosePicture& b, const PoseWays& ways, double u, uint32_t clear, int k,
                 std::vector<uint32_t>& out, double fade = 0.2);

} // namespace ae
