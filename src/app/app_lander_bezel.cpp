#include "app.h"

#include "core/llander_panel_places.h"

// Lunar Lander: the supplied 21:9 bezel is an instrument panel that works
// (core/llander_panel.h). Only with that bezel; it stays as it is when a file is
// missing.

namespace ae::app {

namespace {

using Panel = ae::LanderPanel;
namespace places = ae::llander_places;

// Textured triangles, gathered then drawn at once.
struct Mesh {
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
    void quad(const SDL_Vertex& a, const SDL_Vertex& b, const SDL_Vertex& c, const SDL_Vertex& d) { // around
        const int n = int(points.size());
        points.insert(points.end(), {a, b, c, d});
        corners.insert(corners.end(), {n, n + 1, n + 2, n, n + 2, n + 3});
    }
    void draw(SDL_Renderer* r, SDL_Texture* t, SDL_BlendMode how) const {
        if (corners.empty()) return;
        if (t) SDL_SetTextureBlendMode(t, how);
        else SDL_SetRenderDrawBlendMode(r, how);
        SDL_RenderGeometry(r, t, points.data(), int(points.size()), corners.data(), int(corners.size()));
        if (!t) SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
};

// Draws in the bezel's units.
struct Pen {
    SDL_FRect all;
    float kx, ky;
    SDL_FPoint at(float x, float y) const { return {all.x + x * kx, all.y + y * ky}; }

    // A rectangle whose edges are soft by a pixel of the screen: a thin line glides
    // without a jump. Nothing out of `y0`..`y1`.
    void bar(Mesh& m, float x, float y, float w, float h, SDL_FColor c, float y0 = -1e9f, float y1 = 1e9f) const {
        const float top = std::max(y, y0), foot = std::min(y + h, y1);
        if (foot <= top || w <= 0.0f) return;
        const SDL_FPoint a = at(x, top), b = at(x + w, foot);
        const auto steps = [](float from, float to, float (&p)[4], float& much) {
            const float half = std::min(0.5f, (to - from) / 2.0f);
            much = std::min(1.0f, to - from);
            p[0] = from - 0.5f, p[1] = from + half, p[2] = to - half, p[3] = to + 0.5f;
        };
        float xs[4], ys[4], mx = 1.0f, my = 1.0f;
        steps(a.x, b.x, xs, mx);
        steps(a.y, b.y, ys, my);
        const float strong = c.a * mx * my;
        const auto v = [&](int i, int j) {
            SDL_FColor k = c;
            k.a = i == 0 || i == 3 || j == 0 || j == 3 ? 0.0f : strong;
            return SDL_Vertex{{xs[i], ys[j]}, k, {0.0f, 0.0f}};
        };
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) m.quad(v(i, j), v(i + 1, j), v(i + 1, j + 1), v(i, j + 1));
    }

