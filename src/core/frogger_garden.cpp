#include "core/frogger_garden.h"

#include "core/blast_paint.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = Frogger::kScreenWidth;
constexpr int kFine = 2; // drawn that much finer, then averaged
// The hedge, in game pixels: every 48, a bay between two bushes.
constexpr int kHedgeTop = 24, kHedgeEnd = 47, kBayTop = 31, kPeriod = 48, kBayLeft = 6, kBayRight = 25;
constexpr int kHedgeFrom = FroggerGarden::kHedgeFrom, kHedgeHigh = 34;

struct Dice {
    uint32_t seed;
    float operator()(float from, float to) {
        seed = seed * 1664525u + 1013904223u;
        return from + (to - from) * float(seed >> 8) / float(1 << 24);
    }
};

float grain(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) >> 8) / float(1 << 24);
}
float smooth_grain(float x, float y, uint32_t seed) {
    const int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - float(i), v = y - float(j);
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = grain(i, j, seed), b = grain(i + 1, j, seed), c = grain(i, j + 1, seed), d = grain(i + 1, j + 1, seed);
    return a + (b - a) * u + (c - a + (a - b - c + d) * u) * v;
}

// All four parts of a colour, `much` out of 255.
uint32_t scale(uint32_t c, uint32_t much) {
    much += much >> 7;
    return ((c & 0xFF00FFu) * much >> 8 & 0xFF00FFu) | ((c >> 8 & 0xFF00FFu) * much & 0xFF00FF00u);
}

// A clear sheet, in game pixels, whose left edge is at -pad.
class Sheet {
public:
    Sheet(int k, int pad, int top, int high) : scale_(float(k * kFine)), pad_(pad), top_(top), k_(k), w_((kW + 2 * pad) * k), h_(high * k) {
        dots_.assign(size_t(w_ * kFine) * size_t(h_ * kFine), 0);
    }
    // Every dot of a box for which `paint` gives a colour (0: none).
    template <class F> void fill(float x0, float y0, float x1, float y1, F&& paint) {
        const int left = std::max(0, int((x0 + float(pad_)) * scale_)), right = std::min(w_ * kFine - 1, int((x1 + float(pad_)) * scale_) + 1);
        const int up = std::max(0, int((y0 - float(top_)) * scale_)), down = std::min(h_ * kFine - 1, int((y1 - float(top_)) * scale_) + 1);
        for (int j = up; j <= down; ++j)
            for (int i = left; i <= right; ++i)
                if (const uint32_t c = paint((float(i) + 0.5f) / scale_ - float(pad_), (float(j) + 0.5f) / scale_ + float(top_))) dots_[size_t(j) * size_t(w_ * kFine) + size_t(i)] = c;
    }
    void disc(float x, float y, float rx, float ry, Rgb c) {
        const uint32_t dot = pack(c);
        fill(x - rx, y - ry, x + rx, y + ry, [&](float u, float v) {
            const float a = (u - x) / rx, b = (v - y) / ry;
            return a * a + b * b < 1.0f ? dot : 0u;
        });
    }
    // One side of its vein catches more light than the other.
    void leaf(float x, float y, float angle, float length, float width, Rgb c) {
        const float ax = std::cos(angle), ay = std::sin(angle);
        const uint32_t lit = pack(mix(c, {225.0f, 240.0f, 170.0f}, 0.13f)), dark = pack(mix(c, {0.0f, 12.0f, 4.0f}, 0.2f));
        fill(std::min(x, x + ax * length) - width, std::min(y, y + ay * length) - width, std::max(x, x + ax * length) + width, std::max(y, y + ay * length) + width, [&](float u, float v) {
            const float along = ((u - x) * ax + (v - y) * ay) / length, across = (v - y) * ax - (u - x) * ay;
            if (along <= 0.0f || along >= 1.0f || std::abs(across) > width * 2.6f * std::sqrt(along) * (1.0f - along)) return 0u;
            return across * ax < 0.0f ? lit : dark;
        });
    }
    std::vector<uint32_t> done() const { // premultiplied
        std::vector<uint32_t> out(size_t(w_) * size_t(h_));
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) {
                uint32_t a = 0, r = 0, g = 0, b = 0;
                for (int j = 0; j < kFine; ++j)
                    for (int i = 0; i < kFine; ++i)
                        if (const uint32_t c = dots_[size_t(y * kFine + j) * size_t(w_ * kFine) + size_t(x * kFine + i)]) a += 255, r += c >> 16 & 255, g += c >> 8 & 255, b += c & 255;
                constexpr uint32_t n = kFine * kFine;
                out[size_t(y) * size_t(w_) + size_t(x)] = a / n << 24 | r / n << 16 | g / n << 8 | b / n;
            }
        return out;
    }

