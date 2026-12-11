#include "core/galaga_motion.h"

#include <algorithm>
#include <cmath>

namespace ae {

void GalagaMotion::update(const Galaga& g) {
    const uint64_t f = g.frame_count();
    if (frames_ > 0 && f != frame_ + 1) frames_ = 0; // not the next frame: a state, a rewind
    prev_ = cur_;
    cur_.places = g.placement();
    for (int i = 0; i < 64; ++i) cur_.colour[size_t(i)] = g.peek(uint16_t(0x8B81 + 2 * i)) & 0x3F;
    cur_.star_step = g.last_star_step();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
}

Galaga::Placement GalagaMotion::placement(double t, double* star_shift) const {
    Galaga::Placement p = cur_.places;
    if (star_shift) *star_shift = 0.0;
    if (frames_ < 2) return p;
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    if (a >= 1.0) return p;
    for (size_t i = 0; i < 64; ++i) {
        const double dx = cur_.places.x[i] - prev_.places.x[i];
        // The vertical place wraps every 256 lines.
        double dy = cur_.places.y[i] - prev_.places.y[i];
        if (dy > 128) dy -= 256;
        if (dy < -128) dy += 256;
        if (cur_.colour[i] != prev_.colour[i] || std::fabs(dx) > kMaxStep || std::fabs(dy) > kMaxStep) continue;
        p.x[i] -= dx * (1.0 - a);
        p.y[i] -= dy * (1.0 - a);
    }
    if (star_shift && std::abs(cur_.star_step) <= kMaxStep) *star_shift = cur_.star_step * (1.0 - a);
    return p;
}

void GalagaMotion::compose(const Galaga& g, double t, std::vector<uint32_t>& out) const {
    out.resize(size_t(Galaga::kScreenWidth) * Galaga::kScreenHeight * size_t(kFactor) * size_t(kFactor));
    const bool current = frames_ > 0 && frame_ == g.frame_count();
    double shift = 0.0;
    const Galaga::Placement p = current ? placement(t, &shift) : g.placement();
    g.render_scaled(out.data(), kFactor, p, shift);
}

} // namespace ae
