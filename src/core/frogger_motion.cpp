#include "core/frogger_motion.h"

#include "core/konami_letters.h"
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
constexpr int kBarRow = 31, kBarTile = 0x0C; // the time left
constexpr int kFirstRow = 6, kLanes = 5, kLane = 16, kStandsAt = 49, kFarthestAt = 44, kHomeAt = 33;
constexpr int kLadySlot = 0, kFirstCreature = 2, kLastCreature = 6, kCreatureWait = 8; // the snakes, by halves, and the otter: a step of 1 or 2 pixels every 8 frames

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
    posing_.clear();
    blocks_ = {};
    bays_ = {};
    bar_ = {};
    sign_.reset();
}

void FroggerMotion::Lane::cut(int to) {
    *this = {};
    shift = to;
}

void FroggerMotion::Lane::go(int d, int usual) {
    step = d;
    if (d) {
        if (known && past[size_t((next + kPast - 1) % kPast)].d * d < 0) // it turns round, as fast as before
            for (Step& s : past) s.d = -s.d;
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
        speed = frames ? double(pixels) / frames : usual ? double(d) / usual : 0.0;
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

// (The snakes show two pixels higher than the others.)
const FroggerMotion::Lane* FroggerMotion::under(int y) const {
    const int lane = (y + 2 - kStandsAt + kLane) / kLane - 1;
    return y + 2 >= kStandsAt && lane < kLanes ? &lanes_[size_t(kFirstRow + 2 * lane)] : nullptr;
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

// What the tiles on the river and in the bays draw, and since when.
void FroggerMotion::take_blocks(const Frogger& s, bool follows) {
    for (int k = 0; k < kBlockRows; ++k) {
        const int row = kFirstBlock + 2 * k;
        for (int c = 0; c < kColumns; ++c) {
            const int beside = (c + 1) % kColumns;
            const uint16_t a = s.shown_tile(row, c), b = s.shown_tile(row, beside), under = s.shown_tile(row + 1, c), last = s.shown_tile(row + 1, beside);
            Block& now = blocks_[size_t(k * kColumns + c)];
            const bool blank = a == 0x10 && b == 0x10 && under == 0x10 && last == 0x10;
            const int code = a % 4 == 2 && a < 0x100 && b == a - 2 && under == a + 1 && last == a - 1 ? a / 4 : FroggerPoses::kNothing;
            if (follows && code == now.code && blank == now.blank) continue;
            // From nothing, or to it: only when nothing else is there.
            const bool goes = follows && (code != FroggerPoses::kNothing || blank) && (now.code != FroggerPoses::kNothing || now.blank);
            now = {code, now.code, frame_, goes ? FroggerPoses::length(now.code, code, int(frame_ - now.since)) : 0, blank};
        }
    }
    for (int bay = 0; bay < Frogger::kBays; ++bay) {
        constexpr int kHead = 4 * FroggerPoses::kJaws; // its right half
        const uint16_t tile = s.shown_tile(kFirstBlock, FroggerHome::column(bay));
        Bay& now = bays_[size_t(bay)];
        const int out = tile == kHead ? 8 : tile == kHead + 2 ? 16 : 0;
        if (follows && out == now.out) continue;
        const bool goes = follows && (out || tile == 0x10);
        now = {out, now.out, frame_, goes ? 16 : 0};
    }
}

// The time left is a bar of tiles that loses two pixels at once.
void FroggerMotion::take_bar(const Frogger& s, bool follows) {
    int at = -1;
    for (int c = 0; c < kColumns && at < 0; ++c)
        if (const uint16_t tile = s.shown_tile(kBarRow, c); tile >= kBarTile && tile < kBarTile + 4) at = c * kTile + 2 * (tile - kBarTile);
    if (follows && at == bar_.at) return;
    const bool goes = follows && bar_.at >= 0 && at == bar_.at + 2;
    bar_ = {at, bar_.at, frame_, goes ? std::clamp(int(frame_ - bar_.since), 1, 32) : 0};
}

void FroggerMotion::update(const Frogger& s) {
    const uint64_t f = s.frame_count();
    const bool follows = valid_ && f == frame_ + 1; // else a state, a rewind
    valid_ = true;
    frame_ = f;
    take_blocks(s, follows);
    take_bar(s, follows);
    sign_.update(s, follows);
    for (int row = 0; row < Frogger::kRows; ++row) {
        Lane& lane = lanes_[size_t(row)];
        const int now = s.row_shift(row), step = wrapped(now - lane.shift);
        if (!follows || std::abs(step) > kMaxLaneStep) lane.cut(now);
        else lane.go(step);
        lane.shift = now;
    }
    std::array<bool, size_t(Frogger::kSpriteSlots)> cut{};
    for (int k = 0; k < Frogger::kSpriteSlots; ++k) {
        Slot& slot = slots_[size_t(k)];
        const Frogger::Sprite before = slot.now, now = s.sprite(k);
        slot.now = now;
        slot.shown_before = before.shown;
        slot.x_before = slot.x;
        slot.y_before = slot.y;
        slot.y = now.y;
        const Lane* lane = under(now.y);
        if (k == kLadySlot) {
            slot.x = now.x + (lane ? lane->ahead + lane->step : 0.0);
        } else if (k >= kFirstCreature && k <= kLastCreature) {
            const int step = now.x - before.x - (lane ? lane->step : 0);
            cut[size_t(k)] = !follows || !before.shown || !now.shown || before.y != now.y || std::abs(step) > kMaxLaneStep;
            if (cut[size_t(k)]) slot.own.cut(0);
            else slot.own.go(step, kCreatureWait);
            slot.x = now.x + (lane ? lane->ahead : 0.0) + slot.own.ahead;
        } else {
            slot.x = now.x + ahead(now.y);
        }
        if (!follows || !before.shown || !now.shown || before.colour != now.colour) {
            slot.length = 0;
            slot.since = f;
        } else if (before.code != now.code || before.flips != now.flips) {
            const bool goes = before.flips == now.flips || (Frogger::is_frog(now.code) && Frogger::is_frog(before.code)); // only frogs turn
            slot.length = goes ? FroggerPoses::length(before.code, now.code, int(f - slot.since)) : 0;
            slot.from = before.code;
            slot.from_flips = before.flips;
            slot.since = f;
        }
        if (follows && before.shown && now.shown && std::abs(now.x - before.x) <= kMaxStep && std::abs(now.y - before.y) <= kMaxStep) continue;
        slot.x_before = slot.x;
        slot.y_before = slot.y;
    }
    // Half a snake that comes into the picture goes on as the other half.
    for (int k = kFirstCreature; k < kLastCreature; ++k) {
        Slot& slot = slots_[size_t(k)];
        const Slot& other = slots_[size_t(k ^ 1)];
        if (!cut[size_t(k)] || cut[size_t(k ^ 1)] || !slot.now.shown || slot.now.y != other.now.y) continue;
        slot.x += other.own.ahead;
        slot.x_before = slot.x - (other.x - other.x_before);
        slot.own = other.own;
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
                if (board_ && (FroggerGarden::covers(r, tile) || FroggerHome::covers(homes_, r, c) || sign_.takes(r))) continue;
                if (posed_[size_t(r * kColumns + c)]) continue;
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
            for (int r = first; r < row; ++r) {
                const auto tile = [&](int c) { return s.shown_tile(r, c + (kLong - kW) / 2 / kTile); };
                // Under the sign, only what the board has rubbed out, from the right, at the end of a game.
                int from = 0;
                if (sign_.takes(r))
                    for (from = kW / kTile; from > 0 && tile(from - 1) == kKonamiBlank;) --from;
                for (int c = from; c < kW / kTile; ++c) {
                    if (FroggerGarden::covers(r, tile(c))) continue;
                    for (int y = r * kTile * k; y < (r + 1) * kTile * k; ++y)
                        for (int x = c * kTile * k; x < (c + 1) * kTile * k; ++x) {
                            uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
                            p = p >> 3 & 0x1F1F1Fu;
                        }
                }
            }
        } else if (shaded_ && ground) shade(&band.fine[size_t(kEdge * k) * size_t(wide * k + 1)], wide * k, around, left, w, high * k, first * kTile * k, k, out);
        const uint32_t mark = !marks || !shaded_ ? 0u : first < FroggerGarden::kHedgeRow || (board_ && bank) ? FroggerNight::kText : FroggerNight::kThing;
        for (int y = 0; y < high * k; ++y) {
            const uint32_t* from = &band.fine[size_t(y + kEdge * k) * size_t(wide * k) + size_t(kEdge * k)];
            uint32_t* to = &out[size_t(first * kTile * k + y) * size_t(w)];
            int u = ((-left) % around + around) % around;
            for (int x = 0; x < w; ++x) {
                if (from[u]) to[x] = (from[u] & 0xFFFFFFu) | mark;
                if (++u == around) u = 0;
            }
        }
    }
}

// The drawings of tiles on their way to the next one: which ones, for rows() to leave them.
void FroggerMotion::blocks(const Frogger& s, double t, int k, std::vector<uint32_t>* out) {
    const bool choose = !out;
    if (choose) posed_ = {};
    if (!posing()) return;
    const auto leave = [&](int row, int c) {
        for (const int r : {row, row + 1})
            for (const int column : {c, (c + 1) % kColumns}) posed_[size_t(r * kColumns + column)] = true;
    };
    for (int b = 0; b < kBlockRows; ++b) {
        const int row = kFirstBlock + 2 * b;
        for (int c = 0; c < kColumns; ++c) {
            const Block& now = blocks_[size_t(b * kColumns + c)];
            const double u = way(now.since, now.length, t);
            if (u >= 1.0) continue;
            if (choose) {
                leave(row, c);
                continue;
            }
            const double x = std::fmod(c * kTile + shift(row, t) - (kLong - kW) / 2 + 2 * kLong + kSide, double(kLong)) - kSide;
            lay(posing_.between(s, now.from, 0, now.code, 0, s.row_colour(row), u, k), x, row * kTile, k, *out);
        }
    }
    for (int bay = 0; bay < Frogger::kBays; ++bay) {
        const Bay& now = bays_[size_t(bay)];
        const double u = way(now.since, now.length, t);
        if (u >= 1.0) continue;
        const int c = FroggerHome::column(bay);
        if (choose) {
            leave(kFirstBlock, c);
            continue;
        }
        FroggerPoses::emerge(posing_.between(s, FroggerPoses::kJaws, 0, FroggerPoses::kJaws, 0, s.row_colour(kFirstBlock), 1.0, k), now.from + (now.out - now.from) * std::max(u, 0.0), k, cel_);
        lay(cel_, c * kTile - (kLong - kW) / 2, kFirstBlock * kTile, k, *out);
    }
}

void FroggerMotion::bar(const Frogger& s, double t, int k, std::vector<uint32_t>& out) const {
    const double u = way(bar_.since, bar_.length, t);
    if (!posing() || u >= 1.0) return;
    const int left = (bar_.at - (kLong - kW) / 2) * k, more = int(std::lround((bar_.at - bar_.from) * (1.0 - u) * k));
    for (int y = 0; y < kTile * k; ++y) {
        const uint8_t dot = s.tile_dot(kBarTile, kTile - 1, y / k);
        if (!dot) continue;
        for (int x = std::max(0, left - more); x < std::min(left, kW * k); ++x) out[size_t(kBarRow * kTile * k + y) * size_t(kW * k) + size_t(x)] = s.colour(s.row_colour(kBarRow), dot);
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
            if (x >= 0 && x < w && line[u]) to[x] = (to[x] & 0xFF000000u) | ((to[x] >> 1 & 0x7F7F7Fu) - (to[x] >> 4 & 0x0F0F0Fu));
            if (++u == around) u = 0;
        }
    }
}

// A drawing, k times larger, with its corner at x, y.
void FroggerMotion::lay(const std::vector<uint32_t>& cel, double x, double y, int k, std::vector<uint32_t>& out, uint32_t is) const {
    const int left = int(std::lround(x * k)) - kEdge * k, top = int(std::lround(y * k)) - kEdge * k, wide = (kSide + 2 * kEdge) * k;
    if (shaded_) shade(cel.data(), wide, 0, left, wide, wide, top, k, out);
    const uint32_t mark = marks && shaded_ ? is : 0u;
    for (int j = std::max(0, Frogger::kSpritesTop * k - top); j < wide && top + j < kH * k; ++j)
        for (int i = std::max(0, -left); i < wide && left + i < kW * k; ++i)
            if (const uint32_t dot = cel[size_t(j) * size_t(wide) + size_t(i)]) out[size_t(top + j) * size_t(kW * k) + size_t(left + i)] = (dot & 0xFFFFFFu) | mark;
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
    composed_ = valid_ && frame_ == s.frame_count();
    if (!composed_) { // the picture as it is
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
    smoothed_ = level > 0;
    blocks(s, t, k, nullptr);
    rows(s, t, level, k, out);
    blocks(s, t, k, &out);
    if (board_) sign_.paint(t, k, scene->garden(), out, marks ? FroggerNight::kFrog : 0u, marks ? FroggerNight::kText : 0u);
    bar(s, t, k, out);
    if (homes_) home->paint(homes_, t, k, out, home->counted(s), marks ? FroggerNight::kThing : 0u);
    for (int i = Frogger::kSpriteSlots - 1; i >= 0; --i) {
        const Slot& slot = slots_[size_t(i)];
        if (!slot.now.shown) continue;
        if (hide_deaths && i == Frogger::kFrogSlot && (Frogger::is_drowning(slot.now.code) || Frogger::is_crushed(slot.now.code))) continue;
        const Place at = place(slot, t);
        const double u = posing() ? way(slot.since, slot.length, t) : 1.0;
        lay(u < 1.0 ? posing_.between(s, slot.from, slot.from_flips, slot.now.code, slot.now.flips, slot.now.colour, u, k) : drawing(s, slot.now, level, k), at.x, at.y, k, out,
            i == Frogger::kFrogSlot ? FroggerNight::kFrog : slot.now.code == Frogger::kTwoHundred ? FroggerNight::kText : FroggerNight::kThing);
    }
}

} // namespace ae
