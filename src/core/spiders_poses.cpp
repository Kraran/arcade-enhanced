#include "core/spiders_poses.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace ae {

namespace {

constexpr int kW = Spiders::kScreenWidth, kH = Spiders::kScreenHeight;

// The cocoon's pictures, checked against the board's before they are used.
constexpr std::array<std::array<std::string_view, 7>, SpidersPoses::kCocoons> kCocoonPictures = {{
    {"...........", "...........", "...........", "...........", "...........", "...........", "..........."},
    {"...........", "...........", ".....2.....", "....212....", ".....2.....", "...........", "..........."},
    {"...........", "....111....", "...11211...", "...12121...", "...11211...", "....111....", "..........."},
    {".....3.....", "...31113...", "...11211...", "..3121213..", "...11211...", "...31113...", ".....3....."},
    {"....333....", "..3311133..", ".331121133.", "33312121333", ".331121133.", "..3311133..", "....333...."},
}};

constexpr int kFine = SpidersPoses::kFine;
constexpr int kFineWide = SpidersPoses::kCocoonWide * kFine, kFineHigh = SpidersPoses::kCocoonHigh * kFine;
using Field = std::array<float, size_t(kFineWide * kFineHigh)>; // how far inside a shape, in pixels

// Of a cocoon: its whole shape, or its red body alone.
Field field(SpidersPoses::Cocoon c, bool body) {
    auto in = [&](int x, int y) {
        const uint8_t v = SpidersPoses::cocoon(c, x - SpidersPoses::kCocoonWide / 2, y - SpidersPoses::kCocoonHigh / 2);
        return v != 0 && (!body || v < 3);
    };
    Field f;
    for (int j = 0; j < kFineHigh; ++j)
        for (int i = 0; i < kFineWide; ++i) {
            const float x = (float(i) + 0.5f) / kFine, y = (float(j) + 0.5f) / kFine;
            const bool inside = in(i / kFine, j / kFine);
            float nearest = 1000.0f;
            for (int py = 0; py < SpidersPoses::kCocoonHigh; ++py)
                for (int px = 0; px < SpidersPoses::kCocoonWide; ++px) {
                    if (in(px, py) == inside) continue;
                    const float dx = std::max({float(px) - x, x - float(px + 1), 0.0f}), dy = std::max({float(py) - y, y - float(py + 1), 0.0f});
                    nearest = std::min(nearest, dx * dx + dy * dy);
                }
            nearest = std::sqrt(nearest);
            // A cocoon to come starts from its middle.
            if (c == SpidersPoses::None) nearest = std::hypot(x - SpidersPoses::kCocoonWide / 2.0f, y - SpidersPoses::kCocoonHigh / 2.0f);
            f[size_t(j * kFineWide + i)] = inside ? nearest : -nearest;
        }
    return f;
}

// An egg opens: it shrinks along its length while the spider spreads its legs.
void hatch(const PosePicture& egg, const PosePicture& spider, double u, std::vector<uint32_t>& out) {
    const int w = egg.w * kFine, h = egg.h * kFine;
    out.assign(size_t(w) * size_t(h), 0);
    // A picture drawn at a size of its own, from the middle of what is lit.
    auto lay = [&](const PosePicture& p, double sx, double sy) {
        int x0 = p.w, x1 = 0, y0 = p.h, y1 = 0;
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x)
                if (p.px[size_t(y * p.w + x)]) {
                    x0 = std::min(x0, x);
                    x1 = std::max(x1, x + 1);
                    y0 = std::min(y0, y);
                    y1 = std::max(y1, y + 1);
                }
        const double mx = (x0 + x1) / 2.0, my = (y0 + y1) / 2.0;
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                const int x = int(std::floor(((i + 0.5) / kFine - mx) / sx + mx)), y = int(std::floor(((j + 0.5) / kFine - my) / sy + my));
                if (x < 0 || x >= p.w || y < 0 || y >= p.h) continue;
                if (const uint32_t v = p.px[size_t(y * p.w + x)]) out[size_t(j) * size_t(w) + size_t(i)] = v;
            }
    };
    if (u < 1.0) lay(egg, 1.0, 1.0 - u);
    if (u > 0.0) lay(spider, 0.2 + 0.8 * u, 0.6 + 0.4 * u);
}

