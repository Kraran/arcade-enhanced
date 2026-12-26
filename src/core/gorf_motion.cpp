#include "core/gorf_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <cstdlib>
#include <numbers>

namespace ae {

namespace {

constexpr int kW = Gorf::kScreenWidth, kH = Gorf::kScreenHeight;
// The bitmap's place on the screen, upright, inclusive.
constexpr int kLeft = Gorf::kUprightX, kRight = kLeft + Gorf::kBitmapRows - 1;
constexpr int kBottom = Gorf::kUprightY, kTop = kBottom - Gorf::kBitmapPixels + 1;
constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte

using Picture = Gorf::Picture;

bool blast(Picture p) { return p == Picture::EnemyBlast || p == Picture::ShipBlast; }

// The aliens of missions 1 and 3 going one step: old and new picture together,
// made in the work RAM.
bool alien_step(uint16_t source) { return source >= 0xDD00 && source < 0xDF00 && source != Gorf::kFlagshipPicture; }

} // namespace

int GorfMotion::factor(int level) { return level > 0 ? smooth_factor(level) : kFactor; }

void GorfMotion::reset() {
    things_.clear();
    lost_.clear();
    aliens_.clear();
    sweeps_.clear();
    beams_.clear();
    sky_start_.reset();
    behind_ = was_behind_ = 0.0;
    rate_ = 1.0;
    waited_ = 0;
    tick_ = true;
    valid_ = false;
    back_frame_ = ~uint64_t(0);
}

void GorfMotion::cut(const Gorf& g, const Gorf::Blit& b, Drawing& d) const {
    d.left = b.left;
    d.top = b.top;
    d.w = b.right - b.left + 1;
    d.h = b.bottom - b.top + 1;
    d.v.assign(size_t(d.w) * size_t(d.h), 0);
    for (uint32_t k = b.first; k < b.first + b.count; ++k) {
        const Gorf::BlitByte& byte = g.blit_bytes()[k];
        const int x = byte.offset / 80 + kLeft - d.left, y = kBottom - byte.offset % 80 * 4 - d.top;
        for (int i = 0; i < 4; ++i)
            if (const int v = byte.value >> (6 - 2 * i) & 3) d.v[size_t(y - i) * size_t(d.w) + size_t(x)] ^= uint8_t(v);
    }
}

void GorfMotion::update(const Gorf& g) {
    const uint64_t f = g.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // not the next frame: a state, a rewind
    frame_ = f;
    valid_ = true;
    poses_.prepare(g);
    for (Thing& th : things_)
        if (th.gone) lost_.push_back(std::move(th)); // drawn again first thing in this frame
    std::erase_if(things_, [](const Thing& th) { return th.gone; });
    for (Thing& th : things_) th.fresh = false;

    // The sky: from the frame it sets off, or, in a state loaded meanwhile,
    // from where the game has it.
    const std::optional<int> sky = g.falling_sky();
    if (!sky) sky_start_.reset();
    else if (!sky_start_) {
        sky_speed_ = g.quick && !g.cabinet_clock ? kQuickSkySpeed : kSkySpeed;
        sky_start_ = double(f) - std::max(0, *sky) / sky_speed_;
    }

    std::vector<Drawing> steps;
    int last = -1; // what the frame's last copy rubbed out
    Drawing d;
    for (const Gorf::Blit& b : g.blits()) {
        last = -1;
        const Picture kind = Gorf::picture_of(b.source);
        if (kind == Picture::Other) continue; // texts: they stay in place
        cut(g, b, d);
        if (alien_step(b.source)) {
            // Drawn alone when the formation came, or back from a dive: from
            // now on it is part of the bitmap.
            std::erase_if(things_, [&](const Thing& th) {
                return th.kind == Picture::Diver && th.now.left >= d.left && th.now.top >= d.top && th.now.left + th.now.w <= d.left + d.w &&
                       th.now.top + th.now.h <= d.top + d.h;
            });
            steps.push_back(d);
            continue;
        }
        const auto same = std::find_if(things_.begin(), things_.end(), [&](const Thing& th) { return th.source == b.source && th.now == d; });
        if (same != things_.end()) {
            last = same->id;
            lost_.push_back(std::move(*same));
            things_.erase(same);
            continue;
        }
        // Rubs out something never seen drawn (a state just loaded, an alien
        // leaving its formation).
        int found = 0;
        for (uint32_t k = b.first; k < b.first + b.count; ++k) {
            const Gorf::BlitByte& byte = g.blit_bytes()[k];
            for (int i = 0; i < 8; i += 2) {
                const int v = byte.value >> i & 3;
                found += v && v == (byte.old >> i & 3);
            }
        }
        if (found * 10 >= b.pixels * 7) continue;
        // The next picture of what was just rubbed out near there?
        size_t best = lost_.size();
        float closest = kMaxLink;
        for (size_t k = lost_.size(); k-- > 0;) {
            const Thing& th = lost_[k];
            if (th.kind != kind || (kind == Picture::Built && th.source != b.source)) continue;
            const float distance = std::hypot(b.x() - (float(th.now.left) + float(th.now.w) / 2.0f), b.y() - (float(th.now.top) + float(th.now.h) / 2.0f));
            if (distance >= closest) continue;
            closest = distance;
            best = k;
        }
        Thing th;
        const bool known = best < lost_.size();
        if (known) {
            th = std::move(lost_[best]);
            lost_.erase(lost_.begin() + std::ptrdiff_t(best));
        } else {
            th.id = next_id_++;
            th.x.start(b.left + b.right + 1);
            th.y.start(b.top + b.bottom + 1);
        }
        th.source = b.source;
        th.kind = kind;
        th.gone = false;
        th.now = std::move(d);
        pose(th, known);
        things_.push_back(std::move(th));
    }
    // Rubbed out as the frame ended: it comes back in the next one.
    for (Thing& th : lost_)
        if (th.id == last) {
            th.gone = true;
            things_.push_back(std::move(th));
        }
    lost_.clear();

    // The bitmap without them.
    under_.assign(size_t(kW) * size_t(kH), 0);
    const auto& video = g.bitmap();
    for (int row = 0; row < Gorf::kBitmapRows; ++row)
        for (int x = 0; x < Gorf::kBitmapPixels; ++x)
            under(kLeft + row, kBottom - x) = video[size_t(row * 80 + x / 4)] >> (6 - 2 * (x & 3)) & 3;
    auto toggle = [&](const Drawing& p) {
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) under(p.left + x, p.top + y) ^= p.v[size_t(y * p.w + x)];
    };
    for (const Thing& th : things_)
        if (!th.gone) toggle(th.now);
    // Wiped with the whole screen: taking it off has left its own drawing.
    std::erase_if(things_, [&](const Thing& th) {
        if (th.gone) return false;
        int lit = 0, left = 0;
        for (int y = 0; y < th.now.h; ++y)
            for (int x = 0; x < th.now.w; ++x)
                if (const int v = th.now.v[size_t(y * th.now.w + x)]) {
                    ++lit;
                    left += under(th.now.left + x, th.now.top + y) == v;
                }
        if (left * 10 < lit * 7) return false;
        toggle(th.now);
        return true;
    });
    sweep(g);
    run_clock(g.clock_waits(), g.clock_moved());
    for (Thing& th : things_) {
        const int dx = 2 * th.now.left + th.now.w - th.x.at[0], dy = 2 * th.now.top + th.now.h - th.y.at[0];
        const bool joined = std::max(std::abs(dx), std::abs(dy)) <= 2 * kMaxStep;
        if (tick_) {
            th.x.move(dx, joined);
            th.y.move(dy, joined);
        } else {
            th.x.amend(dx, joined);
            th.y.amend(dy, joined);
        }
    }

