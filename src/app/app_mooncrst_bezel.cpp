#include "app.h"

// Moon Cresta: the supplied 21:9 bezel is a cockpit that flies (core/mooncrst_bezel.h).
// Only with that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::MoonCrestaBezel;
constexpr float kPi = 3.14159265f;

// Triangles, gathered then drawn at once.
struct Mesh {
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
    void quad(const SDL_Vertex& a, const SDL_Vertex& b, const SDL_Vertex& c, const SDL_Vertex& d) { // around
        const int n = int(points.size());
        points.insert(points.end(), {a, b, c, d});
        corners.insert(corners.end(), {n, n + 1, n + 2, n, n + 2, n + 3});
    }
    // A shape with straight sides around a middle, one colour, another at its edge.
    void fan(const SDL_FPoint& middle, const std::vector<SDL_FPoint>& around, const SDL_FColor& in, const SDL_FColor& out) {
        const int first = int(points.size()), n = int(around.size());
        points.push_back({middle, in, {}});
        for (int i = 0; i < n; ++i) {
            points.push_back({around[size_t(i)], out, {}});
            corners.insert(corners.end(), {first, first + 1 + i, first + 1 + (i + 1) % n});
        }
    }
    void draw(SDL_Renderer* r, SDL_Texture* t, SDL_BlendMode how) const {
        if (corners.empty()) return;
        if (t) SDL_SetTextureBlendMode(t, how);
        else SDL_SetRenderDrawBlendMode(r, how);
        SDL_RenderGeometry(r, t, points.data(), int(points.size()), corners.data(), int(corners.size()));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
};

SDL_FColor colour(const Bezel::Rgb& c, float much = 1.0f, float alpha = 1.0f) { return {c[0] * much, c[1] * much, c[2] * much, alpha}; }

float part(uint32_t seed, int n) { // always the same in [0, 1)
    uint32_t v = seed * 0x9E3779B1u ^ uint32_t(n + 1) * 0x85EBCA6Bu;
    v = (v ^ v >> 15) * 0xC2B2AE35u;
    v ^= v >> 13;
    return float(v >> 8) / 16777216.0f;
}

} // namespace

void App::release_mooncrst_bezel() { mc_bezel_show.reset(); }

// Before the bezel is drawn. False: it stays as it is.
bool App::step_mooncrst_bezel() {
    const auto* view = mooncrst() ? artwork.view("Moon_Cresta_21:9") : nullptr;
    if (!settings.sh_bezel || !view || settings.artwork_view != "Moon_Cresta_21:9") {
        if (!mooncrst() || !settings.sh_bezel) mc_bezel_show.reset();
        return false;
    }
    // The bezel supplied for it, not another drawing under its name.
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    if (!near(all.w, Bezel::kWidth) || !near(all.h, Bezel::kHeight) || !near(view->screen.x, Bezel::kGameX) || !near(view->screen.y, Bezel::kGameY) || !near(view->screen.w, Bezel::kGameWide)) return false;
    if (!mc_bezel_show) mc_bezel_show = std::make_unique<MoonCrestaBezelShow>(supplied_folder("mouncrst_hd", "cockpit.png"));
    return mc_bezel_show->pictures.ready(renderer);
}

void App::draw_mooncrst_bezel(const SDL_FRect& region) {
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Bezel::kWidth * at.scale), std::round(Bezel::kHeight * at.scale)};
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    mc_bezel.look((region.x - all.x) / at.scale, (region.y - all.y) / at.scale, (region.x + region.w - all.x) / at.scale);
    mc_bezel_show->draw(renderer, all, clip, mc_bezel, display_time());
}

