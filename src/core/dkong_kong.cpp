#include "core/dkong_kong.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace ae {

namespace {

constexpr int kWide = 64, kHigh = 56;       // the picture of him whole
constexpr int kBodyX = 24, kBodyY = 20;     // his body sprite in it, seen from the front
constexpr double kOtherColour = 30.0, kOtherLimb = 150.0;
constexpr double kFade = 0.2;               // each side of half way, from one drawing to the other
constexpr int kNear = 12;                   // farther between two poses: put elsewhere, not a motion
constexpr double kHalfTurn = 3.14159265358979;
constexpr double kMiddleX = kBodyX + 8.0, kMiddleY = kBodyY;

// The poses that follow one another, their parts in the game's order (code,
// upside down, and place from the body sprite).
struct Part {
    int code, x, y;
};
struct Table {
    int body; // which part is the body sprite
    std::vector<Part> parts;
};
const std::vector<Table>& tables() {
    static const std::vector<Table> all = {
        /* 0, 1: climbing, Pauline under an arm */
        {1, {{0x34, -3, -4}, {0x32, 0, 0}, {0x33, 16, 0}, {0x36, 0, 16}, {0x37, 16, 16}, {0x31, 24, 1}}},
        {1, {{0xB5, -3, -4}, {0x32, 0, 0}, {0x33, 16, 0}, {0xB7, 0, 16}, {0xB6, 16, 16}, {0x31, 24, 1}}},
        /* 2, 3: standing, and showing his teeth */
        {2, {{0x27, 12, 0}, {0xA7, -12, 0}, {0x25, 0, 0}, {0x23, 0, -16}, {0xA9, 11, -12}, {0x29, -11, -12}}},
        {2, {{0x27, 12, 0}, {0xA7, -12, 0}, {0x25, 0, 0}, {0x24, 0, -16}, {0xA9, 11, -12}, {0x29, -11, -12}}},
        /* 4: turned to his barrels, 5: one in his arms, 6: letting it go */
        {1, {{0x2C, 16, 0}, {0x2E, 0, 0}, {0x2F, 0, -16}, {0x30, -16, -16}, {0x2D, -16, 0}}},
        {2, {{0x27, 12, 0}, {0xA7, -12, 0}, {0x25, 0, 0}, {0x23, 0, -16}, {0x2A, 16, -16}, {0x2B, 16, 0}, {0xAA, -16, -16}, {0xAB, -16, 0}}},
        {1, {{0xAC, -16, 0}, {0xAE, 0, 0}, {0xAF, 0, -16}, {0xB0, 16, -16}, {0xAD, 16, 0}}},
        /* 7, 8: beating his chest */
        {2, {{0x27, 12, 0}, {0x26, -14, 0}, {0x25, 0, 0}, {0x24, 0, -16}, {0x28, 16, -16}, {0x29, -11, -12}}},
        {2, {{0xA6, 14, 0}, {0xA7, -12, 0}, {0x25, 0, 0}, {0x24, 0, -16}, {0xA9, 11, -12}, {0xA8, -16, -16}}},
        /* 9, 10: climbing alone */
        {2, {{0x34, -3, -4}, {0x35, 19, -4}, {0x32, 0, 0}, {0x33, 16, 0}, {0x36, 0, 16}, {0x37, 16, 16}}},
        {2, {{0xB5, -3, -4}, {0xB4, 19, -4}, {0x32, 0, 0}, {0x33, 16, 0}, {0xB7, 0, 16}, {0xB6, 16, 16}}},
    };
    return all;
}
constexpr std::pair<int, int> kUsual[] = {{2, 4}, {4, 5}, {5, 6}, {6, 2}, {5, 2}, {4, 2}, {2, 6}, {2, 7}, {7, 8}, {8, 7},
                                          {7, 2}, {8, 2}, {2, 3}, {3, 2}, {0, 1}, {1, 0}, {2, 9}, {9, 10}, {10, 9}, {10, 0}, {9, 1}, {1, 2}, {0, 2}};

// A key: 5 bytes a part (code, colours, upside down, x, y in the picture).
void add_part(std::string& key, int code, int colour, bool upside_down, int x, int y) {
    for (const int v : {code, colour, upside_down ? 1 : 0, x, y}) key.push_back(char(uint8_t(v)));
}
// The limb a sprite shows: 0 the body, 1 the head, then left and right (on the
// screen) legs and arms. x: its place in the picture.
uint8_t limb_of(int code, int x) {
    const int side = x + 8 > int(kMiddleX) ? 1 : 0;
    switch (code & 0x7F) {
    case 0x25: case 0x2E: case 0x32: case 0x33: return 0;
    case 0x23: case 0x24: case 0x30: return 1;
    case 0x26: case 0x27: case 0x2C: case 0x36: case 0x37: return uint8_t(2 + side);
    case 0x2F: return code & 0x80 ? 4 : 5; // turned aside, his far shoulder
    default: return uint8_t(4 + side);
    }
}
bool is_part(int code) { return code >= 0x23 && code <= 0x37; }

uint32_t dot_of(const PosePicture& p, double x, double y) {
    const int px = int(std::floor(x)), py = int(std::floor(y));
    return px < 0 || px >= p.w || py < 0 || py >= p.h ? DonkeyKongKong::kClear : p.at(px, py);
}

} // namespace

