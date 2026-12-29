#include "app.h"

#include "core/galaga_bezel_pieces.h"

// Galaga: the supplied 21:9 bezel comes alive (core/galaga_bezel.h). Only with
// that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::GalagaBezel;

// Triangles, gathered then drawn at once.
struct Mesh {
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
    void quad(const SDL_Vertex& a, const SDL_Vertex& b, const SDL_Vertex& c, const SDL_Vertex& d) { // around
        const int n = int(points.size());
        points.insert(points.end(), {a, b, c, d});
        corners.insert(corners.end(), {n, n + 1, n + 2, n, n + 2, n + 3});
    }
    // A soft spot, the strongest in its middle.
    void spot(const SDL_FPoint& at, float rx, float ry, const SDL_FColor& c) {
        constexpr int kSides = 10;
        const int middle = int(points.size());
        points.push_back({at, c, {0.0f, 0.0f}});
        for (int i = 0; i < kSides; ++i) {
            const float a = 6.2831853f * float(i) / float(kSides);
            points.push_back({{at.x + rx * std::cos(a), at.y + ry * std::sin(a)}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
            corners.insert(corners.end(), {middle, middle + 1 + i, middle + 1 + (i + 1) % kSides});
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

void App::release_galaga_bezel() { ga_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::galaga_reliefs(const ae::Artwork::Options& o) const {
    if (!galaga() || o.view != "Galaga_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - 2.0f * b) <= 2.0f; };
    return near(all.w, Bezel::kWidth) && near(all.h, Bezel::kHeight) && near(view->screen.x, Bezel::kGameX) && near(view->screen.w, Bezel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_galaga_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !galaga_reliefs(o)) {
        if (!galaga() || !settings.sh_bezel) ga_bezel_show.reset();
        return false;
    }
    if (!ga_bezel_show) ga_bezel_show = std::make_unique<GalagaBezelShow>(supplied_folder("galaga_hd", "pieces.png"));
    if (!ga_bezel_show->pictures.ready(renderer)) return false;
    o.dim = Bezel::kDim;
    return true;
}

void App::draw_galaga_bezel(const SDL_FRect& region) {
    using Show = GalagaBezelShow;
    const BezelPictures& pictures = ga_bezel_show->pictures;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(2.0f * Bezel::kWidth * at.scale), std::round(2.0f * Bezel::kHeight * at.scale)};
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * kx, all.y + y * ky}; };
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    SDL_Texture* pieces = pictures.at(Show::Pieces);
    const auto on = [&](float x, float y) { return SDL_FPoint{x / float(pieces->w), y / float(pieces->h)}; };

    // The blue trails, on black: the drawing without its stars and its creatures.
    {
        constexpr int kColumns = 40, kRows = 17;
        Mesh m;
        for (int j = 0; j <= kRows; ++j)
            for (int i = 0; i <= kColumns; ++i) {
                const float u = float(i) / float(kColumns), v = float(j) / float(kRows);
                m.points.push_back({{all.x + u * all.w, all.y + v * all.h}, colour(ga_bezel.trail(u * Bezel::kWidth, v * Bezel::kHeight, t), Bezel::kDim), {u, v}});
                if (i == kColumns || j == kRows) continue;
                const int a = j * (kColumns + 1) + i, c = a + kColumns + 1;
                m.corners.insert(m.corners.end(), {a, a + 1, c, a + 1, c + 1, c});
            }
        m.draw(renderer, pictures.at(Show::Trails), SDL_BLENDMODE_BLEND);
    }

    // The stars, the small ones behind everything.
    constexpr float kEdge = Bezel::kWall + 4.0f;
    Mesh stars;
    const auto box = [&](float x0, float y0, float x1, float y1, const SDL_FColor& top, const SDL_FColor& foot) {
        stars.quad({screen(x0, y0), top, {}}, {screen(x1, y0), top, {}}, {screen(x1, y1), foot, {}}, {screen(x0, y1), foot, {}});
    };
    constexpr SDL_FColor kNone{0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < Bezel::kStars; ++i) {
        const auto s = ga_bezel.star(i, t);
        // Never under a pixel: it would blink as it moves.
        const float wide = std::max(s.size, 1.3f / kx), high = std::max(s.size, 1.3f / ky);
        const float top = s.y - std::max(0.0f, s.tail), foot = s.y + high + std::max(0.0f, -s.tail);
        if (s.x + wide > Bezel::kOpenLeft - kEdge && s.x < Bezel::kOpenRight + kEdge && foot > Bezel::kOpenTop - kEdge && top < Bezel::kOpenFoot + 56.0f) continue;
        const SDL_FColor c = colour(s.light);
        box(s.x, s.y, s.x + wide, s.y + high, c, c);
        if (s.tail > 1.0f) box(s.x, top, s.x + wide, s.y, kNone, c);
        else if (s.tail < -1.0f) box(s.x, s.y + high, s.x + wide, foot, c, kNone);
    }
    stars.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    const auto cell = [&](Mesh& m, const Bezel::Cell& from, const Bezel::Cell& to, const SDL_FColor& c) {
        m.quad({screen(to.x, to.y), c, on(from.x, from.y)}, {screen(to.x + to.w, to.y), c, on(from.x + from.w, from.y)}, {screen(to.x + to.w, to.y + to.h), c, on(from.x + from.w, from.y + from.h)}, {screen(to.x, to.y + to.h), c, on(from.x, from.y + from.h)});
    };
    Mesh big, moons;
    int n = 0;
    for (const auto& s : ae::galaga_pieces::kBigStars) {
        const float much = ga_bezel.big_star(n++, t), size = s.size * (0.85f + 0.35f * much);
        cell(big, ae::galaga_pieces::kStarCell, {s.x - size, s.y - size, 2.0f * size, 2.0f * size}, {much, much, much, 1.0f});
    }
    big.draw(renderer, pieces, SDL_BLENDMODE_ADD);
    for (const auto& m : ae::galaga_pieces::kMoons) cell(moons, m.cell, m.box, {Bezel::kDim, Bezel::kDim, Bezel::kDim, 1.0f});
    moons.draw(renderer, pieces, SDL_BLENDMODE_BLEND);

    // The game's lights on what stays.
    const auto lamps = ga_bezel.lamps(t);
    const auto light = [&](float x, float y) {
        return ae::light_at(lamps, (x - Bezel::kGameX) * float(pic_w()) / Bezel::kGameWide, (y - Bezel::kGameY) * float(pic_h()) / Bezel::kGameHigh);
    };
    if (!lamps.empty()) {
        const BezelShine shine(Bezel::kWidth, Bezel::kHeight, {Bezel::kGameX, Bezel::kGameY, Bezel::kGameWide, Bezel::kGameHigh}, light);
        shine.draw(renderer, all, pictures.at(Show::Side), &ae::BezelLight::side);
        shine.draw(renderer, all, pictures.at(Show::Below), &ae::BezelLight::below);
        shine.draw(renderer, all, pictures.at(Show::Above), &ae::BezelLight::above);
    }

    // The creatures, each on a mesh that bends. They may pass over the recess, never
    // over the game: they are drawn on its left, on its right and above it.
    constexpr int kAcross = 13, kDown = 11, kPoints = (kAcross + 1) * (kDown + 1);
    struct Held {
        const Bezel::Piece* piece;
        Bezel::Pose pose;
        std::array<SDL_FPoint, size_t(kPoints)> where;
        std::array<ae::BezelLight, size_t(kPoints)> lit;
        std::array<float, 3> most{};
        SDL_FRect box;
    };
    std::vector<Held> held;
    const SDL_FRect seen{float(clip.x), float(clip.y), float(clip.w), float(clip.h)};
    const auto all_pieces = Bezel::pieces();
    held.reserve(all_pieces.size());
    for (size_t i = 0; i < all_pieces.size(); ++i) {
        Held h{&all_pieces[i], ga_bezel.pose(i, t), {}, {}, {}, {}};
        const auto& b = h.piece->box;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (size_t k = 0; k < size_t(kPoints); ++k) {
            const float u = float(k % size_t(kAcross + 1)) / float(kAcross), v = float(k / size_t(kAcross + 1)) / float(kDown);
            const auto to = Bezel::place(*h.piece, h.pose, b.x + u * b.w, b.y + v * b.h);
            const auto p = h.where[k] = screen(to[0], to[1]);
            x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
        }
        h.box = {x0, y0, x1 - x0, y1 - y0};
        if (!SDL_HasRectIntersectionFloat(&h.box, &seen)) continue;
        const float g = 0.9f * h.pose.glow;
        for (size_t k = 0; k < size_t(kPoints); ++k) {
            auto l = light((h.where[k].x - all.x) / kx, (h.where[k].y - all.y) / ky);
            for (auto* c : {&l.side, &l.below, &l.above}) {
                (*c)[0] += g;
                (*c)[1] += 0.85f * g;
                (*c)[2] += 0.60f * g;
            }
            for (size_t c = 0; c < 3; ++c) h.most = {std::max(h.most[0], l.side[c]), std::max(h.most[1], l.below[c]), std::max(h.most[2], l.above[c])};
            h.lit[k] = l;
        }
        held.push_back(h);
    }
    std::vector<int> corners;
    for (int j = 0; j < kDown; ++j)
        for (int i = 0; i < kAcross; ++i) {
            const int a = j * (kAcross + 1) + i, c = a + kAcross + 1;
            corners.insert(corners.end(), {a, a + 1, c, a + 1, c + 1, c});
        }
    std::vector<SDL_Vertex> mesh;
    const auto draw = [&](const Held& h, const Bezel::Cell& from, float dx, float dy, SDL_BlendMode how, const auto& tint) {
        mesh.resize(size_t(kPoints));
        // Half a pixel in: nothing of the next cell.
        for (size_t k = 0; k < size_t(kPoints); ++k) {
            const float u = float(k % size_t(kAcross + 1)) / float(kAcross), v = float(k / size_t(kAcross + 1)) / float(kDown);
            mesh[k] = {{h.where[k].x + dx, h.where[k].y + dy}, tint(k), on(from.x + 0.5f + u * (from.w - 1.0f), from.y + 0.5f + v * (from.h - 1.0f))};
        }
        SDL_SetTextureBlendMode(pieces, how);
        SDL_RenderGeometry(renderer, pieces, mesh.data(), kPoints, corners.data(), int(corners.size()));
    };
    const auto rough = [&](const Bezel::Piece& p, int which) {
        auto c = p.rough;
        c.x += float(which) * (c.w + 2.0f);
        return c;
    };
    const SDL_FPoint first = screen(Bezel::kOpenLeft - 2.0f, Bezel::kOpenTop - 2.0f), last = screen(Bezel::kOpenRight + 2.0f, Bezel::kOpenFoot + 2.0f);
    const int left = std::clamp(int(first.x), clip.x, clip.x + clip.w), right = std::clamp(int(std::ceil(last.x)), left, clip.x + clip.w), top = std::clamp(int(first.y), clip.y, clip.y + clip.h);
    const SDL_Rect parts[] = {{clip.x, clip.y, left - clip.x, clip.h}, {right, clip.y, clip.x + clip.w - right, clip.h}, {left, clip.y, right - left, top - clip.y}};
    for (const SDL_Rect& part : parts) {
        if (part.w <= 0 || part.h <= 0) continue;
        SDL_SetRenderClipRect(renderer, &part);
        const SDL_FRect inside{float(part.x), float(part.y), float(part.w), float(part.h)};
        Mesh eyes;
        // Their shadows first, on the trails; the nearer the eye, the further.
        for (const Held& h : held) {
            const float far = 1.0f + 5.0f * std::max(0.0f, h.pose.size - 1.0f), dx = 10.0f * far * kx, dy = 22.0f * far * ky;
            const SDL_FRect shade{h.box.x + dx, h.box.y + dy, h.box.w, h.box.h};
            if (SDL_HasRectIntersectionFloat(&shade, &inside)) draw(h, rough(*h.piece, 3), dx, dy, SDL_BLENDMODE_BLEND, [](size_t) { return SDL_FColor{0.0f, 0.0f, 0.0f, 0.8f}; });
        }
        for (const Held& h : held) {
            if (!SDL_HasRectIntersectionFloat(&h.box, &inside)) continue;
            draw(h, h.piece->cell, 0.0f, 0.0f, SDL_BLENDMODE_BLEND, [](size_t) { return SDL_FColor{Bezel::kDim, Bezel::kDim, Bezel::kDim, 1.0f}; });
            constexpr ae::BezelLight::Rgb ae::BezelLight::*kFrom[] = {&ae::BezelLight::side, &ae::BezelLight::below, &ae::BezelLight::above};
            for (size_t k = 0; k < 3; ++k)
                if (h.most[k] > 0.03f)
                    draw(h, rough(*h.piece, int(k)), 0.0f, 0.0f, SDL_BLENDMODE_ADD, [&](size_t i) {
                        const auto& c = h.lit[i].*kFrom[k];
                        return SDL_FColor{std::min(c[0], 1.0f), std::min(c[1], 1.0f), std::min(c[2], 1.0f), 1.0f};
                    });
            for (const auto& e : h.piece->eyes)
                if (e[0] > 0.0f) {
                    const auto to = Bezel::place(*h.piece, h.pose, e[0], e[1]);
                    const float size = h.piece->box.w * h.pose.size * (0.05f + 0.09f * h.pose.eyes), much = h.pose.eyes;
                    eyes.spot(screen(to[0], to[1]), size * kx, size * ky, {much, 0.10f * much, 0.05f * much, 1.0f});
                }
        }
        eyes.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    }
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
