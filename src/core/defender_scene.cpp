#include "core/defender_scene.h"

#include "core/defender_motion.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kWorldWidth = 2048;
constexpr std::array<double, 3> kSpeed = {0.25, 0.5, 1.0}; // of the far range, the near one, the ground
constexpr uint8_t kBetweenShips = 0x7F;
constexpr uint8_t kNowhere = 0x77; // in hyperspace, or the end of a wave
constexpr int kSides = 2; // pixels of `owner` to a game pixel

float noise(int x, int y) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return float((h ^ h >> 16) & 0xFFFF) / 65535.0f;
}
float smooth_noise(float x, float y) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int i = int(fx), j = int(fy);
    float u = x - fx, v = y - fy;
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = noise(i, j), b = noise(i + 1, j), c = noise(i, j + 1), d = noise(i + 1, j + 1);
    return (a + (b - a) * u) * (1.0f - v) + (c + (d - c) * u) * v;
}
float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// `c` times n / 256, its alpha too.
uint32_t dimmed(uint32_t c, uint32_t n) {
    return ((c & 0x00FF00FFu) * n >> 8 & 0x00FF00FFu) | ((c >> 8 & 0x00FF00FFu) * n & 0xFF00FF00u);
}
uint32_t over(uint32_t top, uint32_t under) {
    const uint32_t a = top >> 24;
    return a == 255 ? top : a == 0 ? under : top + dimmed(under, 256 - a);
}
uint32_t plus(uint32_t c, int r, int g, int b) {
    return 0xFF000000u | uint32_t(std::min(255, int(c >> 16 & 255) + r)) << 16 | uint32_t(std::min(255, int(c >> 8 & 255) + g)) << 8 |
           uint32_t(std::min(255, int(c & 255) + b));
}

} // namespace

const char* DefenderScene::file(World world, Sheet sheet) {
    static constexpr const char* kFiles[kWorlds][kSheets] = {
        {"bleu-ciel.png", "bleu-espace.png", "bleu-loin.png", "bleu-milieu.png", "bleu-sol.png"},
        {"rouge-ciel.png", "rouge-espace.png", "rouge-loin.png", "rouge-milieu.png", "rouge-sol.png"},
        {"lune-ciel.png", nullptr, "lune-loin.png", "lune-milieu.png", "lune-sol.png"}, // no air: the same sky
    };
    return kFiles[size_t(world)][size_t(sheet)];
}

int DefenderScene::width(Sheet s) { return s <= Sheet::Space ? kWidth : int(kWorldWidth * kSpeed[size_t(s) - size_t(Sheet::Far)]); }
int DefenderScene::height(Sheet s) { return s <= Sheet::Space ? kHeight : s == Sheet::Far ? 150 : s == Sheet::Middle ? 124 : 104; }

DefenderScene::DefenderScene(uint32_t seed) : random_(seed) {}

bool DefenderScene::install(World world, Sheet sheet, const uint32_t* pixels, int w, int h) {
    if (!pixels || w != width(sheet) * kMaster || h != height(sheet) * kMaster) return false;
    Plane& p = files_[size_t(world)][size_t(sheet)];
    p.w = w;
    p.h = h;
    p.px.resize(size_t(w) * size_t(h));
    std::transform(pixels, pixels + p.px.size(), p.px.begin(), [&](uint32_t c) {
        if (sheet <= Sheet::Space) return c | 0xFF000000u;
        const uint32_t a = c >> 24;
        return a == 255 ? c : a << 24 | (dimmed(c, a + (a >> 7)) & 0xFFFFFFu);
    });
    if (sheet == Sheet::Sky) find_stars(world);
    k_ = 0;
    return true;
}

