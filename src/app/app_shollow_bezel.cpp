#include "app.h"

// Satan's Hollow: the supplied 21:9 bezel comes alive. Its corners' flames
// burn, and the game's lights catch its reliefs (core/shollow_bezel.h). Only
// with that bezel, and as it is drawn when a file is missing.

namespace ae::app {

ShollowBezelShow::ShollowBezelShow(fs::path folder) : thread_([this, folder = std::move(folder)] { work(folder); }) {}

ShollowBezelShow::~ShollowBezelShow() {
    {
        const std::lock_guard lock(m_);
        stop_ = true;
    }
    changed_.notify_all();
    thread_.join();
    for (SDL_Surface* s : read_) SDL_DestroySurface(s);
    for (SDL_Texture* t : pictures) SDL_DestroyTexture(t);
    SDL_DestroyTexture(flames);
}

void ShollowBezelShow::work(const fs::path& folder) {
    static constexpr const char* kFiles[kPictures] = {"cadre-coins.png", "cadre-cote.png", "cadre-bas.png", "cadre-haut.png"};
    bool ok = !folder.empty();
    for (size_t i = 0; ok && i < size_t(kPictures); ++i) {
        SDL_Surface* raw = SDL_LoadPNG(path_str(folder / kFiles[i]).c_str());
        read_[i] = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_XRGB8888) : nullptr;
        SDL_DestroySurface(raw);
        ok = read_[i] != nullptr;
        if (!ok) SDL_Log("Satan's Hollow: %s cannot be used", kFiles[i]);
        const std::lock_guard lock(m_);
        if (stop_) return;
    }
    std::unique_lock lock(m_);
    broken_ = !ok;
    state_ = State::Idle;
    changed_.notify_all();
    for (;;) {
        changed_.wait(lock, [this] { return stop_ || state_ == State::Asked; });
        if (stop_) return;
        lock.unlock(); // job_ and image_ are this thread's until it is done
        body_.draw(job_.t, job_.scale, job_.heat, image_, w_, h_);
        lock.lock();
        state_ = State::Done;
        changed_.notify_all();
    }
}

bool ShollowBezelShow::ready(SDL_Renderer* r) {
    {
        const std::lock_guard lock(m_);
        if (state_ == State::Reading || broken_) return false;
    }
    for (size_t i = 0; i < size_t(kPictures); ++i) {
        if (pictures[i]) continue;
        pictures[i] = SDL_CreateTextureFromSurface(r, read_[i]);
        SDL_DestroySurface(read_[i]);
        read_[i] = nullptr;
        if (!pictures[i]) broken_ = true; // the worker no longer looks at it
        else SDL_SetTextureScaleMode(pictures[i], SDL_SCALEMODE_LINEAR);
        return false;
    }
    return true;
}

// The finished flames, into their texture.
void ShollowBezelShow::take(SDL_Renderer* r) {
    if (!flames || flames->w < w_ || flames->h < h_) {
        SDL_DestroyTexture(flames);
        flames = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, (w_ + 127) / 128 * 128, (h_ + 127) / 128 * 128);
        if (!flames) return;
        SDL_SetTextureBlendMode(flames, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_SetTextureScaleMode(flames, SDL_SCALEMODE_LINEAR);
    }
    const SDL_Rect part{0, 0, w_, h_};
    if (SDL_UpdateTexture(flames, &part, image_.data(), w_ * 4)) {
        flames_w = w_;
        flames_h = h_;
        shown_ = job_;
    }
}

void ShollowBezelShow::burn(SDL_Renderer* r, const Job& job, bool now) {
    std::unique_lock lock(m_);
    if (now) changed_.wait(lock, [this] { return state_ != State::Asked; });
    if (state_ == State::Done) {
        take(r);
        state_ = State::Idle;
    }
    if (state_ != State::Idle || job == shown_) return;
    job_ = job;
    state_ = State::Asked;
    changed_.notify_all();
    if (now || !flames) { // the first ones: never a corner without them
        changed_.wait(lock, [this] { return state_ == State::Done; });
        take(r);
        state_ = State::Idle;
    }
}

void App::release_shollow_bezel() { sh_bezel_show.reset(); }

