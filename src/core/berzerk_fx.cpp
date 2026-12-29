#include "core/berzerk_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr int kW = Berzerk::kScreenWidth, kH = Berzerk::kScreenHeight;
constexpr int kF = BerzerkFx::kFactor;
// The robots' pictures in berzerkf's ROM (after them, their explosions).
constexpr uint16_t kRobotFirst = 0x10D1, kRobotEnd = 0x1198;

// A small deterministic random number in [0, 1).
float rnd(uint64_t& s) {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return float((s >> 33) & 0xFFFFFF) / float(0x1000000);
}

// Adds a soft round spot (centre and radius in fine pixels) to the picture.
void splat(std::vector<uint32_t>& out, float cx, float cy, float r, float red, float green, float blue, float strength) {
    SpillCanvas to{out, kW * kF, kH * kF};
    to.light(cx, cy, r, red, green, blue, strength);
}

void rgb(uint32_t c, float& r, float& g, float& b) {
    r = float((c >> 16) & 255);
    g = float((c >> 8) & 255);
    b = float(c & 255);
}

// A colour at its brightest, 1 at most.
BerzerkFx::Rgb full(uint32_t c) {
    float r, g, b;
    rgb(c, r, g, b);
    const float m = std::max({r, g, b, 1.0f});
    return {r / m, g / m, b / m};
}

// The walls are drawn in blue alone (everything else has red or green).
bool wall_pixel(uint32_t c) { return c != 0 && (c & 0xFFFF00) == 0; }

int maze_lit(const std::vector<uint32_t>& pic) {
    int n = 0;
    for (size_t i = 0; i < size_t(BerzerkFx::kMazeHeight) * kW; ++i) n += pic[i] != 0;
    return n;
}

uint32_t scaled(uint32_t c, float k) {
    const int r = int(float((c >> 16) & 255) * k), g = int(float((c >> 8) & 255) * k), b = int(float(c & 255) * k);
    return uint32_t(std::clamp(r, 0, 255)) << 16 | uint32_t(std::clamp(g, 0, 255)) << 8 | uint32_t(std::clamp(b, 0, 255));
}

// From one colour to another, a from 0 to 255.
uint32_t mixed(uint32_t from, uint32_t to, uint32_t a) {
    uint32_t v = 0;
    for (const int shift : {0, 8, 16}) v |= (((from >> shift & 255) * (255 - a) + (to >> shift & 255) * a) / 255) << shift;
    return v;
}

float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

// A crackling line from (ax, ay) to (bx, by), game pixels, drawn on the
// fine grid: a white core and a blue glow, bent at random every few pixels.
void arc(std::vector<uint32_t>& out, float ax, float ay, float bx, float by, uint64_t& seed, float strength) {
    const float F = float(kF);
    const float dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return;
    const float nx = -dy / len, ny = dx / len;
    const int kinks = std::max(2, int(len / 3.0f));
    float px = ax, py = ay;
    for (int k = 1; k <= kinks; ++k) {
        const float u = float(k) / float(kinks);
        const float off = k == kinks ? 0.0f : (rnd(seed) - 0.5f) * std::min(4.0f, len * 0.35f);
        const float qx = ax + dx * u + nx * off, qy = ay + dy * u + ny * off;
        const float sl = std::sqrt((qx - px) * (qx - px) + (qy - py) * (qy - py));
        const int dots = std::max(1, int(sl * 2.0f));
        for (int d = 0; d < dots; ++d) {
            const float v = (float(d) + 0.5f) / float(dots);
            const float x = (px + (qx - px) * v) * F, y = (py + (qy - py) * v) * F;
            splat(out, x, y, 0.55f * F, 235.0f, 245.0f, 255.0f, 0.9f * strength);
            splat(out, x, y, 1.8f * F, 110.0f, 170.0f, 255.0f, 0.10f * strength);
        }
        px = qx;
        py = qy;
    }
}

} // namespace

void BerzerkFx::reset() {
    motion_.reset();
    sparks_.clear();
    flashes_.clear();
    zaps_.clear();
    bursts_.clear();
    shock_ = {};
    electro_ = {};
    prev_.clear();
    snap_.clear();
    stable_.clear();
    walls_.clear();
    stable_lit_ = lit_prev_ = 0;
    room_ = Room::None;
    count_ = -1;
    blank_ = false;
    robots_ = room_total_ = 0;
    room_known_ = false;
    seen_.fill(-1e9);
    valid_ = false;
}

std::vector<uint8_t> BerzerkFx::robot_picture(const Berzerk& b) {
    // The first robot picture of berzerkf (eyes in the middle): 1 byte
    // wide, 11 rows.
    constexpr uint16_t kRobot = kRobotFirst;
    if (b.peek(kRobot) != 1 || b.peek(uint16_t(kRobot + 1)) != 11) return {};
    std::vector<uint8_t> rows(11);
    for (int i = 0; i < 11; ++i) rows[size_t(i)] = b.peek(uint16_t(kRobot + 2 + i));
    return rows;
}

