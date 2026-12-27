#include "core/mooncrst_plate.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ae {

namespace {

// The plate seen from the front, in its own units.
constexpr float kW = 212.0f, kH = 84.0f;
constexpr float kGlassX0 = 14.0f, kGlassY0 = 26.6f, kGlassX1 = 197.8f, kGlassY1 = 75.8f, kGlassR = 1.8f;
constexpr float kLampX = 162.0f, kLampStep = 15.0f, kLampY = 14.5f;
constexpr float kCell = 2.3f; // a dot of a stage
constexpr float kLabelX = 12.0f, kLabelY = 8.2f, kLabelSize = 1.25f;
constexpr int kSamples = 4; // per pixel and per axis

using Colour = std::array<float, 3>;
constexpr Colour kInk{0, 0, 0}, kMetal{146, 145, 155}, kLight{176, 175, 184}, kShade{98, 97, 107};
constexpr Colour kGlass{5, 14, 40}, kGrid{12, 30, 70}, kStreak{190, 215, 255};
constexpr Colour kLampOff{58, 60, 66}, kLampOn{88, 196, 62}, kLampLost{255, 62, 0}, kStageLost{74, 34, 40};
constexpr Colour kEdge{150, 225, 255};

Colour mix(const Colour& a, const Colour& b, float t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

bool in_round(float x, float y, float x0, float y0, float x1, float y1, float r) {
    if (x < x0 || x > x1 || y < y0 || y > y1) return false;
    const float dx = std::max({x0 + r - x, x - (x1 - r), 0.0f}), dy = std::max({y0 + r - y, y - (y1 - r), 0.0f});
    return dx * dx + dy * dy <= r * r;
}

bool in_ellipse(float x, float y, float cx, float cy, float rx, float ry) {
    const float dx = (x - cx) / rx, dy = (y - cy) / ry;
    return dx * dx + dy * dy <= 1.0f;
}

bool in_glass(float x, float y) { return in_round(x, y, kGlassX0, kGlassY0, kGlassX1, kGlassY1, kGlassR); }

// The flat reflection on the glass, two slanted bands.
bool in_streak(float x, float y) {
    const float d = kGlassX1 - x - 20.0f * (y - kGlassY0) / (kGlassY1 - kGlassY0);
    return (d >= 22.0f && d <= 30.0f) || (d >= 33.0f && d <= 35.5f);
}
constexpr float kStreakShare = 0.10f;

Colour glass_at(float x, float y) {
    const float gx = std::fmod(x - kGlassX0, 9.0f), gy = std::fmod(y - kGlassY0, 8.2f);
    const bool line = (x > kGlassX0 + 1 && (gx < 0.16f || gx > 8.84f)) || (y > kGlassY0 + 1 && (gy < 0.16f || gy > 8.04f));
    const Colour c = line ? kGrid : kGlass;
    return in_streak(x, y) ? mix(c, kStreak, kStreakShare) : c;
}

// The label's letters, as "missile-bank" on the bezel: square strokes, one
// foot heavier. Capitals' height 0 to 9, small letters from 3.5.
struct Stroke {
    float x0, y0, x1, y1;
};
struct Letter {
    char32_t code;
    float width;
    std::vector<Stroke> strokes;
    Stroke foot; // a filled box
};

const std::vector<Letter>& letters() {
    static const std::vector<Letter> all = [] {
        const std::vector<Stroke> e{{0, 9, 4.5f, 9}, {0, 3.5f, 0, 9}, {0, 3.5f, 4.5f, 3.5f}, {4.5f, 3.5f, 4.5f, 6.2f}, {0, 6.2f, 4.5f, 6.2f}};
        const std::vector<Stroke> a{{0, 3.5f, 4.5f, 3.5f}, {4.5f, 3.5f, 4.5f, 9}, {0, 6.2f, 4.5f, 6.2f}, {0, 6.2f, 0, 9}, {0, 9, 4.5f, 9}};
        const std::vector<Stroke> p{{0, 3.5f, 0, 10.6f}, {0, 3.5f, 4.5f, 3.5f}, {4.5f, 3.5f, 4.5f, 9}, {0, 9, 4.5f, 9}};
        std::vector<Stroke> e_acute = e;
        e_acute.push_back({2.2f, 0.7f, 3.4f, 0.7f});
        const Stroke left{-1.35f, 5.8f, 1.35f, 9.85f}, right{3.15f, 5.8f, 5.85f, 9.85f};
        return std::vector<Letter>{
            {U'a', 7.6f, a, right},
            {U'c', 7.6f, {{0, 3.5f, 4.5f, 3.5f}, {0, 3.5f, 0, 9}, {0, 9, 4.5f, 9}}, left},
            {U'e', 7.6f, e, left},
            {U'\u00E9', 7.6f, e_acute, left},
            {U'f', 6.4f, {{1, 0, 1, 9}, {1, 0, 4, 0}, {0, 3.5f, 4, 3.5f}}, {-0.35f, 6, 2.35f, 9.85f}},
            {U'g', 7.6f, {{0, 3.5f, 4.5f, 3.5f}, {0, 3.5f, 0, 8}, {0, 8, 4.5f, 8}, {4.5f, 3.5f, 4.5f, 10.6f}, {0.5f, 10.6f, 4.5f, 10.6f}}, {3.15f, 5.8f, 5.85f, 9}},
            {U'h', 7.6f, {{0, 0, 0, 9}, {0, 3.5f, 4.5f, 3.5f}, {4.5f, 3.5f, 4.5f, 9}}, left},
            {U'i', 3.4f, {{0, 3.5f, 0, 9}, {0, 0.9f, 0, 1.1f}}, left},
            {U'k', 7.4f, {{0, 0, 0, 9}, {0, 6.2f, 3, 6.2f}, {3, 3.5f, 3, 6.2f}, {4.3f, 6.2f, 4.3f, 9}, {3, 6.2f, 4.3f, 6.2f}}, left},
            {U'o', 7.6f, {{0, 3.5f, 4.5f, 3.5f}, {0, 3.5f, 0, 9}, {4.5f, 3.5f, 4.5f, 9}, {0, 9, 4.5f, 9}}, left},
            {U'r', 6.4f, {{0, 3.5f, 0, 9}, {0, 3.5f, 3.6f, 3.5f}}, left},
            {U's', 7.6f, {{0, 3.5f, 4.5f, 3.5f}, {0, 3.5f, 0, 6.2f}, {0, 6.2f, 4.5f, 6.2f}, {4.5f, 6.2f, 4.5f, 9}, {0, 9, 4.5f, 9}}, {3.15f, 6.4f, 5.85f, 9.85f}},
            {U't', 6.6f, {{1, 0.8f, 1, 9}, {0, 3.5f, 3.8f, 3.5f}, {1, 9, 3.8f, 9}}, {-0.35f, 5.8f, 2.35f, 9.85f}},
            {U'u', 7.6f, {{0, 3.5f, 0, 9}, {0, 9, 4.5f, 9}, {4.5f, 3.5f, 4.5f, 9}}, right},
            {U'z', 7.6f, {{0, 3.5f, 4.5f, 3.5f}, {4.5f, 3.5f, 4.5f, 6.2f}, {0, 6.2f, 4.5f, 6.2f}, {0, 6.2f, 0, 9}, {0, 9, 4.5f, 9}}, left},
            // Russian: "ракета".
            {U'\u0430', 7.6f, a, right},
            {U'\u0435', 7.6f, e, left},
            {U'\u043A', 7.4f, {{0, 3.5f, 0, 9}, {0, 6.2f, 3, 6.2f}, {3, 3.5f, 3, 6.2f}, {4.3f, 6.2f, 4.3f, 9}, {3, 6.2f, 4.3f, 6.2f}}, left},
            {U'\u0440', 7.6f, p, left},
            {U'\u0442', 6.6f, {{0, 3.5f, 4.6f, 3.5f}, {2.3f, 3.5f, 2.3f, 9}}, {0.95f, 5.8f, 3.65f, 9.85f}},
        };
    }();
    return all;
}

// The label's characters, in small letters (the few alphabets above).
std::u32string small_letters(const std::string& s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i]);
        char32_t v = c;
        size_t n = 1;
        if (c >= 0xC0 && c < 0xE0 && i + 1 < s.size()) {
            v = char32_t(c & 0x1F) << 6 | char32_t(uint8_t(s[i + 1]) & 0x3F);
            n = 2;
        }
        if (v >= U'A' && v <= U'Z') v += 32;
        else if (v == 0xC9) v = 0xE9;               // É
        else if (v >= 0x410 && v <= 0x42F) v += 32; // А to Я
        out.push_back(v);
        i += n;
    }
    return out;
}

