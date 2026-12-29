#include "core/gorf_fx.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = Gorf::kScreenWidth, kH = Gorf::kScreenHeight;
constexpr float kSparkDrag = 0.06f, kPieceDrag = 0.025f;
constexpr double kShipFlash = 26.0, kShipFrames = 60.0;
constexpr uint16_t kFirstChip = 0xD3F4, kLastChip = 0xD6B4; // the flagship's pieces

struct Rgb {
    float r, g, b;
};
Rgb rgb(uint32_t c) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; }
Rgb mix(Rgb a, Rgb b, float u) { return {a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u}; }
uint32_t clip(float v) { return uint32_t(std::clamp(v, 0.0f, 255.0f)); }

// The shots' halo, the same in every mission: pale, a little blue.
constexpr Rgb kHalo{130.0f, 220.0f, 255.0f};
constexpr float kHaloPower = 0.34f;
// The force field's: how far it spreads, in pixels, and how strong in its middle.
constexpr float kFieldSpread = 3.2f, kFieldPower = 0.46f, kFieldFrames = 6.0f;
constexpr int kFieldReach = 9;

struct Canvas {
    std::vector<uint32_t>& out;
    int w, h;
    int left = 0, top = 0; // where it is, in fine pixels from the picture's corner
    // Its top byte is how much it hides what it will be laid on (the colours
    // are already multiplied by it; light alone hides nothing).
    bool layer = false;
    GorfFx::Box* reach = nullptr; // nothing drawn: only where it would be, out of the picture

    uint32_t& at(int x, int y) { return out[size_t(y - top) * size_t(w) + size_t(x - left)]; }
    // Adds light.
    void light(int x, int y, Rgb c, float s) {
        uint32_t& p = at(x, y);
        const Rgb q = rgb(p);
        p = (p & 0xFF000000u) | clip(q.r + c.r * s) << 16 | clip(q.g + c.g * s) << 8 | clip(q.b + c.b * s);
    }
    // Covers: s 1 hides what is under.
    void cover(int x, int y, Rgb c, float s) {
        uint32_t& p = at(x, y);
        s = std::clamp(s, 0.0f, 1.0f);
        const Rgb q = mix(rgb(p), c, s);
        const float hides = float(p >> 24);
        p = (layer ? clip(hides + (255.0f - hides) * s) << 24 : 0u) | clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
    }
    // Calls f(x, y, dx, dy) for each fine pixel of the square around a point.
    template <class F> void around(float cx, float cy, float r, F&& f) {
        const int x0 = std::max(left, int(std::floor(cx - r))), x1 = std::min(left + w - 1, int(std::ceil(cx + r)));
        const int y0 = std::max(top, int(std::floor(cy - r))), y1 = std::min(top + h - 1, int(std::ceil(cy + r)));
        if (reach) {
            // (the margins are the same all round)
            const bool outside = x0 < 0 || y0 < 0 || x1 >= w + 2 * left || y1 >= h + 2 * top;
            if (outside && x0 <= x1 && y0 <= y1) reach->add(x0, y0, x1 + 1, y1 + 1);
            return;
        }
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) f(x, y, float(x) + 0.5f - cx, float(y) + 0.5f - cy);
    }
    // One game pixel, s fine ones wide.
    void dot(int gx, int gy, int s, uint32_t c) {
        const int x0 = std::max(left, gx * s), x1 = std::min(left + w, (gx + 1) * s);
        const int y0 = std::max(top, gy * s), y1 = std::min(top + h, (gy + 1) * s);
        if (x0 >= x1 || y0 >= y1) return;
        if (reach) {
            if (x0 < 0 || y0 < 0 || x1 > w + 2 * left || y1 > h + 2 * top) reach->add(x0, y0, x1, y1);
            return;
        }
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) at(x, y) = (layer ? 0xFF000000u : 0u) | (c & 0xFFFFFFu);
    }
    void glow(float cx, float cy, float r, Rgb c, float s) {
        if (r <= 0.0f || s <= 0.0f) return;
        around(cx, cy, r, [&](int x, int y, float dx, float dy) {
            const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q > 0.0f) light(x, y, c, q * q * s);
        });
    }
    // A thin mist: as light on the blue sky of the first mission as on the black
    // of the others (light added to the sky would turn it nearly white).
    void haze(float cx, float cy, float r, Rgb c, float s) {
        around(cx, cy, r, [&](int x, int y, float dx, float dy) {
            const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q <= 0.0f) return;
            const Rgb own = rgb(at(x, y));
            // What is already bright (the shot itself) keeps its colour.
            const float free = 1.0f - std::max(own.r - 60.0f, 0.0f) / 195.0f;
            cover(x, y, c, q * q * s * free);
        });
    }
    // A soft ball that hides what is behind: seen on the blue sky too.
    void ball(float cx, float cy, float r, Rgb c, float s) {
        if (r <= 0.0f || s <= 0.0f) return;
        around(cx, cy, r, [&](int x, int y, float dx, float dy) {
            const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q > 0.0f) cover(x, y, c, std::min(1.0f, 1.6f * q) * s);
        });
    }
};

