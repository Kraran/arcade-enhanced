#include "core/defender_fx.h"

#include "core/blast_paint.h"
#include "core/defender_warp.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = Defender::kScreenWidth, kH = Defender::kScreenHeight;
constexpr float kSparkDrag = 0.06f;
constexpr float kFlashFrames = 9.0f, kRingFrames = 22.0f, kFireFrames = 34.0f;
constexpr size_t kMostSparks = 1400;
constexpr float kWorld = 2048.0f;

} // namespace

void DefenderFx::reset() {
    sparks_.clear();
    blasts_.clear();
    doomed_.clear();
    bomb_ = -1e9;
    valid_ = false;
}

float DefenderFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

void DefenderFx::burst(float x, float y, float scale, int sparks, const std::vector<uint32_t>& colours, double born) {
    for (int i = 0; i < sparks && sparks_.size() < kMostSparks; ++i) {
        const float a = random(0.0f, kTurn), speed = random(0.25f, 2.2f) * std::sqrt(scale);
        sparks_.push_back({x + std::cos(a) * random(0.0f, 4.0f), y + std::sin(a) * random(0.0f, 4.0f), std::cos(a) * speed, std::sin(a) * speed,
                           colours[size_t(i) % colours.size()], born, random(16.0f, 34.0f) * std::sqrt(scale), random(0.7f, 1.4f)});
    }
    const Rgb own = mix(rgb(colours[0]), {255.0f, 200.0f, 110.0f}, 0.4f);
    blasts_.push_back({x, y, scale, clip(own.r) << 16 | clip(own.g) << 8 | clip(own.b), born});
}

void DefenderFx::update(const Defender& d, const DefenderMotion& motion) {
    const uint64_t f = d.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    valid_ = true;
    frame_ = f;
    const double now = double(f);
    std::erase_if(sparks_, [&](const Spark& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) { return now - b.born > std::max(b.fire ? kFireFrames : 0.0f, (kRingFrames + 4.0f) * std::max(1.0f, b.scale)); });
    std::erase_if(doomed_, [&](const Doomed& v) { return now > v.until + 1.0; });
    if (d.events().bomb) {
        bomb_ = now;
        bomb_x_ = float(d.word(0xA0C3)) / 128.0f + 8.0f + float(d.word(0xA020)) / 32.0f;
        bomb_y_ = float(d.peek(0xA0C5)) + 3.0f - float(Defender::kTop);
    }
    laser_ = d.shade(1);
    shot_ = d.shade(9);

    for (const DefenderMotion::Cloud& c : motion.clouds()) {
        if (!c.state || c.gathers || !c.fresh) continue;
        ++hits_;
        if (!explosions) continue;
        // In the colours of what it was, the most used first.
        const Defender::Picture p = d.picture(c.picture);
        std::array<int, 16> used{};
        int lit = 0;
        for (const uint8_t v : p.v)
            if (v) {
                ++used[v];
                ++lit;
            }
        if (!lit) continue;
        std::vector<uint32_t> colours;
        for (int k = 0; k < 3; ++k) {
            const auto most = std::max_element(used.begin(), used.end());
            if (!*most) break;
            colours.push_back(d.shade(uint8_t(most - used.begin())));
            *most = 0;
        }
        colours.push_back(0xFFF0C0u);
        const float scale = std::clamp(float(lit) / 34.0f, 0.5f, 1.4f);
        const float x = float(c.across) / 32.0f, y = float(c.line - Defender::kTop);
        double born = now;
        if (waves && now - bomb_ <= 1.0) {
            const float far = std::hypot(std::remainder(x - bomb_x_, kWorld), y - bomb_y_);
            born = std::max(now, bomb_ + double(DefenderWarp::arrival(far)));
            if (born > now) {
                Doomed v{x - 2.0f * float(c.dx), y - float(c.dy), p.w, std::vector<uint32_t>(p.v.size()), born};
                std::transform(p.v.begin(), p.v.end(), v.px.begin(), [&](uint8_t own) { return own ? d.shade(own) | 0xFF000000u : 0u; });
                doomed_.push_back(std::move(v));
            }
        }
        burst(x, y, scale, int(64.0f * scale), colours, born);
    }
    if (!d.events().burst) return;
    ++ships_;
    if (!explosions) return;
    const float x = float(d.word(0xA0C3)) / 128.0f + 8.0f + float(d.word(0xA020)) / 32.0f, y = float(d.peek(0xA0C5)) + 3.0f - float(Defender::kTop);
    burst(x, y, 2.6f, 160, {0xFFE080u, 0x60C0FFu, 0xFFFFFFu, 0xFF7030u}, now);
    blasts_.back().fire = true;
}