// The first line of a drawing's last arc: a falling web is a few arcs, one
// above the other, and opens by one more arc at a time.
int last_arc(const SpidersPicture& d) {
    for (int y = d.h; y-- > 0;)
        if (std::all_of(d.v.begin() + y * d.w, d.v.begin() + (y + 1) * d.w, [](uint8_t v) { return v == 0; })) return y + 1;
    return 0;
}

bool is_net(const SpidersPicture& d) { return d.h >= 6 && last_arc(d) >= 3; }

// The new arc comes out of the last one, wider and wider.
void open_net(const PosePicture& from, const PosePicture& to, const SpidersPicture& a, const SpidersPicture& b, double u, std::vector<uint32_t>& out) {
    const int w = to.w * kFine, h = to.h * kFine;
    out.assign(size_t(w) * size_t(h), 0);
    auto top_of = [](const PosePicture& p) {
        for (size_t i = 0; i < p.px.size(); ++i)
            if (p.px[i]) return int(i) / p.w;
        return 0;
    };
    const int top = top_of(to), arc = top + last_arc(b);
    double middle = 0.0;
    int lit = 0;
    for (int y = arc; y < to.h; ++y)
        for (int x = 0; x < to.w; ++x)
            if (to.at(x, y)) {
                middle += x + 0.5;
                ++lit;
            }
    middle /= std::max(lit, 1);
    const double wide = (a.w + (b.w - a.w) * u) / b.w, up = (1.0 - u) * ((top + b.h) - (top_of(from) + a.h));
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            uint32_t& v = out[size_t(j) * size_t(w) + size_t(i)];
            if (j / kFine < arc) v = to.at(i / kFine, j / kFine);
            const int x = int(std::floor(((i + 0.5) / kFine - middle) / wide + middle)), y = int(std::floor((j + 0.5) / kFine + up));
            if (x >= 0 && x < to.w && y >= arc && y < to.h)
                if (const uint32_t moving = to.at(x, y)) v = moving;
        }
}

} // namespace

// ---------------------------------------------------------------- the drawings

const SpidersPoses::Cel& SpidersPoses::between(const SpidersPicture& a, int dx, int dy, const SpidersPicture& b, double u) {
    if (pairs_.size() > 200) pairs_.clear(); // cut in many ways at the picture's edges
    const auto [at, fresh] = pairs_.try_emplace(Key{a.w, b.w, dx, dy, a.v, b.v});
    Pair& p = at->second;
    if (fresh) {
        p.x = std::min(dx, 0);
        p.y = std::min(dy, 0);
        const int w = std::max(dx + a.w, b.w) - p.x, h = std::max(dy + a.h, b.h) - p.y;
        auto framed = [&](const SpidersPicture& d, int x, int y) {
            // With an empty border, for what bends outwards.
            PosePicture r{w + 2, h + 2, std::vector<uint32_t>(size_t(w + 2) * size_t(h + 2), 0), {}};
            for (int j = 0; j < d.h; ++j)
                for (int i = 0; i < d.w; ++i) r.at(x + i + 1, y + j + 1) = d.v[size_t(j * d.w + i)];
            return r;
        };
        p.a = framed(a, dx - p.x, dy - p.y);
        p.b = framed(b, -p.x, -p.y);
        p.ways = match_poses(p.a, p.b, 0, 1, 6.0);
    }
    const int step = std::clamp(int(std::lround(u * kSteps)), 0, kSteps);
    Cel& c = p.cels[size_t(step)];
    if (c.v.empty()) {
        std::vector<uint32_t> px;
        if (a.w < 5 && b.w >= 9) hatch(p.a, p.b, double(step) / kSteps, px);
        else if (is_net(b) && b.h > a.h) open_net(p.a, p.b, a, b, double(step) / kSteps, px);
        else blend_poses(p.a, p.b, p.ways, double(step) / kSteps, 0, kFine, px, 0.0);
        c.x = (p.x - 1) * kFine;
        c.y = (p.y - 1) * kFine;
        c.w = p.a.w * kFine;
        c.h = p.a.h * kFine;
        c.v.resize(px.size());
        std::transform(px.begin(), px.end(), c.v.begin(), [](uint32_t v) { return uint8_t(v); });
    }
    return c;
}

