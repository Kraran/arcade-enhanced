#include "core/defender_panel.h"

#include "core/blast_paint.h"
#include "core/defender_scene.h"
#include "core/game_text.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

using namespace blast_paint;

namespace {

constexpr int kW = Defender::kScreenWidth;
using Colour = std::array<float, 3>;
constexpr Colour kWhite{255.0f, 255.0f, 255.0f}, kSoft{168.0f, 190.0f, 236.0f};
constexpr float kRound = 2.5f; // the scanner's corners
constexpr int kBonus = 10000;  // points from an extra ship to the next, as the factory sets it

Colour colour(uint32_t c) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; }
Colour toward(Colour a, Colour b, float u) { return {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u}; }
Colour bright(Colour c) { // as light as it can be
    const float most = std::max({c[0], c[1], c[2], 1.0f});
    return {c[0] * 255.0f / most, c[1] * 255.0f / most, c[2] * 255.0f / most};
}
Rgb as_rgb(Colour c) { return {c[0], c[1], c[2]}; }

int digits(uint8_t v) { return std::min(v >> 4, 9) * 10 + std::min(v & 15, 9); }

// A pixel and a colour, `part` of 256 of it.
uint32_t lay(uint32_t p, Colour c, uint32_t part) {
    const uint32_t rest = 256 - part;
    return ((p >> 16 & 255) * rest + uint32_t(c[0]) * part) >> 8 << 16 | ((p >> 8 & 255) * rest + uint32_t(c[1]) * part) >> 8 << 8 | ((p & 255) * rest + uint32_t(c[2]) * part) >> 8;
}

// How far outside the scanner's rounded box, in pixels of the picture; negative inside.
float outside(float x, float y) {
    const float mx = (DefenderPanel::kLeft + DefenderPanel::kRight) / 2.0f, my = (DefenderPanel::kTop + DefenderPanel::kBottom) / 2.0f;
    const float dx = std::abs(x - mx) - (DefenderPanel::kRight - mx) + kRound, dy = std::abs(y - my) - (DefenderPanel::kBottom - my) + kRound;
    return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - kRound;
}

} // namespace

const char* DefenderPanel::wave_word(int lang) {
    static constexpr std::array<const char*, size_t(kGameLanguageCount)> kWords{"WAVE", "VAGUE", "OLEADA", "VAGA", "WELLE", "ONDATA", "BØLGE", "GOLF", "BØLGE", "FALA", "ВОЛНА", "VÅG", "DALGA"};
    return kWords[size_t(lang >= 0 && lang < kGameLanguageCount ? lang : int(kGameEnglish))];
}

const char* DefenderPanel::record_word(int lang) {
    static constexpr std::array<const char*, size_t(kGameLanguageCount)> kWords{"BEST", "RECORD", "RÉCORD", "RECORDE", "REKORD", "RECORD", "REKORD", "RECORD", "REKORD", "REKORD", "РЕКОРД", "REKORD", "REKOR"};
    return kWords[size_t(lang >= 0 && lang < kGameLanguageCount ? lang : int(kGameEnglish))];
}

DefenderPanel::Kind DefenderPanel::kind(uint16_t colours) {
    switch (colours) {
    case 0x4433: return Kind::Lander;
    case 0xCC33: return Kind::Mutant;
    case 0x3333: return Kind::Baiter;
    case 0x8888: return Kind::Bomber;
    case 0xCCCC: return Kind::Pod;
    case 0x2424: return Kind::Swarmer;
    case 0x6666: return Kind::Human;
    default: return Kind::Other;
    }
}

// The player's record only follows when a ship is lost or a wave is over.
int DefenderPanel::humans(const Defender& d) {
    const uint8_t status = d.peek(Defender::kStatus);
    if (status == 2) return 0; // the planet is gone
    if (status) return std::min<int>(d.peek(uint16_t(Defender::kPlayer + d.current_player() * Defender::kPlayerSize + Defender::kHumans)), kHumans);
    int n = 0;
    for (const uint16_t list : {Defender::kObjects, Defender::kFarObjects}) {
        uint16_t o = d.word(list);
        for (int k = 0; o && k < 256; ++k, o = d.word(o)) n += kind(d.word(uint16_t(o + 0x12))) == Kind::Human;
    }
    return std::min(n, kHumans);
}

