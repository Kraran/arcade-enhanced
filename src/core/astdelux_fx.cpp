// Asteroids Deluxe: the enhanced explosions (with smooth motion). Nothing
// here changes the game: these are lines added to, or moved in, the picture
// smooth_vectors gives.
//
// - A rock or the saucer hit (its status gets bit 7): its last outline breaks
//   into shards, one per line, that fly off from its centre with its own
//   speed added, turning, shrinking and fading; a few sparks at the hit,
//   the ship's too.
// - The game's explosion dots (rocks, saucer) glide apart (update_spins)
//   and fade out towards the end of the explosion.
// - The exploding ship's pieces, each drawn from its own absolute move at
//   whole units, are placed on the straight line their places follow,
//   turn slowly and fade.

#include "core/astdelux.h"
#include "core/spill.h"
#include <algorithm>
#include <cmath>

namespace ae {

namespace {
constexpr float kPi = 3.14159265f;
// An explosion's colour: yellow, then orange, then red as it dies (0..1).
uint32_t ember(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    const float g = u < 0.5f ? 226.0f - (226.0f - 140.0f) * u * 2.0f : 140.0f - (140.0f - 58.0f) * (u - 0.5f) * 2.0f;
    const float b = u < 0.5f ? 122.0f - (122.0f - 46.0f) * u * 2.0f : 46.0f - (46.0f - 34.0f) * (u - 0.5f) * 2.0f;
    return 0xFF0000u | uint32_t(std::lround(g)) << 8 | uint32_t(std::lround(b));
}
constexpr uint32_t kShipColor = 0x8CEBFFu, kShipShotColor = 0xB8F8FFu, kSaucerColor = 0x6CFF7Au;
constexpr uint32_t kSaucerShotColor = 0xFF5A6Eu, kMineColor = 0xFF5AF0u;

bool all_dots(const VectorList& v, size_t begin, size_t end) {
    for (size_t j = begin; j < end; ++j)
        if (v[j].x0 != v[j].x1 || v[j].y0 != v[j].y1) return false;
    return true;
}
} // namespace

float AsteroidsDeluxe::fx_random() {
    fx_seed_ = fx_seed_ * 1664525u + 1013904223u;
    return float(fx_seed_ >> 8) / float(1u << 24);
}

void AsteroidsDeluxe::clear_bursts() {
    shards_.clear();
    pieces_.clear();
    piece_lines_.clear();
    for (VectorList& o : outline_) o.clear();
    sparks_.clear();
    flame_ = Flame{};
}

bool AsteroidsDeluxe::piece_place(const Piece& p, double t, float& x, float& y) const {
    if (p.n < 3) return false;
    const double d = p.n * p.stt - p.st * p.st;
    if (std::fabs(d) < 1e-9) return false;
    const double ax = (p.n * p.stx - p.st * p.sx) / d, bx = (p.sx - ax * p.st) / p.n;
    const double ay = (p.n * p.sty - p.st * p.sy) / d, by = (p.sy - ay * p.st) / p.n;
    x = float(ax * t + bx);
    y = float(ay * t + by);
    return true;
}

void AsteroidsDeluxe::update_bursts() {
    ++fx_clock_;
    for (Shard& s : shards_) {
        s.x += s.vx;
        s.y += s.vy;
        s.angle += s.turn;
        ++s.age;
    }
    std::erase_if(shards_, [](const Shard& s) {
        constexpr float far = float(kSpillMargin);
        return s.age >= s.life || s.x < -far || s.y < -far || s.x > float(kScreenWidth) + far || s.y > float(kScreenHeight) + far;
    });
    piece_lines_.clear();
    const Places& now = history_[0];
    const Places& before = history_[1];
    if (now.player < 0) {
        clear_bursts();
        return;
    }

    // Each live object's outline, as last drawn.
    std::vector<bool> matched(shown_.size(), false);
    for (const Group& g : groups_) {
        for (size_t j = g.begin; j < g.end; ++j) matched[j] = true;
        if (g.object >= kSpins || g.object == kShip) continue;
        const uint8_t st = history_[size_t(g.k)].status[size_t(g.object)];
        if ((st & 0x80) || all_dots(shown_, g.begin, g.end)) continue;
        outline_[size_t(g.object)].assign(shown_.begin() + std::ptrdiff_t(g.begin), shown_.begin() + std::ptrdiff_t(g.end));
    }

    // The hits of this frame.
    for (int obj = 0; obj < kSpins; ++obj) {
        const uint8_t was = before.status[size_t(obj)], is = now.status[size_t(obj)];
        if (before.player != now.player || was == 0 || (was & 0x80) || !(is & 0x80)) continue;
        const float cx = float(before.x[size_t(obj)]) / 8.0f - float(kLeftX);
        const float cy = float(kTopY) - (float(before.y[size_t(obj)]) / 8.0f + 128.0f);
        float vx = 0.0f, vy = 0.0f;
        const Places& older = history_[2];
        if (older.player == before.player && older.on[size_t(obj)] && !(older.status[size_t(obj)] & 0x80)) {
            vx = float(before.x[size_t(obj)] - older.x[size_t(obj)]) / 8.0f;
            vy = -float(before.y[size_t(obj)] - older.y[size_t(obj)]) / 8.0f;
            if (std::fabs(vx) > 8.0f || std::fabs(vy) > 8.0f) vx = vy = 0.0f; // wrapped around
        }
        if (varied_rocks && plain_rock(obj, was) && looks_[size_t(obj)].status == was) {
            // The rock as it was drawn (astdelux_rocks.cpp).
            outline_[size_t(obj)].clear();
            add_rock(outline_[size_t(obj)], obj, cx, cy, rock_angle(obj, 0.0f), 1.0f, 0);
        }
        if (obj != kShip) {
            for (const VectorLine& l : outline_[size_t(obj)]) {
                if (l.x0 == l.x1 && l.y0 == l.y1) continue;
                Shard s{};
                s.x = (l.x0 + l.x1) / 2.0f;
                s.y = (l.y0 + l.y1) / 2.0f;
                s.hx = (l.x1 - l.x0) / 2.0f;
                s.hy = (l.y1 - l.y0) / 2.0f;
                float dx = s.x - cx, dy = s.y - cy;
                const float len = std::hypot(dx, dy);
                if (len > 0.01f) {
                    dx /= len;
                    dy /= len;
                } else {
                    const float a = fx_random() * 2.0f * kPi;
                    dx = std::cos(a);
                    dy = std::sin(a);
                }
                const float speed = 0.45f + 0.9f * fx_random();
                s.vx = vx * 0.8f + dx * speed;
                s.vy = vy * 0.8f + dy * speed;
                s.turn = (0.04f + 0.1f * fx_random()) * (fx_random() < 0.5f ? -1.0f : 1.0f);
                s.intensity = std::max(l.intensity, 0.6f);
                s.life = 38 + int(fx_random() * 22.0f);
                shards_.push_back(s);
            }
        }
        // Sparks.
        const int sparks = obj == kShip ? 14 : 10;
        for (int i = 0; i < sparks; ++i) {
            const float a = (float(i) + fx_random()) * 2.0f * kPi / float(sparks);
            const float speed = 2.2f + 2.0f * fx_random();
            Shard s{};
            s.x = cx;
            s.y = cy;
            s.hx = std::cos(a) * 1.5f;
            s.hy = std::sin(a) * 1.5f;
            s.vx = vx * 0.5f + std::cos(a) * speed;
            s.vy = vy * 0.5f + std::sin(a) * speed;
            s.turn = 0.0f;
            s.intensity = 1.0f;
            s.life = 9 + int(fx_random() * 8.0f);
            shards_.push_back(s);
        }
        outline_[size_t(obj)].clear();
        if (obj == kShip) pieces_.clear();
    }
    for (int obj = 0; obj < kSpins; ++obj)
        if (!now.on[size_t(obj)]) outline_[size_t(obj)].clear();

    // The exploding ship's pieces: one line each, from its own absolute move,
    // near the ship.
    if (!(now.status[kShip] & 0x80)) {
        pieces_.clear();
        return;
    }
    const float sx = float(now.x[kShip]) / 8.0f - float(kLeftX);
    const float sy = float(kTopY) - (float(now.y[kShip]) / 8.0f + 128.0f);
    size_t i = 0;
    while (i < shown_.size()) {
        size_t end = i;
        while (end < shown_.size() && shown_[end].origin == shown_[i].origin) ++end;
        const VectorLine& l = shown_[i];
        const float ox = float(int(l.origin & 0xFFFF) - kLeftX), oy = float(kTopY - int(l.origin >> 16));
        if (end == i + 1 && !matched[i] && l.x0 == ox && l.y0 == oy && std::fabs(ox - sx) < 200.0f &&
            std::fabs(oy - sy) < 200.0f) {
            const float lx = l.x1 - l.x0, ly = l.y1 - l.y0;
            int found = -1;
            float best = 4.0f;
            for (size_t k = 0; k < pieces_.size(); ++k) {
                Piece& p = pieces_[k];
                if (p.last != fx_clock_ - 1 || std::fabs(p.lx - lx) > 0.01f || std::fabs(p.ly - ly) > 0.01f) continue;
                float px = 0.0f, py = 0.0f;
                if (!piece_place(p, double(fx_clock_), px, py)) {
                    px = float(p.sx / p.n);
                    py = float(p.sy / p.n);
                    best = 8.0f;
                }
                const float d = std::hypot(px - ox, py - oy);
                if (d < best) {
                    best = d;
                    found = int(k);
                }
            }
            if (found < 0) {
                Piece p;
                p.lx = lx;
                p.ly = ly;
                p.first = fx_clock_;
                p.turn = (0.02f + 0.05f * fx_random()) * (fx_random() < 0.5f ? -1.0f : 1.0f);
                pieces_.push_back(p);
                found = int(pieces_.size()) - 1;
            }
            Piece& p = pieces_[size_t(found)];
            const double t = double(fx_clock_ - p.first);
            p.n += 1;
            p.st += t;
            p.stt += t * t;
            p.sx += ox;
            p.stx += t * ox;
            p.sy += oy;
            p.sty += t * oy;
            p.last = fx_clock_;
            piece_lines_.push_back({i, found});
        }
        i = end;
    }
    // Pieces gone for two frames are dropped (the line -> piece map follows).
    std::vector<int> index(pieces_.size(), -1);
    int kept = 0;
    for (size_t k = 0; k < pieces_.size(); ++k)
        if (pieces_[k].last >= fx_clock_ - 2) index[k] = kept++;
    std::erase_if(pieces_, [this](const Piece& p) { return p.last < fx_clock_ - 2; });
    for (auto& pl : piece_lines_) pl.second = index[size_t(pl.second)];
    pieces_smoothed_ += int(piece_lines_.size());
}

void AsteroidsDeluxe::draw_bursts(float alpha) {
    const float a = alpha - 1.0f; // the frame before at 0
    // The game's explosion dots fade out over the explosion's end.
    for (const Group& g : groups_) {
        if (g.object >= kSpins || g.object == kShip) continue;
        const uint8_t st = history_[size_t(g.k)].status[size_t(g.object)];
        if (!(st & 0x80) || !all_dots(smooth_, g.begin, g.end)) continue;
        const float fade = std::clamp(float(0x104 - int(st)) / 44.0f, 0.15f, 1.0f);
        for (size_t j = g.begin; j < g.end; ++j) {
            smooth_[j].intensity *= fade;
            smooth_[j].burst = true;
        }
    }
    // The ship's pieces on their straight lines.
    for (const auto& [line, k] : piece_lines_) {
        const Piece& p = pieces_[size_t(k)];
        VectorLine& l = smooth_[line];
        l.burst = true;
        const double t = double(fx_clock_ - p.first) + double(a);
        float x = l.x0, y = l.y0;
        float fx = 0.0f, fy = 0.0f;
        if (piece_place(p, t, fx, fy) && std::hypot(fx - x, fy - y) < 3.0f) {
            x = fx;
            y = fy;
        }
        // Turned around its middle.
        const float ang = p.turn * float(t);
        const float c = std::cos(ang), s = std::sin(ang);
        const float mx = x + p.lx / 2.0f, my = y + p.ly / 2.0f;
        const float hx = (p.lx * c - p.ly * s) / 2.0f, hy = (p.lx * s + p.ly * c) / 2.0f;
        l.x0 = mx - hx;
        l.y0 = my - hy;
        l.x1 = mx + hx;
        l.y1 = my + hy;
        l.intensity *= std::clamp(1.0f - float(t) / 110.0f, 0.4f, 1.0f);
    }
    // Shards and sparks.
    for (const Shard& s : shards_) {
        const float u = std::clamp((float(s.age) + a) / float(s.life), 0.0f, 1.0f);
        const float fade = std::pow(1.0f - u, 1.5f);
        if (fade <= 0.01f) continue;
        const float x = s.x + s.vx * a, y = s.y + s.vy * a, ang = s.angle + s.turn * a;
        const float k = 1.0f - 0.45f * u;
        const float c = std::cos(ang) * k, sn = std::sin(ang) * k;
        const float hx = s.hx * c - s.hy * sn, hy = s.hx * sn + s.hy * c;
        smooth_.push_back({x - hx, y - hy, x + hx, y + hy, s.intensity * fade, 0xFFFFFF, 0, true});
        paint(smooth_.back(), ember(u));
    }
}


// The thrust flame. The game draws a small V behind the ship (two lines from
// its rear corners to a point 4 units back) on some frames while the thrust
// is on (the thrust sound's latch bit). Here the flame is drawn every frame,
// from the ship's own rear corners (the two points of its picture farthest
// back on each side of its heading, RAM 0x79), its length and shape drawn
// anew each frame, and sparks fly off its tip.
float AsteroidsDeluxe::flame_random() {
    flame_seed_ = flame_seed_ * 1664525u + 1013904223u;
    return float(flame_seed_ >> 8) / float(1u << 24);
}

void AsteroidsDeluxe::update_flame() {
    Flame& f = flame_;
    f.found = false;
    f.game_flame.clear();
    const uint8_t ship = booted_ ? peek(kStatus + kShip) : 0;
    const bool alive = game_running() && ship != 0 && !(ship & 0x80);
    const Group* g = nullptr;
    for (const Group& x : groups_)
        if (x.object == kShip) g = &x;
    if (alive && g && g->end - g->begin >= 8) {
        const float a = float(history_[size_t(g->k)].heading / 4 * 4) * 2.0f * kPi / 256.0f; // its picture's
        f.fx = std::cos(a);
        f.fy = -std::sin(a);
        const uint32_t origin = shown_[g->begin].origin;
        const float cx = float(int(origin & 0xFFFF) - kLeftX), cy = float(kTopY - int(origin >> 16));
        // The rear corners: on each side, the point farthest back.
        float best_a = 1e9f, best_b = 1e9f, rear = 1e9f;
        for (size_t j = g->begin; j < g->end; ++j)
            for (int e = 0; e < 2; ++e) {
                const float px = (e ? shown_[j].x1 : shown_[j].x0) - cx, py = (e ? shown_[j].y1 : shown_[j].y0) - cy;
                const float along = px * f.fx + py * f.fy, side = -px * f.fy + py * f.fx;
                if (side >= 3.0f && along < best_a) best_a = along, f.ax = px, f.ay = py;
                if (side <= -3.0f && along < best_b) best_b = along, f.bx = px, f.by = py;
                if (std::fabs(side) >= 3.0f) rear = std::min(rear, along);
            }
        if (best_a < 1e8f && best_b < 1e8f) {
            f.found = true;
            f.begin = g->begin;
            f.end = g->end;
            // The game's flame: lines reaching behind the rear, near the axis.
            for (size_t j = g->begin; j < g->end; ++j) {
                for (int e = 0; e < 2; ++e) {
                    const float px = (e ? shown_[j].x1 : shown_[j].x0) - cx, py = (e ? shown_[j].y1 : shown_[j].y0) - cy;
                    const float along = px * f.fx + py * f.fy, side = -px * f.fy + py * f.fx;
                    if (along < rear - 1.5f && std::fabs(side) < 2.5f) {
                        f.game_flame.push_back(j);
                        break;
                    }
                }
            }
        }
    }
    f.thrust = alive && (latch_ & 0x08) && f.found;
    f.level_before = f.level;
    f.level = std::clamp(f.level + (f.thrust ? 0.34f : -0.25f), 0.0f, 1.0f);
    if (!alive) f.level = f.level_before = 0.0f;
    // A new shape each frame: mostly long, now and then a short gasp.
    f.len_before = f.len;
    f.wob_before = f.wob;
    const float r = flame_random();
    f.len = r < 0.15f ? 0.35f + 0.2f * flame_random() : 0.65f + 0.35f * flame_random();
    f.wob = (flame_random() - 0.5f) * 2.0f;
    f.side = flame_random();
    // Sparks: from the tip, backwards, with the ship's own speed.
    for (Spark& s : sparks_) {
        s.x += s.vx;
        s.y += s.vy;
        ++s.age;
    }
    std::erase_if(sparks_, [](const Spark& s) { return s.age >= s.life; });
    if (f.thrust && f.found && flame_random() < 0.55f && sparks_.size() < 24) {
        const uint32_t origin = shown_[f.begin].origin;
        const float cx = float(int(origin & 0xFFFF) - kLeftX), cy = float(kTopY - int(origin >> 16));
        const Places& now = history_[0];
        const Places& before = history_[1];
        float vx = 0.0f, vy = 0.0f;
        if (now.player == before.player && before.on[size_t(kShip)]) {
            vx = float(now.x[size_t(kShip)] - before.x[size_t(kShip)]) / 8.0f;
            vy = -float(now.y[size_t(kShip)] - before.y[size_t(kShip)]) / 8.0f;
            if (std::fabs(vx) > 8.0f || std::fabs(vy) > 8.0f) vx = vy = 0.0f; // wrapped around
        }
        const float len = (8.0f + 10.0f * f.len) * f.level;
        const float mx = (f.ax + f.bx) / 2.0f, my = (f.ay + f.by) / 2.0f;
        const float speed = 1.4f + 1.6f * flame_random(), spread = (flame_random() - 0.5f) * 1.2f;
        sparks_.push_back({cx + mx - f.fx * len, cy + my - f.fy * len,
                           vx - f.fx * speed - f.fy * spread, vy - f.fy * speed + f.fx * spread, 0,
                           8 + int(10.0f * flame_random())});
    }
}

void AsteroidsDeluxe::add_thrust_flame(VectorList& lines, float alpha) const {
    Flame f = flame_;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    const float level = f.level_before + (f.level - f.level_before) * alpha;
    // Sparks: dots, fading, where they are between the last two frames.
    for (const Spark& s : sparks_) {
        const float t = alpha - 1.0f;
        const float x = s.x + s.vx * t, y = s.y + s.vy * t;
        const float k = 1.0f - (float(s.age) + alpha) / float(s.life);
        if (k > 0.0f) {
            lines.push_back({x, y, x, y, 0.25f + 0.5f * k, 0xFFFFFF, 0});
            paint(lines.back(), 0xFFC27Au);
        }
    }
    if (!f.found || f.end > shown_.size() || f.end > lines.size()) return;
    // The ship's lines may be moved and turned (smooth motion): the same here.
    if (lines[f.begin].origin != shown_[f.begin].origin) return;
    const VectorLine& drawn = lines[f.begin];
    const VectorLine& own = shown_[f.begin];
    const bool moved = drawn.x0 != own.x0 || drawn.y0 != own.y0 || drawn.x1 != own.x1 || drawn.y1 != own.y1;
    const float dx = moved ? moved_.dx : 0.0f, dy = moved ? moved_.dy : 0.0f;
    if (moved) {
        const float c = std::cos(moved_.turn), s = std::sin(moved_.turn);
        auto put = [&](float& x, float& y) {
            const float px = x;
            x = px * c - y * s;
            y = px * s + y * c;
        };
        put(f.ax, f.ay);
        put(f.bx, f.by);
        put(f.fx, f.fy);
    }
    if (level <= 0.0f) return;
    for (size_t j : f.game_flame) lines[j].intensity = 0.0f;
    const uint32_t origin = shown_[f.begin].origin;
    const float cx = float(int(origin & 0xFFFF) - kLeftX) + dx, cy = float(kTopY - int(origin >> 16)) + dy;
    const float ax = cx + f.ax, ay = cy + f.ay, bx = cx + f.bx, by = cy + f.by;
    const float mx = (ax + bx) / 2.0f, my = (ay + by) / 2.0f;
    const float sx = -f.fy, sy = f.fx; // across the ship
    // The flicker jumps from frame to frame, as a flame does.
    const float shape = alpha < 0.5f ? f.len_before : f.len, wob = alpha < 0.5f ? f.wob_before : f.wob;
    const float len = (8.0f + 10.0f * shape) * level;
    auto line = [&](float x0, float y0, float x1, float y1, float i, uint32_t rgb) {
        lines.push_back({x0, y0, x1, y1, i * std::min(1.0f, level * 1.5f), 0xFFFFFF, origin});
        paint(lines.back(), rgb);
    };
    auto at = [&](float back, float across) {
        return std::pair<float, float>{mx - f.fx * back + sx * across, my - f.fy * back + sy * across};
    };
    // The outer flame: from each corner, out and in to a tip that sways.
    const auto p1 = at(len * 0.4f, 3.4f + 0.8f * wob), p2 = at(len * 0.4f, -3.4f + 0.8f * wob);
    const auto tip = at(len, 1.6f * wob);
    line(ax, ay, p1.first, p1.second, 0.85f, 0xFFA048u);
    line(p1.first, p1.second, tip.first, tip.second, 0.85f, 0xFFA048u);
    line(tip.first, tip.second, p2.first, p2.second, 0.85f, 0xFFA048u);
    line(p2.first, p2.second, bx, by, 0.85f, 0xFFA048u);
    // The hot core: shorter, nearly white.
    const float cax = ax + (mx - ax) * 0.5f, cay = ay + (my - ay) * 0.5f;
    const float cbx = bx + (mx - bx) * 0.5f, cby = by + (my - by) * 0.5f;
    const auto core = at(len * 0.55f, 0.5f * wob);
    line(cax, cay, core.first, core.second, 1.0f, 0xFFF2D0u);
    line(core.first, core.second, cbx, cby, 1.0f, 0xFFF2D0u);
    // Now and then a tongue licks out on one side.
    if (f.side > 0.55f) {
        const bool left = f.side > 0.78f;
        const auto t1 = at(len * 0.75f, left ? 5.0f : -5.0f);
        line(left ? ax : bx, left ? ay : by, t1.first, t1.second, 0.55f, 0xFF7A30u);
    }
}

// Colours.
void AsteroidsDeluxe::set_screen_tint(float r, float g, float b) {
    tint_[0] = std::clamp(r, 0.0f, 1.0f);
    tint_[1] = std::clamp(g, 0.0f, 1.0f);
    tint_[2] = std::clamp(b, 0.0f, 1.0f);
}

void AsteroidsDeluxe::paint(VectorLine& l, uint32_t rgb) const {
    if (!colors) {
        l.rgb = 0xFFFFFF;
        return;
    }
    paint_line(l, rgb, tint_);
}

void AsteroidsDeluxe::colorize(VectorList& lines) const {
    if (!colors) return;
    auto burst = [](uint8_t st) { return ember(float(int(st) - 0xA0) / float(0xFF - 0xA0)); };
    for (const Group& g : groups_) {
        if (g.end > lines.size() || g.end > shown_.size()) continue;
        const uint8_t st = history_[size_t(g.k)].status[size_t(g.object)];
        uint32_t rgb = 0;
        if (g.object == kShip) rgb = (st & 0x80) ? burst(st) : kShipColor;
        else if (g.object == kSaucer) rgb = (st & 0x80) ? burst(st) : kSaucerColor;
        else if (g.object >= kSaucerShot && g.object < kShipShot) rgb = kSaucerShotColor;
        else if (g.object >= kShipShot) rgb = kShipShotColor;
        else if (st & 0x80) rgb = burst(st);
        else if (st & 0x40) rgb = kMineColor;
        if (!rgb) continue; // the rocks stay white
        for (size_t j = g.begin; j < g.end; ++j) paint(lines[j], rgb);
    }
    // The exploding ship's pieces, each drawn from its own move.
    const uint8_t ship = peek(kStatus + kShip);
    for (const auto& [line, k] : piece_lines_)
        if (line < lines.size() && line < shown_.size()) paint(lines[line], (ship & 0x80) ? burst(ship) : ember(0.5f));
}

} // namespace ae
