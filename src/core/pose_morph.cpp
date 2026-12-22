#include "core/pose_morph.h"

#include "core/motion.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ae {

namespace {

// Each dot takes the mean way of its neighbours, those of its own colour
// first. fill: only the dots that have no way yet get one.
void smooth_flow(PoseFlow& f, std::vector<char>& known, const PosePicture& p, int passes, bool fill) {
    for (int pass = 0; pass < passes; ++pass) {
        PoseFlow next = f;
        std::vector<char> now = known;
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) {
                const size_t at = size_t(y * p.w + x);
                if (fill && known[at]) continue;
                float w = 0.0f, sx = 0.0f, sy = 0.0f;
                for (int v = std::max(0, y - 1); v <= std::min(p.h - 1, y + 1); ++v)
                    for (int u = std::max(0, x - 1); u <= std::min(p.w - 1, x + 1); ++u) {
                        const size_t q = size_t(v * p.w + u);
                        if (!known[q]) continue;
                        const float weight = q == at ? 2.0f : p.px[q] == p.px[at] ? 1.0f : 0.35f;
                        w += weight;
                        sx += weight * f.x[q];
                        sy += weight * f.y[q];
                    }
                if (w <= 0.0f) continue;
                next.x[at] = sx / w;
                next.y[at] = sy / w;
                now[at] = 1;
            }
        f = next;
        known = now;
    }
}

PoseFlow still(const PosePicture& p) {
    PoseFlow f;
    f.w = p.w;
    f.h = p.h;
    f.x.assign(p.px.size(), 0.0f);
    f.y.assign(p.px.size(), 0.0f);
    return f;
}

// Squares of cell x cell dots: the colour most of their lit dots have.
PosePicture reduced(const PosePicture& p, uint32_t clear, int cell) {
    PosePicture r{p.w / cell, p.h / cell, {}, {}};
    r.px.assign(size_t(r.w) * size_t(r.h), clear);
    if (!p.part.empty()) r.part.assign(r.px.size(), 0);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x) {
            int lit = 0, most = 0;
            for (int i = 0; i < cell * cell; ++i) {
                const int px = x * cell + i % cell, py = y * cell + i / cell;
                const uint32_t v = p.at(px, py);
                if (v == clear) continue;
                ++lit;
                int same = 0;
                for (int j = 0; j < cell * cell; ++j) same += p.at(x * cell + j % cell, y * cell + j / cell) == v;
                if (same > most) {
                    most = same;
                    r.at(x, y) = v;
                    if (!p.part.empty()) r.part[size_t(y * r.w + x)] = p.part[size_t(py * p.w + px)];
                }
            }
            if (lit * 2 < cell * cell) r.at(x, y) = clear;
        }
    return r;
}

PoseFlow enlarged(const PoseFlow& f, int cell) {
    PoseFlow r;
    r.w = f.w * cell;
    r.h = f.h * cell;
    r.x.resize(size_t(r.w) * size_t(r.h));
    r.y.resize(r.x.size());
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x) {
            const float gx = std::clamp((float(x) + 0.5f) / float(cell) - 0.5f, 0.0f, float(f.w) - 1.001f);
            const float gy = std::clamp((float(y) + 0.5f) / float(cell) - 0.5f, 0.0f, float(f.h) - 1.001f);
            const int ix = int(gx), iy = int(gy);
            const float a = gx - float(ix), b = gy - float(iy);
            const size_t at = size_t(iy * f.w + ix), below = at + size_t(f.w), to = size_t(y * r.w + x);
            auto mean = [&](const std::vector<float>& v) {
                return float(cell) * ((v[at] * (1 - a) + v[at + 1] * a) * (1 - b) + (v[below] * (1 - a) + v[below + 1] * a) * b);
            };
            r.x[to] = mean(f.x);
            r.y[to] = mean(f.y);
        }
    return r;
}

} // namespace

