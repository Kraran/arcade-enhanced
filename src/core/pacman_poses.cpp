#include "core/pacman_poses.h"

#include "core/motion.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kEnergizerTile = 0x14;
constexpr double kTurnFrames = 4.0;  // Pac-Man's turn
constexpr double kFallFrames = 10.0; // facing up, when caught
constexpr double kLookFrames = 6.0;  // the ghosts' eyes
constexpr double kFadeFrames = 5.0;  // the energizers

double part(double t, double t0, double dur) { return std::clamp((t - t0) / dur, 0.0, 1.0); }

double wrap(double a) {
    while (a > kPi) a -= 2 * kPi;
    while (a <= -kPi) a += 2 * kPi;
    return a;
}

bool eyes_only(int colour) { return colour == 0x19; }

// How deep each point of the k times finer grid is inside the lit pixels
// (negative outside), in pixels.
std::vector<float> depth(const std::array<uint8_t, 256>& px, int k) {
    const int n = 16 * k;
    std::vector<float> d(size_t(n) * size_t(n));
    auto lit = [&](int x, int y) { return x >= 0 && y >= 0 && x < 16 && y < 16 && px[size_t(y * 16 + x)]; };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const double fx = (x + 0.5) / k, fy = (y + 0.5) / k;
            const bool in = lit(x / k, y / k);
            double best = 1e9;
            for (int j = -1; j <= 16; ++j)
                for (int i = -1; i <= 16; ++i) {
                    if (lit(i, j) == in) continue;
                    const double dx = std::max({i - fx, fx - i - 1, 0.0}), dy = std::max({j - fy, fy - j - 1, 0.0});
                    best = std::min(best, dx * dx + dy * dy);
                }
            d[size_t(y) * size_t(n) + size_t(x)] = float(in ? std::sqrt(best) : -std::sqrt(best));
        }
    return d;
}

} // namespace

void PacManPoses::reset() {
    pac_ = {};
    ghosts_ = {};
    death_.active = false;
    energizers_.clear();
    bites_ = turns_ = skirts_ = looks_ = fades_ = deaths_ = 0;
}

// Pac-Man's pictures: 2C and 2E the mouth wide and half open to the right
// (flipped: to the left), 2D and 2F downwards (flipped: up), 30 closed, 34
// the first of the death, 2D upwards 3 lines higher. Angles clockwise from
// the right, the lines going down.
bool PacManPoses::look_of(int code, int flips, Look& l) {
    const bool up = flips & 1, left = flips & 2;
    l = {0, 7.5, 7.5, -1};
    switch (code) {
    case 0x2C:
    case 0x2E:
        if (up) return false;
        if (left) l.axis = kPi, l.cx = 8.5;
        l.mouth = code == 0x2C ? 0 : 1;
        return true;
    case 0x2D:
    case 0x2F:
        if (left) return false;
        l.axis = kPi / 2;
        if (up) l.axis = -kPi / 2, l.cy = 8.5;
        l.mouth = code == 0x2D ? 2 : 3;
        return true;
    case 0x30:
        if (up) return false;
        if (left) l.cx = 8.5;
        return true;
    case 0x34:
        if (flips) return false;
        l.axis = -kPi / 2;
        l.cy = 5.5;
        l.mouth = 2;
        return true;
    default: return false;
    }
}

// The left eye's white (4 x 5, without its corners) and its pupil (2 x 2),
// by the way the ghost looks: right, down, left, up. The other eye is 6
// pixels to the right.
std::array<double, 4> PacManPoses::eyes_of(int way) {
    static constexpr std::array<std::array<double, 4>, 4> kEyes = {{
        {4, 4, 6, 6},
        {3, 5, 4, 8},
        {2, 4, 2, 6},
        {3, 2, 4, 2},
    }};
    return kEyes[size_t(way & 3)];
}

