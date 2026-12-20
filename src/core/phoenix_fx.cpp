#include "core/phoenix_fx.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kW = Phoenix::kScreenWidth, kH = Phoenix::kScreenHeight;
constexpr int kF = PhoenixFx::kFactor;
constexpr float kPi = 3.14159265358979f;

// A small deterministic random number in [0, 1).
float rnd(uint64_t& s) {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return float((s >> 33) & 0xFFFFFF) / float(0x1000000);
}

// Adds a soft round spot (centre and radius in fine pixels) to the picture,
// saturating: weight (1 - d²/r²)², times strength, of colour rgb (0..255).
void splat(std::vector<uint32_t>& out, float cx, float cy, float r, float red, float green, float blue, float strength) {
    if (strength <= 0.0f || r <= 0.0f) return;
    const int W = kW * kF, H = kH * kF;
    const int x0 = std::max(0, int(std::floor(cx - r))), x1 = std::min(W - 1, int(std::ceil(cx + r)));
    const int y0 = std::max(0, int(std::floor(cy - r))), y1 = std::min(H - 1, int(std::ceil(cy + r)));
    const float inv = 1.0f / (r * r);
    for (int y = y0; y <= y1; ++y) {
        const float dy = float(y) + 0.5f - cy;
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx;
            const float q = 1.0f - (dx * dx + dy * dy) * inv;
            if (q <= 0.0f) continue;
            const float w = q * q * strength;
            uint32_t& p = out[size_t(y) * size_t(W) + size_t(x)];
            const int pr = std::min(255, int((p >> 16) & 255) + int(red * w));
            const int pg = std::min(255, int((p >> 8) & 255) + int(green * w));
            const int pb = std::min(255, int(p & 255) + int(blue * w));
            p = 0xFF000000u | uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
    }
}

void rgb(uint32_t c, float& r, float& g, float& b) {
    r = float((c >> 16) & 255);
    g = float((c >> 8) & 255);
    b = float(c & 255);
}

uint32_t pack(float r, float g, float b) {
    return 0xFF000000u | uint32_t(std::clamp(int(r), 0, 255)) << 16 | uint32_t(std::clamp(int(g), 0, 255)) << 8 |
           uint32_t(std::clamp(int(b), 0, 255));
}

bool lit(uint32_t c) { return (c & 0xFFFFFF) != 0; }

// A ring of light (radius in game pixels) around (x, y).
void ring(std::vector<uint32_t>& out, float x, float y, float radius, float r, float g, float b, float strength) {
    const float F = float(kF);
    const int n = std::max(16, int(radius * 5.0f));
    for (int k = 0; k < n; ++k) {
        const float a = 2.0f * kPi * float(k) / float(n);
        splat(out, (x + radius * std::cos(a)) * F, (y + radius * std::sin(a)) * F, 2.2f * F, r, g, b, strength);
    }
}

bool bomb_tile(uint8_t c) { return c == 0x6A || c == 0x6B || c == 0x8A || c == 0x8B; }

} // namespace

// ------------------------------------------------------------ smooth motion

namespace {

// Things that move every frame, or are not things: not followed.
bool followed(uint8_t c) { return c >= 0x30 && c < 0xC0 && !Phoenix::shot_tile(c) && !Phoenix::ship_tile(c); }

} // namespace