// The dots of the smaller drawing each go to a dot of the other, the shortest
// ways and the same colour first; then again, each now also wanting to go as
// its neighbours do, so that a foot moves as one.
PoseWays match_poses(const PosePicture& a, const PosePicture& b, uint32_t clear, int cell, double other_colour,
                     double other_part) {
    if (cell > 1) {
        const PoseWays small = match_poses(reduced(a, clear, cell), reduced(b, clear, cell), clear, 1, other_colour, other_part);
        return {enlarged(small.there, cell), enlarged(small.back, cell)};
    }
    // A limb that is the same in both drawings stays where it is.
    const bool parts = !a.part.empty() && !b.part.empty();
    std::array<bool, 256> moves{};
    if (parts)
        for (size_t i = 0; i < a.px.size(); ++i)
            if (a.px[i] != b.px[i] || a.part[i] != b.part[i]) moves[a.part[i]] = moves[b.part[i]] = true;
    auto held = [&](const PosePicture& p, size_t i) { return parts && p.px[i] != clear && !moves[p.part[i]]; };
    std::vector<int> dots_a, dots_b;
    for (size_t i = 0; i < a.px.size(); ++i) {
        if (a.px[i] != clear && !held(a, i)) dots_a.push_back(int(i));
        if (b.px[i] != clear && !held(b, i)) dots_b.push_back(int(i));
    }
    if (dots_a.empty() || dots_b.empty()) return {still(a), still(b)};
    const bool swapped = dots_a.size() > dots_b.size();
    const std::vector<int>& few = swapped ? dots_b : dots_a;
    const std::vector<int>& many = swapped ? dots_a : dots_b;
    const PosePicture& few_picture = swapped ? b : a;
    const PosePicture& many_picture = swapped ? a : b;
    const int w = a.w, reach = std::max(a.w, a.h);

    auto hold = [&](PoseFlow& f, std::vector<char>& known, const PosePicture& p) {
        for (size_t i = 0; i < p.px.size(); ++i)
            if (held(p, i)) {
                f.x[i] = f.y[i] = 0.0f;
                known[i] = 1;
            }
    };

    PoseFlow flow = still(few_picture);
    std::vector<int> way;
    std::vector<std::vector<double>> cost(few.size(), std::vector<double>(many.size()));
    for (int round = 0; round < 4; ++round) {
        for (size_t i = 0; i < few.size(); ++i)
            for (size_t j = 0; j < many.size(); ++j) {
                const size_t from = size_t(few[i]), to = size_t(many[j]);
                const double dx = many[j] % w - few[i] % w, dy = many[j] / w - few[i] / w;
                const double ex = dx - double(flow.x[from]), ey = dy - double(flow.y[from]);
                const double far = dx * dx + dy * dy, apart = ex * ex + ey * ey;
                cost[i][j] = (round ? 0.35 * far + apart : far) + (few_picture.px[from] == many_picture.px[to] ? 0.0 : other_colour) +
                             (parts && few_picture.part[from] != many_picture.part[to] ? other_part : 0.0);
            }
        way = min_cost_assignment(cost);
        std::vector<char> known(few_picture.px.size(), 0);
        flow = still(few_picture);
        for (size_t i = 0; i < few.size(); ++i) {
            const size_t from = size_t(few[i]);
            const int to = many[size_t(way[i])];
            flow.x[from] = float(to % w - few[i] % w);
            flow.y[from] = float(to / w - few[i] / w);
            known[from] = 1;
        }
        smooth_flow(flow, known, few_picture, 2, false);
        hold(flow, known, few_picture);
        if (round == 3) smooth_flow(flow, known, few_picture, reach, true);
    }
    PoseFlow back = still(many_picture);
    std::vector<char> known(many_picture.px.size(), 0);
    for (size_t i = 0; i < few.size(); ++i) {
        const int to = many[size_t(way[i])];
        back.x[size_t(to)] = float(few[i] % w - to % w);
        back.y[size_t(to)] = float(few[i] / w - to / w);
        known[size_t(to)] = 1;
    }
    smooth_flow(back, known, many_picture, 2, false);
    hold(back, known, many_picture);
    smooth_flow(back, known, many_picture, reach, true);
    return swapped ? PoseWays{back, flow} : PoseWays{flow, back};
}

