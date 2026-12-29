#include "core/bezel_light.h"

#include <algorithm>
#include <cmath>

namespace ae {

BezelLight light_at(const std::vector<BezelLamp>& lamps, float x, float y) {
    BezelLight out;
    for (const BezelLamp& l : lamps) {
        const float dx = l.x - x, dy = l.y - y, far = std::sqrt(dx * dx + dy * dy) + 1.0f, half = l.reach * l.reach / (l.reach * l.reach + far * far);
        const float near = l.close ? half * half : half;
        // It is in front of the glass a little: all sides get some.
        const float side = 0.25f + 0.75f * std::abs(dx) / far, below = 0.15f + 0.85f * std::max(0.0f, dy) / far, above = 0.15f + 0.85f * std::max(0.0f, -dy) / far;
        for (size_t i = 0; i < 3; ++i) {
            const float c = l.light[i] * near;
            out.side[i] += c * side;
            out.below[i] += c * below;
            out.above[i] += c * above;
        }
    }
    // No more than can be shown, its colour kept.
    for (BezelLight::Rgb* c : {&out.side, &out.below, &out.above})
        if (const float most = std::max({(*c)[0], (*c)[1], (*c)[2]}); most > 2.0f)
            for (float& v : *c) v *= 2.0f / most;
    return out;
}

float light_near_edge(float x, float y, float w, float h, float half, float gone) {
    const float in = std::max(0.0f, std::min({x, y, w - x, h - y}) - half);
    const float left = std::max(0.0f, 1.0f - in / gone);
    return left * left;
}

} // namespace ae