void DefenderFx::draw(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    SpillCanvas c{out, kW * k, kH * k};
    const float s = float(k);
    if (lights) {
        const Rgb laser = mix(rgb(laser_), {255.0f, 255.0f, 255.0f}, 0.25f), shot = mix(rgb(shot_), {255.0f, 255.0f, 255.0f}, 0.25f);
        float ship = -1.0f;
        for (const DefenderMotion::Thing& th : motion.things()) {
            if (!motion.shown(th)) continue;
            const DefenderMotion::Place p = motion.place(th, t);
            const float x = float(p.x), y = float(p.y);
            if (th.now.kind == Defender::Mark::Shell) {
                c.light((x + 2.0f) * s, (y + 1.5f) * s, 9.0f * s, shot.r, shot.g, shot.b, 0.34f);
                c.light((x + 2.0f) * s, (y + 1.5f) * s, 20.0f * s, shot.r, shot.g, shot.b, 0.18f);
            } else if (th.now.kind == Defender::Mark::Ship) {
                const bool left = th.now.picture == 0xF9CB;
                const float way = float(motion.heading(th, t));
                ship = x + 8.0f + 8.0f * way;
                int flame = 0;
                for (int i = 0; i < 4 * th.now.lines; ++i) flame += th.now.bytes[size_t(i + (left ? 8 * th.now.lines : 0))] != 0;
                if (flame > 5) c.light((x + 8.0f - 11.0f * way) * s, (y + 3.5f) * s, 18.0f * s, 255.0f, 150.0f, 60.0f, 0.02f * float(std::min(flame, 14)));
            }
        }
        for (const DefenderMotion::Beam& b : motion.beams()) {
            const float tip = float(motion.tip(b, t)), y = (float(b.line - Defender::kTop) + 0.5f) * s;
            c.light(tip * s, y, 14.0f * s, laser.r, laser.g, laser.b, 0.4f);
            // Along the beam, weaker and weaker as it goes back.
            const float way = b.left ? 1.0f : -1.0f, whole = ship < 0.0f ? 48.0f : std::min(96.0f, (ship - tip) * way);
            for (float away = 9.0f; away < whole; away += 9.0f)
                c.light((tip + way * away) * s, y, 9.0f * s, laser.r, laser.g, laser.b, 0.24f * (1.0f - away / 110.0f));
        }
    }
    // White-hot as the wave comes.
    for (const Doomed& v : doomed_) {
        const float left = float(v.until - t) - 1.0f;
        if (left <= 0.0f || v.w <= 0) continue;
        const float edge = float(motion.view(t) / 32.0) + float(Defender::kLeft);
        const int x0 = int(std::lround((std::remainder(v.x - edge - float(kW) / 2.0f, kWorld) + float(kW) / 2.0f) * s)), y0 = int(std::lround(v.y * s));
        const float hot = std::clamp(1.0f - left / 6.0f, 0.0f, 0.9f);
        for (size_t n = 0; n < v.px.size(); ++n)
            if (v.px[n]) {
                const Rgb own = mix(rgb(v.px[n]), {235.0f, 245.0f, 255.0f}, hot);
                c.block(x0 + int(n) % v.w * k, y0 + int(n) / v.w * k, k, clip(own.r) << 16 | clip(own.g) << 8 | clip(own.b));
            }
    }
    draw_explosions(c, motion, t, s);
}

