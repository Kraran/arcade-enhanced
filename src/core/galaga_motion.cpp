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
        morphs_ = {};
        last_change_ = {};
        bursts_.clear();
        reset_fx();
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
    update_fx(g, f);
    if (frames_ < 2) return;
    // Finished explosions fade out.
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(),
                                 [&](const Burst& b) { return double(f) - 1.0 - b.t0 > b.duration; }),
                  bursts_.end());
    auto half = [](int flips) { return (flips & 0x0C) ? 16.0 : 8.0; };
    for (size_t i = 0; i < 64; ++i) {
        const int ca = prev_.code[i], cb = cur_.code[i];
        // The centres (an explosion grows to double size about the same centre).
        const double cdx = cur_.places.x[i] + half(cur_.flips[i]) - prev_.places.x[i] - half(prev_.flips[i]);
        double cdy = cur_.places.y[i] + half(cur_.flips[i]) - prev_.places.y[i] - half(prev_.flips[i]);
        if (cdy > 128) cdy -= 256;
        if (cdy < -128) cdy += 256;
        const bool near = std::fabs(cdx) <= kMaxStep && std::fabs(cdy) <= kMaxStep;
        // The last picture of an explosion taken away (another picture, or
        // moved out of sight): its dots fly on and fade.
        const int last = blast_index(ca, prev_.flips[i]);
        if ((last == 4 || last == 13) && (ca != cb || !near || prev_.flips[i] != cur_.flips[i])) {
            ++bursts_seen_;
            const bool fighter = last == 13;
            Burst b{double(f) - 1.0, prev_.places.x[i] + 16.0, prev_.places.y[i] + 16.0, fighter ? kEmberFrames : 12.0,
                    fighter, {}};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    uint32_t rgb = 0;
                    const int pen = g.drawn_pen(ca, prev_.flips[i], x, y);
                    if (!pen || !g.pen_rgb(prev_.colour[i], pen, rgb)) continue;
                    const double rx = x + 0.5 - 16.0, ry = y + 0.5 - 16.0;
                    if (!fighter) { // an enemy's: the dots go on spreading as they did, and fade
                        b.dots.push_back({rx, ry, rx * 0.07, ry * 0.07, 12.0, rgb});
                        continue;
                    }
                    // The fighter's: each dot its own speed, a little off the
                    // radius, and its own life (fixed per dot, no flicker).
                    uint32_t h = uint32_t(x * 73856093) ^ uint32_t(y * 19349663) ^ uint32_t(f * 83492791u);
                    auto rnd = [&h]() {
                        h ^= h << 13;
                        h ^= h >> 17;
                        h ^= h << 5;
                        return double(h & 0xFFFF) / 65535.0;
                    };
                    // Speed not by distance (the square picture would grow as a
                    // square): every dot outward at its own pace, the cloud
                    // rounding out, the middle opening up.
                    const double dir = std::atan2(ry, rx) + (rnd() - 0.5) * 0.9, sp = 0.2 + 0.5 * rnd();
                    b.dots.push_back({rx, ry, std::cos(dir) * sp, std::sin(dir) * sp, kEmberFrames * (0.55 + 0.45 * rnd()), rgb});
                }
            if (!b.dots.empty()) bursts_.push_back(std::move(b));
        }
        if (ca == cb && prev_.flips[i] == cur_.flips[i]) continue;
        const bool prev_change = last_change_[i] != 0;
        const uint64_t since = prev_change ? f - last_change_[i] : kMaxTurnFrames;
        last_change_[i] = f;
        const double left = turn_left(i, double(f) - 1.0); // of the turn before, when it is not over
        turns_[i] = {};
        morphs_[i] = {};
        // An explosion's next picture (or its first, from the sprite hit):
        // the same object, whatever its colour.
        const int step = blast_index(cb, cur_.flips[i]);
        if (step >= 0 && near) {
            const int from = blast_index(ca, prev_.flips[i]);
            const bool first = (step == 0 || step == 10) && from < 0 && (ca < 0x20 || ca >= 0x50) && !(prev_.flips[i] & 0x0C);
            if (first || (from >= 0 && from == step - 1)) {
                ++blast_steps_;
                const double period = first ? (step == 0 ? 4.0 : 8.0) : double(std::clamp<uint64_t>(since, 2, 16));
                morphs_[i] = {f, period, trips(g, ca, prev_.flips[i], cb, cur_.flips[i]), prev_.colour[i], true};
                continue;
            }
        }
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
            morphs_[i] = {f, double(std::clamp<uint64_t>(shown, 4, kBeatFrames)),
                          trips(g, ca, prev_.flips[i], cb, cur_.flips[i]), prev_.colour[i], false};
            continue;
        }
        auto turning_set = [&](int c) { return enemy_set(c) && (c & 7) != 7; };
        if (!turning_set(ca) || !turning_set(cb) || (ca >> 3) != (cb >> 3)) continue;
        if ((prev_.flips[i] | cur_.flips[i]) & 0x0C) continue;
        ++turns_seen_;
        const double angle = turn_between(g, ca, prev_.flips[i], cb, cur_.flips[i]);
        if (angle == 0.0) continue;
        ++turns_matched_;
        // A slow turn takes the time the picture was held; one held longer
        // was not turning, and its turn begins at an ordinary pace. What is
        // left of the turn before goes on into this one.
        const uint64_t period = since > uint64_t(kStraightFrames) ? kMaxTurnFrames : std::min<uint64_t>(since, kSlowTurnFrames);
        turns_[i] = {f, std::clamp(angle + left, -0.8, 0.8), double(std::max<uint64_t>(period, 1))};
    }
}