void PacManPoses::learn(const PacMan& p) {
    learnt_ = true;
    std::array<uint32_t, 256> a{}, b{};
    const auto lit = [](uint32_t v) { return uint8_t(v != kClear); };

    // Pac-Man: the closed disc, and each mouth measured on its picture.
    p.picture_upright(0x30, 0, 9, a.data(), kClear);
    for (size_t i = 0; i < 256; ++i) disc_[i] = lit(a[i]);
    mouths_.assign(4, Mouth{});
    for (int m = 0; m < 4; ++m) {
        static constexpr int kCodes[4] = {0x2C, 0x2E, 0x2D, 0x2F};
        Look l;
        look_of(kCodes[m], 0, l);
        p.picture_upright(kCodes[m], 0, 9, a.data(), kClear);
        const bool down = kCodes[m] & 1;
        Mouth& mouth = mouths_[size_t(m)];
        for (int c = 0; c < kSlices; ++c) {
            int gap = 0, left = 0;
            for (int i = 0; i < 16; ++i) {
                const size_t px = size_t(down ? (c + 1) * 16 + i : i * 16 + c + 1);
                (a[px] != kClear ? left : gap) += disc_[px];
            }
            mouth[size_t(c)] = gap / 2.0;
            // Nothing left of the slice: the lips' line goes on, past the disc.
            if (!left && gap && c > 0) mouth[size_t(c)] = std::max(gap / 2.0, mouth[size_t(c) - 1] + 1.0);
        }
    }
    pac_known_ = true;
    static constexpr int kPictures[][2] = {{0x2C, 0}, {0x2C, 2}, {0x2D, 0}, {0x2D, 1}, {0x2E, 0}, {0x2E, 2},
                                           {0x2F, 0}, {0x2F, 1}, {0x30, 0}, {0x30, 2}, {0x34, 0}};
    const Pac kept = pac_;
    Picture drawn;
    for (const auto& [code, flips] : kPictures) {
        Look l;
        look_of(code, flips, l);
        pac_ = {};
        pac_.colour = 1;
        if (l.mouth >= 0) pac_.from = pac_.to = mouths_[size_t(l.mouth)];
        pac_.a0 = pac_.a1 = l.axis;
        pac_.cx0 = pac_.cx1 = l.cx;
        pac_.cy0 = pac_.cy1 = l.cy;
        draw_pacman(0.0, 4, drawn);
        p.picture_upright(code, flips, 9, a.data(), kClear);
        int wrong = 0, total = 0;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const bool want = a[size_t(y / 4 * 16 + x / 4)] != kClear, got = drawn[size_t(y * 64 + x)] != kClear;
                wrong += want != got;
                total += want;
            }
        if (total < 40 * 16 || wrong * 12 > total) pac_known_ = false;
    }
    pac_ = kept;

    // The ghosts: the body is what 20 and its pictures light under the eyes.
    p.picture_upright(0x20, 0, 1, a.data(), kClear);
    p.picture_upright(0x21, 0, 1, b.data(), kClear);
    for (size_t i = 0; i < 256; ++i) body_[i] = i < 13 * 16 ? lit(a[i]) : uint8_t(0);
    for (size_t h = 0; h < 2; ++h)
        for (size_t c = 0; c < 16; ++c) {
            const auto& px = h ? b : a;
            hem_[h][c] = uint8_t(lit(px[13 * 16 + c]) + lit(px[14 * 16 + c]));
        }
    ghosts_known_ = std::count(body_.begin(), body_.end(), uint8_t(1)) > 100;
    const Ghost kept_ghost = ghosts_[0];
    for (int code : {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x1C, 0x1D})
        for (int colour : {0x01, 0x19, 0x11}) {
            if ((code < 0x20) != (colour == 0x11)) continue;
            Ghost& g = ghosts_[0];
            g = {};
            g.code = code;
            g.colour = colour;
            p.picture_upright(code, 0, colour, g.pic.data(), kClear);
            for (size_t c = 0; c < 16; ++c) g.from[c] = g.to[c] = hem_[size_t(code & 1)][c];
            g.eyes0 = g.eyes1 = eyes_of((code - 0x20) >> 1);
            draw_ghost(0, 0.0, 1, drawn);
            if (!std::equal(drawn.begin(), drawn.end(), g.pic.begin())) ghosts_known_ = false;
        }
    ghosts_[0] = kept_ghost;
}

PacManPoses::Mouth PacManPoses::mouth_at(double t, bool turning) const {
    const double u = part(t, pac_.m0, pac_.mdur);
    Mouth m;
    for (size_t r = 0; r < size_t(kSlices); ++r) m[r] = pac_.from[r] + (pac_.to[r] - pac_.from[r]) * u;
    if (pac_.about && turning) {
        const double shut = std::fabs(1.0 - 2.0 * part(t, pac_.t0, pac_.tdur));
        for (double& a : m) a *= shut;
    }
    return m;
}

