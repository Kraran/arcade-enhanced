#include "core/frogger_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr int kW = Frogger::kScreenWidth, kH = Frogger::kScreenHeight, kSide = Frogger::kSpriteSize, kLong = Frogger::kRowLength;
constexpr int kTile = 8, kEdge = 2; // a clear border, for the pixel smoothing
constexpr double kBack = 0.03, kSettle = 0.1; // of the way back to the game's place, a frame: on the move, at rest
// The river's five lanes, two rows of tiles each; the frogs stand a pixel
// lower, a few pixels higher on the farthest.
constexpr int kFirstRow = 6, kLanes = 5, kLane = 16, kStandsAt = 49, kFarthestAt = 44, kHomeAt = 33;

// Where the realistic scene goes from one ground to another.
bool parts(int row) { return row == FroggerGarden::kHedgeRow || row == kFirstRow || row == 16 || row == 18 || row == 28 || row == 30; }

int wrapped(int d) { return (d + 384) % 256 - 128; }

} // namespace

int FroggerMotion::factor(int level) { return level <= 0 ? kFactor : smooth_factor(level); }

void FroggerMotion::reset() {
    valid_ = false;
    lanes_ = {};
    slots_ = {};
    bands_.clear(); // perhaps another set of graphics
    drawings_.clear();
}

void FroggerMotion::Lane::cut(int to) {
    *this = {};
    shift = to;
}

void FroggerMotion::Lane::go(int d) {
    if (d) {
        if (stopped && known) idle = past[size_t((next + kPast - 1) % kPast)].wait - 1; // it goes on as before
        past[size_t(next)] = {idle + 1, d};
        next = (next + 1) % kPast;
        known = std::min(known + 1, kPast);
        idle = 0;
        stopped = false;
        // The speed between its first step known and its last.
        int frames = 0, pixels = 0;
        longest = 0;
        for (int k = 1; k < known; ++k) {
            const Step& s = past[size_t((next + kPast - k) % kPast)];
            frames += s.wait;
            pixels += s.d;
            longest = std::max(longest, s.wait);
        }
        speed = frames ? double(pixels) / frames : 0.0;
    } else if (!stopped && ++idle > (longest ? longest + 1 : 8)) {
        stopped = true;
    }
    shift += d;
    const double before = ahead;
    ahead += (stopped ? 0.0 : speed) - d;
    ahead = std::clamp(ahead - ahead * (stopped ? kSettle : kBack), -kMaxAhead, kMaxAhead);
    if (std::abs(ahead) < 1e-3 && stopped) ahead = 0.0;
    moved = d + ahead - before;
}

double FroggerMotion::ahead(double y) const {
    if (y >= kFarthestAt && y < kStandsAt) y = kStandsAt;
    if (y <= kHomeAt) return 0.0;
    if (y < kFarthestAt) return lanes_[size_t(kFirstRow)].ahead * (y - kHomeAt) / (kFarthestAt - kHomeAt);
    const double at = (y - kStandsAt) / kLane;
    const int lane = int(at);
    const auto of = [&](int k) { return k < kLanes ? lanes_[size_t(kFirstRow + 2 * k)].ahead : 0.0; };
    return of(lane) + (of(lane + 1) - of(lane)) * (at - lane); // on its way from one to the other
}

void FroggerMotion::update(const Frogger& s) {
    const uint64_t f = s.frame_count();
    const bool follows = valid_ && f == frame_ + 1; // else a state, a rewind
    valid_ = true;
    frame_ = f;
    for (int row = 0; row < Frogger::kRows; ++row) {
        Lane& lane = lanes_[size_t(row)];
        const int now = s.row_shift(row), step = wrapped(now - lane.shift);
        if (!follows || std::abs(step) > kMaxLaneStep) lane.cut(now);
        else lane.go(step);
        lane.shift = now;
    }
    for (int k = 0; k < Frogger::kSpriteSlots; ++k) {
        Slot& slot = slots_[size_t(k)];
        const Frogger::Sprite before = slot.now, now = s.sprite(k);
        slot.now = now;
        slot.shown_before = before.shown;
        slot.x_before = slot.x;
        slot.y_before = slot.y;
        slot.x = now.x + ahead(now.y);
        slot.y = now.y;
        if (follows && before.shown && now.shown && std::abs(now.x - before.x) <= kMaxStep && std::abs(now.y - before.y) <= kMaxStep) continue;
        slot.x_before = slot.x;
        slot.y_before = slot.y;
    }
}