void PhoenixFx::follow(const Phoenix& p, double t) {
    // The groups of pixels of this frame (pixels at most 2 apart), below
    // the score lines.
    const size_t N = size_t(kW) * kH;
    owner_.assign(N, -1);
    std::vector<int16_t> comp(N, -1);
    struct Group {
        float x = 0, y = 0;
        int n = 0;
    };
    std::vector<Group> groups;
    std::vector<int> stack;
    std::vector<uint8_t> mark(N, 0);
    for (int y = 24; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const Phoenix::FgPixel f = p.fg_pixel(x, y);
            mark[size_t(y) * kW + size_t(x)] = f.pixel && followed(f.code);
        }
    for (int y = 24; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const size_t i0 = size_t(y) * kW + size_t(x);
            if (!mark[i0] || comp[i0] >= 0 || groups.size() >= 30000) continue;
            const int16_t id = int16_t(groups.size());
            groups.push_back({});
            Group& g = groups.back();
            comp[i0] = id;
            stack.assign(1, int(i0));
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                const int cx = i % kW, cy = i / kW;
                g.x += float(cx);
                g.y += float(cy);
                ++g.n;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 24 || nx >= kW || ny >= kH) continue;
                        const size_t j = size_t(ny) * kW + size_t(nx);
                        if (mark[j] && comp[j] < 0) {
                            comp[j] = id;
                            stack.push_back(int(j));
                        }
                    }
            }
            g.x /= float(g.n);
            g.y /= float(g.n);
        }
    // Each group to the nearest thing of the last frame (closest pairs first).
    struct Pair {
        float d;
        int g, k;
    };
    std::vector<Pair> pairs;
    for (size_t gi = 0; gi < groups.size(); ++gi)
        for (size_t k = 0; k < tracks_.size(); ++k) {
            const float dx = groups[gi].x - tracks_[k].x, dy = groups[gi].y - tracks_[k].y;
            const float d = dx * dx + dy * dy;
            const int a = groups[gi].n, b = tracks_[k].n;
            if (d <= 64.0f && std::abs(a - b) <= std::max(8, (a + b) * 3 / 10)) pairs.push_back({d, int(gi), int(k)});
        }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.d < b.d; });
    std::vector<int> match(groups.size(), -1);
    std::vector<uint8_t> used(tracks_.size(), 0);
    for (const Pair& q : pairs)
        if (match[size_t(q.g)] < 0 && !used[size_t(q.k)]) {
            match[size_t(q.g)] = q.k;
            used[size_t(q.k)] = 1;
        }
    std::vector<Track> next;
    next.reserve(groups.size());
    for (size_t gi = 0; gi < groups.size(); ++gi) {
        const Group& g = groups[gi];
        Track k;
        if (match[gi] >= 0) {
            k = tracks_[size_t(match[gi])];
            const float mx = g.x - k.x, my = g.y - k.y;
            if (std::abs(mx) >= 0.9f || std::abs(my) >= 0.9f) {
                // A step: how long since the last one, and how far.
                k.prev_period = k.period;
                k.period = int(std::lround(t - k.step_t));
                k.pdx = k.dx;
                k.pdy = k.dy;
                k.dx = mx;
                k.dy = my;
                k.step_t = t;
            }
        } else {
            k.step_t = t;
        }
        k.x = g.x;
        k.y = g.y;
        k.n = g.n;
        next.push_back(k);
    }
    tracks_.swap(next);
    for (size_t i = 0; i < N; ++i) owner_[i] = comp[i];
}

bool PhoenixFx::glides(const Track& k, double t) const {
    if (k.period < 2 || k.period > 10 || std::abs(k.period - k.prev_period) > 1) return false;
    if (std::abs(k.dx - k.pdx) > 1.5f || std::abs(k.dy - k.pdy) > 1.5f) return false;
    if (std::abs(k.dx) > 6.0f || std::abs(k.dy) > 6.0f) return false;
    // (The screen can show up to a frame behind the game.)
    const double age = t - k.step_t;
    return age >= -1.0 && age < double(k.period);
}

int PhoenixFx::gliding(double t) const {
    int n = 0;
    for (const Track& k : tracks_) n += glides(k, t);
    return n;
}

bool PhoenixFx::glide_offset(int x, int y, double t, float& ox, float& oy) const {
    ox = oy = 0.0f;
    if (x < 0 || y < 0 || x >= kW || y >= kH || owner_.size() != size_t(kW) * kH) return false;
    const int id = owner_[size_t(y) * kW + size_t(x)];
    if (id < 0 || size_t(id) >= tracks_.size()) return false;
    const Track& k = tracks_[size_t(id)];
    if (!glides(k, t)) return false;
    // Shown where it was, gliding to where it is by the time of its next step.
    const float u = std::max(0.0f, float((t - k.step_t) / double(k.period)));
    ox = -(1.0f - u) * k.dx;
    oy = -(1.0f - u) * k.dy;
    return true;
}