double PacManPoses::axis_at(double t) const {
    const double u = part(t, pac_.t0, pac_.tdur);
    if (pac_.about) return u < 0.5 ? pac_.a0 : pac_.a1;
    return pac_.a0 + wrap(pac_.a1 - pac_.a0) * u;
}

void PacManPoses::centre_at(double t, double& x, double& y) const {
    // Over the longer of the two: a new way moves the disc by a pixel.
    const double u = std::min(part(t, pac_.m0, pac_.mdur), part(t, pac_.t0, pac_.tdur));
    x = pac_.cx0 + (pac_.cx1 - pac_.cx0) * u;
    y = pac_.cy0 + (pac_.cy1 - pac_.cy0) * u;
}

void PacManPoses::draw_pacman(double t, int k, Picture& out) const {
    const int n = 16 * k;
    out.assign(size_t(n) * size_t(n), kClear);
    const Mouth m = mouth_at(t);
    const double axis = axis_at(t), ca = std::cos(axis), sa = std::sin(axis);
    // The lips are the game's stairs along the four ways, straight between.
    const double straight = std::min(1.0, 2.0 * std::fabs(std::sin(2.0 * axis)));
    double cx, cy;
    centre_at(t, cx, cy);
    // The disc is the closed picture's, moved by whole steps of the fine grid.
    const int ox = int(std::lround((cx - 7.5) * k)), oy = int(std::lround((cy - 7.5) * k));
    cx = 7.5 + double(ox) / k;
    cy = 7.5 + double(oy) / k;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const int sx = x - ox, sy = y - oy;
            if (sx < 0 || sy < 0 || sx >= n || sy >= n || !disc_[size_t(sy / k * 16 + sx / k)]) continue;
            const double dx = (x + 0.5) / k - cx, dy = (y + 0.5) / k - cy;
            const double along = std::clamp(dx * ca + dy * sa + kSlices / 2.0, 0.0, kSlices - 1e-6);
            double gap = m[size_t(along)];
            if (straight > 1e-6) {
                const double mid = std::clamp(along - 0.5, 0.0, kSlices - 1.0);
                const size_t i = size_t(mid), j = std::min(i + 1, size_t(kSlices) - 1);
                gap += (m[i] + (m[j] - m[i]) * (mid - double(i)) - gap) * straight;
            }
            if (std::fabs(dy * ca - dx * sa) < gap) continue; // in the mouth
            out[size_t(y) * size_t(n) + size_t(x)] = pac_.colour;
        }
}

std::array<double, 16> PacManPoses::hem_at(const Ghost& g, double t) const {
    const double u = part(t, g.s0, g.sdur);
    std::array<double, 16> h;
    for (size_t c = 0; c < 16; ++c) h[c] = g.from[c] + (g.to[c] - g.from[c]) * u;
    return h;
}

std::array<double, 4> PacManPoses::eyes_at(const Ghost& g, double t) const {
    const double u = part(t, g.e0, kLookFrames);
    std::array<double, 4> e;
    for (size_t i = 0; i < 4; ++i) e[i] = g.eyes0[i] + (g.eyes1[i] - g.eyes0[i]) * u;
    return e;
}

