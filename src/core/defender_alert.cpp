#include "core/defender_alert.h"

#include "core/blast_paint.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr int kW = Defender::kScreenWidth;
constexpr float kFade = 1.0f / 8.0f;      // a frame
constexpr float kLanderWidth = 10.0f;
constexpr float kFar = 1024.0f - 96.0f;   // nearly as far either way: the arrow stays where it is
constexpr float kHighest = 48.0f, kLowest = 224.0f; // the arrows' middles: under the scanner, above the edge
constexpr uint16_t kHuman = 0xF901;       // its picture
constexpr float kTop = 50.0f - float(Defender::kTop), kGround = 225.0f - float(Defender::kTop);

float ahead(uint16_t across, double view) { // its place in the picture, the shorter way round
    const double middle = double(kW) / 2.0 + Defender::kLeft;
    return float(std::remainder(double(across) / 32.0 - view / 32.0 - middle, 2048.0) + middle - Defender::kLeft);
}

} // namespace

float DefenderAlert::Alarm::haste() const { return std::clamp((kGround - y) / (kGround - kTop), 0.0f, 1.0f); }

void DefenderAlert::reset() {
    alarms_.clear();
    valid_ = false;
}

void DefenderAlert::update(const Defender& d) {
    const uint64_t f = d.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    valid_ = true;
    frame_ = f;
    for (Alarm& a : alarms_) a.on = false;
    for (const Defender::Abduction& now : d.abductions()) {
        auto a = std::find_if(alarms_.begin(), alarms_.end(), [&](const Alarm& b) { return b.lander == now.lander; });
        const float y = float(now.down) / 256.0f - float(Defender::kTop);
        if (a == alarms_.end()) {
            Alarm fresh;
            fresh.lander = now.lander;
            fresh.across = now.across;
            fresh.y = y;
            a = alarms_.insert(a, fresh);
        }
        a->on = true;
        a->across_before = a->across;
        a->y_before = a->y;
        a->across = now.across;
        a->y = y;
    }
    if (!alarms_.empty() && human_.empty()) {
        Defender::Picture p = d.picture(kHuman);
        human_w_ = p.w;
        human_h_ = p.h;
        human_ = std::move(p.v);
    }
    shades_.resize(16);
    for (size_t k = 0; k < shades_.size(); ++k) shades_[k] = d.shade(uint8_t(k));

    const double view = d.view(d.turn());
    for (Alarm& a : alarms_) {
        a.beat += a.pace;
        a.pace = 1.0f / (44.0f - 30.0f * a.haste());
        const float x = ahead(a.across, view);
        int want = 0;
        if (a.on && (x <= -kLanderWidth || x >= float(kW))) {
            want = x < 0.0f ? -1 : 1;
            if (a.side && std::abs(x - float(kW) / 2.0f) > kFar) want = a.side;
        }
        a.arrow_before = a.arrow;
        if (a.arrow <= 0.0f) a.side = want;
        const bool there = want && want == a.side;
        a.arrow = std::clamp(a.arrow + (there ? kFade : -kFade), 0.0f, 1.0f);
        a.ring_before = a.ring;
        a.ring = std::clamp(a.ring + (a.on ? kFade : -kFade), 0.0f, 1.0f);
    }
    std::erase_if(alarms_, [](const Alarm& a) { return !a.on && a.ring <= 0.0f && a.ring_before <= 0.0f && a.arrow <= 0.0f && a.arrow_before <= 0.0f; });
}

std::vector<float> DefenderAlert::arrow_places(double t) const {
    const float u = float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0));
    std::vector<float> places(alarms_.size());
    for (size_t k = 0; k < places.size(); ++k)
        places[k] = std::clamp(alarms_[k].y_before + (alarms_[k].y - alarms_[k].y_before) * u + 4.0f, kHighest, kLowest);
    // From the lowest up, each makes room for itself above the one before;
    // then down again, should they have gone too high.
    for (const int side : {-1, 1}) {
        std::vector<size_t> order;
        for (size_t k = 0; k < places.size(); ++k)
            if (alarms_[k].side == side) order.push_back(k);
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return places[a] > places[b]; });
        constexpr float kApart = kArrowHeight + 2.0f;
        for (size_t k = 1; k < order.size(); ++k) places[order[k]] = std::min(places[order[k]], places[order[k - 1]] - kApart);
        if (!order.empty()) places[order.back()] = std::max(places[order.back()], kHighest);
        for (size_t k = order.size(); k-- > 1;) places[order[k - 1]] = std::max(places[order[k - 1]], places[order[k]] + kApart);
    }
    return places;
}

