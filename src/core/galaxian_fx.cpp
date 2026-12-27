#include "core/galaxian_fx.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kNH = Galaxian::kNativeHeight, kFirst = Galaxian::kFirstLine;
constexpr int kShipCol = Galaxian::kShipColumn, kShipTiles = 4;
constexpr float kTurn = 6.2831853f;

float rnd(uint64_t& s) {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return float((s >> 33) & 0xFFFFFF) / float(0x1000000);
}

// A sprite's top line on the native picture (the first three show one line
// lower), from -kFirst up.
int sprite_row(uint8_t y_byte, int slot) { return int(uint8_t(240 - y_byte + (slot < 3 ? 1 : 0))) - kFirst; }

bool escort(int code) { return code >= 0x11 && code <= 0x17; }
bool flagship_sprite(int code) { return code >= 0x29 && code <= 0x2F; }
bool blank(int tile) { return tile == 0x10 || (tile >= 0x2C && tile <= 0x2F); }

// The middle of a sprite, upright.
void sprite_middle(const uint8_t* s, int slot, float& x, float& y) {
    x = float(kNH - 8 - sprite_row(s[0], slot));
    y = float(s[3]) + 8.0f;
}

} // namespace

void GalaxianFx::reset() {
    sparks_.clear();
    blasts_.clear();
    bursts_.clear();
    chunks_.clear();
    seen_ = 0;
}

// The pixels of w x h tiles from column col, line `line`, as `p` had them,
// at a scroll.
void GalaxianFx::tile_dots(const Galaxian& g, const Past& p, int col, int line, int w, int h, int scroll, std::vector<Dot>& out) {
    out.clear();
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            const uint8_t* pens = g.tile_pens(p.cells[size_t(((line + r) & 31) * 32 + col + c)]);
            const int colour = p.obj[size_t(col + c) * 2 + 1] & 7;
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) {
                    const int pen = pens[y * 8 + x];
                    if (!pen) continue;
                    const int row = (((line + r) * 8 + y - scroll) & 0xFF) - kFirst;
                    out.push_back({float(kNH - 1 - row) + 0.5f, float((col + c) * 8 + x) + 0.5f, g.colour(colour, pen)});
                }
        }
}

// The alien of the swarm that the explosion in `slot` stands for: the one
// that was last at its column (one column of tiles, or two), at the nearest
// even line.
bool GalaxianFx::swarm_dots(const Galaxian& g, int slot, std::vector<Dot>& out, bool& flagship) const {
    const uint8_t* s = &past(0).obj[0x40 + size_t(slot) * 4];
    const int middle = s[3] + 8;
    if (middle < Galaxian::kSwarmFirstColumn * 8 || middle >= (Galaxian::kSwarmLastColumn + 1) * 8) return false;
    const int w = middle % 8 ? 1 : 2, col = w == 1 ? middle / 8 : middle / 8 - 1;
    if (col < Galaxian::kSwarmFirstColumn) return false;
    const int scroll = past(0).obj[size_t(col) * 2];
    const int line = ((sprite_row(s[0], slot) + kFirst + scroll + 8) & 0xFF) / 16 * 2;
    for (int back = 1; back < seen_; ++back) {
        if (blank(past(back).cells[size_t(line * 32 + col)])) continue;
        tile_dots(g, past(back), col, line, w, 2, scroll, out);
        flagship = col == Galaxian::kSwarmFirstColumn;
        return !out.empty();
    }
    return false;
}

// The diving alien that the explosion in `slot` stands for.
bool GalaxianFx::diver_dots(const Galaxian& g, int slot, std::vector<Dot>& out, bool& flagship) const {
    out.clear();
    float x1, y1;
    sprite_middle(&past(0).obj[0x40 + size_t(slot) * 4], slot, x1, y1);
    for (int back = 1; back < seen_; ++back) {
        const uint8_t* s = &past(back).obj[0x40 + size_t(slot) * 4];
        const int code = s[1] & 0x3F;
        if (!escort(code) && !flagship_sprite(code)) continue;
        float x0, y0;
        sprite_middle(s, slot, x0, y0);
        if (std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)) > 16.0f) continue; // one parked there
        const uint8_t* pens = g.sprite_pens(code);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                if (const int pen = pens[(s[1] & 0x80 ? 15 - y : y) * 16 + (s[1] & 0x40 ? 15 - x : x)])
                    out.push_back({x1 + 7.5f - float(y), y1 - 7.5f + float(x), g.colour(s[2] & 7, pen)});
        flagship = flagship_sprite(code);
        return !out.empty();
    }
    return false;
}

