#include "core/berzerk_motion.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace ae {

namespace {

// The walls are drawn in blue alone (everything else has red or green).
bool wall_pixel(uint32_t c) { return c != 0 && (c & 0xFFFF00) == 0; }

// Calls f(x, y) for each lit pixel of a picture of the ROM placed at (left,
// top); false if it is not one of the things' pictures.
template <class F>
bool each_pixel(const Berzerk& b, int left, int top, uint16_t picture, F&& f) {
    const int w = b.peek(picture), h = b.peek(uint16_t(picture + 1));
    if (picture < 0x1000 || w < 1 || w > 2 || h < 2 || h > 24) return false;
    top += BerzerkPoses::drop(b, picture);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w * 8; ++c)
            if (b.peek(uint16_t(picture + 2 + r * w + c / 8)) >> (7 - c % 8) & 1) f(left + c, top + r);
    return true;
}

// Those that meet the walls and the others: the picture may have a few pixels
// more or less of them.
bool mixes(uint16_t picture) {
    const BerzerkPoses::Kind kind = BerzerkPoses::kind(picture);
    return kind == BerzerkPoses::Kind::Otto || kind == BerzerkPoses::Kind::Burst || kind == BerzerkPoses::Kind::Dying;
}

} // namespace

double BerzerkMotion::Glide::x(double t) const { return x0 + (x1 - x0) * std::clamp((t - start) / frames, 0.0, 1.0); }
double BerzerkMotion::Glide::y(double t) const { return y0 + (y1 - y0) * std::clamp((t - start) / frames, 0.0, 1.0); }

void BerzerkMotion::reset() {
    things_.fill({});
    for (auto& p : pixels_) p.clear();
    shots_.fill({});
    valid_ = false;
}

double BerzerkMotion::found(const Berzerk& b, int i, const Place& p, const std::vector<uint32_t>& picture) const {
    if (p.picture == BerzerkPoses::kBurstLast) return 1.0; // nothing to see
    // Its pixels: lit, unless there was something under it.
    std::vector<std::pair<int, bool>> own;
    int right = 0;
    each_pixel(b, p.x, p.y, p.picture, [&](int x, int y) {
        if (x < 0 || y < 0 || x >= kW || y >= kH) return;
        const bool drawn = (picture[size_t(y) * kW + size_t(x)] != 0) != wall(x, y);
        own.push_back({y * kW + x, drawn});
        right += drawn;
    });
    if (own.empty()) return 0.0;
    int best = right;
    if (mixes(p.picture) && right < int(own.size()))
        for (int k = 0; k < Berzerk::kObjectCount; ++k) {
            const Thing& o = things_[size_t(k)];
            if (k == i) continue;
            for (int n = 0; n < o.record_count; ++n) {
                const Place& q = o.records[size_t(n)];
                if (std::abs(q.x - p.x) > 16 || std::abs(q.y - p.y) > 48) continue;
                int with = right;
                each_pixel(b, q.x, q.y, q.picture, [&](int x, int y) {
                    for (const auto& [at, drawn] : own)
                        if (at == y * kW + x) with += drawn ? -1 : 1;
                });
                best = std::max(best, with);
            }
        }
    return double(best) / double(own.size());
}

bool BerzerkMotion::alone(int i) const {
    const Thing& th = things_[size_t(i)];
    for (int k = 0; k < Berzerk::kObjectCount; ++k) {
        const Thing& o = things_[size_t(k)];
        if (k == i || !o.record_count) continue;
        if (std::abs(o.records[0].x - th.at.x) < 20 && std::abs(o.records[0].y - th.at.y - th.drop) < 24) return false;
    }
    return true;
}

double BerzerkMotion::Thing::pose(double t) const { return std::clamp((t - posed + 1.0) / pose_frames, 0.0, 1.0); }
double BerzerkMotion::Thing::step(double t) const { return step0 + (otto + 0.5 - step0) * pose(t); }

