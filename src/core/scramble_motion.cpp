#include "core/scramble_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr int kW = Scramble::kScreenWidth, kH = Scramble::kScreenHeight, kSide = Scramble::kSpriteSize, kLong = Scramble::kRowLength;
constexpr int kTile = 8, kEdge = 2; // a clear border, for the pixel smoothing
constexpr int kGroundRow = 16;      // one of those that show the ground
constexpr double kThrottle = 0.14;   // of the way to its new length, a frame: the flame follows the ship in a quarter of a second
constexpr int kFarthestBack = 64;   // pixels from a picture to the next one of a rewind

int wrapped(int d) { return (d + 384) % 256 - 128; }

// `src`, w x h, k times larger.
void enlarge(const std::vector<uint32_t>& src, int w, int h, int level, int k, std::vector<uint32_t>& dst) {
    if (level > 0) {
        smooth(src.data(), w, h, level, dst);
        return;
    }
    dst.resize(size_t(w * k) * size_t(h * k));
    for (int y = 0; y < h; ++y) {
        uint32_t* line = &dst[size_t(y * k) * size_t(w * k)];
        for (int x = 0; x < w; ++x) std::fill_n(line + x * k, k, src[size_t(y * w + x)]);
        for (int i = 1; i < k; ++i) std::copy_n(line, w * k, line + i * w * k);
    }
}

} // namespace

int ScrambleMotion::factor(int level) { return level <= 0 ? kFactor : smooth_factor(level); }

ScrambleMotion::Thing ScrambleMotion::thing(uint8_t code) {
    if (Scramble::is_blast(code)) return Thing::Blast;
    if (code >= 39 && code <= 46) return Thing::Ship;
    if (code >= 33 && code <= 37) return Thing::Bomb;
    if (code == 29 || code == 30) return Thing::Rocket;
    if (code == 26) return Thing::Saucer;
    if (code == 48 || (code >= 53 && code <= 55)) return Thing::Meteor;
    return Thing::Other;
}

void ScrambleMotion::reset() {
    valid_ = false;
    slots_ = {};
    shots_ = {};
    going_ = 0.0; // the ground stays where it is: the sky behind does not jump
    bands_.clear(); // perhaps another set of graphics
    drawings_.clear();
    ground_blasts_.clear();
    posed_ = {};
}

// Four tiles that show one explosion, and the drawing they showed before.
void ScrambleMotion::find_ground_blasts(const Scramble& s, bool follows) {
    ground_before_.swap(ground_blasts_);
    ground_blasts_.clear();
    posed_ = {};
    constexpr int kColumns = kLong / kTile;
    for (int row = 0; row + 1 < Scramble::kRows && s.row_shown(row + 1); ++row)
        for (int column = 0; column < kColumns; ++column) {
            const uint8_t tile = s.row_tile(row, column);
            if (tile % 4 != 2 || tile < 56 * 4 || tile >= 60 * 4) continue;
            const int beside = (column + 1) % kColumns;
            if (s.row_tile(row, beside) != tile - 2 || s.row_tile(row + 1, column) != tile + 1 || s.row_tile(row + 1, beside) != tile - 1 ||
                shift_[size_t(row)] != shift_[size_t(row + 1)])
                continue;
            GroundBlast now{row, column, uint8_t(tile / 4), uint8_t(tile / 4), frame_};
            if (follows)
                for (const GroundBlast& b : ground_before_) {
                    if (b.row != row || b.column != column) continue;
                    if (b.code == now.code) now = b;
                    else now.from = b.code;
                }
            ground_blasts_.push_back(now);
            if (!glide || !poses || now.from >= now.code) continue;
            for (const int c : {column, beside}) posed_[size_t(row * kColumns + c)] = posed_[size_t((row + 1) * kColumns + c)] = true;
        }
}

void ScrambleMotion::take_tiles(const Scramble& s) {
    texts_ = s.texts_version();
    for (int row = 0; row < Scramble::kRows; ++row)
        for (int column = 0; column < kLong / kTile; ++column) tiles_[size_t(row * (kLong / kTile) + column)] = s.shown_tile(row, column);
}

