#include "core/galaga_motion.h"

#include "core/motion.h"

#include <algorithm>
#include <cmath>

namespace ae {

void GalagaMotion::update(const Galaga& g) {
    const uint64_t f = g.frame_count();
    if (frames_ > 0 && f != frame_ + 1) { // not the next frame: a state, a rewind
        frames_ = 0;
        turns_ = {};
        beats_ = {};
        last_change_ = {};
    }
    prev_ = cur_;
    cur_.places = g.placement();
    for (int i = 0; i < 64; ++i) {
        cur_.colour[size_t(i)] = g.peek(uint16_t(0x8B81 + 2 * i)) & 0x3F;
        cur_.code[size_t(i)] = g.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F;
        cur_.flips[size_t(i)] = g.peek(uint16_t(0x9B80 + 2 * i)) & 0x0F;
    }
    cur_.star_step = g.last_star_step();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
    if (frames_ < 2) return;
    for (size_t i = 0; i < 64; ++i) {
        const int ca = prev_.code[i], cb = cur_.code[i];
        if (ca == cb && prev_.flips[i] == cur_.flips[i]) continue;
        const bool prev_change = last_change_[i] != 0;
        const uint64_t since = prev_change ? f - last_change_[i] : kMaxTurnFrames;
        last_change_[i] = f;
        turns_[i] = {};
        beats_[i] = {};
        // A turn: the same sprite (colour, place), one of the 7 pictures of
        // the same set of 8 (the eighth is a wing beat), single size.
        const double dx = cur_.places.x[i] - prev_.places.x[i];
        double dy = cur_.places.y[i] - prev_.places.y[i];
        if (dy > 128) dy -= 256;
        if (dy < -128) dy += 256;
        if (cur_.colour[i] != prev_.colour[i] || std::fabs(dx) > kMaxStep || std::fabs(dy) > kMaxStep) continue;
        // Turning pictures: the fighter and the enemies (0x00-0x1F), the
        // challenging stages' enemies (0x50-0x7F); not the beam, the
        // explosions, the scores.
        auto enemy_set = [](int c) { return c < 0x20 || c >= 0x50; };
        // A wing beat: the last pose and the eighth picture of the set, unflipped or flipped alike.
        if (enemy_set(ca) && (ca ^ cb) == 1 && (ca & 6) == 6 && prev_.flips[i] == cur_.flips[i] &&
            !(cur_.flips[i] & 0x0C)) {
            ++beats_seen_;
            const uint64_t shown = since == uint64_t(kMaxTurnFrames) && !prev_change ? kBeatFrames : since;
            beats_[i] = {f, double(std::clamp<uint64_t>(shown, 4, kBeatFrames)), trips(g, ca, cb, cur_.flips[i])};
            continue;
        }
        auto turning_set = [&](int c) { return enemy_set(c) && (c & 7) != 7; };
        if (!turning_set(ca) || !turning_set(cb) || (ca >> 3) != (cb >> 3)) continue;
        if ((prev_.flips[i] | cur_.flips[i]) & 0x0C) continue;
        ++turns_seen_;
        const double angle = turn_between(g, ca, prev_.flips[i], cb, cur_.flips[i]);
        if (angle == 0.0) continue;
        ++turns_matched_;
        turns_[i] = {f, angle, double(std::clamp<uint64_t>(since, 1, kMaxTurnFrames))};
    }
}

const std::vector<Galaga::MorphPixel>* GalagaMotion::trips(const Galaga& g, int code_a, int code_b, int flips) {
    const int key = (code_a << 12) | (code_b << 4) | flips;
    auto it = trips_.find(key);
    if (it != trips_.end()) return &it->second;
    struct P {
        int x, y, pen;
    };
    // The pictures as drawn (flips applied), their lit pixels.
    auto pixels = [&](int code) {
        std::vector<P> v;
        const uint8_t* px = &g.sprite_pictures()[size_t(code & 0x7F) * 256];
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                const int pen = px[size_t((flips & 2) ? 15 - y : y) * 16 + size_t((flips & 1) ? 15 - x : x)];
                if (pen) v.push_back({x, y, pen});
            }
        return v;
    };
    const std::vector<P> a = pixels(code_a), b = pixels(code_b);
    std::vector<Galaga::MorphPixel> out;
    if (!a.empty() && !b.empty()) {
        // Every pixel of the smaller set to a distinct pixel of the other,
        // the shortest trips overall, a change of pen costing as a 4 pixel
        // trip; the other's extra pixels split from (or merge into) the
        // nearest. As Space Invaders' and Pac-Man's poses.
        const bool flip = a.size() > b.size();
        const std::vector<P>& rows = flip ? b : a;
        const std::vector<P>& cols = flip ? a : b;
        auto cost = [](P p, P q) {
            return double((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y)) + (p.pen != q.pen ? 16.0 : 0.0);
        };
        std::vector<std::vector<double>> c(rows.size(), std::vector<double>(cols.size()));
        for (size_t i = 0; i < rows.size(); ++i)
            for (size_t j = 0; j < cols.size(); ++j) c[i][j] = cost(rows[i], cols[j]);
        const std::vector<int> col = min_cost_assignment(c);
        std::vector<char> taken(cols.size(), 0);
        auto add = [&](P r, P q) {
            const P s = flip ? q : r, d = flip ? r : q;
            out.push_back({int8_t(s.x), int8_t(s.y), int8_t(d.x), int8_t(d.y), uint8_t(s.pen), uint8_t(d.pen)});
        };
        for (size_t i = 0; i < rows.size(); ++i) {
            taken[size_t(col[i])] = 1;
            add(rows[i], cols[size_t(col[i])]);
        }
        for (size_t j = 0; j < cols.size(); ++j) {
            if (taken[j]) continue;
            size_t best = 0;
            for (size_t i = 1; i < rows.size(); ++i)
                if (cost(rows[i], cols[j]) < cost(rows[best], cols[j])) best = i;
            add(rows[best], cols[j]);
        }
    }
    return &trips_.emplace(key, std::move(out)).first->second;
}

