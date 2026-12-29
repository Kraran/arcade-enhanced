#include "app.h"

// Donkey Kong: the supplied 21:9 bezel comes alive (core/dkong_bezel.h). Only
// with that bezel; it stays as it is when a file is missing.

namespace ae::app {

namespace {

// Textured triangles, gathered then drawn at once.
struct Mesh {
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
    void quad(const SDL_Vertex& a, const SDL_Vertex& b, const SDL_Vertex& c, const SDL_Vertex& d) { // around
        const int n = int(points.size());
        points.insert(points.end(), {a, b, c, d});
        corners.insert(corners.end(), {n, n + 1, n + 2, n, n + 2, n + 3});
    }
    void draw(SDL_Renderer* r, SDL_Texture* t) const {
        if (!corners.empty()) SDL_RenderGeometry(r, t, points.data(), int(points.size()), corners.data(), int(corners.size()));
    }
};

} // namespace

void App::release_dkong_bezel() { dk_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::dkong_reliefs(const ae::Artwork::Options& o) const {
    using Bezel = ae::DonkeyKongBezel;
    if (!dkong() || o.view != "Donkey_Kong_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, Bezel::kWidth) && near(all.h, Bezel::kHeight) && near(view->screen.x, Bezel::kGameX) && near(view->screen.w, Bezel::kGameWide);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_dkong_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !dkong_reliefs(o)) {
        if (!dkong() || !settings.sh_bezel) dk_bezel_show.reset();
        return false;
    }
    if (!dk_bezel_show) dk_bezel_show = std::make_unique<DonkeyKongBezelShow>(supplied_folder("dkong_hd", "cadre-pieces.png"));
    if (!dk_bezel_show->pictures.ready(renderer)) return false;
    o.dim = ae::DonkeyKongBezel::kDim;
    const auto shake = dk_bezel.shake(display_time());
    o.shift = {shake.x, shake.y};
    return true;
}

void App::draw_dkong_bezel(const SDL_FRect& region, const SDL_FPoint& shift) {
    using Bezel = ae::DonkeyKongBezel;
    using Show = DonkeyKongBezelShow;
    const BezelPictures& pictures = dk_bezel_show->pictures;
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x + shift.x * at.scale), std::round(at.origin.y + shift.y * at.scale), std::round(Bezel::kWidth * at.scale),
                        std::round(Bezel::kHeight * at.scale)};
    const float kx = all.w / Bezel::kWidth, ky = all.h / Bezel::kHeight;
    const auto pieces = Bezel::pieces();
    const auto seen = [&](const Bezel::Piece& p) {
        constexpr float kRoom = 250.0f; // where it may go
        const float x = all.x + float(p.x) * kx, y = all.y + float(p.y) * ky;
        return x + (float(p.w) + kRoom) * kx > region.x && x - kRoom * kx < region.x + region.w && y + (float(p.h) + kRoom) * ky > region.y && y - kRoom * ky < region.y + region.h;
    };

    // What is behind the pieces, over those of the bezel's picture.
    SDL_Texture* behind = pictures.at(Show::Behind);
    Mesh back;
    for (const Bezel::Piece& p : pieces) {
        if (p.kind == Bezel::BlueFire || !seen(p)) continue;
        const auto corner = [&](int i, int j) {
            const float x = i ? float(p.w) - 2.0f : 2.0f, y = j ? float(p.h) - 2.0f : 2.0f;
            return SDL_Vertex{{all.x + (float(p.x) + x) * kx, all.y + (float(p.y) + y) * ky}, {Bezel::kDim, Bezel::kDim, Bezel::kDim, 1.0f},
                              {(float(p.bu) + x / 2.0f) / float(behind->w), (float(p.bv) + y / 2.0f) / float(behind->h)}};
        };
        back.quad(corner(0, 0), corner(1, 0), corner(1, 1), corner(0, 1));
    }
    SDL_SetTextureBlendMode(behind, SDL_BLENDMODE_NONE);
    back.draw(renderer, behind);

    // The lights on the reliefs.
    const auto lamps = dk_bezel.lamps(dk_motion, dk_fx, t);
    const auto light = [&](float x, float y) {
        return ae::light_at(lamps, (x - Bezel::kGameX) * float(pic_w()) / Bezel::kGameWide, (y - Bezel::kGameY) * float(pic_h()) / Bezel::kGameHigh);
    };
    const BezelShine shine(Bezel::kWidth, Bezel::kHeight, {Bezel::kGameX, Bezel::kGameY, Bezel::kGameWide, Bezel::kGameHigh}, light);
    shine.draw(renderer, all, pictures.at(Show::Side), &ae::BezelLight::side);
    shine.draw(renderer, all, pictures.at(Show::Below), &ae::BezelLight::below);
    shine.draw(renderer, all, pictures.at(Show::Above), &ae::BezelLight::above);

