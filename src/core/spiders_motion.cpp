#include "core/spiders_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace ae {

namespace {

constexpr int kW = Spiders::kScreenWidth, kH = Spiders::kScreenHeight;
constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte

SpidersMotion::Drawing cut(const Spiders& s, const Spiders::Copy& c) {
    const auto first = s.copy_bytes().begin() + std::ptrdiff_t(c.first), last = first + std::ptrdiff_t(c.count);
    int x0 = kW, y0 = kH, x1 = -1, y1 = -1;
    auto each = [&](auto&& f) {
        for (auto b = first; b != last; ++b)
            for (int i = 0; i < 8; ++i)
                if (b->value >> i & 1) f(Spiders::across(b->at), Spiders::down(b->at) - i, b->planes);
    };
    each([&](int x, int y, uint8_t) {
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        y0 = std::min(y0, y);
        y1 = std::max(y1, y);
    });
    SpidersMotion::Drawing d{x0, y0, x1 - x0 + 1, y1 - y0 + 1, {}};
    d.v.assign(size_t(d.w) * size_t(d.h), 0);
    each([&](int x, int y, uint8_t planes) { d.v[size_t(y - y0) * size_t(d.w) + size_t(x - x0)] ^= planes; });
    return d;
}

} // namespace

int SpidersMotion::factor(int level) { return level > 0 ? smooth_factor(level) : kFactor; }

void SpidersMotion::reset() {
    things_.clear();
    lost_.clear();
    behind_ = was_behind_ = 0.0;
    rate_ = 1.0;
    waited_ = 0;
    tick_ = true;
    valid_ = false;
    back_frame_ = ~uint64_t(0);
}

void SpidersMotion::toggle(const Drawing& d) {
    for (int y = 0; y < d.h; ++y)
        for (int x = 0; x < d.w; ++x) under_[size_t(d.top + y) * kW + size_t(d.left + x)] ^= d.v[size_t(y * d.w + x)];
}

void SpidersMotion::update(const Spiders& s) {
    const uint64_t f = s.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // not the next frame: a state, a rewind
    frame_ = f;
    valid_ = true;
    for (Thing& th : things_)
        if (th.late) th.gone = th.late = false; // drawn since
        else if (th.gone) lost_.push_back(std::move(th)); // drawn again first thing in this frame
    std::erase_if(things_, [](const Thing& th) { return th.gone; });

    bool open = false; // the frame's last copy rubs something out
    for (const Spiders::Copy& c : s.copies()) {
        open = false;
        Drawing d = cut(s, c);
        const auto same = std::find_if(things_.begin(), things_.end(), [&](const Thing& th) { return th.owner == c.owner && th.now == d; });
        if (same != things_.end()) {
            lost_.push_back(std::move(*same));
            things_.erase(same);
            open = !Spiders::blast(c.thing);
            continue;
        }
        if (c.rubs_out) continue; // never seen drawn (a state just loaded)
        const int x = c.x >= 0 ? 2 * c.x + 1 : 2 * d.left + d.w;
        int y = c.y >= 0 ? 2 * c.y + 1 : 2 * d.top + d.h;
        // On its nest, a spider's place is told five lines higher than as it flies.
        if (c.thing == Spiders::Thing::Diver && 2 * d.top - y >= -13) y += 10;
        // The next picture of what was just rubbed out near there?
        const auto before = std::find_if(lost_.begin(), lost_.end(), [&](const Thing& th) {
            return !Spiders::blast(c.thing) && th.owner == c.owner && th.kind == c.thing && std::max(std::abs(x - th.at_x), std::abs(y - th.at_y)) <= 2 * kMaxStep;
        });
        Thing th;
        if (before != lost_.end()) {
            th = std::move(*before);
            lost_.erase(before);
        } else {
            th.kind = c.thing;
            th.owner = c.owner;
            th.x.start(x);
            th.y.start(y);
            th.born = f;
        }
        th.gone = false;
        // A spider flying down is drawn one line too low once in four: it
        // would stop, then jump.
        th.nudge = c.thing == Spiders::Thing::Diver && 2 * d.top - y == -21 ? -1 : 0;
        th.now = std::move(d);
        th.at_x = x;
        th.at_y = y;
        th.drawn = f;
        things_.push_back(std::move(th));
    }
    if (open && !lost_.empty()) {
        lost_.back().gone = true;
        things_.push_back(std::move(lost_.back()));
    }
    lost_.clear();
    std::erase_if(things_, [&](const Thing& th) { return th.kind == Spiders::Thing::Hatchling && f - th.drawn > kSettled; });

    // The bitmap without them.
    under_ = s.picture();
    for (const Thing& th : things_)
        if (!th.gone) toggle(th.now);
    // Wiped with the whole screen: taking it off has left its own drawing.
    std::erase_if(things_, [&](Thing& th) {
        if (th.gone) return false;
        int lit = 0, left = 0;
        for (int y = 0; y < th.now.h; ++y)
            for (int x = 0; x < th.now.w; ++x)
                if (const int v = th.now.v[size_t(y * th.now.w + x)]) {
                    ++lit;
                    left += under_[size_t(th.now.top + y) * kW + size_t(th.now.left + x)] == v;
                }
        if (left * 10 < lit * 7) return false;
        toggle(th.now);
        th.gone = th.late = th.drawn == f;
        return !th.late;
    });
    run_clock(s.went_round());
    for (Thing& th : things_) {
        const int dx = th.at_x - th.x.at[0], dy = th.at_y - th.y.at[0];
        if (tick_) {
            th.x.move(dx, true);
            th.y.move(dy, true);
        } else {
            th.x.amend(dx, true);
            th.y.amend(dy, true);
        }
        th.fresh = th.born == f;
    }
}

