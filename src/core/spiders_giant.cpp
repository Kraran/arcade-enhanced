#include "core/spiders_giant.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kW = Spiders::kScreenWidth, kH = Spiders::kScreenHeight;
constexpr double kMiddle = 112.0;
constexpr double kThreadTop = 24.0;        // under the scores
constexpr int kTextsTop = 24, kTextsBottom = 247; // the texts' rows, untouched before...
constexpr int kCovers = 16;                // ...this picture
constexpr double kDown = 112.0;            // the end of the way down

// When the game starts on each of its pictures, in frames since the scene's
// first: the program always takes the same time. A picture is there when the
// next one is started.
constexpr std::array<int, Spiders::kGiantPictures + 2> kStarts = {118, 140, 162, 184, 206, 230, 251, 275, 296, 320, 329, 357, 385, 434, 482, 561, 638, 731, 827, 924, 1018, 1112};

double seen_at(int picture) { return (kStarts[size_t(picture + 1)] + kStarts[size_t(std::min(picture + 2, Spiders::kGiantPictures + 1))]) / 2.0; }

// Each size, in pixels, on the game's pictures.
struct Size {
    double at; // pictures, the middle of the time it is shown
    SpidersGiant::Look look;
};
const std::array<Size, 11>& sizes() {
    static const std::array<Size, 11> all = [] {
        auto pair = [](int k) { return (seen_at(k) + seen_at(k + 1)) / 2.0; };
        std::array<Size, 11> s = {{
            {pair(0), {3.5, 2.6, 141.5, -3, -0.6, -0.7, 1.5, 0, -1.0, 0.2, 0, 0.8, 1.7, 1.7, 1.7, 0.9, 0, 1.7, 0}},
            {pair(2), {5, 4, 140, -4.2, -0.8, -0.2, 2, 0.1, -1.3, 0.3, 0.5, 2, 2.7, 2.7, 2.7, 1.2, 0, 2.7, 0}},
            {pair(4), {10, 8, 138, -8, -1, -1, 4.2, 0.8, -2.2, 0.8, 1, 5, 5.6, 5.7, 5.7, 2.6, 0, 5.6, 0}},
            {pair(6), {15, 12, 137.5, -12, -2, -2.6, 4.4, 1, -3.4, -0.3, 1.5, 8, 8, 8.8, 9, 3.9, 0, 8.8, 0}},
            {pair(8), {21, 16.5, 136, -16, -3.1, -6, 4, 1.1, -4.8, -2.4, 2, 12, 8, 12, 13, 5.5, 1.3, 9, 0}},
            {pair(10), {40, 32, 136, -29.25, -4, -19, 1, 1.9, -8.7, -9.5, 3.4, 23, 8, 20, 22.75, 11.5, 2.5, 11, 0}},
            {pair(12), {56, 46, 136, -40, -5, -25, 2, 2.2, -10.5, -10.5, 4.6, 34, 8, 32, 34, 17.6, 2.7, 19, 0}},
            {pair(14), {96, 78, 120, -61, -7.25, -55.75, -15.25, 3, -15.5, -30.5, 6.7, 64, -3, 52, 54.5, 32.5, 4.5, 25, 1}},
            {seen_at(16), {150, 120, 128, -93, -10, -90, -41, 4.5, -21, -56, 10, 105, -30, 71, 84, 55.5, 6, 24, 1}},
            {seen_at(17), {249, 205, 95, -152, -17, -152, -61, 7, -36, -92, 17, 178, -58, 119, 126, 93.5, 9.6, 50, 1}},
            {seen_at(18), {290, 245, 112, -178, -20, -205, -105, 8, -42, -140, 20, 210, -105, 134, 141, 93.5, 9.6, 65, 1}},
        }};
        for (Size& k : s) { // on the body's scale
            SpidersGiant::Look& l = k.look;
            for (double* v : {&l.eye_out, &l.eye_in, &l.eye_top, &l.eye_end, &l.line, &l.pupil_x, &l.pupil_y, &l.pupil, &l.mouth, &l.mouth_top, &l.lip, &l.corner, &l.fang_x, &l.fang, &l.fang_top, &l.high})
                *v /= l.wide;
            l.wide = std::log(l.wide);
        }
        return s;
    }();
    return all;
}

