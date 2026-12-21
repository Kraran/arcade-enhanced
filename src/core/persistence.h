// Phosphor persistence: a lit pixel fades out over a few frames instead of
// going dark at once, which leaves short trails behind moving shots.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

// How much of the previous frame each 1/60 s keeps, for a level 0 (off) to 10.
float persistence_decay(int level);

// Blends `frame` (n XRGB8888 pixels) with the faded previous output kept in
// `trail`: each channel becomes max(new, previous * decay). `trail` is resized
// and reset when its size does not match, and holds the result afterwards.
// The decay is the level's, once: one 1/60 s step, as before.
void apply_persistence(uint32_t* frame, size_t n, int level, std::vector<uint32_t>& trail);

// The same, fading with the time `dt` (seconds) since the previous
// application, as VectorRenderer does: the level's decay per 1/60 s becomes a
// time constant, so the trail fades at the same speed in real time whatever
// the refresh rate. `dt` is kept within [0, 0.25] s. The decay is in 1/65536
// steps, and `rest` keeps, for each pixel, the part of each channel below 1
// (bits 23-16 red, 15-8 green, 7-0 blue), so that the part lost to rounding is
// not lost again at every step: `trail` and `frame` hold the shown 8-bit
// values. `rest` follows `trail`: resized and reset with it.
void apply_persistence(uint32_t* frame, size_t n, int level, std::vector<uint32_t>& trail, float dt,
                       std::vector<uint32_t>& rest);

// Disjoint bands of an already sized frame, with one decay factor per refresh.
void apply_persistence_range(uint32_t* frame, size_t n, uint32_t* trail, uint32_t* rest, uint32_t factor);

// The factor, in 1/65536 steps, kept by the trail of `level` after `dt` seconds.
uint32_t persistence_factor(int level, float dt);

// One channel of one pixel of the timed afterglow: `shown` and `rest` are the
// previous output (8 bits shown, 8 bits below), `cur` the new value. Returns
// the shown result and updates `shown` and `rest`. Shared with Space Invaders,
// which fades its last picture (`pixels`) in place.
uint32_t persistence_fade(uint32_t cur, uint32_t& shown, uint32_t& rest, uint32_t factor);

} // namespace ae