// How far something thrown at speed 1 has gone after `age` frames, the air slowing it down.
float thrown(float age, float drag) { return (1.0f - std::exp(-drag * age)) / drag; }

} // namespace

void GorfFx::reset() {
    sparks_.clear();
    pieces_.clear();
    blasts_.clear();
    flashes_.clear();
    rays_.clear();
    lit_.clear();
    dots_.clear();
    field_.fill({});
    most_near_ = 0;
    ship_born_ = -kShipFrames;
    valid_ = false;
}

float GorfFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

// The sparks take the colours the board has at that place.
void GorfFx::burst(const Gorf& g, float x, float y, float scale, int sparks, double born) {
    const int px = std::clamp(int(x), 0, kW - 1), py = std::clamp(int(y), 0, kH - 1);
    uint32_t colours[4] = {0xFFE080u, 0, 0, 0};
    for (int v = 1; v < 4; ++v) colours[v] = g.shade(px, py, v);
    const Rgb own = mix(rgb(colours[1]), {255.0f, 200.0f, 110.0f}, 0.5f);
    const uint32_t colour = clip(own.r) << 16 | clip(own.g) << 8 | clip(own.b);
    flashes_.push_back({x, y, std::sqrt(scale), colour, born, scale > 3.0f ? 420.0f : scale > 1.0f ? 75.0f : 26.0f});
    if (!explosions) return; // the game's own drawings
    for (int i = 0; i < sparks; ++i) {
        const float a = random(0.0f, kTurn), speed = random(0.25f, 2.0f) * std::sqrt(scale);
        sparks_.push_back({x + std::cos(a) * random(0.0f, 4.0f), y + std::sin(a) * random(0.0f, 4.0f), std::cos(a) * speed, std::sin(a) * speed,
                           colours[i % 4], born, random(16.0f, 34.0f) * std::sqrt(scale), random(0.7f, 1.4f)});
    }
    blasts_.push_back({x, y, scale, colour, born});
}

// The rest of each ray, at the pace of the game's own part.
void GorfFx::follow_rays(const Gorf& g) {
    constexpr int wide = kW + 2 * kMargin, high = kH + 2 * kMargin;
    for (Ray& r : rays_) ++r.step;
    for (const Gorf::Ray& r : g.rays()) {
        rays_x_ = r.x;
        rays_y_ = r.y;
        if (r.shown < r.steps) rays_.push_back({r, 0});
    }
    if (rays_.empty() && dots_.empty() && lit_.empty()) return;
    // The game clears its bitmap: the rest goes with it.
    int near = 0;
    for (int y = int(rays_y_) - 6; y <= int(rays_y_) + 6; ++y)
        for (int x = int(rays_x_) - 6; x <= int(rays_x_) + 6; ++x) {
            const int row = x - Gorf::kUprightX, bx = Gorf::kUprightY - y;
            if (row >= 0 && row < Gorf::kBitmapRows && bx >= 0 && bx < Gorf::kBitmapPixels)
                near += (g.bitmap()[size_t(row * 80 + bx / 4)] >> (6 - 2 * (bx & 3)) & 3) == 3;
        }
    most_near_ = std::max(most_near_, near);
    dots_.clear();
    if (most_near_ >= 8 && near < most_near_ / 4) {
        rays_.clear();
        lit_.clear();
        most_near_ = 0;
        return;
    }
    if (lit_.empty()) lit_.assign(size_t(wide) * size_t(high), 0);
    for (const Ray& r : rays_) {
        if (r.step < r.way.shown) continue;
        const float n = float(r.step + 1);
        const int x = int(std::floor(r.way.x + r.way.vx * n)) + kMargin, y = int(std::floor(r.way.y + r.way.vy * n)) + kMargin;
        if (x >= 0 && x < wide && y >= 0 && y < high) lit_[size_t(y) * size_t(wide) + size_t(x)] ^= 1;
    }
    std::erase_if(rays_, [](const Ray& r) { return r.step + 1 >= r.way.steps; });
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x)
            if (lit_[size_t(y) * size_t(wide) + size_t(x)]) {
                // Black between two sparkles, or once the game has put out its
                // colours: that would only stain what is around the picture.
                const uint32_t c = g.shade(x - kMargin, std::clamp(y - kMargin, 0, kH - 1), 3) & 0xFFFFFFu;
                const bool inside = x >= kMargin && x < kMargin + kW && y >= kMargin && y < kMargin + kH;
                if (c || inside) dots_.push_back({x - kMargin, y - kMargin, c});
            }
}

