#include "app.h"

#include "core/galaxian_bezel_pieces.h"

// Galaxian: the supplied 21:9 bezel comes alive (core/galaxian_bezel.h). Only with
// that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::GalaxianBezel;
namespace pieces = ae::galaxian_pieces;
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
    // A disc, whole up to `full` of its radius, nothing at its edge.
    void disc(const SDL_FPoint& at, float rx, float ry, float full, const SDL_FColor& c) {
        constexpr int kSides = 36;
        const int first = int(points.size());
        SDL_FColor none = c;
        none.a = 0.0f;
        for (int i = 0; i < kSides; ++i) {
            const float a = 2.0f * kPi * float(i) / float(kSides), x = std::cos(a), y = std::sin(a);
            points.push_back({{at.x + rx * full * x, at.y + ry * full * y}, c, {}});
            points.push_back({{at.x + rx * x, at.y + ry * y}, none, {}});
            const int n = first + 2 * i, m = first + 2 * ((i + 1) % kSides);
            corners.insert(corners.end(), {n, n + 1, m + 1, n, m + 1, m});
            if (i > 1) corners.insert(corners.end(), {first, n - 2, n});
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

SDL_FColor colour(const Bezel::Rgb& c, float much = 1.0f) { return {c[0] * much, c[1] * much, c[2] * much, 1.0f}; }

} // namespace

void App::release_galaxian_bezel() { gx_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::galaxian_reliefs(const ae::Artwork::Options& o) const {
    if (!galaxian() || o.view != "Galaxian_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    if (all.w <= 0.0f || all.h <= 0.0f) return false;
    const float k = Bezel::kWidth / all.w; // the view is not in the picture's pixels
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 2.0f; };
    return near(all.h * k, Bezel::kHeight) && near((view->screen.x - all.x) * k, Bezel::kGameX) && near((view->screen.y - all.y) * k, Bezel::kGameY) && near(view->screen.w * k, Bezel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_galaxian_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !galaxian_reliefs(o)) {
        if (!galaxian() || !settings.sh_bezel) gx_bezel_show.reset();
        return false;
    }
    if (!gx_bezel_show) gx_bezel_show = std::make_unique<GalaxianBezelShow>(supplied_folder("galaxian_hd", "planetes.png"));
    if (!gx_bezel_show->pictures.ready(renderer)) return false;
    o.dim = Bezel::kDim;
    return true;
}

void App::draw_galaxian_bezel(const SDL_FRect& region) {
    const auto& at = artwork.placing();
    const auto* view = artwork.view(settings.artwork_view);
    if (at.scale <= 0.0f || !view) return;
    // Placed as the bezel's picture is, to the pixel.
    const auto b = ae::layout::extent(*view, {});
    const SDL_FRect all{std::round(at.origin.x + b.x * at.scale), std::round(at.origin.y + b.y * at.scale), std::round(b.w * at.scale), std::round(b.h * at.scale)};
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    gx_bezel_show->draw(renderer, all, clip, gx_bezel, display_time());
}

void GalaxianBezelShow::draw(SDL_Renderer* renderer, const SDL_FRect& all, const SDL_Rect& clip, const ae::GalaxianBezel& bezel, double t) const {
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * kx, all.y + y * ky}; };
    const auto seen = [&](float x, float y, float r) { // some of it is in the picture
        const SDL_FPoint p = screen(x, y);
        return p.x + r * kx > float(clip.x) && p.x - r * kx < float(clip.x + clip.w) && p.y + r * ky > float(clip.y) && p.y - r * ky < float(clip.y + clip.h);
    };
    SDL_SetRenderClipRect(renderer, &clip);
    const auto lamps = bezel.lamps(t);
    constexpr float kLeft = Bezel::kGameX - 2.0f, kTop = Bezel::kGameY - 2.0f, kRight = Bezel::kGameX + Bezel::kGameWide + 2.0f, kFoot = Bezel::kGameY + Bezel::kGameHigh + 2.0f;

    // The sky around the opening, black: nothing of the still drawing is left.
    {
        Mesh sky;
        constexpr SDL_FColor kBlack{0.0f, 0.0f, 0.0f, 1.0f};
        const auto box = [&](float x0, float y0, float x1, float y1) { sky.quad({screen(x0, y0), kBlack, {}}, {screen(x1, y0), kBlack, {}}, {screen(x1, y1), kBlack, {}}, {screen(x0, y1), kBlack, {}}); };
        box(0.0f, 0.0f, kLeft, Bezel::kHeight);
        box(kRight, 0.0f, Bezel::kWidth, Bezel::kHeight);
        box(kLeft, 0.0f, kRight, kTop);
        box(kLeft, kFoot, kRight, Bezel::kHeight);
        sky.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
    }

    // The stars.
    SDL_Texture* trails = pictures.at(Trails);
    const auto spot = [&](Mesh& m, float left, float x, float y, float rx, float ry, const SDL_FColor& c) {
        const float u0 = left / float(trails->w), u1 = (left + 64.0f) / float(trails->w), v0 = pieces::kSpots / float(trails->h), v1 = (pieces::kSpots + 64.0f) / float(trails->h);
        m.quad({screen(x - rx, y - ry), c, {u0, v0}}, {screen(x + rx, y - ry), c, {u1, v0}}, {screen(x + rx, y + ry), c, {u1, v1}}, {screen(x - rx, y + ry), c, {u0, v1}});
    };
    Mesh stars, tails;
    // Never much under a pixel: it would blink as it moves.
    const float least = 1.5f / kx;
    for (int i = 0; i < Bezel::kStars; ++i) {
        const auto s = bezel.star(i, t);
        const float half = 0.68f * std::max(s.size, least);
        if (!seen(s.x, s.y - s.tail / 2.0f, half + s.tail)) continue;
        if (s.x + half > kLeft - Bezel::kEdge && s.x - half < kRight + Bezel::kEdge && s.y + half > kTop - Bezel::kEdge && s.y - s.tail - half < kFoot + Bezel::kEdge) continue;
        spot(stars, 0.0f, s.x, s.y, half, half, colour(s.light));
        if (s.tail > 1.0f) {
            const float w = 0.36f * std::max(s.size, least);
            const SDL_FColor c = colour(s.light, 0.7f), none{0.0f, 0.0f, 0.0f, 1.0f};
            tails.quad({screen(s.x - w, s.y - s.tail), none, {}}, {screen(s.x + w, s.y - s.tail), none, {}}, {screen(s.x + w, s.y), c, {}}, {screen(s.x - w, s.y), c, {}});
        }
    }
    tails.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    stars.draw(renderer, trails, SDL_BLENDMODE_ADD);

    // The comets: the drawn trails, lit along them, then the heads.
    Mesh drawn, heads;
    const auto lines = Bezel::trails();
    const auto place = [&](const Bezel::Trail& l, float along) { // and the way it goes
        const float at = std::clamp(along, 0.0f, 1.0f) * float(Bezel::kJoints - 1);
        const int i = std::min(int(at), Bezel::kJoints - 2);
        const auto &a = l.line[size_t(i)], &b = l.line[size_t(i) + 1];
        const float k = at - float(i), dx = b[0] - a[0], dy = b[1] - a[1], far = std::max(1e-3f, std::hypot(dx, dy));
        return std::array{a[0] + k * dx, a[1] + k * dy, dx / far, dy / far};
    };
    for (size_t n = 0; n < lines.size(); ++n) {
        const Bezel::Trail& l = lines[n];
        constexpr int kSteps = 2 * (Bezel::kJoints - 1);
        for (int i = 0; i <= kSteps; ++i) {
            const float along = float(i) / float(kSteps);
            // The way it goes at a joint: that of both sides.
            const auto a = place(l, along - 0.004f), b = place(l, along + 0.004f), p = place(l, along);
            float dx = a[2] + b[2], dy = a[3] + b[3];
            const float far = std::max(1e-3f, std::hypot(dx, dy));
            dx /= far, dy /= far;
            const SDL_FColor c = colour(bezel.trail(n, along, t));
            const float u = (0.5f + along * (l.length - 1.0f)) / float(trails->w), half = l.half + 0.5f;
            drawn.points.push_back({screen(p[0] + half * dy, p[1] - half * dx), c, {u, l.top / float(trails->h)}});
            drawn.points.push_back({screen(p[0] - half * dy, p[1] + half * dx), c, {u, (l.top + 2.0f * half) / float(trails->h)}});
            if (i == kSteps) continue;
            const int k = int(drawn.points.size()) - 2;
            drawn.corners.insert(drawn.corners.end(), {k, k + 1, k + 2, k + 1, k + 3, k + 2});
        }
    }
    for (const auto& c : bezel.comets(t)) {
        const auto p = place(lines[c.trail], c.along);
        const float size = 0.7f + 0.3f * c.much;
        spot(heads, 66.0f, p[0], p[1], 78.0f * size, 78.0f * size, colour(c.light, 0.85f * c.much));
        spot(heads, 66.0f, p[0], p[1], 30.0f * size, 30.0f * size, {c.much, c.much, c.much, 1.0f});
        spot(heads, 0.0f, p[0], p[1], 7.0f, 7.0f, {c.much, c.much, c.much, 1.0f});
    }
    drawn.draw(renderer, trails, SDL_BLENDMODE_ADD);
    heads.draw(renderer, trails, SDL_BLENDMODE_ADD);

    // The planets, black, their shadow on what is behind them, then their dots.
    SDL_Texture* skin = pictures.at(Planets);
    const auto planets = Bezel::planets();
    // Half a ring: the far one passes behind its planet.
    const auto ring = [&](Mesh& m, size_t n, const Bezel::Ball& b, bool front) {
        const auto& p = planets[n];
        const float cs = std::cos(p.slope), sn = std::sin(p.slope), from = front ? 0.0f : kPi;
        const bool big = p.ring > 180.0f;
        const float thick = std::max(big ? 4.4f : 2.2f + 0.016f * p.ring, 1.1f / kx);
        constexpr int kSteps = 40;
        for (const float size : {1.0f, 0.93f, 0.86f}) {
            if (size < 1.0f && !big) continue;
            const float wide = size < 0.9f ? 0.6f * thick : thick;
            const int first = int(m.points.size());
            for (int i = 0; i <= kSteps; ++i) {
                const float a = from + kPi * float(i) / float(kSteps), c = std::cos(a), s = std::sin(a);
                const SDL_FColor lit = colour(bezel.ring(n, a, t, lamps)), none{0.0f, 0.0f, 0.0f, 1.0f};
                // Across the line: that of the ellipse there.
                float nx = p.ring_wide * c, ny = p.ring * s;
                const float far = std::max(1e-3f, std::hypot(nx, ny));
                nx /= far, ny /= far;
                for (const float off : {-1.0f, -0.35f, 0.35f, 1.0f}) {
                    const float x = size * p.ring * c + off * wide * nx, y = size * p.ring_wide * s + off * wide * ny;
                    m.points.push_back({screen(b.x + x * cs - y * sn, b.y + x * sn + y * cs), std::abs(off) < 0.5f ? lit : none, {}});
                }
                if (i == kSteps) continue;
                const int k = first + 4 * i;
                for (int j = 0; j < 3; ++j) m.corners.insert(m.corners.end(), {k + j, k + j + 1, k + j + 4, k + j + 1, k + j + 5, k + j + 4});
            }
        }
    };
    for (size_t n = 0; n < planets.size(); ++n) {
        const auto b = bezel.ball(n, t, lamps);
        if (!seen(b.x, b.y, std::max(b.r * 1.3f, planets[n].ring + 6.0f))) continue;
        Mesh body, back, front, dots, grey;
        body.disc(screen(b.x + 0.08f * b.r, b.y + 0.20f * b.r), 1.22f * b.r * kx, 1.22f * b.r * ky, 0.74f, {0.0f, 0.0f, 0.0f, 0.80f});
        body.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
        const bool ringed = planets[n].ring > 0.0f;
        if (ringed) {
            ring(back, n, b, false);
            back.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        }
        Mesh dark;
        dark.disc(screen(b.x, b.y), (b.r + 2.0f) * kx, (b.r + 2.0f) * ky, 0.97f, {0.0f, 0.0f, 0.0f, 1.0f});
        dark.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);

        // Its surface: the one made for the nearest size.
        float nearest = 1e9f;
        for (const auto& s : pieces::kSurfaces) nearest = std::min(nearest, std::fabs(std::log(s.r / b.r)));
        std::array<const Bezel::Surface*, 4> fits{};
        size_t count = 0;
        for (const auto& s : pieces::kSurfaces)
            if (std::fabs(std::log(s.r / b.r)) < nearest + 1e-4f && count < fits.size()) fits[count++] = &s;
        const Bezel::Surface& s = *fits[n % count];
        // It turns about an axis in the picture's plane, a little aslant.
        const float aslant = ringed ? planets[n].slope : 0.35f * std::sin(float(n) * 2.4f), cs = std::cos(aslant), sn = std::sin(aslant);
        const int across = b.r > 90.0f ? 22 : b.r > 50.0f ? 18 : 12, down = b.r > 90.0f ? 18 : b.r > 50.0f ? 14 : 10;
        const size_t points = size_t((across + 1) * (down + 1));
        std::vector<Bezel::Rgb> light(points);
        std::vector<std::array<float, Bezel::kLayers>> much(points);
        std::vector<SDL_FPoint> where(points), on(points);
        std::array<float, Bezel::kLayers> most{};
        for (int j = 0; j <= down; ++j)
            for (int i = 0; i <= across; ++i) {
                const size_t k = size_t(j * (across + 1) + i);
                const float lon = kPi * (float(i) / float(across) - 0.5f), lat = kPi * (float(j) / float(down) - 0.5f);
                const float u = std::cos(lat) * std::sin(lon), v = std::sin(lat), z = std::cos(lat) * std::cos(lon);
                const float x = u * cs - v * sn, y = u * sn + v * cs;
                where[k] = screen(b.x + b.r * x, b.y + b.r * y);
                on[k] = {(s.x + 0.5f + (b.turned + 0.5f * float(i) / float(across)) * s.turn) / float(skin->w), (s.y + 0.5f + float(j) / float(down) * (s.h - 1.0f)) / float(skin->h)};
                auto c = Bezel::lit(b, x, y, z);
                // The edge fades out over the last step: about a pixel and a half.
                if (i > 0 && i < across && j > 0 && j < down) much[k] = Bezel::dots(c);
                grey.points.push_back({where[k], i > 0 && i < across && j > 0 && j < down ? colour(Bezel::shade(b, x, y, z)) : SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f}, {}});
                const float high = std::max({c[0], c[1], c[2], 1e-3f});
                for (float& q : c) q /= high;
                light[k] = c;
                for (size_t l = 0; l < most.size(); ++l) most[l] = std::max(most[l], much[k][l]);
            }
        for (int j = 0; j < down; ++j)
            for (int i = 0; i < across; ++i) {
                const int a = j * (across + 1) + i, c = a + across + 1;
                grey.corners.insert(grey.corners.end(), {a, a + 1, c, a + 1, c + 1, c});
            }
        grey.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        for (int l = 0; l < Bezel::kLayers; ++l) {
            if (most[size_t(l)] < 0.01f) continue;
            const int first = int(dots.points.size());
            const float under = float(l) * (s.h + 2.0f) / float(skin->h);
            for (size_t k = 0; k < points; ++k) dots.points.push_back({where[k], colour(light[k], much[k][size_t(l)]), {on[k].x, on[k].y + under}});
            for (int j = 0; j < down; ++j)
                for (int i = 0; i < across; ++i) {
                    const int a = j * (across + 1) + i, c = a + across + 1;
                    if (much[size_t(a)][size_t(l)] + much[size_t(a + 1)][size_t(l)] + much[size_t(c)][size_t(l)] + much[size_t(c + 1)][size_t(l)] < 0.01f) continue;
                    dots.corners.insert(dots.corners.end(), {first + a, first + a + 1, first + c, first + a + 1, first + c + 1, first + c});
                }
        }
        dots.draw(renderer, skin, SDL_BLENDMODE_ADD);
        if (ringed) {
            ring(front, n, b, true);
            // Dark under it, as it was drawn: it stands out on its planet.
            Mesh under = front;
            for (auto& v : under.points) v.color = {0.0f, 0.0f, 0.0f, v.color.r + v.color.g + v.color.b > 0.0f ? 1.0f : 0.0f};
            under.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
            front.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        }
    }

    // The recess, over them all, and what the game's lights do to it.
    SDL_Texture* recess = pictures.at(Recess);
    const SDL_FPoint first = screen(pieces::kRecess[0], pieces::kRecess[1]);
    const SDL_FRect hole{first.x, first.y, pieces::kRecess[2] * kx, pieces::kRecess[3] * ky};
    SDL_SetTextureBlendMode(recess, SDL_BLENDMODE_BLEND);
    SDL_RenderTexture(renderer, recess, nullptr, &hole);
    if (!lamps.empty()) {
        const float wide = float(ae::Galaxian::kScreenWidth) / Bezel::kGameWide, high = float(ae::Galaxian::kScreenHeight) / Bezel::kGameHigh;
        const BezelShine shine(Bezel::kWidth, Bezel::kHeight, {Bezel::kGameX, Bezel::kGameY, Bezel::kGameWide, Bezel::kGameHigh},
                               [&](float x, float y) { return ae::light_at(lamps, (x - Bezel::kGameX) * wide, (y - Bezel::kGameY) * high); });
        shine.draw(renderer, all, pictures.at(Side), &ae::BezelLight::side);
        shine.draw(renderer, all, pictures.at(Below), &ae::BezelLight::below);
        shine.draw(renderer, all, pictures.at(Above), &ae::BezelLight::above);
    }
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