void PacManPoses::draw_ghost(int gi, double t, int k, Picture& out) const {
    const Ghost& g = ghosts_[size_t(gi)];
    const int n = 16 * k;
    out.assign(size_t(n) * size_t(n), kClear);
    const bool eyes = g.code >= 0x20, bare = eyes && eyes_only(g.colour);
    const auto hem = hem_at(g, t);
    const uint32_t skin = g.pic[12 * 16 + 7]; // under the eyes and the mouth
    if (!bare)
        for (int y = 0; y < 15 * k; ++y)
            for (int x = 0; x < n; ++x) {
                const size_t c = size_t(x / k), px = size_t(y / k * 16) + c;
                if (y / k >= 13 ? y - 13 * k < int(std::lround(hem[c] * k)) : body_[px] != 0)
                    out[size_t(y) * size_t(n) + size_t(x)] = eyes || y / k >= 13 ? skin : g.pic[px];
            }
    if (!eyes) return;
    // The colours as the picture has them: the white's middle line on its
    // side, the pupil's first pixel.
    const auto now = eyes_of((g.code - 0x20) >> 1);
    const auto at = [&](double x, double y) { return g.pic[size_t(int(y) * 16 + int(x))]; };
    const uint32_t pupil = at(now[2], now[3]);
    const uint32_t white = at(now[2] > now[0] ? now[0] : now[0] + 3, now[1] + 2);
    const auto e = eyes_at(g, t);
    const int wx = int(std::lround(e[0] * k)), wy = int(std::lround(e[1] * k));
    const int px0 = int(std::lround(e[2] * k)), py0 = int(std::lround(e[3] * k));
    for (int second = 0; second < 2; ++second) {
        const int side = second * 6 * k;
        const auto put = [&](int x, int y, uint32_t c) {
            x += side;
            if (x >= 0 && y >= 0 && x < n && y < n) out[size_t(y) * size_t(n) + size_t(x)] = c;
        };
        for (int y = 0; y < 5 * k; ++y)
            for (int x = 0; x < 4 * k; ++x)
                if ((y / k > 0 && y / k < 4) || (x / k > 0 && x / k < 3)) put(wx + x, wy + y, white);
        for (int y = 0; y < 2 * k; ++y)
            for (int x = 0; x < 2 * k; ++x) put(px0 + x, py0 + y, pupil);
    }
}

void PacManPoses::draw_death(double t, int k, Picture& out) {
    const int n = 16 * k;
    const double u = part(t, death_.t0, death_.dur);
    out.assign(size_t(n) * size_t(n), kClear);
    if (!death_.dots.empty()) {
        uint32_t c = death_.colour;
        if (death_.out) {
            c = 0;
            for (int sh = 0; sh < 24; sh += 8) c |= uint32_t(std::lround((death_.colour >> sh & 255) * (1.0 - u))) << sh;
        }
        for (const Death::Dot& d : death_.dots) {
            const int x0 = int(std::lround((d.fx + (d.tx - d.fx) * u) * k)), y0 = int(std::lround((d.fy + (d.ty - d.fy) * u) * k));
            for (int y = std::max(y0, 0); y < std::min(y0 + k, n); ++y)
                for (int x = std::max(x0, 0); x < std::min(x0 + k, n); ++x) out[size_t(y) * size_t(n) + size_t(x)] = c;
        }
        return;
    }
    if (death_.k != k) {
        death_.dfrom = depth(death_.from, k);
        death_.dto = depth(death_.to, k);
        death_.k = k;
    }
    for (size_t i = 0; i < out.size(); ++i)
        if (death_.dfrom[i] * (1.0 - u) + death_.dto[i] * u > 0) out[i] = death_.colour;
}

