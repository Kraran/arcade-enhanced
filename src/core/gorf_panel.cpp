#include "core/gorf_panel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

constexpr GorfPanel::Kind Key = GorfPanel::Key, Bar = GorfPanel::Bar, Led = GorfPanel::Led, Gauge = GorfPanel::Gauge, Ship = GorfPanel::Ship;
constexpr GorfPanel::Colour Red = GorfPanel::Red, Yellow = GorfPanel::Yellow, Blue = GorfPanel::Blue, White = GorfPanel::White, Grey = GorfPanel::Grey;
constexpr GorfPanel::Piece kPieces[] = {
#include "core/gorf_panel_pieces.h"
};

constexpr double kTurn = 2.0 * std::numbers::pi;
constexpr double kNever = -1.0e6;
constexpr float kW = float(Gorf::kScreenWidth), kH = float(Gorf::kScreenHeight);
constexpr float kAlarmFrames = 130.0f, kHitFrames = 45.0f, kBlownFrames = 420.0f, kBeamFrames = 14.0f;
constexpr float kWaveSpeed = 48.0f, kWaveWide = 620.0f, kWaveEvery = 45.0f;

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }

uint32_t mixed(uint32_t a, uint32_t b) {
    uint32_t v = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    v = (v ^ v >> 15) * 0xC2B2AE35u;
    return v ^ v >> 13;
}
float chance(uint32_t a, uint32_t b) { return float(mixed(a, b) >> 8) / float(1 << 24); }

GorfPanel::Rgb light(uint32_t c, float much) {
    return {float(c >> 16 & 255) / 255.0f * much, float(c >> 8 & 255) / 255.0f * much, float(c & 255) / 255.0f * much};
}

// Up then down again over a slot, u 0 to 1 across it.
float swell(float u, float edge) { return std::clamp(std::min(u, 1.0f - u) / edge, 0.0f, 1.0f); }

} // namespace

std::span<const GorfPanel::Piece> GorfPanel::pieces() { return kPieces; }

GorfPanel::GorfPanel() : meters_(std::size(kPieces)) {
    // The list goes by kind, then x, then y: a column follows itself.
    const auto small = [](const Piece& p) { return p.kind == Bar && p.w < 80; };
    for (size_t i = 0; i < std::size(kPieces);) {
        size_t end = i + 1;
        if (small(kPieces[i])) {
            while (end < std::size(kPieces) && small(kPieces[end]) && std::abs(kPieces[end].x - kPieces[i].x) < 12 &&
                   kPieces[end].y > kPieces[end - 1].y && kPieces[end].y - kPieces[end - 1].y < 80)
                ++end;
            if (end - i >= 4)
                for (size_t n = i; n < end; ++n) meters_[n] = {float(end - 1 - n) / float(end - i), uint32_t(i)};
        }
        i = end;
    }
    reset();
}

void GorfPanel::reset() {
    beams_.clear();
    hits_.fill(kNever);
    alarm_ = dead_ = wave_ = blown_ = kNever;
    waves_ = 1;
    warp_light_.fill(0.0f);
    field_ = field_before_ = warp_ = warp_before_ = 0.0f;
    valid_ = false;
}

