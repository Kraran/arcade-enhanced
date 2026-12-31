// The bezel frog's looks (see bezel_frog.h): shapes, skins, light.
//
// The body is a distance field: ellipsoids and tapered limbs that melt into one
// another where they meet. Seen straight from above, each point of the picture
// goes down along z until it touches it. Its edges are drawn
// twice finer each way, the rest and the skin's pattern once a pixel.
// The light comes from the top left, as on the bezels' reliefs.

#include "core/bezel_frog.h"

#include <cmath>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace ae {

using namespace spider;

namespace {

const FrogBuild kBuilds[kFrogKinds] = {
    {1.00f, 1.00f, 1.00f, 23, 24.5f, 12.5f, 1.05f, 11, 11, 1.00f, 1.00f, 2.75f, 0.0f, 0.55f, 0.80f, 10.6f, 0.30f, 0.75f, 0.55f, 5.57f},
    {0.86f, 0.92f, 1.04f, 24, 25.5f, 13.0f, 0.95f, 13, 14, 1.12f, 0.70f, 3.45f, 0.5f, 1.50f, 0.40f, 10.8f, 0.24f, 0.85f, 0.20f, 5.57f},
    {0.88f, 1.08f, 0.88f, 20, 20.5f, 10.5f, 0.80f, 11, 11, 0.92f, 0.74f, 2.65f, 0.0f, 1.05f, 0.00f, 11.2f, 0.36f, 1.00f, 0.28f, 4.68f},
};

// Toes, inner to outer: length in mm, angle in degrees from the foot's heading.
constexpr std::array<float, 5> kToe = {6.5f, 9.5f, 13.5f, 19, 13}, kToeWay = {-52, -32, -15, 3, 25};
constexpr std::array<float, 4> kFinger = {6.6f, 6.4f, 9.2f, 7.2f}, kFingerWay = {-62, -20, 14, 50};

const Vec kSun = unit({-0.42f, -0.62f, 0.80f});
const Vec kWindow = unit({0.75f, -0.2f, 0.6f}); // a second, dimmer light, only in reflections

float to_linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
Vec colour(int rgb) {
    return {to_linear(float(rgb >> 16 & 255) / 255.0f), to_linear(float(rgb >> 8 & 255) / 255.0f), to_linear(float(rgb & 255) / 255.0f)};
}

// ---------------------------------------------------------------- noise

// As spider::noise, but the lattice is a table: this skin asks for a lot of it.
struct Lattice {
    std::array<uint8_t, 1024> next{};
    std::array<float, 1024> value{};
    Lattice() {
        Random r{20261231};
        for (size_t i = 0; i < 256; ++i) next[i] = uint8_t(i);
        for (size_t i = 255; i > 0; --i) std::swap(next[i], next[size_t(r() * float(i + 1))]);
        for (size_t i = 0; i < 256; ++i) value[i] = r();
        for (size_t i = 256; i < 1024; ++i) next[i] = next[i & 255], value[i] = value[i & 255];
    }
};
const Lattice kLattice;

float at_corner(int x, int y, int z) {
    const auto& n = kLattice.next;
    return kLattice.value[size_t(n[size_t(n[size_t(x & 255)] + (y & 255))] + (z & 255))];
}
inline int floor_int(float v) {
    const int i = int(v);
    return i - (v < float(i));
}
float grain(Vec p) {
    const int x = floor_int(p.x), y = floor_int(p.y), z = floor_int(p.z);
    const auto soft = [](float t) { return t * t * (3 - 2 * t); };
    const float a = soft(p.x - float(x)), b = soft(p.y - float(y)), c = soft(p.z - float(z));
    const auto& n = kLattice.next;
    const auto& v = kLattice.value;
    const size_t X = size_t(x & 255), Y = size_t(y & 255), Z = size_t(z & 255);
    const size_t p0 = n[X] + Y, p1 = n[X + 1] + Y;
    const size_t c00 = n[p0] + Z, c01 = n[p0 + 1] + Z, c10 = n[p1] + Z, c11 = n[p1 + 1] + Z;
    const float near = mix(mix(v[c00], v[c10], a), mix(v[c01], v[c11], a), b);
    const float far = mix(mix(v[c00 + 1], v[c10 + 1], a), mix(v[c01 + 1], v[c11 + 1], a), b);
    return mix(near, far, c);
}
float fractal(Vec p) { return grain(p) * 0.5f + grain(p * 2.1f) * 0.27f + grain(p * 4.3f) * 0.15f + grain(p * 8.7f) * 0.08f; }

// Round spots strewn on a plane: the distance to the nearest one's middle, and
// a number of its own.
float spots(float x, float y, float& own) {
    const int cx = floor_int(x), cy = floor_int(y);
    float best = 9;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const int gx = cx + i, gy = cy + j;
            const float dx = x - (float(gx) + 0.2f + 0.6f * at_corner(gx, gy, 3)), dy = y - (float(gy) + 0.2f + 0.6f * at_corner(gx, gy, 7));
            const float d = dx * dx + dy * dy;
            if (d < best) best = d, own = at_corner(gx, gy, 11);
        }
    return std::sqrt(best);
}

// ---------------------------------------------------------------- shapes

enum Part : uint8_t { Body, Thigh, Shank, Ankle, Toe, Arm, Forearm, Finger, Pad, Web, Eye, Sac, Tongue };

Frame facing(float yaw, float pitch, float roll = 0) { return turn_z(yaw) * turn_y(-pitch) * turn_x(roll); }

struct Shape {
    enum Kind : uint8_t { Limb, Ball, Skin } kind = Limb;
    Part part = Body;
    float melt = 0; // how far it joins what is there
    Vec a, b, c;    // limb: ends; ball: middle, -, radii; skin: a triangle
    float r0 = 0, r1 = 0, bulge = 0;
    Frame frame;    // limb: x along it
    float along = 1; // its length
    int seed = 0;
    float side = 0; // -1 left, 1 right
    Vec lo, hi;     // the box round it
    Vec per, per2;  // ball: 1 / radii, and squared

    float radius(float t) const { return mix(r0, r1, t) + bulge * 4 * t * (1 - t); }
    // The distance to it and the way out.
    float distance(Vec p, Vec& way) const {
        if (kind == Limb) {
            const Vec q = p - a, u = frame.x;
            const float t = std::clamp(dot(q, u), 0.0f, along);
            const Vec v = q - u * t;
            const float l = std::sqrt(dot(v, v)) + 1e-6f;
            way = v * (1 / l);
            return l - radius(t / along);
        }
        if (kind == Ball) {
            const Vec l = frame.inverse(p - a);
            const Vec s = l * per, g = l * per2;
            const float k0 = std::sqrt(dot(s, s)), k1 = std::sqrt(dot(g, g)) + 1e-9f;
            way = frame * (g * (1 / k1));
            return k0 * (k0 - 1) / k1;
        }
        const Vec v = p - nearest(p);
        const float l = std::sqrt(dot(v, v)) + 1e-6f;
        way = v * (1 / l);
        return l - r0;
    }
    Vec nearest(Vec p) const { // on the triangle
        const Vec ab = b - a, ac = c - a, ap = p - a;
        const float d1 = dot(ab, ap), d2 = dot(ac, ap);
        if (d1 <= 0 && d2 <= 0) return a;
        const Vec bp = p - b;
        const float d3 = dot(ab, bp), d4 = dot(ac, bp);
        if (d3 >= 0 && d4 <= d3) return b;
        const float vc = d1 * d4 - d3 * d2;
        if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
        const Vec cp = p - c;
        const float d5 = dot(ab, cp), d6 = dot(ac, cp);
        if (d6 >= 0 && d5 <= d6) return c;
        const float vb = d5 * d2 - d1 * d6;
        if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
        const float va = d3 * d6 - d5 * d4;
        if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
        const float per_all = 1 / (va + vb + vc);
        return a + ab * (vb * per_all) + ac * (vc * per_all);
    }
};