// The brightest stars of a sky, not too close to one another: bright points
// with nothing bright around, unlike a planet, its rings or its craters.
void DefenderScene::find_stars(World world) {
    constexpr int kMost = 36, kApart = 44, kFaintest = 120, kAround = 9; // the file's pixels
    const Plane& p = files_[size_t(world)][size_t(Sheet::Sky)];
    const auto light = [&](int x, int y) {
        const uint32_t c = p.px[size_t(y) * size_t(p.w) + size_t(x)];
        return int((c >> 16 & 255) * 3 + (c >> 8 & 255) * 4 + (c & 255)) / 8;
    };
    struct Found {
        int light, x, y;
    };
    std::vector<Found> found;
    for (int y = kScanner * kMaster + 2 * kAround; y < p.h - 2 * kAround; ++y)
        for (int x = 2 * kAround; x < p.w - 2 * kAround; ++x) {
            const int own = light(x, y);
            if (own < kFaintest) continue;
            bool star = true;
            for (int j = -4; star && j <= 4; ++j)
                for (int i = -4; star && i <= 4; ++i) {
                    const int other = light(x + i, y + j);
                    star = other < own || (other == own && (j > 0 || (j == 0 && i >= 0))); // the first of equals
                }
            for (int n = 0; star && n < 16; ++n) {
                const double a = n * 3.14159265358979 / 8.0;
                star = light(x + int(std::lround(kAround * std::cos(a))), y + int(std::lround(kAround * std::sin(a)))) * 2 < own;
            }
            if (star) found.push_back({own, x, y});
        }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.light > b.light; });
    std::vector<Glint>& glints = glints_[size_t(world)];
    glints.clear();
    for (const Found& f : found) {
        if (glints.size() >= size_t(kMost)) break;
        const float x = (float(f.x) + 0.5f) / float(kMaster), y = (float(f.y) + 0.5f) / float(kMaster);
        constexpr float kFar = float(kApart) / float(kMaster);
        if (std::any_of(glints.begin(), glints.end(), [&](const Glint& g) { return std::hypot(g.x - x, g.y - y) < kFar; })) continue;
        const auto any = [&](int k) { return noise(f.x + 977 * k, f.y); };
        glints.push_back({x, y, 0.035f + 0.045f * any(1), 0.10f + 0.09f * any(2), 6.2832f * any(3), 6.2832f * any(4)});
    }
}

bool DefenderScene::complete() const {
    for (int w = 0; w < kWorlds; ++w)
        for (int s = 0; s < kSheets; ++s)
            if (file(World(w), Sheet(s)) && files_[size_t(w)][size_t(s)].px.empty()) return false;
    return true;
}

const DefenderScene::Plane& DefenderScene::plane(Sheet s) const {
    const Set& set = (k_ == kMaster ? files_ : fitted_)[size_t(world_)];
    return set[size_t(s == Sheet::Space && !file(world_, s) ? Sheet::Sky : s)];
}

void DefenderScene::prepare(int k) {
    if (broken_.owner.empty()) shatter(9, 13);
    if (k == k_) return;
    k_ = k;
    ow_ = kWidth * k;
    oh_ = kHeight * k;
    fitted_ = {};
    if (k == kMaster) return;
    for (size_t world = 0; world < files_.size(); ++world)
        for (size_t sheet = 0; sheet < size_t(kSheets); ++sheet) {
            const Plane& from = files_[world][sheet];
            Plane& to = fitted_[world][sheet];
            to.w = from.w / kMaster * k;
            to.h = from.h / kMaster * k;
            to.px.resize(size_t(to.w) * size_t(to.h));
            in_bands(to.h, [&](int y0, int y1) {
                // Each pixel is the mean of those it covers: kMaster / k on a side, in k-ths.
                const auto span = [&](int i, auto&& each) {
                    for (int at = i * kMaster; at < (i + 1) * kMaster;) {
                        const int whole = at / k, next = std::min((whole + 1) * k, (i + 1) * kMaster);
                        each(whole, next - at);
                        at = next;
                    }
                };
                for (int y = y0; y < y1; ++y)
                    for (int x = 0; x < to.w; ++x) {
                        std::array<uint32_t, 4> sum{};
                        span(y, [&](int j, int down) {
                            span(x, [&](int i, int across) {
                                const uint32_t c = from.px[size_t(j) * size_t(from.w) + size_t(i)];
                                for (size_t n = 0; n < 4; ++n) sum[n] += (c >> (8 * n) & 255) * uint32_t(down * across);
                            });
                        });
                        uint32_t c = 0;
                        for (size_t n = 0; n < 4; ++n) c |= (sum[n] + kMaster * kMaster / 2) / (kMaster * kMaster) << (8 * n);
                        to.px[size_t(y) * size_t(to.w) + size_t(x)] = c;
                    }
            });
        }
}