const Letter* letter(char32_t c) {
    for (const Letter& l : letters())
        if (l.code == c) return &l;
    return nullptr;
}

using Matrix = std::array<double, 9>;

// The perspective that puts the plate (0..kW, 0..kH) on these four places:
// top left, top right, bottom right, bottom left.
Matrix perspective(const std::array<std::array<double, 2>, 4>& q) {
    const double dx1 = q[1][0] - q[2][0], dx2 = q[3][0] - q[2][0], sx = q[0][0] - q[1][0] + q[2][0] - q[3][0];
    const double dy1 = q[1][1] - q[2][1], dy2 = q[3][1] - q[2][1], sy = q[0][1] - q[1][1] + q[2][1] - q[3][1];
    const double det = dx1 * dy2 - dx2 * dy1;
    const double g = (sx * dy2 - dx2 * sy) / det, h = (dx1 * sy - sx * dy1) / det;
    const double w = double(kW), t = double(kH);
    return {(q[1][0] - q[0][0] + g * q[1][0]) / w, (q[3][0] - q[0][0] + h * q[3][0]) / t, q[0][0],
            (q[1][1] - q[0][1] + g * q[1][1]) / w, (q[3][1] - q[0][1] + h * q[3][1]) / t, q[0][1],
            g / w, h / t, 1.0};
}