    // The pieces, then their own part of the lights.
    SDL_Texture* own = pictures.at(Show::Pieces);
    Mesh over, lit, embers;
    const float blue = dk_bezel.blue(t), power = dk_bezel.power(t);
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Bezel::Piece& p = pieces[i];
        if (!seen(p) || (p.kind == Bezel::BlueFire && blue <= 0.0f)) continue;
        const auto put = [&](float x, float y, float from_x, float from_y, const SDL_FColor& c) {
            return SDL_Vertex{{all.x + x * kx, all.y + y * ky}, c, {(float(p.u) + (from_x - float(p.x)) / 2.0f) / float(own->w), (float(p.v) + (from_y - float(p.y)) / 2.0f) / float(own->h)}};
        };
        if (p.kind == Bezel::Flame) {
            // Row by row, from its foot, which stays on the drum. Its drawing is
            // white, with a black outline: yellow at the foot, orange at the tip.
            constexpr int kRows = 12;
            const float foot = float(p.py), high = foot - float(p.y), taller = dk_bezel.taller(i, t);
            const auto edge = [&](int row, float x) {
                const float up = 1.0f - float(row) / float(kRows), y = foot - high * up;
                const SDL_FColor c{0.45f + 0.55f * power, (0.92f - 0.52f * up) * (0.35f + 0.65f * power), 0.30f * (1.0f - up) * power, 1.0f};
                return put(x + dk_bezel.lean(i, up, t), foot - high * up * taller, x, y, c);
            };
            const float left = float(p.x), right = float(p.x + p.w);
            for (int row = 0; row < kRows; ++row) over.quad(edge(row, left), edge(row, right), edge(row + 1, right), edge(row + 1, left));
            // The rim slopes: what goes lower than the foot does not move.
            const float bottom = float(p.y + p.h);
            const SDL_FColor low = edge(kRows, left).color;
            over.quad(edge(kRows, left), edge(kRows, right), put(right, bottom, right, bottom, low), put(left, bottom, left, bottom, low));
            for (int n = 0; n < Bezel::kEmbers; ++n) {
                const auto e = dk_bezel.ember(i, n, t);
                if (e.light <= 0.02f) continue;
                const auto dot = [&](float x, float y, float much) {
                    return SDL_Vertex{{all.x + x * kx, all.y + y * ky}, {1.0f * much, 0.75f * much, 0.35f * much, 1.0f}, {0.0f, 0.0f}};
                };
                const SDL_Vertex middle = dot(e.x, e.y, e.light), sides[4] = {dot(e.x - e.size, e.y, 0.0f), dot(e.x, e.y - e.size * 1.5f, 0.0f),
                                                                            dot(e.x + e.size, e.y, 0.0f), dot(e.x, e.y + e.size * 1.5f, 0.0f)};
                for (size_t k = 0; k < 4; k += 2) embers.quad(middle, sides[k], sides[k + 1], sides[(k + 2) % 4]);
            }
            continue;
        }
        const bool fire = p.kind == Bezel::Fire || p.kind == Bezel::BlueFire;
        const float much = p.kind == Bezel::BlueFire ? blue : 1.0f;
        const auto pose = dk_bezel.pose(p.kind == Bezel::BlueFire ? size_t(std::find_if(pieces.begin(), pieces.end(), [](const auto& q) { return q.kind == Bezel::Fire; }) - pieces.begin()) : i, t);
        const float ca = std::cos(pose.angle) * pose.grow, sa = std::sin(pose.angle) * pose.grow;
        std::array<SDL_Vertex, 4> plain, bright;
        for (size_t n = 0; n < 4; ++n) {
            const float x = float(p.x) + (n == 1 || n == 2 ? float(p.w) : 0.0f), y = float(p.y) + (n >= 2 ? float(p.h) : 0.0f);
            const float dx = x - float(p.px), dy = y - float(p.py), tx = float(p.px) + dx * ca - dy * sa + pose.dx, ty = float(p.py) + dx * sa + dy * ca + pose.dy;
            const float dim = fire ? 1.0f : Bezel::kDim;
            plain[n] = put(tx, ty, x, y, {dim, dim, dim, much});
            const auto l = light(tx, ty);
            const auto part = [&](size_t k) { return std::min(1.0f, 0.36f * (l.side[k] + l.below[k] + l.above[k])) * much; };
            bright[n] = put(tx, ty, x, y, {part(0), part(1), part(2), 1.0f});
        }
        over.quad(plain[0], plain[1], plain[2], plain[3]);
        lit.quad(bright[0], bright[1], bright[2], bright[3]);
    }
    SDL_SetTextureBlendMode(own, SDL_BLENDMODE_BLEND);
    over.draw(renderer, own);
    SDL_SetTextureBlendMode(own, SDL_BLENDMODE_ADD);
    lit.draw(renderer, own);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    embers.draw(renderer, nullptr);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
