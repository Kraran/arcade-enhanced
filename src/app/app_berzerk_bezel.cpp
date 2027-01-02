#include "app.h"

// Berzerk: the supplied 21:9 bezel comes alive (core/berzerk_bezel.h). Only with
// that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::BerzerkBezel;

// Triangles, gathered then drawn at once.
struct Mesh {
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
    int add(SDL_FPoint at, const SDL_FColor& c) {
        points.push_back({at, c, {0.0f, 0.0f}});
        return int(points.size()) - 1;
    }
    // A soft spot, the strongest in its middle.
    void spot(SDL_FPoint at, float rx, float ry, const SDL_FColor& c, const SDL_FColor& edge) {
        constexpr int kSides = 20;
        const int middle = add(at, c);
        for (int i = 0; i < kSides; ++i) {
            const float a = 6.2831853f * float(i) / float(kSides);
            add({at.x + rx * std::cos(a), at.y + ry * std::sin(a)}, edge);
            corners.insert(corners.end(), {middle, middle + 1 + i, middle + 1 + (i + 1) % kSides});
        }
    }
    void draw(SDL_Renderer* r, SDL_BlendMode how) const {
        if (corners.empty()) return;
        SDL_SetRenderDrawBlendMode(r, how);
        SDL_RenderGeometry(r, nullptr, points.data(), int(points.size()), corners.data(), int(corners.size()));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
};

} // namespace