void pose_source(const PoseFlow& f, double u, double& x, double& y) {
    if (u <= 0.0) return;
    double sx = x, sy = y;
    for (int round = 0; round < 6; ++round) {
        const double gx = std::clamp(sx - 0.5, 0.0, f.w - 1.001), gy = std::clamp(sy - 0.5, 0.0, f.h - 1.001);
        const size_t at = size_t(int(gy) * f.w + int(gx)), below = at + size_t(f.w);
        const double a = gx - int(gx), b = gy - int(gy);
        auto mean = [&](const std::vector<float>& v) {
            return (double(v[at]) * (1 - a) + double(v[at + 1]) * a) * (1 - b) +
                   (double(v[below]) * (1 - a) + double(v[below + 1]) * a) * b;
        };
        const double nx = x - u * mean(f.x), ny = y - u * mean(f.y);
        sx = (sx + nx) / 2.0;
        sy = (sy + ny) / 2.0;
    }
    x = sx;
    y = sy;
}

namespace {

// The picture k times larger, its dots gone the part u of their way: worked
// out at each corner of the game's pixels, straight in between.
void bend(const PosePicture& p, const PoseFlow& flow, double u, uint32_t clear, int k, std::vector<uint32_t>& out) {
    std::vector<std::pair<double, double>> source(size_t(p.w + 1) * size_t(p.h + 1));
    for (int gy = 0; gy <= p.h; ++gy)
        for (int gx = 0; gx <= p.w; ++gx) {
            auto& s = source[size_t(gy * (p.w + 1) + gx)];
            s = {double(gx), double(gy)};
            pose_source(flow, u, s.first, s.second);
        }
    out.assign(size_t(p.w * k) * size_t(p.h * k), clear);
    for (int gy = 0; gy < p.h; ++gy)
        for (int gx = 0; gx < p.w; ++gx) {
            const auto& a = source[size_t(gy * (p.w + 1) + gx)];
            const auto& b = source[size_t(gy * (p.w + 1) + gx + 1)];
            const auto& c = source[size_t((gy + 1) * (p.w + 1) + gx)];
            const auto& d = source[size_t((gy + 1) * (p.w + 1) + gx + 1)];
            for (int j = 0; j < k; ++j)
                for (int i = 0; i < k; ++i) {
                    const double m = (i + 0.5) / k, n = (j + 0.5) / k;
                    const double sx = (a.first * (1 - m) + b.first * m) * (1 - n) + (c.first * (1 - m) + d.first * m) * n;
                    const double sy = (a.second * (1 - m) + b.second * m) * (1 - n) + (c.second * (1 - m) + d.second * m) * n;
                    const int px = int(std::floor(sx)), py = int(std::floor(sy));
                    out[size_t(gy * k + j) * size_t(p.w * k) + size_t(gx * k + i)] = px < 0 || px >= p.w || py < 0 || py >= p.h ? clear : p.at(px, py);
                }
        }
}

} // namespace

void blend_poses(const PosePicture& a, const PosePicture& b, const PoseWays& ways, double u, uint32_t clear, int k,
                 std::vector<uint32_t>& out) {
    constexpr double kFade = 0.2; // each side of half way
    const double mix = std::clamp((u - 0.5 + kFade) / (2.0 * kFade), 0.0, 1.0);
    if (mix >= 1.0) return bend(b, ways.back, 1.0 - u, clear, k, out);
    bend(a, ways.there, u, clear, k, out);
    if (mix <= 0.0) return;
    std::vector<uint32_t> next;
    bend(b, ways.back, 1.0 - u, clear, k, next);
    const uint32_t share = uint32_t(std::lround(mix * 256.0));
    for (size_t i = 0; i < out.size(); ++i) {
        const uint32_t v = out[i], w = next[i];
        if (v == w) continue;
        if (v == clear || w == clear) {
            if (mix >= 0.5) out[i] = w;
            continue;
        }
        uint32_t mean = 0;
        for (const int shift : {0, 8, 16})
            mean |= (((v >> shift & 0xFF) * (256 - share) + (w >> shift & 0xFF) * share) >> 8) << shift;
        out[i] = mean;
    }
}

} // namespace ae