double BerzerkFx::slide_target(double f) const {
    // Where the game's steps put the room: a step every 5 frames (sometimes
    // 6), the counter's change marking each.
    const double total = double(slide_steps_ * Berzerk::kScrollStep);
    double off;
    if (count_ >= 1 && count_ <= slide_steps_)
        off = double((slide_steps_ - count_) * Berzerk::kScrollStep) +
              double(Berzerk::kScrollStep) * std::clamp((f - count_t_) / Berzerk::kScrollFrames, 0.0, 1.0);
    else if (f - room_t_ < 4.0)
        off = 0.0;
    else // the counter not seen: the game's pace from the jump
        off = double(Berzerk::kScrollStep) * (f - room_t_ - 2.0) / Berzerk::kScrollFrames;
    return std::clamp(off, 0.0, total);
}

double BerzerkFx::slide_offset(double t) const {
    const double u = std::clamp(t - (slide_f_ - 1.0), 0.0, 1.0);
    return slide_was_ + (slide_now_ - slide_was_) * u;
}

float BerzerkFx::slide_share(double t) const {
    return room_ == Room::Slide && slide_steps_ ? float(slide_offset(t) / double(slide_steps_ * Berzerk::kScrollStep)) : 0.0f;
}

// Whether a record is Evil Otto's; after a death, that of the last room stays.
static bool is_otto(const Berzerk& b, int i) {
    const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
    return BerzerkPoses::kind(uint16_t(b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8)) == BerzerkPoses::Kind::Otto;
}

int BerzerkFx::otto_record(const Berzerk& b) {
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        if (!(b.peek(uint16_t(rec + Berzerk::kObjectFlags)) & 0x7F)) continue;
        if (is_otto(b, i)) return i;
    }
    return -1;
}

