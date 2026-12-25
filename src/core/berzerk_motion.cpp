#include "core/berzerk_motion.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

// The walls are drawn in blue alone (everything else has red or green).
bool wall_pixel(uint32_t c) { return c != 0 && (c & 0xFFFF00) == 0; }

// Calls f(x, y) for each lit pixel of a picture of the ROM placed at (left,
// top); false if it is not one of the things' pictures.
template <class F>
bool each_pixel(const Berzerk& b, int left, int top, uint16_t picture, F&& f) {
    const int w = b.peek(picture), h = b.peek(uint16_t(picture + 1));
    if (picture < 0x1000 || w < 1 || w > 2 || h < 6 || h > 24) return false;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w * 8; ++c)
            if (b.peek(uint16_t(picture + 2 + r * w + c / 8)) >> (7 - c % 8) & 1) f(left + c, top + r);
    return true;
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

bool BerzerkMotion::found(const Berzerk& b, const Place& p, const std::vector<uint32_t>& picture) {
    bool all = true, any = false;
    const bool ok = each_pixel(b, p.x, p.y, p.picture, [&](int x, int y) {
        any = true;
        all = all && x < kW && y < kH && picture[size_t(y) * kW + size_t(x)] != 0;
    });
    return ok && all && any;
}

void BerzerkMotion::update(const Berzerk& b, const std::vector<uint32_t>& picture) {
    if (valid_ && b.frame_count() != frame_ + 1) reset(); // not the next frame: a state, a rewind
    frame_ = b.frame_count();
    valid_ = true;
    const double f = double(frame_);
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        Thing& th = things_[size_t(i)];
        auto& pixels = pixels_[size_t(i)];
        pixels.clear();
        const uint16_t rec = uint16_t(Berzerk::kObjects + i * Berzerk::kObjectSize);
        const uint8_t flags = b.peek(uint16_t(rec + Berzerk::kObjectFlags));
        if (!b.game_running() || !(flags & 0x7F) || (flags & 0x80)) { // free, or blowing up
            th = {};
            continue;
        }
        const Place record{b.peek(uint16_t(rec + Berzerk::kObjectX)), b.peek(uint16_t(rec + Berzerk::kObjectY)),
                           uint16_t(b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8)};
        if (!th.has_record || record != th.record) {
            th.last = th.record;
            th.has_last = th.has_record;
            th.record = record;
            th.has_record = true;
        }
        // Drawn as the record says, or not yet: as it said before.
        Place at = th.record;
        bool seen = found(b, at, picture);
        if (!seen && th.has_last) seen = found(b, at = th.last, picture);
        if (!seen) {
            th.known = false;
            continue;
        }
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
            th.now = {f, std::max(pace + kSpare, pace * kSpareShare), th.before.x(f), th.before.y(f), double(at.x), double(at.y)};
        } else if (f - th.stepped > kLongestStep) {
            th.resting = true;
        }
        th.at = at;
        th.known = true;
        each_pixel(b, at.x, at.y, at.picture, [&](int x, int y) {
            pixels.push_back({uint8_t(x), uint8_t(y), picture[size_t(y) * kW + size_t(x)]});
        });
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

std::vector<BerzerkMotion::Shown> BerzerkMotion::lift(double t, std::vector<uint32_t>& picture) const {
    std::vector<Shown> out;
    if (!valid_ || picture.size() != size_t(kW) * kH) return out;
    for (int i = 0; i < Berzerk::kObjectCount; ++i) {
        Shown s;
        if (!offset(i, t, s.dx, s.dy) || (std::abs(s.dx) < 1e-3f && std::abs(s.dy) < 1e-3f)) continue;
        s.pixels = pixels_[size_t(i)];
        out.push_back(std::move(s));
    }
    for (int n = 0; n < Berzerk::kShotCount; ++n) {
        const Shot& s = shots_[size_t(n)];
        Shown shown;
        shot_offset(n, t, shown.dx, shown.dy);
        const int steps = std::max(std::abs(s.x - s.tail_x), std::abs(s.y - s.tail_y));
        if ((std::abs(shown.dx) < 1e-3f && std::abs(shown.dy) < 1e-3f) || steps > 24) continue;
        for (int k = 0; k <= steps; ++k) {
            const int x = steps ? s.tail_x + (s.x - s.tail_x) * k / steps : s.x, y = steps ? s.tail_y + (s.y - s.tail_y) * k / steps : s.y;
            if (x >= kW || y >= kH) continue;
            const uint32_t c = picture[size_t(y) * kW + size_t(x)];
            if (c && !wall_pixel(c)) shown.pixels.push_back({uint8_t(x), uint8_t(y), c});
        }
        out.push_back(std::move(shown));
    }
    for (const Shown& s : out)
        for (const Pixel& p : s.pixels) picture[size_t(p.y) * kW + size_t(p.x)] = 0;
    return out;
}

} // namespace ae
