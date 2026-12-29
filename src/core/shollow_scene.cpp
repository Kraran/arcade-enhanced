#include "core/shollow_scene.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <span>
#include <thread>

namespace ae {

namespace {

constexpr int kColumns = SatansHollow::kBeamHeight / 16, kRows = SatansHollow::kBeamWidth / 16; // upright, tiles
constexpr uint16_t kVideo = 0xF800;

// Brightness the files' white stands for; they hold square roots.
constexpr float kSunWhite = 1.5f, kSkyWhite = 0.4f, kLavaWhite = 8.0f, kCloudWhite = 4.0f, kStarWhite = 4.0f;
constexpr float kExposure = 1.15f;

constexpr double kFadeFrames = 88.0; // the game changes its colours every 120
constexpr int kBuildFrames = 30;      // the next picture is made a slice at a time
constexpr int kStormBuild = 18;       // a storm comes faster
constexpr double kStormFade = 40.0, kStormStays = 90.0; // and stays after him
constexpr double kJump = 30.0;        // frames without a picture: a state, a pause; no fade

constexpr float kSinceFlow = 150.0f, kFallFlow = 34.0f; // frames a drop is followed

uint16_t tile_at(const SatansHollow& s, int row, int column) {
    const uint16_t at = uint16_t(kVideo + ((kColumns - 1 - column) * 32 + row) * 2);
    return uint16_t(s.peek(at) | s.peek(uint16_t(at + 1)) << 8);
}
int code_at(const SatansHollow& s, int row, int column) { return tile_at(s, row, column) & 0x1FF; }

float mixed(float a, float b, float u) { return a + (b - a) * u; }
float smoothstep(float a, float b, float x) {
    const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

// Light to screen: film-like, highlights roll off. Looked up by square root,
// finer in the dark.
struct Tone {
    static constexpr int kSteps = 4096;
    static constexpr float kTop = 4.0f; // the square root of the brightest
    std::array<float, size_t(kSteps) + 1> out{};
    Tone() {
        for (int i = 0; i <= kSteps; ++i) {
            const float root = float(i) * kTop / float(kSteps), c = root * root;
            const float v = std::clamp(c * (2.51f * c + 0.03f) / (c * (2.43f * c + 0.59f) + 0.14f), 0.0f, 1.0f);
            out[size_t(i)] = std::pow(v, 1.0f / 2.2f) * 255.0f;
        }
    }
    float operator()(float light) const {
        return out[size_t(std::min(float(kSteps), std::sqrt(light) * (float(kSteps) / kTop)))];
    }
};
const Tone& tone() {
    static const Tone t;
    return t;
}

std::array<float, 256> squares(float white) {
    std::array<float, 256> t{};
    for (int i = 0; i < 256; ++i) t[size_t(i)] = float(i * i) / (255.0f * 255.0f) * white;
    return t;
}

// a to b, u of 256.
void blend(const uint32_t* a, const uint32_t* b, uint32_t u, uint32_t* out, size_t n) {
    const uint32_t v = 256 - u;
    for (size_t i = 0; i < n; ++i) {
        const uint32_t rb = ((a[i] & 0xFF00FFu) * v + (b[i] & 0xFF00FFu) * u) >> 8 & 0xFF00FFu;
        const uint32_t g = ((a[i] & 0x00FF00u) * v + (b[i] & 0x00FF00u) * u) >> 8 & 0x00FF00u;
        out[i] = rb | g;
    }
}
uint32_t blend(uint32_t a, uint32_t b, uint32_t u) {
    uint32_t out;
    blend(&a, &b, u, &out, 1);
    return out;
}
uint32_t scaled(uint32_t c, uint32_t much) { // 256: as it is
    const auto part = [&](int shift) { return std::min(255u, (c >> shift & 255) * much >> 8) << shift; };
    return part(16) | part(8) | part(0);
}

} // namespace

int ShollowScene::factor(int level) { return level <= 0 ? kMaster : smooth_factor(level); }

// ------------------------------------------------------- what the board shows

ShollowScene::View ShollowScene::view(const SatansHollow& s) {
    if (s.turned_over()) return {};
    // The castle, on its rock: four tiles of it are enough.
    const auto castle = [&](int row, int column) {
        return code_at(s, row, column) == 0x0E && code_at(s, row, column + 1) == 0x0C && code_at(s, row + 1, column) == 0x0A &&
               code_at(s, row + 1, column + 1) == 0x0B;
    };
    // The lake's or the plain's last tiles tell it is all drawn.
    if (castle(12, 2) && code_at(s, 23, 5) == 0xEA) return {Land::Satan, 0};
    if (!castle(10, 26) || code_at(s, 23, 5) != 0xEC) return {};
    // The lava's left bank, on the line of the shield's count.
    const auto lava = [&](int column) {
        const int code = code_at(s, 29, column);
        return code == 0xDA || code == 0xD8;
    };
    return {Land::Valley, lava(18) ? 2 : lava(21) ? 1 : 0};
}

ShollowScene::Bridge ShollowScene::bridge(const SatansHollow& s) {
    Bridge b;
    if (view(s).land != Land::Valley) return b;
    while (b.first < kColumns && code_at(s, kBridgeRow, b.first) != 0xE9) ++b.first;
    while (b.pieces < kMostPieces && b.first + b.pieces < kColumns && code_at(s, kBridgeRow, b.first + b.pieces) == 0xE9) ++b.pieces;
    return b.pieces ? b : Bridge{};
}

bool ShollowScene::written(uint32_t tile) {
    const uint32_t c = ShollowTexts::code(tile);
    return c >= ShollowTexts::kFirstTile || (c >= 0x30 && c <= 0x39) || (c >= 0x41 && c <= 0x5A) || // digits, letters
           (c >= 0xEE && c <= 0xF7) || c == 0xF9 || c == 0xFD || c == 0xFE || c == 0xD3 || c == 0xD4 || c == 0xD6 || // the shield's line
           c == 0xCD || c == 0xCE || c == 0xE9;                         // the flags, the bridge
}

bool ShollowScene::own_dot(uint32_t tile, uint8_t colour) {
    if (!written(tile)) return false;
    return ShollowTexts::code(tile) == 0xE9 || (colour & 15) == 8 || (colour & 15) == 14; // the bridge is whole
}

// ---------------------------------------------------------------- the colours

// The game's landscape has sixteen colours: the clouds' edges 1, the sky's
// dark and bright halves 2 and 3, the pale rocks 6, the stars 15, the same as
// the sky until they come out.
ShollowScene::Light ShollowScene::light(const std::array<uint32_t, 64>& palette) {
    using Rgb = Light::Rgb;
    const auto level = [&](int k) { // 0 to 1, as the game counts
        const uint32_t c = palette[size_t(k)];
        return Rgb{float(c >> 21 & 7) / 7.0f, float(c >> 13 & 7) / 7.0f, float(c >> 5 & 7) / 7.0f};
    };
    const auto between = [](const Rgb& a, const Rgb& b, float u) { return Rgb{mixed(a[0], b[0], u), mixed(a[1], b[1], u), mixed(a[2], b[2], u)}; };
    const auto linear = [](Rgb c) {
        for (float& v : c) v = std::pow(v, 2.2f);
        return c;
    };
    const Rgb edge = level(1), dark = level(2), bright = level(3), pale = level(6), star = level(15);
    const Rgb low = linear(between(bright, edge, 0.5f)), high = linear(between(dark, bright, 0.25f));
    const float day = smoothstep(0.32f, 0.92f, (pale[0] + pale[1] + pale[2]) / (11.0f / 7.0f)), night = 1.0f - day;

    Light l;
    l.horizon = {0.44f * (1.0f - std::exp(-9.0f * low[0])), 0.30f * (1.0f - std::exp(-6.0f * low[1])), 0.36f * (1.0f - std::exp(-6.0f * low[2]))};
    l.horizon[1] += 0.08f * std::max(l.horizon[0], l.horizon[2]);
    l.horizon[2] += 0.03f * l.horizon[0];
    l.zenith = {0.5f * high[0] / (1.0f + 1.05f * high[0]), 0.5f * high[1], 0.6f * high[2]};
    l.zenith[1] += 0.07f * std::max(l.zenith[0], l.zenith[2]);
    l.zenith[2] += 0.12f * l.zenith[0];
    const float blue = l.horizon[2] / (l.horizon[0] + l.horizon[2] + 1e-4f), gold = l.horizon[1];
    const Rgb moon_zenith{0.0015f, 0.002f, 0.010f}, moon_horizon{0.010f, 0.020f, 0.045f}, moon_cloud{0.018f, 0.022f, 0.040f},
        moon_shade{0.004f, 0.005f, 0.013f}, moon{0.16f, 0.26f, 0.42f}, moon_sky{0.10f, 0.15f, 0.27f};
    const Rgb warm{1.75f, 0.50f, 0.28f}, violet{1.50f, 0.72f, 1.05f}, warm_sky{0.62f, 0.27f, 0.32f}, violet_sky{0.62f, 0.55f, 0.85f};
    const float u = std::clamp(blue / 0.45f, 0.0f, 1.0f);
    for (size_t i = 0; i < 3; ++i) {
        constexpr float kGoldSun[3] = {1.0f, 2.2f, 1.8f}, kGoldSky[3] = {0.5f, 0.9f, 1.3f};
        l.cloud[i] = l.horizon[i] * (0.70f - 0.67f * blue) + moon_cloud[i] * night;
        l.shade[i] = l.zenith[i] * 0.8f + l.horizon[i] * 0.05f + moon_shade[i] * night;
        const float more = std::max(0.0f, gold - 0.05f);
        l.sun[i] = (mixed(warm[i], violet[i], u) + more * kGoldSun[i]) * day + moon[i] * night;
        l.sky[i] = (mixed(warm_sky[i], violet_sky[i], u) + more * kGoldSky[i]) * day + moon_sky[i] * night;
        l.zenith[i] += moon_zenith[i] * night;
        l.horizon[i] += moon_horizon[i] * night;
        l.haze[i] = l.horizon[i] * 0.7f;
    }
    const float out = std::max({star[0] - bright[0], star[1] - bright[1], star[2] - bright[2], 0.0f});
    l.stars = std::min(1.0f, out * 1.3f) * (0.35f + 0.65f * night);
    return l;
}

ShollowScene::Light ShollowScene::stormy(const Light& l) {
    using Rgb = Light::Rgb;
    // Slate, with a little of its own colour left.
    const auto under = [](const Rgb& c, float much, float own) {
        const float grey = 0.35f * c[0] + 0.45f * c[1] + 0.20f * c[2];
        constexpr float kSlate[3] = {0.80f, 0.95f, 1.45f};
        Rgb out;
        for (size_t i = 0; i < 3; ++i) out[i] = much * mixed(grey * kSlate[i], c[i], own);
        return out;
    };
    // The night is dark enough already.
    const float day = smoothstep(0.01f, 0.10f, 0.35f * l.horizon[0] + 0.45f * l.horizon[1] + 0.20f * l.horizon[2]);
    const auto dim = [&](float much) { return mixed(0.80f, much, day); };
    Light s = l;
    s.zenith = under(l.zenith, dim(0.22f), 0.25f);
    s.horizon = under(l.horizon, dim(0.34f), 0.45f);
    s.cloud = under(l.cloud, dim(0.30f), 0.30f);
    s.shade = under(l.shade, dim(0.35f), 0.25f);
    s.sun = under(l.sun, dim(0.30f), 0.45f);
    s.sky = under(l.sky, dim(0.55f), 0.40f);
    s.haze = under(l.haze, dim(0.34f), 0.45f);
    s.stars = 0.0f;
    return s;
}

// ----------------------------------------------------------------- the files

const char* ShollowScene::file(Land land, Sheet sheet) {
    static constexpr const char* kFiles[2][kSheets] = {
        {"vallee-soleil.png", "vallee-ambiance.png", "vallee-lave.png", "vallee-masques.png", "vallee-zones.png", "vallee-ciel.png",
         "vallee-lave-2.png", "vallee-lave-3.png", "pont.png"},
        {"satan-soleil.png", "satan-ambiance.png", "satan-lave.png", "satan-masques.png", "satan-zones.png", "satan-ciel.png", nullptr, nullptr, nullptr}};
    return land == Land::None ? nullptr : kFiles[size_t(land) - 1][size_t(sheet)];
}

bool ShollowScene::install(Land land, Sheet sheet, const uint32_t* pixels, int w, int h) {
    if (!file(land, sheet) || !pixels) return false;
    const bool clouds = sheet == Sheet::Clouds, river = sheet == Sheet::River1 || sheet == Sheet::River2, stone = sheet == Sheet::Stone;
    const int want_w = clouds ? kSkyWidth : (stone ? kStoneWidth : kWidth) * kMaster;
    const int want_h = clouds ? kSkyHeight : stone ? kStoneHeight * kMaster * 4 : river ? (kHeight - kRiverTop) * kMaster * 4 : kHeight * kMaster;
    if (w != want_w || h != want_h) return false;
    Plane& p = files_[size_t(land) - 1][size_t(sheet)];
    p.w = w;
    p.h = h;
    p.px.resize(size_t(w) * size_t(h) * 3);
    for (size_t i = 0; i < size_t(w) * size_t(h); ++i)
        for (int c = 0; c < 3; ++c) p.px[i * 3 + size_t(c)] = uint8_t(pixels[i] >> (16 - 8 * c));
    fitted_.k = 0;
    stone_k_ = 0;
    valid_ = false;
    return true;
}

bool ShollowScene::complete() const {
    for (Land land : {Land::Valley, Land::Satan})
        for (int k = 0; k < kSheets; ++k)
            if (file(land, Sheet(k)) && files_[size_t(land) - 1][size_t(k)].px.empty()) return false;
    return true;
}

void ShollowScene::Plane::resize(int to_w, int to_h, Plane& out) const {
    if (to_w == w && to_h == h) {
        out = *this;
        return;
    }
    out.w = to_w;
    out.h = to_h;
    out.px.resize(size_t(to_w) * size_t(to_h) * 3);
    const float sx = float(w) / float(to_w), sy = float(h) / float(to_h);
    const auto at = [](int i, float scale, int n, int& a, int& b) {
        const float x = std::clamp((float(i) + 0.5f) * scale - 0.5f, 0.0f, float(n - 1));
        a = int(x);
        b = std::min(a + 1, n - 1);
        return int((x - float(a)) * 256.0f);
    };
    for (int y = 0; y < to_h; ++y) {
        int y0, y1;
        const int v = at(y, sy, h, y0, y1);
        const uint8_t *top = &px[size_t(y0) * size_t(w) * 3], *low = &px[size_t(y1) * size_t(w) * 3];
        uint8_t* to = &out.px[size_t(y) * size_t(to_w) * 3];
        for (int x = 0; x < to_w; ++x) {
            int x0, x1;
            const int u = at(x, sx, w, x0, x1);
            for (int c = 0; c < 3; ++c) {
                const int a = top[x0 * 3 + c] * (256 - u) + top[x1 * 3 + c] * u, b = low[x0 * 3 + c] * (256 - u) + low[x1 * 3 + c] * u;
                to[x * 3 + c] = uint8_t((a * (256 - v) + b * v + 32768) >> 16);
            }
        }
    }
}

void ShollowScene::fit(View v, int k) {
    if (fitted_.k == k && fitted_.view == v) return;
    const int w = kWidth * k, h = kHeight * k;
    const auto& files = files_[size_t(v.land) - 1];
    const auto sheet = [&](Sheet s) -> const Plane& { return files[size_t(s)]; };
    const bool same_land = fitted_.k == k && fitted_.view.land == v.land;
    // The foreground with a wider river takes the place of the land's, joined over a few lines.
    const auto lay = [&](int part, Sheet from, Plane& to) {
        if (v.river == 0) return sheet(from).resize(w, h, to);
        const Plane& wide = sheet(v.river == 1 ? Sheet::River1 : Sheet::River2);
        constexpr int kTop = kRiverTop * kMaster, kLines = (kHeight - kRiverTop) * kMaster, kJoin = 16 * kMaster;
        const size_t line = size_t(kWidth) * kMaster * 3;
        Plane& joined = joined_[size_t(part)];
        joined = sheet(from);
        for (int y = 0; y < kLines; ++y) {
            const uint8_t* own = &wide.px[size_t(part * kLines + y) * line];
            uint8_t* px = &joined.px[size_t(kTop + y) * line];
            const int u = std::min(256, y * 256 / kJoin);
            for (size_t x = 0; x < line; ++x) px[x] = uint8_t((px[x] * (256 - u) + own[x] * u) >> 8);
        }
        joined.resize(w, h, to);
    };
    workers_.run(6, [&](int part) {
        switch (part) {
        case 0: return lay(0, Sheet::Sun, fitted_.sun);
        case 1: return lay(1, Sheet::Sky, fitted_.sky);
        case 2: return lay(2, Sheet::Lava, fitted_.lava);
        case 3: return lay(3, Sheet::Zones, fitted_.zones);
        case 4: return same_land ? void() : sheet(Sheet::Masks).resize(w, h, fitted_.masks);
        default: return same_land ? void() : sheet(Sheet::Clouds).resize(w, h, fitted_.clouds);
        }
    });
    fitted_.view = v;
    fitted_.k = k;

    fitted_.lava_px.clear();
    fitted_.water_px.clear();
    fitted_.glow_px.clear();
    for (int y = 0; y < h; ++y) {
        const float row = float(y) / float(k), near = std::max(0.0f, row - 330.0f) / 100.0f; // the horizon is at 330
        for (int x = 0; x < w; ++x) {
            const uint32_t at = uint32_t(y * w + x);
            const uint8_t* zone = &fitted_.zones.px[size_t(at) * 3];
            if (zone[0] > 8) {
                if (v.land == Land::Satan) // cracks in the ground: they glow and fade
                    fitted_.glow_px.push_back({at, zone[0], 0.021f * float(x) / float(k) + 0.013f * row, 0.0f});
                else if (row < 372.0f) // the waterfall
                    fitted_.lava_px.push_back({at, zone[0], 0.0f, 0.85f * float(k)});
                else // the river comes down towards us
                    fitted_.lava_px.push_back({at, zone[0], -0.075f * near * float(k), 0.055f * near * near * float(k)});
            } else if (zone[1] > 8) {
                fitted_.water_px.push_back({at, zone[1], (0.35f + 1.5f * near) * float(k), 90.0f * std::log(near + 0.12f)});
            }
        }
    }
}

// --------------------------------------------------------------- the picture

ShollowScene::ShollowScene() : workers_(std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 3)) {}

void ShollowScene::in_bands(int from, int to, const std::function<void(int, int)>& fn) {
    const int bands = workers_.width();
    workers_.run(bands, [&](int i) { fn(from + (to - from) * i / bands, from + (to - from) * (i + 1) / bands); });
}

void ShollowScene::compose(const Light& l, int from, int to, std::vector<uint32_t>& out) const {
    static const auto sun_light = squares(kSunWhite), sky_light = squares(kSkyWhite), lava_light = squares(kLavaWhite), part = squares(1.0f),
                      cloud_light = squares(kCloudWhite), star_light = squares(kStarWhite);
    const Tone& screen = tone();
    const int w = kWidth * fitted_.k, h = kHeight * fitted_.k;
    const float horizon = float(h) * (fitted_.view.land == Land::Satan ? 362.0f : 330.0f) / float(kHeight);
    std::array<float, 3> mist{};
    for (size_t c = 0; c < 3; ++c) mist[c] = l.sun[c] * 0.33f + l.sky[c] * 0.25f;
    for (int y = from; y < to; ++y) {
        const size_t line = size_t(y) * size_t(w);
        const uint8_t *sun = &fitted_.sun.px[line * 3], *sky = &fitted_.sky.px[line * 3], *lava = &fitted_.lava.px[line * 3],
                      *mask = &fitted_.masks.px[line * 3], *cloud = &fitted_.clouds.px[line * 3], *zone = &fitted_.zones.px[line * 3];
        const float up = std::clamp(1.0f - float(y) / horizon, 0.0f, 1.0f), down = std::pow(1.0f - up, 2.2f), low = std::pow(1.0f - up, 2.2f);
        std::array<float, 3> air{};
        for (size_t c = 0; c < 3; ++c) air[c] = l.horizon[c] * low + l.zenith[c] * (1.0f - down);
        const float fy = float(y) / float(h) - 0.5f, edge_y = 0.512f * 1.5625f * fy * fy;
        for (int x = 0; x < w; ++x, sun += 3, sky += 3, lava += 3, mask += 3, cloud += 3, zone += 3) {
            const float fx = float(x) / float(w) - 0.5f, frame = (1.0f - 0.512f * 1.44f * fx * fx - edge_y) * kExposure; // darker corners
            const float land = float(mask[0]) / 255.0f, haze = part[mask[1]], spray = float(mask[2]) / 255.0f;
            const float clear = part[cloud[0]], lit = cloud_light[cloud[1]], dim = part[cloud[2]], star = star_light[zone[2]] * l.stars * clear * clear;
            // Half a level of grain hides the steps of the 8 bits.
            const uint32_t grain = (uint32_t(x) * 0x9E3779B1u ^ uint32_t(y) * 0x85EBCA77u) * 0xC2B2AE3Du;
            const float round = float(grain >> 24) / 256.0f;
            uint32_t rgb = 0;
            for (size_t c = 0; c < 3; ++c) {
                float v = lava_light[lava[c]];
                if (mask[0]) {
                    float ground = sun_light[sun[c]] * l.sun[c] + sky_light[sky[c]] * l.sky[c];
                    ground += (l.haze[c] - ground) * haze;
                    ground += (mist[c] - ground) * spray;
                    v += ground * land;
                }
                if (mask[0] != 255) v += (air[c] * clear + l.cloud[c] * lit + l.shade[c] * dim + star) * (1.0f - land);
                rgb = rgb << 8 | uint32_t(std::min(255.0f, screen(std::max(0.0f, v * frame)) + round));
            }
            out[line + size_t(x)] = rgb;
        }
    }
}

// Lava and falling water: the picture is dragged along, twice, half a period
// apart, each seen most when it is dragged least. The lake: its lines sway.
void ShollowScene::animate(double t, int part, int parts, std::vector<uint32_t>& out) const {
    const auto piece = [&](const std::vector<Moving>& all) {
        const size_t from = all.size() * size_t(part) / size_t(parts), to = all.size() * size_t(part + 1) / size_t(parts);
        return std::span<const Moving>(all).subspan(from, to - from);
    };
    const int w = kWidth * fitted_.k, h = kHeight * fitted_.k;
    const auto zone = [&](int at, int c) { return fitted_.zones.px[size_t(at) * 3 + size_t(c)]; };
    struct Drag { // how far the two pictures have gone, how much of the first is seen
        float now, late;
        uint32_t first;
    };
    const auto drag = [&](float period) {
        const float u = float(std::fmod(t, double(period))) / period, v = u < 0.5f ? u + 0.5f : u - 0.5f;
        return Drag{(u - 0.5f) * period, (v - 0.5f) * period, uint32_t(256.0f * (1.0f - std::abs(2.0f * u - 1.0f)))};
    };
    const Drag river = drag(kSinceFlow), fall = drag(kFallFlow);
    const auto whole = [](float v) { return int(v + 1024.5f) - 1024; }; // to the nearest, for small moves
    const uint32_t* now = now_.data();
    for (const Moving& m : piece(fitted_.lava_px)) {
        const Drag& d = m.vx == 0.0f ? fall : river;
        const int x = int(m.at % uint32_t(w)), y = int(m.at / uint32_t(w));
        const auto dragged = [&](float far) {
            const int px = x - whole(m.vx * far), py = y - whole(m.vy * far);
            if (px < 0 || py < 0 || px >= w || py >= h || zone(py * w + px, 0) < 200) return now[m.at];
            return now[size_t(py) * size_t(w) + size_t(px)];
        };
        out[m.at] = blend(now[m.at], blend(dragged(d.late), dragged(d.now), d.first), uint32_t(m.much) + (m.much >> 7));
    }
    int line = -1;
    float sway = 0.0f, shine = 0.0f;
    for (const Moving& m : piece(fitted_.water_px)) {
        const int y = int(m.at / uint32_t(w));
        if (y != line) {
            line = y;
            const float p = m.vy, s = float(t);
            sway = m.vx * (0.6f * std::sin(p * 1.9f - 0.045f * s) + 0.4f * std::sin(p * 4.3f + 0.071f * s));
            shine = std::sin(p * 3.1f - 0.052f * s);
        }
        const int x = int(m.at % uint32_t(w)), px = std::clamp(x + int(std::lround(sway)), 0, w - 1), from = y * w + px;
        if (zone(from, 1) < 128) continue;
        const float glint = shine * std::sin(0.09f * float(x) / float(fitted_.k) + 0.021f * float(t) + m.vy);
        out[m.at] = scaled(now_[size_t(from)], uint32_t(256.0f + 26.0f * glint));
    }
    for (const Moving& m : piece(fitted_.glow_px)) {
        const float beat = 0.80f + 0.32f * std::sin(m.vx + 0.045f * float(t)) * std::sin(2.3f * m.vx - 0.017f * float(t));
        out[m.at] = blend(now_[m.at], scaled(now_[m.at], uint32_t(256.0f * beat)), m.much);
    }
}

// Now and then, far away: the clouds light up from within and a bolt falls
// behind the land. One slow pulse at a time, never a flicker.
void ShollowScene::lightning(double t, std::vector<uint32_t>& out) {
    constexpr double kEvery = 105.0;
    constexpr float kLasts = 34.0f;
    const double since = t - storm_since_ - kStormFade;
    if (!storm_ || since < 0.0) return;
    uint32_t seed = uint32_t(int64_t((storm_since_ + kStormFade) / 7.0)) * 0x9E3779B1u + uint32_t(int64_t(since / kEvery)) * 0x85EBCA77u;
    const auto random = [&](float from, float to) {
        seed = seed * 1664525u + 1013904223u;
        return from + (to - from) * float(seed >> 8) / float(1 << 24);
    };
    random(0.0f, 1.0f);
    const float age = float(std::fmod(since, kEvery)) - random(0.0f, float(kEvery) - kLasts);
    if (age < 0.0f || age >= kLasts) return;
    const float bright = age < 3.0f ? age / 3.0f : std::pow(1.0f - (age - 3.0f) / (kLasts - 3.0f), 2.0f);
    const int w = kWidth * fitted_.k, h = kHeight * fitted_.k;
    const float k = float(fitted_.k), cx = random(60.0f, 420.0f) * k, cy = random(70.0f, 170.0f) * k, reach = 190.0f * k;
    seen_storm_.flash = bright;
    seen_storm_.x = cx / k;
    seen_storm_.y = cy / k;
    const auto add = [&](size_t at, float r, float g, float b) {
        const uint32_t c = out[at];
        const auto part = [&](int shift, float more) { return uint32_t(std::min(255.0f, float(c >> shift & 255) + more)) << shift; };
        out[at] = part(16, r) | part(8, g) | part(0, b);
    };
    in_bands(std::max(0, int(cy - reach)), std::min(h, int(cy + reach)), [&](int top, int bottom) {
        for (int y = top; y < bottom; ++y)
            for (int x = std::max(0, int(cx - reach)); x < std::min(w, int(cx + reach)); ++x) {
                const size_t at = size_t(y) * size_t(w) + size_t(x);
                const float dx = (float(x) - cx) / reach, dy = (float(y) - cy) / reach * 1.35f, d = dx * dx + dy * dy;
                const uint8_t land = fitted_.masks.px[at * 3];
                if (d >= 1.0f || land == 255) continue;
                const uint8_t* cloud = &fitted_.clouds.px[at * 3];
                const float inside = 0.25f + 0.75f * float(255 - cloud[0]) / 255.0f, lit = 0.6f + 0.4f * float(cloud[2]) / 255.0f;
                const float v = bright * (1.0f - d) * (1.0f - d) * inside * lit * (1.0f - float(land) / 255.0f);
                add(at, 95.0f * v, 105.0f * v, 150.0f * v);
            }
    });
    // The bolt, gone before the light is.
    const float bolt = std::min(1.0f, bright * 1.5f) * (1.0f - age / kLasts);
    const auto stroke = [&](float x0, float y0, float x1, float y1, float wide, float much) {
        const float far = 7.0f * k * wide, length = std::max(1.0f, (x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
        for (int y = std::max(0, int(y0)); y < std::min(h, int(y1)); ++y)
            for (int x = std::max(0, int(std::min(x0, x1) - far)); x < std::min(w, int(std::max(x0, x1) + far)); ++x) {
                const size_t at = size_t(y) * size_t(w) + size_t(x);
                const float land = float(fitted_.masks.px[at * 3]) / 255.0f;
                if (land >= 1.0f) continue;
                const float px = float(x) - x0, py = float(y) - y0, u = std::clamp((px * (x1 - x0) + py * (y1 - y0)) / length, 0.0f, 1.0f);
                const float d = std::hypot(px - u * (x1 - x0), py - u * (y1 - y0)) / (k * wide);
                const float v = much * (1.0f - land) * (std::max(0.0f, 1.4f - d) + 0.22f * std::pow(std::max(0.0f, 1.0f - d / 7.0f), 2.0f));
                if (v > 0.0f) add(at, 190.0f * v, 205.0f * v, 255.0f * v);
            }
    };
    float x = cx, y = cy, slope = random(-0.5f, 0.5f);
    const float ground = float(h) * 0.72f;
    while (y < ground) {
        const float ny = y + random(5.0f, 15.0f) * k, nx = x + (slope * 8.0f + random(-9.0f, 9.0f)) * k;
        stroke(x, y, nx, ny, 1.0f, bolt);
        if (random(0.0f, 1.0f) < 0.22f) { // a branch, thinner and thinner
            float bx = nx, by = ny;
            const float side = random(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
            for (int i = 0; i < 5; ++i) {
                const float ey = by + random(4.0f, 10.0f) * k, ex = bx + side * random(2.0f, 13.0f) * k;
                stroke(bx, by, ex, ey, 0.6f, bolt * (0.7f - 0.12f * float(i)));
                bx = ex;
                by = ey;
            }
        }
        x = nx;
        y = ny;
    }
}

// The dots of the game's own tiles, with a soft shadow around so they stay legible.
void ShollowScene::letters(const SatansHollow& s, int k, int level) {
    s.background(colours_, banks_);
    const auto palette = s.palette();
    if (marks_k_ == k && marks_level_ == level && colours_ == seen_ && palette == palette_) return;
    marks_k_ = k;
    marks_level_ = level;
    seen_ = colours_;
    palette_ = palette;
    marks_.clear();
    const ShollowTexts::Page page = s.page();
    const Bridge laid = bridge(s);
    std::vector<uint8_t> own(colours_.size(), 0);
    for (int row = 0; row < kRows; ++row)
        for (int column = 0; column < kColumns; ++column) {
            const uint32_t tile = page[size_t(row * kColumns + column)];
            if (!written(tile) || (row == kBridgeRow && column >= laid.first && column < laid.first + laid.pieces)) continue; // in stone
            for (int y = row * 16; y < row * 16 + 16; ++y)
                for (int x = column * 16; x < column * 16 + 16; ++x) own[size_t(y * kWidth + x)] = own_dot(tile, colours_[size_t(y * kWidth + x)]);
        }
    constexpr int kFar = 3;
    const int w = kWidth * k;
    // The dots, enlarged like the sprites; what is not one keeps a colour of its own.
    constexpr uint32_t kNone = 0xFF000000u;
    std::vector<uint32_t> dots(own.size(), kNone), large;
    for (size_t i = 0; i < own.size(); ++i)
        if (own[i]) dots[i] = palette[colours_[i] & 63] & 0xFFFFFFu;
    const bool round = level > 0 && smooth_factor(level) == k;
    if (round) smooth(dots.data(), kWidth, kHeight, level, large);
    // The shadow: how much of the landscape is left, by how close the nearest dot is.
    std::vector<uint8_t> left(own.size(), 255);
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x) {
            if (!own[size_t(y * kWidth + x)]) continue;
            for (int j = std::max(0, y - kFar); j <= std::min(kHeight - 1, y + kFar); ++j)
                for (int i = std::max(0, x - kFar); i <= std::min(kWidth - 1, x + kFar); ++i) {
                    const int far = (i - x) * (i - x) + (j - y) * (j - y);
                    uint8_t& l = left[size_t(j * kWidth + i)];
                    // A thin black line, then a hint of shadow.
                    l = std::min(l, far <= 2 ? uint8_t(0) : uint8_t(255.0f * std::min(1.0f, 0.62f + 0.2f * (std::sqrt(float(far)) - 1.5f))));
                }
        }
    const auto fine = [&](int at, int n, int& a, int& b) { // between which two dots, and how far
        const float x = std::clamp((float(at) + 0.5f) / float(k) - 0.5f, 0.0f, float(n - 1));
        a = int(x);
        b = std::min(a + 1, n - 1);
        return x - float(a);
    };
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x) {
            const size_t at = size_t(y * kWidth + x);
            if (left[at] == 255) continue;
            for (int j = 0; j < k; ++j)
                for (int i = 0; i < k; ++i) {
                    const uint32_t to = uint32_t((y * k + j) * w + x * k + i), dot = round ? large[to] : dots[at];
                    int x0, x1, y0, y1;
                    const float u = fine(x * k + i, kWidth, x0, x1), v = fine(y * k + j, kHeight, y0, y1);
                    const auto part = [&](int px, int py) { return float(left[size_t(py * kWidth + px)]); };
                    const float keep = mixed(mixed(part(x0, y0), part(x1, y0), u), mixed(part(x0, y1), part(x1, y1), u), v);
                    marks_.push_back({to, dot == kNone && keep < 1.0f ? 0u : dot, dot == kNone ? uint8_t(keep) : uint8_t(0)});
                }
        }
}

// ---------------------------------------------------------------- the bridge

// The stones' file, like the land's: what the sun, the sky and the lava do to
// them, then their shape. In each, in game pixels: the whole bridge without
// its piers, with them, then its end while it is not finished, the piece the
// ship brings and the chain.
namespace {
constexpr int kAhead = 8, kAbove = 12, kTall = 48; // around the first piece: its tile's corner is there in the picture
constexpr int kEndRow = 96, kPieceAt = 24, kPieceWidth = 34, kPieceHeight = 28, kChainAt = 64, kChainWidth = 12, kChainHeight = 21;
constexpr int kEdge = 8; // room around a shape for its shadow
constexpr int kOver = 16; // and over the piece, for its chain
} // namespace

struct ShollowScene::Canvas { // a shape being put together, fine pixels
    int w = 0, h = 0;
    std::vector<uint32_t> from;
    std::vector<uint8_t> much, solid; // solid: what has a shadow
    float dark = 0.0f, shadow = 0.0f; // close around it; cast behind, down on the right
    float spread = 0.0f, dx = 0.0f, dy = 0.0f; // the shadow, in game pixels
    float dark_foot = 0.0f, shadow_foot = 0.0f; // no more of them below (0: everywhere)
};

std::vector<ShollowScene::Dot> ShollowScene::dots(const Canvas& c, int k) {
    // Three running means one after the other: as good as a bell curve.
    const auto blurred = [&](float sigma) {
        std::vector<float> a(c.solid.begin(), c.solid.end()), b(a.size());
        const int r = std::max(1, int(std::lround((std::sqrt(4.0f * sigma * sigma + 1.0f) - 1.0f) / 2.0f)));
        const auto pass = [&](const std::vector<float>& in, std::vector<float>& out, int lines, int n, int step, int next) {
            for (int line = 0; line < lines; ++line) {
                const auto at = [&](int i) { return i < 0 || i >= n ? 0.0f : in[size_t(line * next + i * step)]; };
                float sum = 0.0f;
                for (int i = 0; i < r; ++i) sum += at(i);
                for (int i = 0; i < n; ++i) {
                    sum += at(i + r) - at(i - r - 1);
                    out[size_t(line * next + i * step)] = sum / float(2 * r + 1);
                }
            }
        };
        for (int i = 0; i < 3; ++i) {
            pass(a, b, c.h, c.w, 1, c.w);
            pass(b, a, c.w, c.h, c.w, 1);
        }
        return a;
    };
    const std::vector<float> close = blurred(1.07f * float(k)), far = blurred(c.spread * float(k));
    const int sx = int(std::lround(c.dx * float(k))), sy = int(std::lround(c.dy * float(k)));
    std::vector<Dot> all;
    for (int y = 0; y < c.h; ++y) {
        const float row = float(y) / float(k);
        const auto left = [&](float foot) { return foot > 0.0f ? std::clamp((foot - row) / 8.0f, 0.0f, 1.0f) : 1.0f; };
        for (int x = 0; x < c.w; ++x) {
            const size_t at = size_t(y * c.w + x);
            const float dark = std::min(1.0f, close[at] / 255.0f * 1.5f) * c.dark * left(c.dark_foot);
            const float cast = x >= sx && y >= sy ? far[size_t((y - sy) * c.w + x - sx)] / 255.0f * c.shadow * left(c.shadow_foot) : 0.0f;
            const uint8_t keep = uint8_t(std::lround(255.0f * std::clamp((1.0f - dark) * (1.0f - cast), 0.0f, 1.0f)));
            if (c.much[at] || keep < 255) all.push_back({int16_t(x), int16_t(y), c.from[at], c.much[at], keep});
        }
    }
    return all;
}

void ShollowScene::build(const Bridge& b) {
    const int k = fitted_.k;
    const auto canvas = [&](int w, int h) {
        Canvas c;
        c.w = w * k;
        c.h = h * k;
        c.from.assign(size_t(c.w) * size_t(c.h), 0);
        c.much.assign(c.from.size(), 0);
        c.solid = c.much;
        return c;
    };
    // A part of the pictures, in game pixels, put on the canvas.
    const auto put = [&](Canvas& c, int from_x, int from_y, int w, int h, int x, int y, bool solid) {
        for (int j = 0; j < h * k; ++j)
            for (int i = 0; i < w * k; ++i) {
                const uint32_t from = uint32_t((from_y * k + j) * kStoneWidth * k + from_x * k + i);
                const uint8_t much = stone_.px[(size_t(3 * kStoneHeight * k) * size_t(kStoneWidth * k) + from) * 3];
                const size_t at = size_t((y * k + j) * c.w + x * k + i);
                if (!much || much < c.much[at]) continue;
                c.from[at] = from;
                c.much[at] = much;
                if (solid) c.solid[at] = much;
            }
    };
    if (stone_k_ != k) {
        files_[size_t(Land::Valley) - 1][size_t(Sheet::Stone)].resize(kStoneWidth * k, kStoneHeight * k * 4, stone_);
        stone_lit_.assign(size_t(kStoneWidth * k) * size_t(kStoneHeight * k), 0);
        stone_light_ = {};
        stone_light_[0][0] = -1.0f; // none yet
        stone_k_ = k;
        built_bridge_ = {};
        bridge_dots_.clear();
        for (int chain = 0; chain < 2; ++chain) {
            Canvas c = canvas(kPieceWidth + 2 * kEdge, kOver + kPieceHeight + kEdge);
            if (chain) put(c, kChainAt, kEndRow, kChainWidth, kChainHeight, kEdge + 11, kOver - 11, false);
            put(c, kPieceAt, kEndRow, kPieceWidth, kPieceHeight, kEdge, kOver, true);
            c.shadow = 0.5f;
            c.spread = 2.0f;
            c.dx = 2.7f;
            c.dy = 3.0f;
            piece_dots_[size_t(chain)] = dots(c, k);
        }
    }
    if (b == built_bridge_) return;
    built_bridge_ = b;
    bridge_dots_.clear();
    if (!b.pieces) return;
    // The game's stops at the far bank. The river painted here is wider: once
    // finished, the bridge goes on to the edge of the picture.
    const bool finished = b.first + b.pieces > kLastColumn;
    const int pieces = finished ? std::min(kColumns - b.first, kMostPieces + 2) : b.pieces;
    Canvas c = canvas(kAhead + pieces * 16 + 2 * kEdge, kTall + kEdge);
    put(c, 0, 0, kAhead, kTall, 0, 0, true);
    for (int half = 0; half < pieces * 2; ++half) { // a pier every two pieces, once there is one on each side
        const int joint = (half + 1) / 2;
        const bool pier = joint >= 2 && joint % 2 == 0 && joint < pieces;
        put(c, kAhead + half * 8, pier ? kTall : 0, 8, kTall, kAhead + half * 8, 0, true);
    }
    if (!finished) put(c, 8, kEndRow, 8, kTall, kAhead + pieces * 16, 0, true);
    c.dark = 0.72f;
    c.dark_foot = 46.0f;
    c.shadow = 0.45f;
    c.spread = 2.3f;
    c.dx = 3.0f;
    c.dy = 4.0f;
    c.shadow_foot = 38.0f;
    bridge_dots_ = dots(c, k);
}

ShollowScene::Light ShollowScene::shown() const {
    if (fade_ >= 1.0) return light_;
    Light l = light_;
    const float u = std::floor(float(fade_) * 64.0f) / 64.0f;
    for (size_t i = 0; i < 3; ++i) {
        l.sun[i] = mixed(light_from_.sun[i], light_.sun[i], u);
        l.sky[i] = mixed(light_from_.sky[i], light_.sky[i], u);
    }
    return l;
}

void ShollowScene::light_stones() {
    const Light l = shown();
    if (stone_light_[0] == l.sun && stone_light_[1] == l.sky) return;
    stone_light_ = {l.sun, l.sky};
    static const auto sun_light = squares(kSunWhite), sky_light = squares(kSkyWhite), lava_light = squares(kLavaWhite);
    const Tone& screen = tone();
    const size_t w = size_t(kStoneWidth * stone_k_), all = stone_lit_.size() * 3;
    in_bands(0, kStoneHeight * stone_k_, [&](int from, int to) {
        for (size_t at = size_t(from) * w; at < size_t(to) * w; ++at) {
            const uint8_t* sun = &stone_.px[at * 3];
            if (!sun[all * 3]) continue; // not part of anything
            uint32_t rgb = 0;
            for (size_t c = 0; c < 3; ++c) {
                const float v = sun_light[sun[c]] * l.sun[c] + sky_light[sun[all + c]] * l.sky[c] + lava_light[sun[all * 2 + c]];
                rgb = rgb << 8 | uint32_t(screen(std::max(0.0f, v * kExposure)) + 0.5f);
            }
            stone_lit_[at] = rgb;
        }
    });
}

void ShollowScene::stamp(const std::vector<Dot>& all, int left, int top, std::vector<uint32_t>& out) const {
    const int w = kWidth * fitted_.k, h = kHeight * fitted_.k;
    for (const Dot& d : all) {
        const int x = left + d.x, y = top + d.y;
        if (x < 0 || y < 0 || x >= w || y >= h) continue;
        uint32_t& to = out[size_t(y) * size_t(w) + size_t(x)];
        to = d.much == 255 ? stone_lit_[d.from] : blend(scaled(to, uint32_t(d.keep) + (d.keep >> 7)), stone_lit_[d.from], uint32_t(d.much) + (d.much >> 7));
    }
}

bool ShollowScene::piece(double x, double y, bool chain, std::vector<uint32_t>& out) const {
    const int k = fitted_.k;
    if (!valid_ || fitted_.view.land != Land::Valley || stone_k_ != k || out.size() != now_.size()) return false;
    // The game's own is 17 lines down in its sprite; ours stands 8 higher in its picture.
    stamp(piece_dots_[chain], int(std::lround((x - 4.0 - kEdge) * k)), int(std::lround((y + 17.0 - 8.0 - kOver) * k)), out);
    return true;
}

void ShollowScene::prepare(int k) {
    if (!complete()) return;
    fit({Land::Valley, 0}, k);
    build({});
    for (auto* picture : {&now_, &from_, &to_}) picture->assign(size_t(kWidth * k) * size_t(kHeight * k), 0);
}

bool ShollowScene::paint(const SatansHollow& s, double t, int k, int level, std::vector<uint32_t>& out) {
    const View v = view(s);
    if (v.land == Land::None || k < 1 || !complete()) {
        valid_ = false;
        seen_storm_ = {};
        return false;
    }
    bool here = false;
    for (int i = 0; i < SatansHollow::kSlots && storms; ++i) {
        const auto one = s.sprite(i);
        here = here || (one.shown() && SatansHollow::thing(one.code) == SatansHollow::Thing::Satan);
    }
    if (here) satan_ = t;
    const bool storm = storms && (here || (storm_ && t >= satan_ && t - satan_ < kStormStays));
    if (storm && !storm_) storm_since_ = t;
    const bool turns = storm != storm_;
    storm_ = storm;
    const Light plain = light(s.palette()), l = storm ? stormy(plain) : plain;
    const bool same_place = valid_ && fitted_.k == k && fitted_.view == v;
    const bool cut = t < last_ - kJump || t > last_ + kJump;
    const bool jump = !same_place || (cut && (changing() || !(l == light_)));
    const double gone = cut ? kStormFade : std::max(0.0, t - last_);
    seen_storm_.flash = 0.0f;
    seen_storm_.dark = std::clamp(seen_storm_.dark + float((storm ? 1.0 : -0.5) * gone / kStormFade), 0.0f, 1.0f);
    if (t < last_) since_ += t - last_; // going back, the fade waits
    last_ = t;
    if (jump) {
        fit(v, k);
        rows_ = kHeight * k;
        now_.resize(size_t(kWidth * k) * size_t(rows_));
        to_.resize(now_.size());
        from_.resize(now_.size());
        in_bands(0, rows_, [&](int a, int b) { compose(l, a, b, now_); });
        light_ = light_from_ = l;
        built_ = rows_;
        fade_ = 1.0;
        valid_ = true;
    } else {
        if (!(l == light_)) { // the next step, from what is seen now
            from_ = now_;
            light_from_ = shown();
            light_ = l;
            build_frames_ = turns ? kStormBuild : kBuildFrames;
            fade_frames_ = turns && storm ? kStormFade : kFadeFrames;
            built_ = 0;
            fade_ = 0.0;
        }
        if (built_ < rows_) {
            const int next = std::min(rows_, built_ + (rows_ + build_frames_ - 1) / build_frames_);
            in_bands(built_, next, [&](int a, int b) { compose(light_, a, b, to_); });
            built_ = next;
            since_ = t;
        } else if (fade_ < 1.0) {
            const double before = fade_;
            fade_ = std::clamp((t - since_) / fade_frames_, before, 1.0);
            if (fade_ >= 1.0) std::swap(now_, to_);
            else if (int(fade_ * 256.0) != int(before * 256.0))
                in_bands(0, rows_, [&](int a, int b) {
                    const size_t w = size_t(kWidth * k), at = size_t(a) * w;
                    blend(from_.data() + at, to_.data() + at, uint32_t(fade_ * 256.0), now_.data() + at, size_t(b - a) * w);
                });
        }
    }
    out = now_;
    const int parts = workers_.width();
    workers_.run(parts, [&](int i) { animate(t, i, parts, out); });
    lightning(t, out);
    if (v.land == Land::Valley) {
        const Bridge b = bridge(s);
        build(b);
        light_stones();
        stamp(bridge_dots_, (b.first * 16 - kAhead) * k, (kBridgeRow * 16 - kAbove) * k, out);
    }
    letters(s, k, level);
    for (const Mark& m : marks_) out[m.at] = m.keep ? scaled(out[m.at], m.keep) : m.colour;
    return true;
}

} // namespace ae
