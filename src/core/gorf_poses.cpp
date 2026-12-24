#include "core/gorf_poses.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <numbers>

namespace ae {

namespace {

constexpr double kOtherColour = 10.0;

// The drawings that follow one another, by their addresses in the ROM.
const std::vector<std::vector<uint16_t>> kSeries = {
    {0x8007, 0x8019}, {0x802B, 0x8043}, {0x805B, 0x8075},             // mission 1: the invaders' steps
    {0x9219, 0x9201, 0x93C6, 0x93EC, 0x9412, 0x9435},                 // mission 3: a step, then from facing down to sideways
    {0x9249, 0x9231, 0x933D, 0x9363, 0x9389, 0x93AC},
    {0x9279, 0x9261, 0x92B4, 0x92DA, 0x9300, 0x9323},
    {0x9291, 0x944F, 0x9472, 0x9495, 0x94B8},
    {0x8AFC, 0x8B14, 0x8B34, 0x8B54, 0x8B74},                         // mission 2: the divers
    {0x9EC7, 0x9EDC, 0x9ECC, 0x9EAA, 0x9E87}, {0x9E81, 0x9E71, 0x9E5D, 0x9E3A}, // mission 4: nearer and nearer
    {0x9EE8, 0x9EED, 0x9EF3, 0x9EFF, 0x9F0D},                         // and their shots
    {0xA84F, 0xA85A, 0xA86B, 0xA882, 0xA89F},                         // mission 5: the flagship's
    {0x80D7, 0x80DF, 0x80E7, 0x80EF}, {0x80F7, 0x80FF, 0x8107, 0x810F}, // the bombs
    {0x2340, 0x231D, 0x2348, 0x2365, 0x2283, 0x22D0},                 // Gorf
};
// Those that spin, by being turned round as in a mirror.
bool spins(uint16_t source) { return (source >= 0x9EF3 && source <= 0x9F0D) || (source >= 0xA85A && source <= 0xA89F); }

// Those facing sideways, where the game turns a diver round as in a mirror
// before it comes back: it turns about, thin when seen from the front.
bool turns_about(uint16_t source) { return source == 0x8B74 || source == 0x9435 || source == 0x93AC || source == 0x9323 || source == 0x94B8; }
constexpr double kThinnest = 0.2, kTurnAbout = 2.0; // of its width; steps it is worth

// How far a diver's drawings are turned, in degrees, from facing down to
// sideways (measured by turning one onto the other); less than 0: not one.
double facing(uint16_t source) {
    static constexpr struct {
        uint16_t source;
        double degrees;
    } kFacing[] = {{0x8AFC, 0}, {0x8B14, 20}, {0x8B34, 45}, {0x8B54, 70}, {0x8B74, 90}, {0x9201, 0}, {0x93C6, 35}, {0x93EC, 45},
                   {0x9412, 55}, {0x9435, 90}, {0x9231, 0}, {0x933D, 35}, {0x9363, 45}, {0x9389, 55}, {0x93AC, 90}, {0x9261, 0},
                   {0x92B4, 35}, {0x92DA, 45}, {0x9300, 55}, {0x9323, 90}, {0x9291, 0}, {0x944F, 27}, {0x9472, 47}, {0x9495, 65}, {0x94B8, 90}};
    for (const auto& f : kFacing)
        if (f.source == source) return f.degrees;
    return -1.0;
}

// The Space Warp ships: each size lasts about as long, so that the next one is
// foreseen and they grow all along.
constexpr double kSizeFrames = 108.0;
uint16_t next_size(uint16_t source) {
    for (const size_t s : {size_t(8), size_t(9)})
        for (size_t i = 0; i + 1 < kSeries[s].size(); ++i)
            if (kSeries[s][i] == source) return kSeries[s][i + 1];
    return 0;
}

// In-between pictures: at least one for each refresh of a fast screen.
constexpr int kSteps = 64, kGrowthSteps = 256;
// The frames a change may take: a diver may turn longer than legs may move.
constexpr double kQuickest = 2.0, kLongestChange = 8.0, kLongestTurn = 14.0;

constexpr size_t kFarthest = 5; // drawings gone through; more, a jump

PosePicture mirrored(PosePicture p) {
    for (int y = 0; y < p.h; ++y) std::reverse(p.px.begin() + y * p.w, p.px.begin() + (y + 1) * p.w);
    return p;
}

// Two bytes before a picture: its rows' length in bytes, their number. Lying
// on its side, as the bitmap; cut to what is lit.
PosePicture read_picture(const Gorf& g, uint16_t source) {
    const int bytes = g.peek(uint16_t(source - 2)), rows = g.peek(uint16_t(source - 1));
    if (bytes < 1 || bytes > 8 || rows < 1 || rows > 32) return {};
    PosePicture all{rows, bytes * 4, std::vector<uint32_t>(size_t(rows * bytes * 4)), {}};
    int left = rows, right = -1, top = all.h, bottom = -1;
    for (int r = 0; r < rows; ++r)
        for (int i = 0; i < all.h; ++i) {
            const int v = g.peek(uint16_t(source + r * bytes + i / 4)) >> (6 - 2 * (i & 3)) & 3, y = all.h - 1 - i;
            if (!v) continue;
            all.at(r, y) = uint32_t(v);
            left = std::min(left, r);
            right = std::max(right, r);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
    if (right < 0) return {};
    PosePicture p{right - left + 1, bottom - top + 1, {}, {}};
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) p.px.push_back(all.at(x, y));
    return p;
}

PosePicture centred(const PosePicture& p, int w, int h, double& x, double& y) {
    PosePicture out{w, h, std::vector<uint32_t>(size_t(w) * size_t(h)), {}};
    const int left = (w - p.w) / 2, top = (h - p.h) / 2;
    for (int j = 0; j < p.h; ++j)
        for (int i = 0; i < p.w; ++i) out.at(left + i, top + j) = p.at(i, j);
    x = left + p.w / 2.0;
    y = top + p.h / 2.0;
    return out;
}

} // namespace

const PosePicture* GorfPoses::picture(uint16_t source) const {
    const auto it = pictures_.find(source);
    return it == pictures_.end() ? nullptr : &it->second;
}

uint16_t GorfPoses::other_step(uint16_t source) {
    switch (source) {
    case 0x8007: return 0x8019;
    case 0x8019: return 0x8007;
    case 0x802B: return 0x8043;
    case 0x8043: return 0x802B;
    case 0x805B: return 0x8075;
    case 0x8075: return 0x805B;
    case 0x9201: return 0x9219;
    case 0x9219: return 0x9201;
    case 0x9231: return 0x9249;
    case 0x9249: return 0x9231;
    case 0x9261: return 0x9279;
    case 0x9279: return 0x9261;
    default: return 0;
    }
}

void GorfPoses::prepare(const Gorf& g) {
    if (prepared_ || g.booting()) return;
    prepared_ = true;
    std::vector<Pair> pairs;
    auto link = [&](Node a, Node b, bool work_out) {
        next_[a].push_back(b);
        next_[b].push_back(a);
        if (work_out) pairs.emplace_back(a, b);
    };
    for (const auto& series : kSeries) {
        for (const uint16_t source : series) {
            PosePicture p = read_picture(g, source);
            if (p.px.empty()) return; // not the ROM we know
            symmetrical_[source] = mirrored(p).px == p.px;
            pictures_[source] = std::move(p);
        }
        for (size_t i = 0; i < series.size(); ++i) {
            const uint16_t a = series[i];
            if (spins(a) && !symmetrical_[a]) link({a, false}, {a, true}, true);
            if (turns_about(a)) link({a, false}, {a, true}, false);
            if (i + 1 == series.size()) break;
            const uint16_t b = series[i + 1];
            link({a, false}, {b, false}, facing(a) < 0.0 || facing(b) < 0.0);
            if (!symmetrical_[a] || !symmetrical_[b]) link({a, !symmetrical_[a]}, {b, !symmetrical_[b]}, false);
        }
    }
    struct Job {
        Pair pair;
        PosePicture a, b;
    };
    std::vector<Job> jobs;
    for (const Pair& pair : pairs) {
        const PosePicture &a = pictures_[pair.first.source], &b = pictures_[pair.second.source];
        const int w = std::max(a.w, b.w) + 4, h = std::max(a.h, b.h) + 4;
        double x = 0.0, y = 0.0;
        jobs.push_back({pair, framed(pair.first, w, h, x, y), framed(pair.second, w, h, x, y)});
    }
    making_ = std::async(std::launch::async, [jobs = std::move(jobs)] {
        Ways made;
        for (const Job& j : jobs) made[j.pair] = match_poses(j.a, j.b, 0, 1, kOtherColour);
        return made;
    });
}

const GorfPoses::Ways& GorfPoses::ways() const {
    if (making_.valid()) ways_ = making_.get();
    return ways_;
}

PosePicture GorfPoses::framed(Node n, int w, int h, double& x, double& y) const {
    const PosePicture& p = pictures_.at(n.source);
    return centred(n.mirror ? mirrored(p) : p, w, h, x, y);
}

GorfPoses::Node GorfPoses::find(uint16_t source, int w, int h, const std::vector<uint8_t>& v) const {
    const PosePicture* p = picture(source);
    if (!p || p->w != w || p->h != h) return {};
    bool plain = true, turned = true;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint32_t q = v[size_t(y) * size_t(w) + size_t(x)];
            plain = plain && q == p->at(x, y);
            turned = turned && q == p->at(w - 1 - x, y);
        }
    return plain || turned ? Node{source, !plain} : Node{};
}

