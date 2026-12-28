// The bezel spider's looks (see bezel_spider.h): shapes, colours, hairs, light.
//
// Seen straight from the front, so each pixel is one line along z: the legs are
// tubes met exactly, the body two surfaces cut in triangles. Drawn `ss` times
// larger, lit once per point, then the hairs, then reduced. The light comes
// from the top left, as on the bezel's relief.

#include "core/bezel_spider.h"

#include <cmath>
#include <functional>
#include <utility>

namespace ae {

using namespace spider;

float spider::noise(Vec p) {
    auto lattice = [](int x, int y, int z) {
        return float(scramble(uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u) >> 8) / 16777216.0f;
    };
    const int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z));
    auto soft = [](float t) { return t * t * (3 - 2 * t); };
    const float a = soft(p.x - float(x)), b = soft(p.y - float(y)), c = soft(p.z - float(z));
    auto plane = [&](int k) {
        return mix(mix(lattice(x, y, k), lattice(x + 1, y, k), a), mix(lattice(x, y + 1, k), lattice(x + 1, y + 1, k), a), b);
    };
    return mix(plane(z), plane(z + 1), c);
}

namespace {

// From life: a house spider, a cross spider and a malmignatte of 10 to 15 mm,
// shown at sizes that make them look alike in weight.
const SpiderBuild kBuilds[kSpiderKinds] = {
    {6.4f, 2.35f, 1.5f, 8.6f, 2.75f, 2.5f, {33, 30, 27, 34}, 0.50f, 0.66f, 3.0f, 10.25f, 28},
    {5.6f, 2.25f, 1.5f, 10.2f, 4.35f, 3.9f, {24, 22, 15.5f, 22}, 0.62f, 0.68f, 3.2f, 12.6f, 18},
    {4.6f, 1.8f, 1.2f, 8.8f, 3.7f, 3.9f, {27, 19, 14, 24}, 0.40f, 0.68f, 3.3f, 12.9f, 20},
};
struct Fur {
    float per_mm, leg, belly_n, belly; // hairs on a leg, their length, hairs on the abdomen, their length
};
const Fur kFur[kSpiderKinds] = {{15, 0.95f, 2600, 0.85f}, {14, 0.85f, 2400, 0.6f}, {7, 0.35f, 500, 0.3f}};

constexpr std::array<float, 4> kHipAngle = {34, 68, 108, 146}, kFootAngle = {27, 60, 112, 152}; // degrees from the front
// A leg after its hip, in leg lengths: femur, patella, tibia, metatarsus, tarsus.
constexpr std::array<float, 5> kLeg = {0.27f, 0.10f, 0.23f, 0.24f, 0.13f};

const Vec kSun = unit({-0.42f, -0.62f, 0.80f});
const Vec kSky{0.30f, 0.33f, 0.38f};

float to_linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
Vec colour(int rgb) {
    return {to_linear(float(rgb >> 16 & 255) / 255.0f), to_linear(float(rgb >> 8 & 255) / 255.0f), to_linear(float(rgb & 255) / 255.0f)};
}

// ---------------------------------------------------------------- colours

float fractal(Vec p) { return noise(p) * 0.5f + noise(p * 2.1f) * 0.27f + noise(p * 4.3f) * 0.15f + noise(p * 8.7f) * 0.08f; }

// The cephalothorax; u from its back (0) to the eyes (1).
Vec head_colour(SpiderKind k, float u, Vec p, float half_width) {
    if (k == SpiderKind::Widow) return colour(0x0b0909);
    const float side = std::fabs(p.y) / half_width, n = fractal(p * 1.7f);
    if (k == SpiderKind::House) { // two dark bands, rayed
        const float rays = 0.5f + 0.5f * std::sin(std::atan2(p.y, p.x + 0.6f) * 11);
        float band = ease(0.22f, 0.36f, side + (n - 0.5f) * 0.25f) * (1 - ease(0.66f, 0.8f, side + (n - 0.5f) * 0.2f));
        band *= (0.65f + 0.35f * rays) * (1 - ease(0.78f, 0.95f, u) * 0.4f);
        return mix(mix(colour(0x7a5836), colour(0x5c4026), n), colour(0x20140a), band * 0.92f);
    }
    const float band = std::max(1 - ease(0.10f, 0.24f, side), ease(0.62f, 0.85f, side + (n - 0.5f) * 0.3f) * 0.9f);
    return mix(mix(colour(0xa58a62), colour(0x7d6240), n), colour(0x37240f), band * 0.8f);
}

float spot(float x, float y, float a, float b) { return 1 - ease(0.55f, 1.1f, std::sqrt(x * x / (a * a) + y * y / (b * b))); }

// The abdomen; u from front (0) to spinnerets (1), `up` 1 on its back, -1 under it.
Vec belly_colour(SpiderKind k, float u, float up, Vec p, float half_width) {
    const float n = fractal(p * 1.6f + Vec{9, 3, 1}), m = noise(p * 5.0f);
    const float s = p.y / half_width, side = std::fabs(s);
    if (k == SpiderKind::Widow) { // red spots, and the hourglass underneath
        const float e = (noise(p * 3.0f) - 0.5f) * 0.25f, v = u + e * 0.1f;
        float red = 0;
        if (up > 0) {
            red = std::max({spot(v - 0.16f, s + e * 0.3f, 0.045f, 0.26f), spot(v - 0.40f, s + e * 0.25f, 0.07f, 0.15f),
                            spot(v - 0.60f, s + e * 0.25f, 0.055f, 0.12f), spot(v - 0.77f, s + e * 0.2f, 0.05f, 0.10f),
                            spot(v - 0.38f, side + e * 0.3f - 0.56f, 0.06f, 0.13f), spot(v - 0.60f, side + e * 0.3f - 0.50f, 0.05f, 0.11f)});
        } else if (u > 0.36f && u < 0.68f) {
            const float w = 0.10f + std::fabs(u - 0.52f) * 1.5f;
            red = 1 - ease(w * 0.85f, w, side);
        }
        return mix(colour(0x080607), colour(0xb3160c), red);
    }
    if (k == SpiderKind::House) { // mottled, a rusty stripe, then pale chevrons
        Vec c = mix(colour(0x46341f), colour(0x1f150c), ease(0.3f, 0.7f, n));
        c = mix(c, colour(0x7d6545), ease(0.6f, 0.8f, m) * 0.4f);
        const float stripe = (1 - ease(0.10f, 0.24f, side + (m - 0.5f) * 0.12f)) * (1 - ease(0.35f, 0.55f, u));
        float chevron = 0;
        for (int i = 0; i < 5; ++i) {
            const float f = float(i), d = u - (0.40f + f * 0.115f - side * 0.13f + (m - 0.5f) * 0.03f);
            chevron = std::max(chevron, (1 - ease(0.018f, 0.05f, std::fabs(d))) * (1 - ease(0.35f - 0.03f * f, 0.62f - 0.05f * f, side)) *
                                            ease(0.02f, 0.10f, side + 0.03f));
        }
        c = mix(c, colour(0x74492a), stripe * 0.6f);
        c = mix(c, colour(0x9a7f56), chevron * 0.55f * (0.4f + 0.9f * n));
        return up < 0 ? mix(c, colour(0x6d573b), 0.6f * sat(-up * 2)) : c;
    }
    // The cross spider: a scalloped leaf edged in cream, and its white cross.
    Vec c = mix(colour(0xa8642c), colour(0x6e3a16), ease(0.25f, 0.75f, n));
    c = mix(c, colour(0xc99a5c), ease(0.6f, 0.85f, m) * 0.35f);
    const float edge = (0.66f - 0.52f * ease(0.25f, 1.0f, u)) * (1 + 0.13f * std::sin(u * 34)) + (m - 0.5f) * 0.05f;
    const float leaf = (1 - ease(edge - 0.05f, edge + 0.02f, side)) * ease(0.16f, 0.30f, u);
    const float rim = (1 - ease(0.02f, 0.07f, std::fabs(side - edge - 0.04f))) * ease(0.2f, 0.32f, u);
    c = mix(c, colour(0x40200d), leaf * (0.55f + 0.35f * ease(0.4f, 1.0f, side / edge)));
    c = mix(c, colour(0xd2ac74), rim * 0.65f);
    const float e = (m - 0.5f) * 0.1f, v = u + e * 0.1f;
    float white = 0;
    for (int i = 0; i < 5; ++i) white = std::max(white, spot(u - 0.17f - 0.075f * float(i), s + e * 0.3f, 0.036f, i == 2 ? 0.062f : 0.05f));
    white = std::max({white, spot(v - 0.315f, side - 0.17f, 0.022f, 0.10f), spot(v - 0.33f, side - 0.36f, 0.020f, 0.07f),
                      spot(u - 0.56f, side - 0.22f, 0.018f, 0.04f) * 0.8f, spot(u - 0.68f, side - 0.18f, 0.016f, 0.035f) * 0.7f});
    c = mix(c, colour(0xf2ead6), white);
    return up < 0 ? mix(c, colour(0x39230f), 0.75f * sat(-up * 2.5f)) : c;
}

float ring(float t, float at, float in, float out) { return 1 - ease(in, out, std::fabs(t - at)); }

Vec leg_colour(SpiderKind k, int part, float t, float n) {
    static const Vec kBlack = colour(0x0d0908), kJoint = colour(0x2a1209), kBrown = colour(0x6e4a28), kBrown2 = colour(0x4a2f17),
                     kDark = colour(0x1e1208), kStraw = colour(0xa98a5c), kStraw2 = colour(0x84623a), kBand = colour(0x4a2a12),
                     kBand2 = colour(0x2c170a), kRust = colour(0x9c5a28);
    if (k == SpiderKind::Widow) return mix(kBlack, kJoint, 0.7f * std::max(1 - ease(0, 0.06f, t), ease(0.95f, 1, t)));
    if (k == SpiderKind::House) { // faint rings
        float b = 0.5f * ease(0.93f, 1, t);
        if (part == 0) b = std::max(b, 0.55f * (ring(t, 0.35f, 0.07f, 0.13f) + ring(t, 0.72f, 0.07f, 0.13f)));
        if (part == 2) b = std::max(b, 0.45f * ring(t, 0.55f, 0.08f, 0.15f));
        if (part >= 3) b = std::max(b, 0.25f + 0.2f * t);
        return mix(mix(kBrown, kBrown2, n), kDark, b);
    }
    float b = 0; // strong ones
    if (part == 0) b = ease(0.55f, 0.66f, t) + 0.8f * ring(t, 0.3f, 0.05f, 0.11f);
    if (part == 1) b = ease(0.45f, 0.7f, t) * 0.8f + 0.15f;
    if (part == 2) b = std::max(ring(t, 0.35f, 0.06f, 0.11f), ease(0.72f, 0.8f, t));
    if (part == 3) b = std::max(ring(t, 0.42f, 0.06f, 0.12f), ease(0.78f, 0.86f, t));
    if (part == 4) b = ease(0.45f, 0.6f, t);
    Vec c = mix(kStraw, kStraw2, n);
    if (part == 0) c = mix(c, kRust, 0.4f);
    return mix(c, mix(kBand, kBand2, n), sat(b));
}
Vec leg_colour(SpiderKind k, int part, float t, float side, int leg) {
    return leg_colour(k, part, t, k == SpiderKind::Widow ? 0.0f : noise({t * 9 + float(leg) * 3, float(part) * 5, side * 2}));
}

// ---------------------------------------------------------------- shapes

// A smooth curve through points (x growing).
template <size_t N>
float curve(const std::array<std::pair<float, float>, N>& k, float x) {
    size_t i = 1;
    while (i + 1 < N && x > k[i].first) ++i;
    auto slope = [&](size_t j) {
        const size_t a = j == 0 ? 0 : j - 1, b = std::min(N - 1, j + 1);
        return (k[b].second - k[a].second) / (k[b].first - k[a].first);
    };
    const float h = k[i].first - k[i - 1].first, t = sat((x - k[i - 1].first) / h), t2 = t * t, t3 = t2 * t;
    return k[i - 1].second * (2 * t3 - 3 * t2 + 1) + h * slope(i - 1) * (t3 - 2 * t2 + t) + k[i].second * (3 * t2 - 2 * t3) +
           h * slope(i) * (t3 - t2);
}

Vec head_shape(const SpiderBuild& b, float u, float v) {
    static constexpr std::array<std::pair<float, float>, 8> kWide = {
        {{0.0f, 0.30f}, {0.08f, 0.62f}, {0.3f, 0.98f}, {0.42f, 1.0f}, {0.58f, 0.86f}, {0.72f, 0.60f}, {0.88f, 0.54f}, {1.0f, 0.40f}}};
    static constexpr std::array<std::pair<float, float>, 7> kHigh = {
        {{0.0f, 0.25f}, {0.15f, 0.62f}, {0.35f, 0.85f}, {0.45f, 0.78f}, {0.65f, 0.97f}, {0.85f, 0.95f}, {1.0f, 0.55f}}};
    const float c = std::cos(v), s = std::sin(v), end = std::sqrt(sat(std::min(u / 0.04f, (1 - u) / 0.05f)));
    return {(u - 0.5f) * b.head_l, c * curve(kWide, u) * b.head_w * (0.75f + 0.25f * end) * mix(0.6f, 1, end),
            s * (s > 0 ? curve(kHigh, u) * b.head_h : 0.7f * b.head_h) * mix(0.5f, 1, end)};
}

Vec belly_shape(SpiderKind k, const SpiderBuild& b, float u, float v) {
    const float lean = k == SpiderKind::House ? 0.95f : k == SpiderKind::Cross ? 0.70f : 0.9f; // the widest place, forward
    const float full = k == SpiderKind::House ? 2.25f : k == SpiderKind::Cross ? 2.4f : 2.1f;
    const float r = std::sqrt(sat(1 - std::pow(std::fabs(2 * std::pow(u, lean) - 1), full)));
    float w = r, h = r;
    if (k == SpiderKind::Cross) w *= 1 - 0.22f * ease(0.45f, 1, u), h *= 1 - 0.1f * u;
    if (k == SpiderKind::House) w *= 1 - 0.12f * u, h *= 1 - 0.12f * u;
    const float s = std::sin(v);
    return {-u * b.belly_l, std::cos(v) * w * b.belly_w, s * h * b.belly_h * (s < 0 ? 0.85f : 1.0f)};
}

struct Mesh {
    int nu = 0, nv = 0;
    std::vector<Vec> p, n, c;
};

template <class Shape, class Paint>
Mesh surface(int nu, int nv, const Shape& shape, const Paint& paint, float bumps) {
    Mesh m{nu, nv, {}, {}, {}};
    for (int i = 0; i <= nu; ++i)
        for (int j = 0; j <= nv; ++j) {
            const float u = float(i) / float(nu), v = float(j) / float(nv) * 2 * kPi, in = std::clamp(u, 0.008f, 0.992f);
            const Vec q = shape(u, v);
            Vec n = unit(cross(shape(in + 0.004f, v) - shape(in - 0.004f, v), shape(in, v + 0.01f) - shape(in, v - 0.01f)));
            if (dot(n, q - (shape(in, 0) + shape(in, kPi)) * 0.5f) < 0) n = n * -1;
            if (i == 0 || i == nu) {
                n = shape(i ? 1.0f : 0.0f, 0) - shape(0.5f, 0);
                n = unit({n.x, 0, n.z});
            }
            if (bumps > 0) {
                const Vec s = q * 4.0f;
                const float n0 = noise(s);
                n = unit(n + Vec{noise(s + Vec{0.3f, 0, 0}) - n0, noise(s + Vec{0, 0.3f, 0}) - n0, noise(s + Vec{0, 0, 0.3f}) - n0} * bumps);
            }
            m.p.push_back(q);
            m.n.push_back(n);
            m.c.push_back(paint(u, v, q));
        }
    return m;
}

float leg_radius(float r, int part, float t) {
    switch (part) {
    case 0: return r * (0.88f + 0.38f * std::sin(kPi * sat(t * 0.9f + 0.05f)) - 0.12f * t);
    case 1: return r * (0.86f + 0.08f * std::sin(kPi * t));
    case 2: return r * (0.84f - 0.20f * t + 0.06f * std::sin(kPi * t));
    case 3: return r * (0.62f - 0.20f * t);
    default: return r * (0.44f - 0.18f * t);
    }
}

struct BodyHair {
    Vec root, way; // in the body's frame
    float length, width;
    Vec colour;
};
struct LegHair {
    int leg, part;
    float along, round, length, width, lean;
    Vec colour;
};
struct Hair {
    Vec a, b, colour;
    float width;
};

// All that does not change with the pose.
struct Model {
    Mesh head, belly;
    std::vector<BodyHair> head_hair, belly_hair;
    std::vector<LegHair> leg_hair;
};

Model make_model(SpiderKind k) {
    const SpiderBuild& b = spider_build(k);
    const Fur& fur = kFur[int(k)];
    const bool widow = k == SpiderKind::Widow;
    auto head = [&](float u, float v) { return head_shape(b, u, v); };
    auto belly = [&](float u, float v) { return belly_shape(k, b, u, v); };
    Model m;
    m.head = surface(56, 48, head, [&](float u, float, Vec p) { return head_colour(k, u, p, b.head_w); }, widow ? 0.0f : 0.35f);
    m.belly = surface(110, 88, belly, [&](float u, float v, Vec p) { return belly_colour(k, u, std::sin(v), p, b.belly_w); }, widow ? 0.03f : 0.4f);
    Random r{77};
    for (int i = 0; i < int(fur.belly_n); ++i) {
        const float u = 0.03f + 0.95f * r(), v = r() * 2 * kPi;
        const Vec p = belly(u, v), back = belly(sat(u + 0.01f), v) - belly(sat(u - 0.01f), v);
        Vec n = unit(cross(back, belly(u, v + 0.01f) - belly(u, v - 0.01f)));
        if (dot(n, {0, p.y, p.z}) < 0) n = n * -1;
        const float up = 0.45f + 0.4f * r(), dy = r.spread() * 0.4f, dz = r.spread() * 0.3f;
        const Vec way = unit(unit(back) * 0.9f + n * up + Vec{0, dy, dz});
        const float l = fur.belly * (0.6f + 0.8f * r());
        Vec c = colour(0x2a2320);
        if (!widow) c = mix(belly_colour(k, u, std::sin(v), p, b.belly_w) * 1.25f, colour(r() < 0.25f ? 0xa08a66 : 0x33241a), k == SpiderKind::House ? 0.55f : 0.4f);
        m.belly_hair.push_back({p, way, l, 0.045f, c});
    }
    for (int i = 0; !widow && i < int(fur.belly_n * 0.35f); ++i) {
        const float u = 0.04f + 0.94f * r(), v = r() * kPi;
        const Vec p = head(u, v), n = unit({(u - 0.5f) * 1.2f, p.y, p.z});
        const Vec way = unit(Vec{0.35f + (u > 0.8f ? 0.5f : 0.0f), r.spread() * 0.5f, 0} + n * 0.55f);
        const Vec c = mix(head_colour(k, u, p, b.head_w), colour(k == SpiderKind::House ? 0x7c674a : 0xa8957a), 0.4f);
        m.head_hair.push_back({p, way, fur.belly * (0.5f + 0.6f * r()), 0.04f, c});
    }
    for (int l = 0; l < 8; ++l)
        for (int s = 0; s < 5; ++s) {
            const int n = int(b.leg[size_t(l % 4)] * kLeg[size_t(s)] * fur.per_mm * (s == 4 ? 1.5f : 1.0f));
            for (int i = 0; i < n; ++i) {
                const float t = r(), round = r() * 2 * kPi, lean = 0.5f + 0.5f * r();
                const Vec c = widow ? colour(0x2b1c14) : mix(leg_colour(k, s, t, 0, l), colour(r() < 0.3f ? 0xa58a62 : 0x2c1c10), 0.5f);
                m.leg_hair.push_back({l, s, t, round, fur.leg * (0.5f + 0.8f * r()) * (s == 4 ? 0.7f : 1.0f), 0.04f, lean, c});
            }
            // The spines.
            const bool spiny = !widow && ((s > 0 && s < 4) || (k == SpiderKind::House && s == 0));
            for (int i = 0; spiny && i < (s == 1 ? 1 : k == SpiderKind::Cross ? 7 : 5); ++i) {
                const float t = 0.12f + 0.8f * r(), round = r() * 2 * kPi;
                m.leg_hair.push_back({l, s, t, round, (k == SpiderKind::Cross ? 1.7f : 1.9f) * (0.8f + 0.4f * r()), 0.085f, 0.75f, colour(0x1d120a)});
            }
        }
    return m;
}

using Joints = std::array<Vec, 7>; // hip, then the end of each part

// The leg from its hip to its foot: two rigid halves, femur + patella and the
// rest, that meet at a knee above.
Joints bend_leg(const SpiderBuild& b, const SpiderPose& p, int l) {
    const size_t k = size_t(l % 4);
    const float s = l < 4 ? -1.0f : 1.0f, size = b.leg[k], bend = p.bend[size_t(l)];
    const Vec hip = b.hip(l), foot = p.frame.inverse(p.foot[size_t(l)] - p.at);
    const float a = kHipAngle[k] * kPi / 180;
    Vec out = unit({foot.x - hip.x, foot.y - hip.y, 0});
    out = unit(out + Vec{std::cos(a), s * std::sin(a), 0} * 0.4f);
    Joints j;
    j[0] = hip;
    j[1] = hip + out * (size * 0.055f) + Vec{0, 0, -0.12f};
    const Vec way = foot - j[1], e = unit(way);
    const float lean = (k == 0 || k == 3 ? 0.42f : 0.12f) + bend * 1.5f;
    Vec up = unit({bend * 0.5f, s * lean, 1});
    up = unit(up - e * dot(up, e));
    constexpr float a1 = 0.42f, a2 = 0.30f, a3 = 0.10f; // fixed bends within the halves
    const float ax = size * (kLeg[0] + std::cos(a1) * kLeg[1]), ay = -size * std::sin(a1) * kLeg[1];
    const float bx = size * (kLeg[2] + std::cos(a2) * kLeg[3] + std::cos(a2 + a3) * kLeg[4]);
    const float by = -size * (std::sin(a2) * kLeg[3] + std::sin(a2 + a3) * kLeg[4]);
    const float la = std::hypot(ax, ay), lb = std::hypot(bx, by);
    const float d = std::clamp(length(way), std::fabs(la - lb) + 0.05f, la + lb - 0.02f);
    const float t1 = std::acos(std::clamp((la * la + d * d - lb * lb) / (2 * la * d), -1.0f, 1.0f)) - std::atan2(ay, ax);
    const float t2 = -std::acos(std::clamp((lb * lb + d * d - la * la) / (2 * lb * d), -1.0f, 1.0f)) - std::atan2(by, bx);
    const std::array<float, 5> angle = {t1, t1 - a1, t2, t2 - a2, t2 - a2 - a3};
    for (size_t i = 0; i < 5; ++i) j[i + 2] = j[i + 1] + (e * std::cos(angle[i]) + up * std::sin(angle[i])) * (size * kLeg[i]);
    for (Vec& v : j) v = p.at + p.frame * v;
    return j;
}

// Three box blurs in a row: close to a Gaussian.
void soften(std::vector<float>& a, std::vector<float>& tmp, int w, int h, float sigma) {
    const int r = std::max(1, int(sigma * 0.95f + 0.5f));
    const float k = 1.0f / float(2 * r + 1);
    tmp.resize(a.size());
    std::vector<float> sums(size_t(w), 0.0f);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            const float* in = &a[size_t(y) * size_t(w)];
            float* out = &tmp[size_t(y) * size_t(w)];
            float s = 0;
            for (int x = 0; x < std::min(r, w); ++x) s += in[x];
            for (int x = 0; x < w; ++x) {
                if (x + r < w) s += in[x + r];
                if (x - r - 1 >= 0) s -= in[x - r - 1];
                out[x] = s * k;
            }
        }
        std::fill(sums.begin(), sums.end(), 0.0f);
        for (int y = 0; y < std::min(r, h); ++y)
            for (int x = 0; x < w; ++x) sums[size_t(x)] += tmp[size_t(y * w + x)];
        for (int y = 0; y < h; ++y) {
            const float* in = y + r < h ? &tmp[size_t((y + r) * w)] : nullptr;
            const float* gone = y - r - 1 >= 0 ? &tmp[size_t((y - r - 1) * w)] : nullptr;
            float* out = &a[size_t(y * w)];
            for (int x = 0; x < w; ++x) {
                float& s = sums[size_t(x)];
                if (in) s += in[x];
                if (gone) s -= gone[x];
                out[x] = std::max(0.0f, s * k);
            }
        }
    }
}

} // namespace

