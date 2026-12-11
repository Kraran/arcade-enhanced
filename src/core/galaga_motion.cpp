#include "core/galaga_motion.h"

#include <algorithm>
#include <cmath>

namespace ae {

void GalagaMotion::update(const Galaga& g) {
    const uint64_t f = g.frame_count();
    if (frames_ > 0 && f != frame_ + 1) frames_ = 0; // not the next frame: a state, a rewind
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
        const uint64_t since = last_change_[i] ? f - last_change_[i] : kMaxTurnFrames;
        last_change_[i] = f;
        turns_[i] = {};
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
        auto turning_set = [](int c) { return (c < 0x20 || c >= 0x50) && (c & 7) != 7; };
        if (!turning_set(ca) || !turning_set(cb) || (ca >> 3) != (cb >> 3)) continue;
        if ((prev_.flips[i] | cur_.flips[i]) & 0x0C) continue;
        ++turns_seen_;
        const double angle = turn_between(g, ca, prev_.flips[i], cb, cur_.flips[i]);
        if (angle == 0.0) continue;
        ++turns_matched_;
        turns_[i] = {f, angle, double(std::clamp<uint64_t>(since, 1, kMaxTurnFrames))};
    }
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
    if (exact) p.angle = {};
    g.render_scaled(out.data(), kFactor, p, shift);
}

} // namespace ae
