#include "app.h"

// The recess of a supplied 21:9 bezel: what shines near an edge of the game is
// seen again on its walls (core/bezel_walls.h, core/bezel_mirror.h). Every game whose
// bezel has one, with the « Cadre vivant » setting; nothing when a file is missing.

namespace ae::app {

using Mirror = ae::BezelMirror;
using Walls = ae::BezelWalls;

void App::release_bezel_walls() { bezel_walls.reset(); }

// The picture the walls mirror, in cells of about a dot of these games.
bool App::mirror_picture(BezelWallsShow& show) {
    const int w = pic_w(), h = pic_h();
    if (vector_texture) {
        // Thin lines on a fine picture: two by two dots a cell, each the brightest around.
        if (vec_tex_w <= 0 || frame_rgb.size() != size_t(vec_tex_w) * size_t(vec_tex_h)) return false;
        const int cw = w / 4, ch = h / 4;
        Mirror::gather(frame_rgb.data(), vec_tex_w, vec_tex_h, cw, ch, show.cells);
        show.mirror.update(show.cells.data(), cw, ch, 2, {}, show.walls->ground);
        return true;
    }
    const int k = texture_factor;
    if (k <= 0 || frame_rgb.size() != size_t(w * k) * size_t(h * k)) return false;
    std::vector<Mirror::Flame> flames;
    if (scramble()) flames = ae::ScrambleFx::flames(sc_motion, display_time());
    // Satan's Hollow: its dots are twice as fine.
    if (w >= 400) show.mirror.update(frame_rgb.data(), w / 2, h / 2, k * 2, flames, show.walls->ground);
    else show.mirror.update(frame_rgb.data(), w, h, k, flames, show.walls->ground);
    return true;
}

void App::draw_bezel_walls(const SDL_FRect& region, const ae::Artwork::Options& o) {
    const Walls* walls = settings.sh_bezel ? Walls::find(o.view) : nullptr;
    const auto* view = walls ? artwork.view(o.view) : nullptr;
    if (!view) return bezel_walls.reset();
    // The bezel supplied for it, not another drawing under its name.
    const auto whole = ae::layout::extent(*view, {});
    if (whole.w <= 0.0f || whole.h <= 0.0f) return;
    const float unit = walls->width / whole.w;
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 2.0f; };
    if (!near(whole.h * unit, walls->height) || !near((view->screen.x - whole.x) * unit, walls->game_x) || !near((view->screen.y - whole.y) * unit, walls->game_y) ||
        !near(view->screen.w * unit, walls->game_wide))
        return;
    if (!bezel_walls || bezel_walls->walls != walls)
        bezel_walls = std::make_unique<BezelWallsShow>(walls, supplied_folder(std::string(walls->folder).c_str(), "cadre-parois.png"));
    BezelWallsShow& show = *bezel_walls;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f || !show.pictures.ready(renderer) || !mirror_picture(show)) return;

    // Placed as the bezel's picture is, to the pixel; the bezel may be shaken.
    const SDL_FRect all{std::round(at.origin.x + (whole.x + o.shift.x) * at.scale), std::round(at.origin.y + (whole.y + o.shift.y) * at.scale), std::round(whole.w * at.scale), std::round(whole.h * at.scale)};
    show.points.clear();
    show.corners.clear();
    constexpr int row = Mirror::kDeep + 1;
    for (const Mirror::Side s : {Mirror::Left, Mirror::Right, Mirror::Top, Mirror::Bottom}) {
        const int along = show.mirror.along(s), start = int(show.points.size());
        if (along < 2) continue;
        for (int i = 0; i < along; ++i)
            for (int j = 0; j < row; ++j) {
                const float u = float(i) / float(along - 1);
                const auto p = walls->at(s, u, float(j) / float(Mirror::kDeep));
                const auto c = walls->light(show.mirror, s, u, j);
                const float x = p[0] / walls->width, y = p[1] / walls->height;
                show.points.push_back({{all.x + x * all.w, all.y + y * all.h}, {c[0], c[1], c[2], 1.0f}, {x, y}});
            }
        const auto dark = [&](int n) {
            const SDL_FColor& c = show.points[size_t(n)].color;
            return c.r + c.g + c.b <= 0.0f;
        };
        for (int i = 0; i + 1 < along; ++i)
            for (int j = 0; j + 1 < row; ++j) {
                const int p = start + i * row + j, q = p + row;
                if (dark(p) && dark(p + 1) && dark(q) && dark(q + 1)) continue;
                show.corners.insert(show.corners.end(), {p, p + 1, q, p + 1, q + 1, q});
            }
    }
    if (show.corners.empty()) return;
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    SDL_Texture* picture = show.pictures.at(0);
    SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_ADD);
    SDL_RenderGeometry(renderer, picture, show.points.data(), int(show.points.size()), show.corners.data(), int(show.corners.size()));
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
