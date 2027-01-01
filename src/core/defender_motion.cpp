#include "core/defender_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

using Mark = Defender::Mark;

constexpr int kLeft = Defender::kLeft, kTop = Defender::kTop;
constexpr double kUnit = 32.0;             // of a place across, in a pixel
constexpr int kMaxStep = 20 * int(kUnit);  // at once: farther, a jump cut
constexpr int kMaxFall = 20 * 256;
constexpr int kMaxTurn = 16 * int(kUnit);  // the view's
constexpr int kWorld = 2048;               // pixels round
constexpr uint32_t kClear = 0x01000000u;   // the board's colours never use the top byte
constexpr uint8_t kSparkColour = 11;

int apart(uint16_t a, uint16_t b) { return int16_t(uint16_t(a - b)); }

} // namespace

int DefenderMotion::factor(int level) { return level > 0 ? smooth_factor(level) : kFactor; }

void DefenderMotion::reset() {
    things_.clear();
    clouds_.fill({});
    sparks_.clear();
    beams_.clear();
    stars_.fill({});
    ground_ = ground_before_ = {};
    valid_ = false;
    back_frame_ = ~uint64_t(0);
}

uint8_t* DefenderMotion::dot(int x, int y) {
    return x >= 0 && x < kMemoryWidth && y >= 0 && y < kMemoryHeight ? &memory_[size_t(y) * kMemoryWidth + size_t(x)] : nullptr;
}

bool DefenderMotion::take_off(const Defender::Drawing& d) {
    const auto each = [&](auto&& f) {
        for (int k = 0; k < d.columns * d.lines; ++k) {
            const int x = int(uint16_t(d.at) >> 8) * 2 + 2 * (k / d.lines), y = (d.at & 0xFF) + k % d.lines;
            const uint8_t two = d.bytes[size_t(k)];
            if (two >> 4)
                if (uint8_t* p = dot(x % 512, y)) f(*p, uint8_t(two >> 4));
            if (two & 15)
                if (uint8_t* p = dot((x + 1) % 512, y)) f(*p, uint8_t(two & 15));
        }
    };
    int lit = 0, same = 0;
    each([&](uint8_t& p, uint8_t v) {
        ++lit;
        same += p == v;
    });
    if (same * 5 < lit * 2) return false;
    each([](uint8_t& p, uint8_t v) {
        if (p == v) p = 0;
    });
    return true;
}

void DefenderMotion::update(const Defender& d) {
    const uint64_t f = d.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // not the next frame: a state, a rewind
    valid_ = true;
    frame_ = f;
    turn_ = d.turn();
    views_ = {d.view(turn_), d.view(turn_ - 1), d.view(turn_ - 2)};

    for (const Defender::Drawing& w : d.drawings()) {
        auto at = std::find_if(things_.begin(), things_.end(), [&](const Thing& th) { return th.now.owner == w.owner && th.now.kind == w.kind; });
        if (w.rubs_out) {
            if (at == things_.end()) continue;
            at->on = false;
            if (w.gone) at->lives = false;
            continue;
        }
        if (at == things_.end()) at = things_.insert(at, Thing{});
        Thing& th = *at;
        // The same record for something else: it starts there.
        if (th.known && (std::abs(apart(w.across, th.spots[0].across)) > kMaxStep || std::abs(int(w.down) - int(th.spots[0].down)) > kMaxFall)) th.known = 0;
        if (!th.known || th.spots[0].turn != w.turn) {
            std::move_backward(th.spots.begin(), th.spots.end() - 1, th.spots.end());
            th.known = std::min(th.known + 1, int(th.spots.size()));
        }
        th.spots[0] = {w.turn, w.across, w.down};
        th.now = w;
        th.on = th.lives = true;
    }
    // Rubbed out to change, and about to be drawn again.
    for (const uint16_t list : {Defender::kObjects, Defender::kShells}) {
        uint16_t o = d.word(list);
        for (int k = 0; o && k < 256; ++k, o = d.word(o))
            for (Thing& th : things_)
                if (th.now.owner == o && (th.now.kind == Mark::Shell) == (list == Defender::kShells)) th.lives = true;
    }
    std::erase_if(things_, [&](const Thing& th) { return !(th.on || th.lives) || turn_ - th.spots[0].turn > 3; });

    memory_.resize(size_t(kMemoryWidth) * kMemoryHeight);
    for (int y = 0; y < kMemoryHeight; ++y)
        for (int c = 0; c < kMemoryWidth / 2; ++c) {
            const uint8_t two = d.ram()[size_t(c * 256 + y)];
            memory_[size_t(y * kMemoryWidth + 2 * c)] = two >> 4;
            memory_[size_t(y * kMemoryWidth + 2 * c + 1)] = two & 15;
        }
    for (size_t k = 0; k < shades_.size(); ++k) shades_[k] = d.shade(uint8_t(k));
    // The last drawn first: it may hide the others. What the program has
    // stopped moving stays in the picture.
    for (auto th = things_.rbegin(); th != things_.rend(); ++th)
        if (th->on && turn_ - th->spots[0].turn <= 1) th->on = take_off(th->now);
    read_clouds(d);
    read_sparks(d);
    read_sky_and_ground(d);

    std::vector<Beam> now;
    for (const Defender::Beam& b : d.beams()) {
        const int tip = 2 * (b.tip >> 8) + (b.left ? 0 : 2);
        now.push_back({b.owner, b.left, tip, tip + (b.left ? 2 : -2) * Defender::kBeamStep, b.tip & 0xFF});
    }
    beams_ = std::move(now);
}