private:
    static uint32_t pack(Rgb c) { return 0xFF000000u | clip(c.r) << 16 | clip(c.g) << 8 | clip(c.b); }
    float scale_;
    int pad_, top_, k_, w_, h_;
    std::vector<uint32_t> dots_;
};

} // namespace

bool FroggerGarden::in_hedge(float x, float y) {
    if (y < float(kHedgeTop) || y >= float(kHedgeEnd)) return false;
    float at = std::fmod(x, float(kPeriod));
    if (at < 0.0f) at += float(kPeriod);
    return y < float(kBayTop) || at < float(kBayLeft) || at >= float(kBayRight);
}

void FroggerGarden::make_bank(int k, int top, uint32_t seed) {
    const size_t which = top == kBanks[0] ? 0 : 1;
    // The earth, with its stones along the water and the road.
    const int w = kW * k, h = kBank * k;
    std::vector<uint32_t>& ground = ground_[which];
    ground.resize(size_t(w) * size_t(h));
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const float x = float(i) / float(k), y = float(j) / float(k);
            const float n = 0.55f * smooth_grain(x / 2.6f, y / 2.0f, seed) + 0.25f * smooth_grain(x * 1.7f, y * 1.7f, seed + 1) + 0.2f * grain(i, j, seed + 2);
            const Rgb c = mix({34.0f, 27.0f, 22.0f}, {118.0f, 98.0f, 78.0f}, n * n * 1.3f);
            ground[size_t(j) * size_t(w) + size_t(i)] = clip(c.r) << 16 | clip(c.g) << 8 | clip(c.b);
        }
    Dice dice{seed * 7919u};
    std::vector<Strip>& plants = plants_[which];
    plants.clear();
    const auto stones = [&](float from, float to) {
        Sheet sheet(k, kPad, top - 1, kBank + 2);
        for (int i = 0; i < 130; ++i) {
            const float x = dice(0.0f, float(kW)), y = float(top) + dice(from, to), r = dice(0.25f, 0.85f), grey = dice(92.0f, 168.0f);
            sheet.disc(x + 0.15f, y + 0.25f, r, r * 0.75f, {20.0f, 17.0f, 14.0f});
            sheet.disc(x, y, r, r * 0.7f, {grey, grey - 5.0f, grey - 14.0f});
            sheet.disc(x - r * 0.25f, y - r * 0.2f, r * 0.5f, r * 0.35f, {grey + 32.0f, grey + 27.0f, grey + 16.0f});
        }
        const std::vector<uint32_t> dots = sheet.done(); // they lie on the ground
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                const uint32_t s = dots[size_t(j + k) * size_t((kW + 2 * kPad) * k) + size_t(i + kPad * k)];
                uint32_t& d = ground[size_t(j) * size_t(w) + size_t(i)];
                d = (s & 0xFFFFFFu) + scale(d, 255 - (s >> 24));
            }
    };
    stones(0.6f, 1.7f);
    stones(14.7f, 15.4f);
    // Rows of lavender, each in front of the one before.
    constexpr int kRowsOf = 7;
    for (int row = 0; row < kRowsOf; ++row) {
        const float base = float(top) + 4.3f + 1.75f * float(row);
        Strip strip;
        strip.top = int(base) - 5;
        strip.high = 7;
        Sheet sheet(k, kPad, strip.top, strip.high);
        for (float x = -2.0f; x < float(kW) + 2.0f; x += dice(0.15f, 0.4f)) // the leaves, at the foot
            sheet.leaf(x, base + dice(-0.1f, 0.4f), -kTurn / 4.0f + dice(-0.8f, 0.8f), dice(1.2f, 2.6f), 0.26f, mix({20.0f, 34.0f, 20.0f}, {66.0f, 92.0f, 50.0f}, dice(0.0f, 1.0f)));
        for (float x = -2.0f; x < float(kW) + 2.0f; x += dice(0.65f, 1.85f)) {
            const float clump = smooth_grain(x / 5.0f, float(row) * 0.7f, seed + 5), lean = dice(-0.24f, 0.24f), high = dice(1.7f, 2.6f) + 0.8f * clump, from = base - dice(0.1f, 1.3f);
            constexpr std::array<Rgb, 4> kSpikes = {{{108.0f, 62.0f, 178.0f}, {134.0f, 84.0f, 205.0f}, {92.0f, 48.0f, 158.0f}, {156.0f, 112.0f, 222.0f}}};
            const Rgb own = mix(kSpikes[size_t(dice(0.0f, 3.99f))], {66.0f, 30.0f, 130.0f}, 0.35f * (1.0f - clump));
            for (int i = 0; i < 9; ++i) { // its flowers, up to the tip
                const float up = float(i) / 8.0f, r = 0.47f * (1.0f - 0.5f * up);
                Rgb c = mix(own, {20.0f, 8.0f, 46.0f}, 0.5f * (1.0f - up));
                c = mix(c, {226.0f, 204.0f, 255.0f}, 0.5f * up * dice(0.0f, 1.0f));
                sheet.disc(x + lean * high * up + dice(-0.18f, 0.18f), from - high * up, r, r * 1.1f, c);
            }
        }
        strip.dots = sheet.done();
        plants.push_back(std::move(strip));
    }
}