const SpiderBuild& spider_build(SpiderKind k) { return kBuilds[std::clamp(int(k), 0, kSpiderKinds - 1)]; }

Vec SpiderBuild::hip(int l) const {
    const float s = l < 4 ? -1.0f : 1.0f, a = kHipAngle[size_t(l % 4)] * kPi / 180;
    return {head_l * (0.06f + std::cos(a) * 0.36f), s * std::sin(a) * head_w * 0.86f, -0.35f * head_h};
}

Vec SpiderBuild::rest(int l) const {
    const size_t k = size_t(l % 4);
    const float s = l < 4 ? -1.0f : 1.0f, a = kFootAngle[k] * kPi / 180, r = leg[k] * reach;
    const Vec h = hip(l);
    return {h.x + std::cos(a) * r, h.y + s * std::sin(a) * r, -stands};
}

// ---------------------------------------------------------------- drawing

struct SpiderBody::Work {
    struct Point {
        Vec n, c;
        float gloss = 0;
    };
    std::array<std::unique_ptr<Model>, kSpiderKinds> models;
    int w = 0, h = 0;            // enlarged
    float ox = 0, oy = 0, px = 1; // its corner (mm), pixels in a mm
    std::vector<float> depth, alpha, coarse, tmp;
    std::vector<Point> points;
    std::vector<Vec> light;
    std::vector<Vec> vp, vn;
    std::vector<Hair> hairs;
    std::array<std::vector<float>, 4> shade;
    // The final picture: its light, how much it covers, and what is seen through
    // it, in the screen's own scale (shadows included).
    std::vector<Vec> over;
    std::vector<float> covered, through;
    std::array<uint8_t, 4097> to_srgb{};

