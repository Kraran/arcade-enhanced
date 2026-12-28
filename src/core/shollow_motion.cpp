#include "core/shollow_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr int kW = SatansHollow::kScreenWidth, kH = SatansHollow::kScreenHeight, kSide = SatansHollow::kSpriteSize;
constexpr int kWrap = SatansHollow::kBeamWidth; // what leaves at the bottom comes back at the top
constexpr uint8_t kUpsideDown = 0x40, kMirrored = 0x80;

// The drawings of half a turn, head up to head down.
constexpr std::array<uint8_t, 10> kDemon = {0x20, 0x18, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x60};
constexpr std::array<uint8_t, 10> kRedDemon = {0x0F, 0xFF, 0x37, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x4F}; // one less

// Its place on the wheel, -1: not a demon's.
int heading(const std::array<uint8_t, 10>& half, uint8_t code) {
    const int all = 2 * int(half.size()) - 2;
    for (int k = 0; k < int(half.size()); ++k) {
        if (half[size_t(k)] == code) return k;
        if (half[size_t(k)] == uint8_t(code ^ kMirrored)) return (all - k) % all;
    }
    return -1;
}

} // namespace

int ShollowMotion::factor(int level) { return level <= 0 ? 2 : smooth_factor(level); }

int ShollowMotion::steps(uint8_t from, uint8_t to) {
    for (const auto& half : {kDemon, kRedDemon}) {
        const int a = heading(half, from), b = heading(half, to), all = 2 * int(half.size()) - 2;
        if (a < 0 || b < 0) continue;
        const int d = std::abs(a - b);
        return std::min(d, all - d);
    }
    return 0;
}

void ShollowMotion::reset() {
    valid_ = false;
    slots_ = {};
}

void ShollowMotion::update(const SatansHollow& s) {
    const uint64_t f = s.frame_count();
    const bool follows = valid_ && f == frame_ + 1; // else a state, a rewind
    valid_ = true;
    frame_ = f;
    for (int k = 0; k < SatansHollow::kSlots; ++k) {
        Slot& slot = slots_[size_t(k)];
        const SatansHollow::Sprite before = slot.now, now = s.sprite(k);
        const Thing was = slot.what;
        slot.now = now;
        slot.what = now.shown() ? SatansHollow::thing(now.code) : Thing::None;
        int dx = now.x - before.x, dy = now.y - before.y;
        const bool same = follows && slot.what == was && slot.what != Thing::None && std::abs(dx) <= kMaxStep && std::abs(dy) <= kMaxStep;
        slot.fresh = follows && slot.what != Thing::None && !same;
        if (!same) {
            slot.x.start(now.x);
            slot.y.start(now.y);
            slot.was = now.code;
            slot.since = f;
            slot.turn = 0.0;
        } else {
            slot.x.move(dx, true);
            slot.y.move(dy, true);
            if (now.code != before.code) {
                // It takes as long to turn as it held the drawing before.
                const int apart = steps(before.code, now.code);
                const double held = double(std::clamp<uint64_t>(f - slot.since, kShortestTurn, kLongestTurn));
                slot.turn = apart > 0 && apart <= 2 ? held : 0.0;
                turns_ += slot.turn > 0.0;
                slot.was = before.code;
                slot.since = f;
            }
        }
        slot.x.pace = slot.y.pace = kPace;
    }
}

ShollowMotion::Place ShollowMotion::place(const Slot& s, double t) const {
    if (!glide) return {double(s.now.x), double(s.now.y)};
    const double age = std::clamp(double(frame_) - t, 0.0, 1.0);
    return {s.x.mean(age), s.y.mean(age)};
}

const std::vector<uint8_t>& ShollowMotion::drawing(const SatansHollow& s, uint8_t code, int level, int k) {
    auto [it, made] = drawings_.try_emplace(k << 16 | level << 8 | code);
    std::vector<uint8_t>& big = it->second;
    if (!made) return big;
    const int side = kSide * k;
    big.resize(size_t(side) * size_t(side));
    if (level > 0) { // a clear border, for what goes round its edges
        constexpr int kEdge = kSide + 4;
        std::vector<uint32_t> small(size_t(kEdge * kEdge), 0), smooth_one;
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) small[size_t((y + 2) * kEdge + x + 2)] = s.sprite_dot(code, x, y);
        smooth(small.data(), kEdge, kEdge, level, smooth_one);
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) big[size_t(y * side + x)] = uint8_t(smooth_one[size_t((y + 2 * k) * kEdge * k + x + 2 * k)]);
    } else {
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) big[size_t(y * side + x)] = s.sprite_dot(code, x / k, y / k);
    }
    return big;
}

