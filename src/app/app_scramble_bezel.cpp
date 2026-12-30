#include "app.h"

// Scramble: the supplied 21:9 bezel comes alive (core/scramble_bezel.h). Only with
// that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

using Bezel = ae::ScrambleBezel;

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

void App::release_scramble_bezel() { sc_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::scramble_reliefs(const ae::Artwork::Options& o) const {
    if (!scramble() || o.view != "Scramble_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, Bezel::kWidth) && near(all.h, Bezel::kHeight) && near(view->screen.x, Bezel::kGameX) && near(view->screen.w, Bezel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_scramble_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !scramble_reliefs(o)) {
        if (!scramble() || !settings.sh_bezel) sc_bezel_show.reset();
        return false;
    }
    if (!sc_bezel_show) sc_bezel_show = std::make_unique<ScrambleBezelShow>(supplied_folder("scramble_hd", "cadre-cote.png"));
    if (!sc_bezel_show->pictures.ready(renderer)) return false;
    o.dim = sc_bezel.light(display_time());
    return true;
}

void App::draw_scramble_bezel(const SDL_FRect& region, const ae::Artwork::Options& o) {
    using Show = ScrambleBezelShow;
    const BezelPictures& pictures = sc_bezel_show->pictures;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Bezel::kWidth * at.scale), std::round(Bezel::kHeight * at.scale)};
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);

    // The lights on the reliefs, then what glows in the drawing.
    const auto lamps = sc_bezel.lamps(t);
    const auto light = [&](float x, float y) {
        return ae::light_at(lamps, (x - Bezel::kGameX) * float(pic_w()) / Bezel::kGameWide, (y - Bezel::kGameY) * float(pic_h()) / Bezel::kGameHigh);
    };
    const SDL_FRect glass{Bezel::kGameX, Bezel::kGameY, Bezel::kGameWide, Bezel::kGameHigh};
    const BezelShine shine(Bezel::kWidth, Bezel::kHeight, glass, light);
    shine.draw(renderer, all, pictures.at(Show::Side), &ae::BezelLight::side);
    shine.draw(renderer, all, pictures.at(Show::Below), &ae::BezelLight::below);
    shine.draw(renderer, all, pictures.at(Show::Above), &ae::BezelLight::above);
    const BezelShine glows(Bezel::kWidth, Bezel::kHeight, glass, [&](float x, float y) { return ae::BezelLight{sc_bezel.glow(x, y, t), {}, {}}; });
    glows.draw(renderer, all, pictures.at(Show::Glow), &ae::BezelLight::side);

    // Where the drawing moves: it is drawn there again, bent, with its lights.
    const float own = sc_bezel.light(t);
    const auto pulls = sc_bezel.pulls(t);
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
                mesh.push_back({{all.x + mx * kx, all.y + my * ky}, {own, own, own, 1.0f}, {x / Bezel::kWidth, y / Bezel::kHeight}});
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
            lit[n] = {l.side, l.below, l.above, sc_bezel.glow(x, y, t)};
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

    // The walls of the recess: what shines near the edges of the picture.
    if (const int k = texture_factor; !vector_texture && k > 0 && frame_rgb.size() == size_t(pic_w() * k) * size_t(pic_h() * k)) {
        using Mirror = ae::BezelMirror;
        Mirror& mirror = sc_bezel_show->mirror;
        mirror.update(frame_rgb.data(), pic_w(), pic_h(), k, ae::ScrambleFx::flames(sc_motion, t));
        std::vector<SDL_Vertex> knots;
        std::vector<int> corners;
        for (const Mirror::Side s : {Mirror::Left, Mirror::Right, Mirror::Top, Mirror::Bottom}) {
            if (mirror.most(s) <= 0.0f) continue;
            const bool upright = s == Mirror::Left || s == Mirror::Right;
            // From the game's own edge at the bottom of the recess, corner to corner at the rim.
            const size_t across = s == Mirror::Left ? 0 : s == Mirror::Right ? 2 : s == Mirror::Top ? 1 : 3, first = upright ? 1 : 0;
            const int along = mirror.along(s), row = Mirror::kDeep + 1, start = int(knots.size());
            for (int i = 0; i < along; ++i)
                for (int j = 0; j < row; ++j) {
                    const float u = float(i) / float(along - 1), v = float(j) / float(Mirror::kDeep);
                    const float from = Bezel::kFloor[first] + (Bezel::kFloor[first + 2] - Bezel::kFloor[first]) * u, to = Bezel::kRim[first] + (Bezel::kRim[first + 2] - Bezel::kRim[first]) * u;
                    const float a = from + (to - from) * v, b = Bezel::kFloor[across] + (Bezel::kRim[across] - Bezel::kFloor[across]) * v;
                    const float x = upright ? b : a, y = upright ? a : b;
                    const Mirror::Rgb& c = mirror.at(s, i, j);
                    knots.push_back({{all.x + x * kx, all.y + y * ky}, {c[0], c[1], c[2], 1.0f}, {x / Bezel::kWidth, y / Bezel::kHeight}});
                }
            const auto dark = [&](int n) { return knots[size_t(n)].color.r + knots[size_t(n)].color.g + knots[size_t(n)].color.b <= 0.0f; };
            for (int i = 0; i + 1 < along; ++i)
                for (int j = 0; j + 1 < row; ++j) {
                    const int p = start + i * row + j, q = p + row;
                    if (dark(p) && dark(p + 1) && dark(q) && dark(q + 1)) continue;
                    corners.insert(corners.end(), {p, p + 1, q, p + 1, q + 1, q});
                }
        }
        if (!corners.empty()) {
            SDL_Texture* walls = pictures.at(Show::Walls);
            SDL_SetTextureBlendMode(walls, SDL_BLENDMODE_ADD);
            SDL_RenderGeometry(renderer, walls, knots.data(), int(knots.size()), corners.data(), int(corners.size()));
        }
    }

    const auto screen = [&](float x, float y) { return SDL_FPoint{all.x + x * kx, all.y + y * ky}; };
    const auto quad = [](Mesh& m, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, const SDL_FColor& ab, const SDL_FColor& cd) {
        const int first = m.add(a, ab);
        m.add(b, ab);
        m.add(c, cd);
        m.add(d, cd);
        m.corners.insert(m.corners.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    };

    // The column, a fuel gauge: dark above the fuel left, its paint shines below.
    const Bezel::Gauge gauge = sc_bezel.gauge(t);
    if (gauge.shown > 0.01f) {
        constexpr float left = Bezel::kColumnLeft, right = Bezel::kColumnRight, top = Bezel::kColumnTop, bottom = Bezel::kColumnBottom, soft = 26.0f;
        const float level = bottom - (bottom - top) * gauge.level, over = std::max(top, level - soft);
        const SDL_FColor dark{0.0f, 0.0f, 0.0f, 0.78f * gauge.shown}, none{0.0f, 0.0f, 0.0f, 0.0f};
        Mesh shade;
        quad(shade, screen(left, top), screen(right, top), screen(right, over), screen(left, over), dark, dark);
        quad(shade, screen(left, over), screen(right, over), screen(right, level), screen(left, level), dark, none);
        shade.draw(renderer, SDL_BLENDMODE_BLEND);
        const auto shining = [&](float y0, float y1, const SDL_FColor& c) {
            if (y1 - y0 < 1.0f) return;
            SDL_Vertex v[4];
            const float px[4] = {left, right, right, left}, py[4] = {y0, y0, y1, y1};
            for (int i = 0; i < 4; ++i) v[i] = {screen(px[i], py[i]), c, {px[i] / Bezel::kWidth, py[i] / Bezel::kHeight}};
            const int corners[] = {0, 1, 2, 0, 2, 3};
            SDL_Texture* picture = pictures.at(Show::Glow);
            SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_ADD);
            SDL_RenderGeometry(renderer, picture, v, 4, corners, 6);
        };
        const float strong = std::min(1.0f, gauge.shown * (0.28f + 0.72f * std::max(gauge.surge, gauge.alarm)));
        shining(std::max(top, level), bottom, {strong, 0.34f * strong, 0.10f * strong, 1.0f});
        if (gauge.alarm > 0.01f) shining(Bezel::kFaceTop, Bezel::kFaceBottom, {gauge.alarm, 0.40f * gauge.alarm, 0.15f * gauge.alarm, 1.0f});
        // The fuel's surface.
        Mesh line;
        const SDL_FColor bright{1.0f, 0.86f, 0.35f, 0.9f * gauge.shown};
        if (gauge.level < 0.99f) quad(line, screen(left, level - 5.0f), screen(right, level - 5.0f), screen(right, level + 5.0f), screen(left, level + 5.0f), bright, {1.0f, 0.55f, 0.1f, bright.a});
        line.draw(renderer, SDL_BLENDMODE_BLEND);
    }

    // The eyes of the seven heads, the ends of the guns.
    Mesh shining, notes;
    const SDL_FColor off{0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < Bezel::kHeads; ++i)
        for (const Bezel::Eye& e : sc_bezel.eyes(i, t)) {
            if (e.much < 0.01f) continue;
            const SDL_FPoint eye = screen(e.x, e.y);
            shining.spot(eye, 3.6f * e.size * kx, 2.8f * e.size * ky, {0.60f * e.much, 0.06f * e.much, 0.02f * e.much, 1.0f}, off);
            shining.spot(eye, 1.2f * e.size * kx, 0.9f * e.size * ky, {e.much, 0.50f * e.much, 0.25f * e.much, 1.0f}, off);
        }
    for (int i = 0; i < Bezel::kGuns; ++i) {
        const Bezel::Muzzle m = sc_bezel.muzzle(i, t);
        if (m.much <= 0.0f) continue;
        const float far = 90.0f + 150.0f * m.much, wide = 34.0f + 26.0f * m.much, nx = -m.dy, ny = m.dx;
        const SDL_FColor fire{m.much, 0.62f * m.much, 0.16f * m.much, 1.0f}, core{m.much, 0.95f * m.much, 0.75f * m.much, 1.0f};
        shining.spot(screen(m.x, m.y), 150.0f * kx, 150.0f * ky, {0.75f * m.much, 0.36f * m.much, 0.08f * m.much, 1.0f}, off);
        // A star: a long flame ahead, two short ones on its sides.
        const auto flame = [&](float dx, float dy, float length, float half, const SDL_FColor& c) {
            const int root = shining.add(screen(m.x, m.y), c), a = shining.add(screen(m.x + dx * length * 0.35f - dy * half, m.y + dy * length * 0.35f + dx * half), c);
            const int end = shining.add(screen(m.x + dx * length, m.y + dy * length), off), b = shining.add(screen(m.x + dx * length * 0.35f + dy * half, m.y + dy * length * 0.35f - dx * half), c);
            shining.corners.insert(shining.corners.end(), {root, a, end, root, end, b});
        };
        flame(m.dx, m.dy, far, wide, fire);
        flame(0.55f * m.dx + 0.83f * nx, 0.55f * m.dy + 0.83f * ny, 0.55f * far, 0.55f * wide, fire);
        flame(0.55f * m.dx - 0.83f * nx, 0.55f * m.dy - 0.83f * ny, 0.55f * far, 0.55f * wide, fire);
        flame(m.dx, m.dy, 0.6f * far, 0.5f * wide, core);
        shining.spot(screen(m.x, m.y), 42.0f * kx, 42.0f * ky, core, off);
    }
    shining.draw(renderer, SDL_BLENDMODE_ADD);

    // The flute's notes, in the drawing's colours and black line.
    for (const Bezel::Note& n : sc_bezel.notes(t)) {
        constexpr SDL_FColor kInk[] = {{1.0f, 0.85f, 0.05f, 1.0f}, {0.35f, 0.85f, 1.0f, 1.0f}, {0.10f, 0.95f, 0.35f, 1.0f}, {1.0f, 0.70f, 0.60f, 1.0f}};
        const float c = std::cos(n.turn), s = std::sin(n.turn);
        const auto put = [&](float x, float y) { return screen(n.x + c * x - s * y, n.y + s * x + c * y); };
        const auto shape = [&](float fat, SDL_FColor ink) {
            ink.a = n.alpha;
            const auto head = [&](float x, float y) {
                const int middle = notes.add(put(x, y), ink);
                constexpr int kSides = 22;
                for (int i = 0; i < kSides; ++i) {
                    const float a = 6.2831853f * float(i) / float(kSides), ex = (27.0f + fat) * std::cos(a), ey = (19.0f + fat) * std::sin(a);
                    notes.add(put(x + 0.94f * ex + 0.34f * ey, y - 0.34f * ex + 0.94f * ey), ink);
                    notes.corners.insert(notes.corners.end(), {middle, middle + 1 + i, middle + 1 + (i + 1) % kSides});
                }
            };
            const auto bar = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) { quad(notes, put(x0, y0), put(x1, y1), put(x2, y2), put(x3, y3), ink, ink); };
            head(0.0f, 0.0f);
            bar(19.0f - fat, -108.0f - fat, 27.0f + fat, -108.0f - fat, 27.0f + fat, 0.0f, 19.0f - fat, 0.0f);
            if (n.kind % 2) { // two of them, joined
                head(84.0f, -14.0f);
                bar(103.0f - fat, -122.0f - fat, 111.0f + fat, -122.0f - fat, 111.0f + fat, -14.0f, 103.0f - fat, -14.0f);
                bar(19.0f - fat, -112.0f - fat, 111.0f + fat, -126.0f - fat, 111.0f + fat, -104.0f + fat, 19.0f - fat, -90.0f + fat);
            } else
                bar(19.0f, -110.0f - fat, 62.0f + fat, -66.0f - fat, 58.0f + fat, -40.0f + fat, 19.0f, -82.0f + fat);
        };
        shape(7.0f, {0.0f, 0.0f, 0.0f, 1.0f});
        shape(0.0f, kInk[n.kind % 4]);
    }
    notes.draw(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