    std::erase_if(aliens_, [&](const Alien& a) { return double(f - a.stepped) > 2.0 * kLongestStep; });
    for (const Drawing& change : steps) step(change);
    // Hit, or off to dive.
    std::erase_if(aliens_, [&](const Alien& a) {
        int lit = 0, there = 0;
        for (int y = 0; y < a.now.h; ++y)
            for (int x = 0; x < a.now.w; ++x)
                if (const int v = a.now.v[size_t(y * a.now.w + x)]) {
                    ++lit;
                    there += under(a.now.left + x, a.now.top + y) == v;
                }
        return there * 10 < lit * 8;
    });
}

void GorfMotion::run_clock(bool waits, bool moved) {
    waited_ = moved ? 0 : waited_ + 1;
    tick_ = waited_ == 0 || waited_ > kLongestWait;
    was_behind_ = behind_ + tick_;
    rate_ += (double(tick_) - rate_) / kRateFrames;
    const double step = rate_ + kCatchUp * (was_behind_ - rate_ - (waits ? kBehind : 0.0));
    behind_ = std::clamp(was_behind_ - step, 0.0, 3.0);
}

double GorfMotion::age(double t) const {
    return behind_ + (was_behind_ - behind_) * std::clamp(double(frame_) - t, 0.0, 1.0);
}

