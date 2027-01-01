#include "core/defender_warp.h"

#include "core/blast_paint.h"
#include "core/defender_motion.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr int kW = Defender::kScreenWidth, kH = Defender::kScreenHeight;
constexpr uint8_t kGone = 0x77; // the status while the ship is nowhere: about 18 frames, then 47 to take shape
constexpr float kDrain = 18.0f, kOpening = 20.0f, kShape = 47.0f, kLanding = 66.0f;

float ease(float from, float to, float v) {
    const float u = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
float bell(float v) { return std::exp(-v * v); }

float hashed(int x, int y) {
    uint32_t n = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return float((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
}
float noise(float x, float y) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int i = int(fx), j = int(fy);
    float u = x - fx, v = y - fy;
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = hashed(i, j), b = hashed(i + 1, j), c = hashed(i, j + 1), d = hashed(i + 1, j + 1);
    return (a + (b - a) * u) * (1.0f - v) + (c + (d - c) * u) * v;
}

uint32_t pack(Rgb c) { return clip(c.r) << 16 | clip(c.g) << 8 | clip(c.b); }
Rgb plus(Rgb a, Rgb b, float s) { return {a.r + b.r * s, a.g + b.g * s, a.b + b.b * s}; }

// A soft round light, in the battle only: `top`, its first line.
void lamp(SpillCanvas& c, float cx, float cy, float r, int top, Rgb own, float strength) {
    int x0, y0, x1, y1;
    if (strength <= 0.0f || !c.cut(cx, cy, r, x0, y0, x1, y1)) return;
    for (int y = std::max(y0, top); y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy, q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q <= 0.0f) continue;
            uint32_t& p = c.at(x, y);
            p = pack(plus(rgb(p), own, q * q * strength));
        }
}

// A picture read between its pixels, its top lines left alone.
struct Source {
    const std::vector<uint32_t>& px;
    int w, h, top;
    struct Four { // the pixels around a place, and their shares, of 256
        uint32_t a, b, c, d;
        int u, v;
        float channel(int shift) const {
            const int p = int(a >> shift & 255), q = int(b >> shift & 255), m = int(c >> shift & 255), n = int(d >> shift & 255);
            return float((p * (256 - u) + q * u) * (256 - v) + (m * (256 - u) + n * u) * v) * (1.0f / 65536.0f);
        }
    };
    Four around(float x, float y) const {
        const int fx = int(std::clamp(x - 0.5f, 0.0f, float(w - 1)) * 256.0f), fy = int(std::clamp(y - 0.5f, float(top), float(h - 1)) * 256.0f);
        const int i = std::min(fx >> 8, w - 2), j = std::min(fy >> 8, h - 2);
        const uint32_t *p = &px[size_t(j) * size_t(w) + size_t(i)], *q = p + w;
        return {p[0], p[1], q[0], q[1], fx - i * 256, fy - j * 256};
    }
    Rgb at(float x, float y) const {
        const Four f = around(x, y);
        return {f.channel(16), f.channel(8), f.channel(0)};
    }
    // The same, red and blue read apart by (dx, dy) on either side.
    Rgb split(float x, float y, float dx, float dy) const { return {around(x + dx, y + dy).channel(16), around(x, y).channel(8), around(x - dx, y - dy).channel(0)}; }
};

// What changes slowly over the picture, worked out every `kCell` pixels only.
template <int N> class Mesh {
public:
    static constexpr int kCell = 4;
    using Node = std::array<float, size_t(N)>;
    // Lines `from` to `to` of a picture `w` wide; f(x, y) at pixels' places.
    template <class F> Mesh(int w, int from, int to, F&& f) : from_(from), columns_(w / kCell + 2), nodes_(size_t(columns_) * size_t((to - from) / kCell + 2)), row_(size_t(N) * size_t(columns_ * kCell)) {
        for (size_t n = 0; n < nodes_.size(); ++n)
            nodes_[n] = f((float(n % size_t(columns_)) * kCell + 0.5f), (float(from + int(n / size_t(columns_)) * kCell) + 0.5f));
    }
    // The values of a line, spread over its pixels: field by field, for speed.
    void line(int y) {
        const Node *a = &nodes_[size_t((y - from_) / kCell) * size_t(columns_)], *b = a + columns_;
        const float v = float((y - from_) % kCell) / float(kCell);
        for (size_t k = 0; k < size_t(N); ++k) {
            float* to = &row_[k * size_t(columns_ * kCell)];
            float left = a[0][k] + (b[0][k] - a[0][k]) * v;
            for (int c = 0; c + 1 < columns_; ++c, to += kCell) {
                const float right = a[c + 1][k] + (b[c + 1][k] - a[c + 1][k]) * v, step = (right - left) * (1.0f / float(kCell));
                for (int i = 0; i < kCell; ++i) to[i] = left + step * float(i);
                left = right;
            }
        }
    }
    const float* field(int k) const { return &row_[size_t(k) * size_t(columns_ * kCell)]; }
    Node at(int x) const {
        Node n;
        for (size_t k = 0; k < size_t(N); ++k) n[k] = row_[k * size_t(columns_ * kCell) + size_t(x)];
        return n;
    }

private:
    int from_, columns_;
    std::vector<Node> nodes_;
    std::vector<float> row_;
};

// What a front does by its distance, `d` pixels past it: read in a table, for speed.
struct Shape {
    float line, halo, trail, push, gain;
};
constexpr float kAhead = 9.0f, kBehind = 52.0f; // what it reaches
// How far outwards it pushes what it passes: at once, then ripples back.
float pushed(float d) { return d > 0.0f ? bell(d / 4.0f) : std::exp(d / 15.0f) * std::cos(d * 0.24f); }
const Shape& shape(float d) {
    constexpr int kStep = 16, kSize = int(kAhead + kBehind) * kStep + 2;
    static const std::array<Shape, size_t(kSize)> table = [] {
        std::array<Shape, size_t(kSize)> t{};
        for (int i = 0; i < kSize; ++i) {
            const float v = float(i) / float(kStep) - kBehind, out = ease(0.0f, 14.0f, v + kBehind) * ease(0.0f, 4.0f, kAhead - v);
            t[size_t(i)] = {bell(v / 1.5f), std::exp(-std::abs(v) / (v > 0.0f ? 3.0f : 8.0f)) * 0.6f * out, v < 0.0f ? std::exp(v / 20.0f) * ease(0.0f, 6.0f, -v) * out : 0.0f,
                            pushed(v) * out, (v > 0.0f ? bell(v / 5.0f) : std::exp(v / 12.0f)) * out};
        }
        return t;
    }();
    return table[size_t(std::clamp(int((d + kBehind) * float(kStep) + 0.5f), 0, kSize - 1))];
}

// The light of a front, `d` pixels past it: a white-hot line, its halo, and torn plasma behind it.
struct Front {
    Rgb core, halo, plasma;
};
constexpr Front kBomb{{235.0f, 250.0f, 255.0f}, {70.0f, 150.0f, 255.0f}, {120.0f, 70.0f, 255.0f}};
constexpr Front kOpen{{240.0f, 235.0f, 255.0f}, {130.0f, 90.0f, 255.0f}, {40.0f, 170.0f, 255.0f}};

// Its light is torn: two noises round it, read every 8 pixels along a line.
class Torn {
public:
    Torn(float x, float y, float age, float one) : x_(x), y_(y), age_(age), one_(one) {} // the middle; a pixel's size
    void line(float dy) {
        dy_ = dy;
        cell_ = -1000000;
    }
    void at(int i, float& edge, float& trail) {
        const int cell = i >= 0 ? i / kCell : -((kCell - 1 - i) / kCell);
        if (cell != cell_) {
            a_ = cell == cell_ + 1 ? b_ : read(cell);
            b_ = read(cell + 1);
            cell_ = cell;
        }
        const float u = float(i - cell * kCell) / float(kCell);
        edge = a_.edge + (b_.edge - a_.edge) * u;
        trail = a_.trail + (b_.trail - a_.trail) * u;
    }

private:
    static constexpr int kCell = 8;
    struct Pair {
        float edge = 0.0f, trail = 0.0f;
    };
    Pair read(int cell) const {
        const float dx = (float(cell * kCell) + 0.5f) * one_ - x_, r = std::max(0.01f, std::sqrt(dx * dx + dy_ * dy_)), nx = dx / r, ny = dy_ / r;
        const float n = noise(nx * 11.0f + 40.0f, ny * 11.0f + r * 0.045f - age_ * 0.12f + 40.0f);
        return {0.65f + 0.5f * noise(nx * 7.0f + 20.0f, ny * 7.0f + 20.0f + age_ * 0.05f), std::max(0.0f, 1.7f * n * n - 0.15f)};
    }
    float x_, y_, age_, one_, dy_ = 0.0f;
    int cell_ = 0;
    Pair a_, b_;
};

Rgb shine(const Front& f, const Shape& h, float edge, float trail) {
    const float line = h.line * edge, plasma = h.trail * trail;
    return {f.core.r * line + f.halo.r * h.halo + f.plasma.r * plasma, f.core.g * line + f.halo.g * h.halo + f.plasma.g * plasma,
            f.core.b * line + f.halo.b * h.halo + f.plasma.b * plasma};
}

} // namespace

