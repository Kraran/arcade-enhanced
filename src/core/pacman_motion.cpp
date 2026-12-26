#include "core/pacman_motion.h"

#include "core/motion.h"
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

void PacManMotion::update_pose(const PacMan& p, uint64_t f) {
    // Pac-Man's slot (the game swaps it with the red ghost's while an energizer lasts).
    int slot = 5;
    for (int i = 0; i < 8; ++i)
        if (character(cur_, i) == 5) slot = i;
    std::array<uint32_t, 256> img{};
    p.sprite_upright(slot, img.data(), kClear);
    const int code = cur_.code(slot);
    auto dying = [](int c) { return c >= PacMan::kDeathFirstCode && c <= PacMan::kDeathLastCode; };
    if (code != pac_code_) {
        // The game shows the next picture of the death (its state at 4DA5 is not
        // 0 then): morph from the last one, over the time it was shown.
        if (pac_code_ >= 0 && dying(code) && dying(pac_code_) && p.peek(PacMan::kDeath) != 0) {
            // The first dying picture stays longer (the game pauses first):
            // its successors are shown for 15 frames, the rhythm then kept.
            const int shown = dying_step_ ? int(f - pac_changed_) : 15;
            dying_step_ = true;
            morph_.active = true;
            morph_.slot = slot;
            morph_.from = pac_img_;
            morph_.to = img;
            morph_.m0 = double(f) - 1.0;
            morph_.dur = double(std::clamp(shown, 4, 30));
        } else {
            morph_.active = false;
            dying_step_ = false;
        }
        pac_changed_ = f;
    } else if (morph_.active) {
        morph_.slot = slot;
        if (!dying(code) || p.peek(PacMan::kDeath) == 0) morph_.active = false;
    }
    pac_code_ = code;
    pac_img_ = img;
}

// Every lit pixel of the old picture travels to a lit pixel of the new one,
// the shortest trips overall; when one has more pixels, its extra pixels
// split from (or merge into) the nearest of the other (as Space Invaders' poses).
const std::vector<PacManMotion::Trip>& PacManMotion::trips(const std::array<uint32_t, 256>& from,
                                                          const std::array<uint32_t, 256>& to) {
    std::string key(256 * 2, '\0');
    for (size_t i = 0; i < 256; ++i) {
        key[i] = from[i] != kClear ? 1 : 0;
        key[256 + i] = to[i] != kClear ? 1 : 0;
    }
    auto it = trips_.find(key);
    if (it != trips_.end()) return it->second;
    struct P {
        int x, y;
    };
    std::vector<P> a, b;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            if (from[size_t(r * 16 + c)] != kClear) a.push_back({c, r});
            if (to[size_t(r * 16 + c)] != kClear) b.push_back({c, r});
        }
    std::vector<Trip> out;
    if (!a.empty() && !b.empty()) {
        const bool flip = a.size() > b.size(); // rows must be the smaller set
        const std::vector<P>& rows = flip ? b : a;
        const std::vector<P>& cols = flip ? a : b;
        auto d2 = [](P p, P q) { return double((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y)); };
        std::vector<std::vector<double>> cost(rows.size(), std::vector<double>(cols.size()));
        for (size_t i = 0; i < rows.size(); ++i)
            for (size_t j = 0; j < cols.size(); ++j) cost[i][j] = d2(rows[i], cols[j]);
        const std::vector<int> col = min_cost_assignment(cost);
        std::vector<char> taken(cols.size(), 0);
        auto add = [&](P r, P c) {
            const P s = flip ? c : r, d = flip ? r : c;
            out.push_back({int8_t(s.x), int8_t(s.y), int8_t(d.x), int8_t(d.y)});
        };
        for (size_t i = 0; i < rows.size(); ++i) {
            taken[size_t(col[i])] = 1;
            add(rows[i], cols[size_t(col[i])]);
        }
        for (size_t j = 0; j < cols.size(); ++j) {
            if (taken[j]) continue;
            size_t best = 0;
            for (size_t i = 1; i < rows.size(); ++i)
                if (d2(rows[i], cols[j]) < d2(rows[best], cols[j])) best = i;
            add(rows[best], cols[j]);
        }
    }
    return trips_.emplace(std::move(key), std::move(out)).first->second;
}

int PacManMotion::pose(double t, uint32_t* out, uint32_t clear) {
    if (!posing(t)) return -1;
    const double a = std::clamp((t - morph_.m0) / morph_.dur, 0.0, 1.0);
    std::fill(out, out + 256, clear);
    const auto& tr = trips(morph_.from, morph_.to);
    if (tr.empty()) { // one of the two pictures is empty: show the new one
        for (size_t i = 0; i < 256; ++i) out[i] = morph_.to[i] == kClear ? clear : morph_.to[i];
        return morph_.slot;
    }
    for (const Trip& tp : tr) {
        const int x = int(std::lround(tp.fx + (tp.tx - tp.fx) * a));
        const int y = int(std::lround(tp.fy + (tp.ty - tp.fy) * a));
        out[size_t(y * 16 + x)] = morph_.to[size_t(tp.ty * 16 + tp.tx)]; // the new picture's colour
    }
    return morph_.slot;
}

