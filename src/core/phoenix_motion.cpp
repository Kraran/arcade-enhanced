#include "core/phoenix_motion.h"

#include "core/motion.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kMaxThing = 320;      // pixels: bigger is the mothership (not a thing)
constexpr int kMaxSide = 40;        // pixels across
constexpr double kMaxFrames = 12.0; // a picture shown longer: no glide to the next
constexpr float kMaxMove = 10.0f;   // pixels: further is not the same thing moving

bool bird_tile(uint8_t c) { return c >= 0x60 && c < 0xC0; } // small birds, bombs, birds near the mothership

uint64_t mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
    return h * 0xFF51AFD7ED558CCDULL;
}

} // namespace

void PhoenixMotion::reset() {
    things_.clear();
    owner_.clear();
    scroll_ = -1;
    scroll_frames_ = 0;
    scroll_t_ = scroll_last_ = -1e9;
    belt_ = {};
}

void PhoenixMotion::follow_belt(const Phoenix& p, double t) {
    // Find it: in a tile row of the background, 5C, tiles 60-6F, 5D.
    const int page = p.page();
    int row = -1, a = 0, b = 0;
    for (int r = 0; r < 32 && row < 0; ++r)
        for (int cx = 0; cx < 26; ++cx) {
            if (p.page_byte(page, 0x800 + (25 - cx) * 32 + r) != 0x5C) continue;
            int e = cx + 1;
            while (e < 26 && (p.page_byte(page, 0x800 + (25 - e) * 32 + r) & 0xF0) == 0x60) ++e;
            if (e < 26 && e - cx - 1 >= 4 && p.page_byte(page, 0x800 + (25 - e) * 32 + r) == 0x5D) {
                row = r;
                a = cx + 1;
                b = e;
                break;
            }
        }
    if (row < 0) {
        belt_ = {};
        return;
    }
    uint64_t look = 0;
    for (int cx = a; cx < b; ++cx) look = look * 131 + p.page_byte(page, 0x800 + (25 - cx) * 32 + row);
    // Its 8 lines on screen (the layer scrolls down as the register goes down).
    const int y0 = (row * 8 - p.scroll()) & 0xFF;
    std::vector<uint32_t> px(size_t(8) * size_t((b - a) * 8));
    for (int l = 0; l < 8; ++l)
        for (int x = a * 8; x < b * 8; ++x) px[size_t(l) * size_t((b - a) * 8) + size_t(x - a * 8)] = p.bg_rgb(x, (y0 + l) & 0xFF);
    if (row != belt_.row || a * 8 != belt_.x0 || b * 8 != belt_.x1) {
        belt_ = {};
        belt_.row = row;
        belt_.x0 = a * 8;
        belt_.x1 = b * 8;
        belt_.look = look;
        belt_.pixels = std::move(px);
        belt_.step_t = t;
        return;
    }
    if (look == belt_.look) return;
    // It turned: by the shift that lays the old lines best on the new ones
    // (its pattern repeats every two tiles); or not (0: it was hit).
    const int w = (b - a) * 8;
    int best = -1, step = 0;
    for (int k = 0; k <= 12; ++k) {
        const int sft = k == 0 ? 0 : (k <= 6 ? -k : k - 6); // 0 first: kept on a tie
        int n = 0;
        for (int l = 0; l < 8; ++l)
            for (int x = 0; x < w; ++x) {
                int from = x - sft;
                while (from < 0) from += kBeltPeriod;
                while (from >= w) from -= kBeltPeriod;
                if (from < 0) continue;
                n += belt_.pixels[size_t(l) * size_t(w) + size_t(from)] == px[size_t(l) * size_t(w) + size_t(x)];
            }
        if (n > best) {
            best = n;
            step = sft;
        }
    }
    if (step == 0) {
        // Not turned, only hit (a hole shot in it, turning with it from now
        // on): the same turn goes on.
        belt_.look = look;
        belt_.pixels = std::move(px);
        return;
    }
    const double frames = t - belt_.step_t;
    belt_.frames = frames >= 2.0 && frames <= 16.0 ? frames : 0.0;
    belt_.step = step;
    belt_.step_t = t;
    belt_.look = look;
    belt_.pixels = std::move(px);
}