Vec least(Vec a, Vec b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec most(Vec a, Vec b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

// The knee or elbow of two bones between a and c, on the side of `way`.
Vec joint(Vec a, Vec c, float l1, float l2, Vec way) {
    const Vec d = c - a;
    const float l = std::clamp(length(d), std::fabs(l1 - l2) + 0.3f, l1 + l2 - 0.05f);
    const Vec e = unit(d);
    const float x = (l1 * l1 + l * l - l2 * l2) / (2 * l), h = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
    return a + e * x + unit(way - e * dot(way, e)) * h;
}

// The whole frog in a pose, and its skin.
struct Frog {
    FrogKind kind = FrogKind::Green;
    FrogBuild f;
    std::vector<Shape> shapes;
    Vec middle, neck;
    Frame body, skull;
    Vec bezel; // the light it sends back
    bool portrait = false; // seen from the front

    void limb(Vec a, Vec b, float r0, float r1, float bulge, float melt, Part part, int seed, float side) {
        Shape s;
        s.kind = Shape::Limb;
        s.part = part;
        s.melt = melt;
        s.a = a;
        s.b = b;
        s.r0 = r0;
        s.r1 = r1;
        s.bulge = bulge;
        s.seed = seed;
        s.side = side;
        s.along = std::max(1e-3f, length(b - a));
        const Vec x = (b - a) * (1 / s.along), y = std::fabs(x.z) > 0.98f ? Vec{0, 1, 0} : unit(cross({0, 0, 1}, x));
        s.frame = {x, y, cross(x, y)};
        const float r = std::max(r0, r1) + std::max(0.0f, bulge);
        s.lo = least(a, b) - Vec{r, r, r};
        s.hi = most(a, b) + Vec{r, r, r};
        shapes.push_back(s);
    }
    void ball(const Frame& frame, Vec from, Vec at, Vec radii, float melt, Part part, float side = 0) {
        Shape s;
        s.kind = Shape::Ball;
        s.part = part;
        s.melt = melt;
        s.frame = frame;
        s.a = from + frame * at;
        s.c = radii;
        s.per = {1 / radii.x, 1 / radii.y, 1 / radii.z};
        s.per2 = s.per * s.per;
        s.side = side;
        const Vec x = frame.x * radii.x, y = frame.y * radii.y, z = frame.z * radii.z;
        const Vec half{std::sqrt(x.x * x.x + y.x * y.x + z.x * z.x), std::sqrt(x.y * x.y + y.y * y.y + z.y * z.y), std::sqrt(x.z * x.z + y.z * y.z + z.z * z.z)};
        s.lo = s.a - half;
        s.hi = s.a + half;
        shapes.push_back(s);
    }
    void web(Vec a, Vec b, Vec c) {
        Shape s;
        s.kind = Shape::Skin;
        s.part = Web;
        s.melt = 0.25f;
        s.a = a;
        s.b = b;
        s.c = c;
        s.r0 = 0.22f;
        s.lo = least(a, least(b, c)) - Vec{s.r0, s.r0, s.r0};
        s.hi = most(a, most(b, c)) + Vec{s.r0, s.r0, s.r0};
        shapes.push_back(s);
    }
    void toes(const FrogPose::Foot& foot, float side, bool back, float r) {
        const Frame m = facing(foot.way, foot.tip);
        const size_t n = back ? 5 : 4;
        const Part part = back ? Toe : Finger;
        const float share = back ? f.toes : f.fingers;
        std::array<Vec, 5> from, knuckle, tip;
        for (size_t i = 0; i < n; ++i) {
            const float own = float(i), a = (back ? kToeWay[i] : kFingerWay[i]) * kPi / 180 * foot.spread * side, l = (back ? kToe[i] : kFinger[i]) * share;
            const Vec way = m * Vec{std::cos(a), std::sin(a), 0}, across = m * Vec{-std::sin(a), std::cos(a), 0};
            const float curl = side * (own - (back ? 2.6f : 1.5f)) * 0.05f;
            from[i] = foot.at + m * Vec{0, (own - float(n - 1) * 0.5f) * side * (back ? 0.75f : 0.65f) * (0.4f + 0.6f * foot.spread), 0};
            knuckle[i] = from[i] + way * (l * 0.5f) + m.z * (back ? 0.75f : 0.85f) - across * (curl * l);
            tip[i] = from[i] + way * l - m.z * 0.45f;
            const float thick = r * (back ? 0.86f : 0.92f), thin = r * 0.62f;
            const int seed = int(i) * 7 + (back ? 100 : 50) + (side > 0);
            limb(from[i], knuckle[i], thick, thin * 1.12f, 0, 0.7f, part, seed, side);
            limb(knuckle[i], tip[i], thin * 1.12f, thin * 0.8f, 0, 0.4f, part, seed + 3, side);
            if (f.pad > 0.6f) {
                const float p = f.pad * (back ? 0.9f : 1.0f);
                ball(facing(foot.way + a, foot.tip), tip[i], {0.2f, 0, 0.15f}, {p * 1.1f, p, 0.5f}, 0.5f, Pad, side);
            }
        }
        for (size_t i = 0; back && f.web > 0 && i < 4; ++i) {
            const Vec under{0, 0, -0.2f}, a = mix(from[i], from[i + 1], 0.5f) + under;
            const bool full = f.web >= 0.5f;
            const Vec p = (full ? mix(knuckle[i], tip[i], sat(f.web * 2 - 1)) : mix(from[i], knuckle[i], f.web * 2)) + under;
            const Vec q = (full ? mix(knuckle[i + 1], tip[i + 1], sat(f.web * 2 - 1) * 0.45f) : mix(from[i + 1], knuckle[i + 1], f.web * 1.4f)) + under;
            const Vec hem = mix(mix(p, q, 0.5f), a, 0.22f); // the edge is drawn in
            web(a, p, hem);
            web(a, hem, q);
        }
    }

    void pose(const FrogPose& p) {
        kind = p.kind;
        f = frog_build(kind);
        if (portrait) f.head *= 1.36f, f.eye *= 1.25f, f.thigh *= 0.7f, f.shank *= 0.7f, f.toes *= 0.62f, f.fingers *= 0.75f; // it is seen very small: its face counts
        shapes.clear();
        middle = p.at;
        body = facing(p.yaw, p.pitch, p.roll);
        neck = middle + body * Vec{7, 0, 0};
        skull = facing(p.yaw + p.head, portrait ? 0.16f : p.pitch * 0.55f, p.roll * 0.5f);
        const float w = f.wide, h = f.high, k = f.head;
        const auto trunk = [&](Vec at, Vec r, float melt) { ball(body, middle, at, r, melt, Body); };
        const auto head = [&](Vec at, Vec r, float melt) { ball(skull, neck, at * k, r * k, melt, Body); };
        trunk({-4.5f, 0, -0.2f}, {16.5f, (9.9f + p.breath * 0.45f) * w, 7.2f * h}, 0);
        trunk({-17, 0, 0.1f}, {9.3f, 5.2f * w, 5.2f * h}, 6);
        trunk({-9, 0, 2.6f * h}, {10, 4.6f * w, 5.2f * h}, 5); // the hump of its hips
        trunk({-2, 0, -2.6f}, {13, (10.3f + p.breath * 0.8f) * w, 5 * h}, 4);
        trunk({4, 0, 0.2f}, {8, 8.9f * w, 6.3f * h}, 4);
        head({4.5f, 0, -0.2f}, {9.5f, 8.7f, 5.2f}, 5);
        head({3, 0, -2.4f}, {10, 9.3f, 3.9f + p.throat * 0.7f}, 3);
        head({11.2f, 0, -0.6f}, {7.4f, 5.5f, 3.9f}, 4.5f);
        head({14.6f, 0, -0.8f}, {4.6f, 3.6f, 3.1f}, 3);
        for (int i = 0; i < 2; ++i) {
            const float s = i ? 1.0f : -1.0f, e = f.eye;
            const Vec at{portrait ? 8.2f : 6.6f, s * (5.9f + f.eye_out), portrait ? 4.4f : 3.9f};
            head(at + (portrait ? Vec{-2.4f, 0, 0.35f} : Vec{0, -s * 0.35f, 0.25f}), Vec{e * 1.32f, e * 1.05f, e * 1.04f} * (1 / k), 2.4f); // the lid
            // Shut, the eye sinks into the head.
            ball(skull, neck, (at + Vec{0.40f, s * 1.05f, 0.18f} + (portrait ? Vec{-6, -s * 2.2f, -0.8f} : Vec{-0.1f, -s * 1.9f, -2.3f}) * p.blink) * k, {e, e, e}, 0, Eye, s);
            if (p.sac > 0.02f) {
                const float r = 5 * p.sac;
                ball(skull, neck, Vec{1.5f, s * (8.6f + r * 0.62f), -1.8f} * k, {r * 1.08f, r, r * 0.95f}, 1.2f * (1 - 0.5f * p.sac), Sac, s);
            }
        }
        if (p.tongue) {
            const Vec mouth = neck + skull * (Vec{17.5f, 0, -1.6f} * k), tip = p.tongue_tip;
            limb(mouth, tip, 1.1f, 0.85f, 0, 0, Tongue, 0, 0);
            limb(tip - unit(tip - mouth) * 1.5f, tip, 1.25f, 1.6f, 0, 0.8f, Tongue, 0, 0);
        }
        const float t = f.thick, small = t * 0.5f + 0.5f;
        for (int s = 0; s < 2; ++s) {
            const float sd = s ? 1.0f : -1.0f;
            const FrogPose::Foot &hand = p.foot[size_t(s)], &foot = p.foot[size_t(2 + s)];
            const Vec shoulder = middle + body * Vec{4.5f, sd * 7.4f * w, -2.2f}, wrist = hand.at + Vec{0, 0, 0.6f};
            const Vec elbow = joint(shoulder, wrist, f.arm, f.forearm, hand.bend);
            limb(shoulder, elbow, 2.7f * t, 1.75f * t, 0.35f * t, 2.6f, Arm, 11 + s, sd);
            limb(elbow, wrist, 1.75f * t, 1.15f * t, 0.55f * t, 0.8f, Forearm, 21 + s, sd);
            toes(hand, sd, false, 1.05f * small);
            const Vec hip = middle + body * Vec{-18.5f, sd * 4.6f * w, 0.2f};
            const Vec knee = joint(hip, p.ankle[size_t(s)], f.thigh, f.shank, foot.bend), d = p.ankle[size_t(s)] - knee;
            const Vec heel = knee + unit(d) * std::min(length(d), f.shank + 1.5f);
            limb(hip, knee, 3.9f * t, 2.5f * t, 1.5f * t, 2.6f, Thigh, 31 + s, sd);
            limb(knee, heel, 2.35f * t, 1.45f * t, 1.35f * t, 0.55f, Shank, 41 + s, sd);
            limb(heel, foot.at, 1.45f * t, 1.25f * t, 0.05f, 0.7f, Ankle, 51 + s, sd);
            toes(foot, sd, true, 1.12f * small);
        }
    }

    // Seen from elsewhere: all of it turned round 0, 0, 0.
    void turn(const Frame& by) {
        middle = by * middle;
        neck = by * neck;
        body = by * body;
        skull = by * skull;
        for (Shape& s : shapes) {
            const Vec at = (s.lo + s.hi) * 0.5f, half = (s.hi - s.lo) * 0.5f, now = by * at;
            const Vec wide{std::fabs(by.x.x) * half.x + std::fabs(by.y.x) * half.y + std::fabs(by.z.x) * half.z, std::fabs(by.x.y) * half.x + std::fabs(by.y.y) * half.y + std::fabs(by.z.y) * half.z,
                           std::fabs(by.x.z) * half.x + std::fabs(by.y.z) * half.y + std::fabs(by.z.z) * half.z};
            s.lo = now - wide;
            s.hi = now + wide;
            s.a = by * s.a;
            if (s.kind != Shape::Ball) s.b = by * s.b;
            if (s.kind == Shape::Skin) s.c = by * s.c;
            s.frame = by * s.frame;
        }
    }

    // The distance to the frog and the way out, of the shapes in `list`. `drop` is
    // how far down one can go without passing through any of them: each is
    // convex, so its slope tells.
    float distance(Vec p, const std::vector<uint16_t>& list, Vec& way, float& drop) const {
        float d = 1e9f;
        drop = 1e9f;
        for (const uint16_t i : list) {
            const Shape& s = shapes[i];
            // Too far to change anything: its box says so.
            const float off = std::max({s.lo.x - p.x, p.x - s.hi.x, s.lo.y - p.y, p.y - s.hi.y, s.lo.z - p.z, p.z - s.hi.z});
            if (off > d + s.melt) {
                const float aside = std::max({s.lo.x - p.x, p.x - s.hi.x, s.lo.y - p.y, p.y - s.hi.y});
                if (aside < s.melt * 0.25f) drop = std::min(drop, off - s.melt * 0.25f);
                continue;
            }
            Vec g;
            float e = s.distance(p, g);
            if (s.part == Body && kind == FrogKind::Green) { // the two folds down its back
                const Vec l = body.inverse(p - middle);
                if (l.z > 0 && l.x < 4 && l.x > -20) {
                    const float y = std::fabs(l.y) - (6.3f - 0.012f * (l.x + 4) * (l.x + 4));
                    if (std::fabs(y) < 1.6f) {
                        const float fold = 0.42f * std::exp(-y * y * 1.8f) * ease(-20, -15, l.x) * (1 - ease(1, 4, l.x));
                        e -= fold;
                        g = g + body.y * (3.6f * y * fold * (l.y < 0 ? -1.0f : 1.0f));
                    }
                }
            }
            drop = std::min(drop, (e - s.melt * 0.25f) / std::max(g.z, 0.05f));
            if (s.melt <= 0) {
                if (e < d) d = e, way = g;
                continue;
            }
            const float near = s.melt - std::fabs(e - d);
            if (near <= 0) {
                if (e < d) d = e, way = g;
                continue;
            }
            const float half = near / s.melt * 0.5f;
            way = e < d ? mix(g, way, half) : mix(way, g, half);
            d = std::min(d, e) - near * half * 0.5f;
        }
        return d;
    }

    Vec mouth(Vec skin, Vec q) const;
    Vec trunk_skin(Vec p) const;
    Vec limb_skin(const Shape& s, Vec p) const;
    Vec eye(const Shape& s, Vec p) const;
    Vec around(Vec r) const { // what a wet skin reflects
        Vec c = mix(bezel * 0.8f, {0.36f, 0.40f, 0.46f}, ease(-0.1f, 0.8f, r.z));
        const float sun = dot(r, kSun), window = dot(r, kWindow);
        if (sun > 0.93f) c = c + Vec{6, 5.7f, 5.2f} * ease(0.93f, 0.975f, sun);
        if (window > 0.90f) c = c + Vec{0.9f, 1, 1.25f} * ease(0.90f, 0.97f, window);
        return c;
    }
};

// ---------------------------------------------------------------- skins

struct Skins { // converted once
    Vec leaf = colour(0x6c8a2e), moss = colour(0x3f5a1c), dark = colour(0x2f4216), rump = colour(0x74703a), spot = colour(0x1f2412), fold = colour(0x9c8440),
        line = colour(0xb4c178), belly = colour(0xc9c9a0), ear = colour(0x5a4a24), nostril = colour(0x141408), limb = colour(0x68802f), limb2 = colour(0x43591f),
        toe = colour(0x7f8450), toe2 = colour(0x5f6636), bar = colour(0x20260f), under = colour(0xcac49a);
    Vec green = colour(0x4c9a1e), green2 = colour(0x2f7413), green3 = colour(0x6fae30), fleck = colour(0xe8f2c8), blue = colour(0x1f3f9c), cream = colour(0xf0dc8a),
        white = colour(0xf2efe2), nostril2 = colour(0x1c3808), leg = colour(0x4a951e), leg2 = colour(0x2d7012), orange = colour(0xcc6a1a), orange2 = colour(0xa8480a), flank = colour(0x3558b4);
    Vec sky = colour(0x2270bd), sky2 = colour(0x11479a), deep = colour(0x123f9a), black = colour(0x05070f), dleg = colour(0x1a4fb4), dleg2 = colour(0x0d2f86), dtoe = colour(0x123a94), dtoe2 = colour(0x0a205c);
    Vec gold = colour(0xb8892a), brown = colour(0x4e3010), glow = colour(0xe0c060), red = colour(0xc81408), red2 = colour(0x700303), night = colour(0x2c1e12), night2 = colour(0x120b06),
        pupil = colour(0x030303), socket = colour(0x1b1a0a);
    Vec tongue = colour(0xd8707a), sac = colour(0x5c6156), sac2 = colour(0x8a8f80), web = colour(0x5d5f35), web2 = colour(0xc87428);
};
const Skins kSkin;

// In a portrait, the line of its mouth, which goes up at the corners.
Vec Frog::mouth(Vec skin, Vec q) const {
    if (!portrait || q.x < 1) return skin;
    const float side = std::fabs(q.y), line = q.z + 2.9f - 0.052f * side * side;
    return mix(skin, kSkin.nostril, (1 - ease(0.30f, 0.62f, std::fabs(line))) * (1 - ease(6.8f, 7.6f, side)) * 0.92f);
}

Vec Frog::trunk_skin(Vec w) const {
    const Skins& c = kSkin;
    const Vec l = body.inverse(w - middle), q = skull.inverse(w - neck) * (1 / f.head);
    const float side = std::fabs(l.y), n = fractal(l * 0.35f + Vec{5, 2, 9}), m = grain(l * 1.6f);
    const float s = q.y > 0 ? 1.0f : -1.0f, below = l.x > 7 ? q.z : l.z;
    float own = 0;
    if (kind == FrogKind::Green) {
        Vec v = mix(c.leaf, c.moss, ease(0.3f, 0.68f, n));
        v = mix(v, c.dark, ease(0.55f, 0.8f, grain(l * 2.6f)) * 0.35f);
        v = mix(v, c.rump, (1 - ease(-14, 0, l.x)) * 0.45f);
        const float d = spots(l.x * 0.19f + n * 0.5f, l.y * 0.20f + 30 + m * 0.12f, own);
        float spot = own > 0.18f ? 1 - ease(0.20f + 0.13f * own, 0.27f + 0.15f * own, d + (m - 0.5f) * 0.1f) : 0.0f;
        spot *= ease(1, 2, side) * (1 - 0.8f * ease(6, 12, q.x));
        v = mix(v, c.spot, spot * 0.92f);
        const float y = side - (6.3f - 0.012f * (l.x + 4) * (l.x + 4));
        v = mix(v, c.fold, std::exp(-y * y * 1.3f) * ease(-21, -16, l.x) * (1 - ease(2, 5, l.x)) * 0.8f);
        const float line = (1 - ease(0.45f, 0.95f, std::fabs(l.y + (grain({l.x * 0.2f, 21, 5}) * 2 - 1) * 0.35f))) * (1 - ease(13, 17, q.x));
        v = mix(v, c.line, line * 0.75f);
        v = mix(v, c.belly, 1 - ease(-4.5f, -1.5f, below));
        const Vec ear = q - Vec{1.2f, s * 8.4f, 0.6f}, nose = q - Vec{14.6f, s * 1.9f, 2};
        v = mix(v, c.ear, (1 - ease(1.6f, 2.1f, length({ear.x, ear.y * 0.3f, ear.z}))) * 0.8f);
        return mouth(mix(v, c.nostril, (1 - ease(0.3f, 0.65f, length(nose))) * 0.9f), q);
    }
    if (kind == FrogKind::Tree) {
        Vec v = mix(c.green, c.green2, ease(0.25f, 0.75f, n) * 0.85f);
        v = mix(v, c.green3, ease(0.6f, 0.85f, m) * 0.25f);
        const float d = spots(l.x * 0.11f, l.y * 0.13f + 9, own);
        if (own > 0.72f) v = mix(v, c.fleck, (1 - ease(0.05f, 0.075f, d)) * 0.8f);
        // Its flanks: blue, barred with cream.
        const float flank = ease(7, 8.3f, side + std::max(0.0f, -l.z) * 0.55f) * ease(-16, -12, l.x) * (1 - ease(2, 5, l.x));
        if (flank > 0) v = mix(v, mix(c.blue, c.cream, ease(0.1f, 0.5f, std::sin(l.x * 1.25f + side * 0.5f))), flank);
        v = mix(v, c.white, (1 - ease(-4.5f, -2.2f, below)) * (1 - flank));
        return mouth(mix(v, c.nostril2, (1 - ease(0.25f, 0.55f, length(q - Vec{14.6f, s * 1.7f, 2}))) * 0.8f), q);
    }
    Vec v = mix(c.sky, c.sky2, ease(0.3f, 0.7f, n));
    v = mix(v, c.deep, (1 - ease(-5, 0, l.z)) * 0.6f);
    const float d = spots(l.x * 0.19f + m * 0.12f, l.y * 0.20f + 17 + n * 0.3f, own);
    return mouth(own > 0.12f ? mix(v, c.black, (1 - ease(0.17f + 0.20f * own, 0.215f + 0.22f * own, d + (m - 0.5f) * 0.06f)) * 0.97f) : v, q);
}

Vec Frog::limb_skin(const Shape& s, Vec w) const {
    const Skins& c = kSkin;
    const Vec l = s.frame.inverse(w - s.a);
    const bool toe = s.part == Toe || s.part == Finger || s.part == Pad;
    const float t = sat(l.x / s.along), r = std::max(0.5f, s.kind == Shape::Limb ? s.radius(t) : s.c.z), up = l.z / r;
    const Vec o{l.x + float(s.seed) * 13, l.y, l.z};
    const float n = fractal(o * 0.45f);
    if (kind == FrogKind::Green) {
        const float m = grain(o * 1.7f);
        Vec v = toe ? mix(c.toe, c.toe2, n) : mix(mix(c.limb, c.limb2, ease(0.3f, 0.7f, n)), c.dark, ease(0.55f, 0.8f, m) * 0.3f);
        const auto bars = [&](float per, float from, float low, float high) { return ease(low, high, std::sin(t * per + from + n * 2) * 0.5f + 0.5f); };
        float bar = 0;
        if (s.part == Thigh) bar = bars(17, 1, 0.55f, 0.8f);
        if (s.part == Shank) bar = bars(18, 2.4f, 0.55f, 0.8f);
        if (s.part == Ankle) bar = bars(13, 0, 0.6f, 0.85f);
        if (s.part == Forearm || s.part == Arm) bar = bars(9, 1, 0.72f, 0.9f) * 0.8f;
        if (s.part == Toe) bar = ease(0.62f, 0.8f, grain(o * 0.5f)) * 0.6f;
        v = mix(v, c.bar, bar * 0.88f * ease(-0.3f, 0.3f, up + 0.2f));
        return mix(v, c.under, (1 - ease(-0.8f, -0.2f, up)) * 0.8f);
    }
    if (kind == FrogKind::Tree) {
        const Vec g = mix(c.leg, c.leg2, n), hot = mix(c.orange, c.orange2, n);
        if (toe) return hot;
        const float side = std::sqrt(sat(1 - up * up));
        switch (s.part) {
        case Ankle: return mix(g, hot, ease(0.35f, 0.75f, side) * 0.9f);
        case Thigh: return mix(g, mix(c.flank, hot, ease(0.72f, 0.95f, t)), ease(0.62f, 0.85f, side));
        case Arm: return mix(mix(g, c.flank, 0.3f), c.flank, ease(0.5f, 0.9f, side));
        case Forearm: return mix(g, hot, ease(0.72f, 0.95f, side) * 0.8f);
        default: return mix(g, hot, ease(0.8f, 1, side) * 0.7f);
        }
    }
    if (toe) return mix(c.dtoe, c.dtoe2, n);
    float own = 0;
    const float d = spots(l.x * 0.26f + float(s.seed), std::atan2(l.y, l.z) * 0.7f + grain(o * 1.7f) * 0.2f, own);
    return mix(mix(c.dleg, c.dleg2, ease(0.3f, 0.7f, n)), c.black, (1 - ease(0.17f + 0.1f * own, 0.23f + 0.1f * own, d)) * 0.9f);
}

Vec Frog::eye(const Shape& s, Vec w) const {
    const Skins& c = kSkin;
    const Vec l = unit(s.frame.inverse(w - s.a)), axis = unit(portrait ? Vec{0.92f, s.side * 0.36f, 0.16f} : Vec{0.30f, s.side * 0.80f, 0.56f});
    const Vec u = unit(Vec{1, 0, 0} - axis * axis.x), v = cross(axis, u);
    const float a = dot(l, u), b = dot(l, v), r = std::acos(std::clamp(dot(l, axis), -1.0f, 1.0f)), round = std::atan2(b, a);
    const float rays = grain({round * 7 + 40, r * 5, 1}) * 0.6f + grain({round * 19 + 80, r * 3, 4}) * 0.4f;
    Vec iris;
    float pupil;
    if (kind == FrogKind::Green) {
        iris = mix(c.gold, c.brown, ease(0.3f, 0.7f, rays));
        pupil = std::hypot(a / 0.62f, b / 0.40f); // lying
    } else if (kind == FrogKind::Tree) {
        iris = mix(c.red, c.red2, ease(0.3f, 0.8f, rays));
        pupil = std::hypot(a / 0.16f, b / 0.52f); // standing
    } else {
        iris = mix(c.night, c.night2, rays);
        pupil = std::hypot(a / 0.4f, b / 0.32f);
    }
    Vec col = mix(c.pupil, iris, ease(0.92f, 1.08f, pupil));
    if (kind == FrogKind::Green) col = mix(col, c.glow, (1 - ease(0, 0.13f, std::fabs(pupil - 1.12f))) * 0.7f);
    return mix(col, kind == FrogKind::Dart ? c.black : c.socket, ease(1.12f, 1.25f, r));
}

// Which skins run into one another: neighbours of one limb, or of the trunk.
bool joined(Part a, float side_a, Part b, float side_b) {
    static constexpr std::array<uint8_t, 13> kRank = {0, 1, 2, 3, 4, 1, 2, 4, 5, 4, 9, 9, 9}, kLimb = {0, 1, 1, 1, 1, 2, 2, 2, 0, 1, 7, 8, 9};
    const int ra = kRank[a], rb = kRank[b], la = kLimb[a], lb = kLimb[b];
    if (ra == 9 || rb == 9 || side_a * side_b < 0) return false;
    if (a != Body && b != Body && a != Pad && b != Pad && la != lb) return false;
    const int far = std::abs(ra - rb);
    return far <= 1 || (la == 2 && lb == 2 && far == 2 && ra + rb == 6); // the hand follows the forearm
}

// Three box blurs in a row: close to a Gaussian.
void soften(std::vector<float>& a, std::vector<float>& tmp, std::vector<float>& sums, int w, int h, float sigma) {
    const int r = std::max(1, int(sigma * 0.95f + 0.5f));
    const float k = 1.0f / float(2 * r + 1);
    tmp.resize(a.size());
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
        sums.assign(size_t(w), 0.0f);
        for (int y = 0; y < std::min(r, h); ++y)
            for (int x = 0; x < w; ++x) sums[size_t(x)] += tmp[size_t(y * w + x)];
        for (int y = 0; y < h; ++y) {
            if (y + r < h)
                for (int x = 0; x < w; ++x) sums[size_t(x)] += tmp[size_t((y + r) * w + x)];
            if (y - r - 1 >= 0)
                for (int x = 0; x < w; ++x) sums[size_t(x)] -= tmp[size_t((y - r - 1) * w + x)];
            for (int x = 0; x < w; ++x) a[size_t(y * w + x)] = sums[size_t(x)] * k;
        }
    }
}

const std::array<uint8_t, 4097>& srgb_table() {
    static const std::array<uint8_t, 4097> kTable = [] {
        std::array<uint8_t, 4097> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            const float c = float(i) / 4096.0f;
            t[i] = uint8_t(255.0f * (c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f) + 0.5f);
        }
        return t;
    }();
    return kTable;
}
uint32_t to_srgb(float v) { return srgb_table()[size_t(sat(v) * 4096)]; }

} // namespace