void PacManPoses::update(const PacMan& p, const PacMan::Sprites& s, const std::array<int, 8>& who,
                         const std::array<bool, 8>& goes_on) {
    if (!learnt_) learn(p);
    const uint64_t f = p.frame_count();
    const double before = double(f) - 1.0;

    for (int slot = 0; slot < 8; ++slot) {
        const int c = who[size_t(slot)], code = s.code(slot), flips = s.attr[size_t(slot) * 2] & 3, colour = s.colour(slot);
        const bool on = goes_on[size_t(slot)];
        if (c == 5) {
            Look l;
            const bool dying = code >= PacMan::kDeathFirstCode && code <= PacMan::kDeathLastCode && p.peek(PacMan::kDeath) != 0;
            const bool known = pac_known_ && look_of(code, flips, l) && (code != 0x34 || dying);
            const bool was_dying = pac_.code >= PacMan::kDeathFirstCode && pac_.code <= PacMan::kDeathLastCode;
            std::array<uint32_t, 256> img{};
            p.sprite_upright(slot, img.data(), kClear);
            const auto first = std::find_if(img.begin(), img.end(), [](uint32_t v) { return v != kClear; });
            // The death: from the second of its pictures.
            if (code != pac_.code || flips != pac_.flips) {
                if (dying && was_dying && on && code == pac_.code + 1 && (first != img.end() || code == 0x3F)) {
                    Death d;
                    d.active = true;
                    d.from_code = pac_.code;
                    d.to_code = code;
                    d.out = first == img.end();
                    d.colour = d.out ? pac_.colour : *first;
                    d.t0 = before;
                    // The first picture stays longer; the others hold the pace of the last.
                    d.dur = code == PacMan::kDeathFirstCode + 1 ? 8.0 : double(std::clamp<uint64_t>(f - death_step_, 4, 15));
                    std::array<uint32_t, 256> last{};
                    p.picture_upright(pac_.code, 0, colour, last.data(), kClear);
                    std::vector<std::pair<int, int>> a, b;
                    for (int y = 0; y < 16; ++y)
                        for (int x = 0; x < 16; ++x) {
                            const size_t i = size_t(y * 16 + x);
                            d.from[i] = last[i] != kClear;
                            d.to[i] = img[i] != kClear;
                            if (d.from[i]) a.push_back({x, y});
                            if (d.to[i]) b.push_back({x, y});
                        }
                    if (code == 0x3E && !a.empty()) { // the burst: dots, each from the nearest point left of Pac-Man
                        for (size_t j = 0; j < b.size(); ++j) {
                            // Spread along what is left, from its top to its bottom, as the dots are.
                            const auto& o = a[j * a.size() / b.size()];
                            d.dots.push_back({double(o.first), double(o.second), double(b[j].first), double(b[j].second)});
                        }
                    }
                    if (d.out) // the dots go on outwards, dying out
                        for (const auto& [x, y] : a) d.dots.push_back({double(x), double(y), x + (x - 7.0) * 0.4, y + (y - 10.5) * 0.4});
                    death_ = std::move(d);
                    death_step_ = f;
                    ++deaths_;
                } else {
                    death_.active = false;
                    if (dying) death_step_ = f;
                }
            }
            if (!known) {
                pac_.valid = false;
            } else if (!pac_.valid || !on) {
                pac_ = {};
                pac_.valid = true;
                if (l.mouth >= 0) pac_.from = pac_.to = mouths_[size_t(l.mouth)];
                pac_.a0 = pac_.a1 = l.axis;
                pac_.cx0 = pac_.cx1 = l.cx;
                pac_.cy0 = pac_.cy1 = l.cy;
                pac_.changed = f;
            } else if (code != pac_.code || flips != pac_.flips) {
                const bool caught = code == 0x34;
                const Mouth m = mouth_at(before), opened = mouth_at(before, false);
                double a = axis_at(before), cx, cy;
                centre_at(before, cx, cy);
                const bool was_shut = *std::max_element(m.begin(), m.end()) <= 0.0;
                // Closed, it faces the way it did; opening, at once the way it opens.
                const double to = l.mouth < 0 ? pac_.a1 : l.axis;
                pac_.from = m;
                pac_.to = l.mouth < 0 ? Mouth{} : mouths_[size_t(l.mouth)];
                pac_.m0 = before;
                pac_.mdur = caught ? kFallFrames : double(std::clamp<uint64_t>(f - pac_.changed, 1, 3));
                pac_.cx0 = cx;
                pac_.cy0 = cy;
                pac_.cx1 = l.cx;
                pac_.cy1 = l.cy;
                if (was_shut) a = to;
                const double d = std::fabs(wrap(to - pac_.a1));
                if (was_shut || d > 1e-6) {
                    if (d > 1e-6) ++turns_;
                    pac_.a0 = a;
                    pac_.a1 = to;
                    pac_.t0 = before;
                    pac_.tdur = was_shut ? 1e-3 : caught ? kFallFrames : kTurnFrames;
                    pac_.about = !was_shut && std::fabs(wrap(to - a)) > 0.75 * kPi;
                } else {
                    pac_.from = opened; // the half turn under way goes on shutting it
                }
                ++bites_;
                pac_.changed = f;
            }
            pac_.code = code;
            pac_.flips = flips;
            if (first != img.end()) pac_.colour = *first;
        } else if (c >= 1 && c <= 4) {
            Ghost& g = ghosts_[size_t(c - 1)];
            const bool ghost = ghosts_known_ && !flips && ((code >= 0x20 && code <= 0x27) || code == 0x1C || code == 0x1D);
            if (!ghost) {
                g.valid = false;
                continue;
            }
            const bool eyes = code >= 0x20;
            const auto look = eyes_of((code - 0x20) >> 1);
            std::array<double, 16> hem;
            for (size_t i = 0; i < 16; ++i) hem[i] = hem_[size_t(code & 1)][i];
            if (!g.valid || !on) {
                g.valid = true;
                g.from = g.to = hem;
                g.eyes0 = g.eyes1 = look;
                g.changed = f;
                g.sdur = 8;
            } else {
                if ((code & 1) != (g.code & 1)) {
                    g.from = hem_at(g, before);
                    g.to = hem;
                    g.s0 = before;
                    g.sdur = double(std::clamp<uint64_t>(f - g.changed, 4, 10));
                    g.changed = f;
                    ++skirts_;
                }
                if (eyes && g.code < 0x20) { // no eyes to start from
                    g.eyes0 = g.eyes1 = look;
                } else if (eyes && look != g.eyes1) {
                    g.eyes0 = eyes_at(g, before);
                    g.eyes1 = look;
                    g.e0 = before;
                    ++looks_;
                }
            }
            g.code = code;
            g.colour = colour;
            p.sprite_upright(slot, g.pic.data(), kClear);
        }
    }

    // The energizers: the game lights them and puts them out.
    for (Energizer& e : energizers_) e.seen = false;
    for (int cell = 0x40; cell < 0x3C0; ++cell) {
        if (p.peek(uint16_t(0x4000 + cell)) != kEnergizerTile) continue;
        const uint32_t colour = p.tile_colour(kEnergizerTile, p.peek(uint16_t(0x4400 + cell)), 3, 3);
        auto it = std::find_if(energizers_.begin(), energizers_.end(), [&](const Energizer& e) { return e.cell == cell; });
        if (it == energizers_.end()) {
            const double lit = colour ? 1.0 : 0.0;
            energizers_.push_back({cell, colour, lit, lit, before, true});
            continue;
        }
        it->seen = true;
        if (colour) it->colour = colour;
        const double to = colour ? 1.0 : 0.0;
        if (to != it->to) {
            it->from += (it->to - it->from) * part(before, it->t0, kFadeFrames);
            it->to = to;
            it->t0 = before;
            ++fades_;
        }
    }
    std::erase_if(energizers_, [](const Energizer& e) { return !e.seen; });
}