// Through all the sizes, never back past one of them (Fritsch and Carlson).
template <class Get> double through(double t, Get&& get) {
    const auto& s = sizes();
    const size_t n = s.size();
    if (t <= s[0].at) return get(s[0].look);
    if (t >= s[n - 1].at) return get(s[n - 1].look);
    size_t i = 0;
    while (t > s[i + 1].at) ++i;
    auto slope = [&](size_t k) { return (get(s[k + 1].look) - get(s[k].look)) / (s[k + 1].at - s[k].at); };
    auto tangent = [&](size_t k) {
        if (k == 0 || k == n - 1) return 0.0;
        const double a = slope(k - 1), b = slope(k);
        if (a * b <= 0.0) return 0.0;
        const double ha = s[k].at - s[k - 1].at, hb = s[k + 1].at - s[k].at;
        return 3.0 * (ha + hb) / ((2.0 * hb + ha) / a + (hb + 2.0 * ha) / b);
    };
    const double h = s[i + 1].at - s[i].at, u = (t - s[i].at) / h, u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * get(s[i].look) + (u3 - 2 * u2 + u) * h * tangent(i) + (3 * u2 - 2 * u3) * get(s[i + 1].look) + (u3 - u2) * h * tangent(i + 1);
}

struct Point {
    double x = 0.0, y = 0.0;
};

// The left legs, from the body's middle, on its scale: spread, then folded.
constexpr int kJoints = 6;
constexpr std::array<std::array<Point, kJoints>, 3> kSpread = {{
    {{{-0.80, -0.38}, {-1.64, -0.80}, {-1.79, -0.60}, {-1.87, -0.35}, {-1.91, -0.24}, {-1.99, -0.22}}},
    {{{-0.90, -0.02}, {-1.68, -0.41}, {-1.79, -0.21}, {-1.87, 0.05}, {-1.91, 0.14}, {-2.01, 0.16}}},
    {{{-0.80, 0.46}, {-1.71, -0.02}, {-1.85, 0.27}, {-1.92, 0.46}, {-1.95, 0.53}, {-2.04, 0.54}}},
}};
constexpr std::array<std::array<Point, kJoints>, 3> kFolded = {{
    {{{-0.80, -0.34}, {-1.42, -0.95}, {-1.60, -0.66}, {-1.77, -0.39}, {-1.72, -0.26}, {-1.60, -0.11}}},
    {{{-0.90, 0.04}, {-1.47, -0.52}, {-1.63, -0.33}, {-1.80, 0.03}, {-1.75, 0.23}, {-1.61, 0.41}}},
    {{{-0.80, 0.50}, {-1.49, -0.20}, {-1.62, 0.00}, {-1.79, 0.34}, {-1.73, 0.54}, {-1.59, 0.70}}},
}};
constexpr std::array<Point, 4> kFrontSpread = {{{-0.62, 0.58}, {-1.18, 0.90}, {-0.87, 1.21}, {-0.72, 1.22}}};
constexpr std::array<Point, 4> kFrontFolded = {{{-0.62, 0.58}, {-1.09, 1.01}, {-0.42, 1.10}, {-0.395, 1.24}}};

// The eye and the mouth, in the box that holds them: arcs from a corner to the next.
constexpr std::array<Point, 6> kEyeOver = {{{0.0, 0.0}, {0.33, 0.03}, {0.60, 0.11}, {0.80, 0.27}, {0.95, 0.52}, {1.0, 1.0}}};
constexpr std::array<Point, 6> kEyeUnder = {{{1.0, 1.0}, {0.66, 0.985}, {0.42, 0.91}, {0.21, 0.74}, {0.06, 0.48}, {0.0, 0.0}}};
constexpr std::array<Point, 6> kMouthOver = {{{-1.0, 1.0}, {-0.985, 0.66}, {-0.90, 0.40}, {-0.69, 0.165}, {-0.40, 0.03}, {0.0, 0.0}}};
constexpr std::array<Point, 4> kWrinkle = {{{0.02, 0.63}, {0.09, 0.79}, {0.21, 0.93}, {0.37, 1.01}}};