void BerzerkFx::update(const Berzerk& b) {
    const double f = double(b.frame_count());
    std::vector<uint32_t> cur(size_t(kW) * kH);
    b.render_rgb(cur.data());
    // The effects already shown die out by themselves.
    sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [&](const Spark& s) { return f - s.born > s.life + 1.0; }),
                  sparks_.end());
    flashes_.erase(std::remove_if(flashes_.begin(), flashes_.end(), [&](const Flash& s) { return f - s.born > kFlashFrames + 1.0; }),
                   flashes_.end());
    std::erase_if(bursts_, [&](const Burst& s) { return f - s.born > kSparkFrames + 1.0; });
    std::array<uint8_t, Berzerk::kObjectCount> flags{}, xs{}, ys{};
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        flags[size_t(i)] = b.peek(uint16_t(rec + Berzerk::kObjectFlags));
        xs[size_t(i)] = b.peek(uint16_t(rec + Berzerk::kObjectX));
        ys[size_t(i)] = b.peek(uint16_t(rec + Berzerk::kObjectY));
    }
    if (b.game_running() && valid_ && prev_.size() == cur.size()) {
        const int px = b.peek(Berzerk::kPlayerX), py = b.peek(Berzerk::kPlayerY);
        for (int i = 0; i < Berzerk::kObjectCount; ++i) {
            const uint8_t was = flags_[size_t(i)], now = flags[size_t(i)];
            if (!(now & 0x80) || (was & 0x80) || !(was & 0x7F)) continue;
            const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
            const int x = b.peek(uint16_t(rec + Berzerk::kObjectX)), y = b.peek(uint16_t(rec + Berzerk::kObjectY));
            // (Evil Otto comes in at the door, where the player may still be; it
            // is marked as hit when it touches a wall.)
            if (is_otto(b, i)) continue;
            if (std::abs(x - px) + std::abs(y - py) <= 2) {
                // The player, electrocuted.
                shock_ = {float(px) + 4.0f, float(py) + 8.0f, f};
                if (explosions) {
                    flashes_.push_back({float(px) + 4.0f, float(py) + 8.0f, f});
                    touch_wall(px, py, f);
                }
                continue;
            }
            bursts_.push_back({float(xs_[size_t(i)]) + 4.0f, float(ys_[size_t(i)]) + 5.5f, full(robot_colour_), f});
            if (!explosions) continue;
            // A robot: its picture of the last frame (8 x 11, at its place then) bursts.
            const int rx = xs_[size_t(i)], ry = ys_[size_t(i)];
            uint64_t seed = uint64_t(b.frame_count()) * 1315423911ULL + uint64_t(i) * 2654435761ULL;
            const float cx = float(rx) + 4.0f, cy = float(ry) + 5.5f;
            for (int yy = ry; yy < ry + 11 && yy < kH; ++yy)
                for (int xx = rx; xx < rx + 8 && xx < kW; ++xx) {
                    const uint32_t c = prev_[size_t(yy) * kW + size_t(xx)];
                    if (!c) continue;
                    for (int n = 0; n < 2; ++n) {
                        float dx = float(xx) + 0.5f - cx + (rnd(seed) - 0.5f) * 1.5f;
                        float dy = float(yy) + 0.5f - cy + (rnd(seed) - 0.5f) * 1.5f;
                        const float len = std::max(0.5f, std::sqrt(dx * dx + dy * dy));
                        const float speed = 1.0f + 2.2f * rnd(seed);
                        sparks_.push_back({float(xx) + 0.5f, float(yy) + 0.5f, dx / len * speed, dy / len * speed, c, f,
                                           float(18.0 + (kSparkFrames - 18.0) * rnd(seed))});
                    }
                }
        }
    }
    zaps_.erase(std::remove_if(zaps_.begin(), zaps_.end(), [&](const Zap& z) { return f - z.born > z.life + 1.0; }),
                zaps_.end());
    const bool game = b.game_running();
    const int px = b.peek(Berzerk::kPlayerX), py = b.peek(Berzerk::kPlayerY);
    // The player's record (at the player's place) and the robots left.
    int player = -1, robots = 0;
    std::array<uint32_t, Berzerk::kObjectCount> colours{};
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        if (!(flags[size_t(i)] & 0x7F)) continue;
        if (player < 0 && !is_otto(b, i) && std::abs(xs[size_t(i)] - px) + std::abs(ys[size_t(i)] - py) <= 2) {
            player = i;
            continue;
        }
        if (is_otto(b, i) || (flags[size_t(i)] & 0x80)) continue;
        // A robot is drawn with a robot's picture (berzerkf: 0x10D1-0x1197,
        // 1 byte wide, 11 or 12 rows; none yet while the room is set up).
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        const int pic = b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8;
        if (pic && (pic < kRobotFirst || pic >= kRobotEnd)) continue;
        // And it is on screen: after a death the next room may have fewer
        // robots, the records of the others left as they were (not drawn).
        const int rx = xs[size_t(i)], ry = ys[size_t(i)];
        bool drawn = false;
        for (int yy = std::max(0, ry - 2); yy < std::min(kMazeHeight, ry + 16) && !drawn; ++yy)
            for (int xx = std::max(0, rx - 2); xx < std::min(kW, rx + 12) && !drawn; ++xx) {
                const uint32_t c = cur[size_t(yy) * kW + size_t(xx)];
                drawn = c && !wall_pixel(c);
            }
        if (drawn) seen_[size_t(i)] = f;
        if (f - seen_[size_t(i)] > 8.0) continue;
        ++robots;
        // The robots' colour: the first lit pixel of each, the most common.
        for (int yy = ry; yy < ry + 11 && yy < kMazeHeight; ++yy)
            for (int xx = rx; xx < rx + 8 && xx < kW; ++xx)
                if (const uint32_t c = cur[size_t(yy) * kW + size_t(xx)]; c && !wall_pixel(c)) {
                    colours[size_t(robots - 1)] = c;
                    yy = 999;
                    break;
                }
    }
    {
        int best = 0;
        for (int i = 0; i < robots; ++i) {
            const int n = int(std::count(colours.begin(), colours.begin() + robots, colours[size_t(i)]));
            if (colours[size_t(i)] && n > best) best = n, robot_colour_ = colours[size_t(i)];
        }
    }
    const bool dying = player >= 0 && (flags[size_t(player)] & 0x80);
    if (electro_.on) {
        if (dying) electro_.end = f;
        else if (f - electro_.end > 12.0 || !game) electro_.on = false;
    }

    const int lit = maze_lit(cur);
    const Room was = room_;
    if (rooms && game) track_rooms(b, cur, lit, px, py, f);
    else if (room_ != Room::None) room_ = Room::None;
    if (room_ != was && room_ != Room::None) walls_.clear(); // another room
    if (!rooms && lit < 120) walls_.clear(); // between two rooms
    if (!dying) learn_walls(cur); // (the dying player is blue at times)
    motion_.poses = poses;
    motion_.update(b, cur, walls_, wall_colour_);
    if (game && explosions && player >= 0 && !dying && room_ == Room::None) crackle(b, player, f);

    // The robots of the room: counted once it is on screen, between rooms
    // and out of a game not known.
    if (!game || room_ == Room::Slide || room_ == Room::FadeOut || lit < 120) {
        room_known_ = false;
        room_total_ = 0;
    } else {
        room_total_ = std::max(room_total_, robots);
        room_known_ = room_total_ > 0;
    }
    robots_ = robots;

    lit_prev_ = lit;
    flags_ = flags;
    xs_ = xs;
    ys_ = ys;
    prev_ = std::move(cur);
    valid_ = true;
}

