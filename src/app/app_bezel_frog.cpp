#include "app.h"

// Frogger: the lifelike little frog that lives on the supplied 21:9 bezel. Only
// there, only on the part the window shows, and never over the game.

namespace ae::app {

BezelFrogShow::BezelFrogShow(uint32_t seed) : frog(seed), thread_([this] { work(); }) {}

BezelFrogShow::~BezelFrogShow() {
    {
        const std::lock_guard lock(m_);
        stop_ = true;
    }
    changed_.notify_all();
    thread_.join();
    SDL_DestroyTexture(body.texture);
    SDL_DestroyTexture(fly.texture);
    for (SDL_Texture* t : prints_) SDL_DestroyTexture(t);
}

void BezelFrogShow::work() {
    std::unique_lock lock(m_);
    for (;;) {
        changed_.wait(lock, [this] { return stop_ || state_ == State::Asked; });
        if (stop_) return;
        lock.unlock(); // job_ and the pictures are this thread's until it is done
        body_.draw(job_.pose, job_.scale, job_.ox, job_.oy, job_.bezel, image_);
        body_.draw_fly(job_.pose, job_.scale, job_.ox, job_.oy, fly_image_);
        lock.lock();
        state_ = State::Done;
        changed_.notify_all();
    }
}

// The finished pictures, into the textures.
void BezelFrogShow::take(SDL_Renderer* r) {
    const auto lay = [&](const ae::FrogBody::Image& image, Layer& l) {
        l.shown = false;
        if (image.w <= 0 || image.h <= 0) return;
        if (!l.texture || l.texture->w < image.w || l.texture->h < image.h) {
            SDL_DestroyTexture(l.texture);
            l.texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, (image.w + 127) / 128 * 128, (image.h + 127) / 128 * 128);
            if (!l.texture) return;
            SDL_SetTextureBlendMode(l.texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        }
        SDL_SetTextureScaleMode(l.texture, job_.grown > 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        const SDL_Rect part{0, 0, image.w, image.h};
        if (!SDL_UpdateTexture(l.texture, &part, image.pixels.data(), image.w * 4)) return;
        l.from = {0, 0, float(image.w), float(image.h)};
        l.place = {float(image.x) * job_.grown, float(image.y) * job_.grown, float(image.w) * job_.grown, float(image.h) * job_.grown};
        l.shown = true;
    };
    lay(image_, body);
    lay(fly_image_, fly);
}

void BezelFrogShow::draw(SDL_Renderer* r, const Job& job, bool now) {
    std::unique_lock lock(m_);
    if (now) changed_.wait(lock, [this] { return state_ != State::Asked; });
    if (state_ == State::Done) {
        if (keep_ && !now) take(r);
        state_ = State::Idle;
    }
    if (state_ == State::Idle) {
        job_ = job;
        state_ = State::Asked;
        keep_ = true;
        changed_.notify_all();
    }
    if (now) {
        changed_.wait(lock, [this] { return state_ == State::Done; });
        take(r);
        state_ = State::Idle;
    }
}

SDL_Texture* BezelFrogShow::print(SDL_Renderer* r, int foot, float scale) {
    const int size = std::clamp(int(ae::FrogBody::kPrintMm * scale + 0.5f), 8, 512);
    if (size != prints_size_ || frog.kind() != prints_kind_) {
        for (SDL_Texture*& t : prints_) SDL_DestroyTexture(t), t = nullptr;
        prints_size_ = size;
        prints_kind_ = frog.kind();
    }
    SDL_Texture*& t = prints_[size_t(foot)];
    if (!t) {
        std::vector<uint32_t> pixels;
        ae::FrogBody::draw_print(prints_kind_, foot, size, pixels);
        t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, size, size);
        if (!t) return nullptr;
        SDL_UpdateTexture(t, nullptr, pixels.data(), size * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); // black: the same premultiplied or not
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    }
    return t;
}

namespace {
constexpr int kToneColumns = 153, kToneRows = 66; // 40 units of the bezel each way

// The bezel's colour round a place, as light.
std::array<float, 3> tone_at(const std::vector<uint32_t>& tones, float x, float y) {
    if (tones.size() != size_t(kToneColumns * kToneRows)) return {0.05f, 0.05f, 0.05f};
    std::array<float, 3> sum{};
    const int cx = int(x / 40), cy = int(y / 40);
    for (int j = -3; j <= 3; ++j)
        for (int i = -3; i <= 3; ++i) {
            const uint32_t c = tones[size_t(std::clamp(cy + j, 0, kToneRows - 1) * kToneColumns + std::clamp(cx + i, 0, kToneColumns - 1))];
            for (int k = 0; k < 3; ++k) sum[size_t(k)] += std::pow(float(c >> (16 - 8 * k) & 255) / 255.0f, 2.2f) / 49.0f;
        }
    return sum;
}
} // namespace

void App::release_bezel_frog() {
    bezel_frog.reset();
    bezel_frog_met = false;
}

// The 21:9 bezel supplied for Frogger is there, not another drawing under its name.
bool App::frogger_road(const ae::Artwork::Options& o) const {
    if (!frogger() || o.view != "Frogger_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    return std::fabs(all.w - 6123.0f) <= 1.0f && std::fabs(all.h - 2624.0f) <= 1.0f;
}

void App::tell_bezel_frog(const ae::Frogger::Events& ev) {
    if (!bezel_frog) return;
    if (ev.death) {
        // Where the game's frog is, on the bezel (the screen: 2288, 274, 1584 x 2112).
        const auto& played = static_cast<const ae::Frogger&>(*seen_board);
        bezel_frog->frog.scare(2288 + (float(played.peek(0x8044)) + 8) / 224 * 1584, 274 + (float(played.peek(0x8047)) + 8) / 256 * 2112);
    } else if (ev.homes || ev.level) {
        bezel_frog->frog.cheer(ev.level ? 3 : 1);
    }
}

// The bezel's, also that of the frogs that got home. Without one there, the
// green frog, the nearest to the game's.
ae::FrogKind App::frog_kind() {
    if (settings.fr_frog != 1) return settings.fr_frog >= 2 ? ae::FrogKind(settings.fr_frog - 2) : ae::FrogKind::Green;
    // The same one until Frogger is opened again, whatever is shown meanwhile;
    // then another than the last.
    if (!bezel_frog_met) {
        const uint32_t n = uint32_t(ae::kFrogKinds), chance = ae::spider::scramble(uint32_t(SDL_GetTicksNS() >> 10) | 1u);
        bezel_frog_kind = int(bezel_frog_kind < 0 ? chance % n : (uint32_t(bezel_frog_kind) + 1 + chance % (n - 1)) % n);
        bezel_frog_met = true;
    }
    return ae::FrogKind(bezel_frog_kind);
}

void App::draw_bezel_frog(const SDL_FRect& region, const ae::Artwork::Options& o) {
    if (settings.fr_frog == 0 || !frogger_road(o)) {
        bezel_frog.reset();
        return;
    }
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    if (!bezel_frog) {
        const uint32_t seed = uint32_t(SDL_GetTicksNS() >> 10) | 1u;
        bezel_frog = std::make_unique<BezelFrogShow>(seed);
    }
    BezelFrogShow& show = *bezel_frog;
    show.frog.want(frog_kind());

    // The hole in the road, the screen at its bottom, and what the window shows.
    const SDL_FRect hole{2185, 157, 1787, 2346};
    const auto all = ae::layout::extent(*artwork.view(o.view), {});
    ae::BezelFrog::Area area;
    area.left = std::max(0.0f, (region.x - at.origin.x) / at.scale);
    area.top = std::max(0.0f, (region.y - at.origin.y) / at.scale);
    area.right = std::min(all.w, (region.x + region.w - at.origin.x) / at.scale);
    area.bottom = std::min(all.h, (region.y + region.h - at.origin.y) / at.scale);
    area.hole_left = hole.x;
    area.hole_right = hole.x + hole.w;
    area.water = {{{1064, 1188}, {1562, 477}, {472, 2017}}}; // the puddles drawn there
    const double now = seconds(), gone = now - show.stepped;
    show.frog.step(show.stepped < 0 || gone < 0 || gone > 0.5 ? 0.0f : float(gone), area);
    show.stepped = now;
    if (!show.frog.visible()) {
        show.hide();
        return;
    }

    if (show.tones_of != artwork.path()) {
        show.tones = artwork.tones(renderer, region, o, {0, 0, all.w, all.h}, kToneColumns, kToneRows);
        show.tones_of = artwork.path();
    }
    BezelFrogShow::Job job;
    job.pose = show.frog.pose();
    const float units = ae::frog_build(job.pose.kind).units, scale = at.scale * units;
    // On a 4K screen it is drawn a little smaller than it is shown, to keep up.
    if (!filming()) job.grown = std::max(1.0f, scale / 3.0f);
    job.scale = scale / job.grown;
    job.ox = at.origin.x / job.grown;
    job.oy = at.origin.y / job.grown;
    job.bezel = tone_at(show.tones, job.pose.at.x * units, job.pose.at.y * units);
    show.draw(renderer, job, filming());

    // On the four sides of the screen, never over it.
    const float x0 = region.x, y0 = region.y, x3 = region.x + region.w, y3 = region.y + region.h;
    const float x1 = std::clamp(at.origin.x + hole.x * at.scale, x0, x3), x2 = std::clamp(at.origin.x + (hole.x + hole.w) * at.scale, x0, x3);
    const float y1 = std::clamp(at.origin.y + hole.y * at.scale, y0, y3), y2 = std::clamp(at.origin.y + (hole.y + hole.h) * at.scale, y0, y3);
    const auto within = [&](float left, float top, float right, float bottom) {
        const SDL_Rect clip{int(std::ceil(left)), int(std::ceil(top)), int(std::floor(right)) - int(std::ceil(left)), int(std::floor(bottom)) - int(std::ceil(top))};
        if (clip.w <= 0 || clip.h <= 0) return;
        SDL_FRect part;
        SDL_RectToFRect(&clip, &part);
        SDL_SetRenderClipRect(renderer, &clip);
        for (const auto& p : show.frog.prints()) {
            const float size = ae::FrogBody::kPrintMm * scale;
            const SDL_FRect to{at.origin.x + p.at.x * scale - size / 2, at.origin.y + p.at.y * scale - size / 2, size, size};
            if (!SDL_HasRectIntersectionFloat(&part, &to)) continue;
            SDL_Texture* t = show.print(renderer, p.foot, scale);
            if (!t) continue;
            SDL_SetTextureAlphaModFloat(t, std::clamp(p.wet * (1 - p.age), 0.0f, 1.0f));
            SDL_RenderTextureRotated(renderer, t, nullptr, &to, double(p.way) * 180.0 / 3.14159265, nullptr, SDL_FLIP_NONE);
        }
        for (const auto* l : {&show.body, &show.fly})
            if (l->shown && SDL_HasRectIntersectionFloat(&part, &l->place)) SDL_RenderTexture(renderer, l->texture, &l->from, &l->place);
    };
    within(x0, y0, x1, y3);
    within(x2, y0, x3, y3);
    within(std::ceil(x1), y0, std::floor(x2), y1);
    within(std::ceil(x1), y2, std::floor(x2), y3);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
