#include "core/frogger_splash.h"

#include "core/blast_paint.h"
#include "core/frogger.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr float kTurn = 6.2831853f;
constexpr float kSlant = 0.6f;    // a circle on the water, seen from the player's place
constexpr float kGravity = 0.085f;
constexpr float kCrown = 25.0f;   // frames: it is back in the water
constexpr float kJet = 15.0f, kJetEnd = 47.0f;
constexpr float kSpread = 0.62f, kWave = 6.5f; // the ripples: pixels a frame, from one to the next
constexpr int kRiverTop = 24;
constexpr Rgb kDeep{20.0f, 92.0f, 122.0f}, kBody{110.0f, 185.0f, 214.0f}, kFoam{238.0f, 250.0f, 255.0f};

// How much a dot is the water itself, not a log, a turtle or a frog.
float water(uint32_t p) {
    const float r = float(p >> 16 & 255), b = float(p & 255);
    return b < 24.0f ? 0.0f : std::clamp((b - r) * 2.6f / b, 0.0f, 1.0f);
}

void lay(uint32_t& p, Rgb own, float s) {
    const Rgb q = mix(rgb(p), own, std::clamp(s, 0.0f, 1.0f));
    p = clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
}

// The part of the river around a point.
struct Part {
    int x0, y0, x1, y1;
    Part(float x, float y, float r, int k, int w, int h)
        : x0(std::max(0, int((x - r) * float(k)))), y0(std::max(kRiverTop * k, int((y - r * kSlant) * float(k)))), x1(std::min(w, int((x + r) * float(k)) + 1)),
          y1(std::min({h, Frogger::kRiver * k, int((y + r * kSlant) * float(k)) + 1})) {}
};

// The crown thins out as it falls back.
float strongest(float u) { return u < 0.55f ? 1.0f : std::max(0.0f, 1.0f - (u - 0.55f) / 0.45f); }

} // namespace

float FroggerSplash::Drop::flight() const { return 2.0f * up / kGravity; }
float FroggerSplash::Drop::high(float age) const { return up * age - 0.5f * kGravity * age * age; }

float FroggerSplash::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

FroggerSplash::FroggerSplash(float x, float y, double born, uint32_t seed, std::vector<Dot> frog) : x_(x), y_(y), born_(born), seed_(seed), frog_(std::move(frog)) {
    for (float& tooth : teeth_) tooth = random(0.0f, kTurn);
    constexpr int kDrops = 44;
    for (int i = 0; i < kDrops; ++i) {
        const bool mist = i % 3 == 0;
        drops_.push_back({kTurn * (float(i) + random(-0.4f, 0.4f)) / float(kDrops), random(6.0f, 10.0f), random(0.1f, 0.62f), random(0.8f, mist ? 2.3f : 1.8f), random(1.0f, 9.0f),
                          mist ? random(0.45f, 0.7f) : random(0.8f, 1.5f)});
    }
    for (int i = 0; i < 8; ++i) // the jet falls back
        drops_.push_back({kTurn * (float(i) + random(-0.3f, 0.3f)) / 8.0f, 1.0f, random(0.2f, 0.45f), random(0.5f, 0.9f), kJetEnd - 2.0f, random(0.6f, 1.0f)});
    for (int i = 0; i < 52; ++i) {
        const float a = random(0.0f, kTurn), far = 12.0f * std::sqrt(random(0.0f, 1.0f));
        bubbles_.push_back({far * std::cos(a), far * std::sin(a) * kSlant, random(8.0f, 34.0f), random(12.0f, 30.0f), random(0.4f, 1.25f)});
    }
}