void DefenderMotion::read_clouds(const Defender& d) {
    for (size_t k = 0; k < clouds_.size(); ++k) {
        Cloud& c = clouds_[k];
        const uint16_t at = uint16_t(Defender::kClouds + k * Defender::kCloudSize), state = d.word(at);
        if (!state) {
            c = {};
            continue;
        }
        const bool gathers = state & 0x8000;
        const float spread = float(state & 0x7FFF) / 256.0f;
        c.fresh = !c.state || c.gathers != gathers || c.picture != d.word(uint16_t(at + 2)) || (gathers ? spread > c.spread : spread < c.spread);
        const int column = d.peek(uint16_t(at + 6)), left = d.peek(uint16_t(at + 8));
        c.before = c.fresh ? gathers ? spread : 1.0f : c.spread;
        c.spread = std::max(spread, 1.0f);
        c.state = state;
        c.gathers = gathers;
        c.line = d.peek(uint16_t(at + 7));
        c.dx = int8_t(uint8_t(column - left));
        c.dy = int8_t(uint8_t(c.line - d.peek(uint16_t(at + 9))));
        if (gathers) {
            c.owner = d.word(uint16_t(at + 10));
            c.across = uint16_t(d.word(uint16_t(c.owner + 10)) + c.dx * 64);
        } else if (c.fresh) { // it does not move then
            c.across = uint16_t(column * 64 + (views_[0] & 0xFFC0) + 32);
        }
        c.picture = d.word(uint16_t(at + 2));
        // Its blocks: their addresses, from the end of the record down. Those
        // of the frame before too, when many at once leave it no time to rub
        // them out.
        const Defender::Picture p = d.picture(c.picture);
        uint32_t own = 0;
        for (const uint8_t v : p.v) own |= 1u << v;
        const auto blank = [&](uint16_t block) {
            for (int i = 0; i < 4; ++i)
                if (uint8_t* q = dot(2 * (block >> 8) + i % 2, (block & 0xFF) + i / 2); q && (own >> *q & 1)) *q = 0;
        };
        if (!c.fresh)
            for (const uint16_t block : c.blocks) blank(block);
        c.blocks.clear();
        const uint16_t end = uint16_t(at + Defender::kCloudSize);
        uint16_t from = std::max(d.word(uint16_t(at + 4)), uint16_t(at + 12));
        if (from == end && !c.fresh) from = uint16_t(at + 16); // it is writing them
        for (; from < end; from = uint16_t(from + 2)) {
            c.blocks.push_back(d.word(from));
            blank(c.blocks.back());
        }
        if (c.blocks.empty()) // it starts as the picture, whole
            for (int y = 0; y < p.h; ++y)
                for (int x = 0; x < p.w; ++x)
                    if (uint8_t* q = dot(2 * left + x, c.line - c.dy + y); q && p.v[size_t(y * p.w + x)] && *q == p.v[size_t(y * p.w + x)]) *q = 0;
    }
}

