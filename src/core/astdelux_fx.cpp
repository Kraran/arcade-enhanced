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
#include <algorithm>
#include <cmath>

namespace ae {

namespace {
constexpr float kPi = 3.14159265f;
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
        return s.age >= s.life || s.x < -60.0f || s.y < -60.0f || s.x > float(kScreenWidth) + 60.0f ||
               s.y > float(kScreenHeight) + 60.0f;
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
        for (size_t j = g.begin; j < g.end; ++j) smooth_[j].intensity *= fade;
    }
    // The ship's pieces on their straight lines.
    for (const auto& [line, k] : piece_lines_) {
        const Piece& p = pieces_[size_t(k)];
        VectorLine& l = smooth_[line];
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
        smooth_.push_back({x - hx, y - hy, x + hx, y + hy, s.intensity * fade, 0xFFFFFF, 0});
    }
}

} // namespace ae