void MoonCrestaBezelShow::draw(SDL_Renderer* renderer, const SDL_FRect& all, const SDL_Rect& clip, const ae::MoonCrestaBezel& bezel, double t) const {
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * kx, all.y + y * ky}; };
    SDL_Texture *outside = pictures.at(Outside), *cockpit = pictures.at(Cockpit), *atlas = pictures.at(Pieces);
    const auto pieces = Bezel::pieces();
    // A piece, moved by (dx, dy), turned about its point.
    const auto lay = [&](Mesh& m, const Bezel::Piece& p, float dx, float dy, float turn, float size, const SDL_FColor& c) {
        const float cs = std::cos(turn) * size, sn = std::sin(turn) * size;
        const auto corner = [&](int i, int j) {
            const float x = float(p.x + i * p.w) - p.turn_x, y = float(p.y + j * p.h) - p.turn_y;
            return SDL_Vertex{screen(p.turn_x + dx + x * cs - y * sn, p.turn_y + dy + x * sn + y * cs), c,
                              {float(p.u + i * p.w) / float(atlas->w), float(p.v + j * p.h) / float(atlas->h)}};
        };
        m.quad(corner(0, 0), corner(1, 0), corner(1, 1), corner(0, 1));
    };

    // Outside: the landscape, twice where explosions light it.
    const Bezel::Rgb day = bezel.daylight(t);
    const auto blasts = bezel.blasts(t);
    Mesh land, flash, glow;
    constexpr int kAcross = 40, kDown = 14;
    const float right = Bezel::kOutsideX + float(outside->w), foot = Bezel::kOutsideY + float(outside->h);
    for (int j = 0; j <= kDown; ++j)
        for (int i = 0; i <= kAcross; ++i) {
            const float u = float(i) / float(kAcross), v = float(j) / float(kDown);
            const float x = Bezel::kOutsideX + u * (right - Bezel::kOutsideX), y = Bezel::kOutsideY + v * (foot - Bezel::kOutsideY);
            auto to = bezel.drift(x, y, t);
            // It never comes away from the edges.
            if (i == 0) to[0] = std::min(to[0], 0.0f);
            if (i == kAcross) to[0] = std::max(to[0], Bezel::kWidth);
            if (j == 0) to[1] = std::min(to[1], 0.0f);
            const SDL_FPoint on = screen(to[0], to[1]);
            land.points.push_back({on, colour(day), {u, v}});
            if (!blasts.empty()) {
                const auto more = bezel.flash(to[0], to[1], t);
                flash.points.push_back({on, colour(more), {u, v}});
                glow.points.push_back({on, colour(more, 0.30f), {}});
            }
        }
    for (int j = 0; j < kDown; ++j)
        for (int i = 0; i < kAcross; ++i) {
            const int a = j * (kAcross + 1) + i, c = a + kAcross + 1;
            land.corners.insert(land.corners.end(), {a, a + 1, c, a + 1, c + 1, c});
        }
    if (!blasts.empty()) flash.corners = glow.corners = land.corners;

    // The explosions, as a comic strip draws them: a star of three colours with a
    // black outline that bursts, then puffs of smoke.
    Mesh bursts;
    for (const auto& b : blasts) {
        const float open = std::min(1.0f, b.age / 0.10f) * (1.0f + 0.12f * std::sin(b.age * 26.0f) * (1.0f - b.age));
        const float left = std::clamp((0.62f - b.age) / 0.30f, 0.0f, 1.0f); // of its fire
        constexpr int kPuffs = 9;
        const float puff = std::clamp((b.age - 0.18f) / 0.25f, 0.0f, 1.0f) * std::sqrt(std::clamp((1.0f - b.age) / 0.45f, 0.0f, 1.0f));
        const auto round = [&](float x, float y, float r, const SDL_FColor& c) {
            std::vector<SDL_FPoint> around(18);
            for (size_t i = 0; i < around.size(); ++i) {
                const float a = 2.0f * kPi * float(i) / float(around.size());
                around[i] = screen(x + r * std::cos(a), y + r * std::sin(a));
            }
            bursts.fan(screen(x, y), around, c, c);
        };
        if (puff > 0.0f)
            for (const bool line : {true, false})
                for (int n = 0; n < kPuffs; ++n) {
                    const float a = 2.0f * kPi * (float(n) + 0.7f * part(b.seed, n)) / float(kPuffs), far = b.size * (0.42f + 0.38f * b.age) * (0.7f + 0.5f * part(b.seed, n + 20));
                    const float r = b.size * (0.20f + 0.17f * part(b.seed, n + 40)) * puff, grey = 0.30f + 0.28f * part(b.seed, n + 60);
                    round(b.x + far * std::cos(a), b.y + far * std::sin(a) - 26.0f * b.age, line ? r + 2.6f : r, line ? SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f} : SDL_FColor{grey * day[0], grey * day[1], grey * 1.05f * day[2], 1.0f});
                }
        if (left <= 0.0f) continue;
        constexpr int kSpikes = 13;
        const auto star = [&](float size, float grow, int which, const SDL_FColor& c) {
            std::vector<SDL_FPoint> around;
            for (int i = 0; i < 2 * kSpikes; ++i) {
                const float a = kPi * (float(i) + 0.5f * part(b.seed, which + i)) / float(kSpikes);
                const float r = size * b.size * open * (i % 2 ? 0.50f + 0.10f * part(b.seed, which + i + 100) : 0.82f + 0.42f * part(b.seed, which + i + 100)) * (0.25f + 0.75f * left) + grow;
                around.push_back(screen(b.x + r * std::cos(a), b.y + r * std::sin(a)));
            }
            bursts.fan(screen(b.x, b.y), around, c, c);
        };
        const SDL_FColor own{0.25f + 0.75f * b.light[0], 0.10f + 0.80f * b.light[1], 0.05f + 0.90f * b.light[2], 1.0f};
        star(1.0f, 4.0f, 0, {0.0f, 0.0f, 0.0f, 1.0f});
        star(1.0f, 0.0f, 0, {1.0f, 0.24f, 0.03f, 1.0f});
        star(0.72f, 0.0f, 200, own);
        star(0.45f * left, 0.0f, 400, {1.0f, 1.0f, 0.92f, 1.0f});
    }

    // The fighters, and their lasers: orange, a black line around, a glow.
    Mesh ships, halos, rays;
    const float shade = 0.45f;
    const SDL_FColor lit{1.0f - shade * (1.0f - day[0]), 1.0f - shade * (1.0f - day[1]), 1.0f - shade * (1.0f - day[2]), 1.0f};
    for (int n = 1; n >= 0; --n) { // the large one is nearer
        const auto pose = bezel.fighter(n, t);
        const auto& p = pieces[size_t(n)];
        lay(ships, p, pose.x - p.turn_x, pose.y - p.turn_y, pose.turn, pose.size, lit);
    }
    for (const auto& b : bezel.bolts(t)) {
        const float dx = b.head[0] - b.tail[0], dy = b.head[1] - b.tail[1], far = std::max(1e-3f, std::hypot(dx, dy)), ux = dx / far, uy = dy / far;
        const auto ray = [&](float more, float share, const SDL_FColor& c) {
            const float a = (b.tail_wide * share + more) / 2.0f, z = (b.head_wide * share + more) / 2.0f, over = share > 0.9f ? more : 0.0f;
            const float x0 = b.tail[0] - over * ux, y0 = b.tail[1] - over * uy, x1 = b.head[0] + over * ux, y1 = b.head[1] + over * uy;
            rays.quad({screen(x0 - uy * a, y0 + ux * a), c, {}}, {screen(x1 - uy * z, y1 + ux * z), c, {}}, {screen(x1 + uy * z, y1 - ux * z), c, {}}, {screen(x0 + uy * a, y0 - ux * a), c, {}});
        };
        ray(2.6f, 1.0f, {0.0f, 0.0f, 0.0f, 1.0f});
        ray(0.0f, 1.0f, {1.0f, 0.27f, 0.10f, 1.0f});
        ray(0.0f, 0.34f, {1.0f, 0.88f, 0.70f, 1.0f});
        const SDL_FColor in{0.42f, 0.10f, 0.03f, 1.0f}, none{0.0f, 0.0f, 0.0f, 1.0f};
        for (const float side : {-1.0f, 1.0f}) {
            const float a = 3.5f * b.tail_wide * side, z = 3.5f * b.head_wide * side;
            halos.quad({screen(b.tail[0], b.tail[1]), none, {}}, {screen(b.head[0], b.head[1]), in, {}}, {screen(b.head[0] - uy * z, b.head[1] + ux * z), none, {}}, {screen(b.tail[0] - uy * a, b.tail[1] + ux * a), none, {}});
        }
    }

    // All that through the windows: above the game, then on each side of it.
    const float middle = Bezel::kOpenX + Bezel::kOpenWide / 2.0f;
    const auto through = [&](float x0, float y0, float x1, float y1) {
        const SDL_FPoint a = screen(x0, y0), b = screen(x1, y1);
        const SDL_Rect window{int(std::round(a.x)), int(std::round(a.y)), int(std::round(b.x)) - int(std::round(a.x)), int(std::round(b.y)) - int(std::round(a.y))};
        SDL_Rect seen;
        if (!SDL_GetRectIntersection(&window, &clip, &seen)) return;
        SDL_SetRenderClipRect(renderer, &seen);
        land.draw(renderer, outside, SDL_BLENDMODE_NONE);
        flash.draw(renderer, outside, SDL_BLENDMODE_ADD);
        glow.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        bursts.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
        halos.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        rays.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
        ships.draw(renderer, atlas, SDL_BLENDMODE_BLEND);
    };
    constexpr float kSill = 350.0f, kReach = 295.0f; // under the frame around the opening
    through(0.0f, 0.0f, Bezel::kWidth, kSill);
    through(0.0f, kSill, middle - kReach, foot);
    through(middle + kReach, kSill, Bezel::kWidth, foot);
    SDL_SetRenderClipRect(renderer, &clip);

    // The cockpit, and what the game's lights do to it.
    const float power = bezel.power(t), own = 0.50f + 0.45f * power;
    SDL_SetTextureBlendMode(cockpit, SDL_BLENDMODE_BLEND);
    // It turns red with the sky while the ship is lost.
    const Bezel::Rgb tint{own, own * (0.40f + 0.60f * day[1]), own * (0.40f + 0.60f * day[2])};
    SDL_SetTextureColorModFloat(cockpit, tint[0], tint[1], tint[2]);
    SDL_RenderTexture(renderer, cockpit, nullptr, &all);
    const auto lamps = bezel.lamps(t);
    const auto light = [&](float x, float y) {
        ae::BezelLight l = ae::light_at(lamps, (x - Bezel::kGameX) * float(ae::Galaxian::kScreenWidth) / Bezel::kGameWide, (y - Bezel::kGameY) * float(ae::Galaxian::kScreenHeight) / Bezel::kGameHigh);
        for (size_t k = 0; k < 3; ++k) l.side[k] = 0.62f * l.side[k] + 0.34f * (l.below[k] + l.above[k]); // one picture for all sides
        return l;
    };
    if (!lamps.empty())
        BezelShine(Bezel::kWidth, Bezel::kHeight, {Bezel::kOpenX, Bezel::kOpenY, Bezel::kOpenWide, Bezel::kOpenHigh}, light).draw(renderer, all, pictures.at(Shine), &ae::BezelLight::side);

    // The dashboard.
    Mesh solid, more, halo, needles;
    for (size_t i = 2; i < pieces.size(); ++i) {
        const auto& p = pieces[i];
        const SDL_FColor full{own, own, own, 1.0f};
        if (p.kind == Bezel::Lever) {
            const float down = bezel.pushed(i, t);
            lay(solid, p, 0.0f, down, 0.0f, 1.0f, full);
            const auto l = light(p.turn_x, p.turn_y).side;
            lay(more, p, 0.0f, down, 0.0f, 1.0f, colour({std::min(1.0f, l[0]), std::min(1.0f, l[1]), std::min(1.0f, l[2])}, 0.6f));
            continue;
        }
        const float v = bezel.lit(i, t), over = v - 1.0f;
        float down = 0.0f;
        if (p.kind == Bezel::Key) {
            const float much = bezel.pressed(i, t);
            if (much <= 0.0f) continue;
            // Black where it was, then lower.
            lay(solid, p, 0.0f, 0.0f, 0.0f, 1.0f, {0.0f, 0.0f, 0.0f, 1.0f});
            down = 6.0f * much;
            lay(solid, p, 0.0f, down, 0.0f, 1.0f, full);
        } else if (v > 0.01f)
            lay(solid, p, 0.0f, 0.0f, 0.0f, 1.0f, {1.0f, 1.0f, 1.0f, std::min(1.0f, v)});
        if (over <= 0.01f) continue;
        lay(more, p, 0.0f, down, 0.0f, 1.0f, {over, over, over, 1.0f});
        std::vector<SDL_FPoint> around(20);
        const float rx = 0.5f * float(p.w) + 16.0f, ry = 0.5f * float(p.h) + 16.0f;
        for (size_t n = 0; n < around.size(); ++n) {
            const float a = 2.0f * kPi * float(n) / float(around.size());
            around[n] = screen(p.turn_x + rx * std::cos(a), p.turn_y + down + ry * std::sin(a));
        }
        halo.fan(screen(p.turn_x, p.turn_y + down), around, colour(Bezel::rgb(p.colour), 0.42f * over), {0.0f, 0.0f, 0.0f, 1.0f});
    }
    solid.draw(renderer, atlas, SDL_BLENDMODE_BLEND);
    more.draw(renderer, atlas, SDL_BLENDMODE_ADD);
    halo.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    for (int d = 0; d < Bezel::kDials; ++d) {
        const auto n = bezel.needle(d, t);
        const float dx = n.tip[0] - n.middle[0], dy = n.tip[1] - n.middle[1], far = std::max(1.0f, std::hypot(dx, dy)), ux = dx / far, uy = dy / far, much = 0.35f + 0.65f * power;
        const SDL_FColor c{1.0f * much, 0.31f * much, 0.07f * much, 1.0f};
        const float wide = d == 2 ? 2.4f : 3.0f, back = 0.24f * far;
        needles.quad({screen(n.middle[0] - back * ux - uy * wide, n.middle[1] - back * uy + ux * wide), c, {}}, {screen(n.tip[0] - uy * 0.8f, n.tip[1] + ux * 0.8f), c, {}},
                     {screen(n.tip[0] + uy * 0.8f, n.tip[1] - ux * 0.8f), c, {}}, {screen(n.middle[0] - back * ux + uy * wide, n.middle[1] - back * uy - ux * wide), c, {}});
        std::vector<SDL_FPoint> around(18);
        const float r = d == 0 ? 7.5f : d == 1 ? 7.0f : 5.0f;
        for (size_t i = 0; i < around.size(); ++i) {
            const float a = 2.0f * kPi * float(i) / float(around.size());
            around[i] = screen(n.middle[0] + r * std::cos(a), n.middle[1] + 1.15f * r * std::sin(a));
        }
        needles.fan(screen(n.middle[0], n.middle[1]), around, c, c);
    }
    needles.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
