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
    for (const int n : {1, 2, 3, 4, kMaxPace}) {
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
    return std::min(wait, 4);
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
    if (frames_ > 0 && f != frame_ + 1) frames_ = 0; // not the next frame: a state, a rewind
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
    }
    list_ = list;
    frame_ = f;
    frames_ = std::min(frames_ + 1, 2);
}

DonkeyKongMotion::Place DonkeyKongMotion::place(int i, double t) const {
    const Slot& s = slots_[size_t(i)];
    const double age = std::clamp(double(frame_) - t, 0.0, 1.0);
    return {s.x.mean(age), s.y.mean(age)};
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
        frames_ = 0;
        update(dk);
    }
    small_.resize(256);
    for (int i = 0; i < DonkeyKong::kSlots; ++i) {
        const uint8_t* s = &list_[size_t(i) * 4];
        if (!s[0]) continue;
        const Place at = place(i, t);
        const int x0 = int(std::lround(at.x * f)), y0 = int(std::lround(at.y * f));
        if (x0 <= -size || x0 >= ow) continue;
        const int top = (y0 % oh + oh) % oh;
        dk.sprite_upright(s, small_.data(), kClear);
        if (level > 0) smooth(small_.data(), 16, 16, level, big_);
        for (int r = 0; r < size; ++r) {
            uint32_t* row = &out[size_t((top + r) % oh) * size_t(ow)]; // (the height goes round)
            const uint32_t* px = level > 0 ? &big_[size_t(r) * size_t(size)] : &small_[size_t(r / f) * 16];
            for (int c = std::max(0, -x0); c < size && x0 + c < ow; ++c) {
                const uint32_t v = level > 0 ? px[c] : px[c / f];
                if (v != kClear) row[x0 + c] = v;
            }
        }
    }
}

} // namespace ae