// The game has a new drawing, seen in the frame f: how the last one gets there.
void BerzerkMotion::follow(Thing& th, const Place& at, double f) {
    using Kind = BerzerkPoses::Kind;
    const Kind kind = BerzerkPoses::kind(at.picture);
    const double held = f - th.posed;
    if (!th.known || (kind != th.kind && !(kind == Kind::Burst && th.kind == Kind::Robot))) {
        th.from = at.picture; // another thing: as it is
        th.pose_pace = 0.0;
        th.pose_frames = kind == Kind::Otto ? kFirstPose : 1.0;
        th.otto = BerzerkPoses::otto_step(at.picture, -100);
        th.step0 = th.otto;
    } else {
        // Turned from the drawing it is nearer to.
        th.from = th.pose(f - 1.0) >= 0.5 ? th.at.picture : th.from;
        if (held <= 2.0 * kLongestStep) th.pose_pace = th.pose_pace > 0.0 ? 0.5 * (th.pose_pace + held) : held;
        const double pace = th.pose_pace > 0.0 ? std::min(th.pose_pace, 2.0 * kLongestStep) : kFirstPose;
        if (kind == Kind::Otto) {
            const double shown = th.step(f - 1.0);
            const int step = BerzerkPoses::otto_step(at.picture, th.otto);
            // One round is as another: the numbers stay small.
            const int back = step >= 2 * BerzerkPoses::kOttoPeriod ? BerzerkPoses::kOttoPeriod : 0;
            th.step0 = std::abs(shown - step) <= 2.0 ? shown - back : step - back;
            th.otto = step - back;
            th.pose_frames = pace;
        } else if (kind == Kind::Player) {
            const bool aims = at.picture >= 0x1309 && at.picture < 0x1391;
            th.pose_frames = aims ? kArmPose : kPlayerPose;
        } else if (kind == Kind::Dying) {
            th.pose_frames = kPlayerPose;
        } else if (at.picture == BerzerkPoses::kBurstLast) {
            th.pose_frames = kBurstEnd;
        } else {
            th.pose_frames = pace;
        }
    }
    th.kind = kind;
    th.posed = f;
}