FroggerMotion::Place FroggerMotion::place(const Slot& s, double t) const {
    if (!glide) return {double(s.now.x), double(s.now.y)};
    const double a = age(t);
    return {s.x + (s.x_before - s.x) * a, s.y + (s.y_before - s.y) * a};
}

double FroggerMotion::shift(int row, double t) const {
    const Lane& lane = lanes_[size_t(row)];
    return glide ? lane.shift + lane.ahead - lane.moved * age(t) : double(lane.shift);
}

void FroggerMotion::rows(const Frogger& s, double t, int level, int k, std::vector<uint32_t>& out) {
    if (level_ != level) {
        bands_.clear();
        drawings_.clear();
        level_ = level;
    }
    const int w = kW * k, around = kLong * k, shown = s.rows_shown();
    size_t used = 0;
    for (int row = 0; row < shown; ++used) {
        const int first = row;
        const double at = shift(row, t);
        do ++row;
        while (row < shown && shift(row, t) == at && !(shaded_ && (board_ ? parts(row) : row == FroggerGarden::kHedgeRow)));
        const int high = (row - first) * kTile;
        work_.assign(size_t(kLong) * size_t(high), 0);
        for (int r = first; r < row; ++r)
            for (int c = 0; c < kLong / kTile; ++c) {
                const uint16_t tile = s.shown_tile(r, c);
                if (board_ && (FroggerGarden::covers(r, tile) || FroggerHome::covers(homes_, r, c))) continue;
                const uint8_t set = s.row_colour(r);
                for (int y = 0; y < kTile; ++y)
                    for (int x = 0; x < kTile; ++x)
                        if (const uint8_t dot = s.tile_dot(tile, x, y))
                            work_[size_t((r - first) * kTile + y) * kLong + size_t(c * kTile + x)] = 0xFF000000u | s.colour(set, dot);
            }
        if (used == bands_.size()) bands_.emplace_back();
        Band& band = bands_[used];
        const int wide = kLong + 2 * kEdge;
        if (band.first != first || band.count != row - first || band.small != work_) {
            band.first = first;
            band.count = row - first;
            wide_.assign(size_t(wide) * size_t(high + 2 * kEdge), 0);
            for (int y = 0; y < high; ++y)
                for (int x = 0; x < wide; ++x) wide_[size_t((y + kEdge) * wide + x)] = work_[size_t(y * kLong + (x - kEdge + kLong) % kLong)];
            enlarge_layer(wide_, wide, high + 2 * kEdge, level, k, band.fine);
            band.small = work_;
        }
        const int left = int(std::lround(at * k)) - (kLong - kW) / 2 * k; // where the band's first pixel is
        const bool bank = FroggerGarden::is_bank_row(first), ground = first >= FroggerGarden::kHedgeRow && (row <= 28 || !board_);
        if (board_ && bank) { // a text there: on black, as on the board, but the lavender shows through
            for (int r = first; r < row; ++r)
                for (int c = 0; c < kW / kTile; ++c) {
                    if (FroggerGarden::covers(r, s.shown_tile(r, c + (kLong - kW) / 2 / kTile))) continue;
                    for (int y = r * kTile * k; y < (r + 1) * kTile * k; ++y)
                        for (int x = c * kTile * k; x < (c + 1) * kTile * k; ++x) {
                            uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
                            p = p >> 3 & 0x1F1F1Fu;
                        }
                }
        } else if (shaded_ && ground) shade(&band.fine[size_t(kEdge * k) * size_t(wide * k + 1)], wide * k, around, left, w, high * k, first * kTile * k, k, out);
        for (int y = 0; y < high * k; ++y) {
            const uint32_t* from = &band.fine[size_t(y + kEdge * k) * size_t(wide * k) + size_t(kEdge * k)];
            uint32_t* to = &out[size_t(first * kTile * k + y) * size_t(w)];
            int u = ((-left) % around + around) % around;
            for (int x = 0; x < w; ++x) {
                if (from[u]) to[x] = from[u] & 0xFFFFFFu;
                if (++u == around) u = 0;
            }
        }
    }
}