void GorfFx::update(const Gorf& g, const GorfMotion& motion) {
    const uint64_t f = g.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    follow_field(g);
    valid_ = true;
    frame_ = f;
    const double now = double(f);
    follow_rays(g);
    std::erase_if(sparks_, [&](const Spark& s) { return now - s.born > s.life + 1.0; });
    std::erase_if(pieces_, [&](const Piece& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) { return now - b.born > (kRingFrames + 4.0) * std::max(1.0f, b.scale); });

    std::erase_if(flashes_, [&](const Flash& p) { return now - p.born > p.life + 1.0; });

    auto already = [&](float x, float y) { // the same one, drawn again
        return std::any_of(flashes_.begin(), flashes_.end(), [&](const Flash& b) { return b.life > 20.0f && now - b.born < 20.0 && std::hypot(b.x - x, b.y - y) < 3.0f; });
    };
    for (const GorfMotion::Thing& th : motion.things()) {
        const float x = float(th.now.left) + float(th.now.w) / 2.0f, y = float(th.now.top) + float(th.now.h) / 2.0f;
        if (th.source == Gorf::kFlagshipPicture) {
            flagship_x_ = x;
            flagship_y_ = y;
        }
        if (!th.fresh) continue;
        if (th.source == Gorf::kFirstBlast && !already(x, y)) {
            enemies_ += explosions;
            burst(g, x, y, 1.0f, 64, now);
        } else if (th.source == Gorf::kFirstShipBlast && std::abs(now - ship_born_) > kShipFrames) {
            ships_ += explosions; // (the game shows two clouds, one after the other)
            ship_born_ = now;
            burst(g, x, y, 2.4f, 170, now);
            for (int i = 0; explosions && i < 12; ++i) {
                const float a = kTurn * (float(i) + random(-0.3f, 0.3f)) / 12.0f, speed = random(0.6f, 1.9f);
                pieces_.push_back({x, y, std::cos(a) * speed, std::sin(a) * speed, i % 2 ? 0xFFB040u : 0xFFE8A0u, now, random(34.0f, 60.0f)});
            }
        } else if (th.source >= kFirstChip && th.source <= kLastChip) {
            chips_ += explosions;
            flashes_.push_back({x, y, 0.8f, 0xFFB060u, now, 14.0f});
            for (int i = 0; explosions && i < 16; ++i) {
                const float a = random(0.0f, kTurn), speed = random(0.3f, 1.5f);
                sparks_.push_back({x, y, std::cos(a) * speed, std::sin(a) * speed, i % 2 ? 0xFFF4C0u : 0xFFA040u, now, random(9.0f, 20.0f), random(0.6f, 1.0f)});
            }
        }
    }
    if (g.events().blown) {
        flagships_ += explosions;
        burst(g, flagship_x_, flagship_y_, 4.0f, 260, now);
        for (int i = 0; explosions && i < 22; ++i) {
            const float a = random(0.0f, kTurn), speed = random(0.8f, 2.8f);
            pieces_.push_back({flagship_x_ + random(-20.0f, 20.0f), flagship_y_, std::cos(a) * speed, std::sin(a) * speed,
                               i % 2 ? 0xFFB040u : 0xFFE8A0u, now, random(50.0f, 90.0f)});
        }
    }
}

std::vector<GorfFx::Shine> GorfFx::shines(double t) const {
    std::vector<Shine> out;
    for (const Flash& p : flashes_) {
        const float age = float(t - p.born) + 1.0f, left = 1.0f - age / p.life;
        if (age < 0.0f || left <= 0.0f) continue;
        // White hot at first, then its own colour, going out; a big fire flickers.
        const Rgb own = mix(rgb(p.colour), {255.0f, 236.0f, 200.0f}, left * left * 0.35f);
        float much = left * std::sqrt(left) / 255.0f;
        if (p.life > 60.0f) much *= 0.84f + 0.10f * std::sin(0.31f * age) + 0.06f * std::sin(0.73f * age);
        out.push_back({p.x, p.y, p.size, {own.r * much, own.g * much, own.b * much}});
    }
    return out;
}