int DefenderPanel::next_ship(const Defender& d, int player) {
    const uint16_t at = uint16_t(Defender::kPlayer + player * Defender::kPlayerSize + 4);
    return (digits(d.peek(at)) * 100 + digits(d.peek(uint16_t(at + 1)))) * 100 + digits(d.peek(uint16_t(at + 2)));
}

float DefenderPanel::to_next_ship(const Defender& d, int player) {
    const int next = next_ship(d, player);
    return next ? std::clamp(1.0f - float(next - d.score(player)) / float(kBonus), 0.0f, 1.0f) : 0.0f;
}

void DefenderPanel::set_writer(Writer writer) {
    writer_ = std::move(writer);
    texts_.clear();
}

void DefenderPanel::set_language(int lang) { lang_ = lang; }

// The drawings, in units of their own; `scale`: a pixel of the picture is 1 / scale of them.
std::vector<DefenderPanel::Shape> DefenderPanel::shapes(Drawn what, float& scale) {
    const auto oval = [](float x, float y, float rx, float ry) {
        std::vector<Point> p;
        for (int i = 0; i < 24; ++i) {
            const float a = float(i) * 2.0f * std::numbers::pi_v<float> / 24.0f;
            p.push_back({x + rx * std::cos(a), y + ry * std::sin(a)});
        }
        return p;
    };
    const auto human = [&](uint32_t head, uint32_t body, float strength) {
        return std::vector<Shape>{{oval(0.0f, -7.0f, 2.6f, 2.6f), head, head, strength},
                                  {{{-3, -4}, {3, -4}, {4, 3}, {2, 3}, {1.4f, 10}, {-1.4f, 10}, {-2, 3}, {-4, 3}}, body, body, strength}};
    };
    const auto legs = [](uint32_t c) {
        return std::vector<Shape>{{{{-3.5f, 2.2f}, {-2.4f, 2.2f}, {-4.9f, 6}, {-6, 6}}, c, c}, {{{-0.6f, 2.2f}, {0.6f, 2.2f}, {0.6f, 6}, {-0.6f, 6}}, c, c}, {{{2.4f, 2.2f}, {3.5f, 2.2f}, {6, 6}, {4.9f, 6}}, c, c}};
    };
    const auto join = [](std::vector<Shape> a, std::vector<Shape> b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    scale = 0.3f;
    switch (what) {
    case Ship:
    case SmallShip:
        scale = what == Ship ? 0.235f : 0.11f;
        return {{{{-27, 7}, {-20, 6}, {-23, 3}, {-15, 5}, {-7, 4}, {-7, 11}, {-15, 9.5f}, {-23, 11}, {-20, 8.5f}}, 0xFF7A20, 0xFFC040, 0.85f},
                {{{-7, 3}, {-5, -1}, {3, -2}, {9, 3}, {26, 7.5f}, {41, 10}, {26, 12}, {2, 14}, {-7, 12}}, 0xF4F6FF, 0x565A75},
                {{{-7, 8}, {8, 7.5f}, {17, 11}, {2, 14}, {-7, 12}}, 0xFF6AF0, 0xA800B0},
                {{{10, 3.6f}, {24, 7.3f}, {12, 7.3f}}, 0x9CD8FF, 0x5CA8F0},
                {oval(29, 9.6f, 1.4f, 1.4f), 0xFFD23C, 0xFFD23C},
                {{{36, 9.2f}, {41, 10}, {36, 10.9f}}, 0x4DFF6A, 0x4DFF6A}};
    case Bomb: {
        scale = 0.26f;
        std::vector<Point> round = oval(0, 0, 9, 9), hole = oval(0, 0, 7.9f, 7.9f);
        round.push_back(round.front());
        round.push_back(hole.front());
        for (size_t i = hole.size(); i-- > 0;) round.push_back(hole[i]);
        std::vector<Shape> s{{round, 0xBFEFFF, 0xBFEFFF, 0.8f}, {oval(0, 0, 6, 6), 0xA8EAFF, 0x1668B0}, {oval(-1.8f, -2.2f, 2, 1.7f), 0xFFFFFF, 0xFFFFFF, 0.8f}};
        for (const auto& [x, y] : {std::pair{0.0f, -9.5f}, {0.0f, 9.5f}, {-9.5f, 0.0f}, {9.5f, 0.0f}}) {
            const float w = x == 0.0f ? 0.7f : 2.2f, h = x == 0.0f ? 2.2f : 0.7f;
            s.push_back({{{x - w, y - h}, {x + w, y - h}, {x + w, y + h}, {x - w, y + h}}, 0xBFEFFF, 0xBFEFFF});
        }
        return s;
    }
    case Man: return human(0x7DFF7A, 0xFF5AE0, 1.0f);
    case Taken: return human(0x7DFF7A, 0xFF8A2A, 1.0f);
    case Lost: return human(0x9AAABB, 0x9AAABB, 0.28f);
    case SmallMan: scale = 0.22f; return human(0x7DFF7A, 0xFF5AE0, 1.0f);
    case Lander: return join(legs(0x37E04A), {{{{-4, 0}, {-3.5f, -1.9f}, {-2, -3.2f}, {0, -3.7f}, {2, -3.2f}, {3.5f, -1.9f}, {4, 0}}, 0xFFE060, 0xFFC020}, {{{-5, 0}, {5, 0}, {3.4f, 2.4f}, {-3.4f, 2.4f}}, 0x50F060, 0x28B038}});
    case Mutant: return join(legs(0x37E04A), {{{{-4, 0}, {-3.5f, -1.9f}, {-2, -3.2f}, {0, -3.7f}, {2, -3.2f}, {3.5f, -1.9f}, {4, 0}}, 0xFF70F0, 0xE020C0}, {{{-5, 0}, {5, 0}, {3.4f, 2.4f}, {-3.4f, 2.4f}}, 0xFF5040, 0xC02020}});
    case Baiter: return {{{{-7, 0.4f}, {-3, -1.9f}, {3, -1.9f}, {7, 0.4f}, {3, 2.5f}, {-3, 2.5f}}, 0xA0FF90, 0x28B038}, {oval(0, 0.3f, 1.5f, 0.9f), 0xFFF0A0, 0xFFF0A0}};
    case Bomber: return {{{{-4.5f, -4}, {4.5f, -4}, {4.5f, 4.5f}, {-4.5f, 4.5f}}, 0xE08CFF, 0x7A2CC8}, {{{-2, -1.6f}, {2, -1.6f}, {2, 2.1f}, {-2, 2.1f}}, 0xFFB060, 0xFF7030}};
    case Pod: return {{{{0, -6}, {1.7f, -1.7f}, {6, 0}, {1.7f, 1.7f}, {0, 6}, {-1.7f, 1.7f}, {-6, 0}, {-1.7f, -1.7f}}, 0xFF9AF0, 0xFF40C0}, {oval(0, 0, 1.6f, 1.6f), 0xFFFFFF, 0xFFFFFF}};
    case Swarmer: return {{{{0, -3.2f}, {3.4f, 1.2f}, {0, 2.8f}, {-3.4f, 1.2f}}, 0xFF8A50, 0xFF3020}, {oval(0, 0.3f, 0.9f, 0.9f), 0xFFE080, 0xFFE080}};
    default: return {};
    }
}

void DefenderPanel::prepare(int k) {
    if (k_ == k) return;
    k_ = k;
    texts_.clear();
    for (size_t n = 0; n < sprites_.size(); ++n) {
        Sprite& s = sprites_[n];
        float scale = 1.0f;
        const std::vector<Shape> all = shapes(Drawn(n), scale);
        scale *= float(k);
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const Shape& shape : all)
            for (const Point& p : shape.points) {
                x0 = std::min(x0, p.x);
                y0 = std::min(y0, p.y);
                x1 = std::max(x1, p.x);
                y1 = std::max(y1, p.y);
            }
        s.x = std::ceil(-x0 * scale) + 1.0f; // a clear pixel all around
        s.y = std::ceil(-y0 * scale) + 1.0f;
        s.w = int(s.x + std::ceil(x1 * scale)) + 1;
        s.h = int(s.y + std::ceil(y1 * scale)) + 1;
        s.px.assign(size_t(s.w) * size_t(s.h), {});
        constexpr int kFine = 4; // samples a pixel, across and down
        for (const Shape& shape : all) {
            float top = 1e9f, low = -1e9f, left = 1e9f, right = -1e9f;
            for (const Point& p : shape.points) {
                left = std::min(left, p.x);
                right = std::max(right, p.x);
                top = std::min(top, p.y);
                low = std::max(low, p.y);
            }
            for (int y = int(s.y + top * scale); y <= std::min(s.h - 1, int(s.y + low * scale)); ++y)
                for (int x = int(s.x + left * scale); x <= std::min(s.w - 1, int(s.x + right * scale)); ++x) {
                    int in = 0;
                    for (int j = 0; j < kFine * kFine; ++j) {
                        const float px = (float(x) + (float(j % kFine) + 0.5f) / float(kFine) - s.x) / scale, py = (float(y) + (float(j / kFine) + 0.5f) / float(kFine) - s.y) / scale;
                        bool inside = false;
                        for (size_t a = 0, b = shape.points.size() - 1; a < shape.points.size(); b = a++) {
                            const Point &p = shape.points[a], &q = shape.points[b];
                            if ((p.y > py) != (q.y > py) && px < (q.x - p.x) * (py - p.y) / (q.y - p.y) + p.x) inside = !inside;
                        }
                        in += inside;
                    }
                    if (!in) continue;
                    const float v = shape.strength * float(in) / float(kFine * kFine), down = ((float(y) + 0.5f - s.y) / scale - top) / std::max(low - top, 0.01f);
                    const Colour c = toward(colour(shape.top), colour(shape.bottom), std::clamp(down, 0.0f, 1.0f));
                    std::array<float, 4>& p = s.px[size_t(y * s.w + x)];
                    for (size_t i = 0; i < 3; ++i) p[i] = p[i] * (1.0f - v) + c[i] * v;
                    p[3] = p[3] * (1.0f - v) + v;
                }
        }
    }
}