void BerzerkFx::learn_walls(const std::vector<uint32_t>& cur) {
    // The walls: blue runs of 12 pixels or more, across or down (robots are
    // 8 pixels wide, 11 high). Kept for the room: where the player stands
    // the game paints the wall in the player's colour.
    walls_.resize(size_t(kW) * kMazeHeight, 0);
    constexpr int kRun = 12;
    for (int y = 0; y < kMazeHeight; ++y) {
        const uint32_t* row = &cur[size_t(y) * kW];
        for (int x = 0; x < kW;) {
            if (!wall_pixel(row[x])) {
                ++x;
                continue;
            }
            wall_colour_ = row[x];
            int e = x;
            while (e < kW && wall_pixel(row[e])) ++e;
            if (e - x >= kRun) std::fill(walls_.begin() + y * kW + x, walls_.begin() + y * kW + e, uint8_t(1));
            x = e;
        }
    }
    for (int x = 0; x < kW; ++x)
        for (int y = 0; y < kMazeHeight;) {
            if (!wall_pixel(cur[size_t(y) * kW + size_t(x)])) {
                ++y;
                continue;
            }
            int e = y;
            while (e < kMazeHeight && wall_pixel(cur[size_t(e) * kW + size_t(x)])) ++e;
            if (e - y >= kRun)
                for (int k = y; k < e; ++k) walls_[size_t(k) * kW + size_t(x)] = 1;
            y = e;
        }
}

void BerzerkFx::touch_wall(int px, int py, double f) {
    if (walls_.size() != size_t(kW) * kMazeHeight) return;
    // The player's box on the last frame, and the walls within 2 pixels of it.
    const int x0 = px, y0 = py, x1 = px + 8, y1 = py + 16;
    float cx = 0, cy = 0;
    int n = 0;
    for (int y = std::max(0, y0 - 2); y < std::min(kMazeHeight, y1 + 2); ++y)
        for (int x = std::max(0, x0 - 2); x < std::min(kW, x1 + 2); ++x)
            if (walls_[size_t(y) * kW + size_t(x)]) {
                cx += float(x);
                cy += float(y);
                ++n;
            }
    if (!n) return; // shot, or caught by a robot or Evil Otto
    cx /= float(n);
    cy /= float(n);
    electro_ = {};
    electro_.on = true;
    electro_.start = electro_.end = f;
    electro_.x0 = float(x0);
    electro_.y0 = float(y0);
    electro_.x1 = float(x1);
    electro_.y1 = float(y1);
    // The wall around the contact, which crackles.
    for (int y = std::max(0, int(cy) - 18); y < std::min(kMazeHeight, int(cy) + 19); ++y)
        for (int x = std::max(0, int(cx) - 18); x < std::min(kW, int(cx) + 19); ++x)
            if (walls_[size_t(y) * kW + size_t(x)] && (x + y) % 2 == 0)
                electro_.wall.emplace_back(uint8_t(x), uint8_t(y));
}

void BerzerkFx::crackle(const Berzerk& b, int player, double f) {
    // The player's box, from its picture's size (width in bytes, height).
    const uint16_t rec = uint16_t(Berzerk::kObjects + player * Berzerk::kObjectSize);
    const int pic = b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8;
    int w = pic ? b.peek(uint16_t(pic)) * 8 : 8, h = pic ? b.peek(uint16_t(pic + 1)) : 16;
    if (w < 8 || w > 16 || h < 8 || h > 24) w = 8, h = 16;
    const int x0 = b.peek(uint16_t(rec + Berzerk::kObjectX)), y0 = b.peek(uint16_t(rec + Berzerk::kObjectY));
    const int x1 = x0 + w, y1 = y0 + h;
    // The walls within 3 pixels: the nearer, the more they crackle.
    constexpr int kReach = 3;
    int best = kReach + 1, bx = 0, by = 0, near = 0;
    uint64_t seed = uint64_t(f) * 2246822519ULL + 977ULL;
    for (int y = std::max(0, y0 - kReach); y < std::min(kMazeHeight, y1 + kReach); ++y)
        for (int x = std::max(0, x0 - kReach); x < std::min(kW, x1 + kReach); ++x) {
            if (!walls_[size_t(y) * kW + size_t(x)]) continue;
            const int gx = x < x0 ? x0 - x : (x >= x1 ? x - x1 + 1 : 0);
            const int gy = y < y0 ? y0 - y : (y >= y1 ? y - y1 + 1 : 0);
            const int gap = std::max(gx, gy);
            if (gap < best) best = gap;
            // One of the nearest at random (reservoir).
            if (gap <= best) {
                ++near;
                if (rnd(seed) * float(near) < 1.0f) bx = x, by = y;
            }
        }
    if (best > kReach) return;
    const float chance = best <= 1 ? 0.55f : (best == 2 ? 0.32f : 0.16f);
    if (rnd(seed) >= chance) return;
    const float tx = std::clamp(float(bx), float(x0), float(x1 - 1)), ty = std::clamp(float(by), float(y0), float(y1 - 1));
    zaps_.push_back({float(bx) + 0.5f, float(by) + 0.5f, tx + 0.5f, ty + 0.5f, f, float(3.0 + 4.0 * rnd(seed)),
                     uint32_t(seed >> 20)});
}