// The ground in pieces of about `cell` pixels: each pixel goes to the nearest
// of points scattered over it, which closes on itself.
void DefenderScene::shatter(int cell, uint32_t seed) {
    const Sheet sheet = Sheet::Ground;
    Broken& b = broken_;
    const int w = width(sheet), h = height(sheet), columns = w / cell, rows = h / cell + 1;
    const float wide = float(w) / float(columns), high = float(h) / float(rows);
    std::mt19937 rng(seed);
    const auto random = [&](float from, float to) { return from + (to - from) * float(rng() % 65536) / 65536.0f; };
    b.w = w * kSides;
    b.h = h * kSides;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c) {
            Shard s{};
            s.x = (float(c) + random(0.1f, 0.9f)) * wide;
            s.y = (float(r) + random(0.1f, 0.9f)) * high;
            const float away = random(0.0f, 1.0f);
            s.vx = random(-110.0f, 110.0f);
            s.vy = -(50.0f + 210.0f * away);
            s.turn = random(-7.0f, 7.0f);
            s.delay = random(0.0f, 8.0f);
            s.grow = -random(0.25f, 0.8f); // thrown far away
            s.id = uint16_t(r * columns + c);
            s.stays = rng() % 24 == 0;
            if (s.stays) { // they end anywhere in the battle's picture
                s.vy = random(float(kScanner) + 12.0f, float(kHeight) - 8.0f) - (float(kHeight - h) + s.y);
                s.turn = random(-2.0f, 2.0f);
                s.grow = random(-0.3f, 0.6f);
            }
            b.shards.push_back(s);
        }
    b.owner.resize(size_t(b.w) * size_t(b.h));
    in_bands(b.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = 0; x < b.w; ++x) {
                const float px = (float(x) + 0.5f) / kSides, py = (float(y) + 0.5f) / kSides;
                // Its edges are rough, and it is taller than wide or the other way round.
                const float qx = px + 2.0f * (smooth_noise(px * 0.35f, py * 0.35f) - 0.5f), qy = py + 2.0f * (smooth_noise(px * 0.35f + 50.0f, py * 0.35f) - 0.5f);
                const int c0 = int(std::floor(qx / wide)), r0 = int(std::floor(qy / high));
                float best = 1e9f;
                uint16_t id = 0;
                for (int r = std::max(0, r0 - 1); r <= std::min(rows - 1, r0 + 1); ++r)
                    for (int c = c0 - 1; c <= c0 + 1; ++c) {
                        const Shard& s = b.shards[size_t(r * columns + (c + columns) % columns)];
                        const float dx = std::remainder(qx - s.x, float(w)), dy = qy - s.y, d = dx * dx + dy * dy;
                        if (d < best) {
                            best = d;
                            id = s.id;
                        }
                    }
                b.owner[size_t(y) * size_t(b.w) + size_t(x)] = id;
            }
    });
    for (int y = 0; y < b.h; ++y)
        for (int x = 0; x < b.w; ++x) {
            Shard& s = b.shards[b.owner[size_t(y) * size_t(b.w) + size_t(x)]];
            s.reach = std::max(s.reach, std::hypot(std::remainder((float(x) + 0.5f) / kSides - s.x, float(w)), (float(y) + 0.5f) / kSides - s.y) + 0.8f);
        }
}

void DefenderScene::in_bands(int lines, const std::function<void(int, int)>& fn) {
    const int n = std::min(lines, 2 * workers_.width());
    workers_.run(n, [&](int b) { fn(lines * b / n, lines * (b + 1) / n); });
}

// ---------------------------------------------------------------- what the game does

void DefenderScene::reset() {
    valid_ = false;
    blown_ = back_ = -1e9;
    planet_ = true;
}

void DefenderScene::follow(int world) {
    follow_ = world >= 0 && world < kWorlds ? world : -1;
    if (follow_ < 0) return;
    world_ = World(follow_);
    chosen_ = true;
}

