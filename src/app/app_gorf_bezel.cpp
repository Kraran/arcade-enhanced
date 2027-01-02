#include "app.h"

// Gorf: the supplied 21:9 bezel is a dashboard that works (core/gorf_panel.h).
// Only with that bezel; it stays as it is when a file is missing.

namespace ae::app {

BezelPictures::BezelPictures(const fs::path& folder, std::vector<std::string> files)
    : read_(files.size(), nullptr), textures_(files.size(), nullptr), thread_([this, folder, files = std::move(files)] {
          for (size_t i = 0; i < files.size(); ++i) {
              SDL_Surface* raw = folder.empty() ? nullptr : SDL_LoadPNG(path_str(folder / files[i]).c_str());
              read_[i] = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888) : nullptr;
              SDL_DestroySurface(raw);
              if (!read_[i]) {
                  SDL_Log("living bezel: %s cannot be used", files[i].c_str());
                  state_ = Broken;
                  return;
              }
              if (stop_) return;
          }
          state_ = Read;
      }) {}

BezelPictures::~BezelPictures() {
    stop_ = true;
    thread_.join();
    for (SDL_Surface* s : read_) SDL_DestroySurface(s);
    for (SDL_Texture* t : textures_) SDL_DestroyTexture(t);
}

bool BezelPictures::ready(SDL_Renderer* r) {
    if (state_ != Read) return false;
    for (size_t i = 0; i < textures_.size(); ++i) {
        if (textures_[i]) continue;
        textures_[i] = SDL_CreateTextureFromSurface(r, read_[i]);
        SDL_DestroySurface(read_[i]);
        read_[i] = nullptr;
        if (!textures_[i]) state_ = Broken;
        else SDL_SetTextureScaleMode(textures_[i], SDL_SCALEMODE_LINEAR);
        return false;
    }
    return true;
}

BezelShine::BezelShine(float width, float height, const SDL_FRect& glass, const std::function<ae::BezelLight(float, float)>& at)
    : width_(width), height_(height), glass_(glass) {
    for (int j = 0; j <= kRows; ++j)
        for (int i = 0; i <= kColumns; ++i) lit_[size_t(j * kAcross + i)] = at(width * float(i) / float(kColumns), height * float(j) / float(kRows));
}

void BezelShine::draw(SDL_Renderer* r, const SDL_FRect& all, SDL_Texture* t, ae::BezelLight::Rgb ae::BezelLight::*from) const {
    float most = 0.0f;
    for (const auto& l : lit_) most = std::max({most, (l.*from)[0], (l.*from)[1], (l.*from)[2]});
    // Only where there is some, and never on the glass.
    const auto dark = [&](int n) { const auto& c = lit_[size_t(n)].*from; return std::max({c[0], c[1], c[2]}) < 0.02f; };
    std::vector<int> corners;
    corners.reserve(size_t(kColumns * kRows * 6));
    for (int j = 0; j < kRows; ++j)
        for (int i = 0; i < kColumns; ++i) {
            const float x0 = width_ * float(i) / float(kColumns), x1 = width_ * float(i + 1) / float(kColumns);
            const float y0 = height_ * float(j) / float(kRows), y1 = height_ * float(j + 1) / float(kRows);
            if (x0 > glass_.x + 80 && x1 < glass_.x + glass_.w - 80 && y0 > glass_.y + 80 && y1 < glass_.y + glass_.h - 80) continue;
            const int a = j * kAcross + i, c = a + kAcross;
            if (dark(a) && dark(a + 1) && dark(c) && dark(c + 1)) continue;
            corners.insert(corners.end(), {a, a + 1, c, a + 1, c + 1, c});
        }
    if (corners.empty()) return;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
    std::vector<SDL_Vertex> mesh(lit_.size());
    // A colour goes up to 1: what is over it in a second pass.
    for (float done = 0.0f; done < std::min(most, 2.0f); done += 1.0f) {
        for (size_t n = 0; n < mesh.size(); ++n) {
            const float u = float(n % size_t(kAcross)) / float(kColumns), v = float(n / size_t(kAcross)) / float(kRows);
            const auto& c = lit_[n].*from;
            const auto part = [&](size_t i) { return std::clamp(c[i] - done, 0.0f, 1.0f); };
            mesh[n].position = {all.x + u * all.w, all.y + v * all.h};
            mesh[n].tex_coord = {u, v};
            mesh[n].color = {part(0), part(1), part(2), 1.0f};
        }
        SDL_RenderGeometry(r, t, mesh.data(), int(mesh.size()), corners.data(), int(corners.size()));
    }
}