void GalaxianFx::burst_alien(const std::vector<Dot>& dots, float cx, float cy, bool flagship) {
    const double f = double(frame_);
    uint64_t seed = frame_ * 1315423911ULL + uint64_t(cx * 8.0f) * 77ULL + uint64_t(cy);
    // The flash: the alien's own hue, toward white.
    float r = 0.0f, g = 0.0f, b = 0.0f;
    for (const Dot& d : dots) {
        r += float(d.colour >> 16 & 255);
        g += float(d.colour >> 8 & 255);
        b += float(d.colour & 255);
    }
    const float most = std::max({r, g, b});
    auto toward_white = [&](float v) { return most > 0.0f ? 255.0f * (0.45f + 0.55f * v / most) : 255.0f; };
    blasts_.push_back({cx, cy, f, flagship ? 1.0f : 0.7f, toward_white(r), toward_white(g), toward_white(b)});
    const float force = flagship ? 1.3f : 1.0f;
    for (const Dot& d : dots)
        for (int n = 0; n < 2; ++n) {
            const float dx = d.x - cx + (rnd(seed) - 0.5f) * 1.5f, dy = d.y - cy + (rnd(seed) - 0.5f) * 1.5f;
            const float speed = force * (0.9f + 2.0f * rnd(seed)) / std::max(0.5f, std::sqrt(dx * dx + dy * dy));
            sparks_.push_back({d.x, d.y, dx * speed, dy * speed, d.colour, f, 16.0f + 14.0f * rnd(seed)});
        }
    for (int n = 0; n < (flagship ? 80 : 40); ++n) {
        const float a = rnd(seed) * kTurn, u = rnd(seed), speed = force * (0.6f + 2.4f * u * u + 0.4f * rnd(seed));
        sparks_.push_back({cx, cy, std::cos(a) * speed, std::sin(a) * speed, 0, f, 12.0f + (flagship ? 24.0f : 16.0f) * rnd(seed)});
    }
}

void GalaxianFx::burst_ship(const std::vector<Dot>& dots, float cx, float cy) {
    const double f = double(frame_);
    uint64_t seed = frame_ * 2654435761ULL + 12345ULL;
    bursts_.push_back({cx, cy, f, 1.0f});
    for (int n = 0; n < 5; ++n) { // smaller blasts going off around it
        const float a = rnd(seed) * kTurn, far = 6.0f + 12.0f * rnd(seed);
        const double when = f + 3.0 + 3.0 * n + 2.0 * double(rnd(seed));
        bursts_.push_back({cx + std::cos(a) * far, cy + std::sin(a) * far * 0.8f, when, 0.35f + 0.3f * rnd(seed)});
    }
    for (const Dot& d : dots)
        for (int n = 0; n < 2; ++n) {
            const float dx = d.x - cx + (rnd(seed) - 0.5f) * 2.0f, dy = d.y - cy + (rnd(seed) - 0.5f) * 2.0f;
            const float speed = (1.2f + 3.2f * rnd(seed)) / std::max(0.5f, std::sqrt(dx * dx + dy * dy));
            sparks_.push_back({d.x, d.y, dx * speed, dy * speed, d.colour, f, 24.0f + 24.0f * rnd(seed), 0.02f});
        }
    for (int n = 0; n < 14; ++n) {
        const float a = rnd(seed) * kTurn, speed = 1.4f + 2.6f * rnd(seed);
        chunks_.push_back({cx, cy, std::cos(a) * speed, std::sin(a) * speed - 0.8f, f, 40.0f + 30.0f * rnd(seed)});
    }
    for (int n = 0; n < 220; ++n) {
        const float a = rnd(seed) * kTurn, u = rnd(seed), speed = 0.8f + 4.6f * u * u + 0.8f * rnd(seed), far = 4.0f * rnd(seed);
        sparks_.push_back({cx + std::cos(a) * far, cy + std::sin(a) * far, std::cos(a) * speed, std::sin(a) * speed, 0, f,
                           26.0f + 34.0f * rnd(seed), 0.012f * rnd(seed)});
    }
}