void GorfPanel::update(const Gorf& g, const GorfMotion& motion) {
    const uint64_t f = g.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    valid_ = true;
    frame_ = f;
    const double now = double(f);

    const GorfEvents& e = g.events();
    if (e.hit) hits_[hit_count_++ % hits_.size()] = now;
    if (e.death) alarm_ = now;
    if (e.death && e.last_life) dead_ = now;
    if (e.mission_won || e.extra_life) {
        wave_ = now;
        waves_ = e.flagship ? 3 : 1;
    }
    if (e.blown) blown_ = now;

    // The lasers, by the pixels they gain; the warp, by how many rays go.
    std::erase_if(beams_, [&](const Beam& b) { return now - b.seen > double(kBeamFrames); });
    int rays = 0;
    float x = 0.0f, y = 0.0f;
    for (const GorfMotion::Sweep& s : motion.sweeps()) {
        if (!s.to) continue;
        const Gorf::Dot& d = s.dot;
        if (d.kind == Gorf::Dot::Ray) {
            ++rays;
            x += float(d.x);
            y += float(d.y);
            const Rgb c = light(g.shade(std::clamp(d.x, 0, int(kW) - 1), std::clamp(d.y, 0, int(kH) - 1), s.to), 1.0f);
            for (size_t k = 0; k < 3; ++k) warp_light_[k] += (c[k] - warp_light_[k]) * 0.01f;
        } else if (d.kind == Gorf::Dot::Laser) {
            const auto same = std::find_if(beams_.begin(), beams_.end(), [&](const Beam& b) { return std::abs(b.x - float(d.x)) < 5.0f; });
            if (same != beams_.end()) *same = {same->x, float(d.y), same->light, now};
            else beams_.push_back({float(d.x), float(d.y), light(g.shade(std::clamp(d.x, 0, int(kW) - 1), std::clamp(d.y, 0, int(kH) - 1), s.to), 1.0f), now});
        }
    }
    warp_before_ = warp_;
    warp_ += (std::min(1.0f, float(rays) / 24.0f) - warp_) * 0.08f;
    if (rays) {
        warp_x_ += (x / float(rays) - warp_x_) * 0.05f;
        warp_y_ += (y / float(rays) - warp_y_) * 0.05f;
    }
    // The force field opens for each shot: the light follows slowly.
    std::array<int, Gorf::kFieldWidth> tops;
    int left = 0, there = 0;
    if (g.force_field(tops, left)) there = int(std::count_if(tops.begin(), tops.end(), [](int top) { return top >= 0; }));
    field_before_ = field_;
    field_ += (float(there) / float(Gorf::kFieldWidth) - field_) * 0.07f;
}