// Its light comes and goes in the time the motion fades the field.
void GorfFx::follow_field(const Gorf& g) {
    std::array<int, Gorf::kFieldWidth> tops;
    int left = 0;
    const bool there = g.force_field(tops, left);
    if (there) field_left_ = left;
    Rgb sum{0.0f, 0.0f, 0.0f};
    for (size_t i = 0; i < field_.size(); ++i) {
        Column& c = field_[i];
        const bool lit = tops[i] >= 0;
        if (lit) {
            if (tops[i] != c.top) c.now = 0.0f; // another mission's
            c.top = tops[i];
            for (int y = 0; y < Gorf::kFieldHeight; ++y) {
                const Rgb own = rgb(g.shade(left + int(i), c.top + y, 3));
                sum = {sum.r + own.r, sum.g + own.g, sum.b + own.b};
            }
        }
        c.before = c.now;
        c.now = std::clamp(c.now + (lit ? 1.0f : -1.0f) / kFieldFrames, 0.0f, 1.0f);
        if (!valid_) c.before = c.now = lit ? 1.0f : 0.0f;
    }
    // Its sparkle's colour, at full strength.
    if (const float most = std::max({sum.r, sum.g, sum.b}); most > 0.0f)
        field_colour_ = clip(sum.r / most * 255.0f) << 16 | clip(sum.g / most * 255.0f) << 8 | clip(sum.b / most * 255.0f);
}

float GorfFx::field_light() const {
    float sum = 0.0f;
    for (const Column& c : field_) sum += c.now;
    return sum / float(field_.size());
}

// A mist around the field: each of its columns blurred, so that it thins out
// at the holes. The field keeps its own pixels.
void GorfFx::draw_field(double t, int k, std::vector<uint32_t>& out) const {
    const float u = float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0));
    std::array<float, size_t(Gorf::kFieldWidth)> power;
    bool any = false;
    for (size_t i = 0; i < field_.size(); ++i) {
        power[i] = field_[i].before + (field_[i].now - field_[i].before) * u;
        any = any || power[i] > 0.0f;
    }
    if (!any) return;
    // A column's light by the distance to its middle, in fine pixels.
    const int high = (kFieldReach * 2 + Gorf::kFieldHeight) * k, wide = (kFieldReach * 2 + 1) * k;
    std::vector<float> down(static_cast<size_t>(high)), across(static_cast<size_t>(wide));
    auto fill = [&](std::vector<float>& v) {
        for (size_t i = 0; i < v.size(); ++i) {
            const float d = (float(i) + 0.5f - float(v.size()) / 2.0f) / float(k) / kFieldSpread;
            v[i] = std::max(0.0f, std::exp(-0.5f * d * d) - 0.01f);
        }
    };
    fill(down);
    fill(across);
    float whole = 0.0f; // of all the columns, in the middle of a flat field
    for (const float a : across) whole += a / float(k);
    Canvas c{out, kW * k, kH * k};
    const Rgb own = rgb(field_colour_);
    std::vector<float> line(size_t(kH * k)); // one column of the picture
    for (int px = std::max(0, (field_left_ - kFieldReach) * k); px < std::min(kW, field_left_ + Gorf::kFieldWidth + kFieldReach) * k; ++px) {
        const int over = px / k - field_left_; // the field's column there
        int from = kH * k, to = 0;
        for (int i = std::max(0, over - kFieldReach); i <= std::min(Gorf::kFieldWidth - 1, over + kFieldReach); ++i) {
            if (power[size_t(i)] <= 0.0f) continue;
            const int top = (field_[size_t(i)].top - kFieldReach) * k, y0 = std::max(0, top), y1 = std::min(kH * k, top + high);
            const float light = power[size_t(i)] * across[size_t(px - (field_left_ + i - kFieldReach) * k)] / whole * kFieldPower;
            for (int y = y0; y < y1; ++y) line[size_t(y)] += light * down[size_t(y - top)];
            from = std::min(from, y0);
            to = std::max(to, y1);
        }
        if (over >= 0 && over < Gorf::kFieldWidth)
            for (int y = 0; y < Gorf::kFieldHeight * k; ++y) line[size_t(field_[size_t(over)].top * k + y)] *= 1.0f - power[size_t(over)];
        for (int y = from; y < to; ++y) {
            if (line[size_t(y)] > 0.0f) c.cover(px, y, own, line[size_t(y)]);
            line[size_t(y)] = 0.0f;
        }
    }
}