// The shadow of a drawing whose dots are `across` apart from a line to the
// next, a pixel to the right and two below; `around`: it goes round.
void FroggerMotion::shade(const uint32_t* from, int across, int around, int left, int wide, int high, int top, int k, std::vector<uint32_t>& out) const {
    const int w = kW * k, right = k, down = 2 * k;
    for (int y = std::max(down, -top); y < high && top + y < kH * k; ++y) {
        const uint32_t* line = from + ptrdiff_t(y - down) * across;
        uint32_t* to = &out[size_t(top + y) * size_t(w)];
        int u = around ? ((-left - right) % around + around) % around : 0;
        for (int x = around ? 0 : left + right; x < (around ? wide : left + right + wide); ++x) {
            if (x >= 0 && x < w && line[u]) to[x] = (to[x] >> 1 & 0x7F7F7Fu) - (to[x] >> 4 & 0x0F0F0Fu);
            if (++u == around) u = 0;
        }
    }
}

// A drawing, k times larger, with its corner at x, y.
void FroggerMotion::lay(const std::vector<uint32_t>& cel, double x, double y, int k, std::vector<uint32_t>& out) const {
    const int left = int(std::lround(x * k)) - kEdge * k, top = int(std::lround(y * k)) - kEdge * k, wide = (kSide + 2 * kEdge) * k;
    if (shaded_) shade(cel.data(), wide, 0, left, wide, wide, top, k, out);
    for (int j = std::max(0, Frogger::kSpritesTop * k - top); j < wide && top + j < kH * k; ++j)
        for (int i = std::max(0, -left); i < wide && left + i < kW * k; ++i)
            if (const uint32_t dot = cel[size_t(j) * size_t(wide) + size_t(i)]) out[size_t(top + j) * size_t(kW * k) + size_t(left + i)] = dot & 0xFFFFFFu;
}

const std::vector<uint32_t>& FroggerMotion::drawing(const Frogger& s, const Frogger::Sprite& p, int level, int k) {
    const int key = p.code | p.flips << 6 | p.colour << 8;
    for (const Drawing& d : drawings_)
        if (d.key == key) return d.fine;
    constexpr int kWide = kSide + 2 * kEdge;
    work_.assign(size_t(kWide * kWide), 0);
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x)
            if (const uint8_t dot = s.sprite_dot(p, x, y)) work_[size_t((y + kEdge) * kWide + x + kEdge)] = 0xFF000000u | s.colour(p.colour, dot);
    if (drawings_.size() >= 256) drawings_.clear();
    drawings_.push_back({key, {}});
    enlarge_layer(work_, kWide, kWide, level, k, drawings_.back().fine);
    return drawings_.back().fine;
}

void FroggerMotion::compose(const Frogger& s, double t, int level, std::vector<uint32_t>& out, FroggerScene* scene, FroggerHome* home, FrogKind kind) {
    const int k = factor(level), w = kW * k, h = kH * k;
    if (!valid_ || frame_ != s.frame_count()) { // the picture as it is
        work_.resize(size_t(kW) * kH);
        s.render_rgb(work_.data());
        enlarge_layer(work_, kW, kH, 0, k, out);
        return;
    }
    if (scene) scene->prepare(k); // before the first board shows
    if (scene && home) home->prepare(kind, k);
    shaded_ = scene != nullptr;
    board_ = scene && FroggerScene::shows(s);
    if (shaded_) {
        scene->paint(t, k, out, board_);
    } else {
        out.assign(size_t(w) * size_t(h), 0);
        std::fill_n(out.begin(), size_t(w) * size_t(Frogger::kRiver * k), Frogger::kWater);
    }
    homes_ = board_ && home ? home->filled(s) : uint8_t(0);
    rows(s, t, level, k, out);
    if (homes_) home->paint(homes_, t, k, out, home->counted(s));
    for (int i = Frogger::kSpriteSlots - 1; i >= 0; --i) {
        const Slot& slot = slots_[size_t(i)];
        if (!slot.now.shown) continue;
        if (hide_deaths && i == Frogger::kFrogSlot && (Frogger::is_drowning(slot.now.code) || Frogger::is_crushed(slot.now.code))) continue;
        const Place at = place(slot, t);
        lay(drawing(s, slot.now, level, k), at.x, at.y, k, out);
    }
}

} // namespace ae