void FroggerSplash::draw_water(double t, int k, int w, int h, std::vector<uint32_t>& out) const {
    const float age = float(t - born_) + 1.0f, s = float(k);
    if (age <= 0.0f || age >= kLife) return;
    // The frog goes down: smaller, dimmer, the colour of the water.
    if (constexpr float kSink = 26.0f; age < kSink) {
        const float u = age / kSink, size = 1.0f - 0.45f * u;
        for (const Dot& d : frog_) {
            const int x0 = int(std::lround((x_ + d.x * size) * s)), y0 = int(std::lround((y_ + d.y * size) * s)), side = std::max(1, int(std::ceil(size * s)));
            for (int y = std::max(0, y0); y < std::min(h, y0 + side); ++y)
                for (int x = std::max(0, x0); x < std::min(w, x0 + side); ++x) lay(out[size_t(y) * size_t(w) + size_t(x)], mix(rgb(d.colour), kDeep, 0.25f + 0.65f * u), 1.0f - u * u);
        }
    }
    // The ripples: rings of slopes, which bend what is behind and take the light on one side.
    struct Train {
        float since, strong;
    };
    for (const Train& train : {Train{0.0f, 1.0f}, Train{kJetEnd - 1.0f, 0.55f}}) {
        const float old = age - train.since;
        if (old <= 0.0f) continue;
        const float edge = 5.0f + kSpread * old, power = train.strong * std::exp(-old / 42.0f) * std::min(1.0f, (kLife - age) / 14.0f);
        const Part part(x_, y_, edge, k, w, h);
        if (part.x0 >= part.x1 || part.y0 >= part.y1) continue;
        const int wide = part.x1 - part.x0, high = part.y1 - part.y0;
        std::vector<uint32_t> was(size_t(wide) * size_t(high));
        for (int y = 0; y < high; ++y) std::copy_n(out.begin() + ptrdiff_t(part.y0 + y) * w + part.x0, wide, was.begin() + ptrdiff_t(y) * wide);
        for (int y = 0; y < high; ++y)
            for (int x = 0; x < wide; ++x) {
                const uint32_t p = was[size_t(y) * size_t(wide) + size_t(x)];
                const float dx = (float(part.x0 + x) + 0.5f) / s - x_, dy = ((float(part.y0 + y) + 0.5f) / s - y_) / kSlant, far = std::sqrt(dx * dx + dy * dy);
                if (far >= edge || far < 0.5f) continue;
                const float wet = water(p);
                if (wet <= 0.0f) continue;
                const float behind = edge - far, slope = std::sin(behind * kTurn / kWave) * power * std::min(1.0f, behind / 3.0f) * std::exp(-behind / 17.0f);
                const float ux = dx / far, uy = dy / far;
                const int fx = std::clamp(x + int(std::lround(slope * ux * 3.0f * s)), 0, wide - 1), fy = std::clamp(y + int(std::lround(slope * uy * 2.0f * s)), 0, high - 1);
                const uint32_t bent = was[size_t(fy) * size_t(wide) + size_t(fx)];
                const float lit = -slope * (0.45f * ux + 0.9f * uy);
                Rgb q = rgb(water(bent) > 0.5f ? bent : p);
                q = lit > 0.0f ? mix(q, {190.0f, 228.0f, 245.0f}, std::min(0.85f, 2.1f * lit)) : mix(q, {2.0f, 22.0f, 44.0f}, std::min(0.7f, -1.9f * lit));
                lay(out[size_t(part.y0 + y) * size_t(w) + size_t(part.x0 + x)], q, wet);
            }
    }
    // A ring on the water: where a drop falls back, and the bubbles of the foam.
    const auto circle = [&](float cx, float cy, float r, float thick, float slant, float inside, float strong) {
        const float reach = (r + thick) * s;
        for (int y = std::max(kRiverTop * k, int(cy * s - reach * slant)); y <= std::min(Frogger::kRiver * k - 1, int(cy * s + reach * slant)); ++y)
            for (int x = std::max(0, int(cx * s - reach)); x <= std::min(w - 1, int(cx * s + reach)); ++x) {
                const float dx = (float(x) + 0.5f) / s - cx, dy = ((float(y) + 0.5f) / s - cy) / slant, far = std::sqrt(dx * dx + dy * dy);
                const float line = 1.0f - std::abs(far - r) / thick, much = std::max(line, far < r ? inside : 0.0f) * strong;
                if (much <= 0.0f) continue;
                uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
                lay(p, kFoam, much * water(p));
            }
    };
    for (const Drop& d : drops_) {
        const float since = age - d.start - d.flight(), u = since / 15.0f, far = d.along(d.flight());
        if (u <= 0.0f || u >= 1.0f) continue;
        circle(x_ + far * std::cos(d.a), y_ + far * std::sin(d.a) * kSlant, d.size * (0.8f + 3.2f * std::sqrt(u)), 0.55f, kSlant, 0.0f, 0.75f * (1.0f - u));
    }
    for (const Bubble& b : bubbles_) {
        const float u = (age - b.start) / b.life;
        if (u <= 0.0f || u >= 1.0f) continue;
        const float out_ = 1.0f + 0.5f * u;
        circle(x_ + b.x * out_, y_ + b.y * out_, b.size * (0.6f + 0.4f * std::min(1.0f, 4.0f * u)), 0.4f, 0.85f, 0.5f, 0.8f * std::min(1.0f, 3.0f * (1.0f - u)));
    }
}