template <class Points> void arc(const Points& p, std::vector<Point>& out) {
    constexpr int kSteps = 10;
    const int n = int(p.size());
    auto at = [&](int i) { return p[size_t(std::clamp(i, 0, n - 1))]; };
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < kSteps; ++k) {
            const double u = double(k) / kSteps, u2 = u * u, u3 = u2 * u;
            const Point a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
            auto mix = [&](double pa, double pb, double pc, double pd) { return 0.5 * (2 * pb + (pc - pa) * u + (2 * pa - 5 * pb + 4 * pc - pd) * u2 + (3 * pb - pa - 3 * pc + pd) * u3); };
            out.push_back({mix(a.x, b.x, c.x, d.x), mix(a.y, b.y, c.y, d.y)});
        }
    out.push_back(p.back());
}

// Fills shapes with soft edges: four lines to a pixel, each covered exactly.
class Pen {
public:
    Pen(int k, double middle_y, double scale, std::vector<uint32_t>& out) : k_(k), w_(kW * k), h_(kH * k), y_(middle_y), scale_(scale), out_(out) {}

    int top = 0; // the first line it may draw

    // Points on the body's scale; `mirror`: its right half.
    void fill(const std::vector<Point>& shape, uint32_t colour, bool mirror = false, double strength = 1.0) {
        placed_.clear();
        for (const Point& p : shape) placed_.push_back(place(p, mirror));
        paint(colour, strength);
    }
    // A leg, getting thinner; widths in pixels of the game.
    void limb(const std::vector<Point>& way, double from, double to, uint32_t colour, bool mirror, double strength = 1.0) {
        // Both sides, then round the joints: one shape, painted once.
        const size_t n = way.size();
        std::vector<Point> p(n), side(n);
        for (size_t i = 0; i < n; ++i) p[i] = place(way[i], mirror);
        for (size_t i = 0; i + 1 < n; ++i) {
            const double r0 = width(from, to, i, n), r1 = width(from, to, i + 1, n);
            const double dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y, l = std::hypot(dx, dy);
            if (l < 1e-6) continue;
            const double nx = -dy / l, ny = dx / l;
            // From one round end to the other.
            placed_.clear();
            constexpr int kRound = 6;
            for (int e = 0; e < 2; ++e)
                for (int s = 0; s <= kRound; ++s) {
                    const double a = 3.14159265358979 * s / kRound, c = std::cos(a) * (e ? -1.0 : 1.0), b = std::sin(a) * (e ? -1.0 : 1.0);
                    const Point& q = e ? p[i] : p[i + 1];
                    const double r = e ? r0 : r1;
                    placed_.push_back({q.x + (nx * c + dx / l * b) * r, q.y + (ny * c + dy / l * b) * r});
                }
            gather();
        }
        paint_gathered(colour, strength);
    }

private:
    Point place(const Point& p, bool mirror) const { return {(kMiddle + (mirror ? -p.x : p.x) * scale_) * k_, (y_ + p.y * scale_) * k_}; }
    double width(double from, double to, size_t i, size_t n) const { return (from + (to - from) * double(i) / double(n - 1)) * k_ / 2.0; }