void GalaxianFx::update(const Galaxian& g) {
    if (seen_ > 0 && g.frame_count() != frame_ + 1) reset();
    frame_ = g.frame_count();
    seen_ = std::min(seen_ + 1, kPast);
    Past& now = past_[size_t(frame_ % kPast)];
    now.obj = g.object_ram();
    for (size_t i = 0; i < now.cells.size(); ++i) now.cells[i] = g.cell_code(int(i));

    const double f = double(frame_);
    std::erase_if(sparks_, [&](const Spark& s) { return f - s.born > double(s.life) + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) { return f - b.born > blast_life(b.scale) + 1.0; });
    std::erase_if(bursts_, [&](const Burst& b) { return f - b.born > burst_life(b.scale) + 1.0; });
    std::erase_if(chunks_, [&](const Chunk& c) { return f - c.born > double(c.life) + 1.0; });
    if (seen_ < 2 || g.booting()) return;

    // An alien hit: a sprite takes the first picture of its explosion, the
    // first one for those of the swarm.
    std::vector<Dot> dots;
    for (int i = 0; i < 8; ++i) {
        const size_t s = 0x40 + size_t(i) * 4;
        if ((now.obj[s + 1] & 0x3F) != 0x1C || (past(1).obj[s + 1] & 0x3F) == 0x1C) continue;
        const int row = sprite_row(now.obj[s], i);
        if (row <= -8 || row >= kNH - 8 || now.obj[s + 3] < 8 || now.obj[s + 3] >= 248) continue; // parked
        bool flagship = false;
        float cx, cy;
        sprite_middle(&now.obj[s], i, cx, cy);
        if (diver_dots(g, i, dots, flagship)) ++divers_hit_;
        else if (swarm_dots(g, i, dots, flagship)) {
            ++swarm_hit_;
            // The game puts its explosion a few pixels beside the alien.
            float left = 1e9f, right = -1e9f;
            for (const Dot& d : dots) {
                left = std::min(left, d.x);
                right = std::max(right, d.x);
            }
            cx = (left + right) / 2.0f;
        } else ++unknown_;
        flagships_hit_ += flagship;
        burst_alien(dots, cx, cy, flagship);
    }
    // The ship: the first tile of its explosion's first picture (C0).
    for (int line = 0; line < 32; ++line) {
        const size_t at = size_t(line * 32 + kShipCol);
        if (now.cells[at] != 0xC0 || now.cells[at + 1] != 0xC1 || past(1).cells[at] == 0xC0) continue;
        tile_dots(g, past(1), kShipCol, line, kShipTiles, kShipTiles, now.obj[size_t(kShipCol) * 2], dots);
        const float cx = g.ship_centre_x();
        float cy = 0.0f; // the ship is not at the middle of its tiles
        for (const Dot& d : dots) cy += d.y / float(dots.size());
        burst_ship(dots, cx, dots.empty() ? float((kShipCol + 2) * 8) : cy);
        ++ships_lost_;
        break;
    }
}

void GalaxianFx::draw(double t, int k, std::vector<uint32_t>& out) const {
    const int w = Galaxian::kScreenWidth * k, h = Galaxian::kScreenHeight * k;
    if (out.size() != size_t(w) * size_t(h)) return;
    SpillCanvas to{out, w, h};
    draw_explosions(to, t, float(k));
}

bool GalaxianFx::spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    return draw_spilt(Galaxian::kScreenWidth * k, Galaxian::kScreenHeight * k, k, out, box,
                      [&](SpillCanvas& to) { draw_explosions(to, t, float(k)); });
}