void DefenderMotion::read_sparks(const Defender& d) {
    sparks_.clear();
    if (!d.ship_bursting()) return;
    for (uint16_t p = Defender::kSparks; p < Defender::kSparksEnd; p = uint16_t(p + Defender::kSparkSize)) {
        const uint16_t at = d.word(p);
        if (!at) continue;
        bool there = false; // not once past the edges
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 4; ++x)
                if (uint8_t* q = dot(2 * (at >> 8) + x, (at & 0xFF) + y); q && *q == kSparkColour) {
                    *q = 0;
                    there = true;
                }
        if (!there) continue;
        const float x = float(d.word(uint16_t(p + 2))) / 128.0f - float(kLeft), y = float(d.word(uint16_t(p + 4))) / 256.0f - float(kTop);
        sparks_.push_back({x, y, x - float(int16_t(d.word(uint16_t(p + 6)))) / 128.0f, y - float(int16_t(d.word(uint16_t(p + 8)))) / 256.0f});
    }
}

void DefenderMotion::read_sky_and_ground(const Defender& d) {
    for (size_t k = 0; k < stars_.size(); ++k) {
        const uint16_t at = uint16_t(Defender::kStars + 4 * k);
        Star& s = stars_[k];
        s.column = d.peek(at);
        s.line = d.peek(uint16_t(at + 1));
        const bool left = views_[0] & 0x40;
        s.colour = uint8_t(left ? d.peek(uint16_t(at + 2)) >> 4 : d.peek(uint16_t(at + 2)) & 15);
        uint8_t* p = s.column ? dot(2 * s.column + !left, s.line) : nullptr;
        // One changes colour at each frame: what is drawn counts, unless it is
        // the laser's.
        s.lit = p && *p && (*p == s.colour || (*p != 1 && *p != 9));
        if (!s.lit) continue;
        s.colour = *p;
        *p = 0;
    }
    Ground g;
    if (d.ground(g.lines, g.view)) {
        int same = 0;
        for (int x = 2; x < Defender::kGroundColumns; ++x)
            if (const uint8_t* p = dot(x, g.lines[size_t(x)])) same += *p == Defender::kGroundColour;
        g.there = same * 5 > 3 * Defender::kGroundColumns;
    }
    if (ground_.there && g.view != ground_.view) ground_before_ = ground_;
    ground_ = g;
    if (!g.there) {
        ground_before_ = {};
        return;
    }
    for (int x = 2; x < Defender::kGroundColumns; ++x)
        if (uint8_t* p = dot(x, g.lines[size_t(x)]); p && *p == Defender::kGroundColour) *p = 0;
}

uint32_t DefenderMotion::spark_colour() const { return shades_[kSparkColour]; }

double DefenderMotion::share(double t) const { return glide ? std::clamp(t - double(frame_) + 1.0, 0.0, 1.0) : 1.0; }

double DefenderMotion::view(double t) const {
    const int by = apart(views_[1], views_[2]);
    return double(views_[1]) - (std::abs(by) > kMaxTurn ? 0.0 : by * (1.0 - share(t)));
}

bool DefenderMotion::shown(const Thing& th) const {
    if (!th.on && !th.lives) return false;
    return std::any_of(th.spots.begin(), th.spots.begin() + th.known, [&](const Spot& s) { return s.turn == turn_ - 1; });
}

