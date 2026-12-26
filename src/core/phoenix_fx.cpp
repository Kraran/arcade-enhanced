#include "core/phoenix_fx.h"

#include <algorithm>
#include <cmath>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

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

// Adds a soft round spot (centre and radius in fine pixels), saturating:
// weight (1 - d²/r²)², times strength, of colour rgb (0..255). As
// SpillCanvas::light, four pixels at a time.
void splat(SpillCanvas& to, float cx, float cy, float r, float red, float green, float blue, float strength) {
    int x0, y0, x1, y1;
    if (strength <= 0.0f || r <= 0.0f || !to.cut(cx, cy, r, x0, y0, x1, y1)) return;
    const float inv = 1.0f / (r * r);
    for (int y = y0; y <= y1; ++y) {
        const float dy = float(y) + 0.5f - cy;
        int x = x0;
#if defined(_M_X64) || defined(__SSE2__)
        // Bursts draw hundreds of overlapping spots. Saturating byte
        // addition lets four pixels share the radial falloff calculation.
        const auto ddy = _mm_set1_ps(dy * dy);
        const auto zero = _mm_setzero_si128();
        auto dx4 = _mm_sub_ps(_mm_setr_ps(0.5f, 1.5f, 2.5f, 3.5f), _mm_set1_ps(cx - float(x0)));
        for (; x + 3 <= x1; x += 4, dx4 = _mm_add_ps(dx4, _mm_set1_ps(4))) {
            const auto d2 = _mm_add_ps(_mm_mul_ps(dx4, dx4), ddy);
            const auto q = _mm_max_ps(_mm_setzero_ps(), _mm_sub_ps(_mm_set1_ps(1), _mm_mul_ps(d2, _mm_set1_ps(inv))));
            const auto weight = _mm_mul_ps(_mm_mul_ps(q, q), _mm_set1_ps(strength));
            auto channel = [&](float colour) {
                const auto v = _mm_cvttps_epi32(_mm_mul_ps(weight, _mm_set1_ps(colour)));
                return _mm_packus_epi16(_mm_packs_epi32(v, zero), zero);
            };
            const auto bg = _mm_unpacklo_epi8(channel(blue), channel(green));
            const auto ra = _mm_unpacklo_epi8(channel(red), zero);
            auto* dst = reinterpret_cast<__m128i*>(&to.at(x, y));
            _mm_storeu_si128(dst, _mm_adds_epu8(_mm_loadu_si128(dst), _mm_unpacklo_epi16(bg, ra)));
        }
#endif
        for (; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx;
            const float q = 1.0f - (dx * dx + dy * dy) * inv;
            if (q <= 0.0f) continue;
            const float w = q * q * strength;
            uint32_t& p = to.at(x, y);
            const int pr = std::min(255, int((p >> 16) & 255) + int(red * w));
            const int pg = std::min(255, int((p >> 8) & 255) + int(green * w));
            const int pb = std::min(255, int(p & 255) + int(blue * w));
            p = (p & 0xFF000000u) | uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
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
void ring(SpillCanvas& to, float x, float y, float radius, float r, float g, float b, float strength) {
    const float F = float(kF);
    const int n = std::max(16, int(radius * 5.0f));
    for (int k = 0; k < n; ++k) {
        const float a = 2.0f * kPi * float(k) / float(n);
        splat(to, (x + radius * std::cos(a)) * F, (y + radius * std::sin(a)) * F, 2.2f * F, r, g, b, strength);
    }
}

bool bomb_tile(uint8_t c) { return c == 0x6A || c == 0x6B || c == 0x8A || c == 0x8B; }

} // namespace

bool PhoenixFx::hidden_tile(uint8_t c, int line, bool ship_dying) {
    if ((c >= 0xC8 && c <= 0xCD) || (c >= 0xD8 && c <= 0xDD) || (c >= 0xC0 && c <= 0xC3 && line > 2)) return true;
    // The ship's debris and flash (C0-C3, CE-CF, E0-E3, AE-AF over BE-BF,
    // its broken tiles): everything in its lines while it blows up.
    if (!ship_dying) return false;
    const bool debris = (c >= 0xC0 && c <= 0xC3) || c == 0xCE || c == 0xCF || (c >= 0xE0 && c <= 0xE3) || c == 0x5A;
    return (line >= 24 && c != 0) || (debris && line > 2); // its pieces fly up the screen too
}

void PhoenixFx::reset() {
    motion_.reset();
    shield_was_ = false;
    shield_t0_ = -1e9;
    ship_pic_.clear();
    halves_.clear();
    sky_rows_ = -1;
    sky_t_ = sky_e_ = sky_v_ = sky_pace_ = sky_err_ = 0.0;
    sky_own_ = false;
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
                if (kind == 3 && ((code >= 0xC4 && code <= 0xD7) || std::abs(float(xx) - x) > 10.0f)) continue; // its body: the halves are ours (split)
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
    const int embers = kind == 2 ? 110 : kind == 1 ? 40 : kind == 3 ? 30 : 22;
    for (int k = 0; k < embers; ++k) {
        const float a = 2.0f * kPi * rnd(seed_);
        const float sp = (kind == 2 ? 0.8f + 2.8f * rnd(seed_) : 0.5f + 2.0f * rnd(seed_)) * (kind == 3 ? 1.3f : 1.0f);
        const float heat = rnd(seed_);
        const uint32_t c = heat < 0.4f ? 0xFFFFF0B0u : heat < 0.8f ? 0xFFFFA030u : 0xFFE04018u;
        sparks_.push_back({x, y, sp * std::cos(a), sp * std::sin(a), c, t, 14.0f + 22.0f * rnd(seed_), 0.45f,
                           kind == 2 ? 0.03f : 0.0f});
    }
    const float scale = kind == 2 ? 2.0f : kind == 1 ? 2.0f : 1.0f;
    blasts_.push_back({x, y, t, kind, scale, tint});
}

void PhoenixFx::half_place(const Half& h, double age, float& x, float& y, float& angle) {
    // Thrown apart (the game's 2 pixels a frame), slowing down, a little
    // kick up then falling, each turning away from the other.
    const float a = float(age);
    const float s = 2.3f * a - 0.022f * a * a;
    x = h.x0 + float(h.dir) * s;
    y = h.y0 - 0.22f * a + 0.010f * a * a;
    angle = float(h.dir) * 0.5f * (1.0f - std::exp(-a / 14.0f));
}

void PhoenixFx::split(const Phoenix& p, float x, float y, double t) {
    // The halves as the game shows them now (cells C4-C7 over D4-D7 about x, y).
    for (int side = 0; side < 2; ++side) {
        const uint8_t lo = side == 0 ? 0xC4 : 0xC6;
        int x0 = kW, y0 = kH, x1 = -1, y1 = -1;
        const int xa = std::max(0, int(x) - 44), xb = std::min(kW - 1, int(x) + 44);
        const int ya = std::max(0, int(y) - 12), yb = std::min(kH - 1, int(y) + 12);
        auto mine = [&](uint8_t c) { return c == lo || c == lo + 1 || c == lo + 0x10 || c == lo + 0x11; };
        for (int yy = ya; yy <= yb; ++yy)
            for (int xx = xa; xx <= xb; ++xx) {
                const Phoenix::FgPixel f = p.fg_pixel(xx, yy);
                if (!f.pixel || !mine(f.code)) continue;
                x0 = std::min(x0, xx), x1 = std::max(x1, xx), y0 = std::min(y0, yy), y1 = std::max(y1, yy);
            }
        if (x1 < 0) continue;
        Half h;
        h.dir = side == 0 ? -1 : 1;
        h.born = t;
        h.w = x1 - x0 + 1;
        h.h = y1 - y0 + 1;
        h.x0 = float(x0) + float(h.w) / 2.0f;
        h.y0 = float(y0) + float(h.h) / 2.0f;
        h.rgb.assign(size_t(h.w) * size_t(h.h), 0u);
        h.edge.assign(h.rgb.size(), 0.0f);
        h.breaks.assign(h.rgb.size(), 1e9f);
        for (int yy = y0; yy <= y1; ++yy)
            for (int xx = x0; xx <= x1; ++xx) {
                const Phoenix::FgPixel f = p.fg_pixel(xx, yy);
                if (f.pixel && mine(f.code)) h.rgb[size_t(yy - y0) * size_t(h.w) + size_t(xx - x0)] = p.fg_rgb(f);
            }
        // The torn edge: on each line, the pixel nearest the other half.
        for (int iy = 0; iy < h.h; ++iy) {
            int tear = -1;
            for (int ix = 0; ix < h.w; ++ix)
                if (h.rgb[size_t(iy) * size_t(h.w) + size_t(ix)]) {
                    if (h.dir < 0) tear = ix;
                    else if (tear < 0) tear = ix;
                }
            for (int ix = 0; ix < h.w; ++ix) {
                const size_t i = size_t(iy) * size_t(h.w) + size_t(ix);
                if (!h.rgb[i]) continue;
                h.edge[i] = float(std::abs(ix - tear));
                h.breaks[i] = 12.0f + 1.5f * h.edge[i] + 9.0f * rnd(seed_);
            }
        }
        halves_.push_back(std::move(h));
    }
}

double PhoenixFx::sky_rows(double t) const {
    if (sky_rows_ < 0) return 0.0;
    const double dt = std::clamp(t - sky_t_, 0.0, 2.0);
    return std::max(0.0, sky_e_ + sky_v_ * dt);
}

void PhoenixFx::update(const Phoenix& p) {
    const double t = double(p.frame_count());
    // The sky: its place glides at the speed of the game's steps (a line
    // every 1 or 2 frames, unevenly), never backwards: the place drawn goes
    // on from where it was, its speed (the steps' pace, learnt as they come)
    // nudged so it closes on half a line behind the game's. A jump (the
    // background set up again) is followed at once. In waves 3-5 the game
    // moves its background up and down (the big birds and the mothership
    // are in it): the sky drifts on its own there, slowly.
    {
        const int rows = p.sky_rows();
        const double target = double(rows) - 0.5;
        const double pred = sky_e_ + sky_v_ * std::clamp(t - sky_t_, 0.0, 2.0);
        const bool own = p.wave() >= 2;
        if (own) {
            sky_e_ = sky_rows_ < 0 ? 0.0 : pred;
            sky_v_ = kSkyDrift;
            sky_own_ = true;
        } else if (sky_rows_ < 0 || sky_own_ || rows < sky_rows_ || rows - sky_rows_ > 8) {
            sky_e_ = target;
            sky_v_ = sky_pace_ = sky_err_ = 0.0;
            sky_own_ = false;
        } else {
            // Its pace: the lines of the last frames (some 16), on average.
            sky_pace_ += kSkyPaceGain * (double(rows - sky_rows_) - sky_pace_);
            sky_e_ = pred;
            double err = target - sky_e_;
            if (err > 6.0) { // far behind: no glide
                sky_e_ = target;
                err = sky_err_ = 0.0;
            }
            // Closing on it within a few frames, at a speed that never
            // goes back (ahead: slower, or still).
            // (the error smoothed: the game's lines come as steps).
            sky_err_ += 0.15 * (err - sky_err_);
            // More than a line behind (it sped up): catching up quicker.
            sky_v_ = std::clamp(sky_pace_ + sky_err_ * kSkyPull + 0.3 * std::max(0.0, err - 1.0), 0.0, 4.0);
        }
        sky_rows_ = rows;
        sky_t_ = t;
    }
    if (motion)
        motion_.update(p, t, p.game_running() && p.page_byte(p.page(), Phoenix::kPhase) == Phoenix::kPhaseDeath);
    else
        motion_.reset();
    // The force field: when it comes up and goes, the ship as it was before.
    const bool shield = p.game_running() && p.shield_on();
    if (shield && !shield_was_) shield_t0_ = t;
    if (shield && !shield_was_) {
        // Its centre: the ship's (it cannot move under it), as last seen.
        int lo = kW, hi = -1;
        for (size_t i = 0; i < ship_pic_.size(); ++i)
            if (ship_pic_[i]) lo = std::min(lo, int(i % kW)), hi = std::max(hi, int(i % kW));
        shield_x_ = hi >= 0 ? (float(lo + hi) + 1.0f) / 2.0f : p.ship_x();
    }
    if (!shield && shield_was_ && glow) {
        // It bursts into sparks of energy.
        for (int k = 0; k < 36; ++k) {
            const float a = 2.0f * kPi * (float(k) + rnd(seed_)) / 36.0f, v = 0.6f + 0.9f * rnd(seed_);
            sparks_.push_back({shield_x_ + kShieldRadius * std::cos(a), 224.0f + kShieldRadius * std::sin(a), v * std::cos(a),
                               v * std::sin(a), rnd(seed_) < 0.5f ? 0xFF60FFD0u : 0xFF80C8FFu, t,
                               14.0f + 10.0f * rnd(seed_), 0.3f + 0.3f * rnd(seed_), 0.0f});
        }
    }
    shield_was_ = shield;
    if (!shield) {
        bool ship = false;
        for (int cy = 27; cy <= 28 && !ship; ++cy)
            for (int cx = 0; cx < 26; ++cx) ship = ship || (p.fg_tile(cx, cy) >= 0x30 && p.fg_tile(cx, cy) < 0x50);
        if (ship) {
            ship_pic_.assign(size_t(kW) * 32, 0u);
            for (int y = 208; y < 240; ++y)
                for (int x = 0; x < kW; ++x) {
                    const Phoenix::FgPixel f = p.fg_pixel(x, y);
                    if (f.pixel && f.code >= 0x30 && f.code < 0x50) ship_pic_[size_t(y - 208) * kW + size_t(x)] = p.fg_rgb(f);
                }
        }
    }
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
            if (b.kind == 3) split(p, b.x, b.y, t);
        }
        if (b.kind == 2 || b.kind == 1) ship_t_ = t;
    }
    // The halves: their torn edges throw sparks, their pixels crumble into embers.
    for (const Half& h : halves_) {
        const double age = t - h.born;
        float hx, hy, ha;
        half_place(h, age, hx, hy, ha);
        const float vx = float(h.dir) * (2.3f - 0.044f * float(age)), vy = -0.22f + 0.020f * float(age);
        const float c = std::cos(ha), sn = std::sin(ha);
        for (int iy = 0; iy < h.h; ++iy)
            for (int ix = 0; ix < h.w; ++ix) {
                const size_t i = size_t(iy) * size_t(h.w) + size_t(ix);
                if (!h.rgb[i]) continue;
                const float br = h.breaks[i];
                const bool crumbles = br > float(age - 1.0) && br <= float(age);
                const bool flame = age < 24.0 && h.edge[i] < 1.0f && rnd(seed_) < 0.10f;
                if (!crumbles && !flame) continue;
                const float px = float(ix) + 0.5f - float(h.w) / 2.0f, py = float(iy) + 0.5f - float(h.h) / 2.0f;
                const float wx = hx + px * c - py * sn, wy = hy + px * sn + py * c;
                const float a = 2.0f * kPi * rnd(seed_);
                if (crumbles) {
                    const float v = 0.2f + 0.7f * rnd(seed_);
                    sparks_.push_back({wx, wy, vx * 0.55f + v * std::cos(a), vy * 0.55f + v * std::sin(a) - 0.2f, h.rgb[i], t,
                                       12.0f + 16.0f * rnd(seed_), 0.35f + 0.2f * rnd(seed_), 0.018f});
                } else {
                    // Flames licking back from the tear.
                    const float v = 0.3f + 0.6f * rnd(seed_);
                    const uint32_t col = rnd(seed_) < 0.5f ? 0xFFFFD070u : 0xFFFF7020u;
                    sparks_.push_back({wx, wy, -float(h.dir) * v + 0.25f * std::cos(a), 0.25f * std::sin(a) - 0.15f, col, t,
                                       8.0f + 10.0f * rnd(seed_), 0.3f, 0.0f});
                }
            }
    }
    std::erase_if(halves_, [&](const Half& h) { return t - h.born > kHalfFrames + 1.0; });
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

void PhoenixFx::shield_bubble(std::vector<uint32_t>& out, double t) const {
    // A bubble of energy around the ship: it opens in a few frames with a
    // flash, its rim shimmers (two waves running round it) with a bright
    // arc turning, a ripple leaves the ship every 16 frames (the game's
    // own beat), and near the end (the game holds it 61 frames) it
    // flickers before it bursts (sparks, in update).
    const int W = kW * kF, H = kH * kF;
    const float F = float(kF);
    const float age = float(t - shield_t0_);
    const float open = std::clamp(age / 6.0f, 0.0f, 1.0f);
    const float ease = 1.0f - (1.0f - open) * (1.0f - open);
    const float R = kShieldRadius * (0.35f + 0.65f * ease);
    float strength = 1.0f;
    if (age > 46.0f) strength = 0.55f + 0.45f * (0.5f + 0.5f * std::cos(age * 2.2f)); // about to give out
    const float cx = shield_x_ * F, cy = 224.0f * F;
    const float reach = (R + 6.0f) * F;
    const int x0 = std::max(0, int(cx - reach)), x1 = std::min(W - 1, int(cx + reach));
    const int y0 = std::max(0, int(cy - reach)), y1 = std::min(H - 1, int(cy + reach));
    const float ripple_r = std::fmod(age, 16.0f) / 16.0f * R;
    const float spin = age * 0.11f;
    for (int Y = y0; Y <= y1; ++Y)
        for (int X = x0; X <= x1; ++X) {
            const float dx = (float(X) + 0.5f - cx) / F, dy = (float(Y) + 0.5f - cy) / F;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > R + 6.0f) continue;
            const float ang = std::atan2(dy, dx);
            const float shimmer = 0.65f + 0.35f * std::sin(6.0f * ang + age * 0.35f) * std::sin(3.0f * ang - age * 0.21f);
            const float rim = std::exp(-((d - R) * (d - R)) / 2.2f) * shimmer;
            const float halo = std::exp(-((d - R) * (d - R)) / 18.0f) * 0.35f;
            const float fill = d < R ? 0.10f * (d / R) * (d / R) : 0.0f;
            const float arc = std::max(0.0f, std::cos(ang - spin)) ;
            const float arc_w = std::pow(arc, 10.0f) * std::exp(-((d - R) * (d - R)) / 1.5f);
            const float wave = d < R ? std::exp(-((d - ripple_r) * (d - ripple_r)) / 1.2f) * 0.25f * (1.0f - ripple_r / R) : 0.0f;
            const float flash = (1.0f - open) * std::exp(-d * d / (R * R + 1.0f)) * 0.9f;
            const float k = (rim * 0.85f + halo + fill + wave) * strength;
            float r = 70.0f * k + 255.0f * (arc_w * 0.8f + flash);
            float g = 255.0f * k + 255.0f * (arc_w * 0.8f + flash);
            float b = 210.0f * k + 255.0f * (arc_w * 0.8f + flash);
            if (r + g + b < 2.0f) continue;
            uint32_t& q = out[size_t(Y) * size_t(W) + size_t(X)];
            const int pr = std::min(255, int((q >> 16) & 255) + int(r));
            const int pg = std::min(255, int((q >> 8) & 255) + int(g));
            const int pb = std::min(255, int(q & 255) + int(b));
            q = 0xFF000000u | uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
    // The ship glows a little through it.
    SpillCanvas to{out, W, H};
    splat(to, cx, cy, 9.0f * F, 60.0f, 255.0f, 200.0f, 0.12f * strength);
}

void PhoenixFx::compose(const Phoenix& p, double t, std::vector<uint32_t>& out, std::vector<uint8_t>* sky_mask) const {
    const int W = kW * kF, H = kH * kF;
    const float F = float(kF);
    std::vector<uint32_t> pic(size_t(kW) * kH);
    std::vector<uint8_t> code(pic.size());
    // update() already decoded the board for explosion tracking. Use the
    // same raster on every refresh of this step, including fractional ones.
    const bool cached = prev_.size() == pic.size() && sky_t_ == double(p.frame_count());
    if (cached) {
        pic = prev_;
        code = prev_code_;
    } else {
        p.render_rgb(pic.data());
    }
    const bool dying = p.game_running() && p.page_byte(p.page(), Phoenix::kPhase) == Phoenix::kPhaseDeath;
    const bool field = glow && p.game_running() && p.shield_on() && ship_pic_.size() == size_t(kW) * 32;
    // The game's own bursts, replaced by ours (cell by cell).
    bool hide[26][32] = {};
    if (explosions)
        for (int cy = 0; cy < 32; ++cy)
            for (int cx = 0; cx < 26; ++cx) {
                const uint8_t c = p.fg_tile(cx, cy);
                if (!hidden_tile(c, cy, dying)) continue;
                hide[cx][cy] = true;
            }
    // A big bird's halves (C4-C7 over D4-D7): ours, where we have them.
    if (explosions)
        for (const Half& h : halves_) {
            const int cy0 = std::max(0, int(h.y0) / 8 - 1), cy1 = std::min(31, int(h.y0) / 8 + 1);
            for (int cy = cy0; cy <= cy1; ++cy)
                for (int cx = 0; cx < 26; ++cx) {
                    const uint8_t c = p.fg_tile(cx, cy);
                    if ((c >= 0xC4 && c <= 0xC7) || (c >= 0xD4 && c <= 0xD7)) hide[cx][cy] = true;
                }
        }
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const size_t i = size_t(y) * kW + size_t(x);
            if (!cached) {
                const auto f = p.fg_pixel(x, y);
                code[i] = f.pixel ? f.code : 0;
            }
            if (code[i] && hide[x >> 3][y >> 3]) {
                pic[i] = p.bg_rgb(x, y);
                code[i] = 0;
            }
            // The ship's explosion drawn in the background (80-8F), under it.
            if (explosions && dying && y >= 192 && !code[i] && p.bg_code(x, y) >= 0x80) pic[i] = 0xFF000000u;
            // Our force field: the game's (E4-FF) away, the ship steady.
            if (field && y >= 208 && y < 240) {
                if (code[i] >= 0xE4 || (code[i] >= 0x30 && code[i] < 0x50)) { // the ship does not move under it
                    pic[i] = p.bg_rgb(x, y);
                    code[i] = 0;
                }
                const uint32_t q = ship_pic_[size_t(y - 208) * kW + size_t(x)];
                if (q && !code[i]) {
                    pic[i] = q;
                    code[i] = 0x30;
                }
            }
        }
    out.resize(size_t(W) * size_t(H));
    // A game pixel at a fine place, over what is there (opacity a).
    auto block = [&](int X, int Y, uint32_t c, float a) {
        if (a <= 0.02f) return;
        const int k = int(a * 256.0f);
        for (int yy = 0; yy < kF; ++yy) {
            const int y = Y + yy;
            if (y < 0 || y >= H) continue;
            for (int xx = 0; xx < kF; ++xx) {
                const int x = X + xx;
                if (x < 0 || x >= W) continue;
                uint32_t& q = out[size_t(y) * size_t(W) + size_t(x)];
                if (k >= 250) {
                    q = c;
                    continue;
                }
                auto ch = [&](int sh) {
                    const int o = int((q >> sh) & 255), n = int((c >> sh) & 255);
                    return uint32_t(o + (((n - o) * k) >> 8)) << sh;
                };
                q = 0xFF000000u | ch(16) | ch(8) | ch(0);
            }
        }
    };
    // The painted sky: in its place, the game's space (its stars, planets,
    // nebulae); the things it draws in its background kept (the big birds,
    // the mothership, the attract mode's birds and title bird).
    bool things = false;
    if (sky)
        for (int y = 0; y < kH && !things; y += 2)
            for (int x = 0; x < kW && !things; x += 2) things = !Phoenix::sky_tile(p.bg_code(x, y));
    const bool sky_all = sky && !things;
    if (sky && !motion)
        for (size_t i = 0; i < pic.size(); ++i)
            if (!code[i] && Phoenix::sky_tile(p.bg_code(int(i % kW), int(i / kW)))) pic[i] = 0xFF000000u;
    if (!motion) {
        for (int y = 0; y < H; ++y) {
            const uint32_t* src = &pic[size_t(y / kF) * kW];
            uint32_t* dst = &out[size_t(y) * size_t(W)];
            for (int x = 0; x < W; ++x) dst[x] = src[x / kF];
        }
    } else {
        // Smooth motion: the background (its things in between taken away)
        // at its glide between scroll positions, the things in between
        // along their trips, then the foreground the same way.
        std::vector<uint32_t> bg;
        if (!sky_all) bg.resize(pic.size());
        for (int y = 0; !sky_all && y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const size_t i = size_t(y) * kW + size_t(x);
                bg[i] = (sky && Phoenix::sky_tile(p.bg_code(x, y))) || (explosions && dying && y >= 192 && p.bg_code(x, y) >= 0x80)
                            ? 0xFF000000u
                            : p.bg_rgb(x, y);
            }
        const std::vector<PhoenixMotion::Shown> moving = motion_.shown(t);
        std::vector<uint8_t> away(pic.size(), 0);
        for (const PhoenixMotion::Shown& m : moving)
            for (int32_t i : *m.pixels) {
                if (!m.background) away[size_t(i)] = 1;
                else if (!sky_all) bg[size_t(i)] = 0xFF000000u;
            }
        const int sy = int(std::lround(motion_.scroll_offset(t) * F));
        // The mothership's belt turning: its lines drawn shifted (by a
        // quarter pixel), its pattern wrapping round every two tiles.
        int belt_y = -100, belt_x0 = 0, belt_x1 = 0;
        float belt_off = 0.0f;
        const bool belt = motion_.belt(t, belt_y, belt_x0, belt_x1, belt_off);
        const int belt_fine = int(std::lround(belt_off * F));
        if (sky_all) std::fill(out.begin(), out.end(), 0xFF000000u);
        for (int y = 0; !sky_all && y < H; ++y) {
            const int row = std::clamp((y - sy) / kF - (y - sy < 0 ? 1 : 0), 0, kH - 1);
            const uint32_t* src = &bg[size_t(row) * kW];
            uint32_t* dst = &out[size_t(y) * size_t(W)];
            for (int x = 0; x < W; ++x) dst[x] = src[x / kF];
            if (belt && ((row - belt_y) & 0xFF) < 8 && belt_fine) {
                const int X0 = belt_x0 * kF, X1 = belt_x1 * kF, period = PhoenixMotion::kBeltPeriod * kF;
                for (int x = X0; x < X1; ++x) {
                    int from = x - belt_fine;
                    while (from < X0) from += period;
                    while (from >= X1) from -= period;
                    if (from < X0) continue;
                    dst[x] = src[from / kF];
                }
            }
        }
        // One picture of a thing (its pixels of that kind), turned by angle
        // about its centre (sx, sy), drawn centred on (dx, dy): each fine
        // pixel takes the picture's pixel it comes from.
        auto turned = [&](const std::vector<PhoenixMotion::Trip>& list, uint8_t kind, float sx, float sy, float angle,
                          float dx, float dy) {
            int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
            for (const PhoenixMotion::Trip& r : list) {
                if (r.kind != kind) continue;
                const int x = kind == PhoenixMotion::kFirstHalf ? r.fx : r.tx, y = kind == PhoenixMotion::kFirstHalf ? r.fy : r.ty;
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
            if (x1 < x0) return;
            const int w = x1 - x0 + 1, h = y1 - y0 + 1;
            std::vector<uint32_t> map(size_t(w) * size_t(h), 0);
            for (const PhoenixMotion::Trip& r : list) {
                if (r.kind != kind) continue;
                const int x = kind == PhoenixMotion::kFirstHalf ? r.fx : r.tx, y = kind == PhoenixMotion::kFirstHalf ? r.fy : r.ty;
                map[size_t(y - y0) * size_t(w) + size_t(x - x0)] = r.from_rgb;
            }
            float reach = 0.0f;
            for (int y = y0; y <= y1 + 1; y += h)
                for (int x = x0; x <= x1 + 1; x += w)
                    reach = std::max(reach, std::hypot(float(x) - sx, float(y) - sy));
            const float c = std::cos(angle), sn = std::sin(angle);
            const int X0 = std::max(0, int(std::floor((dx - reach) * F))), X1 = std::min(W - 1, int(std::ceil((dx + reach) * F)));
            const int Y0 = std::max(0, int(std::floor((dy - reach) * F))), Y1 = std::min(H - 1, int(std::ceil((dy + reach) * F)));
            for (int Y = Y0; Y <= Y1; ++Y)
                for (int X = X0; X <= X1; ++X) {
                    // Back to the picture: turned the other way.
                    const float vx = (float(X) + 0.5f) / F - dx - 0.5f, vy = (float(Y) + 0.5f) / F - dy - 0.5f;
                    const float px = sx + 0.5f + vx * c + vy * sn, py = sy + 0.5f - vx * sn + vy * c;
                    const int ix = int(std::floor(px)) - x0, iy = int(std::floor(py)) - y0;
                    if (ix < 0 || iy < 0 || ix >= w || iy >= h) continue;
                    const uint32_t q = map[size_t(iy) * size_t(w) + size_t(ix)];
                    if (q) out[size_t(Y) * size_t(W) + size_t(X)] = q;
                }
        };
        auto trips = [&](bool background) {
            for (const PhoenixMotion::Shown& m : moving) {
                if (m.background != background) continue;
                const float u = m.u;
                if (m.turn != 0.0f) {
                    // A new pose: the picture turns as it glides.
                    const bool second = u >= 0.5f;
                    const float cx = m.from_cx + (m.to_cx - m.from_cx) * u + m.lead_x;
                    const float cy = m.from_cy + (m.to_cy - m.from_cy) * u + m.y_shift + m.lead_y;
                    turned(*m.trips, second ? PhoenixMotion::kSecondHalf : PhoenixMotion::kFirstHalf,
                           second ? m.to_cx : m.from_cx, second ? m.to_cy : m.from_cy,
                           second ? -(1.0f - u) * m.turn : u * m.turn, cx, cy);
                    continue;
                }
                for (const PhoenixMotion::Trip& r : *m.trips) {
                    if (r.kind == PhoenixMotion::kMorph) {
                        // A wing's pixel on its way, slow at both ends.
                        const float e = u * u * (3.0f - 2.0f * u);
                        const float x = float(r.fx) + (float(r.tx) - float(r.fx)) * e + m.lead_x;
                        const float y = float(r.fy) + (float(r.ty) - float(r.fy)) * e + m.y_shift + m.lead_y;
                        block(int(std::lround(x * F)), int(std::lround(y * F)), e < 0.5f ? r.from_rgb : r.to_rgb, 1.0f);
                        continue;
                    }
                    // The others move with the whole picture.
                    const float x = float(r.fx) + float(r.sx) * u + m.lead_x;
                    const float y = float(r.fy) + float(r.sy) * u + m.y_shift + m.lead_y;
                    float a = 1.0f;
                    if (r.kind == PhoenixMotion::kFadeOut) a = 1.0f - u;
                    else if (r.kind == PhoenixMotion::kFadeIn) a = u;
                    else if (r.kind == PhoenixMotion::kFirstHalf) a = u < 0.5f ? 1.0f : 0.0f;
                    else if (r.kind == PhoenixMotion::kSecondHalf) a = u < 0.5f ? 0.0f : 1.0f;
                    block(int(std::lround(x * F)), int(std::lround(y * F)), r.from_rgb, a);
                }
            }
        };
        if (!sky_all) trips(true);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const size_t i = size_t(y) * kW + size_t(x);
                if (code[i] && !away[i]) block(x * kF, y * kF, pic[i], 1.0f);
            }
        trips(false);
    }
    // Where the painted sky goes: what is still black (the light effects
    // over it are let through).
    if (sky_mask) {
        sky_mask->resize(out.size());
        if (!sky) std::fill(sky_mask->begin(), sky_mask->end(), uint8_t(0));
        else {
#if defined(_M_X64) || defined(__SSE2__)
            const auto black = _mm_set1_epi32(int(0xff000000u));
            for (size_t i = 0; i < out.size(); i += 16) {
                auto match = [&](size_t offset) {
                    return _mm_cmpeq_epi32(black, _mm_loadu_si128(reinterpret_cast<const __m128i*>(out.data() + i + offset)));
                };
                const auto lo = _mm_packs_epi32(match(0), match(4));
                const auto hi = _mm_packs_epi32(match(8), match(12));
                const auto bits = _mm_and_si128(_mm_packs_epi16(lo, hi), _mm_set1_epi8(1));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(sky_mask->data() + i), bits);
            }
#else
            for (size_t i = 0; i < out.size(); ++i) (*sky_mask)[i] = out[i] == 0xFF000000u;
#endif
        }
    }

    SpillCanvas to{out, W, H};
    // A bomb is a few pixels on their own (its tiles also hold pieces of
    // birds turning).
    auto small_thing = [&](int x0, int y0) {
        int n = 0;
        for (int y = std::max(0, y0 - 4); y <= std::min(kH - 1, y0 + 4); ++y)
            for (int x = std::max(0, x0 - 4); x <= std::min(kW - 1, x0 + 4); ++x) n += code[size_t(y) * kW + size_t(x)] != 0;
        return n <= 12;
    };
    if (glow && p.game_running()) {
        for (int y = 24; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const uint8_t c = code[size_t(y) * kW + size_t(x)];
                if (!c) continue;
                const float fx = (float(x) + 0.5f) * F, fy = (float(y) + 0.5f) * F;
                if (Phoenix::shot_tile(c)) {
                    // The player's shot: a bluish white halo, and a trail
                    // below it (it climbs 8 pixels a frame).
                    splat(to, fx, fy, 2.6f * F, 170.0f, 200.0f, 255.0f, 0.30f);
                    const bool tail = y + 1 >= kH || code[size_t(y + 1) * kW + size_t(x)] != c;
                    if (tail)
                        for (int k = 1; k <= 10; ++k) {
                            const float fade = 1.0f - float(k) / 11.0f;
                            splat(to, fx, fy + float(k) * F, 1.4f * F, 150.0f, 190.0f, 255.0f, 0.35f * fade * fade);
                        }
                } else if (bomb_tile(c) && small_thing(x, y)) {
                    float ox = 0.0f, oy = 0.0f; // with the bomb where it glides
                    if (motion) motion_.offset(x, y, t, ox, oy);
                    splat(to, fx + ox * F, fy + oy * F, 3.0f * F, 255.0f, 110.0f, 60.0f, 0.16f);
                }
            }
        if (field) shield_bubble(out, t);
    }

    if (!explosions) return;
    // The ship's (and the mothership's) explosion lights the whole screen for a moment.
    const double sa = t - ship_t_;
    if (sa >= 0.0 && sa < 7.0) {
        const int add = int(46.0 * (1.0 - sa / 7.0));
#if defined(_M_X64) || defined(__SSE2__)
        const auto flash = _mm_set1_epi32((add << 16) | ((add * 7 / 8) << 8) | (add * 5 / 8));
        for (size_t i = 0; i < out.size(); i += 4) {
            auto* dst = reinterpret_cast<__m128i*>(out.data() + i);
            _mm_storeu_si128(dst, _mm_adds_epu8(_mm_loadu_si128(dst), flash));
        }
#else
        for (uint32_t& q : out) {
            const int pr = std::min(255, int((q >> 16) & 255) + add);
            const int pg = std::min(255, int((q >> 8) & 255) + add * 7 / 8);
            const int pb = std::min(255, int(q & 255) + add * 5 / 8);
            q = 0xFF000000u | uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
#endif
    }
    draw_explosions(to, t);
    // A big bird's points stay readable over its explosion.
    for (const Half& h : halves_) {
        const int y0 = std::max(0, int(h.y0) - 12), y1 = std::min(kH - 1, int(h.y0) + 12);
        for (int y = y0; y <= y1; ++y)
            for (int x = 0; x < kW; ++x) {
                const size_t i = size_t(y) * kW + size_t(x);
                if (code[i] >= 0x20 && code[i] < 0x30) block(x * kF, y * kF, pic[i], 1.0f);
            }
    }
}

