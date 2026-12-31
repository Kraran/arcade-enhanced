// Pixel-art smoothing for the game picture (1-bit, or colour for Pac-Man): the Scale2x and Scale3x
// rules (Andrea Mazzoleni's AdvMAME algorithms), which round diagonal edges
// without blurring. The input holds one byte per pixel, 0 (off) or not.
#pragma once

#include <cstdint>
#include <vector>

namespace ae {

// Output factor of each smoothing level: 0 off (1), 1 Scale2x (2),
// 2 Scale3x (3), 3 Scale2x applied twice (4).
int smooth_factor(int level);

// Scales `src` (w x h) by smooth_factor(level) into `dst`, resized to fit.
void smooth(const uint8_t* src, int w, int h, int level, std::vector<uint8_t>& dst);

void scale2x(const uint8_t* src, int w, int h, uint8_t* dst);
void scale3x(const uint8_t* src, int w, int h, uint8_t* dst);

// The same rules on 32-bit colours (Pac-Man's picture): two pixels are the
// same when their values are equal, as the rules always compare them.
void smooth(const uint32_t* src, int w, int h, int level, std::vector<uint32_t>& dst);
void scale2x(const uint32_t* src, int w, int h, uint32_t* dst);
void scale3x(const uint32_t* src, int w, int h, uint32_t* dst);
// The same w x h picture k times larger: k is smooth_factor(level), or any at level 0.
void enlarge_layer(const std::vector<uint32_t>& src, int w, int h, int level, int k, std::vector<uint32_t>& dst);

} // namespace ae