bool PhoenixMotion::belt(double t, int& y0, int& x0, int& x1, float& offset) const {
    if (belt_.row < 0 || belt_.frames <= 0.0 || t - belt_.step_t >= 2.0 * belt_.frames) return false;
    y0 = (belt_.row * 8 - scroll_) & 0xFF;
    x0 = belt_.x0;
    x1 = belt_.x1;
    // From where it was to where it is, half a step ahead (as the birds).
    offset = (progress(t, belt_.step_t, belt_.frames) - 1.0f + kLead) * float(belt_.step);
    return true;
}

float PhoenixMotion::progress(double t, double start, double frames) {
    if (frames <= 0.0) return 1.0f;
    return float(std::clamp((t - start) / frames, 0.0, 1.0));
}

std::vector<PhoenixMotion::Thing> PhoenixMotion::find(const Phoenix& p, bool ship_dying) const {
    // The background's things are placed in the layer (down by its scroll):
    // the scroll alone does not change them.
    const int scroll = p.scroll();
    const size_t N = size_t(kW) * kH;
    std::vector<Thing> out;
    std::vector<uint32_t> colour(N);
    std::vector<uint8_t> mark(N);
    std::vector<int32_t> stack;
    for (int layer = 0; layer < 2; ++layer) {
        // A tile row has one code for eight adjacent pixels. Reject
        // non-moving tiles before decoding pens or looking up colours.
        std::fill(mark.begin(), mark.end(), uint8_t(0));
        for (int y = 0; y < kH; ++y) {
            if (layer && ship_dying && y >= 192) continue;
            for (int start = 0; start < kW; start += 8) {
                if (layer ? p.bg_code(start, y) < 0x80 : !bird_tile(p.fg_tile(start / 8, y / 8))) continue;
                for (int x = start; x < start + 8; ++x) {
                    const size_t i = size_t(y) * kW + size_t(x);
                    if (layer == 0) {
                        const auto f = p.fg_pixel(x, y);
                        if (!f.pixel) continue;
                        colour[i] = p.fg_rgb(f);
                    } else {
                        colour[i] = p.bg_rgb(x, y);
                        if (!(colour[i] & 0xffffff)) continue;
                    }
                    mark[i] = 1;
                }
            }
        }
        for (size_t i0 = 0; i0 < N; ++i0) {
            if (mark[i0] != 1) continue;
            Thing g;
            g.background = layer == 1;
            mark[i0] = 2;
            stack.assign(1, int32_t(i0));
            int x1 = 0, y1 = 0;
            const int lift = layer == 1 ? scroll : 0;
            g.lift = lift;
            g.x0 = kW;
            g.y0 = kH + 256;
            while (!stack.empty()) {
                const int32_t i = stack.back();
                stack.pop_back();
                g.px.push_back(i);
                const int cx = i % kW, cy = i / kW;
                g.x0 = std::min(g.x0, cx);
                g.y0 = std::min(g.y0, cy + lift);
                x1 = std::max(x1, cx);
                y1 = std::max(y1, cy + lift);
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= kW || ny >= kH) continue;
                        const size_t j = size_t(ny) * kW + size_t(nx);
                        if (mark[j] == 1) {
                            mark[j] = 2;
                            stack.push_back(int32_t(j));
                        }
                    }
            }
            if (int(g.px.size()) > kMaxThing || x1 - g.x0 >= kMaxSide || y1 - g.y0 >= kMaxSide) continue;
            std::sort(g.px.begin(), g.px.end());
            uint64_t h = mix(0, g.px.size());
            for (int32_t i : g.px) {
                const int x = i % kW, y = i / kW + lift;
                g.x += float(x);
                g.y += float(y);
                g.rgb.push_back(colour[size_t(i)]);
                h = mix(h, uint64_t((x - g.x0) | (y - g.y0) << 8) << 32 | (colour[size_t(i)] & 0xFFFFFF));
            }
            g.x /= float(g.px.size());
            g.y /= float(g.px.size());
            g.shape = h;
            out.push_back(std::move(g));
        }
    }
    return out;
}

