#include "core/pacman_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

// The character a slot shows: while an energizer lasts, the game puts
// Pac-Man in slot 1 and the red ghost in slot 5 (drawn under the others).
int character(const PacMan::Sprites& s, int slot) {
    if (!s.swapped) return slot;
    return slot == 1 ? 5 : slot == 5 ? 1 : slot;
}

} // namespace

void PacManMotion::update(const PacMan& p) {
    const uint64_t f = p.frame_count();
    if (frames_ > 0 && f != frame_ + 1) frames_ = 0; // not the next frame: a state, a rewind
    prev_ = cur_;
    cur_ = p.sprites();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
    from_.fill(-1);
    if (frames_ < 2) return;
    for (int i = 0; i < 8; ++i) {
        const int who = character(cur_, i);
        int j = 0;
        while (j < 8 && character(prev_, j) != who) ++j;
        const int dx = cur_.native_x(i) - prev_.native_x(j), dy = cur_.native_y(i) - prev_.native_y(j);
        // Farther than a character goes in a frame: the tunnel (256 pixels),
        // a new life or level, a slot given to something else. Shown where it is.
        if (std::abs(dx) > kMaxStep || std::abs(dy) > kMaxStep) continue;
        // Its picture and its colour both changed: another thing in the same slot.
        if (cur_.code(i) != prev_.code(j) && cur_.colour(i) != prev_.colour(j)) continue;
        from_[size_t(i)] = j;
    }
}

PacMan::Places PacManMotion::places(double t, int k) const {
    PacMan::Places out{};
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    for (int i = 0; i < 8; ++i) {
        double x = cur_.native_x(i), y = cur_.native_y(i);
        const int j = from_[size_t(i)];
        if (gliding(i)) {
            x = prev_.native_x(j) + (x - prev_.native_x(j)) * a;
            y = prev_.native_y(j) + (y - prev_.native_y(j)) * a;
        }
        out[size_t(i)] = {int(std::lround(x * k)), int(std::lround(y * k))};
    }
    return out;
}

void PacManMotion::compose(const PacMan& p, double t, int k, std::vector<uint32_t>& out) {
    const size_t n = size_t(PacMan::kScreenWidth) * PacMan::kScreenHeight * size_t(k) * size_t(k);
    if (tiles_.size() != n || tiles_frame_ != p.frame_count() || tiles_k_ != k) {
        tiles_.resize(n);
        p.render_tiles_scaled(tiles_.data(), k);
        tiles_frame_ = p.frame_count();
        tiles_k_ = k;
    }
    out = tiles_;
    // The sprites as the hardware has them now (codes, colours), at the glide's places.
    if (frames_ == 0 || frame_ != p.frame_count()) {
        PacMan::Places own{};
        const auto s = p.sprites();
        for (int i = 0; i < 8; ++i) own[size_t(i)] = {s.native_x(i) * k, s.native_y(i) * k};
        p.render_sprites_scaled(out.data(), k, own);
        return;
    }
    p.render_sprites_scaled(out.data(), k, places(t, k));
}

void PacManMotion::compose_smooth(const PacMan& p, double t, int level, std::vector<uint32_t>& out) {
    const int f = smooth_factor(level);
    const int W = PacMan::kScreenWidth, H = PacMan::kScreenHeight;
    if (maze_frame_ != p.frame_count() || maze_level_ != level) {
        maze_.resize(size_t(W) * size_t(H));
        p.render_tiles_scaled(maze_.data(), 1);
        smooth(maze_.data(), W, H, level, maze_smooth_);
        maze_frame_ = p.frame_count();
        maze_level_ = level;
    }
    out = maze_smooth_;
    // Where each sprite is: the glide's place, or the game's own when nothing glides.
    PacMan::Places place{};
    if (frames_ == 0 || frame_ != p.frame_count()) {
        const auto s = p.sprites();
        for (int i = 0; i < 8; ++i) place[size_t(i)] = {s.native_x(i) * f, s.native_y(i) * f};
    } else {
        place = places(t, f);
    }
    constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte
    const int ow = W * f, oh = H * f, sw = 16 * f;
    std::vector<uint32_t>& small = sprite_, &big = sprite_smooth_;
    small.resize(256);
    for (int i = 7; i >= 0; --i) {
        p.sprite_upright(i, small.data(), kClear);
        smooth(small.data(), 16, 16, level, big);
        for (int pass = 0; pass < 2; ++pass) {
            // Native place (x, y) in 1/f pixels: the upright row is x, the column
            // the picture's width minus y minus the sprite's. Rows 16 to 272 only.
            const int row0 = place[size_t(i)][0] - (pass ? 256 * f : 0);
            const int col0 = PacMan::kNativeHeight * f - place[size_t(i)][1] - sw;
            for (int r = 0; r < sw; ++r) {
                const int y = row0 + r;
                if (y < 16 * f || y >= 272 * f || y >= oh) continue;
                uint32_t* row = out.data() + size_t(y) * size_t(ow);
                for (int c = 0; c < sw; ++c) {
                    const int x = col0 + c;
                    const uint32_t v = big[size_t(r) * size_t(sw) + size_t(c)];
                    if (v != kClear && x >= 0 && x < ow) row[x] = v;
                }
            }
        }
    }
}

} // namespace ae