void DefenderWarp::reset() {
    waves_.clear();
    jump_ = Jump::None;
    valid_ = false;
}

void DefenderWarp::update(const Defender& d) {
    const uint64_t f = d.frame_count();
    const bool follows = valid_ && f == frame_ + 1; // else a state, a rewind
    if (!follows) reset();
    valid_ = true;
    frame_ = f;
    const double now = double(f);
    shades_.resize(16);
    for (size_t n = 0; n < shades_.size(); ++n) shades_[n] = d.shade(uint8_t(n));
    std::erase_if(waves_, [&](const Wave& w) { return now - w.born > kWaveFrames; });
    const Point ship{float(d.word(0xA0C3)) / 128.0f + 8.0f - float(Defender::kLeft), float(d.peek(0xA0C5)) + 3.0f - float(Defender::kTop)};
    if (d.events().bomb) waves_.push_back({ship.x + float(Defender::kLeft) + float(d.word(0xA020)) / 32.0f, ship.y, now});

    const uint8_t status = d.peek(Defender::kStatus);
    if (!d.game_running()) {
        jump_ = Jump::None;
    } else if (d.events().jump) {
        jump_ = Jump::Leaving;
        left_ = now;
        from_ = ship;
        waves_.clear(); // they stay behind, in the picture that drains
    } else if (jump_ == Jump::Leaving && status != kGone) {
        jump_ = Jump::Landing;
        landed_ = now;
        to_ = ship;
        ship_ = d.picture(d.peek(Defender::kHeading) & 0x80 ? 0xF9CB : 0xF9C1);
    } else if (jump_ == Jump::Landing && now - landed_ > kLanding) {
        jump_ = Jump::None;
    }
}