DonkeyKongKong::Kind DonkeyKongKong::kind_of(const uint8_t* body) {
    if (!body[0]) return Kind::None;
    switch (body[1] & 0x7F) {
    case 0x25: return body[2] & 0x80 ? Kind::Fall : Kind::Front;
    case 0x2E: return Kind::Side;
    case 0x32: return Kind::Climb;
    default: return Kind::None;
    }
}

void DonkeyKongKong::corner(Kind kind, int& x, int& y) {
    x = kind == Kind::Climb ? 7 - kBodyX : -kBodyX;
    y = kind == Kind::Climb ? 16 - kBodyY : kind == Kind::Fall ? 16 - kBodyY : -kBodyY;
}

PosePicture DonkeyKongKong::picture(const DonkeyKong& dk, const std::string& key) {
    PosePicture p{kWide, kHigh, std::vector<uint32_t>(size_t(kWide) * size_t(kHigh), kClear),
                  std::vector<uint8_t>(size_t(kWide) * size_t(kHigh), 0)};
    std::array<uint32_t, 256> px;
    for (size_t i = 0; i + 5 <= key.size(); i += 5) {
        const uint8_t s[4] = {100, uint8_t(key[i]), uint8_t(uint8_t(key[i + 1]) | (key[i + 2] ? 0x80 : 0)), 100};
        const int x0 = int8_t(key[i + 3]), y0 = int8_t(key[i + 4]);
        const uint8_t limb = limb_of(s[1], x0);
        dk.sprite_upright(s, px.data(), kClear);
        for (int y = std::max(0, -y0); y < 16 && y0 + y < kHigh; ++y)
            for (int x = std::max(0, -x0); x < 16 && x0 + x < kWide; ++x)
                if (const uint32_t v = px[size_t(y * 16 + x)]; v != kClear) {
                    p.at(x0 + x, y0 + y) = v;
                    p.part[size_t((y0 + y) * kWide + x0 + x)] = limb;
                }
    }
    return p;
}

double DonkeyKongKong::way(double t) const { return std::clamp((t - start_) / length_, 0.0, 1.0); }

double DonkeyKongKong::eased(double t) const {
    const double u = way(t);
    return kind_ == Kind::Climb && kind_from_ == Kind::Climb ? u : u * u * (3.0 - 2.0 * u);
}

const PoseWays& DonkeyKongKong::ways(const Pose& a, const Pose& b) {
    if (making_.valid()) known_.merge(making_.get());
    const auto name = std::make_pair(a.key, b.key);
    auto it = known_.find(name);
    if (it == known_.end()) it = known_.emplace(name, match_poses(a.picture, b.picture, kClear, 2, kOtherColour, kOtherLimb)).first;
    return it->second;
}

// The usual ways, made ahead on another thread (20 ms or so each) while the game
// shows its title: none to work out in the middle of a game.
void DonkeyKongKong::prepare(const DonkeyKong& dk) {
    if (dk.booting() || prepared_) return;
    prepared_ = true;
    auto pose = [&](int n) {
        const Table& table = tables()[size_t(n)];
        const Part& body = table.parts[size_t(table.body)];
        const uint8_t s[4] = {100, uint8_t(body.code), 8, 100};
        int x = 0, y = 0;
        corner(kind_of(s), x, y);
        Pose p;
        for (const Part& part : table.parts) {
            const int code = part.code & 0x7F;
            const bool head = code == 0x23 || code == 0x24 || code == 0x30;
            add_part(p.key, part.code, head ? 7 : 8, false, part.x - x, part.y - y);
        }
        p.picture = picture(dk, p.key);
        return p;
    };
    std::vector<std::pair<Pose, Pose>> pairs;
    for (const auto& [a, b] : kUsual) pairs.emplace_back(pose(a), pose(b));
    making_ = std::async(std::launch::async, [pairs = std::move(pairs)] {
        Ways made;
        for (const auto& [a, b] : pairs)
            made.emplace(std::make_pair(a.key, b.key), match_poses(a.picture, b.picture, kClear, 2, kOtherColour, kOtherLimb));
        return made;
    });
}