bool PhoenixFx::hidden_tile(uint8_t c, int line, bool ship_dying) {
    if ((c >= 0xC8 && c <= 0xCD) || (c >= 0xD8 && c <= 0xDD) || (c >= 0xC0 && c <= 0xC3 && line > 2)) return true;
    // The ship's debris and flash (C0-C3, CE-CF, E0-E3, AE-AF over BE-BF,
    // its broken tiles): everything in its lines while it blows up.
    if (!ship_dying) return false;
    const bool debris = (c >= 0xC0 && c <= 0xC3) || c == 0xCE || c == 0xCF || (c >= 0xE0 && c <= 0xE3) || c == 0x5A;
    return (line >= 24 && c != 0) || (debris && line > 2); // its pieces fly up the screen too
}

void PhoenixFx::reset() {
    tracks_.clear();
    owner_.clear();
    sparks_.clear();
    blasts_.clear();
    prev_.clear();
    prev_code_.clear();
    ship_t_ = -1e9;
}

void PhoenixFx::burst(const Phoenix& p, float x, float y, int kind, double t) {
    (void)p;
    const bool ok = prev_.size() == size_t(kW) * kH;
    // The thing's own pixels, from the frame before it was hit.
    float hw = 12.0f, hh = 10.0f;
    if (kind == 3) hw = 30.0f, hh = 14.0f;
    if (kind == 2) hw = 10.0f, hh = 12.0f;
    if (kind == 1) hw = 12.0f, hh = 10.0f;
    float mr = 0.0f, mg = 0.0f, mb = 0.0f;
    int n = 0;
    if (ok) {
        for (int yy = int(y - hh); yy <= int(y + hh); ++yy)
            for (int xx = int(x - hw); xx <= int(x + hw); ++xx) {
                if (xx < 0 || yy < 0 || xx >= kW || yy >= kH) continue;
                const size_t i = size_t(yy) * kW + size_t(xx);
                const uint8_t code = prev_code_[i];
                const uint32_t c = prev_[i];
                bool take;
                if (kind == 2) take = code && Phoenix::ship_tile(code);
                else if (kind == 1) take = lit(c) && (rnd(seed_) < 0.35f); // the mothership (background) around
                else take = code && (Phoenix::bird_tile(code) || (code >= 0xC4 && code <= 0xC7) ||
                                     (code >= 0xD4 && code <= 0xD7));
                if (!take) continue;
                float r, g, b;
                rgb(c, r, g, b);
                mr += r;
                mg += g;
                mb += b;
                ++n;
                const float dx = float(xx) + 0.5f - x, dy = float(yy) + 0.5f - y;
                const float d = std::max(0.5f, std::sqrt(dx * dx + dy * dy));
                const float sp = (kind == 2 ? 0.6f + 1.9f * rnd(seed_) : 0.5f + 1.6f * rnd(seed_)) * (kind == 3 ? 1.2f : 1.0f);
                const float ja = (rnd(seed_) - 0.5f) * 0.9f;
                const float ux = dx / d, uy = dy / d;
                const float vx = (ux * std::cos(ja) - uy * std::sin(ja)) * sp;
                float vy = (ux * std::sin(ja) + uy * std::cos(ja)) * sp;
                if (kind == 2) vy -= 0.9f * rnd(seed_); // thrown up, then falling
                sparks_.push_back({float(xx) + 0.5f, float(yy) + 0.5f, vx, vy, c, t, 16.0f + 18.0f * rnd(seed_),
                                   kind == 2 ? 0.8f : 0.6f, kind == 2 ? 0.045f : 0.0f});
            }
    }
    uint32_t tint = n ? pack(mr / float(n), mg / float(n), mb / float(n)) : 0xFFFFC060u;
    // Embers: small, hot, slowing down.
    const int embers = kind == 2 ? 110 : kind == 1 ? 40 : kind == 3 ? 44 : 22;
    for (int k = 0; k < embers; ++k) {
        const float a = 2.0f * kPi * rnd(seed_);
        const float sp = (kind == 2 ? 0.8f + 2.8f * rnd(seed_) : 0.5f + 2.0f * rnd(seed_)) * (kind == 3 ? 1.3f : 1.0f);
        const float heat = rnd(seed_);
        const uint32_t c = heat < 0.4f ? 0xFFFFF0B0u : heat < 0.8f ? 0xFFFFA030u : 0xFFE04018u;
        sparks_.push_back({x, y, sp * std::cos(a), sp * std::sin(a), c, t, 14.0f + 22.0f * rnd(seed_), 0.45f,
                           kind == 2 ? 0.03f : 0.0f});
    }
    const float scale = kind == 2 ? 2.0f : kind == 1 ? 2.0f : kind == 3 ? 1.5f : 1.0f;
    blasts_.push_back({x, y, t, kind, scale, tint});
}