bool DefenderWarp::calm(double t) const {
    return on && std::any_of(waves_.begin(), waves_.end(), [&](const Wave& w) { return t - w.born < 20.0; });
}

bool DefenderWarp::away(double t) const {
    return on && (jump_ == Jump::Leaving || (jump_ == Jump::Landing && t - landed_ + 1.0 < double(kOpening)));
}

void DefenderWarp::keep(std::vector<uint32_t>& out) {
    if (on && jump_ == Jump::None) kept_.swap(out);
}

void DefenderWarp::in_bands(const std::function<void(int, int)>& fn) {
    const int from = kPanel * k_, lines = h_ - from, bands = 4 * workers_.width();
    workers_.run(bands, [&](int b) { fn(from + lines * b / bands, from + lines * (b + 1) / bands); });
}

void DefenderWarp::draw(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out) {
    if (!on || (waves_.empty() && jump_ == Jump::None)) return;
    k_ = k;
    w_ = kW * k;
    h_ = kH * k;
    if (out.size() != size_t(w_) * size_t(h_)) return;
    for (const Wave& w : waves_) draw_wave(w, motion, t, out);
    if (jump_ == Jump::Leaving) draw_leaving(float(t - left_) + 1.0f, out);
    else if (jump_ == Jump::Landing) draw_landing(float(t - landed_) + 1.0f, out);
}

// ---------------------------------------------------------------- the smart bomb

namespace {

float wave_x(float x, double view) {
    const float edge = float(view / 32.0) + float(Defender::kLeft);
    return std::remainder(x - edge - float(kW) / 2.0f, 2048.0f) + float(kW) / 2.0f;
}
float wave_force(float age) { return ease(0.0f, 1.5f, age) * (1.0f - ease(14.0f, DefenderWarp::kWaveFrames, age)); }

// The pixels of a line, `across` from the middle at most and out of `hole`: one or two runs.
template <class F> void runs(float x, float across, float hole, int first, int last, F&& f) {
    const int a = std::max(first, int(std::floor(x - across))), d = std::min(last, int(std::ceil(x + across)));
    if (hole <= 1.0f) {
        if (a < d) f(a, d);
        return;
    }
    const int b = std::min(d, int(std::ceil(x - hole))), c = std::max(a, int(std::floor(x + hole)));
    if (a < b) f(a, b);
    if (std::max(c, b) < d) f(std::max(c, b), d);
}

} // namespace