void ScrambleMotion::update(const Scramble& s) {
    const uint64_t f = s.frame_count();
    const bool follows = valid_ && f == frame_ + 1; // else a state, a rewind
    valid_ = true;
    frame_ = f;
    bool flies = false;
    int forward = 0;
    for (int k = 0; k < Scramble::kSpriteSlots; ++k) {
        Slot& slot = slots_[size_t(k)];
        const Scramble::Sprite before = slot.now, now = s.sprite(k);
        const Thing was = slot.what;
        slot.now = now;
        slot.what = now.shown ? thing(now.code) : Thing::None;
        const int dx = now.x - before.x, dy = now.y - before.y;
        if (follows && slot.what == was && was != Thing::None && std::abs(dx) <= kMaxStep && std::abs(dy) <= kMaxStep) {
            slot.x.move(dx, true);
            slot.y.move(dy, true);
        } else {
            slot.x.start(now.x);
            slot.y.start(now.y);
        }
        if (slot.what == Thing::Ship && now.code % 2 == 1) {
            flies = true;
            forward = was == Thing::Ship && std::abs(dx) <= kMaxStep ? dx : 0;
        }
        const bool goes_on = follows && slot.what == was && now.flips == before.flips && now.colour == before.colour;
        if (!goes_on) {
            slot.from = -1;
            slot.since = f;
        } else if (now.code != before.code) {
            slot.from = before.code;
            slot.since = f;
        }
        slot.x.pace = slot.y.pace = slot.what == Thing::Bomb || slot.what == Thing::Saucer ? kUneven : 1.0;
    }
    for (int k = 0; k < Scramble::kShotSlots; ++k) {
        Shot& shot = shots_[size_t(k)];
        const Scramble::Shot before = shot.now;
        shot.now = s.shot(k);
        shot.dx = shot.now.x - before.x;
        shot.dy = shot.now.y - before.y;
        if (!follows || !before.shown || std::abs(shot.dx) > kMaxStep || std::abs(shot.dy) > kMaxStep) shot.dx = shot.dy = 0;
    }
    // The ship moves by a pixel a frame.
    pushed_ = push_;
    if (!flies) push_ = pushed_ = 0.0;
    else if (follows) push_ += (std::clamp(forward, -1, 1) - push_) * kThrottle;
    const int back = seen_ && !follows ? wrapped(s.row_shift(kGroundRow) - shift_[kGroundRow]) : 0;
    for (int row = 0; row < Scramble::kRows; ++row) {
        const int now = s.row_shift(row), step = wrapped(now - shift_[size_t(row)]);
        step_[size_t(row)] = follows && std::abs(step) <= kMaxStep ? step : 0;
        shift_[size_t(row)] = now;
    }
    if (follows) tiles_before_ = tiles_;
    take_tiles(s);
    if (!follows) tiles_before_ = tiles_;
    find_ground_blasts(s, follows);
    going_ = -double(step_[kGroundRow]);
    gone_ += going_;
    if (std::abs(back) <= kFarthestBack) gone_ -= back;
    seen_ = true;
}

ScrambleMotion::Place ScrambleMotion::place(const Slot& s, double t) const {
    if (!glide) return {double(s.now.x), double(s.now.y)};
    return {s.x.mean(age(t)), s.y.mean(age(t))};
}

ScrambleMotion::Place ScrambleMotion::place(const Shot& s, double t) const {
    return {double(s.now.x) - s.dx * age(t), double(s.now.y) - s.dy * age(t)};
}

double ScrambleMotion::flame(double t) const {
    if (!lively_flame) return 1.0;
    const double push = push_ + (pushed_ - push_) * age(t);
    return 1.0 + push * (push > 0.0 ? kFlameLong - 1.0 : 1.0 - kFlameShort);
}

double ScrambleMotion::ground(double t) const { return gone_ - going_ * age(t); }

// What a row shows there on its way to its new place: a tile that has just gone
// out of the picture is still partly in it.
uint16_t ScrambleMotion::tile(int row, int column) const {
    const size_t at = size_t(row * (kLong / kTile) + column);
    if (!glide || !step_[size_t(row)]) return tiles_[at];
    const int x = (column * kTile + shift_[size_t(row)] - (kLong - kW) / 2 + kLong + kTile) % kLong - kTile;
    return x <= -kTile || x >= kW ? tiles_before_[at] : tiles_[at];
}