void PhoenixFx::update(const Phoenix& p) {
    const double t = double(p.frame_count());
    if (motion) follow(p, t);
    else tracks_.clear(), owner_.clear();
    for (const Phoenix::Blast& b : p.blasts()) {
        if (b.kind == 1) {
            // The mothership goes up in a string of bursts around its centre.
            burst(p, b.x, b.y, 1, t);
            for (int k = 1; k < 8; ++k) {
                const float x = b.x + (rnd(seed_) - 0.5f) * 90.0f, y = b.y + (rnd(seed_) - 0.5f) * 36.0f;
                const size_t from = sparks_.size();
                burst(p, x, y, 1, t + 7.0 * k);
                (void)from;
            }
        } else {
            burst(p, b.x, b.y, b.kind, t);
        }
        if (b.kind == 2 || b.kind == 1) ship_t_ = t;
    }
    std::erase_if(sparks_, [&](const Spark& s) { return t - s.born > double(s.life) + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) {
        return t - b.born > (b.kind == 2 ? kShipFrames : kBlastFrames * double(b.scale)) + 1.0;
    });
    // This frame, for the next one's bursts (the thing before it was hit).
    prev_.resize(size_t(kW) * kH);
    prev_code_.resize(prev_.size());
    p.render_rgb(prev_.data());
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const Phoenix::FgPixel f = p.fg_pixel(x, y);
            prev_code_[size_t(y) * kW + size_t(x)] = f.pixel ? f.code : 0;
        }
}

