#include "app.h"

// Spiders: the lifelike spider that walks on the supplied 21:9 bezel. Only
// there, only on the part the window shows, and never over the game.

namespace ae::app {

BezelSpiderShow::BezelSpiderShow(uint32_t seed) : spider(seed), thread_([this] { work(); }) {}

BezelSpiderShow::~BezelSpiderShow() {
    {
        const std::lock_guard lock(m_);
        stop_ = true;
    }
    changed_.notify_all();
    thread_.join();
    SDL_DestroyTexture(texture);
}

void BezelSpiderShow::work() {
    std::unique_lock lock(m_);
    for (;;) {
        changed_.wait(lock, [this] { return stop_ || state_ == State::Asked; });
        if (stop_) return;
        lock.unlock(); // job_ and image_ are this thread's until it is done
        body_.draw(job_.pose, job_.scale, job_.ox, job_.oy, job_.light, image_);
        lock.lock();
        state_ = State::Done;
        changed_.notify_all();
    }
}

// The finished picture, into the texture.
bool BezelSpiderShow::take(SDL_Renderer* r) {
    if (image_.w <= 0 || image_.h <= 0) return false;
    if (!texture || texture->w < image_.w || texture->h < image_.h) {
        SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, (image_.w + 127) / 128 * 128, (image_.h + 127) / 128 * 128);
        if (!texture) return false;
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    }
    const SDL_Rect part{0, 0, image_.w, image_.h};
    if (!SDL_UpdateTexture(texture, &part, image_.pixels.data(), image_.w * 4)) return false;
    place = {float(image_.x), float(image_.y), float(image_.w), float(image_.h)};
    return true;
}

void BezelSpiderShow::draw(SDL_Renderer* r, const Job& job, bool now) {
    std::unique_lock lock(m_);
    if (now) changed_.wait(lock, [this] { return state_ != State::Asked; });
    if (state_ == State::Done) {
        if (keep_ && !now) shown = take(r);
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
        shown = take(r);
        state_ = State::Idle;
    }
}

namespace {
constexpr int kToneColumns = 217, kToneRows = 93; // 40 units of the bezel each way

// The bezel's colour round a place, as light.
std::array<float, 3> tone_at(const std::vector<uint32_t>& tones, float x, float y) {
    std::array<float, 3> sum{};
    if (tones.size() != size_t(kToneColumns * kToneRows)) return {0.05f, 0.05f, 0.05f};
    const int cx = int(x / 40), cy = int(y / 40);
    for (int j = -3; j <= 3; ++j)
        for (int i = -3; i <= 3; ++i) {
            const uint32_t c = tones[size_t(std::clamp(cy + j, 0, kToneRows - 1) * kToneColumns + std::clamp(cx + i, 0, kToneColumns - 1))];
            for (int k = 0; k < 3; ++k) sum[size_t(k)] += std::pow(float(c >> (16 - 8 * k) & 255) / 255.0f, 2.2f) / 49.0f;
        }
    return sum;
}
} // namespace

void App::release_bezel_spider() {
    bezel_spider.reset();
    bezel_spider_met = false;
}

