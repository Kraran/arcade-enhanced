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
constexpr double kGroundY = 239.0; // the ground line on the upright picture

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
// With `lit_only`, only the lit pixels must match: for a blast drawn over
// something else (the ground line), whose position the game gives anyway.
bool matches(const Machine& m, const uint8_t* image, uint16_t addr, int n, int x, int yr, bool lit_only = false) {
    if (x < 0 || x + n > kW || yr < 0 || yr + 8 > kH) return false;
    bool any = false;
    for (int c = 0; c < n; ++c) {
        const uint8_t b = m.peek(uint16_t(addr + c));
        any = any || b != 0;
        for (int bit = 0; bit < 8; ++bit) {
            const bool want = ((b >> bit) & 1) != 0;
            if (lit_only && !want) continue;
            if (lit(image, x + c, yr + bit) != want) return false;
        }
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
             std::initializer_list<int> dxs, std::initializer_list<int> dys, const int* near_x, const int* near_y,
             bool lit_only = false) {
    Found best;
    int best_d = 1 << 30;
    for (uint16_t addr : images)
        for (int dy : dys)
            for (int dx : dxs) {
                if (!matches(m, image, addr, n, x + dx, yr + dy, lit_only)) continue;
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

void MotionSmoother::reset() {
    tracks_ = {};
    bursts_list_ = {};
    lit_age_.clear();
    debris_.clear();
}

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

std::vector<int> min_cost_assignment(const std::vector<std::vector<double>>& cost) { return assign(cost); }

// Every lit pixel of the old pose travels to a lit pixel of the new one, the
// shortest trips overall. When one pose has more pixels, its extra pixels
// split from (or merge into) the nearest pixel of the other.
const std::vector<MotionSmoother::Trip>& MotionSmoother::trips(const uint8_t* from, const uint8_t* to, int w, int h) {
    const size_t n = size_t(w) * size_t(h);
    std::string key(reinterpret_cast<const char*>(from), n);
    key.append(reinterpret_cast<const char*>(to), n);
    key.push_back(char(w));
    auto it = trips_.find(key);
    if (it != trips_.end()) return it->second;

    struct P {
        int x, y;
    };
    std::vector<P> a, b;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            if (from[size_t(r * w + c)]) a.push_back({c, r});
            if (to[size_t(r * w + c)]) b.push_back({c, r});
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
        if (t.seen) {
            t.lost_frame = frame;
            t.lost_pos = t.at(double(frame) - 1.0);
        }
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
        // An invader shot keeps falling at its steady speed: when it comes
        // back after a frame or two out of sight, it glides on from where it
        // was shown; a new one starts gliding from one step higher, as if it
        // had already been falling, instead of standing still at first.
        if (slot >= kSlotShots && slot < kSlotShots + 3 && !t.seen) {
            const bool back = t.lost_frame && frame - t.lost_frame <= 3 && std::fabs(t.lost_pos.x - f.x) < 0.5 &&
                              f.y - t.lost_pos.y > 0.0 && f.y - t.lost_pos.y <= 12.0;
            t.fy = back ? t.lost_pos.y : double(f.y - 4);
            t.t0 = double(frame) - 1.0;
            t.dur = double(min_interval);
            t.last_move = frame;
        }
    } else if (jump > 0) {
        // It moved: glide from where it is shown now to its new place, over
        // the time it took for this step (the game keeps a steady rhythm), so
        // that it arrives just as the next step comes.
        const Pos now = t.at(double(frame) - 1.0);
        int interval = t.last_move ? int(frame - t.last_move) : first_interval;
        if (interval > max_interval) interval = first_interval;
        double dur = double(std::clamp(interval, min_interval, max_interval));
        // An invader still on its way (the slow first step after the pause
        // while one explodes, or a step that came early): change speed
        // gradually instead of lurching to catch up. At most twice the speed
        // it had, aiming for the game's pace plus a third of its lag per step.
        // With few invaders left, the steps come fast and a lurch shows.
        const double t_now = double(frame) - 1.0;
        if (slot < kInvaders && t_now < t.t0 + t.dur - 1e-6 && t.dur > 0.0) {
            const double step = std::hypot(double(f.x - t.x), double(f.y - t.y));
            const double dist = std::hypot(f.x - now.x, f.y - now.y);
            const double prev_speed = std::hypot(t.tx - t.fx, t.ty - t.fy) / t.dur;
            const double pace = double(std::max(1, first_interval));
            const double want = step / pace + std::max(0.0, dist - step) / (3.0 * pace);
            const double speed = std::min(want, 2.0 * prev_speed);
            if (speed > 1e-9) dur = std::clamp(dist / speed, 0.5 * pace, double(max_interval));
        }
        t.fx = now.x;
        t.fy = now.y;
        t.tx = f.x;
        t.ty = f.y;
        t.t0 = double(frame) - 1.0;
        t.dur = dur;
        // The invaders' step down at the edges is 8 pixels: keep it short, so
        // that they never lag far above where the game has them.
        if (f.y != t.y) t.dur = std::min(t.dur, 8.0);
        t.last_move = frame;
    }
    // Pose change of an invader or an invader shot: morph over the same time as the glide.
    const bool posed = slot < kInvaders || (slot >= kSlotShots && slot < kSlotShots + 3);
    if (continuing && jump <= 9 && posed && f.w == t.w && f.h == t.h && f.bits != t.bits) {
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
    // The reference invader is the bottom-left one, even when it is dead: once
    // the left columns (or the bottom rows) are shot down, the rack can go so
    // far that its place falls off the screen and wraps round, the game's
    // coordinates being bytes. Each invader's place wraps the same way.
    const int ref_xr = m.peek(kRefAlienXr), ref_yr = m.peek(kRefAlienYr);
    for (int i = 0; i < kInvaders; ++i) {
        Found f;
        if (rack && m.peek(uint16_t(page << 8 | i)) != 0) {
            const int row = i / 11, col = i % 11;
            const uint16_t a = uint16_t(kAlienSprites + 16 * (row < 2 ? 0 : row < 4 ? 1 : 2));
            const int* nx;
            const int* ny;
            near(i, nx, ny);
            const int x = ((ref_xr + col * 16) & 0xFF) - kXrOffset, yr = (ref_yr + row * 16) & 0xFF;
            f = search(m, image, {a, uint16_t(a + 48)}, 16, x, yr,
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

    update_bursts(m, image, frame);
    update_shields(image, frame);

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

// ------------------------------------------------------------ explosions

namespace {
constexpr uint16_t kExpAlien = 0x2062, kExpAlienYr = 0x2064, kExpAlienXr = 0x2065, kExpAlienSize = 0x2066;
// Pictures in the program ROM: the player's two explosion pictures, and the
// saucer's explosion (the score shown afterwards is printed, not a sprite).
constexpr uint16_t kPlayerBlowup1 = 0x1C70, kPlayerBlowup2 = 0x1C80, kSaucerBlowup = 0x1D7C;
// Shots blowing up: the player's (status 3, 16 frames), an invader's (status
// 0x81, about 9 frames), each with its own picture.
constexpr uint16_t kPlayerShotBlowup = 0x1C91, kAlienShotBlowup = 0x1CDC;

// How each kind of explosion is animated.
struct BurstStyle {
    double morph;      // frames for the sprite to turn into the explosion
    double debris;     // frames for the debris to fly apart and fade
    double spread;     // how far the debris fly
    double fall;       // how far they fall, in game pixels
    int lost_window;   // the exploding sprite vanished at most this many frames before
    bool sparks;       // sparks fly up while the game shows the explosion
    bool score;        // the score that follows dissolves in
};
constexpr BurstStyle kStyles[MotionSmoother::kBurstKinds] = {
    {6.0, 32.0, 1.3, 3.0, 2, false, false}, // invader
    {4.0, 44.0, 1.7, 5.0, 6, true, false},  // player
    {6.0, 40.0, 1.8, 4.0, 2, false, true},  // saucer
    {3.0, 18.0, 1.4, 1.0, 2, false, false}, // player shot
    {3.0, 18.0, 1.4, 1.5, 2, false, false}, // invader shots
    {3.0, 18.0, 1.4, 1.5, 2, false, false},
    {3.0, 18.0, 1.4, 1.5, 2, false, false},
};
constexpr double kSparkLife = 18.0, kSparkEvery = 2.0, kScoreIn = 14.0;

// A repeatable number in [0, 1) for pixel k of explosion `seed`.
double noise(uint64_t seed, int k, int salt) {
    uint64_t h = seed * 0x9E3779B97F4A7C15ull ^ uint64_t(k) * 0xBF58476D1CE4E5B9ull ^ uint64_t(salt) * 0x94D049BB133111EBull;
    h ^= h >> 31;
    h *= 0xD6E8FEB86659FD93ull;
    h ^= h >> 32;
    return double(h & 0xFFFFFF) / double(0x1000000);
}
} // namespace

// ------------------------------------------------------------ shields

namespace {
// The shields' rows on the upright picture, and how long a pixel must have
// stayed lit to count as part of a shield rather than a sprite passing by.
constexpr int kShieldTop = 176, kShieldBottom = 216, kShieldAge = 20;
constexpr double kDebrisLife = 26.0;
constexpr size_t kMaxDebris = 800;
} // namespace

void MotionSmoother::update_shields(const uint8_t* image, uint64_t frame) {
    lit_age_.resize(size_t(kW) * size_t(kShieldBottom - kShieldTop), 0);
    // Pieces gone out.
    debris_.erase(std::remove_if(debris_.begin(), debris_.end(),
                                 [&](const Debris& d) { return double(frame - d.born) > kDebrisLife + 2.0; }),
                  debris_.end());
    for (int y = kShieldTop; y < kShieldBottom; ++y)
        for (int x = 0; x < kW; ++x) {
            uint8_t& age = lit_age_[size_t(y - kShieldTop) * kW + size_t(x)];
            if (image[size_t(y) * kW + size_t(x)]) {
                if (age < 255) ++age;
                continue;
            }
            const bool knocked_off = age >= kShieldAge;
            age = 0;
            if (!knocked_off || debris_.size() >= kMaxDebris) continue;
            // Not an invader that just stepped away.
            bool invader = false;
            for (int i = 0; i < kInvaders && !invader; ++i) {
                const Track& tr = tracks_[size_t(i)];
                if (!tr.seen && (tr.lost_frame == 0 || frame - tr.lost_frame > 2)) continue;
                invader = x >= tr.x - 3 && x < tr.x + tr.w + 3 && y >= tr.y - 9 && y < tr.y + tr.h + 9;
            }
            if (!invader)
                debris_.push_back({float(x), float(y), frame, uint32_t(frame * 7919u + uint64_t(y) * 263u + uint64_t(x))});
        }
}

// Each piece knocked off a shield pops out a little, falls and goes out.
void MotionSmoother::draw_shield_debris(double t, int K, std::vector<uint8_t>& out) {
    for (const Debris& d : debris_) {
        const double f = t - (double(d.born) - 1.0);
        const double life = kDebrisLife * (0.5 + 0.5 * noise(d.seed, 0, 11));
        if (f < 0.0 || f >= life) continue;
        const double vx = (noise(d.seed, 0, 12) - 0.5) * 0.5;
        const double vy = -(0.1 + 0.35 * noise(d.seed, 0, 13));
        dot(d.x + vx * f, std::min(kGroundY - 1.0, d.y + vy * f + 0.035 * f * f), K, out);
    }
}

void MotionSmoother::update_bursts(const Machine& m, const uint8_t* image, uint64_t frame) {
    {
        Found f;
        const int n = m.peek(kExpAlienSize);
        if (n > 0 && n <= kMaxW)
            f = search(m, image, {word(m, kExpAlien)}, n, int(m.peek(kExpAlienXr)) - kXrOffset, m.peek(kExpAlienYr),
                       {0, -1, 1, -2, 2}, {0}, nullptr, nullptr);
        update_burst(kBurstInvader, f, frame, 0, kInvaders);
    }
    {
        // The player's cannon blowing up: two pictures, swapped every 5 frames.
        Found f;
        const uint16_t img = word(m, kPlayer.image);
        if (m.peek(kPlayer.status) != 0xFF && m.peek(kPlayer.size) == 16 &&
            (img == kPlayerBlowup1 || img == kPlayerBlowup2))
            f = search(m, image, {img, img == kPlayerBlowup1 ? kPlayerBlowup2 : kPlayerBlowup1}, 16,
                       int(m.peek(kPlayer.xr)) - kXrOffset, m.peek(kPlayer.yr), {0, -1, 1}, {0}, nullptr, nullptr);
        update_burst(kBurstPlayer, f, frame, kSlotPlayer, kSlotPlayer + 1);
    }
    {
        Found f;
        if (m.peek(kSaucerHit) && word(m, kSaucer.image) == kSaucerBlowup && m.peek(kSaucer.size) == 24)
            f = search(m, image, {kSaucerBlowup}, 24, int(m.peek(kSaucer.xr)) - kXrOffset, m.peek(kSaucer.yr),
                       {0, -1, 1, -2, 2}, {0}, nullptr, nullptr);
        update_burst(kBurstSaucer, f, frame, kSlotSaucer, kSlotSaucer + 1);
    }
    {
        Found f;
        if (m.peek(kPlayerShot.status) == 3 && word(m, kPlayerShot.image) == kPlayerShotBlowup &&
            m.peek(kPlayerShot.size) == 8)
            f = search(m, image, {kPlayerShotBlowup}, 8, int(m.peek(kPlayerShot.xr)) - kXrOffset,
                       m.peek(kPlayerShot.yr), {0}, {0}, nullptr, nullptr, true);
        update_burst(kBurstPlayerShot, f, frame, kSlotPlayerShot, kSlotPlayerShot + 1);
    }
    for (int s = 0; s < 3; ++s) {
        const ObjectRam& o = kAlienShots[s];
        Found f;
        if (m.peek(o.status) == 0x81 && word(m, o.image) == kAlienShotBlowup && m.peek(o.size) == 6)
            f = search(m, image, {kAlienShotBlowup}, 6, int(m.peek(o.xr)) - kXrOffset, m.peek(o.yr), {0}, {0},
                       nullptr, nullptr, true);
        update_burst(kBurstShot0 + s, f, frame, kSlotShots + s, kSlotShots + s + 1);
    }
}

void MotionSmoother::update_burst(int kind, const Found& f, uint64_t frame, int from_slot, int to_slot) {
    const BurstStyle& st = kStyles[kind];
    Burst& b = bursts_list_[size_t(kind)];
    if (f.ok) {
        const bool same = b.active && b.in_game && f.x == b.x && f.y == b.y && f.w == b.w && b.last + 1 == frame;
        if (!same) {
            b = Burst{};
            b.active = true;
            b.start = frame;
            b.x = f.x;
            b.y = f.y;
            b.w = f.w;
            b.h = f.h;
            b.bits = b.first_bits = f.bits;
            // The sprite that blew up: it vanished just now, where the explosion is.
            double best = 5.0;
            for (int i = from_slot; i < to_slot; ++i) {
                const Track& tr = tracks_[size_t(i)];
                if (tr.seen || tr.lost_frame == 0 || frame - tr.lost_frame > uint64_t(st.lost_window)) continue;
                if (tr.w == f.w && tr.h == f.h) {
                    const double d = std::max(std::fabs(tr.lost_pos.x - f.x), std::fabs(tr.lost_pos.y - f.y));
                    if (d < best) {
                        best = d;
                        b.has_from = true;
                        b.from_bits = tr.bits;
                        b.from = tr.lost_pos;
                    }
                    continue;
                }
                // A shot turning into its blast: put the shot where it was
                // shown inside the blast's box, and grow it from there.
                const int ox = int(std::lround(tr.lost_pos.x)) - f.x, oy = int(std::lround(tr.lost_pos.y)) - f.y;
                if (std::abs(ox) > f.w || std::abs(oy) > 10) continue;
                std::array<uint8_t, kMaxW * kMaxH> in{};
                bool any = false;
                for (int r = 0; r < tr.h; ++r)
                    for (int c = 0; c < tr.w; ++c) {
                        const int x = c + ox, y = r + oy;
                        if (!tr.bits[size_t(r * tr.w + c)] || x < 0 || y < 0 || x >= f.w || y >= f.h) continue;
                        in[size_t(y * f.w + x)] = 1;
                        any = true;
                    }
                if (any && best > 0.0) {
                    best = 0.0;
                    b.has_from = true;
                    b.from_bits = in;
                    b.from = {double(f.x), double(f.y)};
                }
            }
        } else if (f.bits != b.bits) {
            // The game swaps pictures (the player's explosion): morph from one
            // to the other over the time between swaps.
            b.prev_bits = b.bits;
            b.bits = f.bits;
            b.change_dur = std::clamp(b.changed ? double(frame - b.changed) : 5.0, 2.0, 8.0);
            b.changed = frame;
        }
        b.in_game = true;
        b.last = frame;
    } else if (b.active && b.in_game) {
        b.in_game = false;
        b.gone = frame;
    }
    const double tail = std::max(st.debris, st.score ? kScoreIn : 0.0) + (st.sparks ? kSparkLife : 0.0);
    if (b.active && !b.in_game && double(frame) > double(b.gone) + tail + 2.0) b.active = false;
}

bool MotionSmoother::burst_active(double t, int kind) const {
    const Burst& b = bursts_list_[size_t(kind)];
    return b.active && (b.in_game || t < double(b.gone) - 1.0 + kStyles[kind].debris);
}

bool MotionSmoother::burst_active(double t) const {
    for (int k = 0; k < kBurstKinds; ++k)
        if (burst_active(t, k)) return true;
    return false;
}

void MotionSmoother::draw_burst(int kind, double t, int smooth_level, std::vector<uint8_t>& out) {
    const Burst& b = bursts_list_[size_t(kind)];
    if (!b.active) return;
    const BurstStyle& st = kStyles[kind];
    const int K = canvas_factor(smooth_level);
    const double debris_from = b.in_game ? 1e300 : double(b.gone) - 1.0;

    double cx = 0, cy = 0;
    int lit = 0;
    for (int r = 0; r < b.h; ++r)
        for (int c = 0; c < b.w; ++c)
            if (b.bits[size_t(r * b.w + c)]) {
                cx += c + 0.5;
                cy += r + 0.5;
                ++lit;
            }
    if (!lit) return;
    cx /= lit;
    cy /= lit;

    // Sparks thrown up from the explosion while the game shows it: each one
    // flies out, slows down, falls back and goes out.
    if (st.sparks) {
        const double emit_end = std::min(t, b.in_game ? double(b.last) : double(b.gone) - 1.0);
        for (int k = 0;; ++k) {
            const double birth = double(b.start) - 1.0 + k * kSparkEvery;
            if (birth > emit_end) break;
            const double age = (t - birth) / kSparkLife;
            if (age < 0.0 || age >= 0.6 + 0.4 * noise(b.start, k, 7)) continue;
            const double f = age * kSparkLife;
            const double vx = (noise(b.start, k, 8) - 0.5) * 1.2;
            const double vy = -(0.7 + 0.8 * noise(b.start, k, 9));
            dot(b.x + cx - 0.5 + vx * f, b.y + cy - 1.5 + vy * f + 0.06 * f * f, K, out);
        }
    }

    if (t < debris_from) {
        const double a = (t - (double(b.start) - 1.0)) / st.morph;
        if (b.has_from && a < 1.0) {
            // The sprite turns into the explosion, pixel by pixel, while it
            // slides from where it was shown to where the game hit it.
            const double k = std::clamp(a, 0.0, 1.0);
            morph_into(b.from_bits.data(), b.first_bits.data(), b.w, b.h, k);
            const Pos p{b.from.x + (b.x - b.from.x) * k, b.from.y + (b.y - b.from.y) * k};
            stamp(mid_.data(), b.w, b.h, p, smooth_level, out);
        } else if (b.changed && t < double(b.changed) - 1.0 + b.change_dur) {
            const double k = std::clamp((t - (double(b.changed) - 1.0)) / b.change_dur, 0.0, 1.0);
            morph_into(b.prev_bits.data(), b.bits.data(), b.w, b.h, k);
            stamp(mid_.data(), b.w, b.h, Pos{double(b.x), double(b.y)}, smooth_level, out);
        } else {
            stamp(b.bits.data(), b.w, b.h, Pos{double(b.x), double(b.y)}, smooth_level, out);
        }
        return;
    }
    // Once the game erases it: the explosion bursts into debris, each pixel
    // flying away from the centre at its own speed, falling a little and
    // going out at its own time.
    const double s = (t - debris_from) / st.debris;
    if (s >= 1.0) return;
    const double ease = 1.0 - (1.0 - s) * (1.0 - s);
    int k = 0;
    for (int r = 0; r < b.h; ++r)
        for (int c = 0; c < b.w; ++c) {
            if (!b.bits[size_t(r * b.w + c)]) continue;
            ++k;
            const double life = 0.45 + 0.55 * noise(b.start, k, 1);
            if (s > life) continue;
            const double dx = c + 0.5 - cx + (noise(b.start, k, 2) - 0.5) * 0.8;
            const double dy = r + 0.5 - cy + (noise(b.start, k, 3) - 0.5) * 0.8;
            const double spread = st.spread * (0.8 + 0.8 * noise(b.start, k, 4)) * ease;
            // Debris land on the ground line rather than fall through it.
            dot(b.x + c + dx * spread, std::min(kGroundY - 1.0, b.y + r + dy * spread + st.fall * s * s), K, out);
        }
}

// The pose a fraction `a` of the way from `from` to `to`, into mid_, each
// pixel kept on the game's grid.
void MotionSmoother::morph_into(const uint8_t* from, const uint8_t* to, int w, int h, double a) {
    mid_.fill(0);
    for (const Trip& tp : trips(from, to, w, h)) {
        const int x = int(std::lround(tp.fx + (tp.tx - tp.fx) * a));
        const int y = int(std::lround(tp.fy + (tp.ty - tp.fy) * a));
        mid_[size_t(y * w + x)] = 1;
    }
}

// The saucer's score appears where it blew up: shown pixel by pixel, in a
// random order, instead of all at once.
void MotionSmoother::dissolve_score(double t) {
    const Burst& b = bursts_list_[kBurstSaucer];
    if (!b.active || b.in_game) return;
    const double a = (t - (double(b.gone) - 1.0)) / kScoreIn;
    if (a >= 1.0) return;
    for (int y = std::max(0, b.y - 1); y < std::min(kH, b.y + b.h + 1); ++y)
        for (int x = std::max(0, b.x - 8); x < std::min(kW, b.x + b.w + 8); ++x)
            if (noise(b.start, y * kW + x, 6) >= a) background_[size_t(y) * kW + size_t(x)] = 0;
}

void MotionSmoother::compose(const uint8_t* image, double t, int smooth_level, std::vector<uint8_t>& out) {
    const int ks = smooth_factor(smooth_level);
    const int mul = std::max(1, 4 / ks);
    const int K = ks * mul;
    spilt_.clear();

    // The still picture: every tracked sprite taken out.
    background_.assign(image, image + size_t(kW) * kH);
    for (const Track& tr : tracks_) {
        if (!tr.seen) continue;
        for (int r = 0; r < tr.h; ++r)
            for (int c = 0; c < tr.w; ++c)
                if (tr.bits[size_t(r * tr.w + c)]) background_[size_t(tr.y + r) * kW + size_t(tr.x + c)] = 0;
    }
    if (bursts_) {
        for (const Burst& b : bursts_list_) {
            if (!b.active || !b.in_game) continue;
            for (int r = 0; r < b.h; ++r)
                for (int c = 0; c < b.w; ++c)
                    if (b.bits[size_t(r * b.w + c)]) background_[size_t(b.y + r) * kW + size_t(b.x + c)] = 0;
        }
        dissolve_score(t);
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
            morph_into(tr.from_bits.data(), tr.bits.data(), tr.w, tr.h, a);
            bits = mid_.data();
        }
        stamp(bits, tr.w, tr.h, tr.at(t), smooth_level, out);
    }

    if (bursts_) {
        for (int k = 0; k < kBurstKinds; ++k) draw_burst(k, t, smooth_level, out);
        draw_shield_debris(t, K, out);
    }
}

void MotionSmoother::stamp(const uint8_t* bits, int w, int h, Pos p, int smooth_level, std::vector<uint8_t>& out) {
    const int ks = smooth_factor(smooth_level);
    const int mul = std::max(1, 4 / ks);
    const int K = ks * mul, ow = kW * K, oh = kH * K;
    // One blank pixel around the sprite, so that smoothing rounds its edges
    // as it would in the full picture.
    const int pw = w + 2, ph = h + 2;
    sprite_.assign(size_t(pw) * size_t(ph), 0);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) sprite_[size_t((r + 1) * pw + c + 1)] = bits[size_t(r * w + c)];
    const uint8_t* sp = sprite_.data();
    if (ks > 1) {
        smooth(sp, pw, ph, smooth_level, sprite_smoothed_);
        sp = sprite_smoothed_.data();
    }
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

// A game pixel's worth of light at (x, y), on the fine grid.
void MotionSmoother::dot(double x, double y, int K, std::vector<uint8_t>& out) {
    const int ow = kW * K, oh = kH * K;
    const int x0 = int(std::lround(x * K)), y0 = int(std::lround(y * K));
    if (x0 < 0 || y0 < 0 || x0 + K > ow || y0 + K > oh) spilt_.push_back({x, y});
    for (int yy = std::max(0, y0); yy < std::min(oh, y0 + K); ++yy) {
        uint8_t* row = out.data() + size_t(yy) * size_t(ow);
        for (int xx = std::max(0, x0); xx < std::min(ow, x0 + K); ++xx) row[xx] = 1;
    }
}

bool MotionSmoother::spill(int smooth_level, uint32_t (*colour)(int, int, int), int palette, std::vector<uint32_t>& out,
                           SpillBox& box) const {
    box = {};
    if (spilt_.empty()) return false;
    const int K = canvas_factor(smooth_level);
    return draw_spilt(kW * K, kH * K, K, out, box, [&](SpillCanvas& to) {
        for (const Pos& p : spilt_) {
            int x0 = int(std::lround(p.x * K)), y0 = int(std::lround(p.y * K)), x1 = x0 + K - 1, y1 = y0 + K - 1;
            if (!to.cut(x0, y0, x1, y1)) continue;
            const uint32_t c = colour(palette, std::clamp(int(std::lround(p.x)), 0, kW - 1), std::clamp(int(std::lround(p.y)), 0, kH - 1));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) to.at(x, y) = c & 0xFFFFFFu;
        }
    });
}

} // namespace ae