// Never the one of the game before: three worlds are few.
void DefenderScene::pick() {
    if (follow_ >= 0) return;
    world_ = chosen_ ? World((size_t(world_) + 1 + random_() % (kWorlds - 1)) % kWorlds) : World(random_() % kWorlds);
    chosen_ = true;
}

void DefenderScene::update(const Defender& d, const DefenderMotion& motion) {
    const uint64_t f = d.frame_count();
    const bool follows = valid_ && f == frame_ + 1; // else a state, a rewind: no blaze on the way
    if (!follows) reset();
    valid_ = true;
    frame_ = f;
    const bool playing = d.game_running();
    if (playing && (!chosen_ || (follows && !playing_))) pick();
    playing_ = playing;
    const uint8_t status = d.peek(Defender::kStatus);
    if (!playing) {
        shown_ = planet_ = motion.grounded(); // the demonstration
        status_ = status;
        return;
    }
    shown_ = true;
    if (d.events().jump) jumping_ = true;
    else if (!follows || status != kNowhere) jumping_ = false;
    if ((status == kBetweenShips || jumping_) && follows) return; // the ground is not drawn then: as it was
    const bool there = !(status & 2);
    if (there != planet_) {
        if (!there) blown_ = double(f) - 5000.0; // long ago
        if (!there && follows && status == 2 && status_ == 0) { // under the player's eyes
            blown_ = double(f);
            centre_ = motion.view(double(f)) / 32.0 + Defender::kLeft + kWidth / 2.0;
        }
        if (there && follows) back_ = double(f);
        planet_ = there;
    }
    status_ = status;
}

// ---------------------------------------------------------------- the picture

void DefenderScene::lay(const Plane& p, double left, int down, uint32_t part, int from, int to) {
    const int top = oh_ - p.h + down, start = int(((int64_t(std::floor(left * k_ + 0.5))) % p.w + p.w) % p.w);
    for (int y = std::max(from, top); y < to; ++y) {
        const uint32_t* row = &p.px[size_t(y - top) * size_t(p.w)];
        uint32_t* out = &scene_[size_t(y) * size_t(ow_)];
        for (int x = 0, at = start; x < ow_;) {
            const int run = std::min(ow_ - x, p.w - at);
            if (part >= 256)
                for (int i = 0; i < run; ++i) out[x + i] = over(row[at + i], out[x + i]);
            else
                for (int i = 0; i < run; ++i) out[x + i] = over(dimmed(row[at + i], part), out[x + i]);
            x += run;
            at = 0;
        }
    }
}