const FrogBuild& frog_build(FrogKind k) { return kBuilds[size_t(k)]; }

// ---------------------------------------------------------------- picture

struct FrogBody::Work {
    static constexpr int kFine = 2;  // points a pixel, each way
    static constexpr int kTile = 8;  // points
    static constexpr float kNothing = -1e9f;
    struct Point {
        Vec n, c;
        float gloss = 0;
        bool eye = false;
    };

    Frog frog;
    int w = 0, h = 0; // points
    float ox = 0, oy = 0, per = 1; // mm of the corner; points in a mm
    std::vector<float> depth;
    std::vector<Point> points;
    std::vector<Vec> light;
    std::vector<float> coarse; // the highest point of each pixel
    std::array<std::vector<float>, 6> shade;
    std::vector<float> tmp, sums, dark;

    // Helpers beside the caller: the picture is cut in bands.
    std::mutex m;
    std::condition_variable go, done;
    const std::function<void(int)>* job = nullptr;
    int bands = 0, taken = 0, busy = 0;
    bool stop = false;
    std::vector<std::thread> helpers;

    Work() {
        srgb_table();
        const int count = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 4);
        for (int i = 0; i < count; ++i) helpers.emplace_back([this] { help(); });
    }
    ~Work() {
        {
            const std::lock_guard lock(m);
            stop = true;
        }
        go.notify_all();
        for (auto& t : helpers) t.join();
    }
    void help() {
        std::unique_lock lock(m);
        for (;;) {
            go.wait(lock, [this] { return stop || (job && taken < bands); });
            if (stop) return;
            work(lock);
        }
    }
    void work(std::unique_lock<std::mutex>& lock) {
        while (job && taken < bands) {
            const int band = taken++;
            const auto* f = job;
            ++busy;
            lock.unlock();
            (*f)(band);
            lock.lock();
            --busy;
        }
        if (busy == 0) done.notify_all();
    }
    void share(int count, const std::function<void(int)>& f) {
        std::unique_lock lock(m);
        job = &f;
        bands = count;
        taken = 0;
        go.notify_all();
        work(lock);
        done.wait(lock, [this] { return busy == 0 && taken >= bands; });
        job = nullptr;
    }

    // First one point a pixel, in tiles that know which shapes are theirs; then,
    // on the edges and the eyes only, all of a pixel's points.
    struct Tile {
        std::vector<uint16_t> list;
        float top = 0, bottom = 0;
    };
    struct Seen { // a pixel's middle
        float z = kNothing;
        Vec n;
        int own = -1; // the shape there
        float away = 0;
    };
    std::vector<Tile> tiles;
    std::vector<Seen> seen;

    void look(int band) { // one row of tiles
        const int pixels = kTile / kFine, wide = w / kFine, y0 = band * pixels, y1 = std::min(h / kFine, y0 + pixels), columns = (wide + pixels - 1) / pixels;
        for (int column = 0; column < columns; ++column) {
            const int x0 = column * pixels, x1 = std::min(wide, x0 + pixels);
            const float mm = float(kFine) / per;
            const float ax = ox + float(x0) * mm, ay = oy + float(y0) * mm, bx = ox + float(x1) * mm, by = oy + float(y1) * mm;
            Tile& t = tiles[size_t(band * columns + column)];
            t.list.clear();
            t.top = kNothing;
            t.bottom = 1e9f;
            bool any = false;
            for (size_t i = 0; i < frog.shapes.size(); ++i) {
                const Shape& s = frog.shapes[i];
                const float more = s.part == Eye ? 0.12f : s.part == Body ? 6.2f : std::max(s.melt, 2.7f) + 0.12f, swell = s.part == Body ? 1.6f : 0.2f;
                if (s.lo.x - more > bx || s.hi.x + more < ax || s.lo.y - more > by || s.hi.y + more < ay) continue;
                any = any || !(s.lo.x - swell > bx || s.hi.x + swell < ax || s.lo.y - swell > by || s.hi.y + swell < ay);
                t.list.push_back(uint16_t(i));
                t.top = std::max(t.top, s.hi.z + 0.6f);
                t.bottom = std::min(t.bottom, s.lo.z);
            }
            if (!any) t.list.clear();
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) {
                    Seen& p = seen[size_t(y * wide + x)];
                    p = {};
                    if (t.list.empty()) continue;
                    p.z = fall(float(x) + 0.5f, float(y) + 0.5f, t, p.n);
                    if (p.z != kNothing) p.own = owner(at(float(x) + 0.5f, float(y) + 0.5f, p.z), t, p.away);
                }
        }
    }
    Vec at(float x, float y, float z) const { return {ox + x * float(kFine) / per, oy + y * float(kFine) / per, z}; } // x, y in pixels
    // Down to the frog at a point of the picture: its height there.
    float fall(float x, float y, const Tile& t, Vec& n) const {
        Vec p = at(x, y, t.top);
        float d = 1e9f, drop = 0;
        for (int step = 0; step < 48; ++step) {
            d = frog.distance(p, t.list, n, drop);
            if (std::fabs(d) < 0.03f) break;
            // Close to it, straight down its slope.
            p.z -= d < 0 ? std::max(d / std::max(n.z, 0.4f), -0.6f) : std::max(d < 0.25f ? d / std::max(n.z, 0.5f) : d * 0.95f, drop * 0.98f);
            if (p.z < t.bottom - 0.1f) return kNothing;
        }
        if (std::fabs(d) > 0.3f) return kNothing; // more than a crease
        n = unit(n);
        n.z = std::max(n.z, 0.0f);
        return p.z;
    }
    static float beyond(const Shape& s, Vec p) { return std::max({s.lo.x - p.x, p.x - s.hi.x, s.lo.y - p.y, p.y - s.hi.y, s.lo.z - p.z, p.z - s.hi.z}); }
    int owner(Vec p, const Tile& t, float& away) const {
        int own = -1;
        away = 1e9f;
        for (const uint16_t i : t.list) {
            if (beyond(frog.shapes[i], p) >= away) continue;
            Vec g;
            const float e = frog.shapes[i].distance(p, g);
            if (e < away) away = e, own = i;
        }
        return own;
    }

    void trace(int band) {
        const int pixels = kTile / kFine, wide = w / kFine, high = h / kFine, columns = (wide + pixels - 1) / pixels;
        for (int y = band * pixels; y < std::min(high, (band + 1) * pixels); ++y)
            for (int x = 0; x < wide; ++x) {
                const Tile& t = tiles[size_t(band * columns + x / pixels)];
                if (t.list.empty()) continue;
                const Seen& here = seen[size_t(y * wide + x)];
                const bool eye = here.own >= 0 && frog.shapes[size_t(here.own)].part == Eye;
                bool edge = eye;
                for (const auto& [i, j] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
                    if (edge) break;
                    if (x + i < 0 || y + j < 0 || x + i >= wide || y + j >= high) continue;
                    const Seen& next = seen[size_t((y + j) * wide + x + i)];
                    if ((next.own < 0) != (here.own < 0)) edge = true;
                    else if (here.own >= 0) edge = std::fabs(next.z - here.z) > 3.2f * float(kFine) / per || dot(next.n, here.n) < 0.8f;
                }
                if (here.own < 0 && !edge) continue;
                const Shape* skin_of = nullptr; // what the pixel's skin was worked out for
                float skin_z = 0;
                Vec skin, tilt;
                for (int j = 0; j < kFine; ++j)
                    for (int i = 0; i < kFine; ++i) {
                        const float px = float(x) + (float(i) + 0.5f) / float(kFine), py = float(y) + (float(j) + 0.5f) / float(kFine);
                        Seen s = here;
                        if (edge) {
                            s.z = fall(px, py, t, s.n);
                            if (s.z == kNothing) continue;
                            s.own = owner(at(px, py, s.z), t, s.away);
                            if (s.own < 0) continue;
                        }
                        const size_t to = size_t(y * kFine + j) * size_t(w) + size_t(x * kFine + i);
                        const Shape& own = frog.shapes[size_t(s.own)];
                        const Vec p = at(edge ? px : float(x) + 0.5f, edge ? py : float(y) + 0.5f, s.z);
                        depth[to] = s.z;
                        Point& q = points[to];
                        q.gloss = own.part == Sac ? 1.1f : frog.f.gloss;
                        q.eye = own.part == Eye;
                        q.n = s.n;
                        if (q.eye) {
                            q.c = frog.eye(own, p);
                            continue;
                        }
                        if (&own != skin_of || std::fabs(p.z - skin_z) > 1.2f) {
                            skin_of = &own;
                            skin_z = p.z;
                            paint(p, own, s.away, t.list, skin, tilt);
                        }
                        q.c = skin;
                        if (own.part != Sac && own.part != Tongue) q.n = unit(s.n - tilt);
                    }
            }
    }
    void paint(Vec p, const Shape& own, float nearest, const std::vector<uint16_t>& list, Vec& skin, Vec& tilt) const {
        tilt = {};
        if (own.part == Tongue) {
            skin = kSkin.tongue;
            return;
        }
        if (own.part == Sac) {
            skin = mix(kSkin.sac, kSkin.sac2, fractal(p * 0.6f)) * mix(1.15f, 0.8f, unit(p - own.a).z);
            return;
        }
        Vec sum{};
        float all = 0;
        bool trunk = false;
        for (const uint16_t i : list) {
            const Shape& shape = frog.shapes[i];
            if ((trunk && shape.part == Body) || beyond(shape, p) - nearest > 2.2f || !joined(own.part, own.side, shape.part, shape.side)) continue;
            Vec g;
            const float away = shape.distance(p, g);
            if (away - nearest > 2.2f) continue;
            const bool edge = (own.part == Body) != (shape.part == Body), same = own.part == shape.part;
            float share = std::exp(-(away - nearest) * (edge ? 2.4f : same ? 1.7f : 3.2f));
            if (share < 0.03f) continue;
            if (shape.part == Body) {
                trunk = true;
                sum = sum + frog.trunk_skin(p) * share;
            } else if (shape.part == Web) {
                share *= 0.5f;
                sum = sum + (frog.kind == FrogKind::Green ? kSkin.web : kSkin.web2) * share;
            } else {
                sum = sum + frog.limb_skin(shape, p) * share;
            }
            all += share;
        }
        skin = sum * (1 / std::max(all, 1e-4f));
        // The skin's grain.
        const bool big = own.part == Body || own.part == Thigh || own.part == Shank;
        const Frame& frame = own.part == Body ? frog.body : own.frame;
        const Vec l = own.part == Body ? frame.inverse(p - frog.middle) : frame.inverse(p - own.a) + Vec{float(own.seed) * 5, 0, 0};
        const Vec a = l * (frog.kind == FrogKind::Green ? 1.5f : 2.1f), b = l * 4.6f;
        const float a0 = grain(a), b0 = grain(b);
        const Vec d{grain(a + Vec{0.25f, 0, 0}) - a0 + (grain(b + Vec{0.3f, 0, 0}) - b0) * 0.4f, grain(a + Vec{0, 0.25f, 0}) - a0 + (grain(b + Vec{0, 0.3f, 0}) - b0) * 0.4f,
                    grain(a + Vec{0, 0, 0.25f}) - a0 + (grain(b + Vec{0, 0, 0.3f}) - b0) * 0.4f};
        tilt = frame * d * (frog.f.bumps * (big ? 1.35f : 0.8f));
    }

    void lit(int band, float lowest) {
        const int cw = w / kFine, ch = h / kFine;
        const float pixels = per / float(kFine); // in a mm
        const auto top = [&](float x, float y) {
            const int cx = int(x), cy = int(y);
            return x < 0 || y < 0 || cx >= cw || cy >= ch ? kNothing : coarse[size_t(cy * cw + cx)];
        };
        static constexpr std::array<Vec, 8> kRound = {{{1, 0, 0}, {0.7f, 0.7f, 0}, {0, 1, 0}, {-0.7f, 0.7f, 0}, {-1, 0, 0}, {-0.7f, -0.7f, 0}, {0, -1, 0}, {0.7f, -0.7f, 0}}};
        const float sx = kSun.x / kSun.z * pixels, sy = kSun.y / kSun.z * pixels;
        for (int cy = band * 4; cy < std::min(ch, band * 4 + 4); ++cy)
            for (int cx = 0; cx < cw; ++cx) {
                // What stands in the light's way, and round about: once a pixel.
                const float high = coarse[size_t(cy * cw + cx)];
                if (high == kNothing) continue;
                const float px = float(cx) + 0.5f, py = float(cy) + 0.5f, jitter = 0.8f + 0.4f * at_corner(cx, cy, 1);
                float low = 1e9f;
                for (int j = 0; j < kFine; ++j)
                    for (int i = 0; i < kFine; ++i) {
                        const float z = depth[size_t(cy * kFine + j) * size_t(w) + size_t(cx * kFine + i)];
                        if (z != kNothing) low = std::min(low, z);
                    }
                const bool split = high - low > 1.5f; // an edge: each height on its own
                float shadow[2] = {0, 0}, closed[2] = {0, 0};
                for (int g = 0; g < (split ? 2 : 1); ++g) {
                    const float z = split ? (g ? high : low) : (high + low) * 0.5f;
                    for (int i = 1; i <= 14; ++i) {
                        const float s = 0.24f * float(i) * (1 + 0.09f * float(i)) * jitter, over = top(px + sx * s, py + sy * s) - (z + s);
                        if (over > 0.15f) shadow[g] = std::max(shadow[g], sat(over / 0.7f) * (1 - float(i) / 23));
                    }
                    for (int ring = 0; ring < 2; ++ring)
                        for (const Vec& way : kRound) {
                            const float s = (ring ? 4.2f : 1.6f) * jitter, over = top(px + way.x * s * pixels, py + way.y * s * pixels) - z;
                            if (over > 0) closed[g] += sat(over / s * 0.75f);
                        }
                }
                for (int j = 0; j < kFine; ++j)
                    for (int i = 0; i < kFine; ++i) {
                        const size_t at = size_t(cy * kFine + j) * size_t(w) + size_t(cx * kFine + i);
                        const float z = depth[at];
                        if (z == kNothing) continue;
                        const int g = split && high - z < z - low;
                        light[at] = shine(points[at], z, shadow[g], closed[g], lowest);
                    }
            }
    }
    // sw x sh pixels whose corner is at left, top; `near` pixels in a mm, 0, 0 at mx, my.
    void draw(float near, int left, int top, int sw, int sh, float mx, float my, float lowest) {
        w = sw * kFine;
        h = sh * kFine;
        per = near * float(kFine);
        ox = (float(left) - mx) / near;
        oy = (float(top) - my) / near;
        const size_t all = size_t(w) * size_t(h);
        depth.assign(all, kNothing);
        points.resize(all);
        light.resize(all);
        seen.resize(size_t(sw) * size_t(sh));
        const int bands = (h + kTile - 1) / kTile;
        tiles.resize(size_t(bands) * size_t((w + kTile - 1) / kTile));
        share(bands, [&](int band) { look(band); });
        share(bands, [&](int band) { trace(band); });
        coarse.resize(size_t(sw) * size_t(sh));
        for (int y = 0; y < sh; ++y)
            for (int x = 0; x < sw; ++x) {
                const float *a = &depth[size_t(y * 2) * size_t(w) + size_t(x * 2)], *b = a + w;
                coarse[size_t(y * sw + x)] = std::max({a[0], a[1], b[0], b[1]});
            }
        share((sh + 3) / 4, [&](int band) { lit(band, lowest); });
    }
    // The colour of a pixel, and how much of it is covered.
    float pixel(int x, int y, Vec& c) const {
        const size_t row = size_t(y * 2) * size_t(w) + size_t(x * 2);
        int hits = 0;
        c = {};
        for (const size_t i : {row, row + 1, row + size_t(w), row + size_t(w) + 1}) {
            if (depth[i] == kNothing) continue;
            c = c + light[i];
            ++hits;
        }
        if (hits) c = c * (1 / float(hits));
        return float(hits) / 4;
    }
    Vec shine(const Point& q, float z, float shadow, float closed, float lowest) const {
        const Vec n = q.n;
        const float open = sat(1 - 0.115f * closed) * mix(0.55f + 0.45f * sat(n.z), 1, sat(z / 9 + sat(lowest / 10)));
        const float facing_sun = dot(n, kSun), through = 1 - 0.88f * shadow, sun = sat((facing_sun + 0.18f) / 1.18f) * through;
        const Vec inside = Vec{0.30f, 0.15f, 0.06f} * ((sat((facing_sun + 0.55f) / 1.55f) - sat(facing_sun)) * through); // light that seeps through the skin
        const Vec sky = mix(frog.bezel, {0.34f, 0.38f, 0.44f}, sat(0.5f + 0.5f * n.z - 0.2f * n.y));
        const Vec r = n * (2 * n.z) - Vec{0, 0, 1};
        const float slant = 1 - sat(n.z), rim = slant * slant * slant * slant, glint = std::max(0.0f, dot(r, kSun));
        Vec c;
        if (q.eye) {
            c = q.c * (Vec{2.2f, 2.1f, 1.9f} * (0.35f + 0.65f * sun) + sky * open);
            c = c + frog.around(r) * ((0.045f + 0.5f * rim) * (1 - 0.6f * shadow) * open);
            c = c + Vec{1, 1, 1} * (std::pow(glint, 220.0f) * 1.6f * (1 - shadow));
        } else {
            c = q.c * (Vec{2.55f, 2.42f, 2.15f} * (sun * 0.92f) + sky * (open * 1.15f) + inside);
            c = c + frog.around(r) * ((0.028f + 0.42f * rim) * std::min(q.gloss, 1.4f) * (1 - 0.8f * shadow) * open);
            float shine = 0;
            if (glint > 0.7f) {
                const float g2 = glint * glint, g4 = g2 * g2, g8 = g4 * g4, g16 = g8 * g8, g32 = g16 * g16;
                shine = g16 * 0.10f + g32 * g32 * g16 * g8 * 0.42f;
            }
            c = c + Vec{1, 0.98f, 0.93f} * (shine * q.gloss * through);
        }
        // Bright points are held back softly.
        const auto held = [](float v) { return v < 0.6f ? v : 0.6f + 0.4f * (1 - std::exp(-(v - 0.6f) / 0.4f)); };
        return {held(c.x), held(c.y), held(c.z)};
    }
};