void GalaxianFx::draw_explosions(SpillCanvas& to, double t, float k) const {
    auto light = [&](float x, float y, float r, float red, float green, float blue, float strength) {
        to.light(x * k, y * k, r * k, red, green, blue, strength);
    };
    auto ring = [&](float x, float y, float radius, float thick, float red, float green, float blue, float strength) {
        const int n = int(radius * 2.4f) + 10;
        for (int i = 0; i < n; ++i) {
            const float a = kTurn * float(i) / float(n);
            light(x + std::cos(a) * radius, y + std::sin(a) * radius, thick, red, green, blue, strength);
        }
    };
    // An alien's flash and shock wave.
    for (const Blast& b : blasts_) {
        const double age = t - b.born, life = blast_life(b.scale);
        if (age < 0.0 || age > life) continue;
        const float u = float(age / life), v = 1.0f - u, flash = std::max(0.0f, 1.0f - u * 2.2f);
        light(b.x, b.y, (10.0f + 16.0f * u) * b.scale, b.r, b.g, b.b, 0.9f * flash * flash);
        light(b.x, b.y, (3.5f + 4.0f * u) * b.scale, 255.0f, 255.0f, 255.0f, 0.9f * flash);
        ring(b.x, b.y, (4.0f + 30.0f * (1.0f - v * v)) * b.scale, 1.4f + 1.4f * u, b.r * 0.8f, b.g * 0.8f, b.b * 0.8f, 0.5f * v * v);
    }
    // The ship's.
    for (const Burst& b : bursts_) {
        const double age = t - b.born, life = burst_life(b.scale);
        if (age < 0.0 || age > life) continue;
        const float u = float(age / life), v = 1.0f - u;
        if (b.scale >= 1.0f) {
            // A flash that lights up all that is around for a moment (soft: a
            // whole screen lit would show the picture's edges in the bezel).
            if (age < 6.0) light(b.x, b.y, 90.0f, 255.0f, 220.0f, 170.0f, 0.4f * (1.0f - float(age) / 6.0f));
            // Two shock waves, a fast bluish one and a slower orange one,
            // over a dull red glow.
            const float fast = u / 0.55f;
            if (fast < 1.0f) {
                const float left = (1.0f - fast) * (1.0f - fast);
                ring(b.x, b.y, 6.0f + 64.0f * (1.0f - left), 1.6f + 1.6f * fast, 190.0f, 220.0f, 255.0f, 0.7f * left);
            }
            ring(b.x, b.y, 4.0f + 42.0f * (1.0f - v * v), 2.4f + 2.6f * u, 255.0f, 140.0f, 50.0f, 0.45f * v * v);
            light(b.x, b.y, 18.0f + 14.0f * u, 255.0f, 70.0f, 20.0f, 0.35f * v);
        }
        light(b.x, b.y, (16.0f + 30.0f * u) * b.scale, 255.0f, 200.0f, 110.0f, 1.2f * v * v);
        light(b.x, b.y, (6.0f + 8.0f * u) * b.scale, 255.0f, 255.0f, 255.0f, 1.5f * v * v);
    }
    // Its burning pieces: a hot head and a trail of fire.
    for (const Chunk& c : chunks_) {
        const double age = t - c.born;
        if (age < 0.0 || age > double(c.life)) continue;
        const float u = float(age) / c.life, fade = std::pow(1.0f - u, 1.2f);
        for (int d = 0; d < 7; ++d) {
            constexpr float drag = 0.04f, fall = 0.03f;
            const float a = std::max(0.0f, float(age) - float(d) * 1.6f), m = (1.0f - std::exp(-drag * a)) / drag;
            const float x = c.x + c.vx * m, y = c.y + c.vy * m + 0.5f * fall * a * a;
            const float tail = 1.0f - float(d) / 7.0f, hot = std::max(0.0f, 1.0f - u * 2.0f) * tail;
            light(x, y, 1.0f + 1.4f * tail, 255.0f, 120.0f + 135.0f * hot, 30.0f + 200.0f * hot * hot, 0.8f * fade * tail);
            if (d == 0) light(x, y, 4.5f, 255.0f, 130.0f, 40.0f, 0.16f * fade);
        }
    }
    for (const Spark& s : sparks_) {
        const double age = t - s.born;
        if (age < 0.0 || age > double(s.life)) continue;
        constexpr float drag = 0.08f;
        const float a = float(age), d = (1.0f - std::exp(-drag * a)) / drag, u = a / s.life;
        const float x = s.x + s.vx * d, y = s.y + s.vy * d + 0.5f * s.fall * a * a;
        if (!s.colour) { // an ember: white hot, then yellow, orange, dark red
            const float g = 217.0f * std::max(0.0f, 1.0f - u * 1.4f) + 40.0f * (1.0f - u), b = 230.0f * std::max(0.0f, 1.0f - u * 4.0f);
            const float fade = std::pow(1.0f - u, 1.3f), r = 1.1f + 1.6f * u;
            light(x, y, r, 255.0f, g, b, 0.9f * fade);
            light(x, y, r * 2.5f, 255.0f, g * 0.7f, b * 0.5f, 0.10f * fade);
            continue;
        }
        // A pixel: its colour at full brightness, white hot at the start.
        float c[3] = {float(s.colour >> 16 & 255), float(s.colour >> 8 & 255), float(s.colour & 255)};
        const float most = std::max({c[0], c[1], c[2], 1.0f}), hot = std::max(0.0f, 1.0f - a / 6.0f);
        for (float& v : c) {
            v *= 255.0f / most;
            v += (255.0f - v) * hot;
        }
        const float fade = std::pow(1.0f - u, 1.5f);
        light(x, y, 1.5f, c[0], c[1], c[2], fade);
        light(x, y, 3.8f, c[0], c[1], c[2], 0.10f * fade);
    }
}

} // namespace ae