void DefenderScene::draw_shards(double view, double t, int from, int to) {
    const Broken& b = broken_;
    const Plane& p = plane(Sheet::Ground);
    const float age = float(t - blown_), k = float(k_), wide = float(b.w / kSides), high = float(b.h / kSides), top = float(kHeight) - high;
    const float left = float(std::fmod(view + Defender::kLeft, double(wide))), middle = float(std::fmod(centre_, double(wide)));
    for (const Shard& s : b.shards) {
        // The blast runs from the middle of the picture.
        const float run = std::min(26.0f, std::fabs(std::remainder(s.x - middle, wide)) * 0.06f) + s.delay;
        const float a = std::max(0.0f, age - run), life = s.stays ? 1.0f : 1.0f - ease(70.0f, 140.0f, a);
        if (life <= 0.0f) continue;
        const float gone = 1.0f - std::exp(-a / (s.stays ? 60.0f : 48.0f));
        const float scale = 1.0f + s.grow * gone, reach = s.reach * scale;
        const float x = std::remainder(s.x + s.vx * gone - left - float(kWidth) / 2.0f, wide) + float(kWidth) / 2.0f;
        if (x + reach < 0.0f || x - reach > float(kWidth)) continue;
        const float y = top + s.y + s.vy * gone + (s.stays ? 3.0f * std::sin(0.004f * float(t) + float(s.id)) * gone : 0.0f);
        const int y0 = std::max(from, int((y - reach) * k)), y1 = std::min(to, int((y + reach) * k) + 1);
        const int x0 = std::max(0, int((x - reach) * k)), x1 = std::min(ow_, int((x + reach) * k) + 1);
        if (y0 >= y1 || x0 >= x1) continue;
        const float angle = s.turn * gone + (s.stays ? 0.0015f * a * (s.turn > 0.0f ? 1.0f : -1.0f) : 0.0f);
        const float c = std::cos(angle) / scale, n = std::sin(angle) / scale;
        // White-hot as it breaks away, then a dark rock, lit from a side as if it was round.
        const float hot = a > 0.0f ? std::exp(-a / 22.0f) * ease(0.0f, 3.0f, a) : 0.0f, dim = (1.0f - 0.35f * gone) * 256.0f;
        const float round = std::min(1.0f, 3.0f * gone) / reach;
        const uint32_t keep = uint32_t(256.0f * life);
        for (int j = y0; j < y1; ++j) {
            uint32_t* out = &scene_[size_t(j) * size_t(ow_)];
            const float dy = (float(j) + 0.5f) / k - y;
            // Only what of the line is near enough.
            const float half = reach * reach - dy * dy;
            if (half <= 0.0f) continue;
            const float across = std::sqrt(half);
            for (int i = std::max(x0, int((x - across) * k)), end = std::min(x1, int((x + across) * k) + 1); i < end; ++i) {
                const float dx = (float(i) + 0.5f) / k - x, v = s.y - n * dx + c * dy;
                if (v < 0.0f || v >= high) continue;
                float u = s.x + c * dx + n * dy;
                if (u < 0.0f) u += wide;
                else if (u >= wide) u -= wide;
                const int ou = std::min(int(u * kSides), b.w - 1), ov = int(v * kSides);
                if (b.owner[size_t(ov) * size_t(b.w) + size_t(ou)] != s.id) continue;
                uint32_t px = p.px[size_t(std::min(int(v * k), p.h - 1)) * size_t(p.w) + size_t(std::min(int(u * k), p.w - 1))];
                const uint32_t alpha = px >> 24;
                if (!alpha) continue;
                const float light = std::clamp(1.0f - (0.75f * dx + 0.85f * dy) * round, 0.12f, 1.0f); // its bright side is the picture's own
                px = (dimmed(px, uint32_t(dim * light)) & 0xFFFFFFu) | alpha << 24;
                if (hot > 0.01f) {
                    const float h = hot * float(alpha) / 255.0f;
                    px = (plus(px, int(225.0f * h), int(115.0f * h * h + 35.0f * h), int(50.0f * h * h)) & 0xFFFFFFu) | alpha << 24;
                }
                out[i] = over(keep < 256 ? dimmed(px, keep) : px, out[i]);
            }
        }
    }
}