    static constexpr float kNothing = -1e9f;

    Work() {
        for (size_t i = 0; i < to_srgb.size(); ++i) {
            const float c = float(i) / 4096.0f;
            to_srgb[i] = uint8_t(255.0f * (c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f) + 0.5f);
        }
    }
    const Model& model(SpiderKind k) {
        auto& m = models[size_t(k)];
        if (!m) m = std::make_unique<Model>(make_model(k));
        return *m;
    }

    // A tube from a to b, met exactly by each pixel's line. `side`: across it,
    // for the colour.
    template <class Radius, class Paint>
    void tube(Vec a, Vec b, const Radius& radius, const Paint& paint, float gloss, Vec side) {
        const Vec d = b - a;
        const float l = length(d);
        if (l < 1e-4f) return;
        const Vec u = d * (1 / l);
        const float most = 1.05f * std::max({radius(0.0f), radius(0.25f), radius(0.5f), radius(0.75f), radius(1.0f)});
        const int x0 = std::max(0, int((std::min(a.x, b.x) - most - ox) * px)), x1 = std::min(w - 1, int((std::max(a.x, b.x) + most - ox) * px) + 1);
        const int y0 = std::max(0, int((std::min(a.y, b.y) - most - oy) * px)), y1 = std::min(h - 1, int((std::max(a.y, b.y) + most - oy) * px) + 1);
        const Vec n{-u.z * u.x, -u.z * u.y, 1 - u.z * u.z};
        const float nn = dot(n, n), flat = d.x * d.x + d.y * d.y;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const Vec o = Vec{ox + (float(x) + 0.5f) / px, oy + (float(y) + 0.5f) / px, 0} - a;
                if (flat > 1e-6f) {
                    const float t = sat((o.x * d.x + o.y * d.y) / flat), ex = o.x - d.x * t, ey = o.y - d.y * t;
                    if (ex * ex + ey * ey > most * most) continue;
                }
                const Vec m = o - u * dot(o, u);
                float t = 0.5f, z = 0, r = 1;
                bool met = false;
                for (int i = 0; nn > 1e-3f && i < 3; ++i) { // the radius changes along it
                    r = radius(sat(t));
                    const float q = dot(m, n), disc = q * q - nn * (dot(m, m) - r * r);
                    if (disc < 0) {
                        met = false;
                        if (i > 0) break;
                        t = sat(dot(o, u) / l);
                        continue;
                    }
                    z = (-q + std::sqrt(disc)) / nn;
                    t = (dot(o, u) + z * u.z) / l;
                    met = true;
                }
                Vec normal;
                z += a.z;
                if (met && t >= 0 && t <= 1) {
                    normal = (m + n * (z - a.z)) * (1 / r);
                } else { // round ends
                    z = kNothing;
                    for (int end = 0; end < 2; ++end) {
                        const Vec c = end ? d : Vec{};
                        const float re = radius(float(end)), dx = o.x - c.x, dy = o.y - c.y, q = re * re - dx * dx - dy * dy;
                        if (q <= 0) continue;
                        const float root = std::sqrt(q), top = a.z + c.z + root;
                        if (top <= z) continue;
                        z = top;
                        normal = {dx / re, dy / re, root / re};
                        t = float(end);
                    }
                    if (z == kNothing) continue;
                }
                const size_t i = size_t(y) * size_t(w) + size_t(x);
                if (z <= depth[i]) continue;
                depth[i] = z;
                points[i] = {normal, paint(sat(t), dot(normal, side)), gloss};
            }
    }
    void ball(Vec c, float r, Vec col, float gloss) {
        tube(c, c + Vec{0.001f, 0, 0}, [&](float) { return r; }, [&](float, float) { return col; }, gloss, {0, 1, 0});
    }

    void triangle(const Mesh& m, size_t a, size_t b, size_t c, float gloss) {
        const Vec &pa = vp[a], &pb = vp[b], &pc = vp[c];
        const float xa = (pa.x - ox) * px - 0.5f, ya = (pa.y - oy) * px - 0.5f, xb = (pb.x - ox) * px - 0.5f, yb = (pb.y - oy) * px - 0.5f,
                    xc = (pc.x - ox) * px - 0.5f, yc = (pc.y - oy) * px - 0.5f;
        const float area = (xb - xa) * (yc - ya) - (xc - xa) * (yb - ya);
        if (std::fabs(area) < 1e-6f) return;
        const int x0 = std::max(0, int(std::ceil(std::min({xa, xb, xc})))), x1 = std::min(w - 1, int(std::floor(std::max({xa, xb, xc}))));
        const int y0 = std::max(0, int(std::ceil(std::min({ya, yb, yc})))), y1 = std::min(h - 1, int(std::floor(std::max({ya, yb, yc}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float fx = float(x), fy = float(y);
                const float ka = ((xb - fx) * (yc - fy) - (xc - fx) * (yb - fy)) / area, kb = ((xc - fx) * (ya - fy) - (xa - fx) * (yc - fy)) / area,
                            kc = 1 - ka - kb;
                if (ka < -1e-4f || kb < -1e-4f || kc < -1e-4f) continue;
                const float z = pa.z * ka + pb.z * kb + pc.z * kc;
                const size_t i = size_t(y) * size_t(w) + size_t(x);
                if (z <= depth[i]) continue;
                depth[i] = z;
                points[i] = {unit(vn[a] * ka + vn[b] * kb + vn[c] * kc), m.c[a] * ka + m.c[b] * kb + m.c[c] * kc, gloss};
            }
    }
    void mesh(const Mesh& m, const Frame& f, Vec at, float gloss) {
        vp.resize(m.p.size());
        vn.resize(m.p.size());
        for (size_t i = 0; i < vp.size(); ++i) {
            vp[i] = at + f * m.p[i];
            vn[i] = f * m.n[i];
        }
        const size_t row = size_t(m.nv + 1);
        for (size_t i = 0; i < size_t(m.nu); ++i)
            for (size_t j = 0; j < size_t(m.nv); ++j) {
                const size_t a = i * row + j, b = a + row, c = b + 1, d = a + 1;
                if (std::max({vn[a].z, vn[b].z, vn[c].z, vn[d].z}) < -0.05f) continue; // seen from behind
                triangle(m, a, b, c, gloss);
                triangle(m, a, c, d, gloss);
            }
    }

    // What a shiny body reflects: the bezel below, a grey sky, a window and a lamp.
    static Vec around(Vec r, Vec bezel) {
        static const Vec kLamp = unit({0.8f, -0.25f, 0.55f});
        Vec c = mix(bezel * 0.9f, {0.32f, 0.34f, 0.38f}, ease(0.35f, 0.9f, 0.5f + 0.5f * r.z));
        c = c + Vec{5.2f, 5.0f, 4.6f} * ease(0.90f, 0.965f, dot(r, kSun));
        return c + Vec{0.75f, 0.85f, 1.1f} * ease(0.90f, 0.98f, dot(r, kLamp));
    }

    void assemble(const SpiderPose& p, const SpiderBuild& b, const Model& m, const std::array<Joints, 8>& legs);
    void illuminate(bool shiny, Vec bezel);
    void comb(Vec bezel);
};

void SpiderBody::Work::assemble(const SpiderPose& p, const SpiderBuild& b, const Model& m, const std::array<Joints, 8>& legs) {
    const SpiderKind k = p.kind;
    const bool widow = k == SpiderKind::Widow, house = k == SpiderKind::House;
    const Frame& f = p.frame;
    const Frame bf = f * turn_z(p.belly_side) * turn_y(-p.belly_up);
    const Vec belly = p.at + f * Vec{-b.head_l * 0.46f, 0, 0.10f} + bf * Vec{-0.35f, 0, 0.25f};
    mesh(m.head, f, p.at, widow ? 0.9f : 0.3f);
    const Vec waist = colour(widow ? 0x100a08 : 0x3a2614);
    tube(p.at + f * Vec{-b.head_l * 0.42f, 0, 0}, belly + bf * Vec{-0.5f, 0, 0}, [](float) { return 0.5f; }, [&](float, float) { return waist; }, 0.2f, {0, 1, 0});
    mesh(m.belly, bf, belly, widow ? 1.0f : house ? 0.2f : 0.32f);
    // Spinnerets, fangs, eyes.
    const Vec silk = colour(widow ? 0x1c0f0b : 0x4e3820), fang = colour(widow ? 0x120a08 : house ? 0x3b2110 : 0x5b3c1e), eye = colour(0x050404);
    for (int i = 0; i < 4; ++i) {
        const float s = i & 1 ? 1.0f : -1.0f, y = (i < 2 ? 0.42f : 0.25f) * s;
        const Vec a = belly + bf * Vec{-b.belly_l * 0.93f, y, -b.belly_h * (house ? 0.05f : 0.35f)};
        const Vec e = a + bf * (house ? Vec{i < 2 ? -1.25f : -0.7f, y * 0.8f, -0.12f} : Vec{-0.75f, y * 0.5f, -0.35f});
        tube(a, e, [](float t) { return 0.26f - 0.12f * t; }, [&](float, float) { return silk; }, 0.2f, {0, 1, 0});
    }
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1.0f : -1.0f;
        tube(p.at + f * Vec{b.head_l * 0.43f, s * b.head_w * 0.22f, -0.05f}, p.at + f * Vec{b.head_l * 0.60f, s * b.head_w * 0.25f, -b.head_h},
             [&](float t) { return b.head_w * (0.225f - 0.06f * t); }, [&](float, float) { return fang; }, 0.6f, {0, 1, 0});
    }
    static constexpr float kEye[4][3] = {{0.485f, 0.09f, 0.62f}, {0.455f, 0.10f, 0.88f}, {0.45f, 0.24f, 0.66f}, {0.42f, 0.27f, 0.88f}};
    for (int i = 0; i < 8; ++i) {
        const float* e = kEye[i / 2];
        ball(p.at + f * Vec{b.head_l * e[0], (i & 1 ? 1.0f : -1.0f) * b.head_w * e[1], b.head_h * e[2]}, 0.13f, eye, 1.0f);
    }
    for (int l = 0; l < 8; ++l) {
        const Joints& j = legs[size_t(l)];
        const Vec side = unit(cross(j[6] - j[1], {0, 0, 1}));
        tube(j[0], j[1], [&](float) { return b.leg_r * 1.15f; }, [&](float, float s) { return leg_colour(k, 0, 0.05f, s, l); }, 0.3f, side);
        for (int s = 0; s < 5; ++s)
            tube(j[size_t(s) + 1], j[size_t(s) + 2], [&](float t) { return leg_radius(b.leg_r, s, t); },
                 [&](float t, float q) { return leg_colour(k, s, t, q, l); }, widow ? 0.9f : 0.3f, side);
    }
    for (int i = 0; i < 2; ++i) { // the feelers
        const float s = i ? 1.0f : -1.0f;
        const Vec root{b.head_l * 0.46f, s * b.head_w * 0.42f, -0.35f};
        const Vec tip = root + Vec{b.head_l * 0.62f, s * 0.75f, -1.4f} + p.palp[size_t(i)];
        const Vec knee = (root + tip) * 0.5f + Vec{-0.05f, s * 0.55f, 1.25f};
        const std::array<Vec, 4> q = {root, mix(root, knee, 0.95f), mix(knee, tip, 0.35f) + Vec{0.1f, s * 0.08f, 0.18f}, tip};
        for (size_t n = 0; n < 3; ++n)
            tube(p.at + f * q[n], p.at + f * q[n + 1], [&](float t) { return b.leg_r * (0.72f - 0.09f * float(n) - 0.10f * t); },
                 [&](float t, float c) { return leg_colour(k, n ? 3 : 0, t, c, 0); }, 0.3f, {0, 1, 0});
    }
    // Its hairs, where they are now.
    hairs.clear();
    for (const BodyHair& q : m.belly_hair) {
        const Vec a = belly + bf * q.root;
        hairs.push_back({a, a + bf * q.way * q.length, q.colour, q.width});
    }
    for (const BodyHair& q : m.head_hair) {
        const Vec a = p.at + f * q.root;
        hairs.push_back({a, a + f * q.way * q.length, q.colour, q.width});
    }
    for (const LegHair& q : m.leg_hair) {
        const Vec a = legs[size_t(q.leg)][size_t(q.part) + 1], e = legs[size_t(q.leg)][size_t(q.part) + 2];
        const Vec u = unit(e - a), s = unit(cross(u, std::fabs(u.z) < 0.9f ? Vec{0, 0, 1} : Vec{1, 0, 0}));
        const Vec o = s * std::cos(q.round) + cross(u, s) * std::sin(q.round);
        const Vec root = a + (e - a) * q.along + o * (leg_radius(b.leg_r, q.part, q.along) * 0.95f);
        hairs.push_back({root, root + unit(o * q.lean + u * 0.75f) * q.length, q.colour, q.width});
    }
}

void SpiderBody::Work::illuminate(bool shiny, Vec bezel) {
    // Heights at a third of the size, enough for the shadows it casts on itself.
    const int cw = (w + 2) / 3, ch = (h + 2) / 3;
    coarse.assign(size_t(cw) * size_t(ch), kNothing);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float& z = coarse[size_t(y / 3 * cw + x / 3)];
            z = std::max(z, depth[size_t(y) * size_t(w) + size_t(x)]);
        }
    auto height = [&](float x, float y) {
        const int cx = int(x) / 3, cy = int(y) / 3;
        return x < 0 || y < 0 || cx >= cw || cy >= ch ? kNothing : coarse[size_t(cy * cw + cx)];
    };
    struct Look {
        float dx, dy, up, weight;
    };
    std::array<Look, 14> to_sun;
    for (int i = 1; i <= 14; ++i) {
        const float q = 0.16f * float(i) * (1 + 0.05f * float(i));
        to_sun[size_t(i - 1)] = {kSun.x / kSun.z * q * px, kSun.y / kSun.z * q * px, q, 1 - float(i) / 18.0f};
    }
    std::array<Look, 8> near;
    for (int i = 0; i < 8; ++i) {
        const float q = i & 1 ? 0.9f : 1.7f, a = float(i) * kPi / 4;
        near[size_t(i)] = {std::cos(a) * q * px, std::sin(a) * q * px, q, 1};
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * size_t(w) + size_t(x);
            const float z = depth[i];
            if (z == kNothing) continue;
            const Point& g = points[i];
            float dark = 0, close = 0;
            for (const Look& l : to_sun) {
                const float over_it = height(float(x) + l.dx, float(y) + l.dy) - (z + l.up);
                if (over_it > 0.12f && over_it < 5) dark = std::max(dark, sat(over_it / 0.4f) * l.weight);
            }
            for (const Look& l : near) {
                const float d = height(float(x) + l.dx, float(y) + l.dy) - z;
                if (d > 0 && d < 6) close += sat(d / l.up * 0.6f);
            }
            const float open = std::max(0.25f, 1 - 0.13f * close);
            const Vec n = g.n;
            const float facing = dot(n, kSun), direct = (shiny ? sat(facing) : sat((facing + 0.25f) / 1.25f)) * (1 - 0.85f * dark);
            const Vec ambient = mix(bezel * 1.1f, kSky, sat(0.5f + 0.5f * n.z - 0.25f * n.y));
            Vec c = g.c * (Vec{2.5f, 2.38f, 2.15f} * direct + ambient * (open * 1.25f));
            const Vec r = n * (2 * n.z) - Vec{0, 0, 1};
            const float edge = 1 - sat(n.z), edge2 = edge * edge;
            if (shiny) {
                c = c + around(r, bezel) * ((0.05f + 0.6f * edge2 * edge2) * g.gloss * open * (1 - 0.7f * dark));
            } else {
                const float s = sat(dot(r, kSun)), s2 = s * s, s4 = s2 * s2, s8 = s4 * s4, s16 = s8 * s8, s32 = s16 * s16;
                const bool eye = g.gloss > 0.9f;
                c = c + Vec{1, 0.97f, 0.9f} * ((s8 * s4 * s2 * 0.35f + s32 * s16 * s8 * s4 * 0.9f * (eye ? 4.0f : g.gloss)) * g.gloss * (1 - dark));
                c = c + (g.c + Vec{0.02f, 0.02f, 0.02f}) * (edge2 * edge * 0.55f * open);
                if (eye) c = c + around(r, bezel) * 0.12f;
            }
            light[i] = c;
            alpha[i] = 1;
        }
}