void BerzerkFx::track_rooms(const Berzerk& b, const std::vector<uint32_t>& cur, int lit, int px, int py, double f) {
    // The player's place jumps to the next room's door as the game starts
    // scrolling the room out: by the edge it left from.
    const int lx = valid_ ? last_px_ : px, ly = valid_ ? last_py_ : py;
    last_px_ = px;
    last_py_ = py;
    const bool jump = std::abs(px - lx) > 20 || std::abs(py - ly) > 20;
    int dir = -1;
    if (jump && b.lives() == last_lives_) {
        if (ly >= 180) dir = 0;      // out by the bottom: the room goes up
        else if (ly <= 12) dir = 1;  // by the top: down
        else if (lx >= 228) dir = 2; // by the right: left
        else if (lx <= 12) dir = 3;  // by the left: right
    }
    last_lives_ = b.lives();
    if (dir >= 0 && room_ != Room::Slide) {
        room_ = Room::Slide;
        slide_dir_ = dir;
        slide_steps_ = dir == 0 ? 27 : (dir == 1 ? 26 : 32);
        count_ = -1;
        room_t_ = f;
        slide_was_ = slide_now_ = 0.0;
        slide_f_ = f;
        // The room as the game leaves it: everything in the walls' blue.
        uint32_t blue = 0;
        for (size_t i = 0; i < size_t(kMazeHeight) * kW && !blue; ++i)
            if (wall_pixel(cur[i])) blue = cur[i];
        snap_.assign(size_t(kMazeHeight) * kW, 0);
        for (size_t i = 0; i < snap_.size(); ++i)
            if (cur[i]) snap_[i] = wall_pixel(cur[i]) ? cur[i] : (blue ? blue : cur[i]);
        blank_ = false;
        return;
    }
    if (room_ == Room::Slide) {
        const int c = b.peek(Berzerk::kRoomScroll);
        if (f - room_t_ >= 2.0 && c >= 1 && c <= slide_steps_ && c != count_) {
            count_ = c;
            count_t_ = f;
        }
        // The room glides at an even pace, following the game's steps.
        const double total = double(slide_steps_ * Berzerk::kScrollStep);
        constexpr double kPace = double(Berzerk::kScrollStep) / 5.15;
        double d = slide_now_ + kPace;
        d += 0.2 * (slide_target(f) - d);
        slide_was_ = slide_now_;
        slide_now_ = std::clamp(std::max(d, slide_now_), 0.0, total);
        slide_f_ = f;
        // Done when the screen is dark and the next room is being drawn.
        if (lit < 120) blank_ = true;
        if ((blank_ && lit >= 120) || f - room_t_ > 260.0) {
            room_ = Room::FadeIn;
            room_t_ = f;
            blank_ = false;
        }
        return;
    }
    // After a death the game clears the room in 2 frames, waits, then draws
    // the next one in about 8: fade the old one out, the new one in.
    if (room_ == Room::None && stable_lit_ > 500 && lit < stable_lit_ * 3 / 4 && !blank_) {
        room_ = Room::FadeOut;
        room_t_ = f;
        snap_.assign(stable_.begin(), stable_.begin() + std::ptrdiff_t(size_t(kMazeHeight) * kW));
    }
    if (lit < 120) {
        blank_ = true;
    } else if (blank_) {
        blank_ = false;
        room_ = Room::FadeIn;
        room_t_ = f;
        stable_lit_ = 0;
    }
    if (room_ == Room::FadeOut && !blank_ && lit >= stable_lit_ * 3 / 4) room_ = Room::None; // not a clearing after all
    if (room_ == Room::FadeIn && f - room_t_ > kFadeInFrames + 1.0) room_ = Room::None;
    // The last steady picture (not while the room is drawn or cleared).
    if (room_ == Room::None && std::abs(lit - lit_prev_) * 20 <= std::max(lit, 1)) {
        stable_ = cur;
        stable_lit_ = lit;
    }
}