void PhoenixFx::compose(const Phoenix& p, double t, std::vector<uint32_t>& out) const {
    const int W = kW * kF, H = kH * kF;
    const float F = float(kF);
    std::vector<uint32_t> pic(size_t(kW) * kH);
    std::vector<uint8_t> code(pic.size());
    p.render_rgb(pic.data());
    const bool dying = p.game_running() && p.page_byte(p.page(), Phoenix::kPhase) == Phoenix::kPhaseDeath;
    // The game's own bursts, replaced by ours (cell by cell).
    bool hide[26][32] = {};
    if (explosions)
        for (int cy = 0; cy < 32; ++cy)
            for (int cx = 0; cx < 26; ++cx) {
                const uint8_t c = p.fg_tile(cx, cy);
                if (!hidden_tile(c, cy, dying)) continue;
                // A big bird's points sit between its two halves: kept.
                bool halves = false;
                for (int k = std::max(0, cx - 2); k <= std::min(25, cx + 2); ++k) {
                    const uint8_t h = p.fg_tile(k, cy);
                    halves = halves || (h >= 0xC4 && h <= 0xC7) || (h >= 0xD4 && h <= 0xD7);
                }
                hide[cx][cy] = !(halves && c <= 0xC3);
            }
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const Phoenix::FgPixel f = p.fg_pixel(x, y);
            const size_t i = size_t(y) * kW + size_t(x);
            code[i] = f.pixel ? f.code : 0;
            if (f.pixel && hide[x >> 3][y >> 3]) {
                pic[i] = p.bg_rgb(x, y);
                code[i] = 0;
            }
            // The ship's explosion drawn in the background (80-8F), under it.
            if (explosions && dying && y >= 192 && !code[i] && p.bg_code(x, y) >= 0x80) pic[i] = 0xFF000000u;
        }
    out.resize(size_t(W) * size_t(H));
    for (int y = 0; y < H; ++y) {
        const uint32_t* src = &pic[size_t(y / kF) * kW];
        uint32_t* dst = &out[size_t(y) * size_t(W)];
        for (int x = 0; x < W; ++x) dst[x] = src[x / kF];
    }
    if (motion && owner_.size() == pic.size()) {
        // Things gliding: taken off their place, drawn where they glide to
        // (a quarter pixel at a time).
        std::vector<std::pair<int, int>> moved; // pixel, fine offset (packed)
        for (int y = 24; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                float ox, oy;
                const size_t i = size_t(y) * kW + size_t(x);
                if (!code[i] || !glide_offset(x, y, t, ox, oy)) continue;
                const int fx = int(std::lround(ox * F)), fy = int(std::lround(oy * F));
                if (!fx && !fy) continue;
                moved.push_back({int(i), (fx + 128) | (fy + 128) << 8});
                const uint32_t bg = p.bg_rgb(x, y);
                for (int yy = 0; yy < kF; ++yy)
                    for (int xx = 0; xx < kF; ++xx) out[size_t(y * kF + yy) * size_t(W) + size_t(x * kF + xx)] = bg;
            }
        for (const auto& [i, o] : moved) {
            const int x = i % kW, y = i / kW;
            const int fx = (o & 255) - 128, fy = ((o >> 8) & 255) - 128;
            for (int yy = 0; yy < kF; ++yy)
                for (int xx = 0; xx < kF; ++xx) {
                    const int X = x * kF + xx + fx, Y = y * kF + yy + fy;
                    if (X >= 0 && Y >= 0 && X < W && Y < H) out[size_t(Y) * size_t(W) + size_t(X)] = pic[size_t(i)];
                }
        }
    }

    if (glow && p.game_running()) {
        const float pulse = 0.75f + 0.25f * float(std::sin(t * 0.45));
        for (int y = 24; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const uint8_t c = code[size_t(y) * kW + size_t(x)];
                if (!c) continue;
                const float fx = (float(x) + 0.5f) * F, fy = (float(y) + 0.5f) * F;
                if (Phoenix::shot_tile(c)) {
                    // The player's shot: a bluish white halo, and a trail
                    // below it (it climbs 8 pixels a frame).
                    splat(out, fx, fy, 2.6f * F, 170.0f, 200.0f, 255.0f, 0.30f);
                    const bool tail = y + 1 >= kH || code[size_t(y + 1) * kW + size_t(x)] != c;
                    if (tail)
                        for (int k = 1; k <= 10; ++k) {
                            const float fade = 1.0f - float(k) / 11.0f;
                            splat(out, fx, fy + float(k) * F, 1.4f * F, 150.0f, 190.0f, 255.0f, 0.35f * fade * fade);
                        }
                } else if (bomb_tile(c)) {
                    float ox = 0.0f, oy = 0.0f; // with the bomb where it glides
                    if (motion) glide_offset(x, y, t, ox, oy);
                    splat(out, fx + ox * F, fy + oy * F, 3.0f * F, 255.0f, 110.0f, 60.0f, 0.16f);
                } else if (c >= 0xE8) {
                    // The force field: its rings glow and breathe.
                    splat(out, fx, fy, 3.2f * F, 90.0f, 210.0f, 255.0f, 0.10f * pulse);
                }
            }
        if (p.shield_on()) {
            const float x = p.ship_x(), y = 224.0f;
            splat(out, x * F, y * F, 20.0f * F, 60.0f, 160.0f, 255.0f, 0.22f * pulse);
            ring(out, x, y, 15.0f + 1.5f * pulse, 120.0f, 220.0f, 255.0f, 0.16f * pulse);
        }
    }

    if (!explosions) return;
    // The ship's (and the mothership's) explosion lights the whole screen for a moment.
    const double sa = t - ship_t_;
    if (sa >= 0.0 && sa < 7.0) {
        const int add = int(46.0 * (1.0 - sa / 7.0));
        for (uint32_t& q : out) {
            const int pr = std::min(255, int((q >> 16) & 255) + add);
            const int pg = std::min(255, int((q >> 8) & 255) + add * 7 / 8);
            const int pb = std::min(255, int(q & 255) + add * 5 / 8);
            q = 0xFF000000u | uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
    }
    for (const Blast& b : blasts_) {
        const double age = t - b.born;
        const double life = b.kind == 2 ? kShipFrames : kBlastFrames * double(b.scale);
        if (age < 0.0 || age > life) continue;
        const float u = float(age / life);
        float tr, tg, tb;
        rgb(b.colour, tr, tg, tb);
        const float m = std::max({tr, tg, tb, 1.0f});
        tr = tr * 255.0f / m;
        tg = tg * 255.0f / m;
        tb = tb * 255.0f / m;
        const float k = (1.0f - u) * (1.0f - u);
        const float s = b.scale;
        if (b.kind == 2) {
            // A white hot core, a fireball growing orange then red, two shock rings.
            const float fu = std::min(1.0f, float(age / 30.0));
            const float fk = (1.0f - fu) * (1.0f - fu);
            splat(out, b.x * F, b.y * F, (4.0f + 10.0f * std::sqrt(fu)) * F, 255.0f, 255.0f, 230.0f, 1.3f * fk);
            splat(out, b.x * F, b.y * F, (10.0f + 22.0f * std::sqrt(fu)) * F, 255.0f, 140.0f - 80.0f * fu, 40.0f,
                  0.75f * fk);
            splat(out, b.x * F, b.y * F, (20.0f + 30.0f * u) * F, 200.0f, 40.0f, 20.0f, 0.25f * k);
            const float r1 = 6.0f + 70.0f * std::sqrt(std::min(1.0f, float(age / 22.0)));
            if (age < 22.0) ring(out, b.x, b.y, r1, 150.0f, 200.0f, 255.0f, 0.30f * (1.0f - float(age / 22.0)));
            const float r2 = 4.0f + 40.0f * std::sqrt(u);
            ring(out, b.x, b.y, r2, 255.0f, 150.0f, 60.0f, 0.18f * k);
            continue;
        }
        // A bird (or a burst of the mothership): a flash of its colours
        // pushed to white, a white core, a ring spreading out.
        const float hot = std::max(0.0f, 1.0f - float(age) / 5.0f);
        const float fr = tr + (255.0f - tr) * (0.5f + 0.5f * hot), fg = tg + (255.0f - tg) * (0.5f + 0.5f * hot),
                    fb = tb + (255.0f - tb) * (0.5f + 0.5f * hot);
        splat(out, b.x * F, b.y * F, (5.0f + 12.0f * std::sqrt(u)) * s * F, fr, fg, fb, 0.8f * k);
        splat(out, b.x * F, b.y * F, 3.0f * s * F, 255.0f, 255.0f, 255.0f, 1.2f * k * hot);
        if (b.kind == 1 && age < 24.0) {
            // The mothership: a wide shock wave with each burst.
            const float wu = float(age / 24.0);
            ring(out, b.x, b.y, 8.0f + 60.0f * std::sqrt(wu), 255.0f, 200.0f, 140.0f, 0.22f * (1.0f - wu) * (1.0f - wu));
        }
        if (age < 16.0 * s) {
            const float ru = float(age / (16.0 * s));
            ring(out, b.x, b.y, (3.0f + 18.0f * std::sqrt(ru)) * s, fr, fg, fb, 0.22f * (1.0f - ru) * (1.0f - ru));
        }
    }
    for (const Spark& sp : sparks_) {
        const double age = t - sp.born;
        if (age < 0.0 || age > sp.life) continue;
        const float a = float(age);
        constexpr float drag = 0.085f;
        const float d = (1.0f - std::exp(-drag * a)) / drag;
        const float x = sp.x + sp.vx * d, y = sp.y + sp.vy * d + 0.5f * sp.fall * a * a;
        float r, g, b;
        rgb(sp.colour, r, g, b);
        const float m = std::max({r, g, b, 1.0f});
        r *= 255.0f / m;
        g *= 255.0f / m;
        b *= 255.0f / m;
        // White hot at first, then its own colour, fading.
        const float hot = std::max(0.0f, 1.0f - a / 6.0f);
        r += (255.0f - r) * hot;
        g += (255.0f - g) * hot;
        b += (235.0f - b) * hot;
        const float fade = std::pow(1.0f - a / sp.life, 1.5f);
        splat(out, x * F, y * F, (sp.size + 0.9f) * F, r, g, b, 1.0f * fade);
        splat(out, x * F, y * F, (sp.size + 3.0f) * F, r, g, b, 0.10f * fade);
    }
}

} // namespace ae
