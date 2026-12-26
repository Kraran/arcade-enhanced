#include "mooncrst_fx.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kW = Galaxian::kScreenWidth, kH = Galaxian::kScreenHeight;

float rnd(uint64_t& s) {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return float((s >> 33) & 0xFFFFFF) / float(0x1000000);
}

// Where the light goes: the picture, or a part of it and of its surroundings.
struct Canvas {
    std::vector<uint32_t>& out;
    int w, h;
    int left = 0, top = 0;     // its corner, in fine pixels from the picture's
    SpillBox* reach = nullptr; // nothing drawn: only where it would be, out of the picture
};

// Adds a soft round spot (centre and radius in fine pixels), saturating:
// weight (1 - d²/r²)², times strength, of colour rgb (0..255).
void splat(Canvas& to, float cx, float cy, float r, float red, float green, float blue, float strength) {
    if (strength <= 0.0f || r <= 0.0f) return;
    const int x0 = std::max(to.left, int(std::floor(cx - r))), x1 = std::min(to.left + to.w - 1, int(std::ceil(cx + r)));
    const int y0 = std::max(to.top, int(std::floor(cy - r))), y1 = std::min(to.top + to.h - 1, int(std::ceil(cy + r)));
    if (to.reach) {
        // (the margins are the same all round)
        const bool outside = x0 < 0 || y0 < 0 || x1 >= to.w + 2 * to.left || y1 >= to.h + 2 * to.top;
        if (outside && x0 <= x1 && y0 <= y1) to.reach->add(x0, y0, x1 + 1, y1 + 1);
        return;
    }
    const float inv = 1.0f / (r * r);
    for (int y = y0; y <= y1; ++y) {
        const float dy = float(y) + 0.5f - cy;
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx;
            const float q = 1.0f - (dx * dx + dy * dy) * inv;
            if (q <= 0.0f) continue;
            const float w = q * q * strength;
            uint32_t& p = to.out[size_t(y - to.top) * size_t(to.w) + size_t(x - to.left)];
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

// A rocket blast's flash lasts (the main one, scale 1, the longest).
double burst_life(float scale) { return MoonCrestaFx::kFlashFrames * (0.45 + 0.55 * double(scale)); }

} // namespace

void MoonCrestaFx::reset() {
    sparks_.clear();
    bursts_.clear();
    chunks_.clear();
    docks_.clear();
    puffs_.clear();
    grinds_.clear();
    seams_.clear();
    comets_.clear();
    joined_ = {};
    parting_ = {};
    ship_last_ = -1.0f;
    ship_vx_ = 0.0f;
    flicker_ = 0.0f;
    desc_slot_ = -1;
    desc_vx_ = 0.0f;
    desc_moved_ = -1.0;
    rocket_still_ = 0;
    prev_.clear();
    valid_ = false;
    dock_seen_ = -1;
}

int MoonCrestaFx::stages(const Galaxian& g) { return g.rocket_stages(); }

std::vector<MoonCrestaFx::Nozzle> MoonCrestaFx::sprite_flames(const Galaxian& g, const std::array<double, 8>& sy,
                                                               const std::array<double, 8>& sx) const {
    std::vector<Nozzle> v;
    if (!g.game_running()) return v;
    const auto& obj = g.object_ram();
    // The flame sprites (15-17): the flame at their top.
    for (int i = 0; i < 8; ++i) {
        const int code = obj[0x41 + size_t(i) * 4] & 0x3F;
        if (code < 0x15 || code > 0x17) continue;
        double l, t;
        sprite_box(sy[size_t(i)], sx[size_t(i)], i, l, t);
        if (t < 16.0 || t > 236.0) continue; // off the screen, or wrapped round to its top
        v.push_back({float(l) + 8.0f, float(t) + 0.5f, 1.0f, false});
    }
    // The stage coming down to dock (10) onto the rocket waiting at the
    // bottom (its sprite 12 still for 30 frames or more; not the stages
    // flying in at a wave's start): the game shows its flame (16 under it) only now and then; ours
    // burns while it moves.
    const bool waiting = rocket_still_ >= 30;
    const double f = double(g.frame_count());
    for (int i = 0; waiting && i < 8; ++i) {
        if ((obj[0x41 + size_t(i) * 4] & 0x3F) != 0x10 || desc_moved_ < 0.0 || f - desc_moved_ > 16.0) continue;
        double l, t;
        sprite_box(sy[size_t(i)], sx[size_t(i)], i, l, t);
        if (t < 16.0 || t > 220.0) continue;
        const float x = float(l) + 8.0f, y = float(t) + 16.5f;
        bool shown = false;
        for (Nozzle& n : v)
            if (std::fabs(n.x - x) < 4.0f && std::fabs(n.y - y) < 4.0f) {
                n.scale = 0.75f; // the game's flame sprite there: ours, the stage's size
                n.descending = shown = true;
            }
        if (!shown) v.push_back({x, y, 0.75f, true});
    }
    return v;
}

int MoonCrestaFx::flame_column(const Galaxian& g) {
    const auto& obj = g.object_ram();
    for (int col = 20; col < 31; ++col) {
        if (obj[size_t(col) * 2] == 0) continue; // parked: the ship not placed
        for (int ty = 0; ty < 32; ++ty) {
            const uint8_t v = g.peek(uint16_t(0x9000 + ty * 32 + col));
            if (v >= 0x54 && v <= 0x5F) return col;
        }
    }
    return -1;
}

void MoonCrestaFx::update(const Galaxian& g) {
    const double f = double(g.frame_count());
    std::vector<uint32_t> cur(size_t(kW) * kH);
    g.render_rgb(cur.data());
    sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [&](const Spark& s) { return f - s.born > s.life + 1.0; }),
                  sparks_.end());
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(),
                                 [&](const Burst& b) { return f - b.born > burst_life(b.scale) + 1.0; }),
                  bursts_.end());
    chunks_.erase(std::remove_if(chunks_.begin(), chunks_.end(), [&](const Chunk& q) { return f - q.born > q.life + 1.0; }),
                  chunks_.end());
    docks_.erase(std::remove_if(docks_.begin(), docks_.end(), [&](const Dock& d) { return f - d.born > kDockFrames + 1.0; }),
                 docks_.end());
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [&](const Puff& q) { return f - q.born > q.life + 1.0; }),
                 puffs_.end());
    comets_.erase(std::remove_if(comets_.begin(), comets_.end(), [&](const Blast& b) { return f - b.born > kCometFrames + 1.0; }),
                  comets_.end());
    seams_.erase(std::remove_if(seams_.begin(), seams_.end(), [&](const Seam& q) { return f - q.born > 6.0; }), seams_.end());
    grinds_.erase(std::remove_if(grinds_.begin(), grinds_.end(), [&](const Grind& q) { return f - q.born > q.life + 1.0; }),
                  grinds_.end());
    // Twin aliens parting: sparks from the seam while they scrape apart.
    {
        uint64_t seed = uint64_t(g.frame_count()) * 2246822519ULL + 99ULL;
        const auto& o = g.object_ram();
        const bool game = g.game_running();
        for (int a = 0; a < 8; ++a)
            for (int b = a + 1; b < 8; ++b) {
                const uint8_t* p = &o[0x40 + size_t(a) * 4];
                const uint8_t* q = &o[0x40 + size_t(b) * 4];
                const bool both = game && alien(p[1] & 0x3F) && alien(q[1] & 0x3F);
                if (!both) {
                    joined_[size_t(a)][size_t(b)] = parting_[size_t(a)][size_t(b)] = 0;
                    continue;
                }
                double la, ta, lb, tb;
                sprite_box(p[0], p[3], a, la, ta);
                sprite_box(q[0], q[3], b, lb, tb);
                if (p[0] == q[0] && p[3] == q[3]) {
                    ++joined_[size_t(a)][size_t(b)];
                    parting_[size_t(a)][size_t(b)] = 0;
                    continue;
                }
                int& part = parting_[size_t(a)][size_t(b)];
                const float dx = float(lb - la), dy = float(tb - ta), d = std::sqrt(dx * dx + dy * dy);
                if (part == 0 && joined_[size_t(a)][size_t(b)] >= kJoinedFrames && d < kPartDistance) {
                    part = 1;
                    ++partings_;
                } else if (part > 0)
                    ++part;
                joined_[size_t(a)][size_t(b)] = 0;
                if (part == 0) continue;
                if (d >= kPartDistance || part > 24) {
                    part = 0;
                    continue;
                }
                if (!glow) continue;
                seams_.push_back({float(la + lb) / 2.0f + 8.0f, float(ta + tb) / 2.0f + 8.0f, f, 1.0f - d / kPartDistance});
                // The seam: half way between them, across the way they part.
                const float cx = float(la + lb) / 2.0f + 8.0f, cy = float(ta + tb) / 2.0f + 8.0f;
                const float ux = d > 0.0f ? dx / d : 1.0f, uy = d > 0.0f ? dy / d : 0.0f;
                const float seam = 6.0f * (1.0f - d / kPartDistance) + 1.5f; // the touching edge, shrinking
                const int n = 5 + int(4.0f * (1.0f - d / kPartDistance));
                for (int k = 0; k < n; ++k) {
                    const float along = (rnd(seed) - 0.5f) * 2.0f * seam;
                    const float x = cx - uy * along, y = cy + ux * along;
                    // Thrown off along the seam, a little sideways, fast.
                    const float dir = rnd(seed) < 0.5f ? -1.0f : 1.0f;
                    const float speed = 1.6f + 3.2f * rnd(seed);
                    const float side = (rnd(seed) - 0.5f) * 1.4f;
                    grinds_.push_back({x, y, (-uy * dir + ux * side) * speed, (ux * dir + uy * side) * speed, f,
                                       6.0f + 10.0f * rnd(seed)});
                }
            }
    }
    // The flame: its sideways speed, its length wandering, its exhaust.
    {
        uint64_t seed = uint64_t(g.frame_count()) * 2654435761ULL + 12345ULL;
        const int col = flame_column(g);
        if (col < 0) {
            ship_last_ = -1.0f;
            ship_vx_ = 0.0f;
        } else {
            const float x = float(g.object_ram()[size_t(col) * 2]) - 8.0f + 0.5f, y = float(col * 8);
            const float vx = ship_last_ < 0.0f || std::fabs(x - ship_last_) > 8.0f ? 0.0f : x - ship_last_;
            ship_vx_ += (vx - ship_vx_) * 0.25f;
            ship_last_ = x;
            flicker_ += (rnd(seed) - flicker_) * 0.55f;
            if (flame)
                for (int n = 0; n < 3; ++n)
                    puffs_.push_back({x + (rnd(seed) - 0.5f) * 5.0f, y + 5.0f + 4.0f * rnd(seed),
                                      -ship_vx_ * 0.45f + (rnd(seed) - 0.5f) * 0.9f, 0.9f + 1.1f * rnd(seed), f,
                                      5.0f + 7.0f * rnd(seed)});
        }
        // The stage coming down to dock (sprite 10): when it last moved, its
        // sideways speed.
        const auto& o = g.object_ram();
        int slot = -1;
        for (int i = 0; i < 8 && slot < 0; ++i)
            if ((o[0x41 + size_t(i) * 4] & 0x3F) == 0x10 && g.game_running()) slot = i;
        if (slot < 0) {
            desc_slot_ = -1;
            desc_vx_ = 0.0f;
        } else {
            const uint8_t* q = &o[0x40 + size_t(slot) * 4];
            double l, t;
            sprite_box(q[0], q[3], slot, l, t);
            if (slot == desc_slot_ && (float(l) != desc_x_ || float(t) != desc_y_)) {
                const float vx = std::fabs(float(l) - desc_x_) > 8.0f ? 0.0f : float(l) - desc_x_;
                desc_vx_ += (vx - desc_vx_) * 0.25f;
                desc_moved_ = f;
            }
            desc_slot_ = slot;
            desc_x_ = float(l);
            desc_y_ = float(t);
        }
        // The rocket waiting for it (sprite 12): still for how long.
        bool still = false;
        for (int i = 0; i < 8; ++i) {
            const size_t k = 0x40 + size_t(i) * 4;
            if ((o[k + 1] & 0x3F) == 0x12 && valid_ && (obj_[k + 1] & 0x3F) == 0x12 && o[k] == obj_[k] && o[k + 3] == obj_[k + 3] &&
                o[k + 3] >= 200 && o[k + 3] <= 222)
                still = true; // at the bottom, on the screen
        }
        rocket_still_ = still && g.game_running() ? rocket_still_ + 1 : 0;
        if (flame)
            for (const Nozzle& n : sprite_flames(g, Galaxian::placement_of(o).sprite_y, Galaxian::placement_of(o).sprite_x))
                for (int k = 0; k < 2; ++k)
                    puffs_.push_back({n.x + (rnd(seed) - 0.5f) * 4.0f * n.scale, n.y + 4.0f * n.scale + 3.0f * rnd(seed),
                                      (rnd(seed) - 0.5f) * 0.8f, 0.9f + 1.0f * rnd(seed), f, 4.0f + 6.0f * rnd(seed)});
    }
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
            {
                // A flash and a small shock wave of the alien's own colour
                // (its brightest pixels'), and a few hot embers.
                float tr = 0.0f, tg = 0.0f, tb = 0.0f, tw = 0.0f;
                for (int yy = std::max(16, int(t)); yy < std::min(kH, int(t) + 16); ++yy)
                    for (int xx = std::max(0, int(l)); xx < std::min(kW, int(l) + 16); ++xx) {
                        const uint32_t c = prev_[size_t(yy) * kW + size_t(xx)];
                        if (!c || c == 0xFFFFFFu || c == 0xFFFF00u) continue;
                        float r, gg, bl;
                        rgb(c, r, gg, bl);
                        tr += r;
                        tg += gg;
                        tb += bl;
                        tw += 1.0f;
                    }
                if (tw > 0.0f) {
                    tr /= tw;
                    tg /= tw;
                    tb /= tw;
                    const float m = std::max({tr, tg, tb, 1.0f});
                    // Toward white: a hot flash of that hue.
                    tr = 255.0f * (0.45f + 0.55f * tr / m);
                    tg = 255.0f * (0.45f + 0.55f * tg / m);
                    tb = 255.0f * (0.45f + 0.55f * tb / m);
                } else tr = tg = tb = 255.0f;
                comets_.push_back({cx, cy, f, 0.7f, tr, tg, tb});
                ++enemies_hit_;
                for (int n = 0; n < 40; ++n) {
                    const float a = rnd(seed) * 6.2831853f;
                    const float speed = 0.6f + 2.4f * rnd(seed) * rnd(seed) + 0.4f * rnd(seed);
                    sparks_.push_back({cx, cy, std::cos(a) * speed, std::sin(a) * speed, 0xFFFFFFu, f,
                                       float(12.0 + 16.0 * rnd(seed)), true});
                }
            }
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
        // A comet hit (the pictures 68-6F): the game turns it into four
        // quarters of a ring of dots (60-67, mirrored, 2 frames each) that
        // spread apart. A flash, a shock wave, its own pixels bursting and
        // hot embers.
        if (explosions) {
            int quarters = 0, comet = -1;
            double qx = 0.0, qy = 0.0;
            for (int i = 0; i < 8; ++i) {
                const uint8_t* s = &obj[0x40 + size_t(i) * 4];
                const uint8_t* was = &obj_[0x40 + size_t(i) * 4];
                if (g.shown_sprite(s[1] & 0x3F) != 0x60) continue;
                double l, t;
                sprite_box(s[0], s[3], i, l, t);
                qx += l + 8.0;
                qy += t + 8.0;
                ++quarters;
                const int before = g.shown_sprite(was[1] & 0x3F);
                if (before >= 0x68 && before <= 0x6F) comet = i;
            }
            if (comet >= 0 && quarters >= 2) {
                const float cx = float(qx / quarters), cy = float(qy / quarters);
                comets_.push_back({cx, cy, f, 1.0f, 230.0f, 170.0f, 255.0f});
                ++comets_hit_;
                const uint8_t* was = &obj_[0x40 + size_t(comet) * 4];
                double l, t;
                sprite_box(was[0], was[3], comet, l, t);
                for (int yy = int(t); yy < int(t) + 16; ++yy)
                    for (int xx = int(l); xx < int(l) + 16; ++xx) {
                        if (xx < 0 || yy < 16 || xx >= kW || yy >= kH) continue;
                        const uint32_t c = prev_[size_t(yy) * kW + size_t(xx)];
                        if (!c || c == 0xFFFFFFu || c == 0xFFFF00u) continue;
                        const float dx = float(xx) + 0.5f - cx + (rnd(seed) - 0.5f) * 2.0f;
                        const float dy = float(yy) + 0.5f - cy + (rnd(seed) - 0.5f) * 2.0f;
                        const float len = std::max(0.5f, std::sqrt(dx * dx + dy * dy));
                        const float speed = 1.0f + 2.6f * rnd(seed);
                        sparks_.push_back({float(xx) + 0.5f, float(yy) + 0.5f, dx / len * speed, dy / len * speed, c, f,
                                           float(18.0 + (kSparkFrames - 18.0) * rnd(seed)), false});
                    }
                for (int n = 0; n < 70; ++n) {
                    const float a = rnd(seed) * 6.2831853f;
                    const float speed = 0.7f + 3.0f * rnd(seed) * rnd(seed) + 0.5f * rnd(seed);
                    const float r0 = 2.0f * rnd(seed);
                    sparks_.push_back({cx + std::cos(a) * r0, cy + std::sin(a) * r0, std::cos(a) * speed, std::sin(a) * speed,
                                       0xFFFFFFu, f, float(18.0 + 20.0 * rnd(seed)), true});
                }
            }
        }
        // The rocket blowing up: its four explosion sprites appear. A white
        // flash over the whole screen, a fireball, two shock waves, smaller
        // blasts going off around it, the rocket's own pixels flying apart,
        // burning pieces falling with a trail of fire and a shower of embers.
        if (explosions && booms > 0 && booms_before == 0) {
            const float cx = float(bx / booms), cy = float(by / booms);
            ++rocket_booms_;
            bursts_.push_back({cx, cy, f, 1.0f});
            for (int n = 0; n < 5; ++n) {
                const float a = rnd(seed) * 6.2831853f, r0 = 6.0f + 12.0f * rnd(seed);
                bursts_.push_back({cx + std::cos(a) * r0, cy + std::sin(a) * r0 * 0.8f,
                                   f + 3.0 + 3.0 * double(n) + 2.0 * double(rnd(seed)), 0.35f + 0.3f * rnd(seed)});
            }
            // Its pixels (the rocket as it was the frame before).
            for (int yy = int(cy) - 20; yy < int(cy) + 20; ++yy)
                for (int xx = int(cx) - 14; xx < int(cx) + 14; ++xx) {
                    if (xx < 0 || yy < 16 || xx >= kW || yy >= kH) continue;
                    const uint32_t c = prev_[size_t(yy) * kW + size_t(xx)];
                    if (!c || c == 0xFFFFFFu || c == 0xFFFF00u) continue;
                    if (rnd(seed) < 0.5f) continue;
                    const float dx = float(xx) + 0.5f - cx + (rnd(seed) - 0.5f) * 2.0f;
                    const float dy = float(yy) + 0.5f - cy + (rnd(seed) - 0.5f) * 2.0f;
                    const float len = std::max(0.5f, std::sqrt(dx * dx + dy * dy));
                    const float speed = 1.2f + 3.2f * rnd(seed);
                    Spark s{float(xx) + 0.5f, float(yy) + 0.5f, dx / len * speed, dy / len * speed, c, f,
                            float(24.0 + 24.0 * rnd(seed)), false};
                    s.fall = 0.02f;
                    sparks_.push_back(s);
                }
            for (int n = 0; n < 14; ++n) {
                const float a = rnd(seed) * 6.2831853f;
                const float speed = 1.4f + 2.6f * rnd(seed);
                chunks_.push_back({cx, cy, std::cos(a) * speed, std::sin(a) * speed - 0.8f, f,
                                   float(40.0 + (kChunkFrames - 40.0) * rnd(seed))});
            }
            for (int n = 0; n < 220; ++n) {
                const float a = rnd(seed) * 6.2831853f;
                const float speed = 0.8f + 4.6f * rnd(seed) * rnd(seed) + 0.8f * rnd(seed);
                const float r0 = 4.0f * rnd(seed);
                Spark s{cx + std::cos(a) * r0, cy + std::sin(a) * r0, std::cos(a) * speed, std::sin(a) * speed, 0xFFFFFFu,
                        f, float(26.0 + (kEmberFrames - 26.0) * rnd(seed)), true};
                s.fall = 0.012f * rnd(seed);
                sparks_.push_back(s);
            }
        }
        // Docking: the moment the stage coming down touches the rocket
        // (the board's, the clunk's): a ring where the two meet.
        const int64_t docked = g.docked_at();
        if (glow && docked >= 0 && docked != dock_seen_ && f - double(docked) <= 2.0) {
            double x = 0.0, top = 1e9;
            int n = 0;
            for (int i = 0; i < 8; ++i) {
                const uint8_t* s = &obj[0x40 + size_t(i) * 4];
                const int code = s[1] & 0x3F;
                if (code < 0x10 || code > 0x17) continue;
                double l, t;
                sprite_box(s[0], s[3], i, l, t);
                x += l + 8.0;
                top = std::min(top, t);
                ++n;
            }
            if (n > 0) docks_.push_back({float(x / n), float(top + 18.0), f});
        }
        dock_seen_ = docked;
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
    Canvas to{out, W, H};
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
            // A halo along its 4 pixels, and a wider glow (as Berzerk's and Galaga's shots).
            for (int d = 0; d < 4; ++d) splat(to, x * F, (y - 1.5f + float(d)) * F, 2.6f * F, r, gg, b, 0.24f);
            splat(to, x * F, y * F, 6.5f * F, r, gg, b, 0.10f);
            // Going up (its byte grows), the trail is below.
            const int dir = shot_dir_[size_t(w)];
            if (dir == 0 || std::abs(dir) > 12) continue;
            const float step = dir > 0 ? 1.0f : -1.0f;
            for (int d = 1; d <= 12; ++d) {
                const float fade = 1.0f - float(d) / 13.0f;
                splat(to, x * F, (y + step * (1.5f + float(d))) * F, 1.4f * F, r, gg, b, 0.22f * fade * fade);
            }
        }
        // Docking: a ring of light from the join, then a pulse around the rocket.
        for (const Dock& d : docks_) {
            const double age = t - d.born;
            if (age < 0.0 || age > kDockFrames) continue;
            const float a = float(age);
            const float x = d.x, y = d.y;
            if (a < 30.0f) {
                const float rad = 6.0f + 42.0f * smoothstep(a / 30.0f);
                const float s = 0.9f * (1.0f - a / 30.0f);
                for (int n = 0; n < 64; ++n) {
                    const float ang = float(n) * 6.2831853f / 64.0f;
                    splat(to, (x + std::cos(ang) * rad) * F, (y + std::sin(ang) * rad * 0.9f) * F, 1.6f * F, 150.0f,
                          225.0f, 255.0f, s);
                }
            }
            const float pulse = (0.5f + 0.5f * std::cos(a * 0.33f)) * (1.0f - a / float(kDockFrames));
            splat(to, x * F, y * F, 20.0f * F, 120.0f, 200.0f, 255.0f, 0.32f * pulse);
        }
    }
    // The rockets' flames, in place of the game's: under the lowest stage
    // (tiles), and as sprites (a rocket arriving, the two docking).
    if (flame) {
        auto burn = [&](float x0, float y0, float scale, float bend, float phase) {
            const float tt = float(t) + phase;
            const float len = scale * (10.0f + 6.0f * flicker_ + 1.2f * std::sin(tt * 1.9f));
            const float wob = 0.35f * scale * std::sin(tt * 2.7f);
            // A warm light on the rocket's tail.
            splat(to, x0 * F, (y0 + 2.0f) * F, 9.0f * scale * F, 255.0f, 120.0f, 40.0f, 0.16f);
            // Two side tongues, shorter, flickering on their own.
            for (int side = -1; side <= 1; side += 2) {
                const float tl = len * (0.45f + 0.2f * std::sin(tt * (2.3f + 0.6f * float(side)) + float(side)));
                for (float d = 0.0f; d <= tl; d += 0.5f) {
                    const float u = d / tl, fade = 1.0f - u;
                    const float x = x0 + float(side) * scale * (2.2f + 1.6f * u) + bend * u * u * 0.6f, y = y0 + d * 0.9f;
                    splat(to, x * F, y * F, scale * (0.6f + 1.6f * fade) * F, 255.0f, 70.0f + 90.0f * fade, 30.0f, 0.16f * fade);
                }
            }
            for (float d = 0.0f; d <= len; d += 0.5f) {
                const float u = d / len;
                const float x = x0 + bend * u * u + wob * u, y = y0 + d;
                const float fade = 1.0f - u;
                // Outer plume (red to orange), body (orange to yellow), white core.
                splat(to, x * F, y * F, scale * (1.4f + 3.6f * fade) * F, 255.0f, 55.0f + 60.0f * fade, 25.0f, 0.10f * fade);
                splat(to, x * F, y * F, scale * (0.8f + 2.4f * fade) * F, 255.0f, 120.0f + 110.0f * fade, 40.0f + 40.0f * fade,
                      0.22f * std::pow(fade, 0.7f));
                if (u < 0.55f) {
                    const float c = 1.0f - u / 0.55f;
                    splat(to, x * F, y * F, scale * (0.5f + 1.5f * c) * F, 255.0f, 250.0f, 215.0f, 0.40f * c);
                }
            }
        };
        const int col = flame_column(g);
        if (col >= 0)
            burn(float(p.scroll[size_t(col)]) - 8.0f + 0.5f, float(col * 8) + 0.5f, 1.0f, std::clamp(-ship_vx_ * 2.2f, -5.0f, 5.0f),
                 0.0f);
        for (const Nozzle& n : sprite_flames(g, p.sprite_y, p.sprite_x))
            burn(n.x, n.y, n.scale, std::clamp(-desc_vx_ * 2.2f * float(n.descending), -5.0f, 5.0f), n.descending ? 3.1f : 1.7f);
        for (const Puff& q : puffs_) {
            const double age = t - q.born;
            if (age < 0.0 || age > q.life) continue;
            const float a = float(age), u = a / q.life;
            const float x = q.x + q.vx * a, y = q.y + q.vy * a;
            const float fade = (1.0f - u) * (1.0f - u);
            splat(to, x * F, y * F, (0.7f + 0.9f * u) * F, 255.0f, 200.0f * (1.0f - u) + 50.0f, 60.0f * (1.0f - u), 0.7f * fade);
        }
    }
    // Sparks scraped off twin aliens parting: short white-hot streaks that
    // cool to orange, slowed and pulled down a little.
    if (glow)
        for (const Seam& q : seams_) { // the hot spot where they still touch
            const double age = t - q.born;
            if (age < 0.0 || age > 6.0) continue;
            const float fade = float(1.0 - age / 6.0) * q.heat;
            splat(to, q.x * F, q.y * F, 4.5f * F, 255.0f, 200.0f, 120.0f, 0.22f * fade);
            splat(to, q.x * F, q.y * F, 1.6f * F, 255.0f, 255.0f, 230.0f, 0.45f * fade);
        }
    if (glow)
        for (const Grind& q : grinds_) {
            const double age = t - q.born;
            if (age < 0.0 || age > q.life) continue;
            const float a = float(age), u = a / q.life;
            constexpr float drag = 0.12f, fall = 0.09f;
            auto at = [&](float tt, float& x, float& y) {
                const float d = (1.0f - std::exp(-drag * tt)) / drag;
                x = q.x + q.vx * d;
                y = q.y + q.vy * d + fall * tt * tt * 0.5f;
            };
            float x1, y1, x0, y0;
            at(a, x1, y1);
            at(std::max(0.0f, a - 1.2f), x0, y0);
            const float fade = (1.0f - u) * (1.0f - u);
            const float gg = 255.0f * (1.0f - 0.55f * u), bl = 220.0f * std::max(0.0f, 1.0f - u * 2.5f);
            for (int step = 0; step <= 4; ++step) {
                const float w = float(step) / 4.0f;
                const float x = x0 + (x1 - x0) * w, y = y0 + (y1 - y0) * w;
                splat(to, x * F, y * F, 0.8f * F, 255.0f, gg, bl, (0.4f + 0.6f * w) * 1.2f * fade);
            }
            splat(to, x1 * F, y1 * F, 2.6f * F, 255.0f, gg * 0.8f, bl * 0.4f, 0.10f * fade);
        }
    if (!explosions) return;
    // The rocket blowing up: the whole screen lights up for a moment.
    for (const Burst& b : bursts_) {
        const double age = t - b.born;
        if (b.scale < 1.0f || age < 0.0) continue;
        const float s = 0.20f * std::max(0.0f, 1.0f - float(age) / 6.0f);
        if (s <= 0.0f) continue;
        const int ar = int(255.0f * s), ag = int(220.0f * s), ab = int(170.0f * s);
        for (uint32_t& q : out) {
            const int pr = std::min(255, int((q >> 16) & 255) + ar);
            const int pg = std::min(255, int((q >> 8) & 255) + ag);
            const int pb = std::min(255, int(q & 255) + ab);
            q = uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
        }
    }
    draw_explosions(to, t, F);
}