// The fire under the ground, and a wave of light that runs from it.
void DefenderScene::blaze(double view, double t) {
    const float age = float(t - blown_), x0 = float(std::remainder(centre_ - (view + Defender::kLeft) - kWidth / 2.0, double(kWorldWidth))) + float(kWidth) / 2.0f;
    const float edge = float(std::fmod(view, 2048.0));
    const float power = ease(0.0f, 7.0f, age) * std::exp(-std::max(0.0f, age - 18.0f) / 30.0f);
    const float ring = 9.0f * age, width = 8.0f + 0.3f * age, flash = 0.8f * std::exp(-age / 22.0f) * ease(0.0f, 2.0f, age);
    if (power < 0.01f && flash < 0.01f) return;
    constexpr int w = kWidth / 2 + 2, h = kHeight / 2 + 2; // a value every two pixels
    fire_.assign(size_t(w) * h, 0.0f);
    std::array<bool, size_t(h)> lit{};
    in_bands(h, [&](int from, int to) {
        const float tall = 26.0f + 62.0f * ease(0.0f, 26.0f, age);
        for (int j = from; j < to; ++j)
            for (int i = 0; i < w; ++i) {
                const float x = 2.0f * float(i), y = 2.0f * float(j), up = float(kHeight) - y;
                float v = 0.0f;
                if (power >= 0.01f && up < 1.9f * tall) { // flames: long ones, torn by smaller ones
                    const float n = smooth_noise((x + edge) * 0.06f, y * 0.035f + age * 0.045f) * 0.5f + smooth_noise((x + edge) * 0.14f + 9.0f, y * 0.08f + age * 0.12f) * 0.3f +
                                    smooth_noise((x + edge) * 0.31f + 5.0f, y * 0.2f + age * 0.3f) * 0.2f;
                    v = power * 1.6f * std::max(0.0f, n * 1.5f + 0.3f - up / tall);
                }
                const float dx = (x - x0) * 0.75f, dy = (up - 12.0f) * 1.3f, away = (std::sqrt(dx * dx + dy * dy) - ring) / width;
                if (flash >= 0.01f && std::fabs(away) < 2.6f) v += flash * std::exp(-away * away);
                if (v <= 0.01f) continue;
                fire_[size_t(j * w + i)] = std::min(v, 1.4f);
                lit[size_t(j)] = true;
            }
    });
    static const std::array<std::array<uint8_t, 3>, 1025> kHeat = [] { // the light of a flame, by its force: 0 to 1.4
        std::array<std::array<uint8_t, 3>, 1025> c{};
        for (size_t i = 0; i < c.size(); ++i) {
            const float f = 1.4f * float(i) / 1024.0f;
            c[i] = {uint8_t(255.0f * std::min(1.0f, 1.5f * f)), uint8_t(215.0f * std::min(1.0f, f * f + 0.2f * f)), uint8_t(150.0f * std::min(1.0f, 0.6f * f * f * f))};
        }
        return c;
    }();
    in_bands(oh_, [&](int from, int to) {
        const float step = 0.5f / float(k_);
        for (int y = from; y < to; ++y) {
            const float fy = float(y) * step;
            const int j = int(fy);
            if (!lit[size_t(j)] && !lit[size_t(j + 1)]) continue;
            const float v = fy - float(j);
            const float *a = &fire_[size_t(j * w)], *b = a + w;
            uint32_t* out = &scene_[size_t(y) * size_t(ow_)];
            for (int x = 0; x < ow_; ++x) {
                const float fx = float(x) * step;
                const int i = int(fx);
                if (a[i] + a[i + 1] + b[i] + b[i + 1] <= 0.0f) continue;
                const float u = fx - float(i);
                const float f = (a[i] + (a[i + 1] - a[i]) * u) * (1.0f - v) + (b[i] + (b[i + 1] - b[i]) * u) * v;
                const auto& c = kHeat[size_t(std::min(int(f * (1024.0f / 1.4f)), 1024))];
                out[x] = plus(out[x], c[0], c[1], c[2]);
            }
        }
    });
}

