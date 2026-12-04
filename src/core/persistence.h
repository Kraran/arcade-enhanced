// Phosphor persistence: a lit pixel fades out over a few frames instead of
// going dark at once, which leaves short trails behind moving shots.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

// How much of the previous frame each frame keeps, for a level 0 (off) to 10.
float persistence_decay(int level);

// Blends `frame` (n XRGB8888 pixels) with the faded previous output kept in
// `trail`: each channel becomes max(new, previous * decay). `trail` is resized
// and reset when its size does not match, and holds the result afterwards.
void apply_persistence(uint32_t* frame, size_t n, int level, std::vector<uint32_t>& trail);

} // namespace ae