void DefenderWarp::draw_wave(const Wave& w, const DefenderMotion& motion, double t, std::vector<uint32_t>& out) {
    const float age = float(t - w.born) + 1.0f, force = wave_force(age);
    if (age < 0.0f || force <= 0.0f) return;
    const float s = float(k_), x0 = wave_x(w.x, motion.view(t)), y0 = w.y, front = reach(age), one = 1.0f / s;
    const float far = front + kAhead, near = std::max(0.0f, front - kBehind);
    under_ = out;
    const Source from{under_, w_, h_, kPanel * k_};
    // A glow fills the picture at once and dies away: the board's flashes, without their beat.
    const float flash = 0.55f * ease(0.0f, 2.0f, age) * std::exp(-std::max(0.0f, age - 2.0f) / 5.0f);
    const auto glow = [&](float d2) { return flash / (1.0f + d2 / 5200.0f); };
    in_bands([&](int top, int bottom) {
        Torn torn(x0, y0, age, one);
        for (int j = top; j < bottom; ++j) {
            uint32_t* row = &out[size_t(j) * size_t(w_)];
            const float dy = (float(j) + 0.5f) * one - y0;
            torn.line(dy);
            if (flash > 0.01f)
                for (int i = 0; i < w_; ++i) {
                    const float dx = (float(i) + 0.5f) * one - x0, v = glow(dx * dx + 1.6f * dy * dy);
                    row[i] = pack(plus(rgb(row[i]), {90.0f, 150.0f, 255.0f}, v));
                }
            if (std::abs(dy) >= far) continue;
            const float across = std::sqrt(far * far - dy * dy), hole = std::abs(dy) < near ? std::sqrt(near * near - dy * dy) : 0.0f;
            runs(x0 * s, across * s, hole * s, 0, w_, [&](int a, int b) {
                for (int i = a; i < b; ++i) {
                    const float dx = (float(i) + 0.5f) * one - x0, r = std::max(0.01f, std::sqrt(dx * dx + dy * dy)), d = r - front;
                    if (d > kAhead || d < -kBehind) continue;
                    const float nx = dx / r, ny = dy / r;
                    const Shape& h = shape(d);
                    const float by = h.push * force * std::min(1.0f, r / 12.0f), move = 8.0f * by * s, apart = 1.7f * by * s;
                    Rgb c = from.split(float(i) + 0.5f - nx * move, float(j) + 0.5f - ny * move, nx * apart, ny * apart);
                    const float gain = 1.0f + 0.9f * force * h.gain;
                    float edge, trail;
                    torn.at(i, edge, trail);
                    c = {c.r * gain, c.g * gain, c.b * gain};
                    if (flash > 0.01f) c = plus(c, {90.0f, 150.0f, 255.0f}, glow(dx * dx + 1.6f * dy * dy));
                    row[i] = pack(plus(c, shine(kBomb, h, edge, trail), force));
                }
            });
        }
    });
    // The ship's own burst of light, and a long thin one across it.
    const float burst = ease(0.0f, 1.0f, age) * std::exp(-age / 6.0f);
    if (burst < 0.02f) return;
    const int y1 = std::max(kPanel * k_, int((y0 - 3.0f) * s)), y2 = std::min(h_, int((y0 + 3.0f) * s));
    const float wide = 40.0f + 9.0f * age;
    for (int j = y1; j < y2; ++j)
        for (int i = std::max(0, int((x0 - 2.5f * wide) * s)), end = std::min(w_, int((x0 + 2.5f * wide) * s)); i < end; ++i) {
            const float v = burst * bell(((float(i) + 0.5f) * one - x0) / wide) * bell(((float(j) + 0.5f) * one - y0) / 0.9f);
            uint32_t& p = out[size_t(j) * size_t(w_) + size_t(i)];
            p = pack(plus(rgb(p), {190.0f, 225.0f, 255.0f}, v));
        }
    SpillCanvas c{out, w_, h_};
    lamp(c, x0 * s, y0 * s, 34.0f * s, kPanel * k_, {200.0f, 230.0f, 255.0f}, burst);
}