// How dark the scenery is close to what the game draws, so that it stands out.
// Some stars fade and flare up, each at its own pace; at their brightest they
// have short rays. In the sky alone: what is laid afterwards hides them.
void DefenderScene::twinkle(double t) {
    constexpr float kReach = 2.1f, kRay = 3.4f; // game pixels: the star with its halo, its rays
    const float k = float(k_);
    for (const Glint& g : glints_[size_t(world_)]) {
        const float wave = 0.6f * float(std::sin(t * g.slow + g.at)) + 0.4f * float(std::sin(t * g.quick + g.as));
        const float gain = wave > 0.0f ? 1.0f + 1.2f * wave : 1.0f + 0.9f * wave, flare = ease(0.3f, 0.95f, wave);
        const float cx = g.x * k, cy = g.y * k;
        const auto at = [&](float x, float y) { return scene_[size_t(std::clamp(int(y), 0, oh_ - 1)) * size_t(ow_) + size_t(std::clamp(int(x), 0, ow_ - 1))]; };
        std::array<float, 3> sky{}, own{};
        const auto part = [](uint32_t c, size_t n) { return float(c >> (8 * n) & 255); };
        for (int n = 0; n < 8; ++n) {
            const float a = float(n) * 0.785398f;
            const uint32_t c = at(cx + kReach * k * std::cos(a), cy + kReach * k * std::sin(a));
            for (size_t i = 0; i < 3; ++i) sky[i] += part(c, i) / 8.0f;
        }
        for (size_t i = 0; i < 3; ++i) own[i] = std::max(0.0f, part(at(cx, cy), i) - sky[i]);
        const int reach = int(std::ceil(kRay * k));
        for (int y = std::max(kScanner * k_, int(cy) - reach); y <= std::min(oh_ - 1, int(cy) + reach); ++y)
            for (int x = std::max(0, int(cx) - reach); x <= std::min(ow_ - 1, int(cx) + reach); ++x) {
                const float dx = std::abs(float(x) + 0.5f - cx) / k, dy = std::abs(float(y) + 0.5f - cy) / k;
                const float near = 1.0f - ease(0.6f * kReach, kReach, std::hypot(dx, dy)); // the star's own light
                const float along = std::max(dx, dy), off = std::min(dx, dy);
                const float ray = along < kRay ? flare * 0.8f * (1.0f - along / kRay) * (1.0f - along / kRay) * std::max(0.0f, 1.0f - off / 0.4f) : 0.0f;
                if (near <= 0.0f && ray <= 0.0f) continue;
                uint32_t& c = scene_[size_t(y) * size_t(ow_) + size_t(x)];
                uint32_t made = 0xFF000000u;
                for (size_t i = 0; i < 3; ++i) {
                    const float was = part(c, i), v = was + (gain - 1.0f) * near * std::max(0.0f, was - sky[i]) + ray * own[i];
                    made |= uint32_t(std::clamp(v, 0.0f, 255.0f)) << (8 * i);
                }
                c = made;
            }
    }
}

void DefenderScene::shadows(const std::vector<uint32_t>& out, int k) {
    constexpr int w = kWidth, h = kHeight;
    lit_.assign(size_t(w) * h, 0);
    near_lit_.assign(size_t(w) * h, 0);
    shade_.assign(size_t(w) * h, 0);
    const int whole = k * k;
    in_bands(h, [&](int from, int to) {
        for (int y = std::max(from, kScanner + 1); y < to; ++y)
            for (int x = 0; x < w; ++x) {
                int n = 0;
                for (int j = 0; j < k; ++j) {
                    const uint32_t* row = &out[size_t((y * k + j) * ow_ + x * k)];
                    for (int i = 0; i < k; ++i) n += row[i] != kClear;
                }
                lit_[size_t(y * w + x)] = uint8_t(n * 255 / whole);
            }
    });
    // Spread a pixel around, then softened: across, then down.
    const auto spread = [&](const std::vector<uint8_t>& src, std::vector<uint8_t>& dst, int by) {
        in_bands(h, [&](int from, int to) {
            for (int y = from; y < to; ++y)
                for (int x = 0; x < w; ++x) {
                    const size_t at = size_t(y * w + x);
                    const int edge = by == 1 ? x : y, last = by == 1 ? w - 1 : h - 1;
                    const int a = edge ? src[at - size_t(by)] : 0, c = edge < last ? src[at + size_t(by)] : 0;
                    dst[at] = uint8_t(std::max<int>(src[at], std::max(a, c) * 3 / 4));
                }
        });
    };
    spread(lit_, near_lit_, 1);
    spread(near_lit_, shade_, w);
}

