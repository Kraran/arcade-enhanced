#include "core/galaxian_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cstdlib>

namespace ae {

namespace {

// Signed difference of two bytes that wrap (scroll, sprite and shot lines).
int wrap_delta(uint8_t to, uint8_t from) { return int(int8_t(uint8_t(to - from))); }

// A shot's line on the screen, or -1 when it is off it (the game parks the
// unused ones there).
int shot_row(const std::array<uint8_t, 0x100>& obj, int w) {
    const int line = (255 - obj[0x60 + size_t(w) * 4 + 1] + (w < 3 ? 1 : 0)) & 0xFF;
    const int row = line - Galaxian::kFirstLine;
    return row >= 0 && row < Galaxian::kNativeHeight ? row : -1;
}

} // namespace

int GalaxianMotion::factor(int level) { return level > 0 ? smooth_factor(level) : kFactor; }

void GalaxianMotion::update(const Galaxian& g) {
    const uint64_t f = g.frame_count();
    if (frames_ > 0 && f != frame_ + 1) frames_ = 0; // not the next frame: a state, a rewind
    prev_ = cur_;
    cur_ = g.object_ram();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
}

Galaxian::Placement GalaxianMotion::placement(double t) const {
    Galaxian::Placement p = Galaxian::placement_of(cur_);
    if (frames_ < 2) return p;
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    if (a >= 1.0) return p;
    // Each column's scroll; columns scrolling together (the swarm, the ship)
    // stay together, as their values were equal.
    for (size_t col = 0; col < 32; ++col) {
        const int d = wrap_delta(cur_[col * 2], prev_[col * 2]);
        if (d != 0 && std::abs(d) <= kMaxScrollStep) p.scroll[col] = cur_[col * 2] - d * (1.0 - a);
    }
    for (size_t i = 0; i < 8; ++i) {
        const size_t s = 0x40 + i * 4;
        const int dy = wrap_delta(cur_[s], prev_[s]), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
        // The same alien: the same colour, a short step.
        if ((cur_[s + 2] & 7) == (prev_[s + 2] & 7) && std::abs(dy) <= kMaxSpriteStep && std::abs(dx) <= kMaxSpriteStep) {
            p.sprite_y[i] = cur_[s] - dy * (1.0 - a);
            p.sprite_x[i] = cur_[s + 3] - dx * (1.0 - a);
        }
    }
    for (int w = 0; w < 8; ++w) {
        const size_t s = 0x60 + size_t(w) * 4;
        if (shot_row(cur_, w) < 0 || shot_row(prev_, w) < 0) continue; // fired or gone: no glide
        const int dy = wrap_delta(cur_[s + 1], prev_[s + 1]), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
        if (std::abs(dy) > kMaxShotStep || std::abs(dx) > kMaxShotStep) continue;
        p.shot_y[size_t(w)] = cur_[s + 1] - dy * (1.0 - a);
        p.shot_x[size_t(w)] = cur_[s + 3] - dx * (1.0 - a);
    }
    return p;
}

void GalaxianMotion::compose(const Galaxian& g, double t, int level, std::vector<uint32_t>& out) {
    const int k = factor(level);
    out.resize(size_t(Galaxian::kScreenWidth) * Galaxian::kScreenHeight * size_t(k) * size_t(k));
    const bool current = frames_ > 0 && frame_ == g.frame_count();
    const Galaxian::Placement p = current ? placement(t) : Galaxian::placement_of(g.object_ram());
    g.render_scaled(out.data(), k, p, level);
}

} // namespace ae