std::vector<GorfPoses::Node> GorfPoses::route(Node from, Node to) const {
    std::map<Node, Node> before{{from, from}};
    std::deque<Node> open{from};
    while (!open.empty() && !before.contains(to)) {
        const Node n = open.front();
        open.pop_front();
        const auto it = next_.find(n);
        if (it == next_.end()) continue;
        for (const Node& m : it->second)
            if (before.emplace(m, n).second) open.push_back(m);
    }
    std::vector<Node> way;
    if (!before.contains(to)) return way;
    for (Node n = to; n != from; n = before[n]) way.insert(way.begin(), n);
    if (way.size() > kFarthest) way.clear();
    return way;
}

void GorfPoses::follow(Track& track, Node to, double now) {
    const double held = now - track.changed;
    track.changed = now;
    std::vector<Node> way;
    double u = 0.0; // of the first step, already done
    if (to.source && !track.way.empty()) {
        // Where it is now.
        size_t i = 0;
        while (i + 1 < track.way.size() && track.at[i + 1] <= now) ++i;
        Node a = track.way[i], b = a;
        if (i + 1 < track.way.size()) {
            b = track.way[i + 1];
            u = std::clamp((now - track.at[i]) / std::max(1e-6, track.at[i + 1] - track.at[i]), 0.0, 1.0);
        }
        std::vector<Node> on = route(b, to), back = route(a, to);
        const bool can_on = b == to || !on.empty(), can_back = a == to || !back.empty();
        if (a == b) {
            u = 0.0;
            if (can_on) {
                way = {a};
                way.insert(way.end(), on.begin(), on.end());
            }
        } else if (can_on && (!can_back || double(on.size()) + 1.0 - u <= double(back.size()) + u)) {
            way = {a, b};
            way.insert(way.end(), on.begin(), on.end());
        } else if (can_back) {
            way = {b, a};
            way.insert(way.end(), back.begin(), back.end());
            u = 1.0 - u;
        }
    }
    if (way.empty()) { // another thing altogether, or a cut
        track.way = {to};
        track.at = {now};
    } else {
        // In about the time the last drawing was held, the most it may lag.
        std::vector<double> upto{0.0};
        for (size_t i = 1; i < way.size(); ++i) upto.push_back(upto.back() + (turns_about(way[i].source) && way[i].source == way[i - 1].source ? kTurnAbout : 1.0));
        const double done = way.size() > 1 ? u * upto[1] : 0.0, steps = upto.back() - done;
        const double frames = std::clamp(held, kQuickest, facing(to.source) >= 0.0 ? kLongestTurn : kLongestChange), each = steps > 0.0 ? frames / steps : 1.0;
        track.way = std::move(way);
        track.at.clear();
        for (const double step : upto) track.at.push_back(now + (step - done) * each);
    }
    if (const uint16_t next = next_size(to.source)) {
        track.way.push_back({next, false});
        track.at.push_back(std::max(now + kSizeFrames, track.at.back() + 1.0));
    }
}