FrogBody::FrogBody() : w_(std::make_unique<Work>()) {}
FrogBody::~FrogBody() = default;

void FrogBody::draw(const FrogPose& p, float scale, float ox, float oy, const std::array<float, 3>& bezel, Image& out) {
    Work& k = *w_;
    k.frog.bezel = {bezel[0], bezel[1], bezel[2]};
    k.frog.pose(p);
    // In a leap it comes closer to the eye.
    const float near = scale / (1 - std::max(0.0f, p.at.z - 10) / 520);
    const float mx = ox + p.at.x * (scale - near), my = oy + p.at.y * (scale - near);
    Vec lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const Shape& s : k.frog.shapes) {
        const float more = s.part == Body ? 1.6f : 0.2f; // where they melt, they swell
        lo = least(lo, s.lo - Vec{more, more, 0});
        hi = most(hi, s.hi + Vec{more, more, 0});
    }
    const int left = int(std::floor(lo.x * near + mx)) - 1, top = int(std::floor(lo.y * near + my)) - 1;
    const int sw = int(std::ceil(hi.x * near + mx)) + 1 - left, sh = int(std::ceil(hi.y * near + my)) + 1 - top;
    if (sw <= 0 || sh <= 0 || sw > 4096 || sh > 4096) {
        out.w = out.h = 0;
        return;
    }
    const float lowest = std::max(0.0f, lo.z);
    k.draw(near, left, top, sw, sh, mx, my, lowest);

    // Its shadow, softer the higher it is: six heights, the soft ones in small.
    static constexpr std::array<float, 6> kUpTo = {1.6f, 4.5f, 9, 18, 34, 60}, kSoft = {0.28f, 0.55f, 1.1f, 2.1f, 4.2f, 7.5f}, kDark = {0.74f, 0.72f, 0.70f, 0.64f, 0.56f, 0.48f};
    static constexpr std::array<int, 6> kSmall = {1, 1, 2, 2, 4, 4};
    const float slope_x = -kSun.x / kSun.z * 0.62f, slope_y = -kSun.y / kSun.z * 0.62f;
    const int blur = int((hi.z > 34 ? 20.0f : hi.z > 18 ? 12.0f : 7.0f) * scale) + 3;
    out.x = std::min(left, int(std::floor(lo.x * scale + ox)) - blur);
    out.y = std::min(top, int(std::floor(lo.y * scale + oy)) - blur);
    out.w = std::max(left + sw, int(std::ceil((hi.x + hi.z * slope_x) * scale + ox)) + blur) - out.x;
    out.h = std::max(top + sh, int(std::ceil((hi.y + hi.z * slope_y) * scale + oy)) + blur) - out.y;
    out.w = (out.w + 3) / 4 * 4;
    out.h = (out.h + 3) / 4 * 4;
    std::array<bool, 6> used{};
    for (size_t i = 0; i < 6; ++i) k.shade[i].assign(size_t(out.w / kSmall[i] + 2) * size_t(out.h / kSmall[i] + 2), 0.0f);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            const float z0 = k.coarse[size_t(y * sw + x)];
            if (z0 == Work::kNothing) continue;
            const float mm_x = (float(left + x) + 0.5f - mx) / near, mm_y = (float(top + y) + 0.5f - my) / near;
            const float thick = std::min(z0 - lowest, 7.0f); // from above to below
            for (int part = 0; part < 3; ++part) {
                const float z = std::max(0.0f, z0 - thick * float(part) * 0.5f);
                size_t i = 0;
                while (i < 5 && z > kUpTo[i]) ++i;
                const float small = float(kSmall[i]);
                const float u = ((mm_x + slope_x * z) * scale + ox - float(out.x)) / small, v = ((mm_y + slope_y * z) * scale + oy - float(out.y)) / small;
                const int row = out.w / kSmall[i] + 2, xi = int(u), yi = int(v);
                if (u < 0 || v < 0 || xi + 1 >= row || yi + 1 >= out.h / kSmall[i] + 2) continue;
                used[i] = true;
                const float fx = u - float(xi), fy = v - float(yi), weight = 1 / (small * small);
                float* s = &k.shade[i][size_t(yi * row + xi)];
                const auto add = [&](int at, float much) { s[at] = std::min(1.0f, s[at] + much * weight); };
                add(0, (1 - fx) * (1 - fy));
                add(1, fx * (1 - fy));
                add(row, (1 - fx) * fy);
                add(row + 1, fx * fy);
            }
        }
    k.dark.assign(size_t(out.w) * size_t(out.h), 1.0f);
    for (size_t i = 0; i < 6; ++i) {
        if (!used[i]) continue;
        const int small = kSmall[i], row = out.w / small + 2, rows = out.h / small + 2;
        soften(k.shade[i], k.tmp, k.sums, row, rows, kSoft[i] * scale / float(small));
        for (int y = 0; y < out.h; ++y) {
            const float *a = &k.shade[i][size_t(y / small * row)], *b = a + row, fy = float(y % small) / float(small);
            float* d = &k.dark[size_t(y) * size_t(out.w)];
            for (int x = 0; x < out.w; ++x) {
                const int xi = x / small;
                const float fx = float(x % small) / float(small);
                const float s = mix(mix(a[xi], a[xi + 1], fx), mix(b[xi], b[xi + 1], fx), fy);
                if (s > 0.002f) d[x] *= 1 - kDark[i] * sat(s * 1.35f);
            }
        }
    }

    out.pixels.resize(size_t(out.w) * size_t(out.h));
    for (size_t i = 0; i < out.pixels.size(); ++i) {
        const float d = k.dark[i];
        out.pixels[i] = d > 0.996f ? 0 : (255 - to_srgb(std::max(d, 0.13f))) << 24;
    }
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            Vec c;
            const float covers = k.pixel(x, y, c);
            if (covers <= 0) continue;
            uint32_t& to = out.pixels[size_t(y + top - out.y) * size_t(out.w) + size_t(x + left - out.x)];
            const uint32_t a = std::min(255u, uint32_t(255 * covers + float(to >> 24) * (1 - covers) + 0.5f));
            const auto channel = [&](float v) { return std::min(a, uint32_t(float(to_srgb(v)) * covers + 0.5f)); };
            to = a << 24 | channel(c.x) << 16 | channel(c.y) << 8 | channel(c.z);
        }
}