void App::release_berzerk_bezel() { bz_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::berzerk_reliefs(const ae::Artwork::Options& o) const {
    if (!berzerk() || o.view != "Berzerk_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, Bezel::kWidth) && near(all.h, Bezel::kHeight) && near(view->screen.x, Bezel::kGameX) && near(view->screen.w, Bezel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_berzerk_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !berzerk_reliefs(o)) {
        if (!berzerk() || !settings.sh_bezel) bz_bezel_show.reset();
        return false;
    }
    if (!bz_bezel_show) bz_bezel_show = std::make_unique<BerzerkBezelShow>(supplied_folder("berzerk_hd", "cadre-cote.png"));
    if (!bz_bezel_show->pictures.ready(renderer)) return false;
    o.dim = Bezel::kDim;
    return true;
}

void App::draw_berzerk_bezel(const SDL_FRect& region, const ae::Artwork::Options& o) {
    using Show = BerzerkBezelShow;
    const BezelPictures& pictures = bz_bezel_show->pictures;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Bezel::kWidth * at.scale), std::round(Bezel::kHeight * at.scale)};
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);

    // The lights on the reliefs, then what glows in the drawing.
    const auto lamps = bz_bezel.lamps(static_cast<const ae::Berzerk&>(*seen_board), bz_fx, t);
    const auto light = [&](float x, float y) {
        return ae::light_at(lamps, (x - Bezel::kGameX) * float(pic_w()) / Bezel::kGameWide, (y - Bezel::kGameY) * float(pic_h()) / Bezel::kGameHigh);
    };
    const SDL_FRect glass{Bezel::kGameX, Bezel::kGameY, Bezel::kGameWide, Bezel::kGameHigh};
    const BezelShine shine(Bezel::kWidth, Bezel::kHeight, glass, light);
    shine.draw(renderer, all, pictures.at(Show::Side), &ae::BezelLight::side);
    shine.draw(renderer, all, pictures.at(Show::Below), &ae::BezelLight::below);
    shine.draw(renderer, all, pictures.at(Show::Above), &ae::BezelLight::above);
    const BezelShine glows(Bezel::kWidth, Bezel::kHeight, glass, [&](float x, float y) { return ae::BezelLight{bz_bezel.glow(x, y, t), {}, {}}; });
    glows.draw(renderer, all, pictures.at(Show::Glow), &ae::BezelLight::side);

    // Where the drawing moves: it is drawn there again, bent, with its lights.
    const auto pulls = bz_bezel.pulls(t);
    for (const Bezel::Patch& p : Bezel::patches()) {
        if (all.x + (p.x + p.w) * kx < region.x || all.x + p.x * kx > region.x + region.w || all.y + (p.y + p.h) * ky < region.y || all.y + p.y * ky > region.y + region.h) continue;
        const int across = p.columns + 1;
        std::vector<SDL_Vertex> mesh;
        std::vector<char> bent;
        mesh.reserve(size_t(across * (p.rows + 1)));
        for (int j = 0; j <= p.rows; ++j)
            for (int i = 0; i <= p.columns; ++i) {
                const float x = p.x + p.w * float(i) / float(p.columns), y = p.y + p.h * float(j) / float(p.rows);
                const auto to = Bezel::moved(pulls, x, y);
                // Nothing moves at its edges: no seam.
                const bool edge = i == 0 || j == 0 || i == p.columns || j == p.rows;
                const float mx = edge ? x : to[0], my = edge ? y : to[1];
                bent.push_back(std::fabs(mx - x) + std::fabs(my - y) > 0.2f);
                mesh.push_back({{all.x + mx * kx, all.y + my * ky}, {Bezel::kDim, Bezel::kDim, Bezel::kDim, 1.0f}, {x / Bezel::kWidth, y / Bezel::kHeight}});
            }
        std::vector<int> corners;
        std::vector<char> used(mesh.size(), 0);
        for (int j = 0; j < p.rows; ++j)
            for (int i = 0; i < p.columns; ++i) {
                const int a = j * across + i, b = a + 1, c = a + across, d = c + 1;
                if (!bent[size_t(a)] && !bent[size_t(b)] && !bent[size_t(c)] && !bent[size_t(d)]) continue;
                corners.insert(corners.end(), {a, b, c, b, d, c});
                for (const int n : {a, b, c, d}) used[size_t(n)] = 1;
            }
        if (corners.empty()) continue;
        const auto draw = [&](SDL_Texture* picture) { SDL_RenderGeometry(renderer, picture, mesh.data(), int(mesh.size()), corners.data(), int(corners.size())); };
        artwork.each_picture(renderer, region, o, {p.x, p.y, p.w, p.h}, [&](SDL_Texture* picture, const SDL_FRect&, const SDL_FRect&) {
            SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureColorModFloat(picture, 1.0f, 1.0f, 1.0f);
            draw(picture);
        });
        SDL_SetRenderClipRect(renderer, &clip);
        std::vector<std::array<Bezel::Rgb, 4>> lit(mesh.size());
        std::array<float, 4> most{};
        for (size_t n = 0; n < mesh.size(); ++n) {
            if (!used[n]) continue;
            const float x = mesh[n].tex_coord.x * Bezel::kWidth, y = mesh[n].tex_coord.y * Bezel::kHeight;
            const auto l = light(x, y);
            lit[n] = {l.side, l.below, l.above, bz_bezel.glow(x, y, t)};
            for (size_t k = 0; k < 4; ++k) most[k] = std::max({most[k], lit[n][k][0], lit[n][k][1], lit[n][k][2]});
        }
        constexpr Show::Picture kFrom[] = {Show::Side, Show::Below, Show::Above, Show::Glow};
        for (size_t k = 0; k < 4; ++k) {
            SDL_Texture* picture = pictures.at(kFrom[k]);
            SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_ADD);
            // A colour goes up to 1: what is over it in a second pass.
            for (float done = 0.0f; done < std::min(most[k], 2.0f); done += 1.0f) {
                for (size_t n = 0; n < mesh.size(); ++n) {
                    const auto part = [&](size_t i) { return std::clamp(lit[n][k][i] - done, 0.0f, 1.0f); };
                    mesh[n].color = {part(0), part(1), part(2), 1.0f};
                }
                draw(picture);
            }
        }
    }

    // The hero's laser: off, a thread of glass; then the shot runs along it.
    const auto place = [&](float x, float y) {
        const auto to = Bezel::moved(pulls, x, y);
        return SDL_FPoint{all.x + to[0] * kx, all.y + to[1] * ky};
    };
    const float ux = Bezel::kTarget[0] - Bezel::kGun[0], uy = Bezel::kTarget[1] - Bezel::kGun[1], length = std::hypot(ux, uy), nx = -uy / length, ny = ux / length;
    const float head = bz_bezel.shot(t) * 1.25f;
    Mesh ray, burst;
    constexpr int kParts = 28;
    const auto band = [&](float inner, float outer, const SDL_FColor& c, bool moving) {
        const int first = int(ray.points.size());
        for (int i = 0; i <= kParts; ++i) {
            const float s = float(i) / float(kParts), wide = (Bezel::kGunWide + (Bezel::kTargetWide - Bezel::kGunWide) * s) / 2.0f;
            // Sharp in front, a trail behind.
            const float back = head - s, much = !moving ? 1.0f : back < 0.0f ? std::max(0.0f, 1.0f + back / 0.06f) : std::max(0.0f, 1.0f - back / 0.55f);
            SDL_FColor in = c, out = c;
            in.a *= much;
            out.a = 0.0f;
            for (const float side : {-outer, -inner, inner, outer}) {
                const float off = side * wide + (side < 0.0f ? -1.0f : 1.0f) * (std::fabs(side) > inner ? 10.0f * (outer - inner) : 0.0f);
                ray.add(place(Bezel::kGun[0] + ux * s + nx * off, Bezel::kGun[1] + uy * s + ny * off), std::fabs(side) > inner ? out : in);
            }
        }
        for (int i = 0; i < kParts; ++i)
            for (int k = 0; k < 3; ++k) {
                const int a = first + i * 4 + k, b = a + 1, c2 = a + 4, d = c2 + 1;
                ray.corners.insert(ray.corners.end(), {a, b, c2, b, d, c2});
            }
    };
    band(0.80f, 1.0f, {0.10f, 0.24f, 0.22f, 0.62f}, false);
    if (head < 1.6f) {
        band(0.9f, 4.0f, {0.10f, 0.95f, 0.35f, 0.70f}, true);
        band(0.65f, 1.1f, {0.92f, 1.0f, 0.92f, 1.0f}, true);
    }
    if (const float much = bz_bezel.impact(t); much > 0.01f) {
        const SDL_FPoint end = place(Bezel::kTarget[0], Bezel::kTarget[1]);
        burst.spot(end, 230.0f * kx, 230.0f * ky, {0.15f, 1.0f, 0.40f, 0.75f * much}, {0.15f, 1.0f, 0.40f, 0.0f});
        burst.spot(end, 85.0f * kx, 85.0f * ky, {1.0f, 1.0f, 1.0f, much}, {0.8f, 1.0f, 0.85f, 0.0f});
    }
    ray.draw(renderer, SDL_BLENDMODE_BLEND);
    burst.draw(renderer, SDL_BLENDMODE_BLEND);

    // The robots' eyes.
    Mesh eyes;
    for (int i = 0; i < Bezel::kEyes; ++i) {
        const auto e = bz_bezel.eye(i, t);
        const float much = std::max({e.light[0], e.light[1], e.light[2]});
        if (much < 0.01f) continue;
        const SDL_FPoint middle{all.x + e.x * kx, all.y + e.y * ky};
        const auto spot = [&](float rx, float ry, float strength, float white) {
            const auto part = [&](size_t k) { return std::min(1.0f, (e.light[k] + (much - e.light[k]) * white) * strength); };
            eyes.spot(middle, rx * e.size * kx, ry * e.size * ky, {part(0), part(1), part(2), 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f});
        };
        spot(4.2f, 2.4f, 0.40f, 0.0f);
        spot(2.0f, 1.25f, 0.95f, 0.0f);
        spot(1.0f, 0.75f, 0.90f, 0.7f);
    }
    eyes.draw(renderer, SDL_BLENDMODE_ADD);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
