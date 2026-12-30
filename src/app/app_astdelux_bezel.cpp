#include "app.h"

// Asteroids Deluxe: its bezel comes alive (core/astdelux_bezel.h). Only with that bezel;
// it stays as it is when a file is missing. The painting behind the game never moves.

namespace ae::app {

namespace {

using Bezel = ae::AstdeluxBezel;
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
    // An ellipse, one colour in the middle, another at its edge.
    void disc(const SDL_FPoint& at, float rx, float ry, const SDL_FColor& in, const SDL_FColor& out) {
        constexpr int kSides = 28;
        const int first = int(points.size());
        points.push_back({at, in, {}});
        for (int i = 0; i < kSides; ++i) {
            const float a = 2.0f * kPi * float(i) / float(kSides);
            points.push_back({{at.x + rx * std::cos(a), at.y + ry * std::sin(a)}, out, {}});
            corners.insert(corners.end(), {first, first + 1 + i, first + 1 + (i + 1) % kSides});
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
float most(const Bezel::Rgb& c) { return std::max({c[0], c[1], c[2]}); }
constexpr SDL_FColor kNone{0.0f, 0.0f, 0.0f, 1.0f};

// The table of points: across, then down.
constexpr float kBoxes[8][4] = {{2106, 2448, 2362, 2744}, {2365, 2448, 2609, 2598}, {2365, 2600, 2609, 2744}, {2612, 2448, 2855, 2598}, {2612, 2600, 2855, 2744}, {2859, 2448, 3104, 2744}, {3109, 2448, 3355, 2590}, {3109, 2592, 3355, 2744}};

} // namespace

void App::release_astdelux_bezel() { ad_bezel_show.reset(); }

// Before the bezel is drawn. False: it stays as it is.
bool App::step_astdelux_bezel(ae::Artwork::Options& o) {
    if (!astdelux() || !settings.sh_bezel) {
        ad_bezel_show.reset();
        return false;
    }
    const auto* view = artwork.view(o.view);
    if (o.view != "Upright_Artwork" || !view) return false;
    // The cabinet's own bezel, not another drawing under its name.
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    if (!near(all.w, Bezel::kWidth) || !near(all.h, Bezel::kHeight) || !near(view->screen.x, Bezel::kGameX) || !near(view->screen.y, Bezel::kGameY) || !near(view->screen.w, Bezel::kGameWide)) return false;
    if (!ad_bezel_show) ad_bezel_show = std::make_unique<AstdeluxBezelShow>(supplied_folder("astdelux_hd", "cadre.png"));
    if (!ad_bezel_show->pictures.ready(renderer)) return false;
    o.dim = ad_bezel.dim(display_time());
    o.undimmed = "Backdrop"; // the painting behind the game stays as it is
    return true;
}

namespace {
// Where the whole bezel is, when it is drawn at that place and scale.
SDL_FRect whole(const ae::Artwork::Placing& at) { return {at.origin.x, at.origin.y, Bezel::kWidth * at.scale, Bezel::kHeight * at.scale}; }
SDL_Rect inside(const SDL_FRect& r) { return {int(r.x), int(r.y), int(std::ceil(r.w)), int(std::ceil(r.h))}; }
} // namespace

void App::draw_astdelux_bezel(const SDL_FRect& region, const SDL_FRect& played, const ae::Artwork::Options& o) {
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f || std::find(o.hidden.begin(), o.hidden.end(), "Bezel") != o.hidden.end()) return;
    // The game is smaller than its opening: the pulses leave from where it is.
    ad_bezel.place((played.x - at.origin.x) / at.scale, (played.y - at.origin.y) / at.scale, played.w / at.scale, played.h / at.scale);
    ad_bezel_show->draw_bezel(renderer, whole(at), inside(region), ad_bezel, display_time());
}

void AstdeluxBezelShow::draw_bezel(SDL_Renderer* renderer, const SDL_FRect& all, const SDL_Rect& clip, const ae::AstdeluxBezel& bezel, double t) const {
    const float k = all.w / Bezel::kWidth;
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * k, all.y + y * k}; };
    SDL_SetRenderClipRect(renderer, &clip);
    SDL_Texture* signs = pictures.at(0);
    const float dim = bezel.dim(t);
    Mesh lines, halo, black, icons, fires;
    for (int side = 0; side < 2; ++side) {
        const auto across = [&](float x) { return side ? Bezel::kWidth - x : x; };
        // A band of light of the line's own width, and its glow on the black around.
        const auto stretch = [&](bool upright, float a0, float a1, float b0, float b1, const Bezel::Rgb& c0, const Bezel::Rgb& c1) {
            const auto at = [&](float a, float b) { return upright ? screen(across(a), b) : screen(across(b), a); };
            // Not quite the same on both sides: SDL's software renderer turns a plain
            // rectangle into one that hides what is under it.
            const SDL_FColor in0 = colour(c0), in1 = colour(c1), in2 = colour(c1, 1.0f, 0.998f), glow0 = colour(c0, 0.34f), glow1 = colour(c1, 0.34f);
            lines.quad({at(a0, b0), in0, {}}, {at(a1, b0), in0, {}}, {at(a1, b1), in1, {}}, {at(a0, b1), in2, {}});
            constexpr float kSpread = 60.0f;
            halo.quad({at(a0, b0), glow0, {}}, {at(a0 - kSpread, b0), kNone, {}}, {at(a0 - kSpread, b1), kNone, {}}, {at(a0, b1), glow1, {}});
            halo.quad({at(a1, b0), glow0, {}}, {at(a1 + kSpread, b0), kNone, {}}, {at(a1 + kSpread, b1), kNone, {}}, {at(a1, b1), glow1, {}});
        };
        constexpr float kStep = 54.0f;
        for (float y = 0.0f; y < Bezel::kRailFoot; y += kStep) {
            const float end = std::min(y + kStep, Bezel::kRailFoot);
            const auto c0 = bezel.rail(side, y, t), c1 = bezel.rail(side, end, t);
            if (most(c0) < 0.01f && most(c1) < 0.01f) continue;
            for (const auto& r : Bezel::kRails) stretch(true, r[0], r[1], y, end, c0, c1);
        }
        for (int n = 0; n < 4; ++n)
            for (float x = 0.0f; x < Bezel::kBarEnd; x += Bezel::kBarEnd / 8.0f) {
                const float end = x + Bezel::kBarEnd / 8.0f;
                const auto c0 = bezel.bar(side, n, x, t), c1 = bezel.bar(side, n, end, t);
                if (most(c0) < 0.01f && most(c1) < 0.01f) continue;
                stretch(false, Bezel::kBars[n][0], Bezel::kBars[n][1], x, end, c0, c1);
            }
    }
    halo.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    lines.draw(renderer, nullptr, SDL_BLENDMODE_ADD);