void FrogBody::draw_portrait(FrogKind kind, float breath, float blink, int size, std::vector<uint32_t>& out) {
    // It sits up on the ground, facing down; then the eye comes down before it.
    const FrogBuild& f = frog_build(kind);
    FrogPose p;
    p.kind = kind;
    p.yaw = kPi / 2;
    p.pitch = 1.0f;
    p.breath = breath;
    p.throat = breath;
    p.blink = blink;
    const float hind = f.thigh / 23, fore = (f.arm + f.forearm) / 22;
    p.at = {0, 0, 20.5f * hind};
    const auto place = [](float ahead, float aside, float up) { return Vec{-aside, ahead, up}; };
    for (size_t i = 0; i < 2; ++i) {
        const float s = i ? 1.0f : -1.0f;
        p.foot[i] = {place(8 * fore, s * 5.2f * fore, 0.8f), p.yaw + s * 0.15f, 0, 1, place(-0.4f, s, 0.1f)};
        p.foot[2 + i] = {place(7 * hind, s * 14.5f * hind, 0.8f), p.yaw + s * 0.28f, 0, 0.9f, place(0, s, 0.55f)};
        p.ankle[i] = place(0, s * 7 * hind, 2.2f);
    }
    Work& k = *w_;
    k.frog.portrait = true;
    k.frog.bezel = {0.22f, 0.27f, 0.26f};
    k.frog.pose(p);
    k.frog.turn(turn_x(1.30f));
    Vec lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const Shape& s : k.frog.shapes) lo = least(lo, s.lo), hi = most(hi, s.hi);
    // Drawn twice larger; the breath does not move it.
    const float wide = 2 * std::max(-lo.x, hi.x) + 0.5f, near = float(2 * size) / std::max(wide, hi.y - lo.y + 0.5f);
    k.draw(near, 0, 0, 2 * size, 2 * size, float(size), float(2 * size) - (hi.y + 0.25f) * near, 40);
    k.frog.portrait = false;
    out.assign(size_t(size) * size_t(size), 0);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            Vec sum{};
            float covers = 0;
            for (int n = 0; n < 4; ++n) {
                Vec c;
                const float much = k.pixel(2 * x + (n & 1), 2 * y + (n >> 1), c);
                sum = sum + c * much;
                covers += much;
            }
            if (covers <= 0) continue;
            sum = sum * (1.3f / covers); // lit to stand out on the river
            covers /= 4;
            const uint32_t a = uint32_t(255 * covers + 0.5f);
            const auto channel = [&](float v) { return std::min(a, uint32_t(float(to_srgb(v)) * covers + 0.5f)); };
            out[size_t(y) * size_t(size) + size_t(x)] = a << 24 | channel(sum.x) << 16 | channel(sum.y) << 8 | channel(sum.z);
        }
}