void DefenderPanel::put(SpillCanvas& c, Drawn what, float x, float y, float strength, float across, bool scanner) const {
    const Sprite& s = sprites_[size_t(what)];
    const float k = float(k_), turn = std::copysign(std::max(std::abs(across), 0.15f), across);
    const float cx = x * k, cy = y * k, wide = std::max(s.x, float(s.w) - s.x) * std::abs(turn);
    int x0 = int(std::floor(cx - wide)), x1 = int(std::ceil(cx + wide)), y0 = int(std::floor(cy - s.y)), y1 = int(std::ceil(cy + float(s.h) - s.y));
    if (scanner) { // cut to its glass
        x0 = std::max(x0, int((kLeft + 0.25f) * k));
        x1 = std::min(x1, int((kRight - 0.25f) * k) - 1);
        y0 = std::max(y0, int((kTop + 0.25f) * k));
        y1 = std::min(y1, int((kBottom - 0.25f) * k) - 1);
    }
    if (!c.cut(x0, y0, x1, y1)) return;
    const auto at = [&](int i, int j) { return i < 0 || j < 0 || i >= s.w || j >= s.h ? std::array<float, 4>{} : s.px[size_t(j * s.w + i)]; };
    for (int j = y0; j <= std::min(y1, kLines * k_ - 1); ++j)
        for (int i = x0; i <= x1; ++i) {
            const float u = (float(i) + 0.5f - cx) / turn + s.x - 0.5f, v = float(j) + 0.5f - cy + s.y - 0.5f;
            const float fu = std::floor(u), fv = std::floor(v), a = u - fu, b = v - fv;
            const auto p = at(int(fu), int(fv)), q = at(int(fu) + 1, int(fv)), r = at(int(fu), int(fv) + 1), t = at(int(fu) + 1, int(fv) + 1);
            std::array<float, 4> m;
            for (size_t n = 0; n < 4; ++n) m[n] = ((p[n] * (1.0f - a) + q[n] * a) * (1.0f - b) + (r[n] * (1.0f - a) + t[n] * a) * b) * strength;
            if (m[3] <= 0.0f) continue;
            uint32_t& own = c.at(i, j);
            const Rgb under = rgb(own);
            own = clip(under.r * (1.0f - m[3]) + m[0]) << 16 | clip(under.g * (1.0f - m[3]) + m[1]) << 8 | clip(under.b * (1.0f - m[3]) + m[2]);
        }
}