void SpiderBody::Work::comb(Vec bezel) {
    const Vec ambient = mix(bezel, kSky, 0.6f);
    for (const Hair& q : hairs) {
        const Vec d = unit(q.b - q.a);
        const float along = dot(d, kSun), across = std::sqrt(sat(1 - along * along));
        const float shine = sat(across * std::sqrt(sat(1 - d.z * d.z)) - along * d.z), s2 = shine * shine, s4 = s2 * s2, s8 = s4 * s4;
        const Vec c = q.colour * (Vec{1.7f, 1.62f, 1.5f} * (0.25f + 0.75f * across) + ambient) + Vec{1, 0.95f, 0.85f} * (s8 * s8 * s8 * 0.16f);
        const float x0 = (q.a.x - ox) * px - 0.5f, y0 = (q.a.y - oy) * px - 0.5f, dx = (q.b.x - q.a.x) * px, dy = (q.b.y - q.a.y) * px;
        const int n = int(std::max(1.0f, std::hypot(dx, dy)) * 1.3f) + 1;
        const float strength = 0.8f * sat(q.width * px * 1.05f);
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / float(n), x = x0 + dx * t, y = y0 + dy * t, z = mix(q.a.z, q.b.z, t) + 0.10f;
            const int xi = int(std::floor(x)), yi = int(std::floor(y));
            if (xi < 0 || yi < 0 || xi + 1 >= w || yi + 1 >= h) continue;
            const float fx = x - float(xi), fy = y - float(yi), a = strength * (1 - 0.75f * t);
            const size_t at = size_t(yi) * size_t(w) + size_t(xi);
            const std::array<std::pair<size_t, float>, 4> parts = {
                {{at, (1 - fx) * (1 - fy)}, {at + 1, fx * (1 - fy)}, {at + size_t(w), (1 - fx) * fy}, {at + size_t(w) + 1, fx * fy}}};
            for (const auto& [k, part] : parts) {
                if (depth[k] > z) continue;
                const float v = a * part;
                light[k] = light[k] * (1 - v) + c * v;
                alpha[k] = alpha[k] * (1 - v) + v;
            }
        }
    }
}