uint8_t SpidersPoses::cocoon(Cocoon c, int x, int y) {
    if (x < -5 || x > 5 || y < -3 || y > 3) return 0;
    const char v = kCocoonPictures[size_t(c)][size_t(y + 3)][size_t(x + 5)];
    return v == '.' ? uint8_t(0) : uint8_t(v - '0');
}

// Between two of its pictures, each outline lies between theirs; the green
// cross is the same in all.
const SpidersPoses::Cel& SpidersPoses::cocoon(Cocoon from, Cocoon to, double u) {
    static const auto fields = [] {
        std::array<std::array<Field, 2>, kCocoons> all;
        for (int c = 0; c < kCocoons; ++c)
            for (int body = 0; body < 2; ++body) all[size_t(c)][size_t(body)] = field(Cocoon(c), body != 0);
        return all;
    }();
    const int step = std::clamp(int(std::lround(u * kSteps)), 0, kSteps);
    const auto [at, fresh] = cocoons_.try_emplace({int(from), int(to), step});
    Cel& c = at->second;
    if (!fresh) return c;
    c.w = kFineWide;
    c.h = kFineHigh;
    c.x = -(kCocoonWide / 2) * kFine;
    c.y = -(kCocoonHigh / 2) * kFine;
    c.v.assign(size_t(c.w) * size_t(c.h), 0);
    const float w = float(step) / kSteps;
    for (size_t i = 0; i < c.v.size(); ++i) {
        auto inside = [&](size_t body) { return fields[size_t(from)][body][i] * (1.0f - w) + fields[size_t(to)][body][i] * w > 0.0f; };
        const int x = int(i) % kFineWide / kFine - kCocoonWide / 2, y = int(i) / kFineWide / kFine - kCocoonHigh / 2;
        if (inside(1)) c.v[i] = cocoon(Round, x, y) == 2 || cocoon(Seed, x, y) == 2 ? 2 : 1;
        else if (inside(0)) c.v[i] = 3;
    }
    return c;
}

// ---------------------------------------------------------------- the ship's explosion

double SpidersWreck::progress(double t) const {
    // How long the game holds each picture, coloured then white.
    static constexpr std::array<double, 10> kHeld = {3.0, 2.0, 5.0, 7.0, 10.0, 24.0, 48.0, 58.0, 29.0, 86.0};
    const double held = kHeld[std::min(size_t(std::max(stage_, 1)), kHeld.size()) - 1];
    return std::clamp((t - double(since_) + 1.0) / held, 0.0, 1.0);
}

// What is lit, piece by piece: dots that touch, by a side or a corner.
std::vector<SpidersWreck::Piece> SpidersWreck::pieces(const std::vector<uint8_t>& lit) {
    std::vector<Piece> all;
    std::vector<char> seen(lit.size(), 0);
    std::vector<int> next;
    for (size_t start = 0; start < lit.size(); ++start) {
        if (!lit[start] || seen[start]) continue;
        Piece p;
        next.assign(1, int(start));
        seen[start] = 1;
        while (!next.empty()) {
            const int at = next.back(), x = at % kW, y = at / kW;
            next.pop_back();
            p.dots.push_back({x, y, lit[size_t(at)]});
            p.x += x + 0.5;
            p.y += y + 0.5;
            for (int j = std::max(0, y - 1); j <= std::min(kH - 1, y + 1); ++j)
                for (int i = std::max(0, x - 1); i <= std::min(kW - 1, x + 1); ++i) {
                    const size_t q = size_t(j * kW + i);
                    if (!lit[q] || seen[q]) continue;
                    seen[q] = 1;
                    next.push_back(int(q));
                }
        }
        p.x /= double(p.dots.size());
        p.y /= double(p.dots.size());
        p.from_x = p.x;
        p.from_y = p.y;
        all.push_back(std::move(p));
    }
    // The largest first: the fire itself.
    std::stable_sort(all.begin(), all.end(), [](const Piece& a, const Piece& b) { return a.dots.size() > b.dots.size(); });
    return all;
}