void BerzerkFx::compose(const Berzerk& b, double t, std::vector<uint32_t>& out) const {
    const int W = kW * kF, H = kH * kF;
    std::vector<uint32_t> pic(size_t(kW) * kH);
    b.render_rgb(pic.data());
    // The glow is for the picture as the game has it.
    std::vector<uint32_t> base;
    std::vector<BerzerkMotion::Shown> things;
    const bool gliding = motion && b.game_running() && room_ != Room::Slide && room_ != Room::FadeOut;
    if (gliding) {
        base = pic;
        things = motion_.lift(t, base);
    }
    const std::vector<uint32_t>& still = things.empty() ? pic : base;
    out.resize(size_t(W) * size_t(H));
    for (int y = 0; y < H; ++y) {
        const uint32_t* src = &still[size_t(y / kF) * kW];
        uint32_t* dst = &out[size_t(y) * size_t(W)];
        for (int x = 0; x < W; ++x) dst[x] = src[x / kF];
    }
    for (const BerzerkMotion::Shown& s : things) {
        if (s.cel) {
            const int cx = int(std::lround(s.x * float(kF))) + s.cel->x, cy = int(std::lround(s.y * float(kF))) + s.cel->y;
            for (int y = std::max(0, -cy); y < std::min(s.cel->h, H - cy); ++y)
                for (int x = std::max(0, -cx); x < std::min(s.cel->w, W - cx); ++x) {
                    const uint8_t a = s.cel->a[size_t(y) * size_t(s.cel->w) + size_t(x)];
                    if (!a) continue;
                    uint32_t& p = out[size_t(cy + y) * size_t(W) + size_t(cx + x)];
                    p = a == 255 ? s.rgb : mixed(p, s.rgb, a);
                }
            continue;
        }
        const int ox = int(std::lround(s.dx * float(kF))), oy = int(std::lround(s.dy * float(kF)));
        for (const BerzerkMotion::Pixel& p : s.pixels)
            for (int y = std::max(0, p.y * kF + oy); y < std::min(H, p.y * kF + oy + kF); ++y)
                for (int x = std::max(0, p.x * kF + ox); x < std::min(W, p.x * kF + ox + kF); ++x) out[size_t(y) * size_t(W) + size_t(x)] = p.rgb;
    }
    if (rooms && room_ != Room::None) {
        const int MH = kMazeHeight * kF;
        if (room_ == Room::Slide && snap_.size() == size_t(kMazeHeight) * kW) {
            // The old room gliding out, a quarter of a pixel at a time.
            const int o = int(std::lround(slide_offset(t) * kF));
            const int ox = slide_dir_ == 2 ? o : (slide_dir_ == 3 ? -o : 0);
            const int oy = slide_dir_ == 0 ? o : (slide_dir_ == 1 ? -o : 0);
            for (int y = 0; y < MH; ++y) {
                uint32_t* dst = &out[size_t(y) * size_t(W)];
                const int sy = y + oy;
                if (sy < 0 || sy >= MH) {
                    std::fill(dst, dst + W, 0u);
                    continue;
                }
                const uint32_t* src = &snap_[size_t(sy / kF) * kW];
                for (int x = 0; x < W; ++x) {
                    const int sx = x + ox;
                    dst[x] = sx < 0 || sx >= W ? 0u : src[sx / kF];
                }
            }
        } else if (room_ == Room::FadeOut && snap_.size() == size_t(kMazeHeight) * kW) {
            const float k = 1.0f - smooth(float((t - room_t_) / kFadeOutFrames));
            for (int y = 0; y < MH; ++y) {
                uint32_t* dst = &out[size_t(y) * size_t(W)];
                const uint32_t* src = &snap_[size_t(y / kF) * kW];
                for (int x = 0; x < W; ++x) dst[x] = k > 0.0f ? scaled(src[x / kF], k) : 0u;
            }
        } else if (room_ == Room::FadeIn) {
            const float k = smooth(float((t - room_t_ + 1.0) / kFadeInFrames));
            if (k < 1.0f)
                for (int y = 0; y < MH; ++y) {
                    uint32_t* dst = &out[size_t(y) * size_t(W)];
                    for (int x = 0; x < W; ++x)
                        if (dst[x]) dst[x] = scaled(dst[x], k);
                }
        }
    }

    const float F = float(kF);
    auto lit = [&](int x, int y) { return x >= 0 && y >= 0 && x < kW && y < kH ? pic[size_t(y) * kW + size_t(x)] : 0u; };

    if (glow && b.game_running()) {
        // Evil Otto: a breathing halo shaped by its own pixels, those of its
        // place in the bounce.
        float left = 0.0f, top = 0.0f;
        uint32_t colour = 0;
        const bool halo = room_ != Room::Slide && room_ != Room::FadeOut;
        if (const BerzerkPoses::Cel* cel = halo ? motion_.otto(t, !gliding, left, top, colour) : nullptr) {
            const float pulse = 0.8f + 0.2f * float(std::sin(t * 0.3));
            float r, g, bl;
            rgb(colour, r, g, bl);
            // The eyes and the smile stay dark.
            const int cx = int(std::lround(left * F)) + cel->x, cy = int(std::lround(top * F)) + cel->y;
            std::vector<std::pair<size_t, uint32_t>> face;
            for (int j = std::max(0, -cy); j < std::min(cel->h, H - cy); ++j) {
                const uint8_t* row = &cel->a[size_t(j) * size_t(cel->w)];
                int first = 0, last = cel->w - 1;
                while (first <= last && !row[first]) ++first;
                while (last >= first && !row[last]) --last;
                for (int i = std::max(first, -cx); i <= std::min(last, W - 1 - cx); ++i)
                    if (const size_t at = size_t(cy + j) * size_t(W) + size_t(cx + i); !row[i]) face.push_back({at, out[at]});
            }
            for (int j = kF / 2; j < cel->h; j += kF)
                for (int i = kF / 2; i < cel->w; i += kF)
                    if (cel->a[size_t(j) * size_t(cel->w) + size_t(i)])
                        splat(out, left * F + float(cel->x + i), top * F + float(cel->y + j), 3.5f * F, r, g, bl, 0.16f * pulse);
            for (const auto& [at, was] : face) out[at] = was;
        }
        // The shots: from the tail to the head, where the picture is lit.
        for (int s = 0; s < Berzerk::kShotCount; ++s) {
            const uint16_t a = uint16_t(Berzerk::kShots + s * Berzerk::kShotSize);
            if (!b.peek(a) && !b.peek(uint16_t(a + 4))) continue;
            const int hx = b.peek(uint16_t(a + 2)), hy = b.peek(uint16_t(a + 3));
            const int tx = b.peek(uint16_t(a + 6)), ty = b.peek(uint16_t(a + 7));
            const int steps = std::max(std::abs(hx - tx), std::abs(hy - ty));
            if (steps > 24) continue; // not one line (a slot being set up)
            float gx = 0.0f, gy = 0.0f;
            if (gliding) motion_.shot_offset(s, t, gx, gy);
            for (int k = 0; k <= steps; ++k) {
                const int x = steps ? tx + (hx - tx) * k / steps : hx, y = steps ? ty + (hy - ty) * k / steps : hy;
                for (int oy = -1; oy <= 1; ++oy)
                    for (int ox = -1; ox <= 1; ++ox) {
                        const uint32_t c = lit(x + ox, y + oy);
                        if (!c || (ox && oy)) continue;
                        float r, g, bl;
                        rgb(c, r, g, bl);
                        splat(out, (float(x + ox) + 0.5f + gx) * F, (float(y + oy) + 0.5f + gy) * F, 2.5f * F, r, g, bl, 0.22f);
                    }
            }
        }
    }

    if (explosions) {
        SpillCanvas to{out, W, H};
        draw_explosions(to, t);
        // The walls crackling near the player: short bent sparks reaching out.
        for (const Zap& z : zaps_) {
            const double age = t - z.born;
            if (age < 0.0 || age > z.life) continue;
            uint64_t seed = uint64_t(z.seed) * 0x9E3779B97F4A7C15ULL + uint64_t(age * 2.0);
            const float k = 1.0f - float(age / z.life);
            const float reach = 0.35f + 0.5f * rnd(seed);
            arc(out, z.x, z.y, z.x + (z.tx - z.x) * reach, z.y + (z.ty - z.y) * reach, seed, k);
            splat(out, z.x * F, z.y * F, 1.2f * F, 200.0f, 225.0f, 255.0f, 0.8f * k);
        }
        // Stuck to the wall: arcs between it and the player, the wall
        // around flickering, while the game shows the player shaking.
        if (electro_.on && !electro_.wall.empty() && t >= electro_.start && t <= electro_.end + 10.0) {
            uint64_t seed = uint64_t(std::floor(t)) * 0x2545F4914F6CDD1DULL + 12345ULL;
            const float fade = t > electro_.end ? 1.0f - float((t - electro_.end) / 10.0) : 1.0f;
            const float k = fade * (0.55f + 0.45f * rnd(seed));
            const size_t n = electro_.wall.size();
            for (int a = 0; a < 3; ++a) {
                const auto& w = electro_.wall[size_t(rnd(seed) * float(n)) % n];
                const float bx = electro_.x0 + (electro_.x1 - electro_.x0) * rnd(seed);
                const float by = electro_.y0 + (electro_.y1 - electro_.y0) * rnd(seed);
                arc(out, float(w.first) + 0.5f, float(w.second) + 0.5f, bx, by, seed, k);
            }
            for (int c = 0; c < 16; ++c) {
                const auto& w = electro_.wall[size_t(rnd(seed) * float(n)) % n];
                const float x = (float(w.first) + 0.5f) * F, y = (float(w.second) + 0.5f) * F;
                const float s = k * (0.4f + 0.6f * rnd(seed));
                splat(out, x, y, 1.1f * F, 225.0f, 240.0f, 255.0f, 0.9f * s);
                splat(out, x, y, 3.2f * F, 90.0f, 150.0f, 255.0f, 0.12f * s);
            }
        }
        for (const Flash& fl : flashes_) {
            const double age = t - fl.born;
            if (age < 0.0 || age > kFlashFrames) continue;
            // The whole room lights up for a moment.
            if (age < 8.0) {
                const int add = int(48.0 * (1.0 - age / 8.0));
                for (uint32_t& p : out) {
                    const int pr = std::min(255, int((p >> 16) & 255) + add * 3 / 4);
                    const int pg = std::min(255, int((p >> 8) & 255) + add * 7 / 8);
                    const int pb = std::min(255, int(p & 255) + add);
                    p = uint32_t(pr) << 16 | uint32_t(pg) << 8 | uint32_t(pb);
                }
            }
        }
    }
}

