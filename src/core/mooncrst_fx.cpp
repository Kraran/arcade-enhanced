#include "mooncrst_fx.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace ae {

namespace {

constexpr int kW = Galaxian::kScreenWidth, kH = Galaxian::kScreenHeight;

float rnd(uint64_t& s) {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return float((s >> 33) & 0xFFFFFF) / float(0x1000000);
}

// Adds a soft round spot (centre and radius in fine pixels), saturating:
// weight (1 - d²/r²)², times strength, of colour rgb (0..255).
void splat(std::vector<uint32_t>& out, int W, int H, float cx, float cy, float r, float red, float green, float blue,
           float strength) {
    if (strength <= 0.0f || r <= 0.0f) return;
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
            p = uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
    }
}

void rgb(uint32_t c, float& r, float& g, float& b) {
    r = float((c >> 16) & 255);
    g = float((c >> 8) & 255);
    b = float(c & 255);
}

float smoothstep(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

// A sprite's top row on the native screen (the first three slots show one
// line lower), as the board draws it.
double sprite_row(double y_byte, int slot) {
    const double r = std::fmod(240.0 - y_byte + (slot < 3 ? 1.0 : 0.0) + 512.0, 256.0);
    return r - double(Galaxian::kFirstLine);
}

// A sprite's box, upright: left column, top row (16 x 16).
void sprite_box(double y_byte, double x_byte, int slot, double& left, double& top) {
    left = double(Galaxian::kNativeHeight - 16) - sprite_row(y_byte, slot);
    top = x_byte;
}

// A shot's line on the native screen (-1: not on it) and its top, upright
// (4 pixels tall, 1 wide, at column 223 - row).
double shot_row(double y_byte, int w) {
    const double r = std::fmod(255.0 - y_byte - double(Galaxian::kFirstLine) + (w < 3 ? 1.0 : 0.0) + 512.0, 256.0);
    return r < double(Galaxian::kNativeHeight) ? r : -1.0;
}

bool alien(int code) { return code >= 0x20 && code <= 0x2F; }
bool alien_boom(int code) { return code >= 0x1C && code <= 0x1F; }
bool rocket_boom(int code) { return code >= 0x30 && code <= 0x3F; }

} // namespace

void MoonCrestaFx::reset() {
    sparks_.clear();
    bursts_.clear();
    docks_.clear();
    prev_.clear();
    valid_ = false;
    stages_ = 0;
    player_ = -1;
}

int MoonCrestaFx::stages(const Galaxian& g) {
    int m = 0;
    for (int col = 20; col < 31; ++col)
        for (int ty = 0; ty < 32; ++ty) {
            const uint8_t v = g.peek(uint16_t(0x9000 + ty * 32 + col));
            if (v >= 0x40 && v <= 0x43) m |= 1;
            else if (v >= 0x44 && v <= 0x4B) m |= 2;
            else if (v >= 0x4C && v <= 0x53) m |= 4;
        }
    return std::popcount(unsigned(m));
}