float DefenderPanel::write(SpillCanvas& c, Face face, float size, float x, float y, bool from_right, const std::string& text, Colour own, float halo, float strength) {
    if (!writer_ || text.empty()) return 0.0f;
    const int pixels = std::max(6, int(std::lround(size * float(k_))));
    if (texts_.size() > 64) texts_.clear(); // old scores
    auto [it, fresh] = texts_.try_emplace({int(face) << 16 | pixels, text});
    Text& t = it->second;
    if (fresh) {
        t.ink = writer_(face, pixels, text);
        if (t.ink.v.size() != size_t(t.ink.w) * size_t(t.ink.h)) t.ink = {};
        // Blurred twice across and down, for its halo.
        const int reach = t.halo_reach = 2 * k_, w = t.ink.w + 2 * reach, h = t.ink.h + 2 * reach, r = std::max(1, reach / 2);
        if (!t.ink.v.empty()) {
            std::vector<int> a(size_t(w) * size_t(h), 0), b = a;
            for (int j = 0; j < t.ink.h; ++j)
                for (int i = 0; i < t.ink.w; ++i) a[size_t((j + reach) * w + i + reach)] = t.ink.v[size_t(j * t.ink.w + i)];
            for (const int step : {1, w, 1, w}) {
                for (int j = 0; j < h; ++j)
                    for (int i = 0; i < w; ++i) {
                        int sum = 0;
                        const int place = step == 1 ? i : j, last = step == 1 ? w : h;
                        for (int q = std::max(-r, -place); q <= std::min(r, last - 1 - place); ++q) sum += a[size_t(j * w + i + q * step)];
                        b[size_t(j * w + i)] = sum / (2 * r + 1);
                    }
                a.swap(b);
            }
            t.halo.resize(a.size());
            std::transform(a.begin(), a.end(), t.halo.begin(), [](int v) { return uint8_t(v); });
        }
    }
    if (t.ink.v.empty()) return 0.0f;
    const int left = int(std::lround(x * float(k_))) - (from_right ? t.ink.w : 0), top = int(std::lround(y * float(k_))) - t.ink.h;
    const auto lay_on = [&](const std::vector<uint8_t>& v, int w, int h, int ox, int oy, float part) {
        int x0 = ox, y0 = oy, x1 = ox + w - 1, y1 = std::min(oy + h, kLines * k_) - 1;
        if (!c.cut(x0, y0, x1, y1)) return;
        for (int j = y0; j <= y1; ++j)
            for (int i = x0; i <= x1; ++i)
                if (const uint8_t q = v[size_t((j - oy) * w + i - ox)]) cover(c, i, j, as_rgb(own), float(q) / 255.0f * part);
    };
    const int reach = t.halo_reach;
    if (halo > 0.0f) lay_on(t.halo, t.ink.w + 2 * reach, t.ink.h + 2 * reach, left - reach, top - reach, halo * strength);
    lay_on(t.ink.v, t.ink.w, t.ink.h, left, top, strength);
    return float(t.ink.w) / float(k_);
}