double GalagaMotion::turn_between(const Galaga&, int code_a, int flips_a, int code_b, int flips_b) {
    // The 7 pictures of a set point from up (0) to left (6) by 15 degrees,
    // in the native picture (x right, y down); the flips mirror them. The
    // turn is the change of heading, one or two steps.
    constexpr double kStep = 3.14159265358979323846 / 12.0;
    auto heading = [&](int code, int flips) {
        const double a = (code & 7) * kStep;
        double x = -std::sin(a), y = -std::cos(a);
        if (flips & 1) x = -x;
        if (flips & 2) y = -y;
        return std::atan2(y, x);
    };
    // (turned_pen() turns the other way round from these headings: verified
    // on the pictures, the old one matches the new one turned by this.)
    double d = heading(code_b, flips_b) - heading(code_a, flips_a);
    while (d > 3.14159265358979323846) d -= 2 * 3.14159265358979323846;
    while (d < -3.14159265358979323846) d += 2 * 3.14159265358979323846;
    // Larger: not a turn (a picture reused, a reflection).
    if (std::fabs(d) > 2 * kStep + 1e-6) return 0.0;
    return d;
}

Galaga::Placement GalagaMotion::placement(double t, double* star_shift) const {
    Galaga::Placement p = cur_.places;
    if (star_shift) *star_shift = 0.0;
    if (frames_ < 2) return p;
    // Turning sprites (a turn can last longer than a frame).
    if (turning)
        for (size_t i = 0; i < 64; ++i) {
            const Turn& tr = turns_[i];
            if (tr.angle == 0.0) continue;
            const double q = std::clamp((t - (double(tr.frame) - 1.0)) / tr.period, 0.0, 1.0);
            p.angle[i] = tr.angle * (1.0 - q);
        }
    // Beating wings: the old picture's pixels on their way to the new one,
    // eased in and out (a wing slows at each end of its beat).
    if (turning)
        for (size_t i = 0; i < 64; ++i) {
            const Beat& b = beats_[i];
            if (!b.trips || b.trips->empty()) continue;
            const double q = std::clamp((t - (double(b.frame) - 1.0)) / b.period, 0.0, 1.0);
            if (q >= 1.0) continue;
            p.morph[i] = b.trips;
            p.morph_t[i] = q * q * (3.0 - 2.0 * q);
        }
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    if (a >= 1.0) return p;
    for (size_t i = 0; i < 64; ++i) {
        const double dx = cur_.places.x[i] - prev_.places.x[i];
        // The vertical place wraps every 256 lines.
        double dy = cur_.places.y[i] - prev_.places.y[i];
        if (dy > 128) dy -= 256;
        if (dy < -128) dy += 256;
        if (cur_.colour[i] != prev_.colour[i] || std::fabs(dx) > kMaxStep || std::fabs(dy) > kMaxStep) continue;
        p.x[i] -= dx * (1.0 - a);
        p.y[i] -= dy * (1.0 - a);
    }
    if (star_shift && std::abs(cur_.star_step) <= kMaxStep) *star_shift = cur_.star_step * (1.0 - a);
    return p;
}

void GalagaMotion::compose(const Galaga& g, double t, std::vector<uint32_t>& out, bool exact) const {
    out.resize(size_t(Galaga::kScreenWidth) * Galaga::kScreenHeight * size_t(kFactor) * size_t(kFactor));
    const bool current = frames_ > 0 && frame_ == g.frame_count();
    double shift = 0.0;
    Galaga::Placement p = current ? placement(t, &shift) : g.placement();
    if (exact) {
        p.angle = {};
        p.morph = {};
    }
    g.render_scaled(out.data(), kFactor, p, shift);
}

} // namespace ae