bool PhoenixFx::spill(double t, std::vector<uint32_t>& out, SpillBox& box) const {
    box = {};
    if (!explosions || (blasts_.empty() && halves_.empty() && sparks_.empty())) return false;
    return draw_spilt(kW * kF, kH * kF, kF, out, box, [&](SpillCanvas& to) { draw_explosions(to, t); });
}

void PhoenixFx::draw_explosions(SpillCanvas& to, double t) const {
    const float F = float(kF);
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
            splat(to, b.x * F, b.y * F, (4.0f + 10.0f * std::sqrt(fu)) * F, 255.0f, 255.0f, 230.0f, 1.3f * fk);
            splat(to, b.x * F, b.y * F, (10.0f + 22.0f * std::sqrt(fu)) * F, 255.0f, 140.0f - 80.0f * fu, 40.0f,
                  0.75f * fk);
            splat(to, b.x * F, b.y * F, (20.0f + 30.0f * u) * F, 200.0f, 40.0f, 20.0f, 0.25f * k);
            const float r1 = 6.0f + 70.0f * std::sqrt(std::min(1.0f, float(age / 22.0)));
            if (age < 22.0) ring(to, b.x, b.y, r1, 150.0f, 200.0f, 255.0f, 0.30f * (1.0f - float(age / 22.0)));
            const float r2 = 4.0f + 40.0f * std::sqrt(u);
            ring(to, b.x, b.y, r2, 255.0f, 150.0f, 60.0f, 0.18f * k);
            continue;
        }
        // A bird (or a burst of the mothership): a flash of its colours
        // pushed to white, a white core, a ring spreading out.
        const float hot = std::max(0.0f, 1.0f - float(age) / 5.0f);
        const float fr = tr + (255.0f - tr) * (0.5f + 0.5f * hot), fg = tg + (255.0f - tg) * (0.5f + 0.5f * hot),
                    fb = tb + (255.0f - tb) * (0.5f + 0.5f * hot);
        splat(to, b.x * F, b.y * F, (5.0f + 12.0f * std::sqrt(u)) * s * F, fr, fg, fb, 0.8f * k);
        splat(to, b.x * F, b.y * F, 3.0f * s * F, 255.0f, 255.0f, 255.0f, 1.2f * k * hot);
        if (b.kind == 1 && age < 24.0) {
            // The mothership: a wide shock wave with each burst.
            const float wu = float(age / 24.0);
            ring(to, b.x, b.y, 8.0f + 60.0f * std::sqrt(wu), 255.0f, 200.0f, 140.0f, 0.22f * (1.0f - wu) * (1.0f - wu));
        }
        if (age < 16.0 * s) {
            const float ru = float(age / (16.0 * s));
            ring(to, b.x, b.y, (3.0f + 18.0f * std::sqrt(ru)) * s, fr, fg, fb, 0.22f * (1.0f - ru) * (1.0f - ru));
        }
    }
    for (const Half& h : halves_) {
        const double age = t - h.born;
        if (age < 0.0 || age > kHalfFrames) continue;
        const float a = float(age);
        float hx, hy, ha;
        half_place(h, age, hx, hy, ha);
        const float c = std::cos(ha), sn = std::sin(ha);
        const float reach = std::hypot(float(h.w), float(h.h)) / 2.0f + 1.0f;
        int X0, Y0, X1, Y1;
        const bool seen = to.cut(hx * F, hy * F, reach * F, X0, Y0, X1, Y1);
        const float burn = std::max(0.0f, 1.0f - a / 30.0f);
        for (int Y = Y0; seen && Y <= Y1; ++Y)
            for (int X = X0; X <= X1; ++X) {
                // Back to the picture: turned the other way.
                const float vx = (float(X) + 0.5f) / F - hx, vy = (float(Y) + 0.5f) / F - hy;
                const float px = vx * c + vy * sn + float(h.w) / 2.0f, py = -vx * sn + vy * c + float(h.h) / 2.0f;
                const int ix = int(std::floor(px)), iy = int(std::floor(py));
                if (ix < 0 || iy < 0 || ix >= h.w || iy >= h.h) continue;
                const size_t i = size_t(iy) * size_t(h.w) + size_t(ix);
                if (!h.rgb[i] || h.breaks[i] <= a) continue;
                float r, g, b;
                rgb(h.rgb[i], r, g, b);
                // Glowing along the tear, flickering; red hot just before it crumbles.
                const float flick = 0.75f + 0.25f * std::sin(a * 1.9f + float(iy) * 1.3f);
                float heat = std::max(0.0f, 1.0f - h.edge[i] / 5.0f) * burn * flick;
                heat = std::max(heat, std::clamp(1.0f - (h.breaks[i] - a) / 5.0f, 0.0f, 1.0f) * 0.5f);
                r += (255.0f - r) * heat;
                g += (std::max(g, 150.0f) - g) * heat + (255.0f - g) * heat * heat * 0.6f;
                b += (60.0f - b) * heat * (1.0f - heat * 0.6f);
                to.set(X, Y, pack(r, g, b));
            }
        // The tear's glow.
        if (burn > 0.0f) {
            const float ex = hx - float(h.dir) * (float(h.w) / 2.0f) * c, ey = hy - float(h.dir) * (float(h.w) / 2.0f) * sn;
            splat(to, ex * F, ey * F, 7.0f * F, 255.0f, 140.0f, 40.0f, 0.35f * burn);
        }
    }
    // The flash of energy between the halves as they tear apart.
    for (size_t k = 0; k + 1 < halves_.size(); ++k) {
        const Half& l = halves_[k];
        const Half& r = halves_[k + 1];
        if (l.dir >= 0 || r.dir <= 0 || l.born != r.born) continue;
        const double age = t - l.born;
        if (age < 0.0 || age > 12.0) continue;
        const float fade = 1.0f - float(age) / 12.0f;
        float lx, ly, la, rx, ry, ra;
        half_place(l, age, lx, ly, la);
        half_place(r, age, rx, ry, ra);
        const float ax = lx + float(l.w) / 2.0f, bx = rx - float(r.w) / 2.0f;
        const float my = (ly + ry) / 2.0f;
        uint64_t s2 = uint64_t(l.born) * 2654435761ULL + uint64_t(age * 2.0);
        for (int strand = 0; strand < 3; ++strand) {
            float jy = 0.0f;
            const int n = 14;
            for (int q = 0; q <= n; ++q) {
                const float u = float(q) / float(n);
                jy += (rnd(s2) - 0.5f) * 3.0f;
                jy *= 0.8f;
                const float x = ax + (bx - ax) * u, y = my + jy * std::sin(kPi * u);
                splat(to, x * F, y * F, 1.6f * F, 255.0f, 180.0f, 255.0f, 0.5f * fade);
            }
        }
        splat(to, (ax + bx) / 2.0f * F, my * F, (6.0f + 0.5f * (bx - ax)) * F, 255.0f, 120.0f, 230.0f, 0.35f * fade * fade);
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
        splat(to, x * F, y * F, (sp.size + 0.9f) * F, r, g, b, 1.0f * fade);
        splat(to, x * F, y * F, (sp.size + 3.0f) * F, r, g, b, 0.10f * fade);
    }
}

void PhoenixFx::paint_sky(std::vector<uint32_t>& out, const std::vector<uint8_t>& mask, double t) const {
    const PhoenixSky* painted = sky_picture;
    const int W = kW * kF, H = kH * kF;
    if (!sky || !painted || !painted->ready() || painted->scale() != kF || out.size() != size_t(W) * H || mask.size() != out.size()) return;
    painted->paint(out.data(), mask.data(), sky_rows(t), t);
}

} // namespace ae
