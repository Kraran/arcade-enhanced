#include "core/berzerk_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr int kW = Berzerk::kScreenWidth, kH = Berzerk::kScreenHeight;
constexpr int kF = BerzerkFx::kFactor;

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
        const float dy = (float(y) + 0.5f - cy);
        for (int x = x0; x <= x1; ++x) {
            const float dx = (float(x) + 0.5f - cx);
            const float q = 1.0f - (dx * dx + dy * dy) * inv;
            if (q <= 0.0f) continue;
            const float w = q * q * strength;
            uint32_t& p = out[size_t(y) * size_t(W) + size_t(x)];
            const int pr = std::min(255, int((p >> 16) & 255) + int(red * w));
            const int pg = std::min(255, int((p >> 8) & 255) + int(green * w));
            const int pb = std::min(255, int(p & 255) + int(blue * w));
            p = uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
    }
}

void rgb(uint32_t c, float& r, float& g, float& b) {
    r = float((c >> 16) & 255);
    g = float((c >> 8) & 255);
    b = float(c & 255);
}

} // namespace

void BerzerkFx::reset() {
    sparks_.clear();
    flashes_.clear();
    prev_.clear();
    valid_ = false;
}

int BerzerkFx::otto_record(const Berzerk& b) {
    const int px = b.peek(Berzerk::kPlayerX), py = b.peek(Berzerk::kPlayerY);
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        if (!(b.peek(uint16_t(rec + Berzerk::kObjectFlags)) & 0x7F)) continue;
        const int x = b.peek(uint16_t(rec + Berzerk::kObjectX)), y = b.peek(uint16_t(rec + Berzerk::kObjectY));
        if (x == px && y == py) continue;
        const int pic = b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8;
        if (pic >= 0x1230 && pic < 0x12B0) return i;
    }
    return -1;
}

void BerzerkFx::update(const Berzerk& b) {
    const double f = double(b.frame_count());
    std::vector<uint32_t> cur(size_t(kW) * kH);
    b.render_rgb(cur.data());
    // The effects already shown die out by themselves.
    sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [&](const Spark& s) { return f - s.born > s.life + 1.0; }),
                  sparks_.end());
    flashes_.erase(std::remove_if(flashes_.begin(), flashes_.end(), [&](const Flash& s) { return f - s.born > kFlashFrames + 1.0; }),
                   flashes_.end());
    std::array<uint8_t, Berzerk::kObjectCount> flags{}, xs{}, ys{};
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        flags[size_t(i)] = b.peek(uint16_t(rec + Berzerk::kObjectFlags));
        xs[size_t(i)] = b.peek(uint16_t(rec + Berzerk::kObjectX));
        ys[size_t(i)] = b.peek(uint16_t(rec + Berzerk::kObjectY));
    }
    if (b.game_running() && valid_ && prev_.size() == cur.size()) {
        const int px = b.peek(Berzerk::kPlayerX), py = b.peek(Berzerk::kPlayerY);
        for (int i = 0; i < Berzerk::kObjectCount; ++i) {
            const uint8_t was = flags_[size_t(i)], now = flags[size_t(i)];
            if (!(now & 0x80) || (was & 0x80) || !(was & 0x7F)) continue;
            const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
            const int x = b.peek(uint16_t(rec + Berzerk::kObjectX)), y = b.peek(uint16_t(rec + Berzerk::kObjectY));
            if (std::abs(x - px) + std::abs(y - py) <= 2) {
                // The player, electrocuted.
                if (explosions) flashes_.push_back({float(px) + 4.0f, float(py) + 8.0f, f});
                continue;
            }
            if (!explosions || i == otto_record(b)) continue; // Evil Otto, when it catches the player: no burst
            // A robot: its picture of the last frame (8 x 11, at its place then) bursts.
            const int rx = xs_[size_t(i)], ry = ys_[size_t(i)];
            uint64_t seed = uint64_t(b.frame_count()) * 1315423911ULL + uint64_t(i) * 2654435761ULL;
            const float cx = float(rx) + 4.0f, cy = float(ry) + 5.5f;
            for (int yy = ry; yy < ry + 11 && yy < kH; ++yy)
                for (int xx = rx; xx < rx + 8 && xx < kW; ++xx) {
                    const uint32_t c = prev_[size_t(yy) * kW + size_t(xx)];
                    if (!c) continue;
                    for (int n = 0; n < 2; ++n) {
                        float dx = float(xx) + 0.5f - cx + (rnd(seed) - 0.5f) * 1.5f;
                        float dy = float(yy) + 0.5f - cy + (rnd(seed) - 0.5f) * 1.5f;
                        const float len = std::max(0.5f, std::sqrt(dx * dx + dy * dy));
                        const float speed = 1.0f + 2.2f * rnd(seed);
                        sparks_.push_back({float(xx) + 0.5f, float(yy) + 0.5f, dx / len * speed, dy / len * speed, c, f,
                                           float(18.0 + (kSparkFrames - 18.0) * rnd(seed))});
                    }
                }
        }
    }
    flags_ = flags;
    xs_ = xs;
    ys_ = ys;
    prev_ = std::move(cur);
    valid_ = true;
}

