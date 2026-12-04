#include "motion.h"

#include "scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>

namespace ae {

namespace {

constexpr int kW = MotionSmoother::kW;
constexpr int kH = MotionSmoother::kH;

// Work RAM used by the game (computerarcheology.com names). Coordinates are
// those of the rotated screen: Xr goes left to right on the upright picture,
// 32 more than the picture column; Yr goes bottom to top.
constexpr uint16_t kRefAlienYr = 0x2009, kRefAlienXr = 0x200A;
constexpr uint16_t kPlayerDataMsb = 0x2067;
constexpr uint16_t kNumAliens = 0x2082;
constexpr uint16_t kAlienSprites = 0x1C00; // 6 bitmaps of 16 columns
constexpr int kXrOffset = 32;

// A game object as the game describes it: status, picture pointer, Yr, Xr, size.
struct ObjectRam {
    uint16_t status, image, yr, xr, size;
};
constexpr ObjectRam kPlayer{0x2015, 0x2018, 0x201A, 0x201B, 0x201C};
constexpr ObjectRam kPlayerShot{0x2025, 0x2027, 0x2029, 0x202A, 0x202B};
constexpr ObjectRam kAlienShots[3] = {
    {0x2035, 0x203B, 0x203D, 0x203E, 0x203F}, // rolling
    {0x2045, 0x204B, 0x204D, 0x204E, 0x204F}, // plunger
    {0x2055, 0x205B, 0x205D, 0x205E, 0x205F}, // squiggly
};
constexpr uint16_t kSaucerActive = 0x2084, kSaucerHit = 0x2085;
constexpr ObjectRam kSaucer{0, 0x2087, 0x2089, 0x208A, 0x208B};

constexpr int kSlotShots = MotionSmoother::kInvaders;
constexpr int kSlotSaucer = kSlotShots + 3;
constexpr int kSlotPlayer = kSlotSaucer + 1;
constexpr int kSlotPlayerShot = kSlotPlayer + 1;

uint16_t word(const Machine& m, uint16_t a) { return uint16_t(m.peek(a) | m.peek(uint16_t(a + 1)) << 8); }

// Pixel of the upright picture at column x, Yr row yr (bottom up).
bool lit(const uint8_t* image, int x, int yr) {
    if (x < 0 || x >= kW || yr < 0 || yr >= kH) return false;
    return image[size_t(kH - 1 - yr) * kW + size_t(x)] != 0;
}

// True when the n-column bitmap at `addr` is drawn exactly at (x, yr): every
// lit and every dark pixel of the 8-pixel high sprite matches.
bool matches(const Machine& m, const uint8_t* image, uint16_t addr, int n, int x, int yr) {
    if (x < 0 || x + n > kW || yr < 0 || yr + 8 > kH) return false;
    bool any = false;
    for (int c = 0; c < n; ++c) {
        const uint8_t b = m.peek(uint16_t(addr + c));
        any = any || b != 0;
        for (int bit = 0; bit < 8; ++bit)
            if (lit(image, x + c, yr + bit) != (((b >> bit) & 1) != 0)) return false;
    }
    return any;
}

using Found = MotionSmoother::Found;

// The sprite drawn at (x, yr), stored top row first.
Found make_found(const Machine& m, uint16_t addr, int n, int x, int yr) {
    Found f;
    f.ok = true;
    f.x = x;
    f.y = kH - 8 - yr;
    f.w = n;
    f.h = 8;
    for (int c = 0; c < n; ++c) {
        const uint8_t b = m.peek(uint16_t(addr + c));
        for (int r = 0; r < 8; ++r) f.bits[size_t(r * n + c)] = uint8_t((b >> (7 - r)) & 1);
    }
    return f;
}

// Searches the bitmaps `images` around (x, yr) with the given offsets. With
// several matches, the one closest to `near` (the last known position) wins.
Found search(const Machine& m, const uint8_t* image, std::initializer_list<uint16_t> images, int n, int x, int yr,
             std::initializer_list<int> dxs, std::initializer_list<int> dys, const int* near_x, const int* near_y) {
    Found best;
    int best_d = 1 << 30;
    for (uint16_t addr : images)
        for (int dy : dys)
            for (int dx : dxs) {
                if (!matches(m, image, addr, n, x + dx, yr + dy)) continue;
                Found f = make_found(m, addr, n, x + dx, yr + dy);
                int d = near_x ? std::abs(f.x - *near_x) + std::abs(f.y - *near_y) : std::abs(dx) + std::abs(dy);
                if (d < best_d) {
                    best = f;
                    best_d = d;
                }
            }
    return best;
}

} // namespace

MotionSmoother::Pos MotionSmoother::Track::at(double t) const {
    double a = dur <= 0.0 ? 1.0 : std::clamp((t - t0) / dur, 0.0, 1.0);
    return {fx + (tx - fx) * a, fy + (ty - fy) * a};
}

void MotionSmoother::reset() { tracks_ = {}; }

namespace {

// Minimum cost assignment of every row to a distinct column (rows <= cols),
// Hungarian algorithm. Returns the column of each row.
std::vector<int> assign(const std::vector<std::vector<double>>& cost) {
    const int n = int(cost.size()), m = n ? int(cost[0].size()) : 0;
    const double inf = 1e18;
    std::vector<double> u(size_t(n) + 1), v(size_t(m) + 1);
    std::vector<int> p(size_t(m) + 1), way(size_t(m) + 1);
    for (int i = 1; i <= n; ++i) {
        p[0] = i;
        int j0 = 0;
        std::vector<double> minv(size_t(m) + 1, inf);
        std::vector<char> used(size_t(m) + 1, 0);
        do {
            used[size_t(j0)] = 1;
            const int i0 = p[size_t(j0)];
            double delta = inf;
            int j1 = 0;
            for (int j = 1; j <= m; ++j) {
                if (used[size_t(j)]) continue;
                const double cur = cost[size_t(i0 - 1)][size_t(j - 1)] - u[size_t(i0)] - v[size_t(j)];
                if (cur < minv[size_t(j)]) {
                    minv[size_t(j)] = cur;
                    way[size_t(j)] = j0;
                }
                if (minv[size_t(j)] < delta) {
                    delta = minv[size_t(j)];
                    j1 = j;
                }
            }
            for (int j = 0; j <= m; ++j) {
                if (used[size_t(j)]) {
                    u[size_t(p[size_t(j)])] += delta;
                    v[size_t(j)] -= delta;
                } else {
                    minv[size_t(j)] -= delta;
                }
            }
            j0 = j1;
        } while (p[size_t(j0)] != 0);
        do {
            const int j1 = way[size_t(j0)];
            p[size_t(j0)] = p[size_t(j1)];
            j0 = j1;
        } while (j0);
    }
    std::vector<int> col(size_t(n), -1);
    for (int j = 1; j <= m; ++j)
        if (p[size_t(j)]) col[size_t(p[size_t(j)] - 1)] = j - 1;
    return col;
}

} // namespace

// Every lit pixel of the old pose travels to a lit pixel of the new one, the
// shortest trips overall. When one pose has more pixels, its extra pixels
// split from (or merge into) the nearest pixel of the other.
const std::vector<MotionSmoother::Trip>& MotionSmoother::trips(const Track& t) {
    const size_t n = size_t(t.w) * size_t(t.h);
    std::string key(reinterpret_cast<const char*>(t.from_bits.data()), n);
    key.append(reinterpret_cast<const char*>(t.bits.data()), n);
    key.push_back(char(t.w));
    auto it = trips_.find(key);
    if (it != trips_.end()) return it->second;

    struct P {
        int x, y;
    };
    std::vector<P> a, b;
    for (int r = 0; r < t.h; ++r)
        for (int c = 0; c < t.w; ++c) {
            if (t.from_bits[size_t(r * t.w + c)]) a.push_back({c, r});
            if (t.bits[size_t(r * t.w + c)]) b.push_back({c, r});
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
        const std::vector<int> col = assign(cost);
        std::vector<char> taken(cols.size(), 0);
        auto add = [&](P r, P c) {
            const P from = flip ? c : r, to = flip ? r : c;
            out.push_back({int8_t(from.x), int8_t(from.y), int8_t(to.x), int8_t(to.y)});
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

int MotionSmoother::found() const {
    int n = 0;
    for (const Track& t : tracks_) n += t.seen ? 1 : 0;
    return n;
}

int MotionSmoother::canvas_factor(int smooth_level) {
    const int ks = smooth_factor(smooth_level);
    return ks * std::max(1, 4 / ks);
}

void MotionSmoother::track(int slot, const Found& f, uint64_t frame, int first_interval, int min_interval,
                           int max_interval) {
    Track& t = tracks_[size_t(slot)];
    if (!f.ok) {
        t.seen = false;
        return;
    }
    const bool continuing = t.seen && t.frame + 1 == frame && t.w == f.w;
    const int jump = std::max(std::abs(f.x - t.x), std::abs(f.y - t.y));
    if (!continuing || jump > 9) {
        // New, or back after a gap, or a jump no glide should smooth: show it where it is.
        t.fx = t.tx = f.x;
        t.fy = t.ty = f.y;
        t.t0 = double(frame);
        t.dur = 1;
        t.last_move = 0;
    } else if (jump > 0) {
        // It moved: glide from where it is shown now to its new place, over
        // the time it took for this step (the game keeps a steady rhythm), so
        // that it arrives just as the next step comes.
        const Pos now = t.at(double(frame) - 1.0);
        int interval = t.last_move ? int(frame - t.last_move) : first_interval;
        if (interval > max_interval) interval = first_interval;
        t.fx = now.x;
        t.fy = now.y;
        t.tx = f.x;
        t.ty = f.y;
        t.t0 = double(frame) - 1.0;
        t.dur = double(std::clamp(interval, min_interval, max_interval));
        // The invaders' step down at the edges is 8 pixels: keep it short, so
        // that they never lag far above where the game has them.
        if (f.y != t.y) t.dur = std::min(t.dur, 8.0);
        t.last_move = frame;
    }
    // Pose change of an invader: morph over the same time as the glide.
    if (continuing && jump <= 9 && slot < kInvaders && f.w == t.w && f.h == t.h && f.bits != t.bits) {
        t.morphing = true;
        t.from_bits = t.bits;
        t.m0 = double(frame) - 1.0;
        int interval = t.last_move && jump == 0 ? int(frame - t.last_move) : int(t.dur);
        t.mdur = double(std::clamp(interval, min_interval, max_interval));
        if (jump > 0) {
            t.m0 = t.t0;
            t.mdur = t.dur;
        }
    } else if (!continuing || jump > 9) {
        t.morphing = false;
    }
    t.seen = true;
    t.frame = frame;
    t.x = f.x;
    t.y = f.y;
    t.w = f.w;
    t.h = f.h;
    t.bits = f.bits;
}

void MotionSmoother::update(const Machine& m, const uint8_t* image) {
    const uint64_t frame = m.frame_count();
    auto near = [&](int slot, const int*& nx, const int*& ny) {
        const Track& t = tracks_[size_t(slot)];
        nx = t.seen ? &t.x : nullptr;
        ny = t.seen ? &t.y : nullptr;
    };

    // Invaders: an 11 x 5 grid, 16 pixels apart, from the reference invader.
    // One invader moves per frame, so the picture holds some at the old place
    // and some at the new one: search both, and a step down at the edges.
    const uint8_t page = m.peek(kPlayerDataMsb);
    const int aliens = std::max(1, int(m.peek(kNumAliens)));
    const bool rack = page == 0x21 || page == 0x22;
    const int ref_x = int(m.peek(kRefAlienXr)) - kXrOffset, ref_y = m.peek(kRefAlienYr);
    for (int i = 0; i < kInvaders; ++i) {
        Found f;
        if (rack && m.peek(uint16_t(page << 8 | i)) != 0) {
            const int row = i / 11, col = i % 11;
            const uint16_t a = uint16_t(kAlienSprites + 16 * (row < 2 ? 0 : row < 4 ? 1 : 2));
            const int* nx;
            const int* ny;
            near(i, nx, ny);
            f = search(m, image, {a, uint16_t(a + 48)}, 16, ref_x + col * 16, ref_y + row * 16,
                       {0, -2, 2, -1, 1, -3, 3}, {0, 8, -8}, nx, ny);
        }
        track(i, f, frame, aliens, 1, 64);
    }

    // Invader shots: they fall 4 pixels every third frame. The picture may
    // still show the previous step and the previous animation picture.
    for (int s = 0; s < 3; ++s) {
        const ObjectRam& o = kAlienShots[s];
        Found f;
        if (m.peek(o.status) == 0x80 && m.peek(o.size) == 3) {
            const uint16_t img = word(m, o.image);
            f = search(m, image,
                       {img, uint16_t(img - 3), uint16_t(img + 3), uint16_t(img - 6), uint16_t(img + 6),
                        uint16_t(img - 9), uint16_t(img + 9)},
                       3, int(m.peek(o.xr)) - kXrOffset, m.peek(o.yr), {0}, {0, 4}, nullptr, nullptr);
        }
        track(kSlotShots + s, f, frame, 3, 3, 3);
    }

    // Saucer: 2 pixels every third frame.
    {
        Found f;
        const int n = m.peek(kSaucer.size);
        if (m.peek(kSaucerActive) && !m.peek(kSaucerHit) && n > 0 && n <= kMaxW) {
            const int* nx;
            const int* ny;
            near(kSlotSaucer, nx, ny);
            f = search(m, image, {word(m, kSaucer.image)}, n, int(m.peek(kSaucer.xr)) - kXrOffset,
                       m.peek(kSaucer.yr), {0, -2, 2, -1, 1, -3, 3}, {0}, nx, ny);
        }
        track(kSlotSaucer, f, frame, 3, 3, 3);
    }

    // Player and player shot already move every frame: tracked so that they
    // can be placed between two frames when the display is faster than the game.
    {
        Found f;
        const int n = m.peek(kPlayer.size);
        if (m.peek(kPlayer.status) == 0xFF && n > 0 && n <= kMaxW)
            f = search(m, image, {word(m, kPlayer.image)}, n, int(m.peek(kPlayer.xr)) - kXrOffset,
                       m.peek(kPlayer.yr), {0, -1, 1, -2, 2}, {0}, nullptr, nullptr);
        track(kSlotPlayer, f, frame, 1, 1, 1);
    }
    {
        Found f;
        if (m.peek(kPlayerShot.status) == 2 && m.peek(kPlayerShot.size) == 1)
            f = search(m, image, {word(m, kPlayerShot.image)}, 1, int(m.peek(kPlayerShot.xr)) - kXrOffset,
                       m.peek(kPlayerShot.yr), {0}, {-4, 0}, nullptr, nullptr);
        track(kSlotPlayerShot, f, frame, 1, 1, 1);
    }
}

void MotionSmoother::compose(const uint8_t* image, double t, int smooth_level, std::vector<uint8_t>& out) {
    const int ks = smooth_factor(smooth_level);
    const int mul = std::max(1, 4 / ks);
    const int K = ks * mul;

    // The still picture: every tracked sprite taken out.
    background_.assign(image, image + size_t(kW) * kH);
    for (const Track& tr : tracks_) {
        if (!tr.seen) continue;
        for (int r = 0; r < tr.h; ++r)
            for (int c = 0; c < tr.w; ++c)
                if (tr.bits[size_t(r * tr.w + c)]) background_[size_t(tr.y + r) * kW + size_t(tr.x + c)] = 0;
    }
    const uint8_t* bg = background_.data();
    if (ks > 1) {
        smooth(bg, kW, kH, smooth_level, smoothed_);
        bg = smoothed_.data();
    }
    const int bw = kW * ks, bh = kH * ks, ow = kW * K, oh = kH * K;
    out.resize(size_t(ow) * size_t(oh));
    for (int y = 0; y < bh; ++y) {
        const uint8_t* in = bg + size_t(y) * size_t(bw);
        uint8_t* row = out.data() + size_t(y * mul) * size_t(ow);
        if (mul == 1) {
            std::copy(in, in + bw, row);
        } else {
            for (int x = 0; x < bw; ++x) std::fill_n(row + x * mul, mul, in[x]);
            for (int j = 1; j < mul; ++j) std::copy(row, row + ow, row + size_t(j) * size_t(ow));
        }
    }

    // The sprites, at their gliding position, rounded to the fine grid.
    for (const Track& tr : tracks_) {
        if (!tr.seen) continue;
        // In-between pose of an invader: each pixel part of the way along its
        // trip, kept on the game's pixel grid so that the pose stays clean
        // pixel art; the whole sprite still glides on the fine grid.
        const uint8_t* bits = tr.bits.data();
        if (morph_ && tr.morphing && tr.mdur > 0.0 && t < tr.m0 + tr.mdur) {
            const double a = std::clamp((t - tr.m0) / tr.mdur, 0.0, 1.0);
            mid_.fill(0);
            for (const Trip& tp : trips(tr)) {
                const int x = int(std::lround(tp.fx + (tp.tx - tp.fx) * a));
                const int y = int(std::lround(tp.fy + (tp.ty - tp.fy) * a));
                mid_[size_t(y * tr.w + x)] = 1;
            }
            bits = mid_.data();
        }
        // One blank pixel around the sprite, so that smoothing rounds its edges
        // as it would in the full picture.
        const int pw = tr.w + 2, ph = tr.h + 2;
        sprite_.assign(size_t(pw) * size_t(ph), 0);
        for (int r = 0; r < tr.h; ++r)
            for (int c = 0; c < tr.w; ++c) sprite_[size_t((r + 1) * pw + c + 1)] = bits[size_t(r * tr.w + c)];
        const uint8_t* sp = sprite_.data();
        if (ks > 1) {
            smooth(sp, pw, ph, smooth_level, sprite_smoothed_);
            sp = sprite_smoothed_.data();
        }
        const Pos p = tr.at(t);
        const int ox = int(std::lround((p.x - 1.0) * K)), oy = int(std::lround((p.y - 1.0) * K));
        const int sw = pw * ks, sh = ph * ks;
        for (int sy = 0; sy < sh; ++sy)
            for (int sx = 0; sx < sw; ++sx) {
                if (!sp[size_t(sy) * size_t(sw) + size_t(sx)]) continue;
                for (int j = 0; j < mul; ++j) {
                    const int y = oy + sy * mul + j;
                    if (y < 0 || y >= oh) continue;
                    uint8_t* row = out.data() + size_t(y) * size_t(ow);
                    for (int i = 0; i < mul; ++i) {
                        const int x = ox + sx * mul + i;
                        if (x >= 0 && x < ow) row[x] = 1;
                    }
                }
            }
    }
}

} // namespace ae
