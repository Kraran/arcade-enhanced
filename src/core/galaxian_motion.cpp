#include "core/galaxian_motion.h"

#include "core/scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

// Signed difference of two bytes that wrap (scroll, sprite and shot lines).
int wrap_delta(uint8_t to, uint8_t from) { return int(int8_t(uint8_t(to - from))); }

// A shot's line on the screen, or -1 when it is off it (the game parks the
// unused ones there).
int shot_row(const std::array<uint8_t, 0x100>& obj, int w) {
    const int line = (255 - obj[0x60 + size_t(w) * 4 + 1] + (w < 3 ? 1 : 0)) & 0xFF;
    const int row = line - Galaxian::kFirstLine;
    return row >= 0 && row < Galaxian::kNativeHeight ? row : -1;
}

} // namespace

int GalaxianMotion::factor(int level) { return level > 0 ? smooth_factor(level) : kFactor; }

namespace {

constexpr double kPi = 3.14159265358979323846;

// A picture of an alien coming closer (smallest last), in a set of 16.
bool zoom_picture(int shown) {
    const int set = shown & 0x70, n = shown & 0x0F;
    if (set == 0x20 || set == 0x40 || set == 0x50) return n >= 8;
    if (set == 0x60) return n >= 8;
    if (set == 0x70) return n >= 9;
    return false;
}

// The next picture of an alien coming closer or going away; the nearest one, 8,
// is followed by the flying ones, from the first.
bool grows(int from, int from_flips, int to, int to_flips) {
    if ((from & 0x70) != (to & 0x70)) return false;
    const int a = from & 0x0F, b = to & 0x0F, set = to & 0x70;
    if ((a == 8 && b == 1) || (a == 1 && b == 8)) return set == 0x20 || set == 0x40 || set == 0x50;
    return zoom_picture(from) && zoom_picture(to) && from_flips == to_flips && std::abs(a - b) <= 2;
}

// The lit pixels' box of a picture as drawn (flips), its middle and size.
void picture_box(const Galaxian& g, int shown, int flips, double& cx, double& cy, double& size) {
    const uint8_t* px = g.sprite_pens(shown);
    int x0 = 16, y0 = 16, x1 = -1, y1 = -1;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            if (px[((flips & 2) ? 15 - y : y) * 16 + ((flips & 1) ? 15 - x : x)]) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
    if (x1 < 0) {
        cx = cy = 8.0;
        size = 0.0;
        return;
    }
    cx = (x0 + x1 + 1) / 2.0;
    cy = (y0 + y1 + 1) / 2.0;
    size = std::max(x1 - x0 + 1, y1 - y0 + 1);
}

} // namespace

bool GalaxianMotion::heading(int shown, int flips, double& angle, double& step, bool moon) {
    // Pictures 1-7 of the sets 20, 40 and 50: a quarter turn by 15
    // degrees, from one axis (1) to the other (7), both ends on the axes (7
    // mirrored is 7: 24 poses a turn). A flip mirrors them. (Measured on
    // the aliens' flight: each pose's heading against the way it flies.)
    // Galaxian's divers are drawn the same way: 11-17, the flagships 29-2F.
    const int set = shown & (moon ? 0x70 : 0x78), n = shown & (moon ? 0x0F : 0x07);
    const bool turns = moon ? set == 0x20 || set == 0x40 || set == 0x50 : set == 0x10 || set == 0x28;
    if (!turns || n < 1 || n > 7) return false;
    step = kPi / 12.0;
    double a = (n - 1) * step;
    if (flips & 1) a = kPi - a;
    if (flips & 2) a = -a;
    angle = a;
    return true;
}

