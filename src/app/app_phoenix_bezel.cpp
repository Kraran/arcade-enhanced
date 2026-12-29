#include "app.h"

// Phoenix: the supplied 21:9 bezel comes alive (core/phoenix_bezel.h). Only with
// that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::PhoenixBezel;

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

// Places in pieces.png (tools/living_phoenix.py). The birds' four pictures (as they
// are, lit from the side, from below, from above) are one under the other.
constexpr float kBirdRow = 460.0f, kSmallX = 890.0f, kSmallWide = 490.0f, kSmallHigh = 254.0f, kFireX = 1384.0f, kFireWide = 443.0f, kFireHigh = 230.0f;
constexpr SDL_FRect kLogo{0, 1850, 875, 450}, kHalo{880, 2420, 875, 450}, kLetters{0, 2304, 875, 450}, kCard{1384, 930, 420, 740}, kPaper{1384, 1674, 420, 740}, kWallPart{1850, 930, 56, 250};
constexpr SDL_FPoint kLogoAt{2440, 110}, kCardAt{2680, 710}, kWallAt{1262, 90};

SDL_FColor colour(const Bezel::Rgb& c, float much = 1.0f) { return {c[0] * much, c[1] * much, c[2] * much, 1.0f}; }

} // namespace

void App::release_phoenix_bezel() { ph_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::phoenix_reliefs(const ae::Artwork::Options& o) const {
    if (!phoenix() || o.view != "Phoenix_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, Bezel::kWidth) && near(all.h, Bezel::kHeight) && near(view->screen.x, Bezel::kGameX) && near(view->screen.w, Bezel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_phoenix_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !phoenix_reliefs(o)) {
        if (!phoenix() || !settings.sh_bezel) ph_bezel_show.reset();
        return false;
    }
    if (!ph_bezel_show) ph_bezel_show = std::make_unique<PhoenixBezelShow>(supplied_folder("phoenix_hd", "pieces.png"));
    if (!ph_bezel_show->pictures.ready(renderer)) return false;
    o.dim = Bezel::kDim;
    return true;
}

void App::draw_phoenix_bezel(const SDL_FRect& region) {
    using Show = PhoenixBezelShow;
    const BezelPictures& pictures = ph_bezel_show->pictures;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Bezel::kWidth * at.scale), std::round(Bezel::kHeight * at.scale)};
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * kx, all.y + y * ky}; };
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    SDL_Texture* pieces = pictures.at(Show::Pieces);
    // A part of the pieces' picture, cut in columns coloured one by one.
    const auto piece = [&](Mesh& m, const SDL_FRect& from, const SDL_FPoint& to, int columns, const auto& lit) {
        const auto v = [&](int i, float y) {
            const float along = float(i) / float(columns), x = along * from.w;
            return SDL_Vertex{screen(to.x + x, to.y + y), lit(along), {(from.x + x) / float(pieces->w), (from.y + y) / float(pieces->h)}};
        };
        for (int i = 0; i < columns; ++i) m.quad(v(i, 0.0f), v(i + 1, 0.0f), v(i + 1, from.h), v(i, from.h));
    };
    const auto plain = [](float) { return SDL_FColor{Bezel::kDim, Bezel::kDim, Bezel::kDim, 1.0f}; };

    // The sky, on each side of the recess: its drawn stars go, ours run behind the things.
    const float left = Bezel::kGameX - Bezel::kWall, right = Bezel::kGameX + Bezel::kGameWide + Bezel::kWall;
    Mesh stars;
    const auto box = [&](float x0, float y0, float x1, float y1, const SDL_FColor& top, const SDL_FColor& foot) {
        stars.quad({screen(x0, y0), top, {}}, {screen(x1, y0), top, {}}, {screen(x1, y1), foot, {}}, {screen(x0, y1), foot, {}});
    };
    constexpr SDL_FColor kBlack{0.0f, 0.0f, 0.0f, 1.0f};
    box(0.0f, 0.0f, left, Bezel::kHeight, kBlack, kBlack);
    box(right, 0.0f, Bezel::kWidth, Bezel::kHeight, kBlack, kBlack);
    for (int i = 0; i < Bezel::kStars; ++i) {
        const auto s = ph_bezel.star(i, t);
        if (s.x + s.size > left && s.x < right) continue;
        const SDL_FColor c = colour(s.light), tail{0.0f, 0.0f, 0.0f, 1.0f};
        // Never under a pixel: it would blink as it moves.
        const float wide = std::max(s.size, 1.3f / kx), high = std::max(s.size, 1.3f / ky);
        box(s.x, s.y, s.x + wide, s.y + high, c, c);
        if (s.trail > 1.0f) box(s.x, s.y - s.trail, s.x + wide, s.y, tail, c);
    }
    stars.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
    Mesh things;
    piece(things, kWallPart, kWallAt, 1, plain);
    piece(things, kLogo, kLogoAt, 1, plain);
    piece(things, kCard, kCardAt, 1, plain);
    things.draw(renderer, pieces, SDL_BLENDMODE_BLEND);

    // The game's lights on the reliefs.
    const auto lamps = ph_bezel.lamps(t);
    const auto light = [&](float x, float y) {
        return ae::light_at(lamps, (x - Bezel::kGameX) * float(pic_w()) / Bezel::kGameWide, (y - Bezel::kGameY) * float(pic_h()) / Bezel::kGameHigh);
    };
    if (!lamps.empty()) {
        const BezelShine shine(Bezel::kWidth, Bezel::kHeight, {Bezel::kGameX, Bezel::kGameY, Bezel::kGameWide, Bezel::kGameHigh}, light);
        shine.draw(renderer, all, pictures.at(Show::Side), &ae::BezelLight::side);
        shine.draw(renderer, all, pictures.at(Show::Below), &ae::BezelLight::below);
        shine.draw(renderer, all, pictures.at(Show::Above), &ae::BezelLight::above);
    }

    // The logo's own light, the card's lines.
    Mesh glows;
    piece(glows, kHalo, kLogoAt, 24, [&](float along) { return colour(ph_bezel.halo(along, t)); });
    piece(glows, kLetters, kLogoAt, 48, [&](float along) { return colour(ph_bezel.letters(along, t)); });
    for (int i = 0; i < Bezel::kLines; ++i) {
        const auto c = ph_bezel.row_light(i, t);
        if (std::max({c[0], c[1], c[2]}) < 0.01f) continue;
        const auto& r = Bezel::row(i);
        piece(glows, {kPaper.x + r.x - kCardAt.x, kPaper.y + r.y - kCardAt.y, r.w, r.h}, {r.x, r.y}, 1, [&](float) { return colour(c); });
    }
    glows.draw(renderer, pieces, SDL_BLENDMODE_ADD);

    // The birds, the far ones first. A wing may pass over the recess, not over the game.
    SDL_Rect side = clip;
    side.w = std::min(side.w, int(screen(Bezel::kGameX, 0.0f).x) - side.x);
    if (side.w <= 0) {
        SDL_SetRenderClipRect(renderer, nullptr);
        return;
    }
    SDL_SetRenderClipRect(renderer, &side);
    Mesh sparks;
    for (int bird = Bezel::kBirds - 1; bird >= 0; --bird) {
        const auto pose = ph_bezel.pose(bird, t);
        const bool big = bird == 0;
        const int columns = big ? 48 : 36, rows = big ? 18 : 14, across = columns + 1;
        const size_t count = size_t(across * (rows + 1));
        std::vector<SDL_FPoint> where(count);
        std::vector<ae::BezelLight> lit(count);
        std::array<float, 3> most{};
        for (size_t n = 0; n < count; ++n) {
            const float u = Bezel::kLeft + Bezel::kWide * float(n % size_t(across)) / float(columns), v = Bezel::kTop + Bezel::kHigh * float(n / size_t(across)) / float(rows);
            const auto to = Bezel::place(pose, u, v);
            where[n] = screen(to[0], to[1]);
            auto l = light(to[0], to[1]);
            // Its own fire.
            const float g = 0.6f * pose.gold;
            const Bezel::Rgb warm{g, 0.55f * g, 0.16f * g};
            for (size_t k = 0; k < 3; ++k) {
                l.above[k] += warm[k];
                l.below[k] += warm[k];
            }
            lit[n] = l;
            for (size_t k = 0; k < 3; ++k) most = {std::max(most[0], l.side[k]), std::max(most[1], l.below[k]), std::max(most[2], l.above[k])};
        }
        std::vector<int> corners;
        corners.reserve(size_t(columns * rows * 6));
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < columns; ++i) {
                const int a = j * across + i, c = a + across;
                corners.insert(corners.end(), {a, a + 1, c, a + 1, c + 1, c});
            }
        std::vector<SDL_Vertex> mesh(count);
        const auto draw = [&](const SDL_FRect& from, SDL_BlendMode how, const auto& tint) {
            // Half a pixel in: nothing of the next cell.
            for (size_t n = 0; n < count; ++n) {
                const float u = float(n % size_t(across)) / float(columns), v = float(n / size_t(across)) / float(rows);
                mesh[n] = {where[n], tint(n), {(from.x + 0.5f + u * (from.w - 1.0f)) / float(pieces->w), (from.y + 0.5f + v * (from.h - 1.0f)) / float(pieces->h)}};
            }
            SDL_SetTextureBlendMode(pieces, how);
            SDL_RenderGeometry(renderer, pieces, mesh.data(), int(count), corners.data(), int(corners.size()));
        };
        const auto cell = [&](int row) { return SDL_FRect{big ? 0.0f : kSmallX, kBirdRow * float(row), big ? Bezel::kWide : kSmallWide, big ? Bezel::kHigh : kSmallHigh}; };
        if (pose.solid > 0.01f) {
            draw(cell(0), SDL_BLENDMODE_BLEND, [&](size_t) { return SDL_FColor{Bezel::kDim, Bezel::kDim, Bezel::kDim, pose.solid}; });
            constexpr ae::BezelLight::Rgb ae::BezelLight::*kFrom[] = {&ae::BezelLight::side, &ae::BezelLight::below, &ae::BezelLight::above};
            for (size_t k = 0; k < 3; ++k)
                // A colour goes up to 1: what is over it in a second pass.
                for (float done = 0.0f; done < std::min(most[k] - 0.02f, 2.0f); done += 1.0f)
                    draw(cell(int(k) + 1), SDL_BLENDMODE_ADD, [&](size_t n) {
                        const auto part = [&](size_t i) { return std::clamp((lit[n].*kFrom[k])[i] - done, 0.0f, 1.0f) * pose.solid; };
                        return SDL_FColor{part(0), part(1), part(2), 1.0f};
                    });
        }
        if (pose.fire > 0.01f) {
            const float at_picture = Bezel::flicker(bird, t), next = at_picture - std::floor(at_picture);
            const int first = int(at_picture) % 4;
            for (int k = 0; k < 2; ++k) {
                const float much = pose.fire * (k == 0 ? 1.0f - next : next);
                draw({kFireX, kFireHigh * float((first + k) % 4), kFireWide, kFireHigh}, SDL_BLENDMODE_ADD, [&](size_t) { return SDL_FColor{much, much, much, 1.0f}; });
            }
        }
        // The eyes, and what flies off.
        if (pose.eyes * pose.solid > 0.02f)
            for (const auto& e : Bezel::kEyes) {
                const auto to = Bezel::place(pose, e[0], e[1]);
                const float size = pose.size * (7.0f + 13.0f * pose.eyes);
                sparks.spot(screen(to[0], to[1]), size * kx, size * ky, colour(pose.eye_light, pose.eyes * pose.solid));
            }
        for (int i = 0; i < Bezel::kEmbers; ++i) {
            const auto e = ph_bezel.ember(bird, i, t);
            if (e.light <= 0.02f) continue;
            sparks.spot(screen(e.x, e.y), std::max(1.0f, e.size * 1.7f * kx), std::max(1.0f, e.size * 1.7f * ky), {e.light, e.light * (0.25f + 0.65f * e.heat), e.light * 0.45f * e.heat * e.heat, 1.0f});
        }
    }
    sparks.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