Matrix inverse(const Matrix& m) { // up to a factor, which a perspective ignores
    return {m[4] * m[8] - m[5] * m[7], m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
            m[5] * m[6] - m[3] * m[8], m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
            m[3] * m[7] - m[4] * m[6], m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
}

std::array<double, 2> through(const Matrix& m, double x, double y) {
    const double w = m[6] * x + m[7] * y + m[8];
    return {(m[0] * x + m[1] * y + m[2]) / w, (m[3] * x + m[4] * y + m[5]) / w};
}

} // namespace

StagePlate::StagePlate(float scale, bool narrow, std::array<Dots, 3> stages)
    : scale_(std::max(scale, 0.05f)), stages_(std::move(stages)) {
    // The wall's own lines: from under "missile-bank B" to above the lever's
    // recess, a little taller to the right, where the wall comes closer.
    constexpr double x0 = 1394, x1 = 1553;
    const double xr = double(right(narrow)), t = (xr - x0) / (x1 - x0);
    to_bezel_ = perspective({{{x0, 592}, {xr, 592 + 76 * t}, {xr, 674 + 83 * t}, {x0, 674}}});
    to_wall_ = inverse(to_bezel_);
    float dots = 0.0f;
    for (const Dots& d : stages_) dots += float(d.w) * kCell;
    const float gap = (kGlassX1 - kGlassX0 - dots) / 4.0f;
    float x = kGlassX0 + gap;
    for (size_t i = 0; i < 3; ++i) {
        stage_x_[i] = x;
        x += float(stages_[i].w) * kCell + gap;
    }
}