void FroggerGarden::make_hedge(int k) {
    // How deep in the bush: 0 outside, 1 far from its edges.
    const auto depth = [](float x, float y) {
        int in = 0;
        for (int j = -2; j <= 2; ++j)
            for (int i = -2; i <= 2; ++i) in += in_hedge(x + float(i) * 0.8f, std::max(y + float(j) * 0.8f, float(kHedgeTop)));
        return float(in) / 25.0f;
    };
    hedge_.top = kHedgeFrom;
    hedge_.high = kHedgeHigh;
    Sheet sheet(k, kPad, hedge_.top, hedge_.high);
    sheet.fill(-float(kPad), float(kHedgeTop), float(kW + kPad), float(kHedgeEnd), [&](float x, float y) { return in_hedge(x, y) && depth(x, y) > 0.75f ? 0xFF0C1E0Au : 0u; });
    Dice dice{4711};
    constexpr int kLeaves = 15000;
    for (int i = 0; i < kLeaves; ++i) { // from the heart to the light
        const float x = dice(-3.0f, float(kW) + 3.0f), y = dice(float(kHedgeTop) - 0.6f, float(kHedgeEnd) + 0.4f), in = depth(x, y);
        if (in < 0.45f || (in < 0.7f && dice(0.0f, 1.0f) < 0.4f)) continue;
        const float t = float(i) / float(kLeaves), bump = 0.65f * smooth_grain(x / 3.4f, y / 3.0f, 71) + 0.35f * smooth_grain(x / 1.4f, y / 1.3f, 72);
        const float light = (0.1f + 0.95f * t * bump) * (0.45f + 0.6f * depth(x, y + 3.0f)); // it comes from above
        Rgb c = mix({14.0f, 40.0f, 14.0f}, {74.0f, 142.0f, 46.0f}, std::clamp(light * 1.6f, 0.0f, 1.0f));
        if (light > 0.45f) c = mix(c, {150.0f, 196.0f, 86.0f}, std::min(1.0f, (light - 0.45f) * 1.8f));
        sheet.leaf(x, y, dice(0.0f, kTurn), dice(1.1f, 2.0f), 0.55f, c);
    }
    for (int left = 520, tries = 0; left > 0 && tries < 60000; ++tries) { // most of the flowers along the edges, as on the board
        const float x = dice(0.0f, float(kW)), y = dice(float(kHedgeTop) + 0.4f, float(kHedgeEnd) - 0.2f), in = depth(x, y);
        if (!in_hedge(x, y) || (in > 0.93f && dice(0.0f, 1.0f) < 0.8f)) continue;
        --left;
        const float r = dice(0.36f, 0.68f), turn = dice(0.0f, 1.2f);
        constexpr std::array<Rgb, 4> kFlowers = {{{236.0f, 84.0f, 34.0f}, {250.0f, 120.0f, 46.0f}, {222.0f, 52.0f, 40.0f}, {255.0f, 160.0f, 70.0f}}};
        const Rgb own = mix(kFlowers[size_t(dice(0.0f, 3.99f))], {50.0f, 20.0f, 10.0f}, 0.35f * (1.0f - depth(x, y + 2.0f)));
        sheet.disc(x + 0.15f, y + 0.4f, r * 1.5f, r * 1.4f, {9.0f, 24.0f, 8.0f});
        for (int p = 0; p < 5; ++p) {
            const float a = turn + kTurn * float(p) / 5.0f;
            sheet.disc(x + std::cos(a) * r, y + std::sin(a) * r, r * 0.78f, r * 0.78f, mix(own, {96.0f, 12.0f, 12.0f}, dice(0.0f, 0.3f)));
        }
        sheet.disc(x, y, r * 0.5f, r * 0.5f, {255.0f, 226.0f, 120.0f});
    }
    hedge_.dots = sheet.done();
    // Its shadow, to the right and below, soft.
    const int w = kW * k, h = kHedgeHigh * k;
    hedge_shade_.resize(size_t(w) * size_t(h));
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const float x = float(i) / float(k), y = float(kHedgeFrom) + float(j) / float(k);
            hedge_shade_[size_t(j) * size_t(w) + size_t(i)] = y < float(kHedgeTop) ? uint8_t(255) : uint8_t(255.0f * (1.0f - 0.55f * depth(x - 0.8f, y - 2.0f)));
        }
}