const PacManPoses::Picture* PacManPoses::picture(const PacMan& p, int slot, double t, int k) {
    const auto s = p.sprites();
    const int c = !s.swapped ? slot : slot == 1 ? 5 : slot == 5 ? 1 : slot;
    Picture& out = out_[size_t(slot)];
    if (c == 5) {
        if (death_.active && t < death_.t0 + death_.dur) {
            draw_death(t, k, out);
            return &out;
        }
        // At rest, the game's own picture.
        if (!pac_.valid || (t >= pac_.m0 + pac_.mdur && t >= pac_.t0 + pac_.tdur)) return nullptr;
        draw_pacman(t, k, out);
        return &out;
    }
    if (c < 1 || c > 4) return nullptr;
    const Ghost& g = ghosts_[size_t(c - 1)];
    if (!g.valid || (t >= g.s0 + g.sdur && t >= g.e0 + kLookFrames)) return nullptr;
    draw_ghost(c - 1, t, k, out);
    return &out;
}

void PacManPoses::draw_energizers(const PacMan& p, double t, int k, std::vector<uint32_t>& out) const {
    const int w = PacMan::kScreenWidth * k;
    for (const Energizer& e : energizers_) {
        const double v = e.from + (e.to - e.from) * part(t, e.t0, kFadeFrames);
        if (v == e.to || !e.colour) continue;
        uint32_t c = 0;
        for (int sh = 0; sh < 24; sh += 8) c |= uint32_t(std::lround((e.colour >> sh & 255) * v)) << sh;
        // The cell's native column and line, turned upright.
        const int nx = ((e.cell & 0x1F) + 2) * 8, ny = ((e.cell >> 5) - 2) * 8;
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                if (!p.tile_lit(kEnergizerTile, x, y)) continue;
                const int ux = (PacMan::kNativeHeight - 1 - ny - y) * k, uy = (nx + x) * k;
                if (ux < 0 || ux + k > w) continue;
                for (int j = 0; j < k; ++j) std::fill_n(out.begin() + ptrdiff_t(uy + j) * w + ux, k, c);
            }
    }
}

} // namespace ae
