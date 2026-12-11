// Lunar Lander: the enhanced drawing (with smooth motion). Nothing here
// changes the game: these are lines added to, moved in, or coloured in the
// picture smooth_vectors (or vectors) gives.
//
// Facts checked on the real ROM (rev 2):
// - The lander is drawn from its place in RAM (its own absolute move): first
//   its cabin (a chain of 7 lines in the normal view, 8 in the close one),
//   then its descent stage and legs, intensity 0.8.
// - While the engine burns, two more lines, last: a V from one side of the
//   nozzle to a tip and back, about as long (20 to 30 units in the normal
//   view) whatever the lever; its brightness (0.67 to 1) follows the thrust.
// - A landing site is drawn with its multiplier (2X, 3X, 5X): one small
//   object, the flat ground under the label among its lines.
// - A crash sets the sound latch's explosion bit on the frame the phase goes
//   from 0x40 (flying) to 0x80; the lander's lines then become debris, still
//   drawn from its place, that the game moves every other frame on straight
//   lines for about 240 frames (some leave the screen early).

#include "core/llander.h"
#include <algorithm>
#include <cmath>

namespace ae {

namespace {
constexpr float kPi = 3.14159265f;
constexpr uint32_t kCabinColor = 0xB4E4FFu, kStageColor = 0xFFC850u, kPadColor = 0x78FF8Cu;
constexpr uint32_t kFlameColor = 0xFFA048u, kCoreColor = 0xFFF2D0u, kTongueColor = 0xFF7A30u;
constexpr uint32_t kExhaustColor = 0xFFC27Au, kFlashColor = 0xFFF4D8u, kDustColor = 0xD8C8B0u;

// Fire's colour: yellow, then orange, then red as it dies (0..1).
uint32_t ember(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    const float g = u < 0.5f ? 226.0f - (226.0f - 140.0f) * u * 2.0f : 140.0f - (140.0f - 58.0f) * (u - 0.5f) * 2.0f;
    const float b = u < 0.5f ? 122.0f - (122.0f - 46.0f) * u * 2.0f : 46.0f - (46.0f - 34.0f) * (u - 0.5f) * 2.0f;
    return 0xFF0000u | uint32_t(std::lround(g)) << 8 | uint32_t(std::lround(b));
}

bool same_place(const VectorLine& a, float x, float y) { return std::fabs(a.x0 - x) < 0.01f && std::fabs(a.y0 - y) < 0.01f; }
} // namespace

float LunarLander::fx_random() {
    fx_seed_ = fx_seed_ * 1664525u + 1013904223u;
    return float(fx_seed_ >> 8) / float(1u << 24);
}

void LunarLander::clear_fx() {
    flame_ = Flame{};
    crash_ = Crash{};
    sparks_.clear();
    pads_.clear();
    cabin_ = 0;
    fx_phase_ = booted_ ? peek(kPhase) : 0;
}

void LunarLander::set_screen_tint(float r, float g, float b) {
    tint_[0] = std::clamp(r, 0.0f, 1.0f);
    tint_[1] = std::clamp(g, 0.0f, 1.0f);
    tint_[2] = std::clamp(b, 0.0f, 1.0f);
}

void LunarLander::paint(VectorLine& l, uint32_t rgb) const {
    if (!colors) {
        l.rgb = 0xFFFFFF;
        return;
    }
    paint_line(l, rgb, tint_);
}

void LunarLander::update_fx() {
    for (Spark& s : sparks_) {
        s.x += s.vx;
        s.y += s.vy;
        s.vy += s.gravity;
        ++s.age;
    }
    std::erase_if(sparks_, [](const Spark& s) { return s.age >= s.life; });
    if (!booted_) return;
    const uint8_t phase = peek(kPhase);
    const bool fresh = go_frame_ == frames_; // a picture this frame
    Flame& f = flame_;
    if (fresh) {
        // What the picture holds: the lander (its cabin, the game's flame),
        // the landing sites.
        f.found = false;
        f.begin = f.end = 0;
        cabin_ = 0;
        pads_.clear();
        const int lx = place_.x >> 6, ly = place_.y >> 6;
        for (const Group& g : groups_of(shown_)) {
            const size_t n = g.end - g.begin;
            if (g.x == lx && g.y == ly) {
                f.begin = g.begin;
                f.end = g.end;
                // The cabin: the chain of lines it starts with.
                size_t k = g.begin + 1;
                while (k < g.end && k - g.begin < 8 && same_place(shown_[k], shown_[k - 1].x1, shown_[k - 1].y1)) ++k;
                if (k - g.begin >= 5) {
                    cabin_ = k;
                    float x0 = 1e9f, x1 = -1e9f;
                    for (size_t j = g.begin; j < k; ++j) {
                        x0 = std::min({x0, shown_[j].x0, shown_[j].x1});
                        x1 = std::max({x1, shown_[j].x0, shown_[j].x1});
                    }
                    f.scale = std::clamp((x1 - x0) / 9.0f, 0.5f, 4.0f);
                }
                // The game's flame: its last two lines, a long V (its
                // brightness follows the thrust, with a flicker).
                // Its tip reaches farther from the cabin than the lander.
                if (n >= 4 && cabin_ > g.begin && (phase & 0xC0) == 0x40) {
                    float cx = 0.0f, cy = 0.0f;
                    for (size_t j = g.begin; j < cabin_; ++j) {
                        cx += shown_[j].x0;
                        cy += shown_[j].y0;
                    }
                    cx /= float(cabin_ - g.begin);
                    cy /= float(cabin_ - g.begin);
                    float reach = 0.0f;
                    for (size_t j = g.begin; j + 2 < g.end; ++j)
                        reach = std::max({reach, std::hypot(shown_[j].x0 - cx, shown_[j].y0 - cy),
                                          std::hypot(shown_[j].x1 - cx, shown_[j].y1 - cy)});
                    const VectorLine& a = shown_[g.end - 2];
                    const VectorLine& b = shown_[g.end - 1];
                    const float mx = (a.x0 + b.x1) / 2.0f, my = (a.y0 + b.y1) / 2.0f;
                    const float len = std::hypot(a.x1 - mx, a.y1 - my);
                    if (same_place(b, a.x1, a.y1) && std::hypot(a.x1 - cx, a.y1 - cy) > reach + 2.0f && len > 4.0f) {
                        f.found = true;
                        f.game_a = g.end - 2;
                        f.game_b = g.end - 1;
                        f.ax = a.x0;
                        f.ay = a.y0;
                        f.bx = b.x1;
                        f.by = b.y1;
                        f.fx = (a.x1 - mx) / len;
                        f.fy = (a.y1 - my) / len;
                    }
                }
                continue;
            }
            // A landing site: a small object, not the scores and texts at
            // the top, with a flat line among its lines.
            if (n > 16 || g.y >= 0x2C0) continue; // (the label blinks: the flat ground alone, then)
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            bool flat = false;
            for (size_t j = g.begin; j < g.end; ++j) {
                const VectorLine& l = shown_[j];
                x0 = std::min({x0, l.x0, l.x1});
                x1 = std::max({x1, l.x0, l.x1});
                y0 = std::min({y0, l.y0, l.y1});
                y1 = std::max({y1, l.y0, l.y1});
                if (std::fabs(l.y1 - l.y0) < 0.5f && std::fabs(l.x1 - l.x0) >= 6.0f) flat = true;
            }
            if (flat && x1 - x0 <= 160.0f && y1 - y0 <= 60.0f) pads_.push_back({g.begin, g.end});
        }
    }

    // The flame: as strong as the lever, a new flicker each frame.
    f.level_before = f.level;
    f.level = f.found ? std::max(float(lever_) / 254.0f, 0.1f) : std::max(0.0f, f.level - 0.35f);
    f.len_before = f.len;
    f.wob_before = f.wob;
    const float r = fx_random();
    f.len = r < 0.15f ? 0.3f + 0.25f * fx_random() : 0.65f + 0.35f * fx_random();
    f.wob = (fx_random() - 0.5f) * 2.0f;
    f.side = fx_random();
    // The lander's own speed (picture units a frame), given to what it throws.
    float vx = 0.0f, vy = 0.0f;
    if (go_frame_before_ + 1 == go_frame_) {
        vx = float(int(place_.x) - int(place_before_.x)) / 64.0f;
        vy = -float(int(place_.y) - int(place_before_.y)) / 64.0f;
        if (std::fabs(vx) > 12.0f || std::fabs(vy) > 12.0f) vx = vy = 0.0f; // a new view
    }
    if (f.found && f.level > 0.05f) {
        const float s = f.scale;
        const int count = fx_random() < 0.35f + 0.6f * f.level ? (fx_random() < f.level ? 2 : 1) : 0;
        for (int i = 0; i < count; ++i) {
            const float mx = (f.ax + f.bx) / 2.0f, my = (f.ay + f.by) / 2.0f;
            const float back = (8.0f + 16.0f * f.level) * s * (0.5f + 0.5f * fx_random());
            const float across = (fx_random() - 0.5f) * 5.0f * s;
            const float speed = (1.5f + 2.5f * fx_random()) * s, spread = (fx_random() - 0.5f) * 1.2f * s;
            sparks_.push_back({mx + f.fx * back - f.fy * across, my + f.fy * back + f.fx * across,
                               vx + f.fx * speed - f.fy * spread, vy + f.fy * speed + f.fx * spread, 0.02f * s, 0,
                               6 + int(8.0f * fx_random()), kExhaustColor, true, false});
        }
    }

    // The crash.
    Crash& c = crash_;
    if ((fx_phase_ & 0x40) && (phase & 0x80) && (sound_.latch() & 0x08) && !c.on) {
        c = Crash{};
        c.on = true;
        c.scale = f.scale;
        c.x = float(place_.x) / 64.0f - float(kLeftX);
        c.y = float(kTopY) - float(place_.y) / 64.0f;
        // Sparks, thrown up and out, falling back in the moon's gravity.
        for (int i = 0; i < 40; ++i) {
            const float a = -kPi - 0.35f + (kPi + 0.7f) * fx_random();
            const float speed = (1.0f + 3.6f * fx_random()) * c.scale;
            sparks_.push_back({c.x, c.y, std::cos(a) * speed, std::sin(a) * speed, 0.07f * c.scale, 0,
                               30 + int(45.0f * fx_random()), 0, true, true});
        }
    } else if (!(phase & 0x80)) {
        c.on = false;
    }
    fx_phase_ = phase;
    if (!c.on) return;
    ++c.age;
    ++c.since;
    if (fresh) {
        c.begin = c.end = 0;
        const int lx = place_.x >> 6, ly = place_.y >> 6;
        for (const Group& g : groups_of(shown_))
            if (g.x == lx && g.y == ly) {
                c.begin = g.begin;
                c.end = g.end;
            }
        const VectorList debris(shown_.begin() + std::ptrdiff_t(c.begin), shown_.begin() + std::ptrdiff_t(c.end));
        bool moved = debris.size() != c.now.size();
        for (size_t k = 0; !moved && k < debris.size(); ++k)
            moved = debris[k].x0 != c.now[k].x0 || debris[k].y0 != c.now[k].y0 || debris[k].x1 != c.now[k].x1 ||
                    debris[k].y1 != c.now[k].y1;
        if (c.age == 1) {
            c.now = debris; // as it broke up
            c.since = 0;
        } else if (moved) {
            c.before = std::move(c.now);
            c.now = debris;
            c.period = std::clamp(c.since, 2, 4);
            c.since = 0;
        }
    }
    // The debris smoulder: embers left behind them for a while.
    if (c.age < 150 && !c.now.empty()) {
        for (int i = 0; i < 2; ++i) {
            if (fx_random() > 1.0f - float(c.age) / 150.0f) continue;
            const VectorLine& l = c.now[size_t(fx_random() * float(c.now.size())) % c.now.size()];
            const float t = fx_random();
            sparks_.push_back({l.x0 + (l.x1 - l.x0) * t, l.y0 + (l.y1 - l.y0) * t, (fx_random() - 0.5f) * 0.4f,
                               -0.2f * fx_random(), 0.0f, 0, 10 + int(14.0f * fx_random()), 0, false, true});
        }
    }
}

void LunarLander::colorize(VectorList& lines) const {
    if (!colors) return;
    auto ok = [&](size_t j) { return j < lines.size() && j < shown_.size() && lines[j].origin == shown_[j].origin; };
    for (const auto& [begin, end] : pads_)
        for (size_t j = begin; j < end; ++j)
            if (ok(j)) paint(lines[j], kPadColor);
    if (crash_.on) {
        const uint32_t rgb = ember(float(crash_.age) / 160.0f);
        for (size_t j = crash_.begin; j < crash_.end; ++j)
            if (ok(j)) paint(lines[j], rgb);
        return;
    }
    for (size_t j = flame_.begin; j < flame_.end; ++j) {
        if (!ok(j)) continue;
        if (flame_.found && (j == flame_.game_a || j == flame_.game_b)) paint(lines[j], kFlameColor); // the game's flame
        else paint(lines[j], j < cabin_ ? kCabinColor : kStageColor);
    }
}

namespace {
// A spark where it is between the last two frames: a short streak along
// its way or a dot, fading.
void draw_spark(VectorList& lines, float x, float y, float vx, float vy, bool streak, float k, VectorLine*& last) {
    const float t = 0.9f;
    if (streak) lines.push_back({x - vx * t, y - vy * t, x, y, 0.3f + 0.6f * k, 0xFFFFFF, 0});
    else lines.push_back({x, y, x, y, 0.25f + 0.55f * k, 0xFFFFFF, 0});
    last = &lines.back();
}
} // namespace

void LunarLander::add_thrust_flame(VectorList& lines, float alpha) const {
    const Flame& f = flame_;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    for (const Spark& s : sparks_) {
        if (s.crash) continue;
        const float t = alpha - 1.0f, k = 1.0f - (float(s.age) + alpha) / float(s.life);
        if (k <= 0.0f) continue;
        VectorLine* l = nullptr;
        draw_spark(lines, s.x + s.vx * t, s.y + s.vy * t, s.vx, s.vy, s.streak, k, l);
        paint(*l, s.rgb);
    }
    if (!f.found || f.end > shown_.size() || f.end > lines.size() || f.game_b >= lines.size()) return;
    // The lander's lines may be moved (smooth motion): the same move here.
    if (lines[f.begin].origin != shown_[f.begin].origin) return;
    const float dx = lines[f.begin].x0 - shown_[f.begin].x0, dy = lines[f.begin].y0 - shown_[f.begin].y0;
    const float level = f.level_before + (f.level - f.level_before) * alpha;
    if (level <= 0.0f) return;
    lines[f.game_a].intensity = 0.0f;
    lines[f.game_b].intensity = 0.0f;
    const uint32_t origin = shown_[f.begin].origin;
    const float ax = f.ax + dx, ay = f.ay + dy, bx = f.bx + dx, by = f.by + dy;
    const float mx = (ax + bx) / 2.0f, my = (ay + by) / 2.0f;
    const float half = std::hypot(bx - ax, by - ay) / 2.0f;
    const float sx = -f.fy, sy = f.fx; // across the flame
    // The flicker jumps from frame to frame, as a flame does.
    const float shape = alpha < 0.5f ? f.len_before : f.len, wob = alpha < 0.5f ? f.wob_before : f.wob;
    const float len = (8.0f + 24.0f * level) * f.scale * (0.8f + 0.35f * shape);
    auto line = [&](float x0, float y0, float x1, float y1, float i, uint32_t rgb) {
        lines.push_back({x0, y0, x1, y1, i * std::min(1.0f, 0.4f + level), 0xFFFFFF, origin});
        paint(lines.back(), rgb);
    };
    auto at = [&](float out, float across) {
        return std::pair<float, float>{mx + f.fx * out + sx * across, my + f.fy * out + sy * across};
    };
    // The outer flame: from each side of the nozzle, out and in to a tip that sways.
    const float side = half * 1.25f, sway = 0.25f * half * wob;
    const auto p1 = at(len * 0.35f, side + sway), p2 = at(len * 0.35f, -side + sway);
    const auto tip = at(len, 0.5f * half * wob);
    // The nozzle's sides, whichever way the V was drawn.
    const bool a_first = (ax - mx) * sx + (ay - my) * sy > 0.0f;
    const float px = a_first ? ax : bx, py = a_first ? ay : by, qx = a_first ? bx : ax, qy = a_first ? by : ay;
    line(px, py, p1.first, p1.second, 0.9f, kFlameColor);
    line(p1.first, p1.second, tip.first, tip.second, 0.9f, kFlameColor);
    line(tip.first, tip.second, p2.first, p2.second, 0.9f, kFlameColor);
    line(p2.first, p2.second, qx, qy, 0.9f, kFlameColor);
    // The hot core: shorter, nearly white.
    const auto c1 = at(0.0f, half * 0.5f), c2 = at(0.0f, -half * 0.5f);
    const auto core = at(len * 0.5f, 0.2f * half * wob);
    line(c1.first, c1.second, core.first, core.second, 1.0f, kCoreColor);
    line(core.first, core.second, c2.first, c2.second, 1.0f, kCoreColor);
    // Now and then a tongue licks out on one side.
    if (f.side > 0.55f) {
        const bool left = f.side > 0.78f;
        const auto t1 = at(len * 0.7f, (left ? 1.0f : -1.0f) * half * 1.9f);
        line(left ? px : qx, left ? py : qy, t1.first, t1.second, 0.6f, kTongueColor);
    }
}

void LunarLander::add_crash(VectorList& lines, float alpha) const {
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    const Crash& c = crash_;
    for (const Spark& s : sparks_) {
        if (!s.crash) continue;
        const float t = alpha - 1.0f, u = (float(s.age) + alpha) / float(s.life);
        if (u >= 1.0f) continue;
        VectorLine* l = nullptr;
        draw_spark(lines, s.x + s.vx * t, s.y + s.vy * t, s.vx, s.vy, s.streak, 1.0f - u, l);
        paint(*l, ember(u));
    }
    if (!c.on) return;
    const float age = float(c.age) - 1.0f + alpha; // frames since the crash
    const float s = c.scale;
    // The debris glide on their straight lines between the game's steps.
    if (c.end <= shown_.size() && c.end <= lines.size() && c.begin < c.end && lines[c.begin].origin == shown_[c.begin].origin &&
        c.before.size() == c.now.size() && c.now.size() == c.end - c.begin) {
        // Each piece (a chain of joined lines, which the game turns as it
        // flies) as a whole: its centre's move.
        const float t = std::clamp(float(c.since) + alpha - 1.0f, -1.0f, float(c.period));
        const float limit = 16.0f * s;
        size_t k = 0;
        while (k < c.now.size()) {
            size_t e = k + 1;
            while (e < c.now.size() && same_place(c.now[e], c.now[e - 1].x1, c.now[e - 1].y1)) ++e;
            float mx = 0.0f, my = 0.0f;
            for (size_t j = k; j < e; ++j) {
                mx += (c.now[j].x0 + c.now[j].x1 - c.before[j].x0 - c.before[j].x1) / 2.0f;
                my += (c.now[j].y0 + c.now[j].y1 - c.before[j].y0 - c.before[j].y1) / 2.0f;
            }
            mx /= float(e - k);
            my /= float(e - k);
            if (std::fabs(mx) <= limit && std::fabs(my) <= limit) {
                const float ox = mx / float(c.period) * t, oy = my / float(c.period) * t;
                for (size_t j = k; j < e; ++j) {
                    VectorLine& l = lines[c.begin + j];
                    l.x0 += ox;
                    l.x1 += ox;
                    l.y0 += oy;
                    l.y1 += oy;
                }
            }
            k = e;
        }
    }
    // A flash: rays from the lander, out and gone in a few frames.
    if (age < 8.0f) {
        const float u = age / 8.0f;
        for (int i = 0; i < 12; ++i) {
            const float a = (float(i) + 0.5f * float(i % 2)) * 2.0f * kPi / 12.0f;
            const float r = (8.0f + 22.0f * u) * s * (i % 2 ? 0.6f : 1.0f);
            lines.push_back({c.x + std::cos(a) * r * 0.35f, c.y + std::sin(a) * r * 0.35f, c.x + std::cos(a) * r,
                             c.y + std::sin(a) * r, 1.0f - u, 0xFFFFFF, 0});
            paint(lines.back(), kFlashColor);
        }
    }
    // A ring of dust spreading over the ground, flattened.
    if (age < 24.0f) {
        const float u = age / 24.0f;
        const float r = (5.0f + 30.0f * (1.0f - (1.0f - u) * (1.0f - u))) * s;
        const float i = 0.7f * std::pow(1.0f - u, 1.5f);
        constexpr int kSides = 32;
        for (int k = 0; k < kSides; ++k) {
            const float a0 = float(k) * 2.0f * kPi / kSides, a1 = float(k + 1) * 2.0f * kPi / kSides;
            lines.push_back({c.x + std::cos(a0) * r, c.y + std::sin(a0) * r * 0.45f, c.x + std::cos(a1) * r,
                             c.y + std::sin(a1) * r * 0.45f, i, 0xFFFFFF, 0});
            paint(lines.back(), kDustColor);
        }
    }
}

} // namespace ae