void DonkeyKongKong::update(const DonkeyKong& dk, const DonkeyKong::SpriteList& list, const DonkeyKong::SpriteList& before) {
    prepare(dk);
    const uint8_t* body = &list[size_t(kBody) * 4];
    const Kind was = kind_;
    kind_ = kind_of(body);
    if (kind_ == Kind::None) return;
    int cx = 0, cy = 0, count = 0;
    corner(kind_, cx, cy);
    const int x = DonkeyKong::sprite_x(body) + cx, y = DonkeyKong::sprite_y(body) + cy;
    std::string key;
    for (int i = kFirst; i <= kLast; ++i) {
        const uint8_t* s = &list[size_t(i) * 4];
        const int px = DonkeyKong::sprite_x(s) - x, py = DonkeyKong::sprite_y(s) - y;
        const bool mine = s[0] && is_part(s[1] & 0x7F) && px >= 0 && px <= kWide - 16 && py >= 0 && py <= kHigh - 16;
        parts_[size_t(i)] = mine;
        if (!mine) continue;
        add_part(key, s[1], s[2] & 0x0F, s[2] & 0x80, px, py);
        ++count;
    }
    // Half of him gone (off the picture as he climbs away, his head in the ground): the game's own picture.
    if (count < (kind_ == Kind::Side ? 5 : 6)) {
        kind_ = Kind::None;
        return;
    }
    const double now = double(dk.frame_count()) - 1.0;
    const int from_x = at_x_, from_y = at_y_;
    at_x_ = x;
    at_y_ = y;
    if (was != Kind::None && key == to_.key) {
        to_.picture = picture(dk, key); // (the colours may have changed)
        return;
    }
    const bool tumble = kind_ == Kind::Fall && was == Kind::Front;
    const bool cut = was == Kind::None || (!tumble && (kind_ == Kind::Fall || std::abs(x - from_x) > kNear || std::abs(y - from_y) > kNear));
    Pose next{key, picture(dk, key)};
    ways_ = nullptr;
    barrel_.slot = -1;
    if (cut) {
        from_ = to_ = std::move(next);
        kind_from_ = kind_;
        length_ = 1.0;
        start_ = now - 1.0;
        return;
    }
    // A pose hardly begun and already left: straight on from the one before it.
    const bool begun = way(now) >= 0.5;
    if (begun) {
        from_ = std::move(to_);
        kind_from_ = was;
        start_ = now;
    }
    to_ = std::move(next);
    slide_x_ = slide_y_ = 0.0;
    if (tumble) {
        length_ = 20.0;
        start_ = now;
        slide_x_ = from_x - x;
        slide_y_ = from_y - y;
        return;
    }
    const bool climbing = kind_ == Kind::Climb && kind_from_ == Kind::Climb;
    if (kind_ != was) { // the body sprite put elsewhere: its place jumps, his does not
        slide_x_ = from_x - x;
        slide_y_ = from_y - y;
    }
    length_ = climbing ? 8.0 : 12.0;
    ways_ = &ways(from_, to_);
    // The barrel in his hands jumps with them.
    for (int i = 32; i < 52; ++i) {
        const uint8_t* s = &list[size_t(i) * 4];
        const uint8_t* old = &before[size_t(i) * 4];
        const int code = s[1] & 0x7F, dx = old[0] - s[0], dy = int(int8_t(uint8_t(old[3] - s[3])));
        if (!s[0] || !old[0] || code < 0x15 || code > 0x1B || std::abs(dx) < 16 || std::abs(dx) > 40 || std::abs(dy) > 8) continue;
        barrel_ = {i, double(dx), double(dy), {old[0], old[1], old[2], old[3]}};
        break;
    }
}

bool DonkeyKongKong::carry(int i, double t, double& x, double& y, const uint8_t*& sprite) const {
    if (kind_ == Kind::None || i != barrel_.slot || way(t) >= 1.0) return false;
    const double u = eased(t);
    x += barrel_.x * (1.0 - u);
    y += barrel_.y * (1.0 - u);
    if (u < 0.5) sprite = barrel_.old.data();
    return true;
}