void GorfFx::draw(const GorfMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    Canvas c{out, kW * k, kH * k};
    const float s = float(k);
    if (lights) {
        draw_field(t, k, out);
        for (const GorfMotion::Thing& th : motion.things()) {
            float radius = 0.0f;
            switch (th.kind) {
            case Gorf::Picture::Shot: radius = 8.0f; break;
            case Gorf::Picture::Bomb: radius = 6.5f; break;
            case Gorf::Picture::WarpShot:
            case Gorf::Picture::FlagshipShot: radius = 6.0f + 0.8f * float(std::max(th.now.w, th.now.h)); break;
            default: continue;
            }
            const GorfMotion::Place p = motion.place(th, t);
            c.haze(float(p.x) * s, float(p.y) * s, radius * s, kHalo, kHaloPower);
        }
    }
    draw_explosions(c, t, s);
}

bool GorfFx::spill(double t, int k, std::vector<uint32_t>& out, Box& box) const {
    box = {};
    const int m = kMargin * k - 1;
    Canvas c{out, kW * k + 2 * m, kH * k + 2 * m, -m, -m, true, &box};
    draw_explosions(c, t, float(k));
    if (box.empty()) return false;
    // One clear pixel all round, for the filtering when it is enlarged.
    box = {box.x0 - 1, box.y0 - 1, box.x1 + 1, box.y1 + 1};
    out.assign(size_t(box.width()) * size_t(box.height()), 0);
    Canvas part{out, box.width(), box.height(), box.x0, box.y0, true};
    draw_explosions(part, t, float(k));
    return true;
}

template <class C> void GorfFx::draw_explosions(C& c, double t, float s) const {
    if (explosions)
        for (const Dot& d : dots_) c.dot(d.x, d.y, int(s), d.colour);
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born) + 1.0f;
        if (age < 0.0f) continue;
        const float x = b.x * s, y = b.y * s, size = std::sqrt(b.scale);
        const Rgb own = rgb(b.colour);
        const float flash = 1.0f - age / float((b.scale > 1.0f ? kShipFlash : kFlashFrames) * size / (b.scale > 1.0f ? 1.6 : 1.0));
        if (flash > 0.0f) {
            const float r = (6.0f + 5.0f * (1.0f - flash)) * size * s;
            c.glow(x, y, r * 3.2f, own, 0.55f * flash);
            c.ball(x, y, r * (0.5f + 0.5f * flash), mix(own, {255.0f, 252.0f, 235.0f}, flash), flash);
        }
        // The shock wave.
        const float u = age / (float(kRingFrames) * size);
        if (u < 1.0f) {
            const float r = 26.0f * size * s * (1.0f - (1.0f - u) * (1.0f - u)), wide = (1.0f + 1.6f * (1.0f - u)) * s;
            const float fade = (1.0f - u) * (1.0f - u) * 0.8f;
            c.around(x, y, r + wide, [&](int px, int py, float dx, float dy) {
                const float d2 = dx * dx + dy * dy, in = std::max(0.0f, r - wide);
                if (d2 < in * in) return;
                const float d = std::abs(std::sqrt(d2) - r) / wide;
                if (d < 1.0f) c.cover(px, py, mix(own, {255.0f, 245.0f, 220.0f}, 0.5f), (1.0f - d) * fade);
            });
        }
    }
    for (const Piece& p : pieces_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        for (int i = 5; i >= 0; --i) { // the trail, then the piece
            const float a = age - 1.6f * float(i);
            if (a < 0.0f) continue;
            const float gone = thrown(a, kPieceDrag), left = 1.0f - age / p.life;
            const float x = (p.x + p.vx * gone) * s, y = (p.y + p.vy * gone) * s;
            const Rgb fire = i ? mix({255.0f, 170.0f, 60.0f}, {190.0f, 40.0f, 20.0f}, float(i) / 5.0f) : rgb(p.colour);
            c.ball(x, y, (1.9f - 0.2f * float(i)) * s * (0.4f + 0.6f * left), fire, (i ? 0.55f : 1.0f) * std::min(1.0f, 2.0f * left));
        }
    }
    for (const Spark& p : sparks_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life, gone = thrown(age, kSparkDrag);
        c.ball((p.x + p.vx * gone) * s, (p.y + p.vy * gone) * s, p.size * s * (0.35f + 0.65f * left), mix(rgb(p.colour), {255.0f, 250.0f, 230.0f}, left * left * 0.7f),
               std::min(1.0f, 1.8f * left));
    }
}

} // namespace ae
