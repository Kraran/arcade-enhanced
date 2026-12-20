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
    if (frames_ == 0) moved_.fill(0);
    prev2_ = prev_;
    prev_ = cur_;
    cur_ = g.object_ram();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 3);
    for (size_t i = 0; i < 8; ++i) {
        const size_t s = 0x40 + i * 4;
        const bool moved = frames_ >= 2 && (cur_[s] != prev_[s] || cur_[s + 3] != prev_[s + 3]);
        moved_[i] = (moved_[i] << 1 | (moved ? 1u : 0u)) & 0xFFu;
    }
}

namespace {

// The same alien in two frames: the same colour, a short step.
bool same_sprite(const std::array<uint8_t, 0x100>& a, const std::array<uint8_t, 0x100>& b, size_t s, int max_step) {
    const int dy = int(int8_t(uint8_t(a[s] - b[s]))), dx = int(a[s + 3]) - int(b[s + 3]);
    return (a[s + 2] & 7) == (b[s + 2] & 7) && std::abs(dy) <= max_step && std::abs(dx) <= max_step;
}

} // namespace

Galaxian::Placement GalaxianMotion::placement(double t) const {
    Galaxian::Placement p = Galaxian::placement_of(cur_);
    if (frames_ < 2) return p;
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    // Sprites moving every other frame: half a step a frame, one frame late.
    std::array<bool, 8> halved{};
    if (frames_ >= 3)
        for (size_t i = 0; i < 8; ++i) {
            const size_t s = 0x40 + i * 4;
            if (alternating_now(moved_[i]) && same_sprite(cur_, prev_, s, kMaxSpriteStep)) {
                // From the last place to half way to the new one.
                const int dy = wrap_delta(cur_[s], prev_[s]), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
                p.sprite_y[i] = cur_[s] - dy * (1.0 - 0.5 * a);
                p.sprite_x[i] = cur_[s + 3] - dx * (1.0 - 0.5 * a);
                halved[i] = true;
            } else if (alternating_last(moved_[i]) && same_sprite(prev_, prev2_, s, kMaxSpriteStep) &&
                       same_sprite(cur_, prev_, s, 0)) {
                // From half way to the place it stays at.
                const int dy = wrap_delta(prev_[s], prev2_[s]), dx = int(prev_[s + 3]) - int(prev2_[s + 3]);
                p.sprite_y[i] = cur_[s] - dy * 0.5 * (1.0 - a);
                p.sprite_x[i] = cur_[s + 3] - dx * 0.5 * (1.0 - a);
                halved[i] = true;
            }
        }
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
        if (!halved[i] && same_sprite(cur_, prev_, s, kMaxSpriteStep)) {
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

void GalaxianMotion::compose(const Galaxian& g, double t, int level, std::vector<uint32_t>& out, bool hide_flame) {
    const int k = factor(level);
    out.resize(size_t(Galaxian::kScreenWidth) * Galaxian::kScreenHeight * size_t(k) * size_t(k));
    const bool current = frames_ > 0 && frame_ == g.frame_count();
    Galaxian::Placement p = current ? placement(t) : Galaxian::placement_of(g.object_ram());
    p.hide_flame = hide_flame;
    g.render_scaled(out.data(), k, p, level);
}

} // namespace ae