const PhoenixMotion::Set& PhoenixMotion::rel_trips(const Thing& a, const Thing& b) {
    const int ox = b.x0 - a.x0, oy = b.y0 - a.y0;
    const uint64_t key = mix(mix(a.shape, b.shape), uint64_t((ox + 128) | (oy + 128) << 8));
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    if (cache_.size() > 4096) cache_.clear();
    struct P {
        int x, y;
        uint32_t rgb;
    };
    auto pixels = [&](const Thing& k) {
        std::vector<P> v;
        for (size_t n = 0; n < k.px.size(); ++n)
            v.push_back({k.px[n] % kW - a.x0, k.px[n] / kW + k.lift - a.y0, k.rgb[n] & 0xFFFFFF});
        return v;
    };
    const std::vector<P> pa = pixels(a), pb = pixels(b);
    // How the picture moved: the shift that lays most of the old pixels on
    // new ones of the same colour (the nearest of the best).
    std::unordered_map<int, uint32_t> at_b;
    for (const P& q : pb) at_b[(q.y + 64) * 256 + q.x + 64] = q.rgb;
    auto same = [&](const std::unordered_map<int, uint32_t>& at, const P& q, int dx, int dy) {
        auto f = at.find((q.y + dy + 64) * 256 + q.x + dx + 64);
        return f != at.end() && f->second == q.rgb;
    };
    int ax = 0, ay = 0, best = -1, best_d = 0;
    for (int dy = -8; dy <= 8; ++dy)
        for (int dx = -8; dx <= 8; ++dx) {
            int n = 0;
            for (const P& q : pa) n += same(at_b, q, dx, dy);
            const int d = dx * dx + dy * dy;
            if (n > best || (n == best && d < best_d)) {
                best = n;
                best_d = d;
                ax = dx;
                ay = dy;
            }
        }
    // The pixels found on both pictures travel as one piece. The others
    // (the wings' changes) go from the old picture to the new one: each
    // to a distinct one, the shortest trips overall (a change of colour
    // costs as a 4 pixel trip), as Galaga's wing beats; those left over, or
    // too far, fade out of the old picture or into the new one, moving
    // with it.
    std::unordered_map<int, uint32_t> at_a;
    for (const P& q : pa) at_a[(q.y + 64) * 256 + q.x + 64] = q.rgb;
    std::vector<Rel> out;
    std::vector<P> gone, come; // old pixels not kept (placed as moved), new ones not found
    for (const P& q : pa) {
        if (same(at_b, q, ax, ay))
            out.push_back({int8_t(q.x), int8_t(q.y), int8_t(q.x + ax), int8_t(q.y + ay), q.rgb | 0xFF000000u,
                           q.rgb | 0xFF000000u, int8_t(ax), int8_t(ay), uint8_t(kTravel)});
        else
            gone.push_back({q.x + ax, q.y + ay, q.rgb});
    }
    for (const P& q : pb)
        if (!same(at_a, q, -ax, -ay)) come.push_back(q);
    // A new pose (a diving bird turning): too little in common to blend.
    // The thing glides as one, the old picture to half way, the new one
    // from there.
    if (best * 2 < int(std::max(pa.size(), pb.size()))) {
        // Is the new pose the old one turned? The angle that lays most of the
        // old picture, turned about its centre, on the new one about its own.
        Set set;
        for (const P& q : pa) set.acx += float(q.x), set.acy += float(q.y);
        for (const P& q : pb) set.bcx += float(q.x), set.bcy += float(q.y);
        set.acx /= float(pa.size());
        set.acy /= float(pa.size());
        set.bcx /= float(pb.size());
        set.bcy /= float(pb.size());
        auto laid = [&](float angle) {
            const float c = std::cos(angle), sn = std::sin(angle);
            int n = 0;
            for (const P& q : pa) {
                const float x = float(q.x) - set.acx, y = float(q.y) - set.acy;
                const int tx = int(std::lround(set.bcx + x * c - y * sn)), ty = int(std::lround(set.bcy + x * sn + y * c));
                auto f = at_b.find((ty + 64) * 256 + tx + 64);
                n += f != at_b.end() && f->second == q.rgb;
            }
            return n;
        };
        constexpr float kDeg = 3.14159265f / 180.0f;
        const int still = laid(0.0f);
        int turned = still;
        float angle = 0.0f;
        for (int d = -150; d <= 150; d += 5) {
            if (!d) continue;
            const int n = laid(float(d) * kDeg);
            if (n > turned || (n == turned && std::abs(float(d) * kDeg) < std::abs(angle))) {
                turned = n;
                angle = float(d) * kDeg;
            }
        }
        if (turned >= still + 3 && turned * 5 >= int(std::max(pa.size(), pb.size())) * 2) {
            set.turn = angle;
            ax = int(std::lround(set.bcx - set.acx));
            ay = int(std::lround(set.bcy - set.acy));
        }
        // The thing glides as one, the old picture to half way, the new one from there.
        for (const P& q : pa)
            set.rel.push_back({int8_t(q.x), int8_t(q.y), int8_t(q.x + ax), int8_t(q.y + ay), q.rgb | 0xFF000000u,
                               q.rgb | 0xFF000000u, int8_t(ax), int8_t(ay), uint8_t(kFirstHalf)});
        for (const P& q : pb)
            set.rel.push_back({int8_t(q.x - ax), int8_t(q.y - ay), int8_t(q.x), int8_t(q.y), q.rgb | 0xFF000000u,
                               q.rgb | 0xFF000000u, int8_t(ax), int8_t(ay), uint8_t(kSecondHalf)});
        return cache_.emplace(key, std::move(set)).first->second;
    }
    std::vector<char> gone_used(gone.size(), 0), come_used(come.size(), 0);
    if (!gone.empty() && !come.empty() && gone.size() * come.size() <= 160 * 160) {
        const bool flip = gone.size() > come.size();
        const std::vector<P>& rows = flip ? come : gone;
        const std::vector<P>& cols = flip ? gone : come;
        std::vector<std::vector<double>> c(rows.size(), std::vector<double>(cols.size()));
        for (size_t i = 0; i < rows.size(); ++i)
            for (size_t j = 0; j < cols.size(); ++j) {
                const int dx = rows[i].x - cols[j].x, dy = rows[i].y - cols[j].y;
                c[i][j] = double(dx * dx + dy * dy) + (rows[i].rgb != cols[j].rgb ? 16.0 : 0.0);
            }
        const std::vector<int> col = min_cost_assignment(c);
        for (size_t i = 0; i < rows.size(); ++i) {
            const size_t j = size_t(col[i]);
            const P& g = flip ? cols[j] : rows[i];
            const P& n = flip ? rows[i] : cols[j];
            const int dx = g.x - n.x, dy = g.y - n.y;
            if (dx * dx + dy * dy > 25) continue; // too far: they fade
            (flip ? come_used[i] : gone_used[i]) = 1;
            (flip ? gone_used[j] : come_used[j]) = 1;
            // From the old place (before the move) to the new one; drawn
            // with the whole picture's move plus its own.
            out.push_back({int8_t(g.x - ax), int8_t(g.y - ay), int8_t(n.x), int8_t(n.y), g.rgb | 0xFF000000u,
                           n.rgb | 0xFF000000u, int8_t(ax), int8_t(ay), uint8_t(kMorph)});
        }
    }
    for (size_t i = 0; i < gone.size(); ++i)
        if (!gone_used[i])
            out.push_back({int8_t(gone[i].x - ax), int8_t(gone[i].y - ay), int8_t(gone[i].x), int8_t(gone[i].y),
                           gone[i].rgb | 0xFF000000u, gone[i].rgb | 0xFF000000u, int8_t(ax), int8_t(ay),
                           uint8_t(kFadeOut)});
    for (size_t j = 0; j < come.size(); ++j)
        if (!come_used[j])
            out.push_back({int8_t(come[j].x - ax), int8_t(come[j].y - ay), int8_t(come[j].x), int8_t(come[j].y),
                           come[j].rgb | 0xFF000000u, come[j].rgb | 0xFF000000u, int8_t(ax), int8_t(ay),
                           uint8_t(kFadeIn)});
    Set set;
    set.rel = std::move(out);
    return cache_.emplace(key, std::move(set)).first->second;
}