    static constexpr int kLines = 4;
    struct Span {
        int line;
        double a, b;
    };
    // The spans of the shape in placed_, whichever way it turns (even and odd).
    void gather() {
        double y0 = 1e9, y1 = -1e9;
        for (const Point& p : placed_) {
            y0 = std::min(y0, p.y);
            y1 = std::max(y1, p.y);
        }
        const int first = std::max(top * kLines, int(std::floor(y0 * kLines))), last = std::min(h_ * kLines - 1, int(std::ceil(y1 * kLines)));
        for (int line = first; line <= last; ++line) {
            const double y = (line + 0.5) / kLines;
            cuts_.clear();
            for (size_t i = 0, j = placed_.size() - 1; i < placed_.size(); j = i++) {
                const Point &a = placed_[j], &b = placed_[i];
                if ((a.y <= y) != (b.y <= y)) cuts_.push_back(a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y));
            }
            std::sort(cuts_.begin(), cuts_.end());
            for (size_t c = 0; c + 1 < cuts_.size(); c += 2) {
                const double a = std::max(0.0, cuts_[c]), b = std::min(double(w_), cuts_[c + 1]);
                if (b > a) spans_.push_back({line, a, b});
            }
        }
    }
    void paint(uint32_t colour, double strength) {
        gather();
        paint_gathered(colour, strength);
    }
    void paint_gathered(uint32_t colour, double strength) {
        std::sort(spans_.begin(), spans_.end(), [](const Span& a, const Span& b) { return a.line != b.line ? a.line < b.line : a.a < b.a; });
        cover_.assign(size_t(w_) + 2, 0.0f);
        for (size_t i = 0; i < spans_.size();) {
            const int row = spans_[i].line / kLines;
            int from = w_, to = -1;
            for (; i < spans_.size() && spans_[i].line / kLines == row;) {
                // What touches on a line counts once.
                const int line = spans_[i].line;
                const double a = spans_[i].a;
                double b = spans_[i].b;
                for (++i; i < spans_.size() && spans_[i].line == line && spans_[i].a <= b; ++i) b = std::max(b, spans_[i].b);
                const int x0 = int(a), x1 = std::min(int(b), w_ - 1);
                from = std::min(from, x0);
                to = std::max(to, x1);
                // What it adds from a pixel to the next.
                cover_[size_t(x0)] += float(x0 + 1 - a);
                cover_[size_t(x0) + 1] += float(a - x0);
                cover_[size_t(x1)] -= float(x1 + 1 - b);
                cover_[size_t(x1) + 1] -= float(b - x1);
            }
            uint32_t* line = &out_[size_t(row) * size_t(w_)];
            const float full = float(256.0 / kLines * strength);
            float cover = 0.0f;
            cover_[size_t(to) + 1] = 0.0f;
            for (int x = from; x <= to; ++x) {
                cover += cover_[size_t(x)];
                cover_[size_t(x)] = 0.0f;
                const int part = std::clamp(int(cover * full + 0.5f), 0, 256);
                if (part >= 256) {
                    line[x] = colour;
                    continue;
                }
                uint32_t mixed = 0;
                for (int s = 0; s < 24; s += 8) mixed |= uint32_t(int(line[x] >> s & 0xFF) + ((int(colour >> s & 0xFF) - int(line[x] >> s & 0xFF)) * part) / 256) << s;
                line[x] = mixed;
            }
        }
        spans_.clear();
    }

    int k_, w_, h_;
    double y_, scale_;
    std::vector<uint32_t>& out_;
    std::vector<Point> placed_;
    std::vector<double> cuts_;
    std::vector<Span> spans_;
    std::vector<float> cover_;
};

} // namespace

void SpidersGiant::update(const Spiders& s) {
    const int picture = s.giant();
    if (picture < -1) {
        clock_ = -1.0;
        shown_ = -1;
        return;
    }
    if (clock_ < 0.0) { // it begins, or a state just loaded
        clock_ = picture < 0 ? 0.0 : kStarts[size_t(picture)];
        std::fill(behind_.begin(), behind_.end(), 0);
    } else {
        clock_ += 1.0;
        if (picture != shown_ && picture >= 0) { // the game's own time
            const double off = kStarts[size_t(picture)] - clock_;
            clock_ += std::abs(off) > 4.0 ? off : off / 4.0;
        }
    }
    shown_ = picture;
    if (picture >= kCovers) return;
    const std::vector<uint8_t>& now = s.picture();
    for (int y = 0; y < kH; ++y)
        if (y < kTextsTop || y >= kTextsBottom)
            for (int x = 0; x < kW; ++x) behind_[size_t(y * kW + x)] = Spiders::shade(now[size_t(y * kW + x)]);
}