void App::draw_bezel_spider(const SDL_FRect& region, const ae::Artwork::Options& o) {
    if (settings.sp_spider == 0 || !spiders_corridor(o)) {
        bezel_spider.reset();
        return;
    }
    const auto& at = artwork.placing();
    if (at.scale <= 0.0f) return;
    if (!bezel_spider) {
        const uint32_t seed = uint32_t(SDL_GetTicksNS() >> 10) | 1u;
        bezel_spider = std::make_unique<BezelSpiderShow>(seed);
        // The same one until Spiders is opened again, whatever is shown meanwhile;
        // then another than the last.
        if (!bezel_spider_met) {
            const uint32_t n = uint32_t(ae::kSpiderKinds), chance = ae::spider::scramble(seed);
            bezel_spider_kind = int(bezel_spider_kind < 0 ? chance % n : (uint32_t(bezel_spider_kind) + 1 + chance % (n - 1)) % n);
            bezel_spider_met = true;
        }
    }
    BezelSpiderShow& show = *bezel_spider;
    show.spider.want(ae::SpiderKind(settings.sp_spider >= 2 ? settings.sp_spider - 2 : bezel_spider_kind));

    // The recess the screen is in (tools/relief_spiders.py), and what the window shows.
    const SDL_FRect hole{3246, 666, 2208, 2812};
    const auto all = ae::layout::extent(*artwork.view(o.view), {});
    ae::BezelSpider::Area area;
    area.left = std::max(0.0f, (region.x - at.origin.x) / at.scale);
    area.top = std::max(0.0f, (region.y - at.origin.y) / at.scale);
    area.right = std::min(all.w, (region.x + region.w - at.origin.x) / at.scale);
    area.bottom = std::min(all.h, (region.y + region.h - at.origin.y) / at.scale);
    area.hole_left = hole.x;
    area.hole_right = hole.x + hole.w;
    // What it feels of the game: the explosions' light on the bezel, the web's alarm.
    {
        const ae::layout::Rect glass = artwork.view(o.view)->screen;
        const float units = ae::spider_build(show.spider.kind()).units, kx = float(pic_w()) / glass.w, ky = float(pic_h()) / glass.h;
        const ae::spider::Vec it = show.spider.pose().at;
        float x = 0, y = 0;
        const float glare = ae::SpidersFx::alarming(spiders_fx.glows(display_time()), (it.x * units - glass.x) * kx, (it.y * units - glass.y) * ky, x, y);
        show.spider.feel(glare, glass.x + x / kx, glass.y + y / ky, settings.sp_web_alert ? web_alarm.alert() : 0.0f);
    }
    const double now = seconds(), gone = now - show.stepped;
    show.spider.step(show.stepped < 0 || gone < 0 || gone > 0.5 ? 0.0f : float(gone), area);
    show.stepped = now;
    if (!show.spider.visible()) {
        show.hide();
        return;
    }

    if (show.tones_of != artwork.path()) {
        show.tones = artwork.tones(renderer, region, o, {0, 0, all.w, all.h}, kToneColumns, kToneRows);
        show.tones_of = artwork.path();
    }
    BezelSpiderShow::Job job;
    job.pose = show.spider.pose();
    const float units = ae::spider_build(job.pose.kind).units;
    const float x = job.pose.at.x * units, y = job.pose.at.y * units;
    job.scale = at.scale * units;
    job.ox = at.origin.x;
    job.oy = at.origin.y;
    job.light.bezel = tone_at(show.tones, x, y);
    // The corridor's walls get darker towards the screen.
    job.light.level = 0.8f + 0.2f * std::clamp((std::fabs(x - (hole.x + hole.w / 2)) - 1425.0f) / 900.0f, 0.0f, 1.0f);
    show.draw(renderer, job, filming());
    if (!show.shown || !show.texture) return;

    // On the four sides of the recess, never over it.
    const float x0 = region.x, y0 = region.y, x3 = region.x + region.w, y3 = region.y + region.h;
    const float x1 = std::clamp(at.origin.x + hole.x * at.scale, x0, x3), x2 = std::clamp(at.origin.x + (hole.x + hole.w) * at.scale, x0, x3);
    const float y1 = std::clamp(at.origin.y + hole.y * at.scale, y0, y3), y2 = std::clamp(at.origin.y + (hole.y + hole.h) * at.scale, y0, y3);
    const SDL_FRect from{0, 0, show.place.w, show.place.h};
    auto within = [&](float left, float top, float right, float bottom) {
        const SDL_Rect clip{int(std::ceil(left)), int(std::ceil(top)), int(std::floor(right)) - int(std::ceil(left)), int(std::floor(bottom)) - int(std::ceil(top))};
        const SDL_Rect to{int(show.place.x), int(show.place.y), int(show.place.w), int(show.place.h)};
        if (clip.w <= 0 || clip.h <= 0 || !SDL_HasRectIntersection(&clip, &to)) return;
        SDL_SetRenderClipRect(renderer, &clip);
        SDL_RenderTexture(renderer, show.texture, &from, &show.place);
    };
    within(x0, y0, x1, y3);
    within(x2, y0, x3, y3);
    within(std::ceil(x1), y0, std::floor(x2), y1);
    within(std::ceil(x1), y2, std::floor(x2), y3);
    SDL_SetRenderClipRect(renderer, nullptr);
}

} // namespace ae::app