void DefenderPanel::glass(const DefenderScene* scene, uint32_t flash, Colour edge, std::vector<uint32_t>& out) const {
    const int w = kW * k_, h = kLines * k_;
    const float one = 1.0f / float(k_);
    const uint32_t light = std::max({flash >> 16 & 255, flash >> 8 & 255, flash & 255}) / 2;
    for (int y = 0; y < h; ++y) {
        uint32_t* row = &out[size_t(y) * size_t(w)];
        const float down = (float(y) + 0.5f) / float(h), line = (float(y) + 0.5f) * one;
        // The sky, darker towards the top; without a scenery, a night that ends with the band.
        const uint32_t veil = uint32_t(256.0f * (down < 0.75f ? 0.74f - 0.24f * down / 0.75f : 0.5f * (1.0f - down) / 0.25f));
        const Colour night = toward({9.0f, 18.0f, 40.0f}, {0.0f, 0.0f, 0.0f}, down * down);
        const uint32_t plain = uint32_t(night[0]) << 16 | uint32_t(night[1]) << 8 | uint32_t(night[2]);
        if (scene) {
            const uint32_t* sky = scene->line(y);
            for (int x = 0; x < w; ++x) row[x] = lay(sky[x], {3.0f, 8.0f, 20.0f}, veil);
        } else {
            std::fill_n(row, w, plain);
        }
        if (light) // the board's flash, at half its strength as on the scenery
            for (int x = 0; x < w; ++x) row[x] = lay(row[x], bright(colour(flash)), light);
        const float fall = std::clamp((line - kTop) / (kBottom - kTop), 0.0f, 1.0f);
        const Colour pane = toward({24.0f, 56.0f, 100.0f}, {5.0f, 13.0f, 30.0f}, fall);
        const float thick = 0.55f + 0.15f * fall;
        const int from = std::max(0, int((kLeft - 3.0f) * float(k_))), to = std::min(w, int((kRight + 3.0f) * float(k_)));
        for (int x = from; x < to; ++x) {
            const float far = outside((float(x) + 0.5f) * one, line);
            if (far > 3.0f) continue;
            const float in = std::clamp(0.5f - far * float(k_), 0.0f, 1.0f);
            if (in > 0.0f) row[x] = lay(row[x], pane, uint32_t(256.0f * thick * in));
            if (far < -3.5f) continue;
            // Its edge, half a pixel wide, and the light it gives.
            const float rim = std::clamp(1.0f - (std::abs(far) - 0.2f) * float(k_), 0.0f, 1.0f), soft = std::max(0.0f, 1.0f - std::abs(far) / 3.0f);
            row[x] = lay(row[x], edge, uint32_t(256.0f * std::max(rim * 0.95f, soft * soft * 0.38f)));
        }
    }
}