SpidersGiant::Look SpidersGiant::look(double t) {
    Look l;
    for (double Look::*v : {&Look::wide, &Look::high, &Look::y, &Look::eye_out, &Look::eye_in, &Look::eye_top, &Look::eye_end, &Look::line, &Look::pupil_x, &Look::pupil_y, &Look::pupil, &Look::mouth,
                            &Look::mouth_top, &Look::lip, &Look::corner, &Look::fang_x, &Look::fang, &Look::fang_top, &Look::wrinkle})
        l.*v = through(t, [&](const Look& k) { return k.*v; });
    l.wide = std::exp(l.wide);
    // Down its thread, slower and slower at the end.
    if (t < kDown) {
        constexpr double kSlows = 30.0, kFrom = 20.0;
        const double speed = (sizes()[0].look.y - kFrom) / (kDown - kSlows / 2.0), left = kDown - t;
        l.y -= left > kSlows ? speed * (left - kSlows / 2.0) : speed * left * left / (2.0 * kSlows);
    }
    // Then its mouth takes all.
    if (const double past = t - sizes().back().at; past > 0.0) {
        const double more = past * past * 0.00012;
        l.mouth_top -= more;
        l.eye_top -= more;
        l.eye_end -= more;
        l.pupil_y -= more;
        l.lip += more;
        l.corner += more;
        l.fang_top += more;
    }
    return l;
}

double SpidersGiant::legs(double t) {
    // One picture spread, the next folded; on its thread they sway a little.
    const double first = seen_at(1);
    if (t < first) {
        const double still = std::clamp((first - t) / 20.0, 0.0, 1.0);
        return 1.0 - 0.35 * still * (0.5 - 0.5 * std::cos((first - t) * 0.13));
    }
    int k = 1;
    while (k + 1 < Spiders::kGiantPictures && t > seen_at(k + 1)) ++k;
    if (k + 1 >= Spiders::kGiantPictures) return 0.0;
    const double u = 0.5 - 0.5 * std::cos((t - seen_at(k)) / (seen_at(k + 1) - seen_at(k)) * 3.14159265358979);
    return k % 2 ? 1.0 - u : u;
}