void ScrambleMotion::rows(const Scramble& s, double t, int level, int k, std::vector<uint32_t>& out) {
    if (level_ != level) {
        bands_.clear();
        drawings_.clear();
        level_ = level;
    }
    const int w = kW * k, around = kLong * k;
    const bool posed = glide && poses && level <= 0;
    size_t used = 0;
    for (int row = 0; row < Scramble::kRows && s.row_shown(row); ++used) {
        const int shift = shift_[size_t(row)], step = step_[size_t(row)], first = row;
        while (row < Scramble::kRows && s.row_shown(row) && shift_[size_t(row)] == shift && step_[size_t(row)] == step) ++row;
        const int high = (row - first) * kTile;
        work_.assign(size_t(kLong) * size_t(high), 0);
        for (int r = first; r < row; ++r)
            for (int c = 0; c < kLong / kTile; ++c) {
                const uint16_t shown = tile(r, c);
                if ((hide_blasts && Scramble::is_blast_tile(shown)) || (posed && posed_[size_t(r * (kLong / kTile) + c)])) continue;
                for (int y = 0; y < kTile; ++y)
                    for (int x = 0; x < kTile; ++x)
                        if (const uint8_t dot = s.tile_dot(shown, x, y))
                            work_[size_t((r - first) * kTile + y) * kLong + size_t(c * kTile + x)] = 0xFF000000u | s.colour(s.row_colour(r), dot);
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
            enlarge(wide_, wide, high + 2 * kEdge, level, k, band.fine);
            band.small = work_;
        }
        // Where the band's first pixel is.
        const int left = int(std::lround((shift - step * age(t)) * k)) - (kLong - kW) / 2 * k;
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

// A drawing, k times larger, with its corner at x, y.
void ScrambleMotion::lay(const std::vector<uint32_t>& cel, int margin, double x, double y, int k, int first_line, double stretch, std::vector<uint32_t>& out) const {
    const int left = int(std::lround(x * k)), top = int(std::lround(y * k)) - margin * k, wide = (kSide + 2 * margin) * k;
    const int nozzle = kNozzle * k, reach = stretch == 1.0 ? margin * k : int(std::ceil((kNozzle + margin) * stretch * k)) - nozzle;
    for (int j = std::max(0, first_line * k - top); j < wide && top + j < kH * k; ++j)
        for (int i = std::max(-reach, -left); i < wide - margin * k && left + i < kW * k; ++i) {
            const int from = (i >= nozzle || stretch == 1.0 ? i : nozzle - 1 - int((nozzle - 1 - i + 0.5) / stretch)) + margin * k;
            if (from < 0) continue;
            if (const uint32_t dot = cel[size_t(j) * size_t(wide) + size_t(from)]) out[size_t(top + j) * size_t(kW * k) + size_t(left + i)] = dot & 0xFFFFFFu;
        }
}

const std::vector<uint32_t>& ScrambleMotion::drawing(const Scramble& s, const Scramble::Sprite& p, int level, int k) {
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
    enlarge(work_, kWide, kWide, level, k, drawings_.back().fine);
    return drawings_.back().fine;
}

void ScrambleMotion::compose(const Scramble& s, double t, int level, std::vector<uint32_t>& out, ScrambleSky* sky) {
    const int k = factor(level), w = kW * k, h = kH * k;
    if (!valid_ || frame_ != s.frame_count()) { // the picture as it is
        work_.resize(size_t(kW) * kH);
        s.render_rgb(work_.data());
        enlarge(work_, kW, kH, 0, k, out);
        return;
    }
    if (texts_ != s.texts_version()) take_tiles(s); // changed in the menu
    if (sky) {
        sky->paint(t, ground(t), k, out);
    } else {
        s.sky_picture(sky_);
        enlarge(sky_, kW, kH, 0, k, out);
    }
    rows(s, t, level, k, out);
    const bool posed = glide && poses && level <= 0;
    if (posed && !hide_blasts)
        for (const GroundBlast& b : ground_blasts_) {
            if (!posed_[size_t(b.row * (kLong / kTile) + b.column)]) continue;
            ScramblePoses::blast(s, b.from, b.code, s.row_colour(b.row), s.row_colour(b.row + 1), way(b.since, kGroundHold, t), k, cel_);
            // Where rows() puts the tile: it goes round.
            const double shift = shift_[size_t(b.row)] - step_[size_t(b.row)] * age(t);
            const double x = std::fmod(b.column * kTile + shift - (kLong - kW) / 2 + kLong + kSide, double(kLong)) - kSide;
            lay(cel_, ScramblePoses::kMargin, x, b.row * kTile, k, 0, 1.0, out);
        }
    for (int i = Scramble::kSpriteSlots - 1; i >= 0; --i) {
        const Slot& slot = slots_[size_t(i)];
        if (slot.what == Thing::None || (hide_blasts && slot.what == Thing::Blast)) continue;
        const Place at = place(slot, t);
        const double stretch = slot.what == Thing::Ship && slot.now.code % 2 == 1 ? flame(t) : 1.0;
        if (posed && slot.from >= 0 && ScramblePoses::between(s, uint8_t(slot.from), slot.now, way(slot.since, ScramblePoses::hold(slot.now), t), k, cel_)) {
            lay(cel_, ScramblePoses::kMargin, at.x, at.y, k, Scramble::kSpritesTop, stretch, out);
            continue;
        }
        lay(drawing(s, slot.now, level, k), kEdge, at.x, at.y, k, Scramble::kSpritesTop, stretch, out);
    }
    for (const Shot& shot : shots_) {
        if (!shot.now.shown) continue;
        const Place at = place(shot, t);
        const int left = int(std::lround(at.x * k)), top = int(std::lround(at.y * k));
        for (int y = std::max(0, top); y < std::min(h, top + 2 * k); ++y)
            for (int x = std::max(0, left); x < std::min(w, left + k); ++x) out[size_t(y) * size_t(w) + size_t(x)] = Scramble::kShotColour;
    }
}

} // namespace ae
