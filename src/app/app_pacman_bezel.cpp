#include "app.h"

// Pac-Man: the supplied 21:9 bezel comes alive (core/pacman_bezel.h). Only with
// that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::PacManBezel;
namespace pieces = ae::pacman_pieces;

// Triangles, gathered then drawn at once.
struct Mesh {
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
    void disc(const SDL_FPoint& at, float rx, float ry, const SDL_FColor& c) {
        constexpr int kSides = 24;
        const int first = int(points.size());
        // A pixel of softness at its edge.
        SDL_FColor none = c;
        none.a = 0.0f;
        points.push_back({at, c, {}});
        for (int i = 0; i < kSides; ++i) {
            const float a = 6.2831853f * float(i) / float(kSides), x = std::cos(a), y = std::sin(a);
            points.push_back({{at.x + (rx - 0.5f) * x, at.y + (ry - 0.5f) * y}, c, {}});
            points.push_back({{at.x + (rx + 0.7f) * x, at.y + (ry + 0.7f) * y}, none, {}});
            const int a0 = first + 1 + 2 * i, b0 = first + 1 + 2 * ((i + 1) % kSides);
            corners.insert(corners.end(), {first, a0, b0, a0, a0 + 1, b0, b0, a0 + 1, b0 + 1});
        }
    }
    void draw(SDL_Renderer* r, SDL_Texture* t) const {
        if (corners.empty()) return;
        if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        else SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(r, t, points.data(), int(points.size()), corners.data(), int(corners.size()));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
};

// The same piece with its eyes shut, or itself.
int shut(int id) {
    switch (id) {
    case pieces::HautGauche: return pieces::HautGaucheFerme;
    case pieces::HautDroite: return pieces::HautDroiteFerme;
    case pieces::BasGauche: return pieces::BasGaucheFerme;
    case pieces::BasDroite: return pieces::BasDroiteFerme;
    case pieces::Boxeur: return pieces::BoxeurFerme;
    case pieces::Coureur: return pieces::CoureurFerme;
    default: return id;
    }
}

} // namespace

void App::release_pacman_bezel() { pm_bezel_show.reset(); }

// Before the bezel is drawn. False: it stays as it is.
bool App::step_pacman_bezel(ae::Artwork::Options& o) {
    if (!pacman() || !settings.sh_bezel) {
        pm_bezel_show.reset();
        return false;
    }
    const auto* view = artwork.view(o.view);
    if (o.view != "Pacman_XBLA_21:9_Wide" || !view) return false;
    // The bezel supplied for it, not another drawing under its name.
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    if (!near(all.w, Bezel::kWidth) || !near(all.h, Bezel::kHeight) || !near(view->screen.x, Bezel::kGameX) || !near(view->screen.y, Bezel::kGameY) || !near(view->screen.w, Bezel::kGameWide)) return false;
    if (!pm_bezel_show) pm_bezel_show = std::make_unique<PacManBezelShow>(supplied_folder("pacman_hd", "fond.png"));
    if (!pm_bezel_show->pictures.ready(renderer)) return false;
    // All of it is drawn again: what is under it is only the black round the game.
    o.dim = 0.0f;
    return true;
}

void App::draw_pacman_bezel(const SDL_FRect& region) {
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Bezel::kWidth * at.scale), std::round(Bezel::kHeight * at.scale)};
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    pm_bezel_show->draw(renderer, all, clip, pm_bezel, display_time());
}