void GalaxianMotion::update(const Galaxian& g) {
    const uint64_t f = g.frame_count();
    if (frames_ > 0 && f != frame_ + 1) frames_ = 0; // not the next frame: a state, a rewind
    if (frames_ == 0) moved_.fill(0);
    prev2_ = prev_;
    prev_ = cur_;
    cur_ = g.object_ram();
    frame_ = f;
    frames_ = std::min(frames_ + 1, 3);
    for (size_t i = 0; i < 8; ++i) {
        const size_t s = 0x40 + i * 4;
        const bool moved = frames_ >= 2 && (cur_[s] != prev_[s] || cur_[s + 3] != prev_[s + 3]);
        moved_[i] = (moved_[i] << 1 | (moved ? 1u : 0u)) & 0xFFu;
        // A new picture: a turn, a step closer, or something else.
        const int shown = g.shown_sprite(cur_[s + 1] & 0x3F), flips = cur_[s + 1] >> 6;
        if (frames_ < 2) {
            shown_[i] = shown;
            flips_[i] = flips;
            changed_[i] = f;
            poses_[i] = {};
            continue;
        }
        if (shown == shown_[i] && flips == flips_[i]) continue;
        Pose pose;
        const int dy = int(int8_t(uint8_t(cur_[s] - prev_[s]))), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
        if (shown >= 0 && std::abs(dx) <= kMaxSpriteStep && std::abs(dy) <= kMaxSpriteStep) {
            pose.frame = f;
            pose.period = double(std::clamp<uint64_t>(f - changed_[i], 1, kMaxPoseFrames));
            double ha, hb, sa, sb;
            const bool moon = g.moon_cresta();
            if (heading(shown_[i], flips_[i], ha, sa, moon) && heading(shown, flips, hb, sb, moon) && sa == sb) {
                double d = ha - hb;
                while (d > kPi) d -= 2 * kPi;
                while (d < -kPi) d += 2 * kPi;
                // Still turning from the last steps: the new picture starts
                // where the shown one is (a U-turn the game makes in one
                // picture, or steps faster than they are shown, carry on).
                const Pose& last = poses_[i];
                if (last.frame != 0 && last.turn != 0.0) {
                    const double q = std::clamp(double(f - last.frame) / last.period, 0.0, 1.0);
                    d += last.turn * (1.0 - q);
                }
                while (d > kPi) d -= 2 * kPi;
                while (d < -kPi) d += 2 * kPi;
                if (std::fabs(d) > 1e-6) {
                    pose.turn = d;
                    // A big turn (the game jumps up to half a turn at once)
                    // at no more than kTurnRate a frame.
                    pose.period = std::max(pose.period, std::fabs(d) / kTurnRate);
                    ++turns_seen_;
                    if (std::fabs(d) > 2 * sb + 1e-6) ++big_turns_seen_;
                } else pose.frame = 0; // the same pose mirrored
            } else if (moon && grows(shown_[i], flips_[i], shown, flips)) {
                double size0, size1;
                picture_box(g, shown_[i], flips_[i], pose.cx0, pose.cy0, size0);
                picture_box(g, shown, flips, pose.cx1, pose.cy1, size1);
                if (size0 > 0.0 && size1 > 0.0 && size0 != size1) {
                    pose.scale = size0 / size1;
                    ++zooms_seen_;
                } else pose.frame = 0;
            } else pose.frame = 0;
        }
        poses_[i] = pose;
        shown_[i] = shown;
        flips_[i] = flips;
        changed_[i] = f;
    }
    if (!g.moon_cresta()) pictures_.update(g, prev_, cur_, frames_ >= 2);
}

void GalaxianMotion::apply_poses(double t, Galaxian::Placement& p) const {
    if (!turning) return;
    for (size_t i = 0; i < 8; ++i) {
        const Pose& ps = poses_[i];
        if (ps.frame == 0) continue;
        const double q = std::clamp((t - (double(ps.frame) - 1.0)) / ps.period, 0.0, 1.0);
        if (q >= 1.0) continue;
        p.sprite_turn[i] = ps.turn * (1.0 - q);
        p.sprite_scale[i] = ps.scale + (1.0 - ps.scale) * q;
        p.sprite_cx[i] = ps.cx1;
        p.sprite_cy[i] = ps.cy1;
        p.sprite_ox[i] = ps.cx0 + (ps.cx1 - ps.cx0) * q;
        p.sprite_oy[i] = ps.cy0 + (ps.cy1 - ps.cy0) * q;
    }
}