void FrogBody::draw_fly(const FrogPose& p, float scale, float ox, float oy, Image& out) {
    out.w = out.h = 0;
    if (!p.fly) return;
    const Vec at = p.fly_at;
    const float slope_x = -kSun.x / kSun.z * 0.8f, slope_y = -kSun.y / kSun.z * 0.8f, reach = 5;
    const float cx = ox + at.x * scale, cy = oy + at.y * scale, sx = cx + slope_x * at.z * scale, sy = cy + slope_y * at.z * scale;
    out.x = int(std::floor(cx - reach * scale));
    out.y = int(std::floor(cy - reach * scale));
    out.w = int(std::ceil(sx + reach * scale)) - out.x;
    out.h = int(std::ceil(sy + reach * scale)) - out.y;
    out.pixels.assign(size_t(out.w) * size_t(out.h), 0);
    const float ca = std::cos(p.fly_way), sa = std::sin(p.fly_way);
    const float wc = std::cos(p.fly_wings), ws = std::sin(p.fly_wings);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            // How much of the pixel its body, head and wings cover; seen from its middle.
            const auto cover = [&](float mx, float my) {
                std::array<float, 3> c{};
                for (int s = 0; s < 9; ++s) {
                    const float dx = (float(out.x + x) + (float(s % 3) + 0.5f) / 3 - mx) / scale, dy = (float(out.y + y) + (float(s / 3) + 0.5f) / 3 - my) / scale;
                    const float u = dx * ca + dy * sa, v = -dx * sa + dy * ca;
                    c[0] += u * u / 3.4f + v * v / 0.95f < 1;
                    c[1] += (u - 1.9f) * (u - 1.9f) + v * v < 0.55f;
                    for (const float side : {-1.0f, 1.0f}) {
                        const float along = -((u - 0.3f) * wc + v * ws * side), across = -(u - 0.3f) * ws * side + v * wc;
                        c[2] += (along - 1.7f) * (along - 1.7f) / 3 + across * across / 0.6f < 1;
                    }
                }
                return std::array<float, 3>{c[0] / 9, c[1] / 9, std::min(1.0f, c[2] / 9)};
            };
            const auto below = cover(sx, sy), it = cover(cx, cy);
            float alpha = 0.32f * std::max(below[0], below[2] * 0.5f);
            Vec c{};
            const auto lay = [&](float much, Vec with) {
                c = mix(c, with, much);
                alpha = 1 - (1 - alpha) * (1 - much);
            };
            // In the screen's own values, premultiplied: black, dark red, glassy grey.
            if (it[0] > 0) lay(it[0], {0.14f, 0.15f, 0.17f});
            if (it[1] > 0) lay(it[1], {0.35f, 0.12f, 0.09f});
            if (it[2] > 0) lay(it[2] * 0.45f, {0.80f, 0.82f, 0.86f});
            if (alpha <= 0) continue;
            const uint32_t a = uint32_t(255 * alpha + 0.5f);
            const auto channel = [&](float v) { return std::min(a, uint32_t(255 * v + 0.5f)); };
            out.pixels[size_t(y) * size_t(out.w) + size_t(x)] = a << 24 | channel(c.x) << 16 | channel(c.y) << 8 | channel(c.z);
        }
}