void DefenderScene::paint(double view, double t, int k, uint32_t sky, std::vector<uint32_t>& out) {
    prepare(k);
    if (out.size() != size_t(ow_) * size_t(oh_)) return;
    scene_.resize(out.size());
    const double age = t - blown_;
    const bool breaks = !planet_ && age >= 0.0 && age < kBlaze;
    const float there = planet_ ? ease(0.0f, float(kReturn), float(t - back_)) : 0.0f;
    // The air goes with the planet.
    const float air = planet_ ? there : 1.0f - ease(10.0f, 90.0f, float(std::max(age, 0.0)));
    const uint32_t part = uint32_t(256.0f * air);
    const Plane &day = plane(Sheet::Sky), &space = plane(Sheet::Space);
    in_bands(oh_, [&](int from, int to) {
        const size_t a = size_t(from) * size_t(ow_), n = size_t(to - from) * size_t(ow_);
        if (&day == &space || part == 256) std::copy_n(&day.px[a], n, &scene_[a]);
        else if (!part) std::copy_n(&space.px[a], n, &scene_[a]);
        else
            for (size_t i = a; i < a + n; ++i) scene_[i] = (dimmed(day.px[i], part) + dimmed(space.px[i], 256 - part)) | 0xFF000000u;
    });
    twinkle(t);
    const auto edge = [&](size_t layer) { return (view + Defender::kLeft) * kSpeed[layer]; };
    // Coming back, it rises out of the night; blown up, the far ranges sink in the fire.
    const float sunk = planet_ ? 1.0f - there : ease(6.0f, 62.0f, float(age));
    const int down = int(sunk * sunk * (planet_ ? 24.0f : 70.0f) * float(k));
    const uint32_t strength = uint32_t(256.0f * (1.0f - sunk));
    if (strength)
        in_bands(oh_, [&](int from, int to) {
            lay(plane(Sheet::Far), edge(0), down, strength, from, to);
            lay(plane(Sheet::Middle), edge(1), down, strength, from, to);
            if (planet_) lay(plane(Sheet::Ground), edge(2), down, strength, from, to);
        });
    if (breaks) blaze(view, t);
    if (!planet_) {
        const int bands = 6 * workers_.width(); // small ones: the pieces are not spread evenly
        workers_.run(bands, [&](int b) { draw_shards(view, t, oh_ * b / bands, oh_ * (b + 1) / bands); });
    }

    shadows(out, k);
    const int sr = int(sky >> 16 & 255), sg = int(sky >> 8 & 255), sb = int(sky & 255), flash = std::max({sr, sg, sb}) / 2; // of 255
    in_bands(oh_, [&](int from, int to) {
        const float step = 1.0f / float(k);
        const auto put = [&](uint32_t& own, uint32_t c) {
            if (flash) c = plus(dimmed(c, uint32_t(256 - flash)), sr / 2, sg / 2, sb / 2);
            // A pixel half the game's, as its pictures change into one another.
            if (own != kClear) c = plus(dimmed(c, 128), int(own >> 16 & 255), int(own >> 8 & 255), int(own & 255));
            own = c & 0xFFFFFFu;
        };
        for (int y = from; y < to; ++y) {
            uint32_t* row = &out[size_t(y) * size_t(ow_)];
            const uint32_t* under = &scene_[size_t(y) * size_t(ow_)];
            if (y < kScanner * k) {
                for (int x = 0; x < ow_; ++x)
                    if (row[x] >> 24) put(row[x], dimmed(under[x], 40));
                continue;
            }
            const float fy = std::max(0.0f, (float(y) + 0.5f) * step - 0.5f);
            const int j = int(fy), j1 = std::min(j + 1, kHeight - 1);
            const float v = fy - float(j);
            const uint8_t *a = &shade_[size_t(j * kWidth)], *b = &shade_[size_t(j1 * kWidth)];
            for (int i = 0; i < kWidth; ++i) { // a pixel of the game's at a time
                const int i0 = std::max(i - 1, 0), i1 = std::min(i + 1, kWidth - 1), x0 = i * k;
                if (!(a[i0] | a[i] | a[i1] | b[i0] | b[i] | b[i1])) { // nothing close: nearly everywhere
                    if (flash)
                        for (int x = x0; x < x0 + k; ++x) put(row[x], under[x]);
                    else
                        for (int x = x0; x < x0 + k; ++x) row[x] = under[x] & 0xFFFFFFu;
                    continue;
                }
                for (int x = x0; x < x0 + k; ++x) {
                    if (!(row[x] >> 24)) continue;
                    const float fx = std::max(0.0f, (float(x) + 0.5f) * step - 0.5f);
                    const int n = int(fx), n1 = std::min(n + 1, kWidth - 1);
                    const float u = fx - float(n);
                    const float s = (float(a[n]) * (1.0f - u) + float(a[n1]) * u) * (1.0f - v) + (float(b[n]) * (1.0f - u) + float(b[n1]) * u) * v;
                    put(row[x], dimmed(under[x], 256 - uint32_t(0.62f * s)));
                }
            }
        }
    });
}

} // namespace ae