    // The signs, in the colour of what they say.
    const auto lay = [&](Mesh& m, const Bezel::Sign& s, float x, float y, const SDL_FColor& c) {
        const float u0 = float(s.u) / float(signs->w), u1 = float(s.u + s.w) / float(signs->w), v0 = float(s.v) / float(signs->h), v1 = float(s.v + s.h) / float(signs->h);
        m.quad({screen(x, y), c, {u0, v0}}, {screen(x + float(s.w), y), c, {u1, v0}}, {screen(x + float(s.w), y + float(s.h)), c, {u1, v1}}, {screen(x, y + float(s.h)), c, {u0, v1}});
    };
    Mesh glow;
    for (int i = 0; i < Bezel::kSigns; ++i) {
        const auto& s = Bezel::sign(i);
        const auto c = bezel.lit(i, t);
        if (most(c) < 0.01f) continue;
        const float x = float(s.x), y = float(s.y), v = std::min(1.0f, most(c));
        lay(icons, s, x, y, {std::min(1.0f, c[0] / std::max(v, 0.01f)), std::min(1.0f, c[1] / std::max(v, 0.01f)), std::min(1.0f, c[2] / std::max(v, 0.01f)), v});
        const float r = 125.0f * k;
        glow.disc(screen(x + float(s.w) / 2.0f, y + float(s.h) / 2.0f), r, r, colour(c, 0.40f), kNone);
    }
    icons.draw(renderer, signs, SDL_BLENDMODE_BLEND);
    glow.draw(renderer, nullptr, SDL_BLENDMODE_ADD);

