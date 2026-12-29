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
    breath_ = {};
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
    follow_breath(follows);
}

// Where the fire he breathes is.
void ShollowMotion::follow_breath(bool follows) {
    if (!follows) breath_ = {};
    Breath now;
    int top = kH, bottom = 0, left = kW, right = 0, across = 0, many = 0;
    for (const Slot& slot : slots_) {
        if (slot.what != Thing::Flame) continue;
        const int code = slot.now.code & 0x3F;
        bottom = std::max(bottom, slot.now.y + kSide);
        left = std::min(left, slot.now.x + 3);
        right = std::max(right, slot.now.x + kSide - 3);
        if (code == 0x1D) {
            top = std::min(top, slot.now.y);
            across += slot.now.x + (slot.now.code & kMirrored ? 12 : 16); // the middle of its drawing
            ++many;
        } else {
            now.ground = true;
        }
    }
    if (!many) {
        breath_ = {};
        return;
    }
    now.on = true;
    now.x = float(across) / float(many);
    now.top = float(top);
    now.left = left;
    now.right = right;
    // The game's grows a drawing at a time, this one all along.
    constexpr float kFast = 11.0f;
    now.was = breath_.on ? std::min(breath_.bottom, float(bottom)) : now.top + 8.0f;
    now.bottom = follows ? std::min(float(bottom), now.was + kFast) : float(bottom);
    if (!follows) now.was = now.bottom;
    now.ground = now.ground && now.bottom >= float(bottom);
    breath_ = now;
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

// Behind Satan and his trident: flames that lick upwards, then a dark line
// around his drawing, which stays the game's.
void ShollowMotion::halo(const SatansHollow& s, double t, int level, int k, std::vector<uint32_t>& out) {
    constexpr int kTrident = 0x11, kFar = 26; // game pixels around him
    const auto his = [](const Slot& slot) { return slot.what == Thing::Satan || (slot.what != Thing::None && (slot.now.code & 0x3F) == kTrident); };
    const int w = kW * k, h = kH * k, side = kSide * k, far = kFar * k;
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (const Slot& slot : slots_) {
        if (!his(slot)) continue;
        const Place at = place(slot, t);
        const int left = int(std::lround(at.x * k)), top = int(std::lround(at.y * k));
        x0 = std::min(x0, left - far);
        y0 = std::min(y0, top - far);
        x1 = std::max(x1, left + side + far);
        y1 = std::max(y1, top + side + far);
    }
    if (x0 >= x1 || y0 >= y1) return;
    const int bw = x1 - x0, bh = y1 - y0;
    constexpr float kNone = 1e6f;
    near_.assign(size_t(bw) * size_t(bh), kNone);
    for (const Slot& slot : slots_) {
        if (!his(slot)) continue;
        const Place at = place(slot, t);
        const int left = int(std::lround(at.x * k)) - x0, top = int(std::lround(at.y * k)) - y0;
        const std::vector<uint8_t>& dots = drawing(s, slot.now.code, level, k);
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
                if (dots[size_t(y * side + x)] & 7) near_[size_t(top + y) * size_t(bw) + size_t(left + x)] = 0.0f;
    }
    // How far the nearest of his dots is: down and right, then back. He is
    // never at the box's edge.
    const auto pass = [&](int first, int step) {
        for (int y = first; y > 0 && y < bh - 1; y += step) {
            float* line = &near_[size_t(y) * size_t(bw)];
            const float* above = &near_[size_t(y - step) * size_t(bw)];
            for (int x = step > 0 ? 1 : bw - 2; x > 0 && x < bw - 1; x += step)
                line[x] = std::min({line[x], line[x - step] + 1.0f, above[x] + 1.0f, above[x - 1] + 1.4142f, above[x + 1] + 1.4142f});
        }
    };
    pass(1, 1);
    pass(bh - 2, -1);
    const float time = float(std::fmod(t, 6283.0)), scale = 1.0f / float(k);
    static const auto waves = [] {
        std::array<float, 1024> v{};
        for (size_t i = 0; i < v.size(); ++i) v[i] = std::sin(float(i) * 6.2831853f / 1024.0f);
        return v;
    }();
    const auto wave = [&](float a) { return waves[size_t(int(a * (1024.0f / 6.2831853f) + 1048576.0f) & 1023)]; };
    for (int y = std::max(0, -y0); y < std::min(bh, h - y0); ++y) {
        const float gy = float(y) * scale;
        // Tongues that rise and bend.
        const float bend = 2.4f * wave(0.16f * gy + 0.11f * time), rise = 0.25f * wave(0.23f * gy + 0.21f * time),
                    rise2 = 0.25f * wave(0.31f * gy + 0.29f * time + 0.7f);
        for (int x = std::max(0, -x0); x < std::min(bw, w - x0); ++x) {
            const float d = near_[size_t(y) * size_t(bw) + size_t(x)] * scale;
            if (d <= 0.0f || d >= float(kFar)) continue;
            uint32_t& to = out[size_t(y0 + y) * size_t(w) + size_t(x0 + x)];
            const float gx = float(x) * scale;
            const float tongue = 0.5f + rise * wave(0.42f * (gx + bend) + 0.05f * time) + rise2 * wave(0.71f * (gx - bend) - 0.04f * time + 1.3f);
            const float high = float(kFar) * (0.45f + 0.55f * tongue), u = std::max(0.0f, 1.0f - d / high), fire = u * u;
            if (u <= 0.0f) continue;
            const float line = std::clamp(2.6f - d, 0.0f, 1.0f); // the dark line
            const auto part = [&](int shift, float full, float hot) {
                const float under = float(to >> shift & 255);
                const float lit = under + (std::min(255.0f, full * std::min(1.0f, 1.6f * fire) + hot * fire * fire) - under) * std::min(1.0f, 1.5f * fire);
                return uint32_t(std::clamp(lit * (1.0f - 0.94f * line), 0.0f, 255.0f)) << shift;
            };
            to = part(16, 255.0f, 60.0f) | part(8, 105.0f, 130.0f) | part(0, 18.0f, 60.0f);
        }
    }
}

// The game puts one drawing of a flame under the other, down to the ground,
// where three more spread: the same place, all in one fire.
void ShollowMotion::breath(double t, int k, std::vector<uint32_t>& out) {
    if (!breath_.on) return;
    const int w = kW * k, h = kH * k;
    const float age = float(std::clamp(double(frame_) - t, 0.0, 1.0));
    const float bottom = breath_.bottom + (breath_.was - breath_.bottom) * age;
    const int top = int(breath_.top), low = int(std::ceil(breath_.bottom));
    constexpr int kAside = 74, kOver = 4;
    fire_.start(int(breath_.x) - kAside, top - kOver, 2 * kAside, low - top + kOver + 2);
    if (breath_.ground) { // it spreads and climbs back on both sides
        const int middle = (breath_.left + breath_.right) / 2, half = std::max(1, (breath_.right - breath_.left) / 2);
        for (int x = breath_.left; x < breath_.right; ++x) { // a pool of fire, seen from the front
            const float off = float(x - middle) / float(half), round = std::sqrt(std::max(0.0f, 1.0f - off * off));
            const float beat = 0.12f * std::sin(0.45f * float(x) + 0.13f * float(std::fmod(t, 6283.0)));
            for (int y = low - 3 - int(5.0f * round); y < low; ++y) fire_.burn(x, y, std::min(1.0f, 0.45f + 0.62f * round + beat));
        }
        fire_.rise(t, 42.0f);
    }
    fire_.breath(t, breath_.x, breath_.top, bottom, breath_.ground);
    if (breath_.ground) fire_.settle(t, float(breath_.left), float(breath_.right), float(low));
    fire_.paint(k, w, h, out);
    if (breath_.ground) ShollowFire::embers(t, breath_.x, float(low) - 6.0f, 34.0f, 70.0f, 16, k, w, h, out);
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
    if (aura) halo(s, t, level, k, out);
    bool breathed = false;
    for (const Slot& slot : slots_) {
        if (slot.what == Thing::None || (hide_blasts && slot.what == Thing::Blast)) continue;
        if (aura && breath_.on && slot.what == Thing::Flame) { // all of them at once
            if (!breathed) breath(t, k, out);
            breathed = true;
            continue;
        }
        const Place at = place(slot, t);
        if (painted && slot.now.code == ShollowScene::kPiece) { // the bridge's next piece, in stone like the others
            const Slot& ship = slots_[size_t(SatansHollow::kShipSlot)];
            const bool towed = ship.what == Thing::Ship && std::abs(ship.now.x - slot.now.x) <= 4;
            if (scene->piece(at.x, at.y, towed, out)) continue;
        }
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