// The picture k times larger, its dots gone the part u of their way: worked
// out at each corner of the game's pixels, straight in between.
void DonkeyKongKong::bend(const PosePicture& p, const PoseFlow& flow, double u, int k, std::vector<uint32_t>& out) {
    std::vector<std::pair<double, double>> source(size_t(kWide + 1) * size_t(kHigh + 1));
    for (int gy = 0; gy <= kHigh; ++gy)
        for (int gx = 0; gx <= kWide; ++gx) {
            auto& s = source[size_t(gy * (kWide + 1) + gx)];
            s = {double(gx), double(gy)};
            pose_source(flow, u, s.first, s.second);
        }
    out.assign(size_t(kWide * k) * size_t(kHigh * k), kClear);
    for (int gy = 0; gy < kHigh; ++gy)
        for (int gx = 0; gx < kWide; ++gx) {
            const auto& a = source[size_t(gy * (kWide + 1) + gx)];
            const auto& b = source[size_t(gy * (kWide + 1) + gx + 1)];
            const auto& c = source[size_t((gy + 1) * (kWide + 1) + gx)];
            const auto& d = source[size_t((gy + 1) * (kWide + 1) + gx + 1)];
            for (int j = 0; j < k; ++j)
                for (int i = 0; i < k; ++i) {
                    const double m = (i + 0.5) / k, n = (j + 0.5) / k;
                    const double sx = (a.first * (1 - m) + b.first * m) * (1 - n) + (c.first * (1 - m) + d.first * m) * n;
                    const double sy = (a.second * (1 - m) + b.second * m) * (1 - n) + (c.second * (1 - m) + d.second * m) * n;
                    out[size_t(gy * k + j) * size_t(kWide * k) + size_t(gx * k + i)] = dot_of(p, sx, sy);
                }
        }
}

void DonkeyKongKong::draw(double x, double y, double t, int k, std::vector<uint32_t>& out) const {
    const int w = DonkeyKong::kScreenWidth * k, h = DonkeyKong::kScreenHeight * k;
    const double u = eased(t);
    int cx = 0, cy = 0;
    corner(kind_, cx, cy);
    const int x0 = int(std::lround((x + cx + slide_x_ * (1.0 - u)) * k)), y0 = int(std::lround((y + cy + slide_y_ * (1.0 - u)) * k));
    auto dot = [&](int fx, int fy, uint32_t v) {
        const int px = x0 + fx, py = ((y0 + fy) % h + h) % h;
        if (v != kClear && px >= 0 && px < w) out[size_t(py) * size_t(w) + size_t(px)] = v;
    };
    if (u >= 1.0 || (!ways_ && kind_ != Kind::Fall)) { // the game's own picture
        for (int fy = 0; fy < kHigh * k; ++fy)
            for (int fx = 0; fx < kWide * k; ++fx) dot(fx, fy, to_.picture.at(fx / k, fy / k));
        return;
    }
    if (!ways_) { // over on his head
        const double turn = kHalfTurn * (u - 1.0), c = std::cos(turn), n = std::sin(turn);
        for (int fy = -8 * k; fy < (kHigh + 8) * k; ++fy)
            for (int fx = 0; fx < kWide * k; ++fx) {
                const double dx = (fx + 0.5) / k - kMiddleX, dy = (fy + 0.5) / k - kMiddleY;
                dot(fx, fy, dot_of(to_.picture, kMiddleX + dx * c + dy * n, kMiddleY + dy * c - dx * n));
            }
        return;
    }
    // Both drawings bent to the same shape; one fades into the other around half
    // way, its colours only, the outline that of the nearer one.
    const double mix = std::clamp((u - 0.5 + kFade) / (2.0 * kFade), 0.0, 1.0);
    std::vector<uint32_t> old, next;
    if (mix < 1.0) bend(from_.picture, ways_->there, u, k, old);
    if (mix > 0.0) bend(to_.picture, ways_->back, 1.0 - u, k, next);
    const uint32_t share = uint32_t(std::lround(mix * 256.0));
    for (int fy = 0; fy < kHigh * k; ++fy)
        for (int fx = 0; fx < kWide * k; ++fx) {
            const size_t at = size_t(fy) * size_t(kWide * k) + size_t(fx);
            const uint32_t a = old.empty() ? kClear : old[at], b = next.empty() ? kClear : next[at];
            uint32_t v = mix < 0.5 ? a : b;
            if (a != b && a != kClear && b != kClear) {
                v = 0;
                for (const int shift : {0, 8, 16})
                    v |= (((a >> shift & 0xFF) * (256 - share) + (b >> shift & 0xFF) * share) >> 8) << shift;
            }
            dot(fx, fy, v);
        }
}

} // namespace ae