void PhoenixMotion::update(const Phoenix& p, double t, bool ship_dying) {
    // The background's scroll: the content moves down as the register goes down.
    const int s = p.scroll();
    if (scroll_ < 0) {
        scroll_ = s;
        scroll_t_ = scroll_last_ = t;
    } else if (s != scroll_) {
        const int down = int(int8_t(uint8_t(scroll_ - s)));
        const double frames = t - scroll_last_;
        scroll_from_ = down;
        scroll_frames_ = std::abs(down) <= 3 && frames >= 1.0 && frames <= 8.0 ? frames : 0.0;
        scroll_t_ = scroll_last_ = t;
        scroll_ = s;
    }

    follow_belt(p, t);
    std::vector<Thing> now = find(p, ship_dying);
    // Each thing to the nearest of the last frame, same layer, like size
    // (closest pairs first).
    struct Pair {
        float d;
        int g, k;
    };
    std::vector<Pair> pairs;
    for (size_t g = 0; g < now.size(); ++g)
        for (size_t k = 0; k < things_.size(); ++k) {
            if (now[g].background != things_[k].background) continue;
            const float dx = now[g].x - things_[k].x, dy = now[g].y - things_[k].y;
            const float d = dx * dx + dy * dy;
            const int a = int(now[g].px.size()), b = int(things_[k].px.size());
            if (d <= kMaxMove * kMaxMove && std::abs(a - b) <= std::max(10, (a + b) * 2 / 10))
                pairs.push_back({d, int(g), int(k)});
        }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.d < b.d; });
    std::vector<int> match(now.size(), -1);
    std::vector<uint8_t> used(things_.size(), 0);
    for (const Pair& q : pairs)
        if (match[size_t(q.g)] < 0 && !used[size_t(q.k)]) {
            match[size_t(q.g)] = q.k;
            used[size_t(q.k)] = 1;
        }
    for (size_t g = 0; g < now.size(); ++g) {
        Thing& k = now[g];
        if (match[g] < 0) {
            k.step_t = t;
            continue;
        }
        Thing& old = things_[size_t(match[g])];
        if (k.shape == old.shape && k.x0 == old.x0 && k.y0 == old.y0) {
            // Unchanged: the glide goes on.
            k.step_t = old.step_t;
            k.frames = old.frames;
            k.dx = old.dx;
            k.dy = old.dy;
            k.own.swap(old.own);
            k.turn = old.turn;
            k.from_cx = old.from_cx;
            k.from_cy = old.from_cy;
            k.to_cx = old.to_cx;
            k.to_cy = old.to_cy;
            continue;
        }
        // A new picture: glide from the old one over the time it stayed.
        k.step_t = t;
        const double frames = t - old.step_t;
        k.dx = k.x - old.x;
        k.dy = k.y - old.y;
        if (frames < 2.0 || frames > kMaxFrames) continue;
        k.frames = frames;
        const Set& set = rel_trips(old, k);
        const std::vector<Rel>& rel = set.rel;
        k.turn = set.turn;
        k.from_cx = float(old.x0) + set.acx;
        k.from_cy = float(old.y0) + set.acy;
        k.to_cx = float(old.x0) + set.bcx;
        k.to_cy = float(old.y0) + set.bcy;
        k.own.reserve(rel.size());
        for (const Rel& r : rel)
            k.own.push_back({int16_t(old.x0 + r.fx), int16_t(old.y0 + r.fy), int16_t(old.x0 + r.tx),
                             int16_t(old.y0 + r.ty), r.from_rgb, r.to_rgb, r.sx, r.sy, r.kind});
    }
    things_.swap(now);
    owner_.assign(size_t(kW) * kH, -1);
    for (size_t k = 0; k < things_.size(); ++k)
        for (int32_t i : things_[k].px) owner_[size_t(i)] = int16_t(k);
}