void FroggerGarden::make(int k) {
    make_bank(k, kBanks[0], 11);
    make_bank(k, kBanks[1], 29);
    make_hedge(k);
}

void FroggerGarden::blow(const uint32_t* from, int k, uint32_t* to) const {
    const int w = kW * k, most = kPad * k * 16 - 16;
    from += kPad * k;
    for (int x = 0; x < w; x += kRun) {
        const int at = std::clamp(move_[size_t(x / kRun)], -most, most);
        const uint32_t *p = from + x + (at >> 4), *q = p + 1, b = uint32_t(at & 15), a = 16 - b;
        uint32_t* o = to + x;
        for (int i = 0; i < kRun; ++i) { // simple enough for the compiler to do several at once
            const uint32_t low = ((p[i] & 0xFF00FFu) * a + (q[i] & 0xFF00FFu) * b) >> 4 & 0xFF00FFu;
            const uint32_t up = ((p[i] >> 8 & 0xFF00FFu) * a + (q[i] >> 8 & 0xFF00FFu) * b) >> 4 & 0xFF00FFu;
            const uint32_t left = 256 - (up >> 16) - (up >> 23);
            o[i] = (low | (up & 0xFFu) << 8) + (((o[i] & 0xFF00FFu) * left >> 8 & 0xFF00FFu) | ((o[i] & 0xFF00u) * left >> 8 & 0xFF00u));
        }
    }
}

namespace {
float phase(double t, double turns) { return float(turns * t - std::floor(turns * t)) * kTurn; } // turns a frame
} // namespace

// Gusts that go to the right, over the banks.
void FroggerGarden::feel_wind(double t, int k, size_t bank, size_t row) {
    const int runs = kW * k / kRun;
    move_.resize(size_t(runs));
    wind_.resize(size_t(runs));
    const float own = float(row) * 0.5f + float(bank) * 2.0f, a = phase(t, 1.0 / 170.0), b = phase(t, 1.0 / 74.0), c = phase(t, 1.0 / 410.0);
    for (int x = 0; x < runs; ++x) {
        const float at = float(x * kRun + kRun / 2) / float(k);
        wind_[size_t(x)] = int((0.35f + 0.3f * std::sin(at * 0.031f - a + own) + 0.24f * (0.7f + 0.5f * std::sin(at * 0.017f - c)) * std::sin(at * 0.21f - b + own * 1.7f)) * float(16 * k * 64));
    }
}

void FroggerGarden::bend(const Strip& strip, int k, int y) {
    const int foot = (strip.high - 2) * k;
    const float up = std::max(0.0f, float(foot - y) / float(foot)), high = up * std::sqrt(up);
    const int much = -int(high * 64.0f); // what shows there comes from the left
    for (size_t x = 0; x < move_.size(); ++x) move_[x] = wind_[x] * much >> 12;
}

