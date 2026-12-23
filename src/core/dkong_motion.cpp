#include "core/dkong_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

int DonkeyKongMotion::factor(int level) { return level > 0 ? smooth_factor(level) : kFactor; }

void DonkeyKongMotion::Axis::start(int v) {
    at.fill(v);
    pace = 1.0;
}

// A jump cut (glide false) moves the whole past with it: what is left of the
// earlier glide goes on, as for the other sprites of the same character.
void DonkeyKongMotion::Axis::move(int d, bool glide) {
    const int next = at[0] + d;
    if (!glide)
        for (int& v : at) v += d;
    std::copy_backward(at.begin(), at.end() - 1, at.end());
    at[0] = next;
    if (const int aim = target()) pace += std::clamp(double(aim) - pace, -kPaceChange, kPaceChange);
}

int DonkeyKongMotion::Axis::target() const {
    auto step = [&](int k) { return at[size_t(k)] - at[size_t(k + 1)]; };
    // The same steps again and again: how many frames before they repeat?
    for (const int n : {1, 2, 3, 4, 5, kMaxPace}) {
        const int checked = std::max(n, 4);
        bool same = true, moves = false;
        for (int k = 0; k < checked && same; ++k) {
            same = step(k) == step(k + n);
            moves = moves || step(k) != 0;
        }
        if (same && moves) return n;
        if (same) return 0; // still
    }
    // Uneven steps (a jump, a start): the longest wait between two of them.
    int last = -1, wait = 0;
    for (int k = 0; k < kMaxPace; ++k) {
        if (step(k) == 0) continue;
        if (last >= 0) wait = std::max(wait, k - last);
        last = k;
    }
    return std::min(wait, 5);
}

// The mean of the places from `age` frames ago to `pace` frames before that.
double DonkeyKongMotion::Axis::mean(double age) const {
    const double end = age + pace;
    double sum = 0.0;
    for (int k = int(age); k < end && k < kPast; ++k) {
        const double part = std::min(end, k + 1.0) - std::max(age, double(k));
        sum += part * (at[size_t(k)] - at[0]);
    }
    return at[0] + sum / pace;
}

void DonkeyKongMotion::update(const DonkeyKong& dk) {
    const uint64_t f = dk.frame_count();
    if (frames_ > 0 && f != frame_ + 1) reset(); // not the next frame: a state, a rewind
    const DonkeyKong::SpriteList list = dk.sprite_list();
    for (int i = 0; i < DonkeyKong::kSlots; ++i) {
        const uint8_t* now = &list[size_t(i) * 4];
        const uint8_t* before = &list_[size_t(i) * 4];
        Slot& s = slots_[size_t(i)];
        const int dx = now[0] - before[0], dy = int(int8_t(uint8_t(now[3] - before[3])));
        const int far = std::max(std::abs(dx), std::abs(dy));
        if (frames_ == 0 || !before[0] || !now[0] || far > kMaxStep) {
            s.x.start(DonkeyKong::sprite_x(now));
            s.y.start(DonkeyKong::sprite_y(now));
            continue;
        }
        const bool pose = ((now[1] ^ before[1]) & 0x7F) != 0 && far > kMaxPose;
        s.x.move(dx, !pose);
        s.y.move(dy, !pose);
        // In from the right, a pie starts where the count goes round, left of the picture.
        const int round = DonkeyKong::sprite_x(now) - s.x.at[0];
        if (std::abs(round) == 256)
            for (int& v : s.x.at) v += round;
    }
    mario_.update(dk, list);
    kong_.update(dk, list, list_);
    things_.update(dk, list);
    belts_.update(dk);
    list_ = list;
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
}

DonkeyKongMotion::Place DonkeyKongMotion::place(int i, double t) const {
    if (!glide) {
        const uint8_t* now = &list_[size_t(i) * 4];
        return {double(DonkeyKong::sprite_x(now)), double(DonkeyKong::sprite_y(now))};
    }
    const Slot& s = slots_[size_t(i)];
    const double age = std::clamp(double(frame_) - t, 0.0, 1.0);
    return {s.x.mean(age), s.y.mean(age)};
}