void DefenderWarp::draw_past_edge(SpillCanvas& c, const DefenderMotion& motion, double t, int k) const {
    if (!on) return;
    for (const Wave& w : waves_) {
        const float age = float(t - w.born) + 1.0f, force = wave_force(age);
        if (age < 0.0f || force <= 0.0f) continue;
        const float s = float(k), x = wave_x(w.x, motion.view(t)), front = reach(age), one = 1.0f / s;
        constexpr float kOut = 6.0f, kIn = 30.0f;
        const float far = front + kOut, near = std::max(0.0f, front - kIn);
        int x0, y0, x1, y1;
        if (!c.cut(x * s, w.y * s, far * s, x0, y0, x1, y1)) continue;
        const int lines = y1 - y0 + 1, bands = 4 * workers_.width();
        workers_.run(bands, [&](int band) {
            Torn torn(x, w.y, age, one);
            for (int j = y0 + lines * band / bands, end = y0 + lines * (band + 1) / bands; j < end; ++j) {
                const float dy = (float(j) + 0.5f) * one - w.y;
                torn.line(dy);
                if (std::abs(dy) >= far) continue;
                const float across = std::sqrt(far * far - dy * dy), hole = std::abs(dy) < near ? std::sqrt(near * near - dy * dy) : 0.0f;
                runs(x * s, across * s, hole * s, x0, x1 + 1, [&](int a, int b) {
                    for (int i = a; i < b; ++i) {
                        if (i >= 0 && j >= 0 && i < c.pw && j < c.ph) { // the picture has its own
                            i = c.pw - 1;
                            continue;
                        }
                        const float dx = (float(i) + 0.5f) * one - x, r = std::max(0.01f, std::sqrt(dx * dx + dy * dy)), d = r - front;
                        if (d > kOut || d < -kIn) continue;
                        float edge, trail;
                        torn.at(i, edge, trail);
                        const Rgb own = shine(kBomb, shape(d), edge, trail);
                        uint32_t& p = c.at(i, j);
                        p = (p & 0xFF000000u) | pack(plus(rgb(p), own, force * 0.8f * ease(-kIn, -kIn + 8.0f, d)));
                    }
                });
            }
        });
    }
}

// ---------------------------------------------------------------- the hyperspace

// Stars that rush from a point, over a faint glow.
void DefenderWarp::draw_void(Point c, float age, float strength) {
    void_.resize(size_t(w_) * size_t(h_));
    const float s = float(k_), one = 1.0f / s;
    in_bands([&](int top, int bottom) {
        Mesh<2> haze(w_, top, bottom, [&](float x, float y) -> Mesh<2>::Node {
            const float dx = x * one - c.x, dy = y * one - c.y, r = std::sqrt(dx * dx + dy * dy) + 4.0f;
            const float n = noise(dx / r * 4.0f + 9.0f, dy / r * 4.0f + 9.0f + 0.01f * r - 0.06f * age);
            return {strength * (0.10f + 0.55f * n * n * std::min(1.0f, 60.0f / r)) * std::min(1.0f, r / 30.0f), n};
        });
        for (int j = top; j < bottom; ++j) {
            uint32_t* row = &void_[size_t(j) * size_t(w_)];
            haze.line(j);
            const float *v = haze.field(0), *n = haze.field(1); // never past 255
            for (int i = 0; i < w_; ++i) row[i] = uint32_t(int(70.0f * v[i]) << 16 | int((60.0f + 30.0f * n[i]) * v[i]) << 8 | int(230.0f * v[i]));
        }
    });
    SpillCanvas canvas{void_, w_, h_};
    constexpr int kStars = 190;
    for (int n = 0; n < kStars; ++n) {
        const float turn = (float(n) + hashed(n, 1)) * 6.2831853f / float(kStars), speed = 0.045f + 0.05f * hashed(n, 2);
        const float way = std::fmod(hashed(n, 3) + age * speed, 1.0f), r = 5.0f * std::exp(4.3f * way), tail = r * (0.16f + 0.22f * hashed(n, 4));
        const float bright = strength * ease(0.0f, 0.25f, way) * (0.45f + 0.55f * hashed(n, 5)), cx = std::cos(turn), cy = std::sin(turn);
        const Rgb own = mix({140.0f, 170.0f, 255.0f}, {255.0f, 240.0f, 255.0f}, hashed(n, 6));
        const float half = (0.22f + 0.5f * way) * s;
        // Along it, a pixel at a time.
        const int steps = int(tail * s);
        for (int i = 0; i <= steps; ++i) {
            const float u = float(i) / float(std::max(steps, 1)), at = (r + tail * u) * s;
            const float x = c.x * s + cx * at, y = c.y * s + cy * at;
            if (x < -4.0f || y < float(kPanel * k_) || x > float(w_) + 4.0f || y > float(h_) + 4.0f) continue;
            int x0, y0, x1, y1;
            if (!canvas.cut(x, y, half + 0.5f, x0, y0, x1, y1)) continue;
            for (int q = std::max(y0, kPanel * k_); q <= y1; ++q)
                for (int p = x0; p <= x1; ++p) {
                    const float off = std::hypot(float(p) + 0.5f - x, float(q) + 0.5f - y);
                    const float v = std::clamp(half + 0.5f - off, 0.0f, 1.0f) * bright * u;
                    if (v <= 0.0f) continue;
                    uint32_t& o = void_[size_t(q) * size_t(w_) + size_t(p)];
                    const Rgb was = rgb(o); // overlapping steps do not add up
                    o = pack({std::max(was.r, own.r * v), std::max(was.g, own.g * v), std::max(was.b, own.b * v)});
                }
        }
    }
}