void FrogBody::draw_print(FrogKind k, int foot, int size, std::vector<uint32_t>& out) {
    const FrogBuild& f = frog_build(k);
    const bool back = foot > 1;
    const float side = foot & 1 ? 1.0f : -1.0f;
    out.assign(size_t(size) * size_t(size), 0);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const Vec p{((float(x) + 0.5f) / float(size) - 0.5f) * kPrintMm, ((float(y) + 0.5f) / float(size) - 0.5f) * kPrintMm, 0};
            float d = length(p) - 1.7f;
            for (size_t i = 0; i < (back ? 5u : 4u); ++i) {
                const float a = (back ? kToeWay[i] : kFingerWay[i]) * kPi / 180 * side, l = back ? kToe[i] * f.toes : kFinger[i] * f.fingers;
                const Vec tip{std::cos(a) * l, std::sin(a) * l, 0};
                d = std::min(d, length(p - tip * sat(dot(p, tip) / (l * l))) - 0.75f);
                d = std::min(d, length(p - tip) - std::max(1.0f, f.pad * 1.1f));
            }
            d += (grain({p.x * 0.9f + 40, p.y * 0.9f + 40, 3 + float(foot) * 5}) - 0.5f) * 1.1f;
            const float wet = 1 - ease(-0.35f, 0.45f, d);
            if (wet > 0) out[size_t(y * size + x)] = uint32_t(255 * 0.29f * wet + 0.5f) << 24;
        }
}

} // namespace ae