// The folder of an effect's supplied pictures, looked for where the artwork
// is, by one of its files. Empty if there is none.
fs::path App::supplied_folder(const char* name, const char* file) const {
    std::error_code ec;
    fs::path dir = base_dir;
    if (!dir.has_filename()) dir = dir.parent_path();
    for (int up = 0; up < 4 && !dir.empty(); ++up) {
        const fs::path group = (up == 0 ? artwork_dir : dir / "artwork") / name;
        if (fs::exists(group / file, ec)) return group;
        const fs::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

void App::release_gorf_bezel() { gorf_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::gorf_reliefs(const ae::Artwork::Options& o) const {
    if (!gorf() || o.view != "Gorf_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, ae::GorfPanel::kWidth) && near(all.h, ae::GorfPanel::kHeight) && near(view->screen.x, 3022.5f) && near(view->screen.w, 1952.0f);
}

// Before the bezel is drawn. False: it stays as it is.
bool App::step_gorf_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !gorf_reliefs(o)) {
        if (!gorf() || !settings.sh_bezel) gorf_bezel_show.reset();
        return false;
    }
    if (!gorf_bezel_show) gorf_bezel_show = std::make_unique<GorfBezelShow>(supplied_folder("gorf_hd", "tableau-cote.png"));
    if (!gorf_bezel_show->pictures.ready(renderer)) return false;
    o.dim = ae::GorfPanel::kDim * (0.55f + 0.45f * gorf_panel.power(display_time()));
    return true;
}

void App::draw_gorf_bezel(const SDL_FRect& region) {
    using Panel = ae::GorfPanel;
    using Show = GorfBezelShow;
    const BezelPictures& pictures = gorf_bezel_show->pictures;
    const auto& at = artwork.placing();
    const ae::layout::Rect glass = artwork.view(settings.artwork_view)->screen;
    if (at.scale <= 0.0f) return;
    const double t = display_time();
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Panel::kWidth * at.scale), std::round(Panel::kHeight * at.scale)};
    const float kx = all.w / Panel::kWidth, ky = all.h / Panel::kHeight;

    // The game's lights on the reliefs.
    const auto lamps = gorf_panel.lamps(static_cast<const ae::Gorf&>(*seen_board), gorf_motion, gorf_fx, t);
    if (!lamps.empty()) {
        const float per_x = float(pic_w()) / glass.w, per_y = float(pic_h()) / glass.h;
        const BezelShine shine(Panel::kWidth, Panel::kHeight, {glass.x, glass.y, glass.w, glass.h},
                               [&](float x, float y) { return ae::light_at(lamps, (x - glass.x) * per_x, (y - glass.y) * per_y); });
        shine.draw(renderer, all, pictures.at(Show::Side), &ae::BezelLight::side);
        shine.draw(renderer, all, pictures.at(Show::Below), &ae::BezelLight::below);
        shine.draw(renderer, all, pictures.at(Show::Above), &ae::BezelLight::above);
    }

    // The dashboard: all its pieces at once, from the picture where they are lit.
    std::vector<SDL_Vertex> dots, beams;
    std::vector<int> corners;
    const auto vertex = [&](float x, float y, const SDL_FColor& c) {
        return SDL_Vertex{{all.x + x * kx, all.y + y * ky}, c, {x / Panel::kWidth, y / Panel::kHeight}};
    };
    const auto pieces = Panel::pieces();
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Panel::Piece& p = pieces[i];
        const float over = p.kind == Panel::Gauge || p.kind == Panel::Led ? 3.0f : 10.0f; // its halo
        const float x0 = float(p.x) - over, y0 = float(p.y) - over, x1 = float(p.x + p.w) + over, y1 = float(p.y + p.h) + over;
        if (all.x + x1 * kx < region.x || all.x + x0 * kx > region.x + region.w || all.y + y1 * ky < region.y || all.y + y0 * ky > region.y + region.h) continue;
        const Panel::Rgb c = gorf_panel.lit(i, t);
        if (std::max({c[0], c[1], c[2]}) > 0.01f) {
            const SDL_FColor own{c[0], c[1], c[2], 1.0f};
            const int n = int(dots.size());
            dots.insert(dots.end(), {vertex(x0, y0, own), vertex(x1, y0, own), vertex(x1, y1, own), vertex(x0, y1, own)});
            corners.insert(corners.end(), {n, n + 1, n + 2, n, n + 2, n + 3});
        }
        // The beam that turns in it, and the trail it leaves.
        const float angle = gorf_panel.beam(i, t);
        if (angle < 0.0f) continue;
        constexpr int kSlices = 14;
        constexpr float kTrail = 1.5f;
        const float cx = float(p.x) + float(p.w) / 2.0f, cy = float(p.y) + float(p.h) / 2.0f, r = 0.44f * float(p.w), power = gorf_panel.power(t);
        const auto rim = [&](int s) {
            const float left = 1.0f - float(s) / float(kSlices), a = angle - kTrail * float(s) / float(kSlices), v = 0.62f * left * left * power;
            return vertex(cx + r * std::cos(a), cy + r * std::sin(a), {0.25f * v, 0.95f * v, 0.85f * v, 1.0f});
        };
        for (int s = 0; s < kSlices; ++s) {
            const SDL_Vertex a = rim(s), b = rim(s + 1);
            beams.insert(beams.end(), {vertex(cx, cy, a.color), a, b});
        }
    }
    SDL_Texture* lit = pictures.at(Show::Lit);
    SDL_SetTextureBlendMode(lit, SDL_BLENDMODE_ADD);
    if (!corners.empty()) SDL_RenderGeometry(renderer, lit, dots.data(), int(dots.size()), corners.data(), int(corners.size()));
    if (!beams.empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
        SDL_RenderGeometry(renderer, nullptr, beams.data(), int(beams.size()), nullptr, 0);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    }
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