// The last picture runs into the ship's place as water down a drain.
void DefenderWarp::draw_leaving(float age, std::vector<uint32_t>& out) {
    const float s = float(k_), one = 1.0f / s, u = std::clamp(age / kDrain, 0.0f, 1.0f);
    const bool has = kept_.size() == out.size();
    const float hole = 430.0f * std::pow(u, 2.3f), swirl = 2.6f * u * u;
    draw_void(from_, age, ease(0.15f, 0.7f, u));
    const Source picture{kept_, w_, h_, kPanel * k_};
    const float star = ease(0.0f, 0.75f, u), size = 5.0f + 16.0f * star * (1.0f - 0.6f * ease(0.8f, 1.0f, u));
    const float soft = 1.0f + 13.0f * ease(0.1f, 0.6f, u); // the picture's edge, as it comes in
    in_bands([&](int top, int bottom) {
        // Where each place of the picture comes from, how far its colours part, its light.
        Mesh<7> map(w_, top, bottom, [&](float px, float py) -> Mesh<7>::Node {
            const float dx = px * one - from_.x, dy = py * one - from_.y, r2 = dx * dx + dy * dy, r = std::max(0.01f, std::sqrt(r2));
            const float far = std::sqrt(r2 + hole * hole), turn = swirl * std::exp(-r / 80.0f), c = std::cos(turn), n = std::sin(turn);
            const float nx = (dx * c - dy * n) / r, ny = (dx * n + dy * c) / r, apart = std::min(5.0f, 0.03f * (far - r)) * s;
            return {(from_.x + nx * far) * s, (from_.y + ny * far) * s, nx * apart, ny * apart, 1.0f + 1.1f * u * std::exp(-r / 60.0f), star * bell(r / size),
                    star * (bell(r / (0.45f * size)) + 0.8f * bell(dy / 0.8f) * bell(dx / (30.0f + 90.0f * u)))};
        });
        const float right = float(w_), low = float(h_), high = float(kPanel * k_), one_soft = 1.0f / (soft * s);
        const float tint = 0.45f * u * u;
        for (int j = top; j < bottom; ++j) {
            uint32_t* row = &out[size_t(j) * size_t(w_)];
            const uint32_t* beyond = &void_[size_t(j) * size_t(w_)];
            map.line(j);
            for (int i = 0; i < w_; ++i) {
                const auto [x, y, ax, ay, gain, core, heart] = map.at(i);
                // Out of the picture, nothing is left to come.
                const float in = has ? (std::min({x, right - x, y - high, low - y}) + s) * one_soft : 0.0f;
                Rgb p{0.0f, 0.0f, 0.0f};
                if (in < 1.0f) p = rgb(beyond[i]);
                if (in > 0.0f) {
                    Rgb q = ax * ax + ay * ay > 2.0f ? picture.split(x, y, ax, ay) : picture.at(x, y);
                    q = mix({q.r * gain, q.g * gain, q.b * gain}, {110.0f, 90.0f, 255.0f}, tint);
                    p = mix(p, q, std::min(in, 1.0f));
                }
                if (core + heart > 0.003f) p = plus(plus(p, {150.0f, 150.0f, 255.0f}, core), {225.0f, 230.0f, 255.0f}, heart);
                row[i] = pack(p);
            }
        }
    });
}