SpiderBody::SpiderBody() : w_(std::make_unique<Work>()) {}
SpiderBody::~SpiderBody() = default;

void SpiderBody::draw(const SpiderPose& p, float scale, float ox, float oy, const Light& lit, Image& out) {
    Work& k = *w_;
    const SpiderBuild& b = spider_build(p.kind);
    const Model& model = k.model(p.kind);
    const Vec bezel{lit.bezel[0], lit.bezel[1], lit.bezel[2]};
    std::array<Joints, 8> legs;
    for (int l = 0; l < 8; ++l) legs[size_t(l)] = bend_leg(b, p, l);

    // What it covers, in pixels.
    const float body = b.head_l + b.belly_l + 1.5f;
    float x0 = p.at.x - body, x1 = p.at.x + body, y0 = p.at.y - body, y1 = p.at.y + body;
    for (const Joints& j : legs)
        for (const Vec& v : j) {
            x0 = std::min(x0, v.x - 2.2f);
            x1 = std::max(x1, v.x + 2.2f);
            y0 = std::min(y0, v.y - 2.2f);
            y1 = std::max(y1, v.y + 2.2f);
        }
    const int ss = scale < 5.0f ? 3 : scale < 11.0f ? 2 : 1;
    const int left = int(std::floor(ox + x0 * scale)), top = int(std::floor(oy + y0 * scale));
    const int sw = int(std::ceil(ox + x1 * scale)) - left, sh = int(std::ceil(oy + y1 * scale)) - top;
    k.w = sw * ss;
    k.h = sh * ss;
    k.px = scale * float(ss);
    k.ox = (float(left) - ox) / scale;
    k.oy = (float(top) - oy) / scale;
    const size_t n = size_t(k.w) * size_t(k.h);
    k.depth.assign(n, Work::kNothing);
    k.alpha.assign(n, 0.0f);
    k.light.assign(n, {});
    if (k.points.size() < n) k.points.resize(n);
    k.assemble(p, b, model, legs);
    k.illuminate(p.kind == SpiderKind::Widow, bezel);
    k.comb(bezel);

    // Its shadow, softer from what is higher, and the thread: the picture is
    // larger than the spider.
    constexpr float kThrow = 0.8f; // the light is not a point: shadows are a little nearer
    const float slope_x = -kSun.x / kSun.z * kThrow, slope_y = -kSun.y / kSun.z * kThrow;
    const int pad = int(9 * scale), far_x = int((p.at.z + b.stands) * slope_x * scale), far_y = int((p.at.z + b.stands) * slope_y * scale);
    int ix0 = left - pad, iy0 = top - pad, ix1 = left + sw + pad + far_x, iy1 = top + sh + pad + far_y;
    const int shadow_x = ix0, shadow_y = iy0, shadow_w = ix1 - ix0, shadow_h = iy1 - iy0;
    if (p.thread) {
        ix0 = std::min(ix0, int(std::floor(ox + std::min(p.thread_from.x, p.thread_to.x) * scale)) - 4);
        ix1 = std::max(ix1, int(std::ceil(ox + std::max(p.thread_from.x, p.thread_to.x) * scale)) + 4);
        iy0 = std::min(iy0, int(std::floor(oy + p.thread_from.y * scale)) - 2);
        iy1 = std::max(iy1, int(std::ceil(oy + p.thread_to.y * scale)) + 2);
    }
    out.x = ix0;
    out.y = iy0;
    out.w = ix1 - ix0;
    out.h = iy1 - iy0;
    k.over.assign(size_t(out.w) * size_t(out.h), {});
    k.covered.assign(size_t(out.w) * size_t(out.h), 0.0f);
    k.through.assign(size_t(out.w) * size_t(out.h), 1.0f);
    // Lays a point of the picture over what is there; the shadows come first.
    auto lay = [&](int x, int y, float covers, Vec add) {
        x -= ix0;
        y -= iy0;
        if (x < 0 || y < 0 || x >= out.w || y >= out.h) return;
        const size_t i = size_t(y) * size_t(out.w) + size_t(x);
        k.over[i] = k.over[i] * (1 - covers) + add;
        k.covered[i] = 1 - (1 - k.covered[i]) * (1 - covers);
        k.through[i] *= 1 - covers;
    };
    // Where a part of the light no longer comes, the screen's value is
    // multiplied by a root of what is left.
    auto darken = [&](int x, int y, float by) {
        x -= ix0;
        y -= iy0;
        if (x < 0 || y < 0 || x >= out.w || y >= out.h) return;
        k.through[size_t(y) * size_t(out.w) + size_t(x)] *= float(k.to_srgb[size_t(sat(1 - by) * 4096)]) / 255.0f;
    };

    // The shadow at half size: it is soft anyway.
    const int hw = shadow_w / 2 + 2, hh = shadow_h / 2 + 2;
    for (auto& s : k.shade) s.assign(size_t(hw) * size_t(hh), 0.0f);
    const int take = std::max(1, ss == 3 ? 2 : ss == 2 ? 2 : 1); // one point in `take`, each way
    const float weight = float(take * take) / float(4 * ss * ss);
    for (int y = take / 2; y < k.h; y += take)
        for (int x = take / 2; x < k.w; x += take) {
            const float z0 = k.depth[size_t(y) * size_t(k.w) + size_t(x)];
            if (z0 == Work::kNothing) continue;
            const float z = std::max(0.0f, z0 - 0.35f);
            const float u = (float(x) / float(ss) + float(left - shadow_x) + z * slope_x * scale) / 2,
                        v = (float(y) / float(ss) + float(top - shadow_y) + z * slope_y * scale) / 2;
            const int xi = int(u), yi = int(v);
            if (u < 0 || v < 0 || xi + 1 >= hw || yi + 1 >= hh) continue;
            const float fx = u - float(xi), fy = v - float(yi);
            float* s = &k.shade[z < 1.2f ? 0u : z < 4 ? 1u : z < 9 ? 2u : 3u][size_t(yi * hw + xi)];
            s[0] += weight * (1 - fx) * (1 - fy);
            s[1] += weight * fx * (1 - fy);
            s[hw] += weight * (1 - fx) * fy;
            s[hw + 1] += weight * fx * fy;
        }
    static constexpr float kSoft[4] = {0.35f, 0.62f, 1.25f, 2.6f}, kDark[4] = {0.80f, 0.74f, 0.66f, 0.52f}, kGain[4] = {1.7f, 1.7f, 1.6f, 1.25f};
    for (size_t i = 0; i < 4; ++i) soften(k.shade[i], k.tmp, hw, hh, kSoft[i] * scale / 2);
    std::vector<float>& shade = k.tmp; // the four together
    for (size_t i = 0; i < shade.size(); ++i) {
        float t = 1;
        for (size_t s = 0; s < 4; ++s) t *= 1 - kDark[s] * sat(k.shade[s][i] * kGain[s]);
        shade[i] = 1 - t;
    }
    for (int y = 0; y < shadow_h; ++y) {
        const float v = float(y) / 2;
        const int yi = int(v);
        const float fy = v - float(yi);
        const float *a = &shade[size_t(yi * hw)], *c = a + hw;
        for (int x = 0; x < shadow_w; ++x) {
            const int xi = x / 2;
            const float fx = x & 1 ? 0.5f : 0.0f;
            const float s = mix(mix(a[xi], a[xi + 1], fx), mix(c[xi], c[xi + 1], fx), fy);
            if (s > 0.004f) darken(x + shadow_x, y + shadow_y, s);
        }
    }

    if (p.thread && p.thread_light > 0) {
        auto line = [&](Vec a, Vec c, float strength, float width, bool shadow) {
            if (shadow) {
                a = a + Vec{slope_x, slope_y, 0} * a.z;
                c = c + Vec{slope_x, slope_y, 0} * c.z;
            }
            const float ax = ox + a.x * scale, ay = oy + a.y * scale, cx = ox + c.x * scale, cy = oy + c.y * scale;
            const int rows = int(std::fabs(cy - ay)) + 1;
            for (int i = 0; i < rows; ++i) {
                const float t = float(i) / float(rows), x = mix(ax, cx, t), y = mix(ay, cy, t);
                const int xi = int(std::floor(x - 0.5f));
                const float glint = noise({y * 0.021f, x * 0.3f, 3}), g = 0.55f + 0.9f * glint * glint * glint + 0.25f * noise({y * 0.4f, 1, 1});
                for (int q = -1; q <= 2; ++q) {
                    const float v = sat(width * 0.5f + 0.5f - std::fabs(float(q) - (x - 0.5f - float(xi)))) * strength;
                    if (v <= 0) continue;
                    if (shadow) darken(xi + q, int(y), v);
                    else lay(xi + q, int(y), v * 0.6f * std::min(1.0f, g), Vec{0.75f, 0.78f, 0.82f} * (v * g * 0.75f * lit.level));
                }
            }
        };
        const float width = std::max(1.0f, scale * 0.24f);
        line(p.thread_from, p.thread_to, 0.22f * p.thread_light, width * 2, true);
        line(p.thread_from, p.thread_to, 0.62f * p.thread_light, width, false);
    }

    // The spider itself, reduced; bright points are held back softly.
    auto held = [](float v) { return v < 0.6f ? v : 0.6f + 0.4f * (1 - std::exp(-(v - 0.6f) / 0.4f)); };
    const float share = 1.0f / float(ss * ss);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            Vec c{};
            float a = 0;
            for (int j = 0; j < ss; ++j) {
                const size_t row = size_t(y * ss + j) * size_t(k.w) + size_t(x * ss);
                for (size_t i = row; i < row + size_t(ss); ++i) {
                    if (k.alpha[i] <= 0) continue;
                    const Vec q = k.light[i] * lit.level;
                    c = c + Vec{held(q.x), held(q.y), held(q.z)};
                    a += k.alpha[i];
                }
            }
            if (a > 0) lay(x + left, y + top, std::min(1.0f, a * share), c * share);
        }

    out.pixels.resize(k.over.size());
    for (size_t i = 0; i < out.pixels.size(); ++i) {
        const float covers = k.covered[i];
        const uint32_t a = uint32_t(255 * sat(1 - k.through[i]) + 0.5f);
        out.pixels[i] = a << 24;
        if (covers <= 1e-3f) continue;
        const Vec c = k.over[i] * (1 / covers);
        auto channel = [&](float v) { return std::min(a, uint32_t(float(k.to_srgb[size_t(sat(v) * 4096)]) * covers + 0.5f)); };
        out.pixels[i] |= channel(c.x) << 16 | channel(c.y) << 8 | channel(c.z);
    }
}

} // namespace ae