// The bezel supplied for it is there, the one with the reliefs, not another
// drawing under its name.
bool App::shollow_reliefs(const ae::Artwork::Options& o) const {
    if (!shollow() || o.view != "Satans_Hollow_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.0f; };
    return near(all.w, ShollowBezelShow::kWidth) && near(all.h, ShollowBezelShow::kHeight) && near(view->screen.x, 2904.0f) && near(view->screen.w, 1960.0f);
}

// Before the bezel is drawn: what lights it at this moment, and how dark the
// storm makes it. False: it stays as it is.
bool App::step_shollow_bezel(ae::Artwork::Options& o) {
    if (!settings.sh_bezel || !shollow_reliefs(o)) {
        if (!shollow() || !settings.sh_bezel) sh_bezel_show.reset();
        return false;
    }
    if (!sh_bezel_show) sh_bezel_show = std::make_unique<ShollowBezelShow>(shollow_files());
    ShollowBezelShow& show = *sh_bezel_show;
    if (!show.ready(renderer)) return false;
    show.glow.update(static_cast<const ae::SatansHollow&>(*board), sh_motion, sh_fx, shollow_scene() ? sh_scene.get() : nullptr, display_time());
    o.dim = show.glow.dim();
    return true;
}

void App::draw_shollow_bezel(const SDL_FRect& region) {
    using Show = ShollowBezelShow;
    Show& show = *sh_bezel_show;
    const auto& at = artwork.placing();
    const ae::layout::Rect glass = artwork.view(settings.artwork_view)->screen;
    if (at.scale <= 0.0f) return;
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    // Placed as the bezel's picture is, to the pixel.
    const SDL_FRect all{std::round(at.origin.x), std::round(at.origin.y), std::round(Show::kWidth * at.scale), std::round(Show::kHeight * at.scale)};
    const float kx = all.w / Show::kWidth, ky = all.h / Show::kHeight;
    const auto place = [&](float x, float y, float w, float h) { return SDL_FRect{all.x + x * kx, all.y + y * ky, w * kx, h * ky}; };

    // The corners, their drawn flames taken away.
    const float right = Show::kWidth - Show::kCornerWide;
    if (SDL_Texture* t = show.pictures[Show::Corners]) {
        const float dim = show.glow.dim(), half = float(t->w) / 2.0f;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        SDL_SetTextureColorModFloat(t, dim, dim, dim);
        for (int i = 0; i < 2; ++i) {
            const SDL_FRect from{half * float(i), 0, half, float(t->h)}, to = place(i ? right : 0.0f, Show::kCornerTop, Show::kCornerWide, Show::kHeight - Show::kCornerTop);
            SDL_RenderTexture(renderer, t, &from, &to);
        }
    }

    // The lights, from place to place, added to it.
    constexpr int kColumns = 44, kRows = 19, kAcross = kColumns + 1;
    std::array<ae::ShollowGlow::Light, size_t(kAcross * (kRows + 1))> lit;
    const float per_x = float(pic_w()) / glass.w, per_y = float(pic_h()) / glass.h;
    for (int j = 0; j <= kRows; ++j)
        for (int i = 0; i <= kColumns; ++i) {
            const float x = Show::kWidth * float(i) / float(kColumns), y = Show::kHeight * float(j) / float(kRows);
            // The flames': strong over them, gone before the middle.
            const float edge = std::min(x, Show::kWidth - x), over = (3150.0f - y) / 560.0f;
            const float floor = 0.95f * std::clamp((2500.0f - edge) / 1500.0f, 0.0f, 1.0f) / (1.0f + over * over);
            lit[size_t(j * kAcross + i)] = show.glow.at((x - glass.x) * per_x, (y - glass.y) * per_y, floor);
        }
    std::vector<SDL_Vertex> mesh(lit.size());
    const auto shine = [&](SDL_Texture* t, ae::ShollowGlow::Rgb ae::ShollowGlow::Light::*from) {
        float most = 0.0f;
        for (const auto& l : lit) most = std::max({most, (l.*from)[0], (l.*from)[1], (l.*from)[2]});
        // Only where there is some, and never on the glass.
        const auto dark = [&](int n) { const auto& c = lit[size_t(n)].*from; return std::max({c[0], c[1], c[2]}) < 0.02f; };
        std::vector<int> corners;
        corners.reserve(size_t(kColumns * kRows * 6));
        for (int j = 0; j < kRows; ++j)
            for (int i = 0; i < kColumns; ++i) {
                const float x0 = Show::kWidth * float(i) / float(kColumns), x1 = Show::kWidth * float(i + 1) / float(kColumns);
                const float y0 = Show::kHeight * float(j) / float(kRows), y1 = Show::kHeight * float(j + 1) / float(kRows);
                if (x0 > glass.x + 80 && x1 < glass.x + glass.w - 80 && y0 > glass.y + 80 && y1 < glass.y + glass.h - 80) continue;
                const int a = j * kAcross + i, c = a + kAcross;
                if (dark(a) && dark(a + 1) && dark(c) && dark(c + 1)) continue;
                corners.insert(corners.end(), {a, a + 1, c, a + 1, c + 1, c});
            }
        if (corners.empty()) return;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
        // A colour goes up to 1: what is over it in a second pass.
        for (float done = 0.0f; done < std::min(most, 2.0f); done += 1.0f) {
            for (size_t n = 0; n < mesh.size(); ++n) {
                const float u = float(n % size_t(kAcross)) / float(kColumns), v = float(n / size_t(kAcross)) / float(kRows);
                const auto& c = lit[n].*from;
                const auto part = [&](size_t i) { return std::clamp(c[i] - done, 0.0f, 1.0f); };
                mesh[n].position = {all.x + u * all.w, all.y + v * all.h};
                mesh[n].tex_coord = {u, v};
                mesh[n].color = {part(0), part(1), part(2), 1.0f};
            }
            SDL_RenderGeometry(renderer, t, mesh.data(), int(mesh.size()), corners.data(), int(corners.size()));
        }
    };
    shine(show.pictures[Show::Side], &ae::ShollowGlow::Light::side);
    shine(show.pictures[Show::Below], &ae::ShollowGlow::Light::below);
    shine(show.pictures[Show::Above], &ae::ShollowGlow::Light::above);

    // The flames, in front: 30 pictures a second and no finer than this, to
    // leave the processor to the game (about 8 ms each at 1080 lines).
    using Flames = ae::ShollowFlames;
    show.burn(renderer, {std::floor(display_time() / 2.0) * 2.0, std::min(at.scale, 0.42f), show.glow.heat()}, filming());
    if (show.flames) {
        const SDL_FRect from{0, 0, float(show.flames_w), float(show.flames_h)};
        const SDL_FRect left = place(Flames::kLeft, Flames::kTop, Flames::kWide, Flames::kBottom - Flames::kTop);
        const SDL_FRect other = place(Show::kWidth - Flames::kLeft - Flames::kWide, Flames::kTop, Flames::kWide, Flames::kBottom - Flames::kTop);
        SDL_RenderTexture(renderer, show.flames, &from, &left);
        SDL_RenderTextureRotated(renderer, show.flames, &from, &other, 0.0, nullptr, SDL_FLIP_HORIZONTAL);
    }
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