// A thin wall of water, higher at its teeth, that opens as it rises. Its back
// is seen through, then its front hides what is in the middle a little.
void FroggerSplash::draw_crown(SpillCanvas& c, float age, float k, bool front) const {
    if (age <= 0.0f || age >= kCrown) return;
    const float u = age / kCrown, high = 14.0f * std::pow(std::sin(0.5f * kTurn * std::pow(u, 0.75f)), 0.9f), radius = 4.5f + 8.5f * (1.0f - std::exp(-age / 8.0f));
    const float widest = radius * 1.34f + 2.0f, left = strongest(u);
    int x0 = int((x_ - widest) * k), y0 = int((y_ - widest * kSlant - high * 1.3f - 2.0f) * k), x1 = int((x_ + widest) * k) + 1, y1 = int((y_ + widest * kSlant) * k) + 1;
    if (!c.cut(x0, y0, x1, y1)) return;
    // Its half is laid at once, for the water to have the same thickness everywhere.
    struct Film {
        Rgb own;
        float strong;
    };
    const int wide = x1 - x0 + 1;
    std::vector<Film> film(size_t(wide) * size_t(y1 - y0 + 1), Film{{}, 0.0f});
    const auto put = [&](float px, float py, Rgb own, float strong) {
        const int x = int(std::floor(px)) - x0, y = int(std::floor(py)) - y0;
        if (x < 0 || y < 0 || x >= wide || y > y1 - y0) return;
        film[size_t(y) * size_t(wide) + size_t(x)] = {own, strong};
    };
    const int around = int(kTurn * widest * k * 1.3f), up = int(high * 1.3f * k * 1.3f) + 2;
    const auto wall = [&](int i, auto&& what) {
        const float a = kTurn * (float(i) + 0.5f) / float(around), down = std::sin(a);
        if ((down > 0.0f) != front) return;
        const float tooth = std::pow(0.5f + 0.5f * std::cos(9.0f * a + teeth_[0] + 0.8f * std::sin(2.0f * a + teeth_[1])), 3.0f);
        what(a, down, tooth, high * (0.62f + 0.55f * tooth + 0.1f * std::sin(3.0f * a + teeth_[2])));
    };
    for (int i = 0; i < around; ++i)
        wall(i, [&](float a, float down, float tooth, float top) {
            const float shine = 0.5f + 0.5f * std::cos(a - 3.9f), across = std::cos(a); // lit from the top left
            const float streak = 0.5f + 0.5f * std::sin(23.0f * a + teeth_[1]);
            for (int j = 0; j < up; ++j) {
                const float v = float(j) / float(up - 1), r = radius * (1.0f + 0.34f * v * v);
                const Rgb own = mix(mix(kDeep, kBody, 0.3f + 0.5f * v + 0.3f * shine), kFoam, std::min(1.0f, 0.45f * tooth * v + 0.35f * shine * v + 0.25f * streak * v));
                put((x_ + r * across) * k, (y_ + r * down * kSlant - top * v) * k, own, (0.42f + 0.25f * v * v + (v < 0.12f ? 0.2f : 0.0f)) * left);
            }
        });
    // Its edge: a cord of water, thicker at the teeth.
    float before = -1.0f; // the height of the last point: no gap on a steep tooth
    for (int i = 0; i < around; ++i)
        wall(i, [&](float a, float down, float tooth, float top) {
            const float r = radius * 1.34f, px = (x_ + r * std::cos(a)) * k, py = (y_ + r * down * kSlant - top) * k, thick = (0.4f + 0.5f * tooth) * k;
            const float fall = before < 0.0f ? 0.0f : (top - before) * k;
            before = top;
            const int steps = std::max(1, int(std::ceil(std::abs(fall))));
            for (int step = 0; step < steps; ++step)
                for (int y = int(-thick); y <= int(thick); ++y)
                    for (int x = int(-thick); x <= int(thick); ++x)
                        if (float(x * x + y * y) <= thick * thick) put(px + float(x), py + float(y) + fall * float(step) / float(steps), mix(kBody, kFoam, float(x + y) < 0.4f * thick ? 1.0f : 0.45f), 0.92f * left);
        });
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (const Film& p = film[size_t(y - y0) * size_t(wide) + size_t(x - x0)]; p.strong > 0.0f) cover(c, x, y, p.own, p.strong);
}