// The new place opens around the ship, which takes shape in what is left of the lens.
void DefenderWarp::draw_landing(float age, std::vector<uint32_t>& out) {
    const float s = float(k_), one = 1.0f / s;
    const float shaping = ease(0.0f, 8.0f, age) * (1.0f - ease(kShape - 4.0f, kShape + 8.0f, age));
    if (age < kOpening) {
        const float u = age / kOpening, front = 350.0f * std::pow(u, 1.5f), force = 1.0f - 0.7f * ease(0.5f, 1.0f, u);
        const float go = ease(0.0f, 5.0f, age);
        const Point c{from_.x + (to_.x - from_.x) * go, from_.y + (to_.y - from_.y) * go};
        draw_void(c, age + float(landed_ - left_), 1.0f);
        under_ = out;
        const Source picture{under_, w_, h_, kPanel * k_};
        const float swirl = 1.5f * (1.0f - u) * (1.0f - u);
        in_bands([&](int top, int bottom) {
            Torn torn(c.x, c.y, age, one);
            // Near its edge the picture is pressed together, as through the side of a ball.
            Mesh<5> map(w_, top, bottom, [&](float px, float py) -> Mesh<5>::Node {
                const float dx = px * one - c.x, dy = py * one - c.y, r = std::max(0.01f, std::sqrt(dx * dx + dy * dy)), d = r - front, nx = dx / r, ny = dy / r;
                const float by = d > -kBehind ? shape(std::min(d, 0.0f)).push * force : 0.0f, turn = swirl * std::exp(-r / 90.0f), co = std::cos(turn), si = std::sin(turn);
                const float far = r + 14.0f * by, mx = nx * co - ny * si, my = nx * si + ny * co;
                return {(c.x + mx * far) * s, (c.y + my * far) * s, mx * 2.2f * by * s, my * 2.2f * by * s, r};
            });
            for (int j = top; j < bottom; ++j) {
                uint32_t* row = &out[size_t(j) * size_t(w_)];
                const uint32_t* beyond = &void_[size_t(j) * size_t(w_)];
                torn.line((float(j) + 0.5f) * one - c.y);
                map.line(j);
                for (int i = 0; i < w_; ++i) {
                    const auto [x, y, ax, ay, r] = map.at(i);
                    const float d = r - front, in = std::clamp(0.5f - d * 0.5f, 0.0f, 1.0f);
                    if (d >= kAhead) {
                        row[i] = beyond[i];
                        continue;
                    }
                    Rgb p = rgb(beyond[i]);
                    if (in > 0.0f) p = mix(p, d > -kBehind ? picture.split(x, y, ax, ay) : picture.at(x, y), in);
                    if (d > -kBehind) {
                        float edge, trail;
                        torn.at(i, edge, trail);
                        p = plus(p, shine(kOpen, shape(d), edge, trail), force);
                    }
                    row[i] = pack(p);
                }
            }
        });
    }
    // A lens around it, that lets go.
    const float lens = (1.0f - ease(0.0f, kShape, age)) * (0.85f + 0.15f * std::sin(0.55f * age));
    if (age >= kOpening * 0.5f && lens > 0.01f) {
        under_ = out;
        const Source picture{under_, w_, h_, kPanel * k_};
        constexpr float kWide = 30.0f, kReach = 2.4f * kWide;
        const int x0 = std::max(0, int((to_.x - kReach) * s)), x1 = std::min(w_, int((to_.x + kReach) * s));
        const int y0 = std::max(kPanel * k_, int((to_.y - kReach) * s)), y1 = std::min(h_, int((to_.y + kReach) * s)), bands = 2 * workers_.width();
        workers_.run(bands, [&](int b) {
            const int top = y0 + (y1 - y0) * b / bands, bottom = y0 + (y1 - y0) * (b + 1) / bands;
            if (x0 >= x1 || top >= bottom) return;
            Mesh<5> map(x1 - x0, top, bottom, [&](float px, float py) -> Mesh<5>::Node {
                const float x = px + float(x0), dx = x * one - to_.x, dy = py * one - to_.y, r = std::max(0.01f, std::sqrt(dx * dx + dy * dy)), q = r / kWide;
                const float by = lens * 24.0f * q * std::exp(-q * q) * std::max(0.0f, 1.0f - q / 2.4f), turn = 0.9f * lens * std::exp(-q * q) * std::max(0.0f, 1.0f - q / 2.4f);
                const float co = std::cos(turn), si = std::sin(turn), nx = (dx * co - dy * si) / r, ny = (dx * si + dy * co) / r;
                return {(to_.x + nx * (r + by)) * s, (to_.y + ny * (r + by)) * s, nx * by * 0.1f * s, ny * by * 0.1f * s, r};
            });
            for (int j = top; j < bottom; ++j) {
                uint32_t* row = &out[size_t(j) * size_t(w_)];
                map.line(j);
                for (int i = x0; i < x1; ++i) {
                    const auto [x, y, ax, ay, r] = map.at(i - x0);
                    if (r < kReach) row[i] = pack(picture.split(x, y, ax, ay));
                }
            }
        });
    }
    // Motes of light spiral into the ship, until it is whole: a last pulse.
    SpillCanvas c{out, w_, h_};
    lamp(c, to_.x * s, to_.y * s, 30.0f * s, kPanel * k_, {120.0f, 140.0f, 255.0f}, 0.55f * shaping);
    for (int n = 0; n < 46; ++n) {
        const float start = 30.0f * hashed(n, 11), life = 14.0f + 8.0f * hashed(n, 12), v = (age - 4.0f - start) / life;
        if (v <= 0.0f || v >= 1.0f || start + life + 4.0f > kShape + 2.0f) continue;
        const float turn = 6.2831853f * hashed(n, 13);
        for (int i = 0; i < 5; ++i) { // with its trail
            const float w = v - 0.05f * float(i);
            if (w <= 0.0f) break;
            const float r = (26.0f + 34.0f * hashed(n, 14)) * (1.0f - w) * (1.0f - 0.4f * w), a = turn + 2.4f * w * w;
            const float x = to_.x + std::cos(a) * r, y = to_.y + std::sin(a) * r * 0.8f;
            if (y < float(kPanel) + 1.0f) continue;
            ball(c, x * s, y * s, (1.0f - 0.13f * float(i)) * s, mix({120.0f, 130.0f, 255.0f}, {235.0f, 245.0f, 255.0f}, w), (1.0f - 0.2f * float(i)) * ease(0.0f, 0.3f, v));
        }
    }
    // Its ghost, steadier and steadier, until the game's own blocks have gathered.
    const float ghost = 0.75f * ease(8.0f, kShape, age) * (0.8f + 0.2f * std::sin(1.9f * age)) * (1.0f - ease(kShape, kShape + 4.0f, age));
    const int sx = int(std::lround((to_.x - 8.0f) * s)), sy = int(std::lround((to_.y - 3.0f) * s));
    if (ghost > 0.0f && ship_.w > 0)
        for (int j = 0; j < ship_.h * k_; ++j)
            for (int i = 0; i < ship_.w * k_; ++i) {
                const uint8_t v = ship_.v[size_t(j / k_ * ship_.w + i / k_)];
                int px = sx + i, py = sy + j, ex = px, ey = py;
                if (v && py >= kPanel * k_ && c.cut(px, py, ex, ey)) cover(c, px, py, mix({170.0f, 200.0f, 255.0f}, rgb(shades_[v & 15]), ease(0.3f, 1.0f, age / kShape)), ghost);
            }
    const float pulse = (age - kShape) / (kLanding - kShape);
    if (pulse > 0.0f && pulse < 1.0f) {
        const float left = (1.0f - pulse) * (1.0f - pulse);
        lamp(c, to_.x * s, to_.y * s, 30.0f * s, kPanel * k_, {170.0f, 200.0f, 255.0f}, 0.6f * left);
        const float r = 6.0f + 34.0f * (1.0f - left);
        if (to_.y - r - 2.0f > float(kPanel)) ring(c, to_.x * s, to_.y * s, r * s, (0.8f + 1.2f * left) * s, {190.0f, 210.0f, 255.0f}, 0.8f * left);
    }
}

} // namespace ae