void PacManMotion::update(const PacMan& p) {
    const uint64_t f = p.frame_count();
    if (frames_ > 0 && f != frame_ + 1) { // not the next frame: a state, a rewind
        frames_ = 0;
        morph_.active = false;
        pac_code_ = -1;
        dying_step_ = false;
        poses_.reset();
    }
    prev_ = cur_;
    cur_ = p.sprites();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
    from_.fill(-1);
    update_pose(p, f);
    std::array<int, 8> shows{};
    std::array<bool, 8> goes_on{};
    for (int i = 0; i < 8; ++i) shows[size_t(i)] = character(cur_, i);
    if (frames_ < 2) {
        poses_.update(p, cur_, shows, goes_on);
        return;
    }
    for (int i = 0; i < 8; ++i) {
        const int who = shows[size_t(i)];
        int j = 0;
        while (j < 8 && character(prev_, j) != who) ++j;
        const int dx = cur_.native_x(i) - prev_.native_x(j), dy = cur_.native_y(i) - prev_.native_y(j);
        // The tunnel too: the same character goes on, on the other side.
        goes_on[size_t(i)] = std::abs(dy) <= kMaxStep && (std::abs(dx) <= kMaxStep || std::abs(dx) >= 256 - kMaxStep);
        // Farther than a character goes in a frame: the tunnel (256 pixels),
        // a new life or level, a slot given to something else. Shown where it is.
        if (std::abs(dx) > kMaxStep || std::abs(dy) > kMaxStep) continue;
        // Its picture and its colour both changed: another thing in the same slot.
        if (cur_.code(i) != prev_.code(j) && cur_.colour(i) != prev_.colour(j)) continue;
        from_[size_t(i)] = j;
    }
    poses_.update(p, cur_, shows, goes_on);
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

void PacManMotion::compose(const PacMan& p, double t, int k, std::vector<uint32_t>& out, bool poses) {
    const size_t n = size_t(PacMan::kScreenWidth) * PacMan::kScreenHeight * size_t(k) * size_t(k);
    if (tiles_.size() != n || tiles_frame_ != p.frame_count() || tiles_k_ != k || tiles_lang_ != p.text_language()) {
        tiles_.resize(n);
        p.render_tiles_scaled(tiles_.data(), k);
        tiles_frame_ = p.frame_count();
        tiles_k_ = k;
        tiles_lang_ = p.text_language();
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
    if (poses && k > 1) {
        poses_.draw_energizers(p, t, k, out);
        PacMan::Pictures pictures{};
        for (int i = 0; i < 8; ++i) pictures[size_t(i)] = poses_.picture(p, i, t, k);
        p.render_sprites_scaled(out.data(), k, places(t, k), -1, nullptr, kClear, &pictures);
        return;
    }
    const int slot = poses ? pose(t, pose_img_.data(), kClear) : -1;
    p.render_sprites_scaled(out.data(), k, places(t, k), slot, slot >= 0 ? pose_img_.data() : nullptr, kClear);
}

void PacManMotion::compose_smooth(const PacMan& p, double t, int level, std::vector<uint32_t>& out, bool poses) {
    const int f = smooth_factor(level);
    const int W = PacMan::kScreenWidth, H = PacMan::kScreenHeight;
    if (maze_frame_ != p.frame_count() || maze_level_ != level || maze_lang_ != p.text_language()) {
        maze_.resize(size_t(W) * size_t(H));
        p.render_tiles_scaled(maze_.data(), 1);
        smooth(maze_.data(), W, H, level, maze_smooth_);
        maze_frame_ = p.frame_count();
        maze_level_ = level;
        maze_lang_ = p.text_language();
    }
    out = maze_smooth_;
    // Where each sprite is: the glide's place, or the game's own when nothing glides.
    PacMan::Places place{};
    const bool current = !(frames_ == 0 || frame_ != p.frame_count());
    const int pose_slot = poses && current ? pose(t, pose_img_.data(), kClear) : -1;
    if (!current) {
        const auto s = p.sprites();
        for (int i = 0; i < 8; ++i) place[size_t(i)] = {s.native_x(i) * f, s.native_y(i) * f};
    } else {
        place = places(t, f);
    }
    const int ow = W * f, oh = H * f, sw = 16 * f;
    std::vector<uint32_t>& small = sprite_, &big = sprite_smooth_;
    small.resize(256);
    for (int i = 7; i >= 0; --i) {
        if (i == pose_slot) std::copy(pose_img_.begin(), pose_img_.end(), small.begin());
        else p.sprite_upright(i, small.data(), kClear);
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