void FroggerSplash::draw_jet(SpillCanvas& c, float age, float k) const {
    const float u = (age - kJet) / (kJetEnd - kJet);
    if (u <= 0.0f || u >= 1.0f) return;
    const float up = 4.0f * u * (1.0f - u), high = 17.0f * up, bead = 25.0f * up;
    const int many = std::max(2, int(high * 1.6f));
    for (int i = 0; i <= many; ++i) {
        const float v = float(i) / float(many), r = (3.3f * (1.0f - v) * (1.0f - v) + 1.25f + 0.25f * std::sin(9.0f * v + age * 0.5f)) * (0.55f + 0.45f * up);
        const float cy = (y_ - high * v) * k;
        ball(c, x_ * k, cy, r * k, mix(kDeep, kBody, 0.45f + 0.55f * v), 0.8f);
        ball(c, (x_ - 0.35f * r) * k, cy, 0.4f * r * k, kFoam, 0.75f);
    }
    ball(c, x_ * k, (y_ - bead) * k, 1.9f * k, kBody, 0.95f);
    ball(c, (x_ - 0.55f) * k, (y_ - bead - 0.6f) * k, 0.9f * k, kFoam, 1.0f);
}

void FroggerSplash::draw_air(SpillCanvas& c, double t, float k) const {
    const float age = float(t - born_) + 1.0f;
    if (age <= 0.0f || age >= kLife) return;
    if (age < 7.0f) c.light(x_ * k, y_ * k, 16.0f * k, 200.0f, 235.0f, 255.0f, 0.4f * (1.0f - age / 7.0f));
    draw_crown(c, age, k, false);
    draw_jet(c, age, k);
    draw_crown(c, age, k, true);
    for (const Drop& d : drops_) {
        const float gone = age - d.start;
        if (gone <= 0.0f || gone >= d.flight()) continue;
        const auto at = [&](float when) { return std::array<float, 2>{x_ + d.along(when) * std::cos(d.a), y_ + d.along(when) * std::sin(d.a) * kSlant - d.high(when)}; };
        for (int tail = 3; tail >= 0; --tail) { // drawn out along its way
            const auto [px, py] = at(std::max(0.0f, gone - 0.55f * float(tail)));
            ball(c, px * k, py * k, d.size * (1.0f - 0.2f * float(tail)) * k, mix(kBody, kDeep, 0.2f * float(tail)), tail ? 0.45f : 0.95f);
        }
        const auto [px, py] = at(gone);
        ball(c, (px - 0.3f * d.size) * k, (py - 0.35f * d.size) * k, 0.5f * d.size * k, kFoam, 1.0f);
    }
}

} // namespace ae