void DefenderAlert::draw(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    if (alarms_.empty()) return;
    SpillCanvas c{out, kW * k, Defender::kScreenHeight * k};
    const float s = float(k), u = float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0));
    const double view = motion.view(t);
    const std::vector<float> places = arrow_places(t);
    for (size_t n = 0; n < alarms_.size(); ++n) {
        const Alarm& a = alarms_[n];
        const float beat = a.beat + a.pace * u, phase = beat - std::floor(beat);
        const float glow = (1.0f - phase) * (1.0f - phase); // bright on the beat
        const Rgb own = mix({255.0f, 190.0f, 40.0f}, {255.0f, 50.0f, 40.0f}, a.haste());

        // On the scanner: where the motion puts its dot, a ring that widens from it.
        const float ring = a.ring_before + (a.ring - a.ring_before) * u;
        if (ring > 0.0f) {
            constexpr float kSide = float(Defender::kScannerLeft - Defender::kLeft), kWide = 2.0f * Defender::kScannerColumns;
            constexpr float kRoof = float(Defender::kScannerTop + 1 - Defender::kTop), kFloor = float(Defender::kScannerBottom - Defender::kTop);
            const double across = double(a.across_before) + double(int16_t(uint16_t(a.across - a.across_before))) * double(u);
            double x = std::fmod(across - view + double(Defender::kScannerView), 65536.0);
            if (x < 0.0) x += 65536.0;
            const float cy = (a.y_before + (a.y - a.y_before) * u + float(Defender::kTop)) / 8.0f + 1.0f;
            const float r = 2.0f + 5.0f * phase, wide = 0.9f;
            for (const float turn : {-kWide, 0.0f, kWide}) { // across its two sides
                const float cx = float(x / 512.0) + 1.0f + turn;
                int x0 = int(std::floor((kSide + std::max(cx - r - wide, 0.0f)) * s)), x1 = int(std::ceil((kSide + std::min(cx + r + wide, kWide)) * s)) - 1;
                int y0 = int(std::floor(std::max(cy - r - wide, kRoof) * s)), y1 = int(std::ceil(std::min(cy + r + wide, kFloor) * s)) - 1;
                if (climb && cx > 1.0f && cx < kWide - 1.0f)
                    for (int y = int((kRoof + 0.5f) * s); y < int((cy - 3.5f) * s); ++y)
                        if (std::fmod(float(y) / s, 1.75f) < 0.8f)
                            for (int i = 0; i < std::max(1, k / 2); ++i) cover(c, int((kSide + cx) * s) - k / 4 + i, y, own, 0.8f * ring);
                if (!c.cut(x0, y0, x1, y1)) continue;
                for (int y = y0; y <= y1; ++y)
                    for (int i = x0; i <= x1; ++i) {
                        const float away = std::hypot((float(i) + 0.5f) / s - kSide - cx, (float(y) + 0.5f) / s - cy);
                        const float line = std::max(0.0f, 1.0f - std::abs(away - r) / wide) * (1.0f - 0.75f * phase);
                        const float heart = std::clamp(2.4f - away, 0.0f, 1.0f) * glow;
                        if (const float v = std::max(line, heart) * ring; v > 0.0f) cover(c, i, y, mix(own, {255.0f, 255.0f, 255.0f}, heart * 0.6f), v);
                    }
            }
        }

        const float arrow = a.arrow_before + (a.arrow - a.arrow_before) * u;
        if (arrow <= 0.0f || !a.side) continue;
        // The arrow: a triangle, its point 3 pixels from the edge, pushed to
        // it on the beat; then the human it is about.
        constexpr float kLong = 9.0f, kHalf = kArrowHeight / 2.0f, kRim = 1.0f;
        const float y = places[n], push = 2.0f * glow, tip = 2.0f + (1.0f - arrow) * 6.0f + 2.0f - push;
        const auto away = [&](float x) { return a.side < 0 ? x : float(kW) - x; }; // from the edge
        c.light(away(tip + 6.0f) * s, y * s, 17.0f * s, own.r, own.g, own.b, (0.25f + 0.45f * glow) * arrow);
        const float from = away(tip - 3.0f), to = away(tip + kLong + 3.0f);
        int x0 = int(std::min(from, to) * s), x1 = int(std::max(from, to) * s), y0 = int((y - kHalf - 3.0f) * s), y1 = int((y + kHalf + 3.0f) * s);
        if (c.cut(x0, y0, x1, y1)) {
            const float slant = std::hypot(kHalf, kLong);
            const Rgb fill = mix(own, {255.0f, 245.0f, 225.0f}, 0.55f * glow);
            for (int j = y0; j <= y1; ++j)
                for (int i = x0; i <= x1; ++i) {
                    const float px = away((float(i) + 0.5f) / s) - tip, py = std::abs((float(j) + 0.5f) / s - y);
                    // How far out of it, from its two slants and its back.
                    const float gone = std::max((py * kLong - px * kHalf) / slant, px - kLong);
                    const float in = std::clamp(0.5f - gone * s, 0.0f, 1.0f), rim = std::clamp(0.5f - (gone - kRim) * s, 0.0f, 1.0f);
                    if (rim > 0.0f) cover(c, i, j, mix({12.0f, 4.0f, 6.0f}, fill, in), rim * arrow);
                }
        }
        const float left = a.side < 0 ? tip + kLong + 3.0f : float(kW) - tip - kLong - 3.0f - float(human_w_);
        const int hx = int(std::lround(left * s)), hy = int(std::lround((y - float(human_h_) / 2.0f) * s));
        for (int j = 0; j < human_h_ * k; ++j)
            for (int i = 0; i < human_w_ * k; ++i) {
                const uint8_t v = human_[size_t(j / k * human_w_ + i / k)];
                int px = hx + i, py = hy + j, ex = px, ey = py;
                if (v && c.cut(px, py, ex, ey)) cover(c, px, py, rgb(shades_[v & 15]), arrow);
            }
    }
}

} // namespace ae