void BerzerkMotion::update(const Berzerk& b, const std::vector<uint32_t>& picture, const std::vector<uint8_t>& walls, uint32_t wall_colour) {
    if (valid_ && b.frame_count() != frame_ + 1) reset(); // not the next frame: a state, a rewind
    cels_.prepare(b);
    walls_ = walls;
    wall_colour_ = wall_colour;
    frame_ = b.frame_count();
    valid_ = true;
    const double f = double(frame_);
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        Thing& th = things_[size_t(i)];
        auto& pixels = pixels_[size_t(i)];
        pixels.clear();
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        const uint8_t flags = b.peek(uint16_t(rec + Berzerk::kObjectFlags));
        const Place record{b.peek(uint16_t(rec + Berzerk::kObjectX)), b.peek(uint16_t(rec + Berzerk::kObjectY)),
                           uint16_t(b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8)};
        // Free, or gone. (Bit 7, hit, comes on before the first drawing of the
        // burst, and Evil Otto has it whenever it touches something.)
        if (!b.game_running() || !(flags & 0x7F) || ((flags & 0x80) && !cels_.ready())) {
            th = {};
            continue;
        }
        if (!th.record_count || record != th.records[0]) {
            std::move_backward(th.records.begin(), th.records.end() - 1, th.records.end());
            th.records[0] = record;
            th.record_count = std::min(th.record_count + 1, int(th.records.size()));
        }
        // Drawn as the record says, or not yet: as it said before. A robot is
        // often drawn, then moved in the same frame: its new drawing is where
        // the record said it was.
        Place at = record;
        double share = 0.0;
        auto look = [&](const Place& p) {
            if (share < 1.0)
                if (const double s = found(b, i, p, picture); s > share) share = s, at = p;
        };
        for (int n = 0; n < th.record_count; ++n) {
            look(th.records[size_t(n)]);
            if (n + 1 < th.record_count) look({th.records[size_t(n + 1)].x, th.records[size_t(n + 1)].y, th.records[size_t(n)].picture});
        }
        bool seen = share >= (mixes(at.picture) ? 0.7 : 1.0);
        if (seen && at.picture == BerzerkPoses::kBurstLast) seen = th.known && th.kind == BerzerkPoses::Kind::Burst && f - th.posed <= kBurstEnd + 2.0 * kLongestStep;
        if (!seen) {
            th.known = false;
            continue;
        }
        if (!th.known || at.picture != th.at.picture) follow(th, at, f);
        const int dx = at.x - th.at.x, dy = at.y - th.at.y;
        if (!th.known || std::max(std::abs(dx), std::abs(dy)) > kMaxStep) {
            th.now = {f, 1.0, double(at.x), double(at.y), double(at.x), double(at.y)};
            th.before = th.now;
            th.stepped = f;
            th.pace = 0.0;
            th.resting = true;
        } else if (dx || dy) {
            const double waited = f - th.stepped;
            if (!th.resting && waited <= kLongestStep) th.pace = th.pace > 0.0 ? th.pace + kPaceWeight * (waited - th.pace) : waited;
            th.stepped = f;
            th.resting = false;
            th.before = th.now;
            // From where it is shown; the first step, at the player's pace.
            const double pace = th.pace > 0.0 ? th.pace : 2.0;
            auto start = [](double shown, int to) { return std::clamp(shown, to - kFarthest, to + kFarthest); };
            th.now = {f, std::max(pace + kSpare, pace * kSpareShare), start(th.before.x(f), at.x), start(th.before.y(f), at.y), double(at.x), double(at.y)};
        } else if (f - th.stepped > kLongestStep) {
            th.resting = true;
        }
        th.at = at;
        th.drop = BerzerkPoses::drop(b, at.picture);
        th.known = true;
        std::vector<std::pair<uint32_t, int>> colours;
        each_pixel(b, at.x, at.y, at.picture, [&](int x, int y) {
            if (x < 0 || y < 0 || x >= kW || y >= kH) return;
            const uint32_t c = picture[size_t(y) * kW + size_t(x)];
            pixels.push_back({uint8_t(x), uint8_t(y), c});
            if (!c || (wall_pixel(c) && th.kind != BerzerkPoses::Kind::Dying)) return; // (the dying player goes through every colour)
            const auto known = std::find_if(colours.begin(), colours.end(), [&](const auto& k) { return k.first == c; });
            if (known == colours.end()) colours.push_back({c, 1});
            else ++known->second;
        });
        // The colour most of it has: the others are of who is over it.
        const auto most = std::max_element(colours.begin(), colours.end(), [](const auto& p, const auto& q) { return p.second < q.second; });
        if (most != colours.end() && (!th.rgb || th.kind != BerzerkPoses::Kind::Otto || alone(i))) th.rgb = most->first;
    }
    for (int s = 0; s < Berzerk::kShotCount; ++s) {
        const uint16_t a = uint16_t(Berzerk::kShots + s * Berzerk::kShotSize);
        Shot now;
        now.on = b.game_running() && b.peek(a) != 0;
        now.x = b.peek(uint16_t(a + 2));
        now.y = b.peek(uint16_t(a + 3));
        now.tail_x = b.peek(uint16_t(a + 6));
        now.tail_y = b.peek(uint16_t(a + 7));
        const Shot& was = shots_[size_t(s)];
        if (now.on && was.on && std::max(std::abs(now.x - was.x), std::abs(now.y - was.y)) <= 4) {
            now.dx = now.x - was.x;
            now.dy = now.y - was.y;
        }
        shots_[size_t(s)] = now;
    }
}

bool BerzerkMotion::offset(int i, double t, float& dx, float& dy) const {
    const Thing& th = things_[size_t(i)];
    if (!valid_ || !th.known) return false;
    const Glide& g = t < th.now.start ? th.before : th.now;
    dx = float(g.x(t) - th.at.x);
    dy = float(g.y(t) - th.at.y);
    return true;
}

bool BerzerkMotion::drawn(int i, int& x, int& y) const {
    const Thing& th = things_[size_t(i)];
    x = th.at.x;
    y = th.at.y;
    return valid_ && th.known;
}

void BerzerkMotion::shot_offset(int s, double t, float& dx, float& dy) const {
    const Shot& shot = shots_[size_t(s)];
    const float back = valid_ && shot.on ? float(std::clamp(double(frame_) - t, 0.0, 1.0)) : 0.0f;
    dx = -back * float(shot.dx);
    dy = -back * float(shot.dy);
}

const BerzerkPoses::Cel* BerzerkMotion::shown(int i, double t, float& x, float& y) const {
    using Kind = BerzerkPoses::Kind;
    const Thing& th = things_[size_t(i)];
    float dx = 0.0f, dy = 0.0f;
    if (!cels_.ready() || th.kind == Kind::Other || !offset(i, t, dx, dy)) return nullptr;
    x = float(th.at.x) + dx;
    y = float(th.at.y) + dy;
    if (th.kind == Kind::Otto) {
        double drop = 0.0;
        double step = th.step(t);
        // Without the in-between pictures, the bounce with the game's drawings.
        if (!poses && step < 0.0) step = std::floor(step);
        const BerzerkPoses::Cel* cel = &cels_.otto(step, drop);
        if (!poses && step >= 0.0) cel = &cels_.between(th.at.picture, th.at.picture, 1.0);
        y += float(drop);
        return cel;
    }
    if (!poses) return &cels_.between(th.at.picture, th.at.picture, 1.0);
    return &cels_.between(th.from, th.at.picture, th.pose(t));
}