double GalagaMotion::turn_left(size_t i, double t) const {
    const Turn& tr = turns_[i];
    if (tr.angle == 0.0) return 0.0;
    return tr.angle * (1.0 - std::clamp((t - (double(tr.frame) - 1.0)) / tr.period, 0.0, 1.0));
}

int GalagaMotion::blast_index(int code, int flips) {
    // An enemy's explosion 0-4 (41, 42, 43 single size, 44, 48 double), the
    // fighter's 10-13 (20, 24, 28, 2C double); -1 otherwise.
    const bool big = (flips & 0x0C) == 0x0C, small = (flips & 0x0C) == 0;
    switch (code) {
    case 0x41: return small ? 0 : -1;
    case 0x42: return small ? 1 : -1;
    case 0x43: return small ? 2 : -1;
    case 0x44: return big ? 3 : -1;
    case 0x48: return big ? 4 : -1;
    case 0x20: return big ? 10 : -1;
    case 0x24: return big ? 11 : -1;
    case 0x28: return big ? 12 : -1;
    case 0x2C: return big ? 13 : -1;
    default: return -1;
    }
}

const std::vector<Galaga::MorphPixel>* GalagaMotion::trips(const Galaga& g, int code_a, int flips_a, int code_b,
                                                           int flips_b) {
    const int key = ((code_a * 16 + flips_a) * 128 + code_b) * 16 + flips_b;
    auto it = trips_.find(key);
    if (it != trips_.end()) return &it->second;
    struct P {
        int x, y, pen;
    };
    // The pictures as drawn, their lit pixels in a 32 x 32 frame (a single
    // size picture in its middle).
    auto pixels = [&](int code, int flips) {
        std::vector<P> v;
        const int n = (flips & 0x0C) ? 32 : 16, o = (32 - n) / 2;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int pen = g.drawn_pen(code, flips, x, y);
                if (pen) v.push_back({x + o, y + o, pen});
            }
        return v;
    };
    const std::vector<P> a = pixels(code_a, flips_a), b = pixels(code_b, flips_b);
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
        for (size_t i = 0; i < 64; ++i)
            if (turns_[i].angle != 0.0) p.angle[i] = turn_left(i, t);
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    auto wrap = [](double d) { return d > 128 ? d - 256 : d < -128 ? d + 256 : d; };
    if (a < 1.0) {
        for (size_t i = 0; i < 64; ++i) {
            const double dx = cur_.places.x[i] - prev_.places.x[i];
            // The vertical place wraps every 256 lines.
            const double dy = wrap(cur_.places.y[i] - prev_.places.y[i]);
            if (cur_.colour[i] != prev_.colour[i] || std::fabs(dx) > kMaxStep || std::fabs(dy) > kMaxStep) continue;
            p.x[i] -= dx * (1.0 - a);
            p.y[i] -= dy * (1.0 - a);
        }
        if (star_shift && std::abs(cur_.star_step) <= kMaxStep) *star_shift = cur_.star_step * (1.0 - a);
    }
    // Pictures changing: the old one's pixels on their way to the new one's,
    // in a 32 x 32 frame about the sprite's centre (which glides).
    // Wing beats eased in and out (a wing slows at each end of its beat);
    // explosions' dots fly at a steady pace.
    auto half = [](int flips) { return (flips & 0x0C) ? 16.0 : 8.0; };
    for (size_t i = 0; i < 64; ++i) {
        const Morph& m = morphs_[i];
        if (!m.trips || m.trips->empty() || !(m.blast ? explosions : turning)) continue;
        const double q = std::clamp((t - (double(m.frame) - 1.0)) / m.period, 0.0, 1.0);
        if (q >= 1.0) continue;
        double cx = cur_.places.x[i] + half(cur_.flips[i]), cy = cur_.places.y[i] + half(cur_.flips[i]);
        if (m.frame == frame_ && a < 1.0) { // the centre glides from the old picture's
            const double dx = cx - prev_.places.x[i] - half(prev_.flips[i]);
            const double dy = wrap(cy - prev_.places.y[i] - half(prev_.flips[i]));
            if (std::fabs(dx) <= kMaxStep && std::fabs(dy) <= kMaxStep) {
                cx -= dx * (1.0 - a);
                cy -= dy * (1.0 - a);
            }
        }
        p.x[i] = cx - 16.0;
        p.y[i] = cy - 16.0;
        p.angle[i] = 0.0;
        p.morph[i] = m.trips;
        p.morph_t[i] = m.blast ? q : q * q * (3.0 - 2.0 * q);
        p.morph_colour[i] = m.colour_from;
    }
    if (explosions) place_bursts(t, p.sparks);
    if (effects) place_fx(t, p);
    return p;
}

