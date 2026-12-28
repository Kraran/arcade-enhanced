// Small vectors and noise shared by the bezel spider's body (bezel_spider_look.cpp)
// and its behaviour (bezel_spider.cpp). Nothing else needs them.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ae::spider {

constexpr float kPi = 3.14159265f;

struct Vec {
    float x = 0, y = 0, z = 0;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec operator*(Vec a, Vec b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vec a) { return std::sqrt(dot(a, a)); }
inline Vec unit(Vec a) { return a * (1.0f / std::max(1e-6f, length(a))); }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

inline float sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline Vec mix(Vec a, Vec b, float t) { return a + (b - a) * t; }
// 0 below a, 1 above b, smooth between.
inline float ease(float a, float b, float v) {
    const float t = sat((v - a) / (b - a));
    return t * t * (3 - 2 * t);
}

// A frame: the directions of its axes.
struct Frame {
    Vec x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    Vec operator*(Vec a) const { return x * a.x + y * a.y + z * a.z; }
    Vec inverse(Vec a) const { return {dot(x, a), dot(y, a), dot(z, a)}; }
};
inline Frame operator*(const Frame& a, const Frame& b) { return {a * b.x, a * b.y, a * b.z}; }
inline Frame turn_z(float a) { return {{std::cos(a), std::sin(a), 0}, {-std::sin(a), std::cos(a), 0}, {0, 0, 1}}; }
inline Frame turn_x(float a) { return {{1, 0, 0}, {0, std::cos(a), std::sin(a)}, {0, -std::sin(a), std::cos(a)}}; }
inline Frame turn_y(float a) { return {{std::cos(a), 0, -std::sin(a)}, {0, 1, 0}, {std::sin(a), 0, std::cos(a)}}; }

inline uint32_t scramble(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
struct Random {
    uint32_t state = 1;
    float operator()() { // 0 to 1
        state = scramble(state + 0x9e3779b9u);
        return float(state >> 8) / 16777216.0f;
    }
    float spread() { return (*this)() + (*this)() + (*this)() - 1.5f; } // around 0
};

float noise(Vec p); // smooth, 0 to 1
inline float wander(float t, int which) { return noise({t, float(which) * 7.3f, float(which) * 1.7f}) * 2 - 1; } // -1 to 1

} // namespace ae::spider