void DefenderPanel::relief(const DefenderMotion::Scan& scan, Colour light, std::vector<uint32_t>& out) const {
    const int w = kW * k_, x0 = int(kLeft * float(k_)), x1 = int(kRight * float(k_)), low = int(kBottom * float(k_));
    const float one = 1.0f / float(k_);
    const Colour dark{light[0] * 0.2f, light[1] * 0.28f, light[2] * 0.4f}, line = toward(light, kWhite, 0.45f);
    const auto top = [&](float x) { // softened, so that the board's steps are slopes
        const float at = std::clamp(x - scan.left - 0.5f, 0.0f, float(scan.tops.size()) - 1.001f);
        const size_t n = size_t(at);
        const auto of = [&](size_t i) { return (scan.tops[i ? i - 1 : 0] + 2.0f * scan.tops[i] + scan.tops[std::min(i + 1, scan.tops.size() - 1)]) / 4.0f; };
        return of(n) + (of(n + 1) - of(n)) * (at - float(n));
    };
    float before = top((float(x0) - 0.5f) * one), now = top((float(x0) + 0.5f) * one);
    for (int x = x0; x < x1; ++x) {
        const float after = top((float(x) + 1.5f) * one), steep = (after - before) * 0.5f * float(k_);
        const float slant = 1.0f / std::sqrt(1.0f + steep * steep); // the line as thick on a slope
        for (int y = std::max(0, int((now - 2.0f) * float(k_))); y < low; ++y) {
            const float px = (float(x) + 0.5f) * one, py = (float(y) + 0.5f) * one, in = std::clamp(0.5f - outside(px, py) * float(k_), 0.0f, 1.0f);
            if (in <= 0.0f) continue;
            uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
            const float under = py - now, body = std::clamp(under * float(k_) + 0.5f, 0.0f, 1.0f);
            if (body > 0.0f) p = lay(p, toward(light, dark, std::clamp(under / 9.0f, 0.0f, 1.0f)), uint32_t(256.0f * 0.62f * body * in));
            const float away = std::abs(under) * slant;
            const float v = std::max(std::clamp(1.0f - (away - 0.2f) * float(k_), 0.0f, 1.0f), 0.3f * std::max(0.0f, 1.0f - away / 1.5f));
            if (v > 0.0f) p = lay(p, line, uint32_t(256.0f * v * in));
        }
        before = now;
        now = after;
    }
}