std::vector<BezelLamp> GorfPanel::lamps(const Gorf& g, const GorfMotion& motion, const GorfFx& fx, double t) const {
    std::vector<BezelLamp> out;
    const float u = float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0));

    // The background, along the four sides: the first mission's sky. The
    // darkest of three neighbours is it, not a star.
    constexpr int kAlong = 4, kSamples = 8;
    const auto glow = [&](float x0, float y0, float x1, float y1) {
        Rgb sum{};
        for (int i = 0; i < kSamples; ++i) {
            const float v = (float(i) + 0.5f) / float(kSamples);
            const int x = int(x0 + (x1 - x0) * v), y = int(y0 + (y1 - y0) * v);
            Rgb least{1.0f, 1.0f, 1.0f};
            for (int n = 0; n < 3; ++n) {
                const Rgb c = light(g.shade(x + n, y, 0), 1.0f);
                for (size_t k = 0; k < 3; ++k) least[k] = std::min(least[k], c[k]);
            }
            for (size_t k = 0; k < 3; ++k) sum[k] += least[k] / float(kSamples);
        }
        if (std::max({sum[0], sum[1], sum[2]}) < 0.02f) return;
        for (float& c : sum) c *= 1.1f;
        out.push_back({(x0 + x1) / 2.0f, (y0 + y1) / 2.0f, sum, 66.0f, true});
    };
    for (int i = 0; i < kAlong; ++i) {
        const float from = 20.0f + 312.0f * float(i) / float(kAlong), to = from + 312.0f / float(kAlong);
        glow(24.0f, from, 24.0f, to);
        glow(212.0f, from, 212.0f, to);
    }
    glow(40.0f, 20.0f, 200.0f, 20.0f);
    glow(40.0f, 330.0f, 200.0f, 330.0f);

    if (const float much = field_before_ + (field_ - field_before_) * u; much > 0.02f) {
        std::array<int, Gorf::kFieldWidth> tops;
        int left = 0, most = 0;
        uint32_t colour = 0;
        float y = 120.0f;
        if (g.force_field(tops, left))
            for (int i = 0; i < Gorf::kFieldWidth; i += 8)
                if (tops[size_t(i)] >= 0) {
                    const uint32_t c = g.shade(left + i, tops[size_t(i)], 3);
                    const int bright = int(c >> 16 & 255) + int(c >> 8 & 255) + int(c & 255);
                    if (bright > most) most = bright, colour = c, y = float(tops[size_t(i)]);
                }
        // It sparkles: its colour at an even strength.
        if (most) {
            const Rgb own = light(colour, 1.0f);
            const float even = 0.85f * much / std::max({own[0], own[1], own[2]});
            for (const float x : {30.0f, 210.0f}) out.push_back({x, y, light(colour, even), 50.0f, true});
        }
    }
    if (const float much = warp_before_ + (warp_ - warp_before_) * u; much > 0.02f) {
        // Its rays' colour at an even strength, and it beats.
        const float beats = 1.05f + 0.30f * wave(t, 71.0, 0.0) + 0.12f * wave(t, 29.0, 0.3), most = std::max({warp_light_[0], warp_light_[1], warp_light_[2], 0.05f});
        Rgb own = warp_light_;
        for (float& c : own) c = (0.10f + 0.90f * c / most) * much * beats;
        out.push_back({warp_x_, warp_y_, own, 120.0f, false});
    }
    for (const Beam& b : beams_) {
        const float left = 1.0f - float(t - b.seen) / kBeamFrames;
        if (left <= 0.0f || left > 1.5f) continue;
        Rgb own = b.light;
        for (float& c : own) c = (0.15f + 0.85f * c) * 2.6f * std::min(1.0f, left);
        out.push_back({b.x, b.y, own, 88.0f, true});
    }
    for (const GorfMotion::Thing& th : motion.things()) {
        if (th.kind != Gorf::Picture::FlagshipShot && th.kind != Gorf::Picture::WarpShot) continue;
        const GorfMotion::Place p = motion.place(th, t);
        out.push_back({float(p.x), float(p.y), {0.75f, 0.45f, 0.30f}, 45.0f, true});
    }
    // What blows up, the nearer an edge the more.
    for (const GorfFx::Shine& s : fx.shines(t)) {
        const float much = light_near_edge(s.x, s.y, kW, kH, 24.0f, 104.0f * s.size);
        if (much <= 0.0f) continue;
        Rgb own = s.light;
        for (float& c : own) c *= 5.2f * much * std::sqrt(s.size);
        out.push_back({s.x, s.y, own, 105.0f * s.size, true});
    }
    // The alarm: a red light over the whole dashboard, that beats.
    if (const float age = float(t - alarm_) + 1.0f; age >= 0.0f && age < kAlarmFrames) {
        const float beat = 0.5f + 0.5f * wave(double(age), 26.0, -0.25), much = 0.55f * beat * std::min(1.0f, (kAlarmFrames - age) / 30.0f);
        for (const float x : {-60.0f, kW + 60.0f}) out.push_back({x, kH / 2.0f, {much, 0.05f * much, 0.03f * much}, 190.0f, false});
    }
    return out;
}

float GorfPanel::power(double t) const {
    const float age = float(t - dead_) + 1.0f;
    if (age < 0.0f || age > 420.0f) return 1.0f;
    if (age < 130.0f) return 1.0f - 0.9f * std::clamp((age - 70.0f) / 60.0f, 0.0f, 1.0f);
    // Back in three goes.
    if (age < 300.0f) return 0.1f;
    const float u = (age - 300.0f) / 120.0f;
    return 0.1f + 0.9f * std::clamp(u + 0.22f * std::sin(u * 19.0f) * (1.0f - u), 0.0f, 1.0f);
}