DefenderMotion::Place DefenderMotion::place(const Thing& th, double t) const {
    // Its places for the turn shown and the one before.
    const auto spot = [&](uint32_t turn) -> const Spot& {
        size_t k = 0;
        while (int(k) + 1 < th.known && int32_t(th.spots[k].turn - turn) > 0) ++k;
        return th.spots[k];
    };
    const Spot &to = spot(turn_ - 1), &from = spot(turn_ - 2);
    const double back = 1.0 - share(t);
    double x = double(to.across) - apart(to.across, from.across) * back;
    const double y = double(to.down) - (int(to.down) - int(from.down)) * back;
    if (th.now.kind == Mark::Object) x = std::remainder(x - view(t), 65536.0);
    else if (x >= 32768.0) x -= 65536.0;
    Place p{x / kUnit, y / 256.0};
    if (!glide) p = {std::floor(p.x), std::floor(p.y)};
    return {p.x - kLeft, p.y - kTop};
}

DefenderMotion::Place DefenderMotion::middle(const Cloud& c, double t) const {
    return {std::remainder(double(c.across) - view(t), 65536.0) / kUnit - kLeft, double(c.line - kTop)};
}

double DefenderMotion::tip(const Beam& b, double t) const { return b.from + (b.tip - b.from) * share(t) - kLeft; }

void DefenderMotion::paint(const uint8_t* v, int w, int h, double x, double y, int level, std::vector<uint32_t>& out) {
    const int f = factor(level), ow = kW * f, oh = kH * f;
    const int x0 = int(std::lround(x * f)), y0 = int(std::lround(y * f));
    const int left = std::max(0, -x0), right = std::min(w * f, ow - x0), top = std::max(0, -y0), bottom = std::min(h * f, oh - y0);
    if (left >= right || top >= bottom) return;
    if (level > 0) { // smoothed on its own
        patch_.resize(size_t(w) * size_t(h));
        std::transform(v, v + w * h, patch_.begin(), [&](uint8_t c) { return c ? shades_[c & 15] : kClear; });
        smooth(patch_.data(), w, h, level, big_);
        for (int j = top; j < bottom; ++j)
            for (int i = left; i < right; ++i)
                if (const uint32_t c = big_[size_t(j) * size_t(w * f) + size_t(i)]; c != kClear) out[size_t(y0 + j) * size_t(ow) + size_t(x0 + i)] = c;
        return;
    }
    for (int j = top; j < bottom; ++j) {
        const uint8_t* row = v + (j / f) * w;
        uint32_t* to = &out[size_t(y0 + j) * size_t(ow)] + x0;
        for (int i = left; i < right; ++i)
            if (row[i / f]) to[i] = shades_[row[i / f] & 15];
    }
}