    // The table of points: the box of what was just hit.
    Mesh boxes;
    for (int i = 0; i < 8; ++i)
        if (const float v = bezel.points(i, t); v > 0.01f) {
            const auto& b = kBoxes[i];
            const SDL_FPoint middle = screen((b[0] + b[2]) / 2.0f, (b[1] + b[3]) / 2.0f);
            const SDL_FColor in{0.62f * v, 0.20f * v, 0.0f, 1.0f}, out{0.28f * v, 0.08f * v, 0.0f, 1.0f};
            const int first = int(boxes.points.size());
            boxes.points.push_back({middle, in, {}});
            for (const auto& p : {screen(b[0], b[1]), screen(b[2], b[1]), screen(b[2], b[3]), screen(b[0], b[3])}) boxes.points.push_back({p, out, {}});
            for (int n = 0; n < 4; ++n) boxes.corners.insert(boxes.corners.end(), {first, first + 1 + n, first + 1 + (n + 1) % 4});
        }
    boxes.draw(renderer, nullptr, SDL_BLENDMODE_ADD);

    // The rockets: the drawn one leaves its place black, climbs between the rails over
    // the signs, then another comes up from below.
    const auto& rocket = Bezel::sign(Bezel::kSigns);
    for (int side = 0; side < 2; ++side) {
        const auto l = bezel.launch(side, t);
        if (l.up <= 0.0f && l.next <= 0.0f && l.fire <= 0.0f && !l.gone) continue;
        const float x = side ? Bezel::kWidth - float(rocket.x + rocket.w) : float(rocket.x), y = float(rocket.y), w = float(rocket.w);
        constexpr SDL_FColor kBlack{0.0f, 0.0f, 0.0f, 1.0f};
        const auto box = [&](Mesh& m, float x0, float y0, float x1, float y1, const SDL_FColor& c) { m.quad({screen(x0, y0), c, {}}, {screen(x1, y0), c, {}}, {screen(x1, y1), c, {}}, {screen(x0, y1), c, {}}); };
        Mesh hole, body, shade;
        box(hole, x + 6.0f, y, x + w - 6.0f, y + float(rocket.h) - 3.0f, kBlack);
        hole.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
        const float lit = std::min(1.0f, dim + 0.45f * l.fire), at = l.gone ? y + l.next : y - l.up;
        // The one that comes up is seen from its pad on.
        if (l.gone) {
            const SDL_FPoint a = screen(x, y), b = screen(x + w, Bezel::kPadFoot - 4.0f);
            const SDL_Rect pit{int(a.x), int(a.y), int(b.x - a.x) + 1, int(b.y - a.y)};
            SDL_Rect seen;
            if (!SDL_GetRectIntersection(&pit, &clip, &seen)) continue;
            SDL_SetRenderClipRect(renderer, &seen);
        }
        lay(shade, rocket, x, at, kBlack);
        lay(body, rocket, x, at, {lit, lit, lit, 1.0f});
        const SDL_FPoint middle = screen(x + w / 2.0f, 0.0f);
        if (!l.gone && l.up > 200.0f) { // a dark edge, over the signs
            Mesh edge;
            for (const float off : {-7.0f, 7.0f}) lay(edge, rocket, x + off, at, kBlack);
            edge.draw(renderer, signs, SDL_BLENDMODE_BLEND);
        }
        body.draw(renderer, signs, SDL_BLENDMODE_BLEND);
        SDL_SetRenderClipRect(renderer, &clip);
        if (l.fire > 0.01f && !l.gone) {
            const float foot = at + 366.0f, high = 150.0f + 260.0f * std::min(1.0f, l.up / 500.0f), half = 30.0f;
            Mesh jet;
            for (const auto& [share, c] : {std::pair{1.0f, SDL_FColor{1.0f * l.fire, 0.36f * l.fire, 0.04f * l.fire, 1.0f}}, std::pair{0.6f, SDL_FColor{0.8f * l.fire, 0.75f * l.fire, 0.45f * l.fire, 1.0f}}}) {
                const float h = high * share * l.fire, hw = half * share;
                const SDL_FPoint top = screen(x + w / 2.0f, foot), end = screen(x + w / 2.0f, foot + h);
                const SDL_FColor c1{std::min(1.0f, c.r), std::min(1.0f, c.g), std::min(1.0f, c.b), 1.0f};
                for (const float dir : {-1.0f, 1.0f})
                    jet.quad({top, c1, {}}, {end, kNone, {}}, {screen(x + w / 2.0f + dir * hw * 1.2f, foot + 0.35f * h), kNone, {}}, {screen(x + w / 2.0f + dir * hw, foot), kNone, {}});
            }
            jet.disc({middle.x, screen(0.0f, foot + 20.0f).y}, 190.0f * k, 190.0f * k, {0.42f * l.fire, 0.17f * l.fire, 0.04f * l.fire, 1.0f}, kNone);
            jet.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        }
    }
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