void MoonCrestaFx::update(const Galaxian& g) {
    const double f = double(g.frame_count());
    std::vector<uint32_t> cur(size_t(kW) * kH);
    g.render_rgb(cur.data());
    sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [&](const Spark& s) { return f - s.born > s.life + 1.0; }),
                  sparks_.end());
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(), [&](const Burst& b) { return f - b.born > kFlashFrames + 1.0; }),
                  bursts_.end());
    docks_.erase(std::remove_if(docks_.begin(), docks_.end(), [&](const Dock& d) { return f - d.born > kDockFrames + 1.0; }),
                 docks_.end());
    const auto& obj = g.object_ram();
    const bool game = g.game_running();
    if (game && valid_ && prev_.size() == cur.size()) {
        uint64_t seed = uint64_t(g.frame_count()) * 1315423911ULL + 77ULL;
        // An alien hit: its slot turns into the explosion (1C); its picture
        // of the last frame bursts.
        int booms = 0, booms_before = 0;
        double bx = 0.0, by = 0.0;
        for (int i = 0; i < 8; ++i) {
            const uint8_t* s = &obj[0x40 + size_t(i) * 4];
            const uint8_t* was = &obj_[0x40 + size_t(i) * 4];
            const int now = s[1] & 0x3F, before = was[1] & 0x3F;
            if (rocket_boom(now)) {
                double l, t;
                sprite_box(s[0], s[3], i, l, t);
                bx += l + 8.0;
                by += t + 8.0;
                ++booms;
            }
            booms_before += rocket_boom(before);
            if (!explosions || !alien_boom(now) || !alien(before)) continue;
            double l, t;
            sprite_box(was[0], was[3], i, l, t);
            const float cx = float(l) + 8.0f, cy = float(t) + 8.0f;
            for (int yy = int(t); yy < int(t) + 16; ++yy)
                for (int xx = int(l); xx < int(l) + 16; ++xx) {
                    if (xx < 0 || yy < 16 || xx >= kW || yy >= kH) continue;
                    const uint32_t c = prev_[size_t(yy) * kW + size_t(xx)];
                    // Its own pixels: not black, not the white shots.
                    if (!c || c == 0xFFFFFFu || c == 0xFFFF00u) continue;
                    for (int n = 0; n < 2; ++n) {
                        const float dx = float(xx) + 0.5f - cx + (rnd(seed) - 0.5f) * 1.5f;
                        const float dy = float(yy) + 0.5f - cy + (rnd(seed) - 0.5f) * 1.5f;
                        const float len = std::max(0.5f, std::sqrt(dx * dx + dy * dy));
                        const float speed = 0.9f + 2.0f * rnd(seed);
                        sparks_.push_back({float(xx) + 0.5f, float(yy) + 0.5f, dx / len * speed, dy / len * speed, c, f,
                                           float(16.0 + (kSparkFrames - 16.0) * rnd(seed)), false});
                    }
                }
        }
        // The rocket blowing up: its four explosion sprites appear.
        if (explosions && booms > 0 && booms_before == 0) {
            const float cx = float(bx / booms), cy = float(by / booms);
            bursts_.push_back({cx, cy, f});
            for (int n = 0; n < 130; ++n) {
                const float a = rnd(seed) * 6.2831853f;
                const float speed = 0.8f + 3.6f * rnd(seed) * rnd(seed) + 0.6f * rnd(seed);
                const float r0 = 3.0f * rnd(seed);
                sparks_.push_back({cx + std::cos(a) * r0, cy + std::sin(a) * r0, std::cos(a) * speed, std::sin(a) * speed,
                                   0xFFFFFFu, f, float(22.0 + (kEmberFrames - 22.0) * rnd(seed)), true});
            }
        }
        // Docking: one stage more drawn than before, the same player.
        const int st = stages(g);
        const int player = g.current_player();
        if (glow && player == player_ && stages_ > 0 && st > stages_) {
            int c0 = 99, c1 = -1;
            for (int col = 20; col < 31; ++col)
                for (int ty = 0; ty < 32; ++ty) {
                    const uint8_t v = g.peek(uint16_t(0x9000 + ty * 32 + col));
                    if (v >= 0x40 && v <= 0x53) {
                        c0 = std::min(c0, col);
                        c1 = std::max(c1, col);
                    }
                }
            if (c1 >= 0) docks_.push_back({g.ship_centre_x() + 0.5f, float(c0 + c1 + 1) * 4.0f, f});
        }
        if (player != player_) stages_ = st;
        else if (st > 0) stages_ = st;
        player_ = player;
    } else if (!game) {
        stages_ = 0;
        player_ = -1;
    }
    for (size_t w = 0; w < 8; ++w)
        shot_dir_[w] = valid_ ? int(obj[0x60 + w * 4 + 3]) - int(obj_[0x60 + w * 4 + 3]) : 0;
    prev_ = std::move(cur);
    obj_ = obj;
    valid_ = true;
}