void DefenderMotion::compose(const Defender& d, double t, int level, std::vector<uint32_t>& out) {
    if (!valid_ || frame_ != d.frame_count()) { // never seen, a state just loaded: the game's own picture
        reset();
        update(d);
    }
    const int f = factor(level), ow = kW * f, oh = kH * f;
    if (back_frame_ != frame_ || back_level_ != level) {
        small_.resize(size_t(kW) * kH);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) small_[size_t(y * kW + x)] = shades_[memory_[size_t((y + kTop) * kMemoryWidth + x + kLeft)]];
        if (level > 0) {
            smooth(small_.data(), kW, kH, level, back_);
        } else {
            back_.resize(size_t(ow) * size_t(oh));
            for (int y = 0; y < kH; ++y) {
                uint32_t* row = &back_[size_t(y * f) * size_t(ow)];
                for (int x = 0; x < kW; ++x) std::fill_n(row + x * f, f, small_[size_t(y * kW + x)]);
                for (int k = 1; k < f; ++k) std::copy_n(row, ow, row + k * ow);
            }
        }
        back_frame_ = frame_;
        back_level_ = level;
    }
    out = back_;
    const auto block = [&](double x, double y, double w, double h, uint32_t c) {
        const int x0 = int(std::lround(x * f)), y0 = int(std::lround(y * f)), x1 = std::min(ow, x0 + int(std::lround(w * f))), y1 = std::min(oh, y0 + int(std::lround(h * f)));
        for (int j = std::max(0, y0); j < y1; ++j)
            for (int i = std::max(0, x0); i < x1; ++i) out[size_t(j) * size_t(ow) + size_t(i)] = c;
    };

    // A beam goes on by eight pixels a frame.
    if (glide)
        for (const Beam& b : beams_) {
            const double at = tip(b, t), end = b.tip - kLeft;
            block(std::min(at, end), b.line - kTop, std::abs(at - end), 1.0, shades_[0]);
        }
    const double now = view(t);
    for (const Star& s : stars_) {
        if (!s.lit) continue;
        double x = 2.0 * s.column + 1.0 - (views_[0] & 0x7F) / 64.0 + std::remainder(views_[0] - now, 65536.0) / 64.0;
        if (!glide) x = std::ceil(x);
        block(x - kLeft, s.line - kTop, 1.0, 1.0, shades_[s.colour]);
    }
    if (ground_.there) {
        const double edge = now / kUnit;
        const int first = int(std::floor(edge)) + kLeft, w = kW + 1;
        const auto line = [&](int x) { // of the ground, at a pixel of the world
            for (const Ground* g : {&ground_, &ground_before_}) {
                const int at = ((x - (g->view >> 5)) % kWorld + kWorld) % kWorld;
                if (g->there && at >= 2 && at < Defender::kGroundColumns) return int(g->lines[size_t(at)]);
            }
            const int at = ((x - (ground_.view >> 5)) % kWorld + kWorld) % kWorld;
            return int(at < kWorld / 2 ? ground_.lines.back() : ground_.lines[2]);
        };
        int top = 255, bottom = 0;
        for (int x = 0; x < w; ++x) {
            top = std::min(top, line(first + x));
            bottom = std::max(bottom, line(first + x));
        }
        const int h = bottom - top + 1;
        strip_.assign(size_t(w) * size_t(h), 0);
        for (int x = 0; x < w; ++x) strip_[size_t((line(first + x) - top) * w + x)] = Defender::kGroundColour;
        paint(strip_.data(), w, h, glide ? std::floor(edge) - edge : 0.0, top - kTop, level, out);
    }
    for (const Cloud& c : clouds_) {
        if (!c.state || (!c.gathers && hide_blasts)) continue;
        const Defender::Picture p = d.picture(c.picture);
        const Place m = middle(c, t);
        const double spread = c.before + (c.spread - c.before) * share(t);
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x)
                if (const uint8_t v = p.v[size_t(y * p.w + x)])
                    block(m.x + 2.0 * spread * (x / 2 - c.dx) + x % 2, m.y + spread * (2 * (y / 2) - c.dy) + y % 2, 1.0, 1.0, shades_[v]);
    }
    if (!hide_blasts)
        for (const Spark& s : sparks_) {
            const double back = 1.0 - share(t);
            block(s.x - (s.x - s.from_x) * back, s.y - (s.y - s.from_y) * back, 2.0, 2.0, shades_[kSparkColour]);
        }
    for (const Thing& th : things_) {
        if (!shown(th)) continue;
        const int w = 2 * th.now.columns, h = th.now.lines;
        strip_.resize(size_t(w) * size_t(h));
        for (int c = 0; c < th.now.columns; ++c)
            for (int y = 0; y < h; ++y) {
                const uint8_t two = th.now.bytes[size_t(c * h + y)];
                strip_[size_t(y * w + 2 * c)] = two >> 4;
                strip_[size_t(y * w + 2 * c + 1)] = two & 15;
            }
        // It was copied a pixel to the right half of the time: its own place
        // is that of its first byte.
        Place p = place(th, t);
        p.x -= th.now.at && ((th.now.across - (th.now.kind == Mark::Object ? d.view(th.now.turn) : 0)) & 0x20) ? 1.0 : 0.0;
        paint(strip_.data(), w, h, p.x, p.y, level, out);
    }
}

} // namespace ae
