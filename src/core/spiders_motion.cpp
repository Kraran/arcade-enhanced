#include "core/spiders_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace ae {

namespace {

constexpr int kW = Spiders::kScreenWidth, kH = Spiders::kScreenHeight;
constexpr int kSpiderWide = 9, kSpiderHigh = 10;
constexpr int kLongestChange = 8; // frames from one drawing to the next
constexpr int kBeat = 16;         // the same for the cocoons, held 16 to 20
constexpr int kGaugeLeft = 88, kGaugeRow = 31, kGaugeTop = 29, kGaugeBottom = 34; // its red part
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
    held_.clear();
    spiders_.clear();
    cocoons_.fill({});
    threads_.fill({});
    gauge_ = {};
    halves_ = {};
    wreck_.reset();
    giant_.reset();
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
        // What falls opens on its way, downwards from its top.
        if (c.thing == Spiders::Thing::Bomb) y = 2 * d.top + 15;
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
        // A spider flying down is drawn one line too low once in four: it
        // would stop, then jump.
        const int nudge = c.thing == Spiders::Thing::Diver && 2 * d.top - y == -21 ? -1 : 0;
        if (th.now.w && !th.now.looks_like(d)) change(th, d, x, y, nudge, f);
        th.gone = false;
        th.nudge = nudge;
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
    wreck_.update(s);
    giant_.update(s);
    read_web(s);
    read_bar(s);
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

int& SpidersMotion::held(const Drawing& d) {
    const auto at = std::find_if(held_.begin(), held_.end(), [&](const Held& h) { return h.d.looks_like(d); });
    if (at != held_.end()) return at->frames;
    if (held_.size() >= 64) held_.clear(); // cut in many ways at the picture's edges
    held_.push_back({d, 4});
    return held_.back().frames;
}

SpidersMotion::Drawing SpidersMotion::whole_of(const Thing& th, const Drawing& d) {
    if (th.kind != Spiders::Thing::Diver || d.w != kSpiderWide || d.h > kSpiderHigh) return {};
    if (d.h == kSpiderHigh) {
        if (spiders_.size() < 16 && std::none_of(spiders_.begin(), spiders_.end(), [&](const Drawing& w) { return w.looks_like(d); })) spiders_.push_back(d);
        return {};
    }
    auto begins = [&](const Drawing& w) { return std::equal(d.v.begin(), d.v.end(), w.v.begin()); };
    if (!th.whole.v.empty() && begins(th.whole)) return th.whole;
    if (th.whole.v.empty() && th.now.w == d.w && th.now.h == kSpiderHigh && begins(th.now)) return th.now;
    const auto at = std::find_if(spiders_.begin(), spiders_.end(), begins);
    return at == spiders_.end() ? Drawing{} : *at;
}

// The thing takes another drawing: its place there is x, y.
void SpidersMotion::change(Thing& th, const Drawing& d, int x, int y, int nudge, uint64_t f) {
    const Drawing was = th.whole.v.empty() ? th.now : th.whole;
    Drawing whole = whole_of(th, d);
    const Drawing& is = whole.v.empty() ? d : whole;
    if (is.looks_like(was)) { // only less of it to see
        th.whole = std::move(whole);
        return;
    }
    held(was) = int(std::min<uint64_t>(f - std::max(th.changed, th.born), kLongestChange));
    th.before_x = ((2 * th.now.left - th.at_x) - (2 * d.left - x)) / 2;
    th.before_y = ((2 * th.now.top - th.at_y) - (2 * d.top - y)) / 2 + th.nudge - nudge;
    th.before = was;
    th.changed = f;
    // An egg opens slowly; the rest takes the time until its next change.
    th.span = was.w < 5 ? kLongestChange : std::clamp(held(is), 2, 4);
    th.whole = std::move(whole);
}

int SpidersMotion::cocoons() const {
    return int(std::count_if(cocoons_.begin(), cocoons_.end(), [](const CocoonSeen& c) { return c.to != SpidersPoses::None; }));
}

// The cocoons beat, their threads grow by a pixel now and then, the gauge
// goes down: found on the bitmap, and taken off it.
void SpidersMotion::read_web(const Spiders& s) {
    bare_ = under_;
    if (!s.game_running() && !s.demo()) {
        cocoons_.fill({});
        threads_.fill({});
        gauge_ = {};
        return;
    }
    auto at = [&](int x, int y) -> uint8_t& { return bare_[size_t(y) * kW + size_t(x)]; };
    auto inside = [](int x, int y) { return x >= 0 && x < kW && y >= 0 && y < kH; };
    for (int n = 0; n < Spiders::kCocoons; ++n) {
        const Spiders::CocoonPlace p = s.cocoon(n);
        // The end of a thread first: a pixel, whose value the game has just set.
        for (int k = 0; k < Spiders::kThreads; ++k) {
            Step& e = threads_[size_t(n * Spiders::kThreads + k)];
            const auto [x, y] = p.ends[size_t(k)];
            if (x < 0 || !inside(x, y)) {
                e = {};
                continue;
            }
            if (x != e.x || y != e.y) {
                const bool grown = e.since && std::max(std::abs(x - e.x), std::abs(y - e.y)) <= 2;
                const int span = grown ? int(std::min<uint64_t>(frame_ - e.since, 8)) : 0;
                e = {x, y, e.x, e.y, frame_, span};
            }
        }
        CocoonSeen& c = cocoons_[size_t(n)];
        SpidersPoses::Cocoon is = SpidersPoses::None;
        if (p.there)
            for (const auto look : {SpidersPoses::Eye, SpidersPoses::Star, SpidersPoses::Round, SpidersPoses::Seed}) {
                int lit = 0, same = 0;
                for (int y = -3; y <= 3; ++y)
                    for (int x = -5; x <= 5; ++x)
                        if (const uint8_t v = SpidersPoses::cocoon(look, x, y); v && inside(p.x + x, p.y + y)) {
                            ++lit;
                            same += at(p.x + x, p.y + y) == v;
                        }
                // A thread may cross it.
                if (lit < 4 || same * 5 < lit * 4) continue;
                is = look;
                break;
            }
        if (c.x != p.x || c.y != p.y) c = {p.x, p.y};
        if (is == SpidersPoses::None) {
            c.from = c.to = is;
            continue;
        }
        if (is != c.to) {
            c.from = c.to;
            c.to = is;
            c.since = frame_;
        }
        for (int y = -3; y <= 3; ++y)
            for (int x = -5; x <= 5; ++x)
                if (inside(p.x + x, p.y + y)) at(p.x + x, p.y + y) ^= SpidersPoses::cocoon(is, x, y);
    }
    // The gauge: red from the left, then white.
    int red = kGaugeLeft;
    while (red < kW && at(red, kGaugeRow) == 1) ++red;
    if (at(kGaugeLeft - 1, kGaugeRow) != 7) {
        gauge_ = {};
    } else if (red != gauge_.x) {
        const bool less = gauge_.since && gauge_.x > red && gauge_.x - red <= 3;
        gauge_ = {red, 0, gauge_.x, 0, frame_, less ? int(std::clamp<uint64_t>(frame_ - gauge_.since, 2, 16)) : 0};
    }
}

// The bar grows by 14 pixels at once: it is shown gliding there. Its length is
// in the game's memory, written just after it is drawn; the bitmap alone
// tells when the last step closes the web.
void SpidersMotion::read_bar(const Spiders& s) {
    const Spiders::WebBar b = s.web_bar();
    if (b.left < 0) {
        halves_ = {};
        return;
    }
    // Are the columns from x0 to x1 (left out) all lit?
    auto lit = [&](int x0, int x1) {
        x0 = std::max(x0, 0);
        x1 = std::min(x1, kW);
        for (int x = x0; x < x1; ++x)
            if (!(under_[size_t(kBarTop + 2) * kW + size_t(x)] & 2)) return false;
        return x0 < x1;
    };
    std::array<int, 2> now = {b.left, b.right};
    const int gap = kW - b.left - b.right;
    if (gap > 0 && gap <= b.step) {
        if (lit(b.left, b.left + gap)) now[b.left_last ? 0 : 1] += gap;
    } else if (lit(b.left, b.left + b.step)) {
        now[0] += b.step;
    } else if (lit(kW - b.right - b.step, kW - b.right)) {
        now[1] += b.step;
    }
    for (size_t k = 0; k < 2; ++k) {
        Half& h = halves_[k];
        if (now[k] == h.to) continue;
        const bool step = h.to >= 0 && std::abs(now[k] - h.to) <= b.step; // else another player's, a new game
        h.from = step ? bar(k == 1, double(frame_ - 1)) : now[k];
        h.to = now[k];
        h.since = step ? frame_ : 0;
    }
}

double SpidersMotion::bar(bool right, double t) const {
    const Half& h = halves_[right];
    const double u = h.since ? std::clamp((t - double(h.since) + 1.0) / kBarSpan, 0.0, 1.0) : 1.0;
    return h.from + (h.to - h.from) * u * u * (3.0 - 2.0 * u);
}

// What the game has lit too early is taken off, by exclusive or so that what
// passes there is right; what it has rubbed out too early is put back.
void SpidersMotion::draw_bar(double t, const std::vector<uint8_t>& base, std::vector<uint32_t>& out) {
    constexpr int f = kFactor, ow = kW * f;
    for (const bool right : {false, true}) {
        const Half& h = halves_[right];
        if (h.to < 0) continue;
        const int shown = int(std::lround(bar(right, t) * f)), is = h.to * f;
        const bool early = is > shown;
        for (int i = std::min(shown, is); i < std::max(shown, is); ++i) {
            const int x = right ? ow - 1 - i : i;
            for (int y = kBarTop * f; y < (kBarBottom + 1) * f; ++y) {
                const uint8_t v = base[size_t(y / f) * kW + size_t(x / f)];
                if (((v & 2) != 0) != early) continue;
                const size_t at = size_t(y) * size_t(ow) + size_t(x);
                fine_[at] ^= 2;
                out[at] = Spiders::shade(uint8_t(v ^ fine_[at]));
            }
        }
    }
}

// A picture on the finer grid, by exclusive or, as on the board; its fine
// lines from `bottom` on are left out.
void SpidersMotion::lay(const SpidersPoses::Cel& c, int x, int y, int bottom, const std::vector<uint8_t>& base, std::vector<uint32_t>& out) {
    constexpr int f = kFactor, ow = kW * f, oh = kH * f;
    static_assert(f == SpidersPoses::kFine);
    x += c.x;
    y += c.y;
    const int left = std::max(0, -x), right = std::min(c.w, ow - x);
    for (int j = std::max(0, -y); j < std::min({c.h, oh - y, bottom - y}); ++j)
        for (int i = left; i < right; ++i)
            if (const uint8_t v = c.v[size_t(j) * size_t(c.w) + size_t(i)]) {
                const size_t at = size_t(y + j) * size_t(ow) + size_t(x + i);
                fine_[at] ^= v;
                out[at] = Spiders::shade(uint8_t(base[size_t((y + j) / f) * kW + size_t((x + i) / f)] ^ fine_[at]));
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
    if (poses && glide && giant_.showing()) {
        giant_.draw(double(frame_) - t, f, out);
        return;
    }
    const bool posing = poses && glide && level == 0, burning = posing && wreck_.burning();
    const std::vector<uint8_t>& base = burning ? wreck_.behind() : posing ? bare_ : under_;
    const int kind = burning ? 2 : posing;
    if (back_frame_ != frame_ || back_level_ != level || back_kind_ != kind) {
        small_.resize(base.size());
        std::transform(base.begin(), base.end(), small_.begin(), Spiders::shade);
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
        back_kind_ = kind;
    }
    out = back_;
    if (level == 0) fine_.assign(size_t(ow) * size_t(oh), 0);
    if (level == 0 && glide) draw_bar(t, base, out);
    if (burning) { // the game itself has stopped
        wreck_.draw(t, f, [&](int x, int y, uint8_t v) {
            if (x >= 0 && x < ow && y >= 0 && y < oh) out[size_t(y) * size_t(ow) + size_t(x)] = Spiders::shade(v);
        });
        return;
    }
    // How far a change that takes `span` frames has gone.
    auto gone = [&](uint64_t since, int span) { return span > 0 ? std::clamp((t - double(since) + 1.0) / span, 0.0, 1.0) : 1.0; };
    if (posing) {
        for (const CocoonSeen& c : cocoons_)
            if (c.to != SpidersPoses::None) lay(poses_.cocoon(c.from, c.to, gone(c.since, kBeat)), c.x * f, c.y * f, oh, base, out);
        for (const Step& e : threads_) {
            const double u = gone(e.since, e.span);
            const size_t end = size_t(e.y) * kW + size_t(e.x);
            if (!e.since || u >= 1.0 || base[end] != 7) continue; // its white end
            auto fill = [&](int x0, int y0, uint32_t colour) {
                for (int y = std::max(0, y0); y < std::min(oh, y0 + f); ++y)
                    for (int x = std::max(0, x0); x < std::min(ow, x0 + f); ++x) out[size_t(y) * size_t(ow) + size_t(x)] = colour;
            };
            fill(e.x * f, e.y * f, 0);
            fill(int(std::lround((e.from_x + (e.x - e.from_x) * u) * f)), int(std::lround((e.from_y + (e.y - e.from_y) * u) * f)), Spiders::shade(7));
        }
        if (const double u = gone(gauge_.since, gauge_.span); gauge_.since && u < 1.0)
            for (int y = kGaugeTop * f; y < (kGaugeBottom + 1) * f; ++y)
                for (int x = gauge_.x * f; x < int(std::lround((gauge_.from_x + (gauge_.x - gauge_.from_x) * u) * f)); ++x)
                    out[size_t(y) * size_t(ow) + size_t(x)] = Spiders::shade(1);
    }
    for (const Thing& th : things_) {
        if ((th.gone && !glide) || (hide_blasts && Spiders::blast(th.kind))) continue;
        const Drawing& d = th.now;
        const Place p = place(th, t);
        const int x0 = int(std::lround((p.x - d.w / 2.0) * f)), y0 = int(std::lround((p.y - d.h / 2.0) * f));
        if (posing) {
            const double u = gone(th.changed, th.span);
            const bool sunk = !th.whole.v.empty(); // partly behind the ground
            if (sunk || u < 1.0) {
                const Drawing& is = sunk ? th.whole : d;
                const int bottom = sunk ? (d.top + d.h) * f : oh;
                lay(u < 1.0 ? poses_.between(th.before, th.before_x, th.before_y, is, u) : poses_.between(is, 0, 0, is, 1.0), x0, y0, bottom, base, out);
                continue;
            }
        }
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
            const uint8_t* under = &base[size_t((y0 + y) / f) * kW];
            for (int x = left; x < right; ++x)
                if (v[x / f]) {
                    uint8_t& sum = fine_[row + size_t(x)];
                    sum ^= v[x / f];
                    out[row + size_t(x)] = Spiders::shade(uint8_t(under[(x0 + x) / f] ^ sum));
                }
        }
    }
}

} // namespace ae