// Finished explosions: their dots fly on outward and fade.
void GalagaMotion::place_bursts(double t, std::vector<Galaga::Placement::Spark>& sparks) const {
    for (const Burst& b : bursts_) {
        const double age = t - b.t0;
        if (age < 0.0 || age >= b.duration) continue;
        if (!b.soft) {
            const double fade = 1.0 - age / b.duration;
            for (const Dot& d : b.dots) {
                auto ch = [&](int s) { return uint32_t(std::lround(double((d.rgb >> s) & 0xFF) * fade)) << s; };
                sparks.push_back({b.cx + d.x + d.vx * age - 0.5, b.cy + d.y + d.vy * age - 0.5, ch(16) | ch(8) | ch(0)});
            }
            continue;
        }
        // The fighter's: a flash, then embers that slow down, swell into
        // soft glows (no pixel grid), cool from their colour through
        // yellow and orange to dark red, and die out one by one.
        if (age < 8.0) {
            const double q = age / 8.0;
            sparks.push_back({b.cx, b.cy, 0xFFF0C8u, float(10.0 + 10.0 * q), float(0.55 * (1.0 - q) * (1.0 - q))});
        }
        for (const Dot& d : b.dots) {
            if (age >= d.life) continue;
            const double q = age / d.life;
            const double travel = age * (1.0 - 0.5 * q); // slowing to half speed
            auto mix = [](uint32_t from, uint32_t to, double u) {
                auto ch = [&](int s) {
                    return uint32_t(std::lround(double((from >> s) & 255) * (1.0 - u) + double((to >> s) & 255) * u)) << s;
                };
                return ch(16) | ch(8) | ch(0);
            };
            uint32_t rgb = q < 0.25   ? mix(d.rgb, 0xFFE08Cu, q / 0.25)
                           : q < 0.6 ? mix(0xFFE08Cu, 0xFF7820u, (q - 0.25) / 0.35)
                                     : mix(0xFF7820u, 0x8C1400u, (q - 0.6) / 0.4);
            const double glow = (1.0 - q) * (1.0 - q) * 0.9;
            sparks.push_back({b.cx + d.x + d.vx * travel, b.cy + d.y + d.vy * travel, rgb, float(0.9 + 1.3 * q),
                                float(glow)});
        }
    }
}