bool MoonCrestaFx::spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    box = {};
    if (!explosions) return false;
    const int m = kSpillMargin * k - 1;
    Canvas all{out, kW * k + 2 * m, kH * k + 2 * m, -m, -m, &box};
    draw_explosions(all, t, float(k));
    if (box.empty()) return false;
    // One clear pixel all round, for the filtering when it is enlarged.
    box = {box.x0 - 1, box.y0 - 1, box.x1 + 1, box.y1 + 1};
    out.assign(size_t(box.width()) * size_t(box.height()), 0);
    Canvas part{out, box.width(), box.height(), box.x0, box.y0};
    draw_explosions(part, t, float(k));
    return true;
}

template <class C> void MoonCrestaFx::draw_explosions(C& to, double t, float F) const {
    // A comet's flash (violet-white) and shock wave (a ring growing and fading).
    for (const Blast& b : comets_) {
        const double age = t - b.born;
        const double life = kCometFrames * (0.5 + 0.5 * b.scale);
        if (age < 0.0 || age > life) continue;
        const float u = float(age / life), sc = b.scale;
        const float fl = std::max(0.0f, 1.0f - u * 2.2f);
        splat(to, b.x * F, b.y * F, (10.0f + 16.0f * u) * sc * F, b.r, b.g, b.b, 0.9f * fl * fl);
        splat(to, b.x * F, b.y * F, (3.5f + 4.0f * u) * sc * F, 255.0f, 255.0f, 255.0f, 0.9f * fl);
        const float rad = (4.0f + 30.0f * (1.0f - (1.0f - u) * (1.0f - u))) * sc;
        const float ring = 0.55f * (1.0f - u) * (1.0f - u);
        const int n = int(rad * 2.2f) + 8;
        for (int k2 = 0; k2 < n; ++k2) {
            const float a = 6.2831853f * float(k2) / float(n);
            splat(to, (b.x + std::cos(a) * rad) * F, (b.y + std::sin(a) * rad) * F, (1.4f + 1.4f * u) * F,
                  b.r * 0.7f, b.g * 0.8f, std::min(255.0f, b.b * 0.8f + 60.0f), ring);
        }
    }
    for (const Burst& b : bursts_) {
        const double age = t - b.born, life = burst_life(b.scale);
        if (age < 0.0 || age > life) continue;
        const float u = float(age / life), v = 1.0f - u, sc = b.scale;
        if (sc >= 1.0f) {
            // Two shock waves: a fast white-blue one and a slower orange one.
            for (int w = 0; w < 2; ++w) {
                const float span = w == 0 ? 0.55f : 1.0f;
                const float uu = float(age) / (float(life) * span);
                if (uu > 1.0f) continue;
                const float ease = 1.0f - (1.0f - uu) * (1.0f - uu);
                const float rad = w == 0 ? 6.0f + 64.0f * ease : 4.0f + 42.0f * ease;
                const float ring = (w == 0 ? 0.7f : 0.45f) * (1.0f - uu) * (1.0f - uu);
                const int n = int(rad * 2.4f) + 10;
                for (int k2 = 0; k2 < n; ++k2) {
                    const float a = 6.2831853f * float(k2) / float(n);
                    if (w == 0)
                        splat(to, (b.x + std::cos(a) * rad) * F, (b.y + std::sin(a) * rad) * F, (1.6f + 1.6f * uu) * F,
                              190.0f, 220.0f, 255.0f, ring);
                    else
                        splat(to, (b.x + std::cos(a) * rad) * F, (b.y + std::sin(a) * rad * 0.85f) * F,
                              (2.4f + 2.6f * uu) * F, 255.0f, 140.0f, 50.0f, ring);
                }
            }
            // The fireball's dull red glow, cooling slowly.
            splat(to, b.x * F, b.y * F, (18.0f + 14.0f * u) * F, 255.0f, 70.0f, 20.0f, 0.35f * v);
        }
        // A fireball: white core, yellow-orange body growing.
        splat(to, b.x * F, b.y * F, (16.0f + 30.0f * u) * sc * F, 255.0f, 200.0f, 110.0f, 1.2f * v * v);
        splat(to, b.x * F, b.y * F, (6.0f + 8.0f * u) * sc * F, 255.0f, 255.0f, 255.0f, 1.5f * v * v);
    }
    // The rocket's burning pieces: a hot head and a trail of fire behind.
    for (const Chunk& q : chunks_) {
        const double age = t - q.born;
        if (age < 0.0 || age > q.life) continue;
        const float u = float(age / q.life), fade = std::pow(1.0f - u, 1.2f);
        constexpr float drag = 0.04f, fall = 0.03f;
        for (int d = 0; d < 7; ++d) {
            const float a = std::max(0.0f, float(age) - float(d) * 1.6f);
            const float m = (1.0f - std::exp(-drag * a)) / drag;
            const float x = q.x + q.vx * m, y = q.y + q.vy * m + 0.5f * fall * a * a;
            const float tail = 1.0f - float(d) / 7.0f;
            const float hot = std::max(0.0f, 1.0f - u * 2.0f) * tail;
            splat(to, x * F, y * F, (1.0f + 1.4f * tail) * F, 255.0f, 120.0f + 135.0f * hot, 30.0f + 200.0f * hot * hot,
                  0.8f * fade * tail);
            if (d == 0) splat(to, x * F, y * F, 4.5f * F, 255.0f, 130.0f, 40.0f, 0.16f * fade);
        }
    }
    for (const Spark& s : sparks_) {
        const double age = t - s.born;
        if (age < 0.0 || age > s.life) continue;
        const float a = float(age);
        constexpr float drag = 0.08f;
        const float d = (1.0f - std::exp(-drag * a)) / drag;
        const float x = s.x + s.vx * d, y = s.y + s.vy * d + 0.5f * s.fall * a * a;
        const float u = a / s.life;
        float r, gg, bl;
        if (s.ember) {
            // White hot, then yellow, orange, dark red.
            r = 255.0f;
            gg = 255.0f * std::clamp(1.0f - u * 1.4f, 0.0f, 1.0f) * 0.85f + 40.0f * (1.0f - u);
            bl = 230.0f * std::max(0.0f, 1.0f - u * 4.0f);
            const float fade = std::pow(1.0f - u, 1.3f);
            const float rad = (1.1f + 1.6f * u) * F;
            splat(to, x * F, y * F, rad, r, gg, bl, 0.9f * fade);
            splat(to, x * F, y * F, rad * 2.5f, r, gg * 0.7f, bl * 0.5f, 0.10f * fade);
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
        splat(to, x * F, y * F, 1.5f * F, r, gg, bl, 1.0f * fade);
        splat(to, x * F, y * F, 3.8f * F, r, gg, bl, 0.10f * fade);
    }
}

} // namespace ae