bool DefenderFx::spill(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out, SpillBox& box, const DefenderWarp* warp) const {
    const bool waving = warp && warp->waving(), here = active() && !(warp && warp->away(t));
    if (!here && !waving) {
        box = {};
        return false;
    }
    return draw_spilt(kW * k, kH * k, k, out, box, [&](SpillCanvas& c) {
        if (here) draw_explosions(c, motion, t, float(k));
        if (waving) warp->draw_past_edge(c, motion, t, k);
    });
}

void DefenderFx::draw_explosions(SpillCanvas& c, const DefenderMotion& motion, double t, float s) const {
    const float edge = float(motion.view(t) / 32.0) + float(Defender::kLeft);
    const auto across = [&](float x) { return std::remainder(x - edge - float(kW) / 2.0f, kWorld) + float(kW) / 2.0f; };
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born) + 1.0f;
        if (age < 0.0f) continue;
        const float x = across(b.x) * s, y = b.y * s, size = std::sqrt(b.scale);
        const Rgb own = rgb(b.colour);
        const float flash = 1.0f - age / (kFlashFrames * b.scale);
        if (flash > 0.0f) {
            const float r = (6.0f + 5.0f * (1.0f - flash)) * size * s;
            c.light(x, y, r * 3.2f, own.r, own.g, own.b, 0.55f * flash);
            ball(c, x, y, r * (0.5f + 0.5f * flash), mix(own, {255.0f, 252.0f, 235.0f}, flash), flash);
        }
        if (b.fire && age < kFireFrames) {
            const float left = std::min(1.0f, 1.6f * (1.0f - age / kFireFrames));
            for (int i = 0; i < 9; ++i) { // flames round it
                const float a = kTurn * float(i) / 9.0f + 0.17f * age, r = (6.0f + 0.35f * age + 2.0f * std::sin(0.9f * age + 2.4f * float(i))) * s;
                ball(c, x + std::cos(a) * r, y + std::sin(a) * r, 7.5f * s, {255.0f, 120.0f + 60.0f * std::sin(0.7f * age + float(i)), 30.0f}, 0.85f * left);
            }
            ball(c, x, y, (11.0f + std::sin(1.3f * age)) * s, {255.0f, 205.0f, 80.0f}, left);
            ball(c, x, y, 6.0f * s, {255.0f, 250.0f, 225.0f}, left);
        }
        const float u = age / (kRingFrames * size);
        if (u < 1.0f)
            ring(c, x, y, 26.0f * size * s * (1.0f - (1.0f - u) * (1.0f - u)), (1.0f + 1.6f * (1.0f - u)) * s, mix(own, {255.0f, 245.0f, 220.0f}, 0.5f),
                 (1.0f - u) * (1.0f - u) * 0.8f);
    }
    for (const Spark& p : sparks_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life, gone = thrown(age, kSparkDrag);
        ball(c, across(p.x + p.vx * gone) * s, (p.y + p.vy * gone) * s, p.size * s * (0.35f + 0.65f * left),
             mix(rgb(p.colour), {255.0f, 250.0f, 230.0f}, left * left * 0.7f), std::min(1.0f, 1.8f * left));
    }
    // The ship's: the game's own sparks, each with the way it has just come.
    if (!explosions) return;
    const float u = float(motion.share(t));
    const Rgb hot = mix(rgb(motion.spark_colour()), {255.0f, 240.0f, 200.0f}, 0.3f);
    for (const DefenderMotion::Spark& p : motion.sparks()) {
        const float vx = p.x - p.from_x, vy = p.y - p.from_y, x = p.from_x + vx * u + 1.0f, y = p.from_y + vy * u + 1.0f;
        for (int i = 3; i >= 0; --i) ball(c, (x - 1.1f * vx * float(i)) * s, (y - 1.1f * vy * float(i)) * s, (1.5f - 0.28f * float(i)) * s, hot, i ? 0.5f - 0.11f * float(i) : 1.0f);
    }
}

} // namespace ae