// A player's score, and what is left: ships, smart bombs.
void DefenderPanel::player(SpillCanvas& c, const Defender& d, int who, float x, Colour own, float strength) {
    const bool on = d.game_running();
    if (on || d.score(who)) write(c, Face::Number, 11.0f, x, 15.5f, false, std::to_string(d.score(who)), own, 0.75f, strength);
    if (!on) return;
    const uint16_t record = uint16_t(Defender::kPlayer + who * Defender::kPlayerSize);
    const int ships = d.peek(uint16_t(record + Defender::kReserve)), bombs = d.peek(uint16_t(record + Defender::kBombs));
    const auto row = [&](Drawn what, int n, int most, float from, float y, float step, float after) {
        for (int i = 0; i < (n > most ? 1 : n); ++i) put(c, what, from + step * float(i), y, strength, 1.0f, false);
        if (n > most) write(c, Face::Number, 6.0f, from + after, 27.2f, false, "x" + std::to_string(n), kSoft, 0.0f, strength);
    };
    row(Ship, ships, 3, x + 5.0f, 23.4f, 15.0f, 11.5f);
    row(Bomb, bombs, 3, x + 51.0f, 25.0f, 7.0f, 4.0f);
}

void DefenderPanel::draw(const Defender& d, const DefenderMotion& motion, double t, int k, const DefenderScene* scene, std::vector<uint32_t>& out) {
    if (out.size() != size_t(kW * k) * size_t(Defender::kScreenHeight * k)) return;
    const DefenderMotion::Scan scan = motion.scan(d, t);
    if (!scan.framed) return;
    prepare(k);
    if (scene && !scene->shown()) scene = nullptr;
    // The colours the board gives its frame (another with each wave) and its scores.
    const Colour edge = toward(bright(colour(d.shade(5))), {150.0f, 205.0f, 255.0f}, 0.4f), score = toward(bright(colour(d.shade(1))), kWhite, 0.3f);
    glass(scene, motion.calm ? 0u : d.shade(0), edge, out);

    SpillCanvas c{out, kW * k, Defender::kScreenHeight * k};
    Colour light = toward(bright(colour(d.shade(Defender::kGroundColour))), kWhite, 0.15f);
    if (scene) light = scene->world() == DefenderScene::World::Ice ? Colour{143.0f, 196.0f, 240.0f} : scene->world() == DefenderScene::World::Desert ? Colour{244.0f, 146.0f, 96.0f} : Colour{190.0f, 198.0f, 212.0f};
    if (scan.ground) relief(scan, light, out);

    // The part of the world in sight.
    const float s = float(k), from = kLeft + float(Defender::kScannerView + 32 * Defender::kLeft) / 512.0f, to = from + float(kW) / 16.0f;
    for (int y = int(kTop * s); y < int(kBottom * s); ++y) {
        const float part = 0.17f - 0.11f * (float(y) / s - kTop) / (kBottom - kTop);
        for (int x = int(from * s); x < int(to * s); ++x) c.at(x, y) = lay(c.at(x, y), kWhite, uint32_t(256.0f * part));
    }
    const auto bar = [&](float x0, float y0, float x1, float y1) {
        for (int y = int(std::lround(y0 * s)); y < int(std::lround(y1 * s)); ++y)
            for (int x = int(std::lround(x0 * s)); x < int(std::lround(x1 * s)); ++x) c.at(x, y) = 0xFFFFFF;
    };
    constexpr float kThick = 0.75f, kArm = 3.0f;
    for (const float y : {kTop, kBottom - kThick}) bar(from, y, to, y + kThick);
    for (const float x : {from, to - kThick}) {
        bar(x, kTop, x + kThick, kTop + kArm);
        bar(x, kBottom - kArm, x + kThick, kBottom);
    }

    // The humans first, the enemies over them, then the ship.
    for (const bool human : {true, false})
        for (const DefenderMotion::Blip& b : scan.blips) {
            const Kind kd = kind(b.colours);
            if ((kd == Kind::Human) != human) continue;
            if (kd == Kind::Other) { // its own dot
                for (int i = 0; i < 4; ++i)
                    if (const int v = b.colours >> (12 - 4 * i) & 15; v && b.x > kLeft + 1.0f && b.x < kRight - 1.0f)
                        c.block(int(std::lround((b.x - 1.0f + float(i % 2)) * s)), int(std::lround((b.y - 1.0f + float(i / 2)) * s)), k, d.shade(uint8_t(v)));
                continue;
            }
            static constexpr std::array<Drawn, 7> kDrawing{Lander, Mutant, Baiter, Bomber, Pod, Swarmer, SmallMan};
            put(c, kDrawing[size_t(kd)], b.x, b.y, 1.0f, 1.0f, true);
        }
    if (scan.there) {
        float way = d.peek(Defender::kHeading) & 0x80 ? -1.0f : 1.0f;
        for (const DefenderMotion::Thing& th : motion.things())
            if (th.now.kind == Defender::Mark::Ship && motion.shown(th)) way = float(motion.heading(th, t));
        c.light(scan.ship.x * s, scan.ship.y * s, 4.0f * s, 255.0f, 255.0f, 255.0f, 0.2f);
        put(c, SmallShip, scan.ship.x - 1.0f * way, scan.ship.y - 0.7f, 1.0f, way, true);
    }

    const bool two = d.players() == 2, on = d.game_running();
    const auto strength = [&](int who) { return two && on && d.current_player() != who ? 0.45f : 1.0f; };
    player(c, d, 0, 8.5f, score, strength(0));
    if (two) {
        player(c, d, 1, 220.0f, score, strength(1));
        return;
    }
    constexpr float kFrom = 220.0f, kTo = 286.5f;
    const auto number = [](int v) { // in groups of three
        std::string n = std::to_string(v);
        if (n.size() > 3) n.insert(n.size() - 3, " ");
        return n;
    };
    write(c, Face::Word, 5.2f, kTo, 10.5f, true, record_word(lang_) + std::string(" ") + number(std::max(d.high_score(), d.score(0))), kSoft, 0.0f, 1.0f);
    if (!on) return;
    const float wide = write(c, Face::Word, 5.6f, kFrom, 10.5f, false, wave_word(lang_), kSoft, 0.0f, 1.0f);
    write(c, Face::Number, 5.8f, kFrom + wide + 2.2f, 10.5f, false, std::to_string(d.peek(Defender::kPlayer + Defender::kWave)), kWhite, 0.3f, 1.0f);
    const int alive = humans(d), taken = std::min(int(d.abductions().size()), alive);
    for (int i = 0; i < kHumans; ++i) put(c, i >= alive ? Lost : i >= alive - taken ? Taken : Man, kFrom + 1.6f + 4.6f * float(i), 18.3f, 1.0f, 1.0f, false);
    write(c, Face::Word, 5.6f, kTo, 20.2f, true, std::to_string(alive) + " / " + std::to_string(kHumans), alive ? kWhite : Colour{255.0f, 90.0f, 80.0f}, 0.0f, 1.0f);

    // How far the next ship is.
    const int next = next_ship(d, 0);
    if (!next) return;
    constexpr float kBarTo = 268.0f, kBarY = 27.4f, kHalf = 0.9f;
    const float done = to_next_ship(d, 0);
    for (int y = int((kBarY - 3.0f) * s); y < int((kBarY + 3.0f) * s); ++y)
        for (int x = int((kFrom - 3.0f) * s); x < int((kBarTo + 3.0f) * s); ++x) {
            const float px = (float(x) + 0.5f) / s, py = (float(y) + 0.5f) / s - kBarY;
            const auto far = [&](float end) { return std::hypot(px - std::clamp(px, kFrom + kHalf, end), py) - kHalf; };
            const float end = kFrom + kHalf + (kBarTo - kFrom - 2.0f * kHalf) * done, full = far(end);
            uint32_t& p = c.at(x, y);
            p = lay(p, {34.0f, 52.0f, 94.0f}, uint32_t(256.0f * std::clamp(0.5f - far(kBarTo - kHalf) * s, 0.0f, 1.0f)));
            const float glow = std::max(0.0f, 1.0f - std::max(full, 0.0f) / 2.0f);
            p = lay(p, {125.0f, 255.0f, 154.0f}, uint32_t(256.0f * std::max(std::clamp(0.5f - full * s, 0.0f, 1.0f), 0.35f * glow * glow)));
        }
    write(c, Face::Word, 4.8f, kTo, 29.2f, true, number(next), kSoft, 0.0f, 1.0f);
}

} // namespace ae