void GorfMotion::sweep(const Gorf& g) {
    const double now = double(frame_) - 1.0;
    const std::vector<Gorf::Dot>& dots = g.dots();
    std::vector<Sweep> fresh;
    std::erase_if(beams_, [&](const Beam& b) { return b.end <= now; });
    for (size_t i = 0; i < dots.size();) {
        const Gorf::Dot& d = dots[i];
        size_t end = i + 1;
        double start = now, length = d.kind == Gorf::Dot::Ray ? kRayStep : kFieldFade;
        if (d.kind == Gorf::Dot::Laser) { // all of its step, one pixel after the other
            while (end < dots.size() && dots[end].kind == d.kind && dots[end].x == d.x) ++end;
            auto beam = std::find_if(beams_.begin(), beams_.end(), [&](const Beam& b) { return b.x == d.x && b.way == d.vy; });
            if (beam == beams_.end()) beam = beams_.insert(beams_.end(), Beam{d.x, d.vy, now});
            start = std::min(beam->end, now + kBeamStep - 1.0);
            beam->end = now + kBeamStep;
            length = (beam->end - start) / double(end - i);
        }
        for (; i < end; ++i, start += length) fresh.push_back({dots[i], under(dots[i].x, dots[i].y), start, length});
    }
    // Turned over twice in the frame: both changes together.
    std::stable_sort(fresh.begin(), fresh.end(), [](const Sweep& a, const Sweep& b) {
        return a.dot.y != b.dot.y ? a.dot.y < b.dot.y : a.dot.x < b.dot.x;
    });
    std::vector<uint8_t> turned(size_t(kW) * size_t(kH), 0);
    size_t kept = 0;
    for (size_t i = 0; i < fresh.size();) {
        Sweep s = fresh[i];
        for (++i; i < fresh.size() && fresh[i].dot.x == s.dot.x && fresh[i].dot.y == s.dot.y; ++i) {
            const uint8_t delta = uint8_t(s.dot.delta ^ fresh[i].dot.delta);
            s = fresh[i];
            s.dot.delta = delta;
        }
        turned[size_t(s.dot.y) * kW + size_t(s.dot.x)] = 1;
        if (s.dot.delta) fresh[kept++] = s;
    }
    fresh.resize(kept);
    // Done, turned over again, or wiped meanwhile.
    std::erase_if(sweeps_, [&](const Sweep& s) {
        return s.start + s.length <= now || turned[size_t(s.dot.y) * kW + size_t(s.dot.x)] || under(s.dot.x, s.dot.y) != s.to;
    });
    sweeps_.insert(sweeps_.end(), fresh.begin(), fresh.end());
}

// What its new drawing is, and how it gets there from the last one.
void GorfMotion::pose(Thing& th, bool known) {
    const double now = double(frame_) - 1.0;
    if (th.source == Gorf::kFlagshipPicture) {
        const bool right = GorfPoses::faces_right(th.now.w, th.now.h, th.now.v);
        if (known && right != th.right) {
            th.turn_from = angle(th, now);
            th.turn_start = now;
        }
        th.right = right;
        return;
    }
    const GorfPoses::Node node = poses_.find(th.source, th.now.w, th.now.h, th.now.v);
    if (known && node == th.drawn) return;
    poses_.follow(th.track, node, now);
    th.drawn = node;
}

double GorfMotion::angle(const Thing& th, double t) {
    const double to = th.right ? 0.0 : std::numbers::pi;
    const double u = std::clamp((t - th.turn_start) / GorfPoses::kTurnFrames, 0.0, 1.0);
    return th.turn_start < 0.0 ? to : th.turn_from + (to - th.turn_from) * u * u * (3.0 - 2.0 * u);
}

