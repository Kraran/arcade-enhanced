#include "app.h"

// Asteroids Deluxe: its bezel and the painting behind the game come alive
// (core/astdelux_bezel.h). Only with that bezel; all stays as it is when a file is
// missing.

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
    // A band around an ellipse, turned, that fades on both sides.
    template <class Place>
    void ring(const Place& place, float x, float y, float rx, float ry, float turn, float in, float out, const SDL_FColor& c) {
        constexpr int kSides = 72;
        constexpr SDL_FColor none{0.0f, 0.0f, 0.0f, 1.0f};
        const int first = int(points.size());
        const float cs = std::cos(turn), sn = std::sin(turn);
        for (int i = 0; i < kSides; ++i) {
            const float a = 2.0f * kPi * float(i) / float(kSides), ux = std::cos(a), uy = std::sin(a);
            for (const float off : {-in, 0.0f, out}) {
                const float ex = (rx + off) * ux, ey = (ry + off) * uy;
                points.push_back({place(x + ex * cs - ey * sn, y + ex * sn + ey * cs), off == 0.0f ? c : none, {}});
            }
            const int n = first + 3 * i, m = first + 3 * ((i + 1) % kSides);
            for (int k = 0; k < 2; ++k) corners.insert(corners.end(), {n + k, n + k + 1, m + k + 1, n + k, m + k + 1, m + k});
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

// The painted fighter: its two engines, the way their fire goes, its guns, its middle.
constexpr float kEngines[2][2] = {{226.0f, 302.0f}, {389.0f, 465.0f}}, kFireX = -0.975f, kFireY = 0.222f;
constexpr float kGuns[2][2] = {{684.0f, 397.0f}, {654.0f, 511.0f}}, kBlast[2] = {896.0f, 394.0f};
// The two other ships' engines: where, half their height.
constexpr float kTails[2][3] = {{957.0f, 775.0f, 14.0f}, {1040.0f, 737.0f, 24.0f}};
// The table of points: across, then down.
constexpr float kBoxes[8][4] = {{2106, 2448, 2362, 2744}, {2365, 2448, 2609, 2598}, {2365, 2600, 2609, 2744}, {2612, 2448, 2855, 2598}, {2612, 2600, 2855, 2744}, {2859, 2448, 3104, 2744}, {3109, 2448, 3355, 2590}, {3109, 2592, 3355, 2744}};

} // namespace

AstdeluxBezelShow::~AstdeluxBezelShow() {
    if (scene_) SDL_DestroyTexture(scene_);
}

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
    if (!ad_bezel_show) ad_bezel_show = std::make_unique<AstdeluxBezelShow>(supplied_folder("astdelux_hd", "peinture.png"));
    if (!ad_bezel_show->pictures.ready(renderer)) return false;
    // The painting is ours, unless the player does without it.
    ad_painting = std::find(o.hidden.begin(), o.hidden.end(), "Backdrop") == o.hidden.end();
    if (ad_painting) o.hidden.push_back("Backdrop");
    if (std::find(o.hidden.begin(), o.hidden.end(), "Bezel") == o.hidden.end()) o.dim = ad_bezel.dim(display_time());
    return true;
}

namespace {
// Where the whole bezel is, when it is drawn at that place and scale.
SDL_FRect whole(const ae::Artwork::Placing& at) { return {at.origin.x, at.origin.y, Bezel::kWidth * at.scale, Bezel::kHeight * at.scale}; }
SDL_Rect inside(const SDL_FRect& r) { return {int(r.x), int(r.y), int(std::ceil(r.w)), int(std::ceil(r.h))}; }
} // namespace

// Called with the game just drawn: the colour overlay, the bezel come over it.
void App::draw_astdelux_painting(const SDL_FRect& region, const SDL_FRect& played, const ae::Artwork::Options& o) {
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    ad_bezel.place((played.x - at.origin.x) / at.scale, (played.y - at.origin.y) / at.scale, played.w / at.scale, played.h / at.scale);
    if (!ad_painting) return;
    // The overlay is laid over it too, where the game is: that much more of each colour.
    const auto tint = artwork.screen_tint(o);
    std::array<float, 3> light{};
    for (size_t k = 0; k < 3; ++k) light[k] = std::min(1.0f, Bezel::kPaint / std::max(0.05f, tint[k]));
    ad_bezel_show->draw_painting(renderer, whole(at), played, inside(region), light, ad_bezel, display_time());
}

void App::draw_astdelux_bezel(const SDL_FRect& region, const ae::Artwork::Options& o) {
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f || std::find(o.hidden.begin(), o.hidden.end(), "Bezel") != o.hidden.end()) return;
    ad_bezel_show->draw_bezel(renderer, whole(at), inside(region), ad_bezel, display_time());
}