void MoonCrestaFx::draw(const Galaxian& g, const Galaxian::Placement& p, double t, int k, std::vector<uint32_t>& out) const {
    const int W = kW * k, H = kH * k;
    if (out.size() != size_t(W) * size_t(H)) return;
    const float F = float(k);
    if (glow && g.game_running()) {
        // The shots: a soft halo and, behind the way they go, a short trail.
        for (int w = 0; w < 8; ++w) {
            const double row = shot_row(p.shot_y[size_t(w)], w);
            if (row < 0.0) continue;
            const double top = 255.0 - p.shot_x[size_t(w)] - 4.0;
            if (top < 16.0 || top > 250.0) continue;
            const float x = float(double(kW - 1) - row) + 0.5f, y = float(top) + 2.0f;
            const bool missile = w == 7;
            const float r = 255.0f, gg = missile ? 240.0f : 235.0f, b = missile ? 120.0f : 255.0f;
            splat(out, W, H, x * F, y * F, 2.6f * F, r, gg, b, 0.28f);
            // Going up (its byte grows), the trail is below.
            const int dir = shot_dir_[size_t(w)];
            if (dir == 0 || std::abs(dir) > 12) continue;
            const float step = dir > 0 ? 1.0f : -1.0f;
            for (int d = 1; d <= 12; ++d) {
                const float fade = 1.0f - float(d) / 13.0f;
                splat(out, W, H, x * F, (y + step * (1.5f + float(d))) * F, 1.4f * F, r, gg, b, 0.22f * fade * fade);
            }
        }
        // Docking: a ring of light from the join, then a pulse around the rocket.
        for (const Dock& d : docks_) {
            const double age = t - d.born;
            if (age < 0.0 || age > kDockFrames) continue;
            const float a = float(age);
            const float x = g.ship_centre_x() + 0.5f, y = d.y;
            if (a < 30.0f) {
                const float rad = 6.0f + 42.0f * smoothstep(a / 30.0f);
                const float s = 0.9f * (1.0f - a / 30.0f);
                for (int n = 0; n < 64; ++n) {
                    const float ang = float(n) * 6.2831853f / 64.0f;
                    splat(out, W, H, (x + std::cos(ang) * rad) * F, (y + std::sin(ang) * rad * 0.9f) * F, 1.6f * F, 150.0f,
                          225.0f, 255.0f, s);
                }
            }
            const float pulse = (0.5f + 0.5f * std::cos(a * 0.33f)) * (1.0f - a / float(kDockFrames));
            splat(out, W, H, x * F, y * F, 20.0f * F, 120.0f, 200.0f, 255.0f, 0.32f * pulse);
        }
    }
    if (!explosions) return;
    for (const Burst& b : bursts_) {
        const double age = t - b.born;
        if (age < 0.0 || age > kFlashFrames) continue;
        const float u = float(age / kFlashFrames);
        splat(out, W, H, b.x * F, b.y * F, (14.0f + 30.0f * u) * F, 255.0f, 215.0f, 150.0f, 1.1f * (1.0f - u) * (1.0f - u));
        splat(out, W, H, b.x * F, b.y * F, (5.0f + 6.0f * u) * F, 255.0f, 255.0f, 255.0f, 1.4f * (1.0f - u));
    }
    for (const Spark& s : sparks_) {
        const double age = t - s.born;
        if (age < 0.0 || age > s.life) continue;
        const float a = float(age);
        constexpr float drag = 0.08f;
        const float d = (1.0f - std::exp(-drag * a)) / drag;
        const float x = s.x + s.vx * d, y = s.y + s.vy * d;
        const float u = a / s.life;
        float r, gg, bl;
        if (s.ember) {
            // White hot, then yellow, orange, dark red.
            r = 255.0f;
            gg = 255.0f * std::clamp(1.0f - u * 1.4f, 0.0f, 1.0f) * 0.85f + 40.0f * (1.0f - u);
            bl = 230.0f * std::max(0.0f, 1.0f - u * 4.0f);
            const float fade = std::pow(1.0f - u, 1.3f);
            const float rad = (1.1f + 1.6f * u) * F;
            splat(out, W, H, x * F, y * F, rad, r, gg, bl, 0.9f * fade);
            splat(out, W, H, x * F, y * F, rad * 2.5f, r, gg * 0.7f, bl * 0.5f, 0.10f * fade);
            continue;
        }
        rgb(s.colour, r, gg, bl);
        const float m = std::max({r, gg, bl, 1.0f});
        r *= 255.0f / m;
        gg *= 255.0f / m;
        bl *= 255.0f / m;
        const float hot = std::max(0.0f, 1.0f - a / 6.0f);
        r += (255.0f - r) * hot;
        gg += (255.0f - gg) * hot;
        bl += (240.0f - bl) * hot;
        const float fade = std::pow(1.0f - u, 1.5f);
        splat(out, W, H, x * F, y * F, 1.5f * F, r, gg, bl, 1.0f * fade);
        splat(out, W, H, x * F, y * F, 3.8f * F, r, gg, bl, 0.10f * fade);
    }
}

} // namespace ae