void BerzerkFx::compose(const Berzerk& b, double t, std::vector<uint32_t>& out) const {
    const int W = kW * kF, H = kH * kF;
    std::vector<uint32_t> pic(size_t(kW) * kH);
    b.render_rgb(pic.data());
    out.resize(size_t(W) * size_t(H));
    for (int y = 0; y < H; ++y) {
        const uint32_t* src = &pic[size_t(y / kF) * kW];
        uint32_t* dst = &out[size_t(y) * size_t(W)];
        for (int x = 0; x < W; ++x) dst[x] = src[x / kF];
    }
    const float F = float(kF);
    auto lit = [&](int x, int y) { return x >= 0 && y >= 0 && x < kW && y < kH ? pic[size_t(y) * kW + size_t(x)] : 0u; };

    if (glow && b.game_running()) {
        // Evil Otto: a breathing halo shaped by its own pixels.
        const int otto = otto_record(b);
        if (otto >= 0) {
            const uint16_t rec = uint16_t(Berzerk::kObjects + otto * Berzerk::kObjectSize);
            const int x = b.peek(uint16_t(rec + Berzerk::kObjectX)), y = b.peek(uint16_t(rec + Berzerk::kObjectY));
            const float pulse = 0.8f + 0.2f * float(std::sin(t * 0.3));
            for (int yy = y - 2; yy < y + 14; ++yy)
                for (int xx = x - 2; xx < x + 10; ++xx) {
                    const uint32_t c = lit(xx, yy);
                    if (!c) continue;
                    float r, g, bl;
                    rgb(c, r, g, bl);
                    splat(out, (float(xx) + 0.5f) * F, (float(yy) + 0.5f) * F, 3.5f * F, r, g, bl, 0.16f * pulse);
                }
        }
        // The shots: from the tail to the head, where the picture is lit.
        for (int s = 0; s < Berzerk::kShotCount; ++s) {
            const uint16_t a = uint16_t(Berzerk::kShots + s * Berzerk::kShotSize);
            if (!b.peek(a) && !b.peek(uint16_t(a + 4))) continue;
            const int hx = b.peek(uint16_t(a + 2)), hy = b.peek(uint16_t(a + 3));
            const int tx = b.peek(uint16_t(a + 6)), ty = b.peek(uint16_t(a + 7));
            const int steps = std::max(std::abs(hx - tx), std::abs(hy - ty));
            if (steps > 24) continue; // not one line (a slot being set up)
            for (int k = 0; k <= steps; ++k) {
                const int x = steps ? tx + (hx - tx) * k / steps : hx, y = steps ? ty + (hy - ty) * k / steps : hy;
                for (int oy = -1; oy <= 1; ++oy)
                    for (int ox = -1; ox <= 1; ++ox) {
                        const uint32_t c = lit(x + ox, y + oy);
                        if (!c || (ox && oy)) continue;
                        float r, g, bl;
                        rgb(c, r, g, bl);
                        splat(out, (float(x + ox) + 0.5f) * F, (float(y + oy) + 0.5f) * F, 2.5f * F, r, g, bl, 0.22f);
                    }
            }
        }
    }

    if (explosions) {
        for (const Spark& s : sparks_) {
            const double age = t - s.born;
            if (age < 0.0 || age > s.life) continue;
            const float a = float(age);
            constexpr float drag = 0.09f;
            const float d = (1.0f - std::exp(-drag * a)) / drag;
            const float x = s.x + s.vx * d, y = s.y + s.vy * d;
            float r, g, bl;
            rgb(s.colour, r, g, bl);
            // The robot's hue at full brightness (the dark robots would not show).
            const float m = std::max({r, g, bl, 1.0f});
            r *= 255.0f / m;
            g *= 255.0f / m;
            bl *= 255.0f / m;
            // White hot at first, then the robot's colour, fading.
            const float hot = std::max(0.0f, 1.0f - a / 6.0f);
            r += (255.0f - r) * hot;
            g += (255.0f - g) * hot;
            bl += (230.0f - bl) * hot;
            const float fade = std::pow(1.0f - a / s.life, 1.5f);
            splat(out, x * F, y * F, 1.6f * F, r, g, bl, 1.1f * fade);
            splat(out, x * F, y * F, 4.0f * F, r, g, bl, 0.12f * fade);
        }
        for (const Flash& fl : flashes_) {
            const double age = t - fl.born;
            if (age < 0.0 || age > kFlashFrames) continue;
            const float u = float(age / kFlashFrames);
            const float radius = (6.0f + 24.0f * std::sqrt(u)) * F;
            const float k = (1.0f - u) * (1.0f - u);
            splat(out, fl.x * F, fl.y * F, radius, 190.0f, 225.0f, 255.0f, 0.9f * k);
            splat(out, fl.x * F, fl.y * F, 3.0f * F, 255.0f, 255.0f, 255.0f, 1.2f * k);
            // The whole room lights up for a moment.
            if (age < 8.0) {
                const int add = int(48.0 * (1.0 - age / 8.0));
                for (uint32_t& p : out) {
                    const int pr = std::min(255, int((p >> 16) & 255) + add * 3 / 4);
                    const int pg = std::min(255, int((p >> 8) & 255) + add * 7 / 8);
                    const int pb = std::min(255, int(p & 255) + add);
                    p = uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
                }
            }
        }
    }
}

} // namespace ae