std::vector<BerzerkFx::Shine> BerzerkFx::shines(const Berzerk& b, double t) const {
    std::vector<Shine> out;
    const auto add = [&](Shine::Kind kind, float x, float y, Rgb c, float much) {
        if (much <= 0.0f) return;
        for (float& v : c) v *= std::min(1.0f, much);
        out.push_back({kind, x, y, c});
    };
    for (const Burst& s : bursts_) {
        const float age = float(t - s.born) + 1.0f, hot = std::clamp(1.0f - age / 10.0f, 0.0f, 1.0f);
        Rgb c = s.light;
        for (float& v : c) v += (1.0f - v) * 0.7f * hot; // white at first
        if (age > 0.0f) add(Shine::Burst, s.x, s.y, c, std::min(1.0f, age / 3.0f) * std::max(0.0f, 1.0f - age / float(kSparkFrames)));
    }
    if (const float age = float(t - shock_.born) + 1.0f; age > 0.0f && age < 120.0f)
        // It quivers, less than three times a second.
        add(Shine::Shock, shock_.x, shock_.y, {0.62f, 0.80f, 1.0f}, std::min(1.0f, age / 4.0f) * std::exp(-age / 34.0f) * (0.82f + 0.18f * std::cos(age * 0.30f)));
    for (const Zap& z : zaps_)
        if (const double age = t - z.born; age >= 0.0 && age <= double(z.life)) add(Shine::Zap, z.x, z.y, {0.55f, 0.75f, 1.0f}, 1.0f - float(age) / z.life);
    if (!b.game_running() || room_ == Room::Slide || room_ == Room::FadeOut) return out;
    float x = 0.0f, y = 0.0f;
    uint32_t colour = 0;
    if (const BerzerkPoses::Cel* cel = motion_.otto(t, !motion, x, y, colour))
        add(Shine::Otto, x + (float(cel->x) + float(cel->w) / 2.0f) / float(kF), y + (float(cel->y) + float(cel->h) / 2.0f) / float(kF), full(colour), 1.0f);
    for (int s = 0; s < Berzerk::kShotCount; ++s) {
        const uint16_t a = uint16_t(Berzerk::kShots + s * Berzerk::kShotSize);
        const int hx = b.peek(uint16_t(a + 2)), hy = b.peek(uint16_t(a + 3));
        if (!b.peek(a) || hx >= kW || hy >= kMazeHeight || prev_.size() != size_t(kW) * kH) continue;
        // Its colour, near its head; not a wall's.
        uint32_t c = 0;
        for (int j = std::max(0, hy - 2); j <= std::min(kH - 1, hy + 2) && !c; ++j)
            for (int i = std::max(0, hx - 2); i <= std::min(kW - 1, hx + 2) && !c; ++i)
                if (const uint32_t p = prev_[size_t(j) * kW + size_t(i)]; p && !wall_pixel(p)) c = p;
        if (!c) continue;
        float gx = 0.0f, gy = 0.0f;
        if (motion) motion_.shot_offset(s, t, gx, gy);
        add(Shine::Shot, float(hx) + 0.5f + gx, float(hy) + 0.5f + gy, full(c), 1.0f);
    }
    return out;
}