void SpidersGiant::draw(double ago, int k, std::vector<uint32_t>& out) const {
    const int ow = kW * k, oh = kH * k;
    out.resize(size_t(ow) * size_t(oh));
    for (int y = 0; y < kH; ++y) {
        uint32_t* row = &out[size_t(y * k) * size_t(ow)];
        for (int x = 0; x < kW; ++x) std::fill_n(row + x * k, k, behind_[size_t(y * kW + x)]);
        for (int j = 1; j < k; ++j) std::copy_n(row, ow, row + j * ow);
    }
    const double t = std::max(0.0, clock_ - ago);
    const Look l = look(t);
    const uint32_t kSkin = Spiders::shade(5), kThread = Spiders::shade(3), kWhite = Spiders::shade(7);

    // Its thread, two threads of dots in turn, going down with it.
    const double hangs = l.y - l.high * l.wide * 0.98;
    for (int y = int(kThreadTop * k); y < std::min(oh, int(std::lround(hangs * k))); ++y) {
        const int turn = int(std::floor(hangs - (y + 0.5) / k)) & 1;
        std::fill_n(&out[size_t(y) * size_t(ow) + size_t((int(kMiddle) - turn) * k)], k, kThread);
    }

    Pen pen(k, l.y, l.wide, out);
    pen.top = t < kDown ? int(kThreadTop * k) : 0; // it comes from behind the scores
    std::vector<Point> shape;

    const double fold = legs(t);
    const double thick = std::max(1.0, 0.08 * l.wide), thin = std::max(0.9, 0.04 * l.wide);
    for (const bool right : {false, true}) {
        std::array<Point, kJoints> leg;
        for (size_t n = 0; n < kSpread.size(); ++n) {
            for (size_t j = 0; j < leg.size(); ++j) leg[j] = {std::lerp(kSpread[n][j].x, kFolded[n][j].x, fold), std::lerp(kSpread[n][j].y, kFolded[n][j].y, fold)};
            pen.limb({leg.begin(), leg.end()}, thick, thin, kSkin, right);
        }
        std::vector<Point> front;
        for (size_t j = 0; j < kFrontSpread.size(); ++j) front.push_back({std::lerp(kFrontSpread[j].x, kFrontFolded[j].x, fold), std::lerp(kFrontSpread[j].y, kFrontFolded[j].y, fold)});
        pen.limb(front, thick, thin, kSkin, right);
    }

    constexpr int kRound = 160;
    for (int i = 0; i < kRound; ++i) shape.push_back({std::cos(6.283185307 * i / kRound), std::sin(6.283185307 * i / kRound) * l.high});
    pen.fill(shape, kSkin);

    auto boxed = [&](const auto& points, double in) {
        std::vector<Point> p;
        const double x0 = l.eye_out + in, x1 = l.eye_in - in, y0 = l.eye_top + in, y1 = l.eye_end - in;
        for (const Point& q : points) p.push_back({x0 + (x1 - x0) * q.x, y0 + (y1 - y0) * q.y});
        return p;
    };
    auto eye = [&](double in) {
        shape.clear();
        arc(boxed(kEyeOver, in), shape);
        arc(boxed(kEyeUnder, in), shape);
    };
    for (const bool right : {false, true}) {
        eye(0.0);
        pen.fill(shape, 0, right);
        eye(l.line);
        pen.fill(shape, kWhite, right);
        if (l.pupil > 0.0) { // within the outline
            shape.clear();
            const double edge = l.eye_in - l.line * 0.5;
            for (int i = 0; i < 40; ++i) shape.push_back({std::min(edge, l.pupil_x + l.pupil * std::cos(6.283185307 * i / 40)), l.pupil_y + l.pupil * std::sin(6.283185307 * i / 40)});
            pen.fill(shape, 0, right);
        }
        if (l.wrinkle > 0.0) {
            shape.clear();
            arc(boxed(kWrinkle, -l.line * 0.4), shape);
            const double fine = std::max(0.7, l.wide * 0.009);
            pen.limb(shape, fine, fine, 0, right, l.wrinkle);
        }
    }

    // The mouth, its lower lip rounded; the fangs stand on it.
    auto lip = [&](double x) { return l.lip + (l.corner - l.lip) * x * x / (l.mouth * l.mouth); };
    std::vector<Point> half;
    for (const Point& q : kMouthOver) half.push_back({q.x * l.mouth, l.mouth_top + (l.corner - l.mouth_top) * q.y});
    shape.clear();
    arc(half, shape);
    for (size_t i = shape.size() - 1; i-- > 0;) shape.push_back({-shape[i].x, shape[i].y});
    for (int i = 1; i < 24; ++i) {
        const double x = l.mouth * (1.0 - i / 12.0);
        shape.push_back({x, lip(x)});
    }
    pen.fill(shape, 0);
    if (l.fang > 0.0)
        for (const bool right : {false, true}) {
            const double base = lip(l.fang_x), rise = base - l.fang_top;
            const double x = -l.fang_x, w = l.fang;
            pen.fill({{x - w, base}, {x - w * 0.55, base - rise * 0.5}, {x - w * 0.12, l.fang_top}, {x + w * 0.12, l.fang_top}, {x + w * 0.55, base - rise * 0.5}, {x + w, base}}, kWhite, right);
        }
}

} // namespace ae