void PacManBezelShow::draw(SDL_Renderer* renderer, const SDL_FRect& all, const SDL_Rect& clip, const ae::PacManBezel& bezel, double t) const {
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight, bright = bezel.light(t);
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * kx, all.y + y * ky}; };
    const SDL_FRect seen{float(clip.x), float(clip.y), float(clip.w), float(clip.h)};
    SDL_Texture *back = pictures.at(Back), *sheet = pictures.at(Pieces);
    SDL_SetRenderClipRect(renderer, &clip);
    // A piece as it stands, on a mesh that bends with it.
    const auto lay = [&](int id) {
        const Bezel::Pose pose = bezel.pose(id, t);
        if (pose.alpha <= 0.0f) return;
        const pieces::Piece &from = pieces::kPieces[pose.shut ? shut(id) : id], &q = pieces::kPieces[id];
        // Small meshes even for a piece at rest: SDL's software renderer loses a large
        // one that crosses the left edge.
        const int across = int(std::ceil(q.w / 9.0f)), down = int(std::ceil(q.h / 9.0f));
        Mesh m;
        m.points.reserve(size_t((across + 1) * (down + 1)));
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        const SDL_FColor c{bright, bright, bright, pose.alpha};
        for (int j = 0; j <= down; ++j)
            for (int i = 0; i <= across; ++i) {
                const float u = float(i) / float(across), v = float(j) / float(down);
                const auto to = pose.at(q.x + u * q.w, q.y + v * q.h);
                const SDL_FPoint on = screen(to[0], to[1]);
                x0 = std::min(x0, on.x), x1 = std::max(x1, on.x), y0 = std::min(y0, on.y), y1 = std::max(y1, on.y);
                m.points.push_back({on, c, {(from.u + u * q.w * pieces::kFine) / pieces::kSheetWide, (from.v + v * q.h * pieces::kFine) / pieces::kSheetHigh}});
                if (i == across || j == down) continue;
                const int a = j * (across + 1) + i, b = a + across + 1;
                m.corners.insert(m.corners.end(), {a, a + 1, b, a + 1, b + 1, b});
            }
        const SDL_FRect box{x0, y0, x1 - x0, y1 - y0};
        if (!SDL_HasRectIntersectionFloat(&box, &seen)) return;
        m.draw(renderer, sheet);
        if (pose.white > 0.01f) { // the ghost, as the game's: white, its face red
            const pieces::Piece& pale = pieces::kPieces[pieces::FantomeBlanc];
            for (SDL_Vertex& p : m.points) {
                p.color.a = pose.white;
                p.tex_coord.x += (pale.u - from.u) / pieces::kSheetWide;
                p.tex_coord.y += (pale.v - from.v) / pieces::kSheetHigh;
            }
            m.draw(renderer, sheet);
        }
    };

    // On the black, behind the ring: what runs and strikes there.
    for (const int id : {pieces::TraitsBoxeur, pieces::TraitsBasGauche, pieces::TraitsHautGauche, pieces::TraitsHaut, pieces::TraitsBasDroite, pieces::TraitsFantome, pieces::TraitsCoureur, pieces::Fantome, pieces::Coureur, pieces::Boxeur}) lay(id);
    // What is left of the ghost.
    if (const auto e = bezel.eyes(t); e.alpha > 0.0f) {
        Mesh m;
        for (const float side : {-9.5f, 9.5f}) {
            m.disc(screen(e.x + side, e.y), 7.5f * kx, 10.0f * ky, {bright, bright, bright, e.alpha});
            m.disc(screen(e.x + side - 3.0f, e.y + 2.0f), 4.0f * kx, 5.0f * ky, {0.10f * bright, 0.12f * bright, 0.85f * bright, e.alpha});
        }
        m.draw(renderer, nullptr);
    }

    // The ring, the frame and the yellow, then the white line in colour.
    SDL_SetTextureBlendMode(back, SDL_BLENDMODE_BLEND);
    SDL_SetTextureColorModFloat(back, bright, bright, bright);
    SDL_RenderTexture(renderer, back, nullptr, &all);
    Mesh line;
    constexpr int kParts = 480;
    for (int i = 0; i <= kParts; ++i) {
        const float turn = float(i) / float(kParts), a = turn * 6.2831853f;
        const auto [inner, outer] = Bezel::ring_edges(turn);
        const auto tint = bezel.ring(turn, t);
        for (const float far : {inner - 0.9f, inner, outer, outer + 0.9f}) {
            line.points.push_back({screen(Bezel::kRingX + far * std::cos(a), Bezel::kRingY + far * std::sin(a)),
                                   {tint.colour[0] * bright, tint.colour[1] * bright, tint.colour[2] * bright, far < inner || far > outer ? 0.0f : tint.much}, {}});
        }
        if (i == kParts) break;
        for (int k = 0; k < 3; ++k) {
            const int p = i * 4 + k;
            line.corners.insert(line.corners.end(), {p, p + 1, p + 4, p + 1, p + 5, p + 4});
        }
    }
    line.draw(renderer, nullptr);

    // In front of it.
    for (int id = pieces::Bulle0; id <= pieces::Bulle9; ++id) lay(id);
    for (const int id : {pieces::Cerises1, pieces::Cerises2, pieces::Cerises5, pieces::HautGauche, pieces::HautDroite, pieces::Cerises0, pieces::Cerises3, pieces::Cerises4, pieces::BasGauche, pieces::BasDroite, pieces::EtoileHaut, pieces::EtoileBas}) lay(id);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