// As the board does: a sprite's dots are put together with those already
// there, over the sixteen colours of the tile behind.
void ShollowMotion::lay(const std::vector<uint8_t>& dots, int side, int left, int top, int w, int h, std::vector<uint32_t>& out) {
    const int wrap = kWrap * (h / kH);
    const int x0 = std::max(0, -left), x1 = std::min(side, w - left);
    for (int y = 0; y < side; ++y) {
        const int line = ((top + y) % wrap + wrap) % wrap;
        const uint8_t* from = &dots[size_t(y) * size_t(side)];
        uint8_t* banks = &fine_banks_[size_t(line) * size_t(w)];
        uint32_t* to = &out[size_t(line) * size_t(w)];
        for (int x = x0; x < x1; ++x) {
            if (!from[x]) continue;
            const uint8_t v = banks[left + x] |= from[x];
            if (v & 7) to[left + x] = palette_[v & 63];
        }
    }
}

void ShollowMotion::compose(const SatansHollow& s, double t, int level, std::vector<uint32_t>& out, ShollowScene* scene) {
    const int k = scene ? ShollowScene::factor(level) : factor(level), w = kW * k, h = kH * k;
    if (s.turned_over() || !valid_ || frame_ != s.frame_count()) { // the picture as it is
        small_.resize(size_t(kW) * kH);
        s.render_rgb(small_.data());
        const bool painted = scene && scene->paint(s, t, k, level, out);
        if (painted) s.background(colours_, banks_); // only what is over the landscape
        const auto palette = s.palette();
        out.resize(size_t(w) * size_t(h));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t from = size_t(y / k) * kW + size_t(x / k);
                if (!painted || small_[from] != palette[colours_[from]]) out[size_t(y) * size_t(w) + size_t(x)] = small_[from];
            }
        return;
    }
    const bool painted = scene && scene->paint(s, t, k, level, out);
    if (back_frame_ != frame_ || back_level_ != level || back_k_ != k || back_painted_ != painted) {
        const bool resized = back_level_ != level || back_k_ != k;
        s.background(colours_, banks_);
        const auto palette = s.palette();
        if (resized || palette != palette_) seen_colours_.clear();
        palette_ = palette; // the sprites' too, whatever is behind them
        if (!painted && colours_ != seen_colours_) {
            small_.resize(colours_.size());
            for (size_t i = 0; i < colours_.size(); ++i) small_[i] = palette[colours_[i]];
            if (level > 0) {
                smooth(small_.data(), kW, kH, level, back_);
            } else {
                back_.resize(size_t(w) * size_t(h));
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) back_[size_t(y) * size_t(w) + size_t(x)] = small_[size_t(y / k) * kW + size_t(x / k)];
            }
            seen_colours_ = colours_;
        }
        if (resized || banks_ != seen_banks_) {
            back_banks_.resize(size_t(w) * size_t(h));
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) back_banks_[size_t(y) * size_t(w) + size_t(x)] = banks_[size_t(y / k) * kW + size_t(x / k)];
            seen_banks_ = banks_;
        }
        back_frame_ = frame_;
        back_level_ = level;
        back_k_ = k;
        back_painted_ = painted;
    }
    if (!painted) out = back_;
    fine_banks_ = back_banks_;
    for (const Slot& slot : slots_) {
        if (slot.what == Thing::None || (hide_blasts && slot.what == Thing::Blast)) continue;
        const Place at = place(slot, t);
        const int left = int(std::lround(at.x * k)), top = int(std::lround(at.y * k));
        const double u = slot.turn > 0.0 ? (t - double(slot.since) + 1.0) / slot.turn : 1.0;
        if (level > 0 || !poses || u >= 1.0) {
            lay(drawing(s, slot.now.code, level, k), kSide * k, left, top, w, h, out);
            continue;
        }
        const int name = slot.was << 8 | slot.now.code;
        auto it = ways_.find(name);
        if (it == ways_.end()) {
            Turn made;
            for (auto [picture, code] : {std::pair{&made.from, slot.was}, std::pair{&made.to, slot.now.code}}) {
                picture->w = picture->h = kSide;
                picture->px.resize(size_t(kSide * kSide));
                for (int y = 0; y < kSide; ++y)
                    for (int x = 0; x < kSide; ++x) picture->at(x, y) = s.sprite_dot(code, x, y);
            }
            made.ways = match_poses(made.from, made.to, 0, 2, 1.0);
            it = ways_.emplace(name, std::move(made)).first;
        }
        const Turn& turn = it->second;
        blend_poses(turn.from, turn.to, turn.ways, std::max(u, 0.0), 0, k, between_, 0.0);
        dots_.resize(between_.size());
        std::transform(between_.begin(), between_.end(), dots_.begin(), [](uint32_t dot) { return uint8_t(dot); });
        lay(dots_, kSide * k, left, top, w, h, out);
    }
}

} // namespace ae
