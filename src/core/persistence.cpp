#include "core/persistence.h"

#include <algorithm>

namespace ae {

float persistence_decay(int level) {
    level = std::clamp(level, 0, 10);
    return level == 0 ? 0.0f : 0.45f + 0.05f * float(level); // 0.50 .. 0.95
}

void apply_persistence(uint32_t* frame, size_t n, int level, std::vector<uint32_t>& trail) {
    if (trail.size() != n) trail.assign(n, 0);
    if (level <= 0) {
        std::copy(frame, frame + n, trail.begin());
        return;
    }
    // Fixed point: decay in 1/256 steps.
    const uint32_t k = uint32_t(persistence_decay(level) * 256.0f + 0.5f);
    for (size_t i = 0; i < n; ++i) {
        const uint32_t cur = frame[i], old = trail[i];
        if (old == 0 || cur == 0xFFFFFF) { // nothing to fade: the common case
            trail[i] = cur;
            continue;
        }
        uint32_t out = 0;
        for (int s = 0; s < 24; s += 8) {
            const uint32_t c = (cur >> s) & 0xFF;
            const uint32_t o = (((old >> s) & 0xFF) * k) >> 8;
            out |= std::max(c, o) << s;
        }
        frame[i] = out;
        trail[i] = out;
    }
}

} // namespace ae