bool BerzerkFx::spill(double t, std::vector<uint32_t>& out, SpillBox& box) const {
    box = {};
    if (!explosions || (sparks_.empty() && flashes_.empty())) return false;
    return draw_spilt(kW * kF, kH * kF, kF, out, box, [&](SpillCanvas& to) { draw_explosions(to, t); });
}

// The robots' sparks, the player's death flash.
void BerzerkFx::draw_explosions(SpillCanvas& to, double t) const {
    const float F = float(kF);
    for (const Spark& s : sparks_) {
        const double age = t - s.born;
        if (age < 0.0 || age > s.life) continue;
        const float a = float(age);
        constexpr float drag = 0.09f;
        const float d = (1.0f - std::exp(-drag * a)) / drag;
        const float x = s.x + s.vx * d, y = s.y + s.vy * d;
        float r, g, bl;
        rgb(s.colour, r, g, bl);
        // The robot's hue at full brightness (the dark robots would not show).
        const float m = std::max({r, g, bl, 1.0f});
        r *= 255.0f / m;
        g *= 255.0f / m;
        bl *= 255.0f / m;
        // White hot at first, then the robot's colour, fading.
        const float hot = std::max(0.0f, 1.0f - a / 6.0f);
        r += (255.0f - r) * hot;
        g += (255.0f - g) * hot;
        bl += (230.0f - bl) * hot;
        const float fade = std::pow(1.0f - a / s.life, 1.5f);
        to.light(x * F, y * F, 1.6f * F, r, g, bl, 1.1f * fade);
        to.light(x * F, y * F, 4.0f * F, r, g, bl, 0.12f * fade);
    }
    for (const Flash& fl : flashes_) {
        const double age = t - fl.born;
        if (age < 0.0 || age > kFlashFrames) continue;
        const float u = float(age / kFlashFrames);
        const float radius = (6.0f + 24.0f * std::sqrt(u)) * F;
        const float k = (1.0f - u) * (1.0f - u);
        to.light(fl.x * F, fl.y * F, radius, 190.0f, 225.0f, 255.0f, 0.9f * k);
        to.light(fl.x * F, fl.y * F, 3.0f * F, 255.0f, 255.0f, 255.0f, 1.2f * k);
    }
}

} // namespace ae