const BerzerkPoses::Cel* BerzerkMotion::otto(double t, bool still, float& x, float& y, uint32_t& rgb) const {
    for (int i = 0; i < Berzerk::kObjectCount; ++i)
        if (const Thing& th = things_[size_t(i)]; valid_ && th.known && th.kind == BerzerkPoses::Kind::Otto) {
            rgb = th.rgb;
            if (!still) return shown(i, t, x, y);
            x = float(th.at.x);
            y = float(th.at.y + th.drop);
            return &cels_.between(th.at.picture, th.at.picture, 1.0);
        }
    return nullptr;
}

int BerzerkMotion::in_between(double t) const {
    int n = 0;
    for (const Thing& th : things_) {
        const double u = th.pose(t);
        n += valid_ && poses && th.known && cels_.ready() && (th.kind == BerzerkPoses::Kind::Otto || th.from != th.at.picture) && u > 0.0 && u < 1.0;
    }
    return n;
}

std::vector<BerzerkMotion::Shown> BerzerkMotion::lift(double t, std::vector<uint32_t>& picture) const {
    std::vector<Shown> out;
    if (!valid_ || picture.size() != size_t(kW) * kH) return out;
    // The shots first, from the picture still whole; drawn over the others.
    std::vector<Shown> shots;
    for (int n = 0; n < Berzerk::kShotCount; ++n) {
        const Shot& s = shots_[size_t(n)];
        Shown moved;
        shot_offset(n, t, moved.dx, moved.dy);
        const int steps = std::max(std::abs(s.x - s.tail_x), std::abs(s.y - s.tail_y));
        if ((std::abs(moved.dx) < 1e-3f && std::abs(moved.dy) < 1e-3f) || steps > 24) continue;
        for (int k = 0; k <= steps; ++k) {
            const int x = steps ? s.tail_x + (s.x - s.tail_x) * k / steps : s.x, y = steps ? s.tail_y + (s.y - s.tail_y) * k / steps : s.y;
            if (x >= kW || y >= kH) continue;
            const uint32_t c = picture[size_t(y) * kW + size_t(x)];
            if (c && !wall_pixel(c)) moved.pixels.push_back({uint8_t(x), uint8_t(y), c});
        }
        shots.push_back(std::move(moved));
    }
    for (const Shown& s : shots)
        for (const Pixel& p : s.pixels) picture[size_t(p.y) * kW + size_t(p.x)] = 0;
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        const Thing& th = things_[size_t(i)];
        Shown s;
        if (!offset(i, t, s.dx, s.dy)) continue;
        s.cel = shown(i, t, s.x, s.y);
        s.rgb = th.rgb;
        if (!s.cel) {
            if (std::abs(s.dx) < 1e-3f && std::abs(s.dy) < 1e-3f) continue;
            s.pixels = pixels_[size_t(i)];
        }
        // What was under it: a wall, or nothing. Evil Otto leaves its colour on
        // the walls it goes through, in blocks of 4 x 4 pixels.
        for (const Pixel& p : pixels_[size_t(i)]) picture[size_t(p.y) * kW + size_t(p.x)] = wall(p.x, p.y) ? wall_colour_ : 0;
        if (th.kind == BerzerkPoses::Kind::Otto && !pixels_[size_t(i)].empty()) {
            const int top = pixels_[size_t(i)].front().y;
            for (int y = std::max(0, top - 4); y < std::min(kH, top + 14); ++y)
                for (int x = std::max(0, th.at.x - 4); x < std::min(kW, th.at.x + 14); ++x)
                    if (uint32_t& c = picture[size_t(y) * kW + size_t(x)]; c == th.rgb && wall(x, y)) c = wall_colour_;
        }
        out.push_back(std::move(s));
    }
    out.insert(out.end(), std::make_move_iterator(shots.begin()), std::make_move_iterator(shots.end()));
    return out;
}

} // namespace ae