bool DonkeyKongMotion::rolling(const DonkeyKong& dk, const uint8_t* s, Place at, int k, std::vector<uint32_t>& out) {
    // The lit part of the pictures: 12 x 10 seen from the end, 10 high from the side.
    constexpr double kMiddle = 8.0, kAcross = 6.0, kDown = 5.0;
    const int code = s[1] & 0x7F;
    const bool end = code == 0x15 || code == 0x19;
    const bool side = code == 0x16 || code == 0x17 || code == 0x1A || code == 0x1B;
    if (!end && !side) return false;
    const uint8_t base[4] = {s[0], uint8_t(end ? code : code >= 0x1A ? 0x1A : 0x16), uint8_t(s[2] & 0x0F), s[3]};
    std::array<uint32_t, 256> px;
    dk.sprite_upright(base, px.data(), kClear);
    const int size = 16 * k;
    out.resize(size_t(size) * size_t(size));
    const double turn = end ? at.x / ((kAcross + kDown) / 2.0) : at.y / kDown;
    const double c = std::cos(turn), n = std::sin(turn);
    const uint32_t rim = px[3 * 16 + 8], fill = px[11 * 16 + 8]; // from the end
    const uint32_t dark = px[8 * 16 + 8], light = px[5 * 16 + 8];
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            uint32_t v = px[size_t(y / k) * 16 + size_t(x / k)];
            const double dx = ((x + 0.5) / k - kMiddle) / kAcross, dy = ((y + 0.5) / k - kMiddle) / kDown;
            if (end && v != kClear && v != rim) {
                // The outline stays; what is inside turns (clockwise to the right).
                const int sx = int(std::floor(kMiddle + (dx * c + dy * n) * kAcross));
                const int sy = int(std::floor(kMiddle + (dy * c - dx * n) * kDown));
                const uint32_t w = sx >= 0 && sx < 16 && sy >= 0 && sy < 16 ? px[size_t(sy * 16 + sx)] : kClear;
                v = w == kClear || w == rim ? fill : w;
            } else if (side && x >= 2 * k && x < 14 * k && (v == dark || v == light)) {
                // Planks an eighth of a turn wide, by turns dark and light, coming down.
                const double angle = std::asin(std::clamp(dy, -1.0, 1.0)) - turn;
                v = std::cos(4.0 * angle) > 0.0 ? dark : light;
            }
            out[size_t(y) * size_t(size) + size_t(x)] = v;
        }
    return true;
}

void DonkeyKongMotion::compose(DonkeyKong& dk, double t, int level, std::vector<uint32_t>& out) {
    constexpr int kW = DonkeyKong::kScreenWidth, kH = DonkeyKong::kScreenHeight;
    const int f = factor(level), ow = kW * f, oh = kH * f, size = 16 * f;
    if (back_frame_ != dk.frame_count() || back_level_ != level || back_language_ != dk.text_language()) {
        tiles_.resize(size_t(kW) * kH);
        dk.render_tiles(tiles_.data());
        if (level > 0) {
            smooth(tiles_.data(), kW, kH, level, back_);
        } else {
            back_.resize(size_t(ow) * size_t(oh));
            for (int y = 0; y < kH; ++y) {
                uint32_t* row = &back_[size_t(y * f) * size_t(ow)];
                for (int x = 0; x < kW; ++x) std::fill_n(row + x * f, f, tiles_[size_t(y) * kW + size_t(x)]);
                for (int k = 1; k < f; ++k) std::copy_n(row, ow, row + k * ow);
            }
        }
        back_frame_ = dk.frame_count();
        back_level_ = level;
        back_language_ = dk.text_language();
    }
    out = back_;
    if (frames_ == 0 || frame_ != dk.frame_count()) { // never seen, a state just loaded: the game's own places
        reset();
        update(dk);
    }
    const bool drawn = poses && level == 0;
    if (drawn) belts_.draw(dk, t, f, out);
    small_.resize(256);
    bool kong_drawn = false;
    for (int i = 0; i < DonkeyKong::kSlots; ++i) {
        const uint8_t* s = &list_[size_t(i) * 4];
        if (!s[0] || (hide_impact && i == DonkeyKong::kImpactSlot && DonkeyKong::impact(s)) ||
            (hide_heart && i == DonkeyKong::kHeartSlot && DonkeyKong::heart(s)))
            continue;
        if (drawn && mario_.holds(i)) {
            const Place him = place(DonkeyKongMario::kSlot, t);
            mario_.draw_hammer(dk, list_, him.x, him.y, t, f, out);
            continue;
        }
        if (drawn && kong_.part(i)) { // whole, with the first of his sprites
            const Place body = place(DonkeyKongKong::kBody, t);
            if (!kong_drawn) kong_.draw(body.x, body.y, t, f, out);
            kong_drawn = true;
            continue;
        }
        Place at = place(i, t);
        if (drawn) kong_.carry(i, t, at.x, at.y, s);
        if (drawn && i == DonkeyKongMario::kSlot && mario_.draw(dk, at.x, at.y, t, f, out)) continue;
        const int x0 = int(std::lround(at.x * f)), y0 = int(std::lround(at.y * f));
        if (x0 <= -size || x0 >= ow) continue;
        const int top = (y0 % oh + oh) % oh;
        const bool fine = (roll && rolling(dk, s, at, f, big_)) ||
                          (drawn && (things_.draw(dk, i, s, t, f, big_) || belts_.draw_wheel(dk, i, s, t, f, big_)));
        if (!fine) {
            dk.sprite_upright(s, small_.data(), kClear);
            if (level > 0) smooth(small_.data(), 16, 16, level, big_);
        }
        for (int r = 0; r < size; ++r) {
            uint32_t* row = &out[size_t((top + r) % oh) * size_t(ow)]; // (the height goes round)
            const uint32_t* px = fine || level > 0 ? &big_[size_t(r) * size_t(size)] : &small_[size_t(r / f) * 16];
            for (int c = std::max(0, -x0); c < size && x0 + c < ow; ++c) {
                const uint32_t v = fine || level > 0 ? px[c] : px[c / f];
                if (v != kClear) row[x0 + c] = v;
            }
        }
    }
}

} // namespace ae