const GorfPoses::Cel* GorfPoses::draw(const Track& track, double t, int k) const {
    if (track.way.size() < 2) return nullptr;
    size_t i = 0;
    while (i + 1 < track.way.size() && track.at[i + 1] <= t) ++i;
    if (i + 1 < track.way.size()) return draw(track.way[i], track.way[i + 1], (t - track.at[i]) / (track.at[i + 1] - track.at[i]), k);
    if (next_size(track.way[i - 1].source) != track.way[i].source) return nullptr;
    return draw(track.way[i - 1], track.way[i], 1.0, k); // foreseen, and the game is late
}

// A whole formation walks in step: each picture is made once.
const GorfPoses::Cel* GorfPoses::draw(Node from, Node to, double u, int k) const {
    if (!from.source || !to.source) return nullptr;
    const int steps = next_size(from.source) == to.source ? kGrowthSteps : kSteps;
    const int step = int(std::lround(std::clamp(u, 0.0, 1.0) * steps));
    const auto [it, fresh] = cels_.try_emplace({from, to, step, k});
    if (fresh && !make(from, to, double(step) / steps, k, it->second)) it->second = {};
    return it->second.v.empty() ? nullptr : &it->second;
}

// The nearer of the two drawings, its dots gone their part of the way.
bool GorfPoses::make(Node from, Node to, double u, int k, Cel& out) const {
    if (from.source == to.source && turns_about(from.source)) {
        const PosePicture& p = pictures_.at(from.source);
        const double wide = std::max(kThinnest, std::abs(std::cos(u * std::numbers::pi)));
        const bool mirror = (u < 0.5 ? from : to).mirror;
        out.w = p.w * k;
        out.h = p.h * k;
        out.x = out.w / 2.0;
        out.y = out.h / 2.0;
        out.v.assign(size_t(out.w) * size_t(out.h), 0);
        for (int x = 0; x < out.w; ++x) {
            const int sx = int(std::floor(((x + 0.5 - out.x) / wide + out.x) / k));
            if (sx < 0 || sx >= p.w) continue;
            for (int y = 0; y < out.h; ++y) out.v[size_t(y) * size_t(out.w) + size_t(x)] = uint8_t(p.at(mirror ? p.w - 1 - sx : sx, y / k));
        }
        return true;
    }
    if (symmetrical_.at(from.source)) from.mirror = to.mirror;
    if (symmetrical_.at(to.source)) to.mirror = from.mirror;
    const bool flip = from.mirror;
    if (flip) {
        from.mirror = false;
        to.mirror = !to.mirror;
    }
    const PosePicture &p = pictures_.at(from.source), &q = pictures_.at(to.source);
    if (const double a = facing(from.source), b = facing(to.source); a >= 0.0 && b >= 0.0) {
        // A diver turns: the nearer drawing, by what is left to it.
        const PosePicture& s = u < 0.5 ? p : q;
        const double turned = (a + (b - a) * u - (u < 0.5 ? a : b)) * std::numbers::pi / 180.0, c = std::cos(turned), z = std::sin(turned);
        const int size = (std::max({p.w, p.h, q.w, q.h}) + 6) * k;
        out.w = out.h = size;
        out.x = out.y = size / 2.0;
        out.v.assign(size_t(size) * size_t(size), 0);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const double dx = (x + 0.5 - out.x) / k, dy = (y + 0.5 - out.y) / k;
                const int sx = int(std::floor(c * dx - z * dy + s.w / 2.0)), sy = int(std::floor(z * dx + c * dy + s.h / 2.0));
                if (sx >= 0 && sx < s.w && sy >= 0 && sy < s.h) out.v[size_t(y) * size_t(size) + size_t(flip ? size - 1 - x : x)] = uint8_t(s.at(sx, sy));
            }
        return true;
    }
    // (worked out one way round, the first drawing never mirrored)
    auto plain = [&](Node n) { return Node{n.source, n.mirror && !symmetrical_.at(n.source)}; };
    const Ways& all = ways();
    bool forth = true;
    auto it = all.find({plain(from), plain(to)});
    if (it == all.end()) {
        forth = false;
        it = all.find({plain(to), plain(from)});
        if (it == all.end()) return false;
    }
    const int w = std::max(p.w, q.w) + 4, h = std::max(p.h, q.h) + 4;
    double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
    const PosePicture a = framed(from, w, h, ax, ay), b = framed(to, w, h, bx, by);
    const bool first = u < 0.5;
    const PosePicture& shown = first ? a : b;
    const PoseFlow& flow = first == forth ? it->second.there : it->second.back;
    const double part = first ? u : 1.0 - u;

    out.w = w * k;
    out.h = h * k;
    out.x = (ax + (bx - ax) * u) * k;
    out.y = (ay + (by - ay) * u) * k;
    out.v.assign(size_t(out.w) * size_t(out.h), 0);
    std::vector<std::pair<double, double>> source(size_t(w + 1) * size_t(h + 1));
    for (int y = 0; y <= h; ++y)
        for (int x = 0; x <= w; ++x) {
            auto& s = source[size_t(y * (w + 1) + x)];
            s = {double(x), double(y)};
            pose_source(flow, part, s.first, s.second);
        }
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const double m = (x % k + 0.5) / k, n = (y % k + 0.5) / k;
            const auto* c = &source[size_t(y / k * (w + 1) + x / k)];
            const auto* d = c + w + 1;
            const int sx = int(std::floor((c[0].first * (1 - m) + c[1].first * m) * (1 - n) + (d[0].first * (1 - m) + d[1].first * m) * n));
            const int sy = int(std::floor((c[0].second * (1 - m) + c[1].second * m) * (1 - n) + (d[0].second * (1 - m) + d[1].second * m) * n));
            if (sx >= 0 && sx < w && sy >= 0 && sy < h) out.v[size_t(y) * size_t(out.w) + size_t(flip ? out.w - 1 - x : x)] = uint8_t(shown.at(sx, sy));
        }
    if (flip) out.x = out.w - out.x;
    return true;
}