void FroggerGarden::paint_front(double t, int k, int from, int end, std::vector<uint32_t>& out) {
    constexpr size_t kRowsInFront = 2;
    const int w = kW * k, across = (kW + 2 * kPad) * k, most = kPad * k * 16 - 16;
    from = std::max(from, 0);
    end = std::min(end, w);
    for (size_t row = plants_[0].size() - std::min(plants_[0].size(), kRowsInFront); row < plants_[0].size(); ++row) {
        const Strip& strip = plants_[0][row];
        feel_wind(t, k, 0, row);
        for (int y = 0; y < strip.high * k; ++y) {
            bend(strip, k, y);
            const uint32_t* dots = &strip.dots[size_t(y) * size_t(across) + size_t(kPad * k)];
            uint32_t* to = &out[size_t(strip.top * k + y) * size_t(w)];
            for (int x = from; x < end; ++x) { // as blow(), but what does not hide a dot leaves its top byte
                const int at = std::clamp(move_[size_t(x / kRun)], -most, most);
                const uint32_t *p = dots + x + (at >> 4), b = uint32_t(at & 15), a = 16 - b;
                const uint32_t low = ((p[0] & 0xFF00FFu) * a + (p[1] & 0xFF00FFu) * b) >> 4 & 0xFF00FFu;
                const uint32_t up = ((p[0] >> 8 & 0xFF00FFu) * a + (p[1] >> 8 & 0xFF00FFu) * b) >> 4 & 0xFF00FFu;
                const uint32_t hides = up >> 16;
                if (hides) to[x] = (((low | (up & 0xFFu) << 8) + (scale(to[x], 255 - hides) & 0xFFFFFFu)) & 0xFFFFFFu) | (hides < 128 ? to[x] & 0xFF000000u : 0u);
            }
        }
    }
}

void FroggerGarden::paint(double t, int k, std::vector<uint32_t>& out) {
    const int w = kW * k, runs = w / kRun, across = (kW + 2 * kPad) * k;
    for (size_t bank = 0; bank < kBanks.size(); ++bank) {
        std::copy(ground_[bank].begin(), ground_[bank].end(), out.begin() + ptrdiff_t(w) * kBanks[bank] * k);
        for (size_t row = 0; row < plants_[bank].size(); ++row) {
            const Strip& strip = plants_[bank][row];
            feel_wind(t, k, bank, row);
            for (int y = 0; y < strip.high * k; ++y) {
                bend(strip, k, y);
                blow(&strip.dots[size_t(y) * size_t(across)], k, &out[size_t(strip.top * k + y) * size_t(w)]);
            }
        }
    }
    // The hedge only quivers: two waves that cross it.
    const float a = phase(t, 1.0 / 96.0), b = phase(t, 1.0 / 143.0);
    for (auto& wave : waves_) wave.resize(size_t(runs));
    for (int x = 0; x < runs; ++x) {
        const float at = float(x * kRun + kRun / 2) / float(k), size = 0.17f * float(16 * k * 16);
        waves_[0][size_t(x)] = int(size * std::sin(at * 0.33f - a));
        waves_[1][size_t(x)] = int(size * std::cos(at * 0.33f - a));
        waves_[2][size_t(x)] = int(size * std::sin(at * 0.12f - b));
        waves_[3][size_t(x)] = int(size * std::cos(at * 0.12f - b));
    }
    for (int y = 0; y < hedge_.high * k; ++y) {
        const float at = float(y) / float(k);
        const int s0 = int(256.0f * std::sin(at * 0.5f)), c0 = int(256.0f * std::cos(at * 0.5f)), s1 = int(256.0f * std::sin(at * -0.37f)), c1 = int(256.0f * std::cos(at * -0.37f));
        uint32_t* to = &out[size_t(hedge_.top * k + y) * size_t(w)];
        const uint8_t* shade = &hedge_shade_[size_t(y) * size_t(w)];
        for (size_t x = 0; x < size_t(runs); ++x) move_[x] = (waves_[0][x] * c0 + waves_[1][x] * s0 + waves_[2][x] * c1 + waves_[3][x] * s1) >> 12;
        for (int x = 0; x < w; ++x)
            if (shade[x] != 255) to[x] = scale(to[x], shade[x]);
        blow(&hedge_.dots[size_t(y) * size_t(across)], k, to);
    }
}

} // namespace ae