void SpidersMotion::run_clock(bool moved) {
    waited_ = moved ? 0 : waited_ + 1;
    tick_ = waited_ == 0 || waited_ > kLongestWait;
    was_behind_ = behind_ + tick_;
    rate_ += (double(tick_) - rate_) / kRateFrames;
    const double step = rate_ + kCatchUp * (was_behind_ - rate_ - kBehind);
    behind_ = std::clamp(was_behind_ - step, 0.0, 3.0);
}

SpidersMotion::Place SpidersMotion::place(const Thing& th, double t) const {
    const double x = th.now.left + th.now.w / 2.0, y = th.now.top + th.now.h / 2.0;
    if (!glide) return {x, y};
    const double age = behind_ + (was_behind_ - behind_) * std::clamp(double(frame_) - t, 0.0, 1.0);
    return {x + (th.x.mean(age) - th.at_x) / 2.0, y + th.nudge + (th.y.mean(age) - th.at_y) / 2.0};
}

void SpidersMotion::compose(const Spiders& s, double t, int level, std::vector<uint32_t>& out) {
    if (!valid_ || frame_ != s.frame_count()) { // never seen, a state just loaded: the game's own picture
        reset();
        update(s);
    }
    const int f = factor(level), ow = kW * f, oh = kH * f;
    if (back_frame_ != frame_ || back_level_ != level) {
        small_.resize(under_.size());
        std::transform(under_.begin(), under_.end(), small_.begin(), Spiders::shade);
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
    }
    out = back_;
    if (level == 0) fine_.assign(size_t(ow) * size_t(oh), 0);
    for (const Thing& th : things_) {
        if ((th.gone && !glide) || (hide_blasts && Spiders::blast(th.kind))) continue;
        const Drawing& d = th.now;
        const Place p = place(th, t);
        const int x0 = int(std::lround((p.x - d.w / 2.0) * f)), y0 = int(std::lround((p.y - d.h / 2.0) * f));
        const int left = std::max(0, -x0), right = std::min(d.w * f, ow - x0);
        const int top = std::max(0, -y0), bottom = std::min(d.h * f, oh - y0);
        if (level > 0) { // smoothed on its own
            patch_.resize(d.v.size());
            std::transform(d.v.begin(), d.v.end(), patch_.begin(), [](uint8_t v) { return v ? Spiders::shade(v) : kClear; });
            smooth(patch_.data(), d.w, d.h, level, big_);
            for (int y = top; y < bottom; ++y)
                for (int x = left; x < right; ++x)
                    if (const uint32_t c = big_[size_t(y) * size_t(d.w * f) + size_t(x)]; c != kClear)
                        out[size_t(y0 + y) * size_t(ow) + size_t(x0 + x)] = c;
            continue;
        }
        // By exclusive or, as on the board.
        for (int y = top; y < bottom; ++y) {
            const uint8_t* v = &d.v[size_t(y / f) * size_t(d.w)];
            const size_t row = size_t(y0 + y) * size_t(ow) + size_t(x0);
            const uint8_t* base = &under_[size_t((y0 + y) / f) * kW];
            for (int x = left; x < right; ++x)
                if (v[x / f]) {
                    uint8_t& sum = fine_[row + size_t(x)];
                    sum ^= v[x / f];
                    out[row + size_t(x)] = Spiders::shade(uint8_t(base[(x0 + x) / f] ^ sum));
                }
        }
    }
}

} // namespace ae