bool GalagaMotion::spill(const Galaga& g, double t, std::vector<uint32_t>& out, SpillBox& box) const {
    box = {};
    if (!explosions || frames_ < 2 || frame_ != g.frame_count()) return false;
    auto blowing = [&](size_t i) { return blast_index(cur_.code[i], cur_.flips[i]) >= 0; };
    bool any = !bursts_.empty();
    for (size_t i = 0; i < 64 && !any; ++i) any = blowing(i);
    if (!any) return false;
    constexpr int k = kFactor, NH = Galaga::kNativeHeight * k;
    const Galaga::Placement p = placement(t);
    std::vector<Galaga::Placement::Spark> sparks;
    place_bursts(t, sparks);
    // As render_scaled draws them, in the upright picture: its x is the
    // native picture's y, from the other side.
    return draw_spilt(Galaga::kScreenWidth * k, Galaga::kScreenHeight * k, k, out, box, [&](SpillCanvas& to) {
        auto dot = [&](int x, int y, uint32_t rgb) { to.block(NH - y - k, x, k, rgb); };
        for (size_t i = 0; i < 64; ++i) {
            if (!blowing(i)) continue;
            const bool morph = p.morph[i] != nullptr;
            const int size = morph || (cur_.flips[i] & 0x0C) ? 32 : 16;
            // One whose middle is out of the picture is only parked there.
            const double cx = p.x[i] + size / 2.0, cy = p.y[i] + size / 2.0;
            if (cx < 0.0 || cy < 0.0 || cx > Galaga::kNativeWidth || cy > Galaga::kNativeHeight) continue;
            const int sx = int(std::lround(p.x[i] * k)), sy = int(std::lround(p.y[i] * k));
            uint32_t rgb = 0;
            if (morph) {
                const double a = p.morph_t[i];
                for (const Galaga::MorphPixel& m : *p.morph[i])
                    if (a < 0.5 ? g.pen_rgb(p.morph_colour[i], m.pen_from, rgb) : g.pen_rgb(cur_.colour[i], m.pen_to, rgb))
                        dot(sx + int(std::lround((m.fx + (m.tx - m.fx) * a) * k)), sy + int(std::lround((m.fy + (m.ty - m.fy) * a) * k)), rgb);
                continue;
            }
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                    if (g.pen_rgb(cur_.colour[i], g.drawn_pen(cur_.code[i], cur_.flips[i], x, y), rgb)) dot(sx + x * k, sy + y * k, rgb);
        }
        for (const Galaga::Placement::Spark& s : sparks) {
            if (s.radius > 0.0f)
                to.light(float(NH - s.y * k), float(s.x * k), s.radius * float(k), float(s.rgb >> 16 & 255), float(s.rgb >> 8 & 255),
                         float(s.rgb & 255), s.alpha);
            else
                dot(int(std::lround(s.x * k)), int(std::lround(s.y * k)), s.rgb);
        }
    });
}

void GalagaMotion::compose(const Galaga& g, double t, std::vector<uint32_t>& out, bool exact) const {
    out.resize(size_t(Galaga::kScreenWidth) * Galaga::kScreenHeight * size_t(kFactor) * size_t(kFactor));
    const bool current = frames_ > 0 && frame_ == g.frame_count();
    double shift = 0.0;
    Galaga::Placement p = current ? placement(t, &shift) : g.placement();
    if (exact) p = g.placement();
    g.render_scaled(out.data(), kFactor, p, shift);
}

} // namespace ae