// An alien of a formation, one step on: `change` holds its old and new
// pictures together, the bitmap the new one.
void GorfMotion::step(const Drawing& change) {
    struct Box {
        int left = kW, top = kH, right = -1, bottom = -1, lit = 0;
        void add(int x, int y) {
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
            ++lit;
        }
    } was, is;
    const Drawing& c = change;
    auto now_at = [&](int x, int y) { return under(c.left + x, c.top + y); };
    auto then_at = [&](int x, int y) { return uint8_t(now_at(x, y) ^ c.v[size_t(y * c.w + x)]); };
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
            if (now_at(x, y)) is.add(x, y);
            if (then_at(x, y)) was.add(x, y);
        }
    if (is.lit < 12 || was.lit < 12) return; // it appears, or goes
    // How far: the steps the game makes, and which one fits its old picture best.
    static constexpr int kSteps[4][2] = {{2, 0}, {-2, 0}, {2, 16}, {-2, 16}};
    int dx = 0, dy = 0, fit = 0;
    for (const auto& [u, v] : kSteps) {
        int n = 0;
        for (int y = std::max(is.top, v); y <= is.bottom; ++y)
            for (int x = std::max(is.left, u); x <= std::min(is.right, c.w - 1 + u); ++x) {
                const uint8_t p = now_at(x, y);
                n += p && p == then_at(x - u, y - v);
            }
        if (n > fit) {
            fit = n;
            dx = u;
            dy = v;
        }
    }
    if (fit * 10 < std::min(is.lit, was.lit) * 6) return; // something else in the way
    Alien a;
    // Its drawing alone, without what the change took of its neighbours.
    int left = 0, top = 0;
    if (const GorfPoses::Node n = poses_.walker(now_at, left, top, is.left, is.top, is.right, is.bottom); n.source) {
        a.drawing = n.source;
        const PosePicture& p = *poses_.picture(n.source);
        is.left = left;
        is.top = top;
        is.right = left + p.w - 1;
        is.bottom = top + p.h - 1;
    }
    a.now.left = c.left + is.left;
    a.now.top = c.top + is.top;
    a.now.w = is.right - is.left + 1;
    a.now.h = is.bottom - is.top + 1;
    for (int y = is.top; y <= is.bottom; ++y)
        for (int x = is.left; x <= is.right; ++x)
            a.now.v.push_back(a.drawing && !poses_.picture(a.drawing)->at(x - is.left, y - is.top) ? uint8_t(0) : now_at(x, y));
    a.stepped = frame_;
    a.length = kFirstStep;
    a.from_x = -dx;
    a.from_y = -dy;
    // Its last step tells how long this one lasts, and where it is shown.
    for (size_t k = 0; k < aliens_.size(); ++k) {
        const Alien& b = aliens_[k];
        if (std::abs((2 * b.now.left + b.now.w) - (2 * (a.now.left - dx) + a.now.w)) > 6 ||
            std::abs((2 * b.now.top + b.now.h) - (2 * (a.now.top - dy) + a.now.h)) > 6)
            continue;
        a.length = std::clamp(double(frame_ - b.stepped), 1.0, kLongestStep);
        const Place rest = offset(b, double(frame_));
        a.from_x += rest.x;
        a.from_y += rest.y;
        aliens_.erase(aliens_.begin() + std::ptrdiff_t(k));
        break;
    }
    if (dy) a.length = std::min(a.length, kDropFrames); // down a row
    aliens_.push_back(std::move(a));
}

GorfMotion::Place GorfMotion::offset(const Alien& a, double t) const {
    // One frame late, as everything.
    const double left = std::clamp(1.0 - (t + 1.0 - double(a.stepped)) / a.length, 0.0, 1.0);
    return {a.from_x * left, a.from_y * left};
}

GorfMotion::Place GorfMotion::place(const Thing& th, double t) const {
    if (!glide) return {th.x.at[0] / 2.0, th.y.at[0] / 2.0};
    const double behind = age(t);
    return {th.x.mean(behind) / 2.0, th.y.mean(behind) / 2.0};
}

std::optional<double> GorfMotion::sky_edge(double t) const {
    if (!glide || !sky_start_) return std::nullopt;
    return std::clamp((t - *sky_start_) * sky_speed_, 0.0, double(kH));
}