    // A part of a picture, at a place of the bezel. Cut above y0 and below y1.
    void piece(Mesh& m, SDL_Texture* t, const SDL_FRect& from, const SDL_FRect& to, SDL_FColor c, float y0 = -1e9f, float y1 = 1e9f) const {
        const float top = std::max(to.y, y0), foot = std::min(to.y + to.h, y1);
        if (foot <= top) return;
        const auto v = [&](float x, float y) {
            return SDL_Vertex{at(x, y), c, {(from.x + (x - to.x) / to.w * from.w) / float(t->w), (from.y + (y - to.y) / to.h * from.h) / float(t->h)}};
        };
        m.quad(v(to.x, top), v(to.x + to.w, top), v(to.x + to.w, foot), v(to.x, foot));
    }
};

// Places in pieces.png (tools/lem_bezel/decal.py): the lit figures, 64 high in cells
// of 78 x 104; the printed ones, 48 high in cells of 40 x 56; the needles; the rest.
constexpr SDL_FRect kWorking{4, 184, 112, 72}, kCaptions{130, 180, 300, 400}, kNeedleLeft{426, 114, 28, 24}, kNeedleRight{476, 114, 28, 24}, kNeedleBig{526, 115, 34, 30};
constexpr SDL_FRect kWires[2] = {{440, 180, 320, 320}, {60, 640, 320, 320}}, kLines{484, 600, 466, 690};
constexpr float kLinesX = 594.0f, kLinesY = 70.0f;

using Polygon = std::vector<std::array<float, 2>>;
// What of a convex shape is on the side of a line where a x + b >= 0 along `axis`.
Polygon cut(const Polygon& p, size_t axis, float sign, float limit) {
    Polygon out;
    const auto in = [&](const std::array<float, 2>& q) { return sign * (q[axis] - limit); };
    for (size_t i = 0; i < p.size(); ++i) {
        const auto& a = p[i];
        const auto& b = p[(i + 1) % p.size()];
        const float da = in(a), db = in(b);
        if (da >= 0.0f) out.push_back(a);
        if ((da >= 0.0f) != (db >= 0.0f)) {
            const float u = da / (da - db);
            out.push_back({a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u});
        }
    }
    return out;
}

} // namespace

void App::release_lander_bezel() { ll_bezel_show.reset(); }

// The bezel supplied for it is there, not another drawing under its name.
bool App::lander_reliefs(const ae::Artwork::Options& o) const {
    if (!llander() || o.view != "Lunar_Module_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, Panel::kWidth) && near(all.h, Panel::kHeight) && near(view->screen.x, Panel::kGameX) && near(view->screen.w, Panel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_lander_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !lander_reliefs(o)) {
        if (!llander() || !settings.sh_bezel) ll_bezel_show.reset();
        return false;
    }
    if (!ll_bezel_show) ll_bezel_show = std::make_unique<LanderBezelShow>(supplied_folder("llander_hd", "tableau-nu.png"));
    if (!ll_bezel_show->pictures.ready(renderer)) return false;
    const double t = display_time();
    o.dim = Panel::kDim * (0.42f + 0.58f * ll_panel.power(t));
    const auto shake = ll_panel.shake(t);
    o.shift = {shake.x, shake.y};
    return true;
}

void App::draw_lander_bezel(const SDL_FRect& region, const ae::Artwork::Options& o) {
    using Show = LanderBezelShow;
    const BezelPictures& pictures = ll_bezel_show->pictures;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    // Placed as the bezel's picture is, to the pixel.
    Pen pen;
    pen.all = {std::round(at.origin.x + o.shift.x * at.scale), std::round(at.origin.y + o.shift.y * at.scale), std::round(Panel::kWidth * at.scale), std::round(Panel::kHeight * at.scale)};
    pen.kx = pen.all.w / Panel::kWidth;
    pen.ky = pen.all.h / Panel::kHeight;
    const float dim = o.dim, power = ll_panel.power(t);
    const auto grey = [&](float r, float g, float b, float a = 1.0f) { return SDL_FColor{r * dim, g * dim, b * dim, a}; };

    // The panel without its needles, its figures and the balls' drawing.
    SDL_Texture* bare = pictures.at(Show::Bare);
    Mesh panel;
    for (const auto& p : places::kParts) pen.piece(panel, bare, {p.u, p.v, p.w, p.h}, {p.x, p.y, p.w, p.h}, grey(1.0f, 1.0f, 1.0f));
    panel.draw(renderer, bare, SDL_BLENDMODE_BLEND);

    // The Moon through the window: it turns with the lander about the window's
    // middle. Its picture goes round, 1.25 units a pixel.
    SDL_Texture* moon = pictures.at(Show::Moon);
    {
        const auto view = ll_panel.outside(t);
        const float lean = ll_panel.lean(t), c = std::cos(lean), s = std::sin(lean), size = 1.25f * view.near;
        const float wide = float(moon->w), high = float(moon->h);
        const float middle_x = view.along / 1.25f, middle_y = high / 2.0f;
        Polygon shape; // the window, in the picture
        for (const auto& p : places::kWindow) {
            // A little inside the shadow drawn over its edge.
            const float dx = (p[0] - places::kWindowMiddle[0]) * 0.99f, dy = (p[1] - places::kWindowMiddle[1]) * 0.99f;
            shape.push_back({middle_x + (dx * c + dy * s) / size, middle_y + (-dx * s + dy * c) / size});
        }
        shape = cut(cut(shape, 1, 1.0f, 1.0f), 1, -1.0f, high - 1.0f);
        float left = 1e9f, right = -1e9f;
        for (const auto& p : shape) left = std::min(left, p[0]), right = std::max(right, p[0]);
        Mesh land;
        const float light = 0.62f + 0.38f * power;
        for (float tile = std::floor(left / wide); tile * wide < right; tile += 1.0f) {
            const Polygon part = cut(cut(shape, 0, 1.0f, tile * wide), 0, -1.0f, (tile + 1.0f) * wide);
            const int first = int(land.points.size());
            for (const auto& p : part) {
                const float dx = (p[0] - middle_x) * size, dy = (p[1] - middle_y) * size;
                land.points.push_back({pen.at(places::kWindowMiddle[0] + dx * c - dy * s, places::kWindowMiddle[1] + dx * s + dy * c), {light, light, light, 1.0f},
                                       {std::clamp((p[0] - tile * wide) / wide, 0.5f / wide, 1.0f - 0.5f / wide), p[1] / high}});
            }
            for (int i = 2; i < int(part.size()); ++i) land.corners.insert(land.corners.end(), {first, first + i - 1, first + i});
        }
        land.draw(renderer, moon, SDL_BLENDMODE_ADD);
        // The dust the engine raises, then the shadow of the frame.
        Mesh over;
        const int sides = int(std::size(places::kWindow));
        const auto rim = [&](int i, float in, float a) {
            const auto& p = places::kWindow[size_t(i % sides)];
            const float x = p[0] + (places::kWindowMiddle[0] - p[0]) * in, y = p[1] + (places::kWindowMiddle[1] - p[1]) * in;
            return SDL_Vertex{pen.at(x, y), {0.0f, 0.0f, 0.0f, a}, {0.0f, 0.0f}};
        };
        for (int i = 0; i < sides; ++i) {
            if (view.dust > 0.01f) {
                SDL_Vertex a = rim(i, 0.0f, 0.0f), b = rim(i + 1, 0.0f, 0.0f), m = rim(0, 1.0f, 0.0f);
                a.color = b.color = {0.52f * light, 0.49f * light, 0.44f * light, 0.75f * view.dust};
                m.color = {0.62f * light, 0.59f * light, 0.53f * light, 0.40f * view.dust};
                over.quad(a, b, m, m);
            }
            over.quad(rim(i, 0.0f, 0.90f), rim(i + 1, 0.0f, 0.90f), rim(i + 1, 0.045f, 0.35f), rim(i, 0.045f, 0.35f));
            over.quad(rim(i, 0.045f, 0.35f), rim(i + 1, 0.045f, 0.35f), rim(i + 1, 0.13f, 0.0f), rim(i, 0.13f, 0.0f));
        }
        over.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
    }

    // The game's lights on the reliefs, and the alarm's red on the whole panel.
    const auto lamps = ll_panel.lamps(t);
    if (const float red = 0.55f * ll_panel.alarm(t); !lamps.empty() || red > 0.01f) {
        const BezelShine shine(Panel::kWidth, Panel::kHeight, {Panel::kGameX, Panel::kGameY, Panel::kGameWide, Panel::kGameHigh}, [&](float x, float y) {
            auto l = ae::light_at(lamps, (x - Panel::kGameX) * float(pic_w()) / Panel::kGameWide, (y - Panel::kGameY) * float(pic_h()) / Panel::kGameHigh);
            l.above[0] += red;
            l.above[1] += 0.06f * red;
            l.above[2] += 0.03f * red;
            return l;
        });
        shine.draw(renderer, pen.all, pictures.at(Show::Side), &ae::BezelLight::side);
        shine.draw(renderer, pen.all, pictures.at(Show::Below), &ae::BezelLight::below);
        shine.draw(renderer, pen.all, pictures.at(Show::Above), &ae::BezelLight::above);
    }

    // The balls: their drawing over a white one, whose light it keeps.
    {
        const auto turned = ll_panel.attitude(t);
        const float cr = std::cos(turned.roll), sr = std::sin(turned.roll), cp = std::cos(turned.pitch), sp = std::sin(turned.pitch);
        constexpr int kRings = 14, kAround = 48;
        Mesh drawing;
        for (const auto& ball : places::kBalls) {
            const auto on = [&](int ring, int around, float& u) {
                const float far = std::sin(1.5707963f * float(ring) / float(kRings)), a = 6.2831853f * float(around) / float(kAround);
                const float x = far * std::cos(a), y = -far * std::sin(a), z = std::sqrt(std::max(0.0f, 1.0f - far * far)); // y up, z to the eye
                // Back to the ball's own directions.
                const float x1 = x * cr - y * sr, y1 = x * sr + y * cr;
                const float y2 = y1 * cp + z * sp, z2 = -y1 * sp + z * cp;
                u = std::atan2(x1, z2) / 6.2831853f + turned.yaw / 6.2831853f;
                return SDL_Vertex{pen.at(ball.x + x * ball.r, ball.y - y * ball.r), {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.5f - std::asin(std::clamp(y2, -1.0f, 1.0f)) / 3.14159265f}};
            };
            for (int ring = 0; ring < kRings; ++ring)
                for (int i = 0; i < kAround; ++i) {
                    float u[4];
                    SDL_Vertex v[4] = {on(ring, i, u[0]), on(ring + 1, i, u[1]), on(ring + 1, i + 1, u[2]), on(ring, i + 1, u[3])};
                    // The picture is once and a half around: the four on the same side of its seam.
                    const float base = std::floor(u[1]);
                    float least = 1e9f;
                    for (float& w : u) {
                        w -= base;
                        if (w - (u[1]) > 0.5f) w -= 1.0f;
                        if (w - (u[1]) < -0.5f) w += 1.0f;
                        least = std::min(least, w);
                    }
                    for (int k = 0; k < 4; ++k) v[k].tex_coord.x = (u[k] + (least < 0.0f ? 1.0f : 0.0f)) / 1.5f;
                    drawing.quad(v[0], v[1], v[2], v[3]);
                }
        }
        drawing.draw(renderer, pictures.at(Show::Ball), SDL_BLENDMODE_MOD);
    }

    // Everything printed or painted that moves.
    SDL_Texture* pieces = pictures.at(Show::Pieces);
    Mesh ink, orange, figures;
    const SDL_FColor black = grey(0.075f, 0.085f, 0.095f), dark = grey(0.10f, 0.11f, 0.12f), white = grey(0.86f, 0.87f, 0.85f), paint = grey(1.0f, 1.0f, 1.0f), lit = grey(0.94f, 0.54f, 0.14f);
    // The needles: the column is black under them.
    static_assert(std::size(places::kBars) == Panel::Weight);
    for (int i = 0; i < Panel::Weight; ++i) {
        const auto& b = places::kBars[size_t(i)];
        const float y = b.foot + (b.top - b.foot) * ll_panel.needle(i, t);
        pen.bar(ink, b.x - 7.0f, y, 14.0f, b.foot - y, black);
        const SDL_FRect& from = b.side > 0.0f ? kNeedleLeft : kNeedleRight;
        const float tip = b.x - 8.0f * b.side;
        pen.piece(orange, pieces, from, {b.side > 0.0f ? tip - 2.0f : tip - 26.0f, y - 12.0f, from.w, from.h}, paint);
    }
    {
        const auto& b = places::kWeight;
        const float y = b.foot + (b.top - b.foot) * ll_panel.needle(Panel::Weight, t);
        pen.piece(orange, pieces, kNeedleBig, {b.x - 4.0f, y - 15.0f, kNeedleBig.w, kNeedleBig.h}, paint);
    }
    // The two tapes: what is read is under the orange line, in the middle.
    {
        const auto& tape = places::kTapes;
        const float middle = tape.y + tape.h / 2.0f, foot = tape.y + tape.h;
        const auto run = [&](float x, bool pale, float value, float label, float gap, int parts, bool sign) {
            const float step = gap / float(parts);
            const int first = int(std::floor((value / label * gap - tape.h / 2.0f) / step)) - parts, last = first + int(tape.h / step) + 2 * parts + 2;
            for (int n = first; n <= last; ++n) {
                const float y = middle + value / label * gap - float(n) * step;
                const bool whole = n % parts == 0;
                if (y < tape.y - 20.0f || y > foot + 20.0f || (!sign && n < 0)) continue;
                const float w = whole ? 20.0f : 11.0f;
                pen.bar(ink, pale ? x + 42.0f - w : x - 42.0f, y - 1.2f, w, 2.4f, pale ? dark : white, tape.y, foot);
                if (!whole) continue;
                const int number = std::abs(n / parts) * int(label);
                const std::string text = std::to_string(number);
                const float tall = 19.0f / 48.0f, advance = 10.9f;
                float left = (pale ? x - 10.0f : x + 14.0f) - advance * float(text.size()) / 2.0f;
                for (const char ch : text) {
                    pen.piece(figures, pieces, {float(ch - '0') * 40.0f, 110.0f, 40.0f, 56.0f}, {left + advance / 2.0f - 20.0f * tall, y - 28.0f * tall, 40.0f * tall, 56.0f * tall}, pale ? dark : white, tape.y, foot);
                    left += advance;
                }
            }
        };
        run(tape.x + 62.0f, true, ll_panel.altitude(t), 200.0f, 78.0f, 6, false);
        run(tape.x + tape.w - 58.0f, false, ll_panel.climb(t), 20.0f, 78.0f, 6, true);
    }
    // The cross pointer: both speeds, a full scale of 100 across and down.
    {
        const auto& p = places::kPointer;
        const auto off = [&](float v) { return std::clamp(v / 100.0f, -1.0f, 1.0f) * 84.0f; };
        const float x = p.x + off(ll_panel.drift(t)), y = p.y - off(ll_panel.climb(t));
        const SDL_FColor shadow{0.0f, 0.0f, 0.0f, 0.22f};
        pen.bar(ink, x + 1.0f, p.y - p.r + 4.0f, 5.0f, 2.0f * p.r - 8.0f, shadow);
        pen.bar(ink, p.x - p.r + 4.0f, y + 2.0f, 2.0f * p.r - 8.0f, 5.0f, shadow);
        pen.bar(ink, x - 2.0f, p.y - p.r + 2.0f, 4.0f, 2.0f * p.r - 4.0f, black);
        pen.bar(ink, p.x - p.r + 2.0f, y - 2.0f, 2.0f * p.r - 4.0f, 4.0f, black);
    }
    ink.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
    // The wires in front of the balls, the lines on the window.
    for (size_t i = 0; i < 2; ++i) pen.piece(figures, pieces, kWires[i], {places::kBalls[i].x - 160.0f, places::kBalls[i].y - 160.0f, 320.0f, 320.0f}, paint);
    pen.piece(figures, pieces, kLines, {kLinesX, kLinesY, kLines.w, kLines.h}, {0.35f + 0.65f * dim, 0.35f + 0.65f * dim, 0.35f + 0.65f * dim, 1.0f});
    figures.draw(renderer, pieces, SDL_BLENDMODE_BLEND);
    orange.draw(renderer, pieces, SDL_BLENDMODE_BLEND);
    {
        Mesh line;
        const auto& tape = places::kTapes;
        pen.bar(line, tape.x + 10.0f, tape.y + tape.h / 2.0f - 1.75f, tape.w - 20.0f, 3.5f, lit);
        line.draw(renderer, nullptr, SDL_BLENDMODE_BLEND);
    }

    // The lights, from the picture where all are on, with a little halo.
    SDL_Texture* on = pictures.at(Show::Lit);
    Mesh lights, halos;
    const auto light = [&](const places::Spot& s, float much, float over, const std::array<float, 3>& halo) {
        if (much < 0.01f) return;
        for (const auto& p : places::kParts) {
            if (s.x < p.x || s.x > p.x + p.w || s.y < p.y || s.y > p.y + p.h) continue;
            const SDL_FRect to{s.x - over, s.y - over, s.w + 2.0f * over, s.h + 2.0f * over};
            pen.piece(lights, on, {to.x - p.x + p.u, to.y - p.y + p.v, to.w, to.h}, to, {much, much, much, 1.0f});
        }
        constexpr int kSides = 20;
        const float cx = s.x + s.w / 2.0f, cy = s.y + s.h / 2.0f, rx = s.w / 2.0f + 46.0f, ry = s.h / 2.0f + 40.0f;
        const auto rim = [&](int i) {
            const float a = 6.2831853f * float(i) / float(kSides);
            return SDL_Vertex{pen.at(cx + rx * std::cos(a), cy + ry * std::sin(a)), {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}};
        };
        const float g = 0.20f * much;
        const SDL_Vertex middle{pen.at(cx, cy), {halo[0] * g, halo[1] * g, halo[2] * g, 1.0f}, {0.0f, 0.0f}};
        for (int i = 0; i < kSides; ++i) halos.quad(middle, rim(i), rim(i + 1), middle);
    };
    for (int i = 0; i < Panel::kTiles; ++i) light(places::kTiles[size_t(i)], ll_panel.tile(i, t), 3.0f, i % 4 < 2 ? std::array{1.0f, 0.20f, 0.12f} : std::array{1.0f, 0.66f, 0.11f});
    for (int i = 0; i < Panel::kLegends; ++i) light(places::kLegends[size_t(i)], ll_panel.legend(i, t), 2.0f, i < 7 ? std::array{0.9f, 0.88f, 0.8f} : std::array{1.0f, 0.69f, 0.16f});
    {
        const auto& c = places::kContact;
        light({c.x - c.r, c.y - c.r, 2.0f * c.r, 2.0f * c.r}, ll_panel.contact(t), 60.0f, {0.15f, 0.55f, 1.6f});
        for (const auto& s : places::kAbort) light(s, ll_panel.abort(t), 2.0f, {1.0f, 0.15f, 0.08f});
    }
    halos.draw(renderer, nullptr, SDL_BLENDMODE_ADD);
    lights.draw(renderer, on, SDL_BLENDMODE_ADD);

    // The clocks and the computer.
    Mesh shining;
    const SDL_FColor glow{power, power, power, 1.0f};
    const auto text = [&](const char* s, size_t n, float x, float y, float high) {
        const float k = high / 64.0f;
        for (size_t i = 0; i < n; ++i) {
            constexpr std::string_view kSigns = "0123456789+-:";
            if (const size_t which = kSigns.find(s[i]); which != std::string_view::npos)
                pen.piece(shining, pieces, {float(which) * 78.0f, 0.0f, 78.0f, 104.0f}, {x - 20.0f * k, y - 20.0f * k, 78.0f * k, 104.0f * k}, glow);
            x += high * (s[i] == ':' ? 0.24f : 0.76f);
        }
    };
    const ae::LanderPanel::Clock clocks[2] = {ll_panel.game_time(), ll_panel.flight_time()};
    for (size_t i = 0; i < 2; ++i) {
        const auto& w = places::kTimers[i];
        const auto [m, s] = clocks[i];
        const char shown[5] = {char('0' + m / 10 % 10), char('0' + m % 10), ':', char('0' + s / 10 % 10), char('0' + s % 10)};
        text(shown, 5, w.x + 34.0f, w.y + 16.0f, w.h - 32.0f);
    }
    const auto& el = places::kDisplay;
    const auto d = ll_panel.display(t);
    pen.piece(shining, pieces, kCaptions, {el.x, el.y, el.w, el.h}, glow);
    if (d.working) pen.piece(shining, pieces, kWorking, {el.x + 22.0f, el.y + 16.0f, kWorking.w, kWorking.h}, glow);
    text(d.program.data(), 2, el.x + 180.0f, el.y + 50.0f, 50.0f);
    text(d.verb.data(), 2, el.x + 36.0f, el.y + 146.0f, 50.0f);
    text(d.noun.data(), 2, el.x + 180.0f, el.y + 146.0f, 50.0f);
    for (size_t i = 0; i < 3; ++i) text(d.lines[i].data(), 6, el.x + 24.0f, el.y + 219.0f + 64.0f * float(i), 47.0f);
    shining.draw(renderer, pieces, SDL_BLENDMODE_ADD);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
