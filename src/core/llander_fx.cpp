// Lunar Lander: the enhanced drawing (with smooth motion). Nothing here
// changes the game: these are lines added to, moved in, or coloured in the
// picture smooth_vectors (or vectors) gives.
//
// Facts checked on the real ROM (rev 2):
// - The lander is drawn from its place in RAM (its own absolute move): first
//   its cabin (a chain of 7 lines in the normal view, 8 in the close one),
//   then its descent stage and legs, intensity 0.8.
// - While the engine burns, two more lines, last: a V from one side of the
//   nozzle to a tip and back, about as long (20 to 30 units in the normal
//   view) whatever the lever; its brightness (0.67 to 1) follows the thrust.
// - A landing site is drawn with its multiplier (2X, 3X, 5X): one small
//   object, the flat ground under the label among its lines.
// - A crash sets the sound latch's explosion bit on the frame the phase goes
//   from 0x40 (flying) to 0x80; the lander's lines then become debris, still
//   drawn from its place, that the game moves every other frame on straight
//   lines for about 240 frames (some leave the screen early).

#include "core/llander.h"
#include <algorithm>
#include <cmath>

namespace ae {

namespace {
constexpr float kPi = 3.14159265f;
constexpr uint32_t kCabinColor = 0xB4E4FFu, kStageColor = 0xFFC850u, kPadColor = 0x78FF8Cu;
constexpr uint32_t kFlameColor = 0xFFA048u, kCoreColor = 0xFFF2D0u, kTongueColor = 0xFF7A30u;
constexpr uint32_t kExhaustColor = 0xFFC27Au, kFlashColor = 0xFFF4D8u, kDustColor = 0xD8C8B0u;
constexpr float kDustReach = 45.0f; // the flame raises dust that far from the nozzle (normal view)
constexpr uint32_t kBeaconColor = 0xD2FFDCu, kAlertColor = 0xFF4A3Au, kGroundDustColor = 0xC8BCAAu;

// Fire's colour: yellow, then orange, then red as it dies (0..1).
uint32_t ember(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    const float g = u < 0.5f ? 226.0f - (226.0f - 140.0f) * u * 2.0f : 140.0f - (140.0f - 58.0f) * (u - 0.5f) * 2.0f;
    const float b = u < 0.5f ? 122.0f - (122.0f - 46.0f) * u * 2.0f : 46.0f - (46.0f - 34.0f) * (u - 0.5f) * 2.0f;
    return 0xFF0000u | uint32_t(std::lround(g)) << 8 | uint32_t(std::lround(b));
}

bool same_place(const VectorLine& a, float x, float y) { return std::fabs(a.x0 - x) < 0.01f && std::fabs(a.y0 - y) < 0.01f; }
} // namespace

float LunarLander::fx_random() {
    fx_seed_ = fx_seed_ * 1664525u + 1013904223u;
    return float(fx_seed_ >> 8) / float(1u << 24);
}

void LunarLander::clear_fx() {
    flame_ = Flame{};
    crash_ = Crash{};
    sparks_.clear();
    pads_.clear();
    ground_.clear();
    pad_memo_.clear();
    anchors_.clear();
    scroll_x_ = scroll_y_ = 0.0f;
    cabin_ = 0;
    fx_phase_ = booted_ ? peek(kPhase) : 0;
    if (stars_.empty()) {
        // The sky: the same stars each time, on three layers: the farthest
        // the most and the faintest, bluish; the nearest fewer, brighter, a
        // few bright ones. White, bluish or warm.
        uint32_t seed = 1979;
        auto rnd = [&seed] {
            seed = seed * 1664525u + 1013904223u;
            return float(seed >> 8) / float(1u << 24);
        };
        static const uint32_t kTints[] = {0xFFFFFFu, 0xFFFFFFu, 0xD4E2FFu, 0xFFEED6u, 0xE2ECFFu};
        static const int kCount[3] = {75, 50, 35};
        for (int layer = 0; layer < 3; ++layer)
            for (int i = 0; i < kCount[layer]; ++i) {
                const float r = rnd();
                const float light = layer == 0 ? 0.05f + 0.05f * rnd()
                                  : layer == 1 ? 0.08f + 0.08f * rnd()
                                               : (r < 0.2f ? 0.24f + 0.1f * rnd() : 0.12f + 0.08f * rnd());
                stars_.push_back({rnd() * float(kScreenWidth), rnd() * float(kScreenHeight), light, rnd() * 2.0f * kPi,
                                  0.6f + 2.2f * rnd(), layer == 0 && r < 0.6f ? 0xD4E2FFu : kTints[size_t(rnd() * 5.0f) % 5], layer});
            }
    }
}

void LunarLander::move_camera() {
    cam_x_before_ = cam_x_;
    cam_y_before_ = cam_y_;
    // The relief's scroll (the close view): an object found again (as many
    // lines) a small step away.
    std::vector<Anchor> now;
    for (const auto& [gb, ge] : ground_) now.push_back({shown_[gb].x0, shown_[gb].y0, ge - gb});
    for (const Anchor& a : now) {
        const auto it = std::find_if(anchors_.begin(), anchors_.end(), [&](const Anchor& b) {
            return b.lines == a.lines && std::fabs(b.x - a.x) < 24.0f && std::fabs(b.y - a.y) < 24.0f;
        });
        if (it == anchors_.end()) continue;
        scroll_x_ += a.x - it->x;
        scroll_y_ += a.y - it->y;
        break;
    }
    anchors_ = std::move(now);
    // The camera follows the lander (its place on the screen) and goes
    // against the scroll.
    const float lx = float(place_.x) / 64.0f - float(kLeftX), ly = float(kTopY) - float(place_.y) / 64.0f;
    const float x = lx - scroll_x_, y = ly - scroll_y_;
    // A jump (a new view): the sky jumps too, but not in between.
    if (std::fabs(x - cam_x_) > 60.0f || std::fabs(y - cam_y_) > 60.0f) cam_x_before_ = x, cam_y_before_ = y;
    cam_x_ = x;
    cam_y_ = y;
}

int LunarLander::dust_particles() const {
    return int(std::count_if(sparks_.begin(), sparks_.end(), [](const Spark& s) { return s.dust; }));
}

bool LunarLander::fuel_low() const {
    if (!booted_ || (peek(kPhase) & 0xC0) != 0x40) return false;
    const int f = fuel();
    return f > 0 && f < kFuelLow;
}

void LunarLander::set_screen_tint(float r, float g, float b) {
    tint_[0] = std::clamp(r, 0.0f, 1.0f);
    tint_[1] = std::clamp(g, 0.0f, 1.0f);
    tint_[2] = std::clamp(b, 0.0f, 1.0f);
}

void LunarLander::paint(VectorLine& l, uint32_t rgb) const {
    if (!colors) {
        l.rgb = 0xFFFFFF;
        return;
    }
    paint_line(l, rgb, tint_);
}

void LunarLander::update_fx() {
    for (Spark& s : sparks_) {
        s.x += s.vx;
        s.y += s.vy;
        s.vy += s.gravity;
        ++s.age;
    }
    std::erase_if(sparks_, [](const Spark& s) { return s.age >= s.life; });
    if (!booted_) return;
    const uint8_t phase = peek(kPhase);
    const bool fresh = go_frame_ == frames_; // a picture this frame
    Flame& f = flame_;
    if (fresh) {
        // What the picture holds: the lander (its cabin, the game's flame),
        // the landing sites.
        f.found = false;
        f.begin = f.end = 0;
        cabin_ = 0;
        pads_.clear();
        ground_.clear();
        const int lx = place_.x >> 6, ly = place_.y >> 6;
        for (const Group& g : groups_of(shown_)) {
            const size_t n = g.end - g.begin;
            // The relief: a large object of lines (not the stars, dots), not
            // the texts at the top.
            // (A group of the relief can start off the screen: its origin
            // then says nothing; the texts are the lines at the very top.)
            if (!(g.x == lx && g.y == ly) && n >= 4) {
                float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
                size_t long_lines = 0;
                for (size_t j = g.begin; j < g.end; ++j) {
                    const VectorLine& l = shown_[j];
                    x0 = std::min({x0, l.x0, l.x1});
                    x1 = std::max({x1, l.x0, l.x1});
                    y0 = std::min({y0, l.y0, l.y1});
                    y1 = std::max({y1, l.y0, l.y1});
                    if (std::hypot(l.x1 - l.x0, l.y1 - l.y0) >= 2.0f) ++long_lines;
                }
                // (A message is one line of text: wide but low.)
                if (std::max(x1 - x0, y1 - y0) > 150.0f && y1 - y0 > 40.0f && y1 > 110.0f && long_lines * 2 >= n)
                    ground_.push_back({g.begin, g.end});
            }
            if (g.x == lx && g.y == ly) {
                f.begin = g.begin;
                f.end = g.end;
                // The cabin: the chain of lines it starts with.
                size_t k = g.begin + 1;
                while (k < g.end && k - g.begin < 8 && same_place(shown_[k], shown_[k - 1].x1, shown_[k - 1].y1)) ++k;
                if (k - g.begin >= 5) {
                    cabin_ = k;
                    float x0 = 1e9f, x1 = -1e9f;
                    for (size_t j = g.begin; j < k; ++j) {
                        x0 = std::min({x0, shown_[j].x0, shown_[j].x1});
                        x1 = std::max({x1, shown_[j].x0, shown_[j].x1});
                    }
                    f.scale = std::clamp((x1 - x0) / 9.0f, 0.5f, 4.0f);
                }
                // The game's flame: its last two lines, a long V (its
                // brightness follows the thrust, with a flicker).
                // Its tip reaches farther from the cabin than the lander.
                if (n >= 4 && cabin_ > g.begin && (phase & 0xC0) == 0x40) {
                    float cx = 0.0f, cy = 0.0f;
                    for (size_t j = g.begin; j < cabin_; ++j) {
                        cx += shown_[j].x0;
                        cy += shown_[j].y0;
                    }
                    cx /= float(cabin_ - g.begin);
                    cy /= float(cabin_ - g.begin);
                    float reach = 0.0f;
                    for (size_t j = g.begin; j + 2 < g.end; ++j)
                        reach = std::max({reach, std::hypot(shown_[j].x0 - cx, shown_[j].y0 - cy),
                                          std::hypot(shown_[j].x1 - cx, shown_[j].y1 - cy)});
                    const VectorLine& a = shown_[g.end - 2];
                    const VectorLine& b = shown_[g.end - 1];
                    const float mx = (a.x0 + b.x1) / 2.0f, my = (a.y0 + b.y1) / 2.0f;
                    const float len = std::hypot(a.x1 - mx, a.y1 - my);
                    if (same_place(b, a.x1, a.y1) && std::hypot(a.x1 - cx, a.y1 - cy) > reach + 2.0f && len > 4.0f) {
                        f.found = true;
                        f.game_a = g.end - 2;
                        f.game_b = g.end - 1;
                        f.ax = a.x0;
                        f.ay = a.y0;
                        f.bx = b.x1;
                        f.by = b.y1;
                        f.fx = (a.x1 - mx) / len;
                        f.fy = (a.y1 - my) / len;
                    }
                }
                continue;
            }
            // A landing site: a small object, not the scores and texts at
            // the top, with a flat line among its lines.
            if (n > 16 || g.y >= 0x2C0) continue; // (the label blinks: the flat ground alone, then)
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            bool flat = false;
            for (size_t j = g.begin; j < g.end; ++j) {
                const VectorLine& l = shown_[j];
                x0 = std::min({x0, l.x0, l.x1});
                x1 = std::max({x1, l.x0, l.x1});
                y0 = std::min({y0, l.y0, l.y1});
                y1 = std::max({y1, l.y0, l.y1});
                if (std::fabs(l.y1 - l.y0) < 0.5f && std::fabs(l.x1 - l.x0) >= 6.0f) flat = true;
            }
            if (flat && x1 - x0 <= 300.0f && y1 - y0 <= 60.0f) pads_.push_back({g.begin, g.end}); // (wider in the close view)
        }
        // The game blinks the landing sites (their multiplier and their
        // line) on and off; the pad's line stays in the relief. Each pad is
        // kept as a line of an object of the relief (its number of lines,
        // the place from its start, which moves with it when the close view
        // scrolls): while the sites are off, those lines are the pads.
        auto flat = [&](const VectorLine& l) { return std::fabs(l.y1 - l.y0) < 0.5f && std::fabs(l.x1 - l.x0) >= 6.0f; };
        auto left = [](const VectorLine& l) { return std::min(l.x0, l.x1); };
        pad_lines_.clear();
        for (const auto& [begin, end] : pads_) {
            // The pad: the group's longest flat line that is also in the
            // relief (the multiplier's strokes are not).
            auto in_relief = [&](const VectorLine& p) {
                for (const auto& [gb, ge] : ground_)
                    for (size_t k = gb; k < ge; ++k)
                        if (flat(shown_[k]) && std::fabs(left(shown_[k]) - left(p)) <= 1.0f && std::fabs(shown_[k].y0 - p.y0) <= 1.0f)
                            return true;
                return false;
            };
            size_t j = end;
            for (size_t k = begin; k < end; ++k)
                if (flat(shown_[k]) && (j == end || std::fabs(shown_[k].x1 - shown_[k].x0) > std::fabs(shown_[j].x1 - shown_[j].x0)) &&
                    in_relief(shown_[k]))
                    j = k;
            if (j == end) continue;
            const VectorLine& p = shown_[j];
            const float len = std::fabs(p.x1 - p.x0);
            pad_lines_.push_back({j, left(p), left(p) + len, p.y0});
            for (const auto& [gb, ge] : ground_)
                for (size_t k = gb; k < ge; ++k) {
                    const VectorLine& l = shown_[k];
                    if (!flat(l) || std::fabs(left(l) - left(p)) > 1.0f || std::fabs(l.y0 - p.y0) > 1.0f) continue;
                    const PadMemo m{left(p) - shown_[gb].x0, p.y0 - shown_[gb].y0, len, ge - gb};
                    if (std::none_of(pad_memo_.begin(), pad_memo_.end(), [&](const PadMemo& o) {
                            return o.lines == m.lines && std::fabs(o.x - m.x) < 1.0f && std::fabs(o.y - m.y) < 1.0f;
                        })) {
                        if (pad_memo_.size() >= 16) pad_memo_.erase(pad_memo_.begin()); // the oldest
                        pad_memo_.push_back(m);
                    }
                }
        }
        if (pads_.empty())
            for (const PadMemo& m : pad_memo_)
                for (const auto& [gb, ge] : ground_)
                    for (size_t k = gb; k < ge && ge - gb == m.lines; ++k) {
                        const VectorLine& l = shown_[k];
                        if (flat(l) && std::fabs(left(l) - shown_[gb].x0 - m.x) < 1.0f && std::fabs(l.y0 - shown_[gb].y0 - m.y) < 1.0f) {
                            pad_lines_.push_back({k, shown_[gb].x0 + m.x, shown_[gb].x0 + m.x + m.len, shown_[gb].y0 + m.y});
                            break;
                        }
                    }
    }

    if (fresh) {
        find_ground();
        move_camera();
    }
    // The flame: as strong as the lever, a new flicker each frame.
    f.level_before = f.level;
    f.level = f.found ? std::max(float(lever_) / 254.0f, 0.1f) : std::max(0.0f, f.level - 0.35f);
    f.len_before = f.len;
    f.wob_before = f.wob;
    const float r = fx_random();
    f.len = r < 0.15f ? 0.3f + 0.25f * fx_random() : 0.65f + 0.35f * fx_random();
    f.wob = (fx_random() - 0.5f) * 2.0f;
    f.side = fx_random();
    // The lander's own speed (picture units a frame), given to what it throws.
    float vx = 0.0f, vy = 0.0f;
    if (go_frame_before_ + 1 == go_frame_) {
        vx = float(int(place_.x) - int(place_before_.x)) / 64.0f;
        vy = -float(int(place_.y) - int(place_before_.y)) / 64.0f;
        if (std::fabs(vx) > 12.0f || std::fabs(vy) > 12.0f) vx = vy = 0.0f; // a new view
    }
    if (f.found && f.level > 0.05f) {
        // From the nozzle where it is drawn.
        Flame n = f;
        if (smoothed_) turn_flame(n, turn_);
        const float s = f.scale;
        const int count = fx_random() < 0.35f + 0.6f * f.level ? (fx_random() < f.level ? 2 : 1) : 0;
        for (int i = 0; i < count; ++i) {
            const float mx = (n.ax + n.bx) / 2.0f, my = (n.ay + n.by) / 2.0f;
            const float back = (8.0f + 16.0f * f.level) * s * (0.5f + 0.5f * fx_random());
            const float across = (fx_random() - 0.5f) * 5.0f * s;
            const float speed = (1.5f + 2.5f * fx_random()) * s, spread = (fx_random() - 0.5f) * 1.2f * s;
            int life = 6 + int(8.0f * fx_random());
            // Near the ground, they stop on it (the dust flies from there).
            if (dust && f.ground >= 0.0f) {
                if (back >= f.ground) continue;
                life = std::min(life, 1 + int((f.ground - back) / speed));
            }
            sparks_.push_back({mx + n.fx * back - n.fy * across, my + n.fy * back + n.fx * across,
                               vx + n.fx * speed - n.fy * spread, vy + n.fy * speed + n.fx * spread, 0.02f * s, 0, life,
                               kExhaustColor, true, false});
        }
    }

    if (dust && f.found && f.level > 0.05f && (phase & 0xC0) == 0x40) raise_dust(vx, vy);

    // The crash.
    Crash& c = crash_;
    if ((fx_phase_ & 0x40) && (phase & 0x80) && (sound_.latch() & 0x08) && !c.on) {
        c = Crash{};
        c.on = true;
        c.scale = f.scale;
        c.x = float(place_.x) / 64.0f - float(kLeftX);
        c.y = float(kTopY) - float(place_.y) / 64.0f;
        // Sparks, thrown up and out, falling back in the moon's gravity.
        for (int i = 0; i < 40; ++i) {
            const float a = -kPi - 0.35f + (kPi + 0.7f) * fx_random();
            const float speed = (1.0f + 3.6f * fx_random()) * c.scale;
            sparks_.push_back({c.x, c.y, std::cos(a) * speed, std::sin(a) * speed, 0.07f * c.scale, 0,
                               30 + int(45.0f * fx_random()), 0, true, true});
        }
    } else if (!(phase & 0x80)) {
        c.on = false;
    }
    fx_phase_ = phase;
    if (!c.on) return;
    ++c.age;
    ++c.since;
    if (fresh) {
        c.begin = c.end = 0;
        const int lx = place_.x >> 6, ly = place_.y >> 6;
        for (const Group& g : groups_of(shown_))
            if (g.x == lx && g.y == ly) {
                c.begin = g.begin;
                c.end = g.end;
            }
        const VectorList debris(shown_.begin() + std::ptrdiff_t(c.begin), shown_.begin() + std::ptrdiff_t(c.end));
        bool moved = debris.size() != c.now.size();
        for (size_t k = 0; !moved && k < debris.size(); ++k)
            moved = debris[k].x0 != c.now[k].x0 || debris[k].y0 != c.now[k].y0 || debris[k].x1 != c.now[k].x1 ||
                    debris[k].y1 != c.now[k].y1;
        if (c.age == 1) {
            c.now = debris; // as it broke up
            c.since = 0;
        } else if (moved) {
            c.before = std::move(c.now);
            c.now = debris;
            c.period = std::clamp(c.since, 2, 4);
            c.since = 0;
        }
    }
    // The debris smoulder: embers left behind them for a while.
    if (c.age < 150 && !c.now.empty()) {
        for (int i = 0; i < 2; ++i) {
            if (fx_random() > 1.0f - float(c.age) / 150.0f) continue;
            const VectorLine& l = c.now[size_t(fx_random() * float(c.now.size())) % c.now.size()];
            const float t = fx_random();
            sparks_.push_back({l.x0 + (l.x1 - l.x0) * t, l.y0 + (l.y1 - l.y0) * t, (fx_random() - 0.5f) * 0.4f,
                               -0.2f * fx_random(), 0.0f, 0, 10 + int(14.0f * fx_random()), 0, false, true});
        }
    }
}

void LunarLander::colorize(VectorList& lines) const {
    if (!colors) return;
    auto ok = [&](size_t j) { return j < lines.size() && j < shown_.size() && lines[j].origin == shown_[j].origin; };
    for (const auto& [begin, end] : pads_)
        for (size_t j = begin; j < end; ++j)
            if (ok(j)) paint(lines[j], kPadColor);
    if (crash_.on) {
        const uint32_t rgb = ember(float(crash_.age) / 160.0f);
        for (size_t j = crash_.begin; j < crash_.end; ++j)
            if (ok(j)) paint(lines[j], rgb);
        return;
    }
    for (size_t j = flame_.begin; j < flame_.end; ++j) {
        if (!ok(j)) continue;
        if (flame_.found && (j == flame_.game_a || j == flame_.game_b)) paint(lines[j], kFlameColor); // the game's flame
        else paint(lines[j], j < cabin_ ? kCabinColor : kStageColor);
    }
}

namespace {
// A spark where it is between the last two frames: a short streak along
// its way or a dot, fading.
void draw_spark(VectorList& lines, float x, float y, float vx, float vy, bool streak, float k, VectorLine*& last) {
    const float t = 0.9f;
    if (streak) lines.push_back({x - vx * t, y - vy * t, x, y, 0.3f + 0.6f * k, 0xFFFFFF, 0});
    else lines.push_back({x, y, x, y, 0.25f + 0.55f * k, 0xFFFFFF, 0});
    last = &lines.back();
}
} // namespace

// The flame's nozzle and way, turned about the lander's place.
void LunarLander::turn_flame(Flame& f, float turn) const {
    if (turn == 0.0f) return;
    const float cx = float((place_.x >> 6) - kLeftX), cy = float(kTopY - (place_.y >> 6));
    const float c = std::cos(turn), s = std::sin(turn);
    auto put = [&](float& x, float& y, float ox, float oy) {
        const float px = x - ox, py = y - oy;
        x = ox + px * c - py * s;
        y = oy + px * s + py * c;
    };
    put(f.ax, f.ay, cx, cy);
    put(f.bx, f.by, cx, cy);
    put(f.fx, f.fy, 0.0f, 0.0f);
}

void LunarLander::add_thrust_flame(VectorList& lines, float alpha) const {
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    for (const Spark& s : sparks_) {
        if (s.crash || s.dust) continue;
        const float t = alpha - 1.0f, k = 1.0f - (float(s.age) + alpha) / float(s.life);
        if (k <= 0.0f) continue;
        VectorLine* l = nullptr;
        draw_spark(lines, s.x + s.vx * t, s.y + s.vy * t, s.vx, s.vy, s.streak, k, l);
        paint(*l, s.rgb);
    }
    if (!flame_.found || flame_.end > shown_.size() || flame_.end > lines.size() || flame_.game_b >= lines.size()) return;
    // The lander's lines may be moved and turned (smooth motion): the same here.
    if (lines[flame_.begin].origin != shown_[flame_.begin].origin) return;
    Flame f = flame_;
    const VectorLine& drawn = lines[f.begin];
    const VectorLine& own = shown_[f.begin];
    const bool moved = drawn.x0 != own.x0 || drawn.y0 != own.y0 || drawn.x1 != own.x1 || drawn.y1 != own.y1;
    if (moved) turn_flame(f, moved_.turn);
    const float dx = moved ? moved_.dx : 0.0f, dy = moved ? moved_.dy : 0.0f;
    const float level = f.level_before + (f.level - f.level_before) * alpha;
    if (level <= 0.0f) return;
    lines[f.game_a].intensity = 0.0f;
    lines[f.game_b].intensity = 0.0f;
    const uint32_t origin = shown_[f.begin].origin;
    const float ax = f.ax + dx, ay = f.ay + dy, bx = f.bx + dx, by = f.by + dy;
    const float mx = (ax + bx) / 2.0f, my = (ay + by) / 2.0f;
    const float half = std::hypot(bx - ax, by - ay) / 2.0f;
    const float sx = -f.fy, sy = f.fx; // across the flame
    // The flicker jumps from frame to frame, as a flame does.
    const float shape = alpha < 0.5f ? f.len_before : f.len, wob = alpha < 0.5f ? f.wob_before : f.wob;
    float len = (8.0f + 24.0f * level) * f.scale * (0.8f + 0.35f * shape);
    // Flattened on the ground it blows on (the dust flies from there).
    if (dust && f.ground >= 0.0f) len = std::min(len, std::max(f.ground, 2.0f * f.scale));
    auto line = [&](float x0, float y0, float x1, float y1, float i, uint32_t rgb) {
        lines.push_back({x0, y0, x1, y1, i * std::min(1.0f, 0.4f + level), 0xFFFFFF, origin});
        paint(lines.back(), rgb);
    };
    auto at = [&](float out, float across) {
        return std::pair<float, float>{mx + f.fx * out + sx * across, my + f.fy * out + sy * across};
    };
    // The outer flame: from each side of the nozzle, out and in to a tip that sways.
    const float side = half * 1.25f, sway = 0.25f * half * wob;
    const auto p1 = at(len * 0.35f, side + sway), p2 = at(len * 0.35f, -side + sway);
    const auto tip = at(len, 0.5f * half * wob);
    // The nozzle's sides, whichever way the V was drawn.
    const bool a_first = (ax - mx) * sx + (ay - my) * sy > 0.0f;
    const float px = a_first ? ax : bx, py = a_first ? ay : by, qx = a_first ? bx : ax, qy = a_first ? by : ay;
    line(px, py, p1.first, p1.second, 0.9f, kFlameColor);
    line(p1.first, p1.second, tip.first, tip.second, 0.9f, kFlameColor);
    line(tip.first, tip.second, p2.first, p2.second, 0.9f, kFlameColor);
    line(p2.first, p2.second, qx, qy, 0.9f, kFlameColor);
    // The hot core: shorter, nearly white.
    const auto c1 = at(0.0f, half * 0.5f), c2 = at(0.0f, -half * 0.5f);
    const auto core = at(len * 0.5f, 0.2f * half * wob);
    line(c1.first, c1.second, core.first, core.second, 1.0f, kCoreColor);
    line(core.first, core.second, c2.first, c2.second, 1.0f, kCoreColor);
    // Now and then a tongue licks out on one side.
    if (f.side > 0.55f) {
        const bool left = f.side > 0.78f;
        const auto t1 = at(len * 0.7f, (left ? 1.0f : -1.0f) * half * 1.9f);
        line(left ? px : qx, left ? py : qy, t1.first, t1.second, 0.6f, kTongueColor);
    }
}

void LunarLander::add_crash(VectorList& lines, float alpha) const {
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    const Crash& c = crash_;
    for (const Spark& s : sparks_) {
        if (!s.crash) continue;
        const float t = alpha - 1.0f, u = (float(s.age) + alpha) / float(s.life);
        if (u >= 1.0f) continue;
        VectorLine* l = nullptr;
        draw_spark(lines, s.x + s.vx * t, s.y + s.vy * t, s.vx, s.vy, s.streak, 1.0f - u, l);
        paint(*l, ember(u));
        l->burst = true;
    }
    if (!c.on) return;
    const size_t first = lines.size();
    const float age = float(c.age) - 1.0f + alpha; // frames since the crash
    const float s = c.scale;
    // The debris glide on their straight lines between the game's steps.
    if (c.end <= shown_.size() && c.end <= lines.size() && c.begin < c.end && lines[c.begin].origin == shown_[c.begin].origin &&
        c.before.size() == c.now.size() && c.now.size() == c.end - c.begin) {
        for (size_t j = c.begin; j < c.end; ++j) lines[j].burst = true;
        // Each piece (a chain of joined lines, which the game turns as it
        // flies) as a whole: its centre's move.
        const float t = std::clamp(float(c.since) + alpha - 1.0f, -1.0f, float(c.period));
        const float limit = 16.0f * s;
        size_t k = 0;
        while (k < c.now.size()) {
            size_t e = k + 1;
            while (e < c.now.size() && same_place(c.now[e], c.now[e - 1].x1, c.now[e - 1].y1)) ++e;
            float mx = 0.0f, my = 0.0f;
            for (size_t j = k; j < e; ++j) {
                mx += (c.now[j].x0 + c.now[j].x1 - c.before[j].x0 - c.before[j].x1) / 2.0f;
                my += (c.now[j].y0 + c.now[j].y1 - c.before[j].y0 - c.before[j].y1) / 2.0f;
            }
            mx /= float(e - k);
            my /= float(e - k);
            if (std::fabs(mx) <= limit && std::fabs(my) <= limit) {
                const float ox = mx / float(c.period) * t, oy = my / float(c.period) * t;
                for (size_t j = k; j < e; ++j) {
                    VectorLine& l = lines[c.begin + j];
                    l.x0 += ox;
                    l.x1 += ox;
                    l.y0 += oy;
                    l.y1 += oy;
                }
            }
            k = e;
        }
    }
    // A flash: rays from the lander, out and gone in a few frames.
    if (age < 8.0f) {
        const float u = age / 8.0f;
        for (int i = 0; i < 12; ++i) {
            const float a = (float(i) + 0.5f * float(i % 2)) * 2.0f * kPi / 12.0f;
            const float r = (8.0f + 22.0f * u) * s * (i % 2 ? 0.6f : 1.0f);
            lines.push_back({c.x + std::cos(a) * r * 0.35f, c.y + std::sin(a) * r * 0.35f, c.x + std::cos(a) * r,
                             c.y + std::sin(a) * r, 1.0f - u, 0xFFFFFF, 0});
            paint(lines.back(), kFlashColor);
        }
    }
    // A ring of dust spreading over the ground, flattened.
    if (age < 24.0f) {
        const float u = age / 24.0f;
        const float r = (5.0f + 30.0f * (1.0f - (1.0f - u) * (1.0f - u))) * s;
        const float i = 0.7f * std::pow(1.0f - u, 1.5f);
        constexpr int kSides = 32;
        for (int k = 0; k < kSides; ++k) {
            const float a0 = float(k) * 2.0f * kPi / kSides, a1 = float(k + 1) * 2.0f * kPi / kSides;
            lines.push_back({c.x + std::cos(a0) * r, c.y + std::sin(a0) * r * 0.45f, c.x + std::cos(a1) * r,
                             c.y + std::sin(a1) * r * 0.45f, i, 0xFFFFFF, 0});
            paint(lines.back(), kDustColor);
        }
    }
    for (size_t j = first; j < lines.size(); ++j) lines[j].burst = true;
}

namespace {
// Where a ray (from x, y along dx, dy, a unit vector) first meets a segment,
// at most `reach` away: its distance, or -1.
float ray_hit(float x, float y, float dx, float dy, float reach, const VectorLine& l) {
    const float ex = l.x1 - l.x0, ey = l.y1 - l.y0;
    const float den = dx * ey - dy * ex;
    if (std::fabs(den) < 1e-6f) return -1.0f;
    const float wx = l.x0 - x, wy = l.y0 - y;
    const float t = (wx * ey - wy * ex) / den; // along the ray
    const float u = (wx * dy - wy * dx) / den; // along the segment
    return t >= 0.0f && t <= reach && u >= 0.0f && u <= 1.0f ? t : -1.0f;
}
} // namespace

void LunarLander::find_ground() {
    Flame& f = flame_;
    // Where the flame blows on the ground: from the nozzle along the flame,
    // the nearest line of the relief within reach.
    f.ground = -1.0f;
    if (!f.found) return;
    const float mx = (f.ax + f.bx) / 2.0f, my = (f.ay + f.by) / 2.0f;
    for (const auto& [begin, end] : ground_)
        for (size_t j = begin; j < end && j < shown_.size(); ++j) {
            const VectorLine& l = shown_[j];
            const float len = std::hypot(l.x1 - l.x0, l.y1 - l.y0);
            if (len < 1.0f) continue;
            const float d = ray_hit(mx, my, f.fx, f.fy, kDustReach * f.scale, l);
            if (d >= 0.0f && (f.ground < 0.0f || d < f.ground)) {
                f.ground = d;
                f.gx = (l.x1 - l.x0) / len;
                f.gy = (l.y1 - l.y0) / len;
            }
        }
}

void LunarLander::raise_dust(float vx, float vy) {
    const Flame& f = flame_;
    if (f.ground < 0.0f) return;
    const float mx = (f.ax + f.bx) / 2.0f, my = (f.ay + f.by) / 2.0f;
    const float reach = kDustReach * f.scale, best = f.ground, tx = f.gx, ty = f.gy;
    // The closer and the harder the push, the more dust, thrown farther.
    const float strength = f.level * (1.0f - best / reach);
    const float hx = mx + f.fx * best, hy = my + f.fy * best;
    const float s = f.scale;
    const int count = int(strength * 9.0f + fx_random());
    for (int i = 0; i < count; ++i) {
        const float way = fx_random() < 0.5f ? -1.0f : 1.0f;
        const float speed = (0.6f + 2.6f * fx_random()) * s * (0.5f + strength);
        const float lift = (0.1f + 0.6f * fx_random()) * s * (0.4f + strength);
        // Along the ground, either way, and up from it (against the flame).
        const float along = (fx_random() - 0.5f) * 6.0f * s;
        sparks_.push_back({hx + tx * along, hy + ty * along, tx * speed * way - f.fx * lift + vx * 0.1f,
                           ty * speed * way - f.fy * lift + vy * 0.1f, 0.035f * s, 0, 16 + int(26.0f * fx_random()),
                           fx_random() < 0.5f ? kDustColor : kGroundDustColor, fx_random() < 0.3f, false, true});
    }
}

void LunarLander::add_scenery(VectorList& lines, float alpha, double time) const {
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    const float t = float(std::fmod(time, 3600.0));
    auto ok = [&](size_t j) { return j < lines.size() && j < shown_.size() && lines[j].origin == shown_[j].origin; };
    // The stars, behind the relief: hidden where a line of it passes above.
    if (stars) {
        std::vector<VectorLine> relief; // (copies: the stars are added to `lines`)
        for (const auto& [begin, end] : ground_)
            for (size_t j = begin; j < end; ++j)
                if (ok(j) && std::fabs(lines[j].x1 - lines[j].x0) >= 0.5f) relief.push_back(lines[j]);
        const float cx = cam_x_before_ + (cam_x_ - cam_x_before_) * alpha, cy = cam_y_before_ + (cam_y_ - cam_y_before_) * alpha;
        const float w = float(kScreenWidth), h = float(kScreenHeight);
        auto hidden_at = [&](float x, float y) {
            for (const VectorLine& l : relief) {
                const float lo = std::min(l.x0, l.x1), hi = std::max(l.x0, l.x1);
                if (x < lo || x > hi) continue;
                if (l.y0 + (l.y1 - l.y0) * (x - l.x0) / (l.x1 - l.x0) < y + 4.0f) return true;
            }
            return false;
        };
        // The game's own stars (an object of dots only) go
        // on the nearest layer: they glide with it.
        const int lx = place_.x >> 6, ly = place_.y >> 6;
        for (const Group& g : groups_of(shown_)) {
            if ((g.x == lx && g.y == ly) || g.end - g.begin < 2) continue;
            bool dots = true;
            for (size_t j = g.begin; j < g.end && dots; ++j)
                dots = shown_[j].x0 == shown_[j].x1 && shown_[j].y0 == shown_[j].y1;
            if (!dots) continue;
            for (size_t j = g.begin; j < g.end; ++j) {
                if (!ok(j)) continue;
                VectorLine& d = lines[j];
                float x = std::fmod(shown_[j].x0 - cx * kLayerSpeed[2], w), y = std::fmod(shown_[j].y0 - cy * kLayerSpeed[2], h);
                if (x < 0.0f) x += w;
                if (y < 0.0f) y += h;
                d.x0 = d.x1 = x;
                d.y0 = d.y1 = y;
                if (y < 108.0f || hidden_at(x, y)) d.intensity = 0.0f;
            }
        }
        for (const Star& base : stars_) {
            // Its place on its layer, wrapped around the picture, below the texts.
            Star st = base;
            st.x = std::fmod(base.x - cx * kLayerSpeed[base.layer], w);
            st.y = std::fmod(base.y - cy * kLayerSpeed[base.layer], h);
            if (st.x < 0.0f) st.x += w;
            if (st.y < 0.0f) st.y += h;
            if (st.y < 108.0f || st.x < 4.0f || st.x > w - 4.0f) continue;
            if (hidden_at(st.x, st.y)) continue;
            const float twinkle = 0.65f + 0.35f * std::sin(t * st.speed + st.phase);
            lines.push_back({st.x, st.y, st.x, st.y, st.light * twinkle, 0xFFFFFF, 0});
            paint(lines.back(), st.rgb);
        }
    }
    // The landing sites: a glow rising from each pad, beacons at its ends,
    // the multiplier pulsing.
    if (pads_glow) {
        const float pulse = 0.5f + 0.5f * std::sin(t * 2.0f * kPi / 1.8f);
        // The multipliers.
        for (const auto& [begin, end] : pads_)
            for (size_t j = begin; j < end; ++j)
                if (ok(j) && !(std::fabs(lines[j].y1 - lines[j].y0) < 0.5f && std::fabs(lines[j].x1 - lines[j].x0) >= 14.0f)) // (not the pad)
                    lines[j].intensity = std::min(1.0f, lines[j].intensity * (0.85f + 0.3f * pulse));
        for (const PadLine& p : pad_lines_) {
            if (!ok(p.anchor)) continue;
            // (Moved with its object by the smooth motion.)
            const float dx = lines[p.anchor].x0 - shown_[p.anchor].x0, dy = lines[p.anchor].y0 - shown_[p.anchor].y0;
            const float x0 = p.x0 + dx, x1 = p.x1 + dx, y = p.y + dy, best = x1 - x0;
            const float sc = std::clamp(best / 30.0f, 0.8f, 4.0f);
            // A soft column of light, as high as a quarter of the pad.
            const float height = std::clamp(best * 0.3f, 10.0f, 44.0f);
            constexpr int kLayers = 16;
            for (int k = 1; k <= kLayers; ++k) {
                const float u = float(k) / float(kLayers + 1);
                const float h = height * u;
                const float in = (x1 - x0) * 0.15f * u;
                const float i = 0.2f * std::pow(1.0f - u, 2.2f) * (0.55f + 0.45f * pulse);
                lines.push_back({x0 + in, y - h, x1 - in, y - h, i, 0xFFFFFF, 0});
                paint(lines.back(), kPadColor);
            }
            // The beacons, one after the other.
            const bool left_on = std::fmod(t, 1.2f) < 0.6f;
            for (int side = 0; side < 2; ++side) {
                const bool on = (side == 0) == left_on;
                const float bx = side == 0 ? x0 : x1, by = y - 1.5f * sc;
                lines.push_back({bx, by, bx, by, on ? 1.0f : 0.12f, 0xFFFFFF, 0});
                paint(lines.back(), kBeaconColor);
            }
        }
    }
    // The dust raised by the flame.
    for (const Spark& sp : sparks_) {
        if (!sp.dust) continue;
        const float dt = alpha - 1.0f, k = 1.0f - (float(sp.age) + alpha) / float(sp.life);
        if (k <= 0.0f) continue;
        VectorLine* l = nullptr;
        draw_spark(lines, sp.x + sp.vx * dt, sp.y + sp.vy * dt, sp.vx, sp.vy, sp.streak, k * 0.8f, l);
        l->intensity *= 0.75f;
        paint(*l, sp.rgb);
    }
    // Low fuel: the FUEL line (its word and its number, top left) blinks.
    if (fuel_alert && fuel_low()) {
        const bool on = std::fmod(t, 0.5f) < 0.25f;
        for (const Group& g : groups_of(shown_)) {
            if (g.y < 0x2C0 || g.y >= 0x400) continue; // the texts at the top
            for (size_t j = g.begin; j < g.end; ++j) {
                if (!ok(j)) continue;
                VectorLine& l = lines[j];
                if (std::min(l.y0, l.y1) < 72.0f || std::max(l.y0, l.y1) > 96.0f || std::max(l.x0, l.x1) > 450.0f) continue;
                if (colors) {
                    if (on) {
                        l.intensity = 1.0f;
                        paint(l, kAlertColor);
                    }
                } else {
                    l.intensity = on ? 1.0f : 0.3f;
                }
            }
        }
    }
}

} // namespace ae