namespace {

// The same alien in two frames: the same colour, a short step.
bool same_sprite(const std::array<uint8_t, 0x100>& a, const std::array<uint8_t, 0x100>& b, size_t s, int max_step) {
    const int dy = int(int8_t(uint8_t(a[s] - b[s]))), dx = int(a[s + 3]) - int(b[s + 3]);
    return (a[s + 2] & 7) == (b[s + 2] & 7) && std::abs(dy) <= max_step && std::abs(dx) <= max_step;
}

} // namespace

Galaxian::Placement GalaxianMotion::placement(double t) const {
    Galaxian::Placement p = Galaxian::placement_of(cur_);
    if (frames_ < 2) return p;
    apply_poses(t, p);
    const double a = std::clamp(t - (double(frame_) - 1.0), 0.0, 1.0);
    // Sprites moving every other frame: half a step a frame, one frame late.
    std::array<bool, 8> halved{};
    if (frames_ >= 3)
        for (size_t i = 0; i < 8; ++i) {
            const size_t s = 0x40 + i * 4;
            if (alternating_now(moved_[i]) && same_sprite(cur_, prev_, s, kMaxSpriteStep)) {
                // From the last place to half way to the new one.
                const int dy = wrap_delta(cur_[s], prev_[s]), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
                p.sprite_y[i] = cur_[s] - dy * (1.0 - 0.5 * a);
                p.sprite_x[i] = cur_[s + 3] - dx * (1.0 - 0.5 * a);
                halved[i] = true;
            } else if (alternating_last(moved_[i]) && same_sprite(prev_, prev2_, s, kMaxSpriteStep) &&
                       same_sprite(cur_, prev_, s, 0)) {
                // From half way to the place it stays at.
                const int dy = wrap_delta(prev_[s], prev2_[s]), dx = int(prev_[s + 3]) - int(prev2_[s + 3]);
                p.sprite_y[i] = cur_[s] - dy * 0.5 * (1.0 - a);
                p.sprite_x[i] = cur_[s + 3] - dx * 0.5 * (1.0 - a);
                halved[i] = true;
            }
        }
    if (a >= 1.0) return p;
    // Each column's scroll; columns scrolling together (the swarm, the ship)
    // stay together, as their values were equal.
    for (size_t col = 0; col < 32; ++col) {
        const int d = wrap_delta(cur_[col * 2], prev_[col * 2]);
        if (d != 0 && std::abs(d) <= kMaxScrollStep) p.scroll[col] = cur_[col * 2] - d * (1.0 - a);
    }
    for (size_t i = 0; i < 8; ++i) {
        const size_t s = 0x40 + i * 4;
        const int dy = wrap_delta(cur_[s], prev_[s]), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
        // The same alien: the same colour, a short step.
        if (!halved[i] && same_sprite(cur_, prev_, s, kMaxSpriteStep)) {
            p.sprite_y[i] = cur_[s] - dy * (1.0 - a);
            p.sprite_x[i] = cur_[s + 3] - dx * (1.0 - a);
        }
    }
    for (int w = 0; w < 8; ++w) {
        const size_t s = 0x60 + size_t(w) * 4;
        if (shot_row(cur_, w) < 0 || shot_row(prev_, w) < 0) continue; // fired or gone: no glide
        const int dy = wrap_delta(cur_[s + 1], prev_[s + 1]), dx = int(cur_[s + 3]) - int(prev_[s + 3]);
        if (std::abs(dy) > kMaxShotStep || std::abs(dx) > kMaxShotStep) continue;
        p.shot_y[size_t(w)] = cur_[s + 1] - dy * (1.0 - a);
        p.shot_x[size_t(w)] = cur_[s + 3] - dx * (1.0 - a);
    }
    return p;
}