std::vector<PhoenixMotion::Shown> PhoenixMotion::shown(double t) const {
    std::vector<Shown> v;
    for (const Thing& k : things_) {
        if (!showing(k, t)) continue;
        // The background's trips are in the layer: placed by its scroll.
        const float shift = k.background ? scroll_offset(t) - float(scroll_) : 0.0f;
        v.push_back({&k.own, progress(t, k.step_t, k.frames), k.background, &k.px, shift, kLead * float(k.own.front().sx), kLead * float(k.own.front().sy),
                     k.turn, k.from_cx, k.from_cy, k.to_cx, k.to_cy});
    }
    return v;
}

bool PhoenixMotion::showing(const Thing& k, double t) {
    // Held at the end of its glide for as long again (a step that comes
    // late), then back to the game's place.
    return !k.own.empty() && t - k.step_t < 2.0 * k.frames;
}

int PhoenixMotion::moving(double t) const { return int(shown(t).size()); }

bool PhoenixMotion::offset(int x, int y, double t, float& ox, float& oy) const {
    ox = oy = 0.0f;
    if (x < 0 || y < 0 || x >= kW || y >= kH || owner_.size() != size_t(kW) * kH) return false;
    const int id = owner_[size_t(y) * kW + size_t(x)];
    if (id < 0) return false;
    const Thing& k = things_[size_t(id)];
    if (!showing(k, t)) return false;
    const float u = progress(t, k.step_t, k.frames);
    ox = (u - 1.0f + kLead) * float(k.own.front().sx);
    oy = (u - 1.0f + kLead) * float(k.own.front().sy);
    return true;
}

float PhoenixMotion::scroll_offset(double t) const {
    if (scroll_frames_ <= 0.0 || t - scroll_t_ >= scroll_frames_) return 0.0f;
    return -(1.0f - progress(t, scroll_t_, scroll_frames_)) * float(scroll_from_);
}

} // namespace ae