// Each piece comes from the one before it that is nearest to its own line
// from the fire, or out of the fire.
void SpidersWreck::next_stage(std::vector<Piece> now, double t) {
    if (now.empty()) return;
    const double u = way(progress(t));
    if (stage_ == 0) {
        middle_x_ = now[0].x;
        middle_y_ = now[0].y;
    } else {
        std::vector<char> taken(pieces_.size(), 0);
        for (size_t i = 0; i < now.size(); ++i) {
            Piece& p = now[i];
            const double px = p.x - middle_x_, py = p.y - middle_y_, far = std::hypot(px, py);
            size_t best = pieces_.size();
            double least = i ? 0.35 * far + 6.0 : std::numeric_limits<double>::max();
            for (size_t k = i ? 1 : 0; k < (i ? pieces_.size() : size_t(1)); ++k) {
                const Piece& q = pieces_[k];
                const double qx = q.x - middle_x_, qy = q.y - middle_y_;
                if (taken[k] || std::hypot(qx, qy) > far + 3.0) continue; // they only fly away
                // Off the line counts for more than along it.
                const double along = far > 0.0 ? (qx * px + qy * py) / far : 0.0, off = far > 0.0 ? std::abs(qx * py - qy * px) / far : 0.0;
                const double cost = (far - along) * 0.3 + off * 1.5 + 2.0 * std::abs(std::log(double(q.dots.size()) / double(p.dots.size())));
                if (cost < least) {
                    least = cost;
                    best = k;
                }
            }
            if (best < pieces_.size()) {
                taken[best] = 1;
                const Piece& q = pieces_[best];
                p.from_x = q.from_x + (q.x - q.from_x) * u;
                p.from_y = q.from_y + (q.y - q.from_y) * u;
                p.size = std::clamp(std::sqrt(double(q.dots.size()) / double(p.dots.size())), 0.4, 1.6);
            } else {
                p.from_x = middle_x_ + px * 0.25;
                p.from_y = middle_y_ + py * 0.25;
                p.size = 0.3;
            }
        }
    }
    pieces_ = std::move(now);
    ++stage_;
}

void SpidersWreck::update(const Spiders& s) {
    const std::vector<uint8_t>& now = s.picture();
    if (s.events().blown || s.events().demo_blown) {
        reset();
        armed_ = true;
        stopped_ = last_ = now;
        return;
    }
    if (!armed_) return;
    // The last picture stays after the death is told, then all is rubbed out.
    if (!(s.game_running() || s.demo()) || ++waited_ > 400 || (over_ && now != last_)) {
        reset();
        return;
    }
    over_ = over_ || s.events().death;
    if (now == last_) return;
    last_ = now;
    std::vector<uint8_t> lit(now.size(), 0);
    size_t count = 0, both = 0, either = 0;
    for (size_t i = 0; i < now.size(); ++i) {
        if (now[i] != stopped_[i]) lit[i] = now[i];
        count += lit[i] != 0;
        const bool was = !lit_.empty() && lit_[i];
        both += lit[i] && was;
        either += lit[i] || was;
    }
    if (count < 20) { // wiped
        reset();
        return;
    }
    // The game rubs out whatever stood around: we only take away what the first
    // picture touches, the ship.
    if (stage_ == 0) {
        behind_ = stopped_;
        for (const Piece& p : pieces(stopped_))
            if (p.dots.size() < 200 && std::any_of(p.dots.begin(), p.dots.end(), [&](const Dot& d) { return lit[size_t(d.y * kW + d.x)] != 0; }))
                for (const Dot& d : p.dots) behind_[size_t(d.y * kW + d.x)] = 0;
    }
    if (stage_ && both * 100 >= either * 92) { // the same in other colours
        for (Piece& p : pieces_)
            for (Dot& d : p.dots)
                if (const uint8_t v = lit[size_t(d.y * kW + d.x)]) d.colour = v;
    } else {
        const uint64_t f = s.frame_count();
        next_stage(pieces(lit), double(f) - 1.0);
        since_ = f;
    }
    lit_ = std::move(lit);
}

} // namespace ae