// The part x0..x1, y0..y1 of the plate, on screen: `at` gives the colour of
// a place, the mean of kSamples x kSamples of them makes a pixel.
template <class F> StagePlate::Picture StagePlate::render(float x0, float y0, float x1, float y1, F&& at) const {
    double l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    for (const auto& [x, y] : {std::pair{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}) {
        const auto p = through(to_bezel_, double(x), double(y));
        l = std::min(l, p[0]);
        r = std::max(r, p[0]);
        t = std::min(t, p[1]);
        b = std::max(b, p[1]);
    }
    const double k = double(scale_);
    Picture out;
    out.x = int(std::floor(l * k)) - 1; // one clear pixel all round, for the filtering
    out.y = int(std::floor(t * k)) - 1;
    out.w = int(std::ceil(r * k)) + 1 - out.x;
    out.h = int(std::ceil(b * k)) + 1 - out.y;
    out.argb.assign(size_t(out.w) * size_t(out.h), 0);
    constexpr float share = 1.0f / float(kSamples * kSamples);
    workers_.run(out.h, [&](int y) {
        for (int x = 0; x < out.w; ++x) {
            float cr = 0, cg = 0, cb = 0, ca = 0;
            for (int j = 0; j < kSamples; ++j)
                for (int i = 0; i < kSamples; ++i) {
                    const auto p = through(to_wall_, (double(out.x + x) + (i + 0.5) / kSamples) / k,
                                           (double(out.y + y) + (j + 0.5) / kSamples) / k);
                    const float u = float(p[0]), v = float(p[1]);
                    if (u < x0 || u > x1 || v < y0 || v > y1) continue;
                    const Rgba c = at(u, v);
                    cr += c.r * c.a;
                    cg += c.g * c.a;
                    cb += c.b * c.a;
                    ca += c.a;
                }
            if (ca <= 0.0f) continue;
            auto byte = [](float v) { return uint32_t(std::clamp(int(std::lround(v)), 0, 255)); };
            const uint32_t a = byte(ca * share * 255.0f);
            out.argb[size_t(y) * size_t(out.w) + size_t(x)] = a << 24 | std::min(a, byte(cr * share)) << 16 |
                                                              std::min(a, byte(cg * share)) << 8 | std::min(a, byte(cb * share));
        }
    });
    return out;
}

bool StagePlate::can_write(const std::string& label) {
    const std::u32string text = small_letters(label);
    return std::all_of(text.begin(), text.end(), [](char32_t c) { return letter(c) != nullptr; });
}

StagePlate::Picture StagePlate::base(const std::string& label) const {
    std::vector<Stroke> ink;
    float x = kLabelX;
    for (const char32_t c : small_letters(label)) {
        const Letter* l = letter(c);
        if (!l) continue;
        auto put = [&](const Stroke& s, float t) {
            ink.push_back({x + (s.x0 - t) * kLabelSize, kLabelY + (s.y0 - t) * kLabelSize, x + (s.x1 + t) * kLabelSize,
                           kLabelY + (s.y1 + t) * kLabelSize});
        };
        for (const Stroke& s : l->strokes) put(s, 0.85f);
        put(l->foot, 0.0f);
        x += l->width * kLabelSize;
    }
    auto solid = [](const Colour& c) { return Rgba{c[0], c[1], c[2], 1.0f}; };
    return render(0, 0, kW, kH, [&](float u, float v) -> Rgba {
        if (in_glass(u, v)) return solid(glass_at(u, v));
        if (in_round(u, v, 8, 23, kW - 12, kH - 6, 2.5f)) return solid(kInk); // the recess: a step at the left and the top
        for (int i = 0; i < 3; ++i) {
            const float cx = kLampX + kLampStep * float(i);
            if (in_ellipse(u, v, cx, kLampY, 4.0f, 3.2f)) return solid(kLampOff);
            if (in_ellipse(u, v, cx, kLampY, 5.6f, 4.6f)) return solid(kInk);
        }
        for (const Stroke& s : ink)
            if (u >= s.x0 && u <= s.x1 && v >= s.y0 && v <= s.y1) return solid(kInk);
        if (in_round(u, v, 1.8f, 4.8f, kW - 5.8f, kH - 1.8f, 2.6f)) {
            if (v > 5.15f && v < 6.05f && u > 5 && u < kW - 9) return solid(kLight);
            return solid(kMetal);
        }
        if (in_round(u, v, 0, 3, kW - 4, kH, 4)) return solid(kInk);
        // Its thickness, seen above and at the right, as the missile banks'.
        if (in_round(u, v, 4.5f, 1.5f, kW - 1.5f, kH - 4.5f, 2.8f)) return solid(kShade);
        if (in_round(u, v, 3, 0, kW, kH - 3, 4)) return solid(kInk);
        return {};
    });
}

StagePlate::Picture StagePlate::stage(int index, Look look) const {
    const Dots& d = stages_[size_t(index)];
    const float x0 = stage_x_[size_t(index)], y0 = (kGlassY0 + kGlassY1 - float(d.h) * kCell) / 2;
    const float lx = kLampX + kLampStep * float(index);
    constexpr float kHalo = 2.0f; // cells around the stage that its light reaches
    auto dot = [&](int i, int j) { return i < 0 || j < 0 || i >= d.w || j >= d.h ? kNone : d.rgb[size_t(j * d.w + i)]; };
    auto rgb = [](uint32_t c) { return Colour{float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; };
    auto at = [&](float u, float v) -> Rgba {
        if (look != Look::Waiting && in_ellipse(u, v, lx, kLampY, 4.0f, 3.2f)) {
            Colour c = look == Look::Docked ? kLampOn : kLampLost;
            if (in_ellipse(u, v, lx - 1.3f, kLampY - 1.55f, 1.0f, 0.65f)) c = mix(c, {255, 255, 255}, 0.82f);
            return {c[0], c[1], c[2], 1.0f};
        }
        if (!in_glass(u, v)) return {};
        const float cx = (u - x0) / kCell, cy = (v - y0) / kCell;
        const int i = int(std::floor(cx)), j = int(std::floor(cy));
        if (i < -int(kHalo) || j < -int(kHalo) || i >= d.w + int(kHalo) || j >= d.h + int(kHalo)) return {};
        if (const uint32_t p = dot(i, j); p != kNone) {
            Colour c = look == Look::Docked ? rgb(p) : look == Look::Waiting ? mix(kGlass, rgb(p), 0.36f) : kStageLost;
            if (in_streak(u, v)) c = mix(c, kStreak, kStreakShare);
            return {c[0], c[1], c[2], 1.0f};
        }
        if (look != Look::Docked) return {};
        // A soft light around the dots lit.
        Colour c{0, 0, 0};
        float sum = 0.0f;
        for (int y = j - 2; y <= j + 2; ++y)
            for (int x = i - 2; x <= i + 2; ++x) {
                const uint32_t p = dot(x, y);
                if (p == kNone) continue;
                const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
                const float w = std::max(0.0f, 1.0f - (dx * dx + dy * dy) / (kHalo * kHalo));
                const Colour q = rgb(p);
                for (size_t n = 0; n < 3; ++n) c[n] += q[n] * w * w;
                sum += w * w;
            }
        if (sum <= 0.0f) return {};
        return {c[0] / sum, c[1] / sum, c[2] / sum, std::min(0.5f, sum * 0.13f)};
    };
    return render(std::min(x0 - kHalo * kCell, lx - 4.0f), kLampY - 3.2f,
                  std::max(x0 + (float(d.w) + kHalo) * kCell, lx + 4.0f), kGlassY1, at);
}

StagePlate::Picture StagePlate::edge() const {
    constexpr float t = 1.6f;
    return render(kGlassX0, kGlassY0, kGlassX1, kGlassY1, [](float u, float v) -> Rgba {
        if (!in_glass(u, v) || in_round(u, v, kGlassX0 + t, kGlassY0 + t, kGlassX1 - t, kGlassY1 - t, 0.6f)) return {};
        return {kEdge[0], kEdge[1], kEdge[2], 1.0f};
    });
}

} // namespace ae