// ---------------------------------------------------------------- the flagship

// By its hull: high at the tail, a spike at the nose, whatever was shot off.
bool GorfPoses::faces_right(int w, int h, const std::vector<uint8_t>& v) {
    int left = 0, right = 0;
    for (int y = 2; y < std::min(h, 12); ++y)
        for (int x = 15; x < 18 && x < w / 2; ++x) {
            left += v[size_t(y * w + x)] != 0;
            right += v[size_t(y * w + w - 1 - x)] != 0;
        }
    return left >= right;
}

// Seen from the side, the game's drawing. In depth: a round hull, a flat round
// saucer under it (the bar at the bottom), a thin neck and thin legs. Each line
// of the picture is a slice of it, looked through from the front.
void GorfPoses::turn(int w, int h, const std::vector<uint8_t>& v, double angle, int k, Cel& out) {
    constexpr int kHullTop = 1, kHullBottom = 12, kSaucerTop = 18, kSaucerWide = 30, kTail = 18, kNose = 50;
    constexpr double kAxis = 7.5, kNeck = 2.0, kHullDeep = 7.0, kThin = 0.75;
    const bool right = faces_right(w, h, v);
    auto at = [&](int x, int y) { return x < 0 || x >= w || y < 0 || y >= h ? 0 : int(v[size_t(y * w + (right ? x : w - 1 - x))]); };

    std::vector<double> radius(size_t(w), 0.0);
    for (int x = 0; x < w; ++x)
        for (int y = kHullTop; y <= kHullBottom; ++y)
            if (at(x, y)) radius[size_t(x)] = std::max(radius[size_t(x)], std::abs(y + 0.5 - kAxis) + 0.5);

    const double c = std::cos(angle), s = std::sin(angle), middle = w / 2.0, far = middle + 2.0;
    out.w = w * k;
    out.h = h * k;
    out.x = out.w / 2.0;
    out.y = out.h / 2.0;
    out.v.assign(size_t(out.w) * size_t(out.h), 0);
    std::vector<uint8_t> solid(size_t(out.w) * size_t(h), 0); // the hull's shape, as if whole
    for (int y = 0; y < h; ++y) {
        const bool hull = y >= kHullTop && y <= kHullBottom, saucer = y >= kSaucerTop;
        const double dy = y + 0.5 - kAxis;
        for (int i = 0; i < out.w; ++i) {
            const double u = (i + 0.5) / k - middle; // on the screen
            // Only where its depth, then its length, can be.
            double from = far, until = -far;
            auto keep = [&](double slope, double at_zero, double within) { // |slope x near + at_zero| <= within
                if (std::abs(slope) < 1e-6) return;
                const double p = (-within - at_zero) / slope, q = (within - at_zero) / slope;
                from = std::min(from, std::max(p, q));
                until = std::max(until, std::min(p, q));
            };
            keep(c, -u * s, hull ? kHullDeep : saucer ? kSaucerWide / 2.0 + 0.5 : kNeck);
            keep(s, u * c, middle);
            for (double near = from; near >= until; near -= 0.25) {
                const double along = u * c + near * s, z = near * c - u * s;
                const int x = int(std::floor(along + middle));
                if (x < 0 || x >= w) continue;
                double deep = kThin;
                if (hull) {
                    const double r = radius[size_t(x)];
                    if (std::abs(dy) > r) continue;
                    deep = std::max(kThin, std::sqrt(r * r - dy * dy));
                } else if (saucer && x <= kSaucerWide) {
                    const double off = along + middle - kSaucerWide / 2.0, all = kSaucerWide / 2.0 + 0.5;
                    deep = std::max(kThin, std::sqrt(std::max(0.0, all * all - off * off)));
                } else if (x > 20 && x < 38) {
                    deep = kNeck;
                }
                if (std::abs(z) > deep) continue;
                const bool body = hull && x >= kTail && x <= kNose;
                if (hull) solid[size_t(y * out.w + i)] = body ? 2 : std::max<uint8_t>(1, solid[size_t(y * out.w + i)]);
                int value = at(x, y);
                if (!value) continue; // shot off
                if (body && value == 1) value = 2; // its outline comes after
                if (y == kSaucerTop + 1 && x <= kSaucerWide && value != 1) {
                    const double centre = (kSaucerWide / 2.0 - middle) * c;
                    value = std::abs(u - centre) > kSaucerWide / 2.0 - 2.0 ? 2 : 3;
                }
                out.v[size_t(y * k) * size_t(out.w) + size_t(i)] = uint8_t(value);
                break;
            }
        }
    }
    // The outlines are drawn, not lit: they follow the shape wherever it is seen from.
    // (two pixels, as on the drawing)
    auto filled = [&](int x, int y) { return x >= 0 && x < out.w && y >= kHullTop && y <= kHullBottom && solid[size_t(y * out.w + x)]; };
    for (int y = kHullTop; y <= kHullBottom; ++y)
        for (int i = 0; i < out.w; ++i) {
            uint8_t& p = out.v[size_t(y * k) * size_t(out.w) + size_t(i)];
            if (p != 2 || solid[size_t(y * out.w + i)] != 2) continue;
            if (!filled(i, y - 2) || !filled(i, y + 2) || !filled(i - 2 * k, y) || !filled(i + 2 * k, y)) p = 1;
        }
    for (int y = 0; y < h; ++y)
        for (int j = 1; j < k; ++j) std::copy_n(out.v.begin() + y * k * out.w, out.w, out.v.begin() + (y * k + j) * out.w);
}

} // namespace ae