void AstdeluxBezelShow::draw_painting(SDL_Renderer* renderer, const SDL_FRect& all, const SDL_FRect& game, const SDL_Rect& clip, const std::array<float, 3>& light, const ae::AstdeluxBezel& bezel, double t) {
    const float k = all.w / Bezel::kWidth;
    const SDL_FRect whole{all.x + Bezel::kPaintX * k, all.y + Bezel::kPaintY * k, Bezel::kPaintWide * k, Bezel::kPaintHigh * k};
    // Only what is seen of it, put together apart: its pieces hide one another, not the game.
    const SDL_Rect wanted{int(std::floor(whole.x)), int(std::floor(whole.y)), int(std::ceil(whole.w)) + 1, int(std::ceil(whole.h)) + 1};
    SDL_Rect seen;
    if (!SDL_GetRectIntersection(&wanted, &clip, &seen) || seen.w < 8 || seen.h < 8) return;
    if (scene_ && (scene_->w != seen.w || scene_->h != seen.h)) {
        SDL_DestroyTexture(scene_);
        scene_ = nullptr;
    }
    if (!scene_) scene_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, seen.w, seen.h);
    if (!scene_) return;

    const float kx = whole.w / Bezel::kPaintColumns, ky = whole.h / Bezel::kPaintRows, left = whole.x - float(seen.x), top = whole.y - float(seen.y);
    const auto screen = [&](float x, float y) { return SDL_FPoint{left + x * kx, top + y * ky}; };
    SDL_Texture *sky = pictures.at(Sky), *paint = pictures.at(Painting);
    const auto lamps = bezel.lamps(t);

    SDL_Texture* before = SDL_GetRenderTarget(renderer);
    if (!SDL_SetRenderTarget(renderer, scene_)) return;
    SDL_SetRenderClipRect(renderer, nullptr);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // The sky, the stars.
    const auto far = bezel.drift(0.0f, t);
    const SDL_FPoint corner = screen(far[0], far[1]);
    const SDL_FRect at{corner.x, corner.y, whole.w, whole.h};
    SDL_SetTextureBlendMode(sky, SDL_BLENDMODE_NONE);
    SDL_RenderTexture(renderer, sky, nullptr, &at);
    Mesh stars, beams;
    const auto lights = Bezel::stars();
    for (size_t i = 0; i < lights.size(); ++i) {
        const auto& s = lights[i];
        const float v = bezel.twinkle(i, t), r = std::max(s.half * 1.5f, 1.2f / kx);
        const SDL_FPoint p = screen(s.x + far[0], s.y + far[1]);
        stars.disc(p, r * kx, r * ky, colour(s.light, std::min(1.0f, 1.25f * v)), kNone);
        if (v > 0.9f && s.half > 2.0f) stars.disc(p, 3.2f * r * kx, 3.2f * r * ky, colour(s.light, 0.9f * (v - 0.9f)), kNone);
    }
    stars.draw(renderer, nullptr, SDL_BLENDMODE_ADD);

    // The fighter's shots, behind the rocks on their way.
    const auto pieces = Bezel::pieces();
    size_t ship = 0, blast = 0;
    std::array<size_t, 2> raiders{};
    for (size_t i = 0, n = 0; i < pieces.size(); ++i) {
        if (pieces[i].kind == Bezel::Ship) ship = i;
        if (pieces[i].kind == Bezel::Blast) blast = i;
        if (pieces[i].kind == Bezel::Raider && n < raiders.size()) raiders[n++] = i;
    }
    // A place of a piece, where it has gone.
    const auto moved = [&](size_t i, float x, float y) {
        const auto& p = pieces[i];
        const auto pose = bezel.pose(i, t);
        const float mx = float(p.x) + float(p.w) / 2.0f, my = float(p.y) + float(p.h) / 2.0f, cs = std::cos(pose.turn) * pose.size, sn = std::sin(pose.turn) * pose.size;
        return std::array{mx + pose.dx + (x - mx) * cs - (y - my) * sn, my + pose.dy + (x - mx) * sn + (y - my) * cs};
    };
    for (const auto& b : bezel.bolts(t)) {
        const auto from = moved(ship, kGuns[b.gun][0], kGuns[b.gun][1]), to = moved(blast, kBlast[0], kBlast[1]);
        const float dx = to[0] - from[0], dy = to[1] - from[1], size = std::hypot(dx, dy), ux = dx / size, uy = dy / size, head = b.along, tail = std::max(0.0f, b.along - 0.30f);
        for (const auto& [wide, c] : {std::pair{9.0f, SDL_FColor{0.05f, 0.30f, 0.40f, 1.0f}}, std::pair{2.6f, SDL_FColor{0.65f, 1.0f, 1.0f, 1.0f}}}) {
            const float x0 = from[0] + dx * tail, y0 = from[1] + dy * tail, x1 = from[0] + dx * head, y1 = from[1] + dy * head;
            for (const float side : {-1.0f, 1.0f})
                beams.quad({screen(x0, y0), kNone, {}}, {screen(x1, y1), c, {}}, {screen(x1 - side * uy * wide, y1 + side * ux * wide), kNone, {}}, {screen(x0 - side * uy * wide, y0 + side * ux * wide), kNone, {}});
        }
    }
    beams.draw(renderer, nullptr, SDL_BLENDMODE_ADD);

    // A ship's engine: its fire, from where it is painted.
    const auto fire = [&](Mesh& m, size_t piece, const float (&at)[2], float ux, float uy, float half, float length, const Bezel::Rgb& outer, const Bezel::Rgb& inner, float much) {
        for (const auto& [share, c] : {std::pair{1.0f, colour(outer, much)}, std::pair{0.55f, colour(inner, 0.8f * much)}}) {
            const float h = half * share, l = length * (0.4f + 0.6f * share);
            constexpr int kSteps = 6;
            std::array<std::array<float, 2>, 3> last{};
            for (int i = 0; i <= kSteps; ++i) {
                const float u = float(i) / float(kSteps), wide = h * (1.0f - 0.72f * u) * (1.0f + 0.35f * std::sin(kPi * std::min(1.0f, 2.2f * u)));
                const float x = at[0] + ux * l * u, y = at[1] + uy * l * u;
                const std::array now{moved(piece, x - uy * wide, y + ux * wide), moved(piece, x, y), moved(piece, x + uy * wide, y - ux * wide)};
                if (i > 0) {
                    const float a = 1.0f - float(i - 1) / float(kSteps), b = 1.0f - u;
                    const SDL_FColor ca{c.r * a, c.g * a, c.b * a, 1.0f}, cb{c.r * b, c.g * b, c.b * b, 1.0f};
                    m.quad({screen(last[1][0], last[1][1]), ca, {}}, {screen(now[1][0], now[1][1]), cb, {}}, {screen(now[0][0], now[0][1]), kNone, {}}, {screen(last[0][0], last[0][1]), kNone, {}});
                    m.quad({screen(last[1][0], last[1][1]), ca, {}}, {screen(now[1][0], now[1][1]), cb, {}}, {screen(now[2][0], now[2][1]), kNone, {}}, {screen(last[2][0], last[2][1]), kNone, {}});
                }
                last = now;
            }
        }
        const auto p = moved(piece, at[0], at[1]);
        const SDL_FPoint c = screen(p[0], p[1]);
        m.disc(c, 2.0f * half * kx, 2.0f * half * ky, colour(outer, 0.7f * much), kNone);
        m.disc(c, 0.9f * half * kx, 0.9f * half * ky, colour(inner, much), kNone);
    };

    // The pieces, back to front, each with what the game's lights add to it.
    size_t raider = 0;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const auto& p = pieces[i];
        const auto pose = bezel.pose(i, t);
        const float mx = float(p.x) + float(p.w) / 2.0f, my = float(p.y) + float(p.h) / 2.0f, cs = std::cos(pose.turn) * pose.size, sn = std::sin(pose.turn) * pose.size;
        const int across = std::clamp(p.w / 45, 1, 7), down = std::clamp(p.h / 45, 1, 6);
        if (p.kind == Bezel::Raider && raider < raiders.size()) { // their fire comes out behind them
            const float chase = bezel.chase(t), flick = bezel.flicker(int(raider), t);
            const auto& tail = kTails[raider];
            Mesh jet;
            if (chase > 0.02f) fire(jet, i, {tail[0], tail[1]}, -0.77f, -0.63f, tail[2], 3.6f * tail[2] * flick, {1.0f, 0.26f, 0.06f}, {1.0f, 0.75f, 0.45f}, chase);
            jet.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
            ++raider;
        }
        Mesh body, more;
        float added = 0.0f;
        for (int b = 0; b <= down; ++b)
            for (int a = 0; a <= across; ++a) {
                const float fx = float(p.w) * float(a) / float(across), fy = float(p.h) * float(b) / float(down), rx = float(p.x) + fx - mx, ry = float(p.y) + fy - my;
                const float x = mx + pose.dx + rx * cs - ry * sn, y = my + pose.dy + rx * sn + ry * cs;
                const SDL_FPoint where = screen(x, y), on{(float(p.u) + fx) / float(paint->w), (float(p.v) + fy) / float(paint->h)};
                Bezel::Rgb extra = lamps.empty() || p.kind == Bezel::Blast ? Bezel::Rgb{} : bezel.flash(lamps, x, y);
                for (float& v : extra) v = std::min(1.0f, v + std::max(0.0f, pose.light - 1.0f)); // brighter than painted
                added = std::max(added, most(extra));
                const float own = std::min(1.0f, pose.light);
                body.points.push_back({where, {own, own, own, 1.0f}, on});
                more.points.push_back({where, colour(extra), on});
            }
        for (int b = 0; b < down; ++b)
            for (int a = 0; a < across; ++a) {
                const int n = b * (across + 1) + a, m = n + across + 1;
                body.corners.insert(body.corners.end(), {n, n + 1, m, n + 1, m + 1, m});
            }
        body.draw(renderer, paint, SDL_BLENDMODE_BLEND);
        if (added > 0.02f) {
            more.corners = body.corners;
            more.draw(renderer, paint, SDL_BLENDMODE_ADD);
        }
        if (p.kind == Bezel::Blast) { // its glow, on what is behind it
            Mesh glow;
            const float r = 170.0f * pose.size * pose.size, much = 0.22f * pose.light;
            glow.disc(screen(mx + pose.dx, my + pose.dy), r * kx, r * ky, {much, 0.52f * much, 0.16f * much, 1.0f}, kNone);
            glow.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
        }
    }

    // The rings of the explosion, the fighter's fire and its halo.
    Mesh over;
    for (const auto& r : bezel.rings(t)) over.ring(screen, kBlast[0] + far[0], kBlast[1] + far[1], r.radius, r.radius, 0.0f, 0.30f * r.radius, 5.0f, colour(r.light, 0.55f * r.much));
    if (const float burn = bezel.burn(t); burn > 0.01f)
        for (int n = 0; n < 2; ++n) {
            const float flick = bezel.flicker(n, t);
            fire(over, ship, kEngines[n], kFireX, kFireY, 27.0f, (45.0f + 125.0f * burn) * flick, {0.42f, 1.0f, 0.20f}, {0.95f, 1.0f, 0.75f}, std::min(1.0f, burn * flick));
        }
    if (const float halo = bezel.halo(t); halo > 0.01f) {
        const auto middle = moved(ship, 436.0f, 408.0f);
        const float turn = 0.42f + bezel.pose(ship, t).turn, grow = 0.90f + 0.10f * halo;
        over.ring(screen, middle[0], middle[1], 300.0f * grow, 178.0f * grow, turn, 95.0f, 16.0f, {0.08f * halo, 0.40f * halo, 0.56f * halo, 1.0f});
        over.ring(screen, middle[0], middle[1], 300.0f * grow, 178.0f * grow, turn, 5.0f, 5.0f, {0.35f * halo, 0.70f * halo, 0.80f * halo, 1.0f});
    }
    over.draw(renderer, nullptr, SDL_BLENDMODE_ADD);

    SDL_SetRenderTarget(renderer, before);
    SDL_SetTextureBlendMode(scene_, SDL_BLENDMODE_ADD);
    const SDL_FRect to{float(seen.x), float(seen.y), float(seen.w), float(seen.h)};
    // Over the game, where the overlay comes, then around it.
    const int x0 = int(game.x), y0 = int(game.y), x1 = int(game.x + game.w), y1 = int(game.y + game.h), right = clip.x + clip.w, foot = clip.y + clip.h;
    const auto lay = [&](int xa, int ya, int xb, int yb, const std::array<float, 3>& c) {
        const SDL_Rect part{xa, ya, xb - xa, yb - ya};
        SDL_Rect in;
        if (part.w <= 0 || part.h <= 0 || !SDL_GetRectIntersection(&part, &clip, &in)) return;
        SDL_SetRenderClipRect(renderer, &in);
        SDL_SetTextureColorModFloat(scene_, c[0], c[1], c[2]);
        SDL_RenderTexture(renderer, scene_, nullptr, &to);
    };
    constexpr std::array<float, 3> kPlain{Bezel::kPaint, Bezel::kPaint, Bezel::kPaint};
    lay(x0, y0, x1, y1, light);
    lay(clip.x, clip.y, right, y0, kPlain);
    lay(clip.x, y1, right, foot, kPlain);
    lay(clip.x, y0, x0, y1, kPlain);
    lay(x1, y0, right, y1, kPlain);
    SDL_SetRenderClipRect(renderer, &clip);
}

void AstdeluxBezelShow::draw_bezel(SDL_Renderer* renderer, const SDL_FRect& all, const SDL_Rect& clip, const ae::AstdeluxBezel& bezel, double t) const {
    const float k = all.w / Bezel::kWidth;
    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * k, all.y + y * k}; };
    SDL_SetRenderClipRect(renderer, &clip);
    SDL_Texture* signs = pictures.at(Signs);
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