void GorfMotion::compose(const Gorf& g, double t, int level, std::vector<uint32_t>& out) {
    if (!valid_ || frame_ != g.frame_count()) { // never seen, a state just loaded: the game's own picture
        reset();
        update(g);
    }
    const int f = factor(level), ow = kW * f, oh = kH * f;
    t = std::clamp(t, double(frame_) - 1.0, double(frame_));
    auto moving = [&](const Alien& a) { return glide && double(frame_ - a.stepped) < a.length; };
    auto on_bitmap = [&](int x, int y) { return x >= kLeft && x <= kRight && y >= kTop && y <= kBottom && g.shows_bitmap(x); };

    if (back_frame_ != frame_ || back_level_ != level || back_glide_ != glide) {
        still_ = under_;
        for (const Alien& a : aliens_)
            if (moving(a))
                for (int y = 0; y < a.now.h; ++y)
                    for (int x = 0; x < a.now.w; ++x) still_[size_t(a.now.top + y) * kW + size_t(a.now.left + x)] ^= a.now.v[size_t(y * a.now.w + x)];
        small_.resize(size_t(kW) * size_t(kH));
        g.render_rgb(small_.data());
        for (int y = kTop; y <= kBottom; ++y)
            for (int x = kLeft; x <= kRight; ++x)
                if (g.shows_bitmap(x)) small_[size_t(y) * kW + size_t(x)] = g.shade(x, y, still_[size_t(y) * kW + size_t(x)]);
        if (level > 0) {
            smooth(small_.data(), kW, kH, level, back_);
        } else {
            back_.resize(size_t(ow) * size_t(oh));
            for (int y = 0; y < kH; ++y) {
                uint32_t* row = &back_[size_t(y * f) * size_t(ow)];
                for (int x = 0; x < kW; ++x) std::fill_n(row + x * f, f, small_[size_t(y) * kW + size_t(x)]);
                for (int k = 1; k < f; ++k) std::copy_n(row, ow, row + k * ow);
            }
        }
        back_frame_ = frame_;
        back_level_ = level;
        back_glide_ = glide;
    }
    out = back_;

    struct Shown {
        const Drawing* d;
        const uint8_t* v;
        int w, h, unit; // the values' own size, how many fine pixels each takes
        int x0, y0;     // on the fine grid
    };
    std::vector<Shown> shown;
    auto show = [&](const Drawing& d, double dx, double dy) {
        shown.push_back({&d, d.v.data(), d.w, d.h, f, int(std::lround((d.left + dx) * f)), int(std::lround((d.top + dy) * f))});
    };
    // The in-between pictures, their middle at x, y.
    std::deque<GorfPoses::Cel> turned;
    posed_ = 0;
    const bool posing = poses && glide && level == 0;
    auto show_cel = [&](const GorfPoses::Cel& c, double x, double y) {
        shown.push_back({nullptr, c.v.data(), c.w, c.h, 1, int(std::lround(x * f - c.x)), int(std::lround(y * f - c.y))});
        ++posed_;
    };
    for (const Alien& a : aliens_)
        if (moving(a)) {
            const Place o = offset(a, t);
            const uint16_t before = posing ? GorfPoses::other_step(a.drawing) : uint16_t(0);
            const double u = std::clamp((t + 1.0 - double(a.stepped)) / a.length, 0.0, 1.0);
            if (const GorfPoses::Cel* c = before ? poses_.draw({before, false}, {a.drawing, false}, u, f) : nullptr)
                show_cel(*c, a.now.left + a.now.w / 2.0 + o.x, a.now.top + a.now.h / 2.0 + o.y);
            else show(a.now, o.x, o.y);
        }
    for (const Thing& th : things_) {
        if ((th.gone && !glide) || (hide_blasts && blast(th.kind))) continue;
        const Place p = place(th, t);
        if (posing && th.source == Gorf::kFlagshipPicture) {
            if (t < th.turn_start + GorfPoses::kTurnFrames) {
                GorfPoses::turn(th.now.w, th.now.h, th.now.v, angle(th, t), f, turned.emplace_back());
                show_cel(turned.back(), p.x, p.y);
                continue;
            }
        } else if (const GorfPoses::Cel* c = posing ? poses_.draw(th.track, t, f) : nullptr) {
            show_cel(*c, p.x, p.y);
            continue;
        }
        show(th.now, p.x - (th.now.left + th.now.w / 2.0), p.y - (th.now.top + th.now.h / 2.0));
    }

    // The CPU's pixels not turned over yet: what is there, taken back.
    std::deque<std::array<uint8_t, kFactor * kFactor>> cells;
    if (glide && level == 0)
        for (const Sweep& s : sweeps_) {
            const double u = s.done(t);
            if (s.dot.kind == Gorf::Dot::Field || u >= 1.0) continue;
            const double wide = std::max(1e-6, std::abs(double(s.dot.vx)) + std::abs(double(s.dot.vy)));
            auto& cell = cells.emplace_back();
            for (int k = 0; k < kFactor * kFactor; ++k) {
                const double x = (k % kFactor + 0.5) / kFactor - 0.5, y = (k / kFactor + 0.5) / kFactor - 0.5;
                cell[size_t(k)] = (x * s.dot.vx + y * s.dot.vy) / wide + 0.5 < u ? uint8_t(0) : s.dot.delta;
            }
            shown.push_back({nullptr, cell.data(), kFactor, kFactor, 1, s.dot.x * f, s.dot.y * f});
        }

    // The sky's edge at its own place: above it black, below it the sky (the
    // colours in front of it are neither).
    auto move_sky = [&] {
        const std::optional<double> edge = sky_edge(t);
        if (!edge) return;
        const uint32_t sky = g.sky_colour();
        const auto at = out.begin() + std::ptrdiff_t(std::lround(*edge * f)) * ow;
        std::replace(out.begin(), at, sky, 0u);
        std::replace(at, out.end(), 0u, sky);
    };

    if (level > 0) { // each one smoothed on its own
        for (const Shown& s : shown) {
            const Drawing& d = *s.d;
            patch_.assign(size_t(d.w) * size_t(d.h), kClear);
            for (int y = 0; y < d.h; ++y)
                for (int x = 0; x < d.w; ++x)
                    if (const int v = d.v[size_t(y * d.w + x)]; v && on_bitmap(d.left + x, d.top + y))
                        patch_[size_t(y * d.w + x)] = g.shade(d.left + x, d.top + y, v);
            smooth(patch_.data(), d.w, d.h, level, big_);
            for (int y = std::max(0, -s.y0); y < d.h * f && s.y0 + y < oh; ++y)
                for (int x = std::max(0, -s.x0); x < d.w * f && s.x0 + x < ow; ++x)
                    if (const uint32_t c = big_[size_t(y) * size_t(d.w * f) + size_t(x)]; c != kClear)
                        out[size_t(s.y0 + y) * size_t(ow) + size_t(s.x0 + x)] = c;
        }
        move_sky();
        return;
    }

    // The values on the fine grid, by exclusive or as on the board, then their colours.
    fine_.assign(size_t(ow) * size_t(oh), 0);
    for (const Shown& s : shown)
        for (int y = std::max(0, -s.y0); y < s.h * s.unit && s.y0 + y < oh; ++y)
            for (int x = std::max(0, -s.x0); x < s.w * s.unit && s.x0 + x < ow; ++x)
                fine_[size_t(s.y0 + y) * size_t(ow) + size_t(s.x0 + x)] ^= s.v[size_t(y / s.unit) * size_t(s.w) + size_t(x / s.unit)];
    for (const Shown& s : shown) {
        const int x1 = (s.x0 + s.w * s.unit - 1) / f, y1 = (s.y0 + s.h * s.unit - 1) / f;
        for (int y = std::max(0, s.y0 / f); y <= std::min(kH - 1, y1); ++y)
            for (int x = std::max(0, s.x0 / f); x <= std::min(kW - 1, x1); ++x) {
                if (!on_bitmap(x, y)) continue;
                const uint8_t base = still_[size_t(y) * kW + size_t(x)];
                uint32_t colours[4];
                bool known[4] = {};
                for (int r = 0; r < f; ++r)
                    for (int c = 0; c < f; ++c) {
                        const size_t at = size_t(y * f + r) * size_t(ow) + size_t(x * f + c);
                        if (!fine_[at]) continue;
                        const int v = base ^ fine_[at];
                        if (!known[v]) colours[v] = g.shade(x, y, v);
                        known[v] = true;
                        out[at] = colours[v];
                    }
            }
    }
    // The force field, between its two colours.
    if (glide)
        for (const Sweep& s : sweeps_) {
            const double u = s.done(t);
            if (s.dot.kind != Gorf::Dot::Field || u >= 1.0 || !on_bitmap(s.dot.x, s.dot.y)) continue;
            const uint32_t from = g.shade(s.dot.x, s.dot.y, s.to ^ s.dot.delta), to = g.shade(s.dot.x, s.dot.y, s.to);
            uint32_t mixed = 0;
            for (int shift = 0; shift < 24; shift += 8) {
                const double a = double(from >> shift & 0xFF), b = double(to >> shift & 0xFF);
                mixed |= uint32_t(std::lround(a + (b - a) * u)) << shift;
            }
            for (int r = 0; r < f; ++r)
                for (int c = 0; c < f; ++c) {
                    const size_t at = size_t(s.dot.y * f + r) * size_t(ow) + size_t(s.dot.x * f + c);
                    if (!fine_[at]) out[at] = mixed;
                }
        }
    move_sky();
}

} // namespace ae