void GalaxianMotion::compose(const Galaxian& g, double t, int level, std::vector<uint32_t>& out, bool hide_flame,
                            bool hide_rocket_boom, bool hide_enemy_boom) {
    const int k = factor(level);
    out.resize(size_t(Galaxian::kScreenWidth) * Galaxian::kScreenHeight * size_t(k) * size_t(k));
    const bool current = frames_ > 0 && frame_ == g.frame_count();
    Galaxian::Placement p = current ? placement(t) : Galaxian::placement_of(g.object_ram());
    p.hide_flame = hide_flame;
    p.hide_rocket_boom = hide_rocket_boom;
    p.hide_enemy_boom = hide_enemy_boom;
    if (current && turning && level == 0 && !g.moon_cresta()) pictures_.place(g, t, k, p);
    g.render_scaled(out.data(), k, p, level);
    drawn_ = p;
    drawn_ok_ = current && turning && level == 0 && !g.moon_cresta();
}

bool GalaxianMotion::spill(const Galaxian& g, std::vector<uint32_t>& out, SpillBox& box) {
    box = {};
    if (!drawn_ok_ || frame_ != g.frame_count()) return false;
    const int k = factor(0), side = 16 * k, NH = Galaxian::kNativeHeight * k, lines = 256 * k;
    // The first line of a thing, from the picture's: the ones past its last
    // line that are nearer to its first are before it.
    auto line = [&](double y) {
        const int r = ((int(std::lround(y * k)) - Galaxian::kFirstLine * k) % lines + lines) % lines;
        return r > lines - (lines - NH) / 2 - side ? r - lines : r;
    };
    struct Thing {
        int row, col, w, h;
        std::vector<uint32_t> own; // when it is not one of the in-between pictures
        const std::vector<uint32_t>* picture;
    };
    std::vector<Thing> things;
    for (size_t i = 0; i < 8; ++i) {
        const uint8_t* s = &g.object_ram()[0x40 + i * 4];
        const int code = s[1] & 0x3F;
        if (code < GalaxianPoses::kBoom || code > GalaxianPoses::kLastBoom) continue;
        Thing b{line(240.0 - drawn_.sprite_y[i] + (i < 3 ? 1 : 0)), int(std::lround(drawn_.sprite_x[i] * k)), side, side, {},
                drawn_.sprite_picture[i]};
        // One whose middle is out of the picture is only parked there.
        if (b.row + side / 2 < 0 || b.row + side / 2 > NH) continue;
        if (!b.picture) {
            b.own.resize(size_t(side) * size_t(side), Galaxian::kClear);
            const uint8_t* pens = g.sprite_pens(code);
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x) {
                    const int px = x / k, py = y / k;
                    const int pen = pens[(s[1] & 0x80 ? 15 - py : py) * 16 + (s[1] & 0x40 ? 15 - px : px)];
                    if (pen) b.own[size_t(y) * size_t(side) + size_t(x)] = g.colour(s[2] & 7, pen);
                }
        }
        things.push_back(std::move(b));
    }
    if (const Galaxian::Placement::TilePicture* ship = pictures_.ship_boom(g, k))
        things.push_back({line(ship->row * 8 - drawn_.scroll[size_t(ship->col)]), ship->col * 8 * k, ship->w * 8 * k, ship->h * 8 * k,
                          {}, ship->picture});
    if (things.empty()) return false;
    return draw_spilt(Galaxian::kScreenWidth * k, Galaxian::kScreenHeight * k, k, out, box, [&](SpillCanvas& to) {
        for (const Thing& b : things) {
            // Upright: x is the native picture's line, from the other side.
            int x0 = NH - b.row - b.h, y0 = b.col, x1 = NH - 1 - b.row, y1 = b.col + b.w - 1;
            if (!to.cut(x0, y0, x1, y1)) continue;
            const std::vector<uint32_t>& picture = b.picture ? *b.picture : b.own;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const uint32_t c = picture[size_t(NH - 1 - x - b.row) * size_t(b.w) + size_t(y - b.col)];
                    if (c != Galaxian::kClear) to.set(x, y, c);
                }
        }
    });
}

} // namespace ae