// Its own life, whatever the game does.
float GorfPanel::idle(size_t i, double t) const {
    const Piece& p = kPieces[i];
    const uint32_t id = uint32_t(i) + 1;
    const auto now_and_then = [&](double shortest, double longest, float often, float edge) {
        const double lasts = shortest + (longest - shortest) * double(chance(id, 1)), at = t / lasts + double(chance(id, 2));
        const double slot = std::floor(at);
        return chance(id, uint32_t(int64_t(slot)) + 3) < often ? swell(float(at - slot), edge) : 0.0f;
    };
    if (meters_[i].place >= 0.0f) { // the column rises and falls
        const double ahead = double(chance(meters_[i].column, 1));
        const float level = 0.55f + 0.28f * wave(t, 173.0, ahead) + 0.17f * wave(t, 61.0, 2.0 * ahead);
        return 0.85f * std::clamp((level - meters_[i].place) * 7.0f, 0.0f, 1.0f);
    }
    switch (p.kind) {
    case Key: return 0.70f * now_and_then(100.0, 260.0, 0.13f, 0.10f);
    case Bar: return 0.12f + 0.62f * now_and_then(150.0, 340.0, 0.30f, 0.12f);
    case Led: { // they run along their row
        const uint32_t row = uint32_t(p.y / 12);
        const float way = mixed(row, 5) & 1 ? 1.0f : -1.0f;
        const double at = double(p.x) / 330.0 * double(way) + t / (70.0 + 50.0 * double(chance(row, 6)));
        const float u = float(at - std::floor(at));
        return 0.90f * std::clamp((u - 0.55f) / 0.45f, 0.0f, 1.0f);
    }
    case Gauge: return 0.24f + 0.08f * wave(t, 190.0 + 90.0 * double(chance(id, 1)), double(chance(id, 2)));
    case Ship: return 0.42f + 0.12f * wave(t, 210.0, double(chance(id, 2)));
    }
    return 0.0f;
}

GorfPanel::Rgb GorfPanel::lit(size_t i, double t) const {
    const Piece& p = kPieces[i];
    const uint32_t id = uint32_t(i) + 1;
    float v = idle(i, t) * power(t);
    Rgb tint{1.0f, 1.0f, 1.0f};

    if (p.kind == Key || p.kind == Bar)
        for (size_t n = 0; n < hits_.size(); ++n) {
            const float left = 1.0f - (float(t - hits_[n]) + 1.0f) / kHitFrames;
            if (left > 0.0f && left <= 1.0f && chance(id, uint32_t(int64_t(hits_[n]))) < 0.10f) v = std::max(v, std::sqrt(left));
        }
    if (const float age = float(t - blown_) + 1.0f; age >= 0.0f && age < kBlownFrames) {
        // The flagship goes up: everything trembles.
        const double slot = std::floor(double(age) / 24.0);
        const float some = chance(id, uint32_t(slot) + 77) < 0.45f ? swell(float(double(age) / 24.0 - slot), 0.3f) : 0.0f;
        v = std::max(v, some * std::min(1.0f, (kBlownFrames - age) / 120.0f));
    }
    if (const float age = float(t - alarm_) + 1.0f; age >= 0.0f && age < kAlarmFrames) {
        const float beat = 0.5f + 0.5f * wave(double(age), 26.0, -0.25), much = std::min(1.0f, (kAlarmFrames - age) / 30.0f);
        if (p.colour == Red) v = std::max(v, beat * much);
        else if (p.kind == Ship || p.kind == Gauge) { // their lines turn red (the picture has them light blue)
            v += ((0.25f + 0.75f * beat) - v) * much;
            tint = {1.0f + 2.0f * much, 1.0f - 0.85f * much, 1.0f - 0.88f * much};
        } else v *= 1.0f - 0.75f * much;
    }
    const float x = float(p.x) + float(p.w) / 2.0f - kWidth / 2.0f, y = float(p.y) + float(p.h) / 2.0f - kHeight / 2.0f, far = std::sqrt(x * x + y * y);
    for (int n = 0; n < waves_; ++n) {
        const float age = float(t - wave_) + 1.0f - kWaveEvery * float(n);
        if (age < 0.0f || age > 140.0f) continue;
        const float behind = age * kWaveSpeed + 700.0f - far; // how long ago it went by
        if (behind > 0.0f) v = std::max(v, std::max(0.0f, 1.0f - behind / kWaveWide));
    }
    v = std::clamp(v, 0.0f, 1.0f);
    for (float& c : tint) c = std::min(1.0f, c * v);
    return tint;
}

float GorfPanel::beam(size_t i, double t) const {
    if (kPieces[i].kind != Gauge || chance(uint32_t(i), 11) > 0.42f) return -1.0f;
    const double lasts = 170.0 + 150.0 * double(chance(uint32_t(i), 12)), at = t / lasts + double(chance(uint32_t(i), 13));
    return float((at - std::floor(at)) * kTurn);
}

} // namespace ae
