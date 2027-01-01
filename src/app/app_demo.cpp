#include "app.h"

// Live demos on the game selector: once the row has come to rest, the game in
// the middle shows its own attract mode (core/attract_demo.h) in its picture.
// While the row moves nothing is emulated and nothing is uploaded.

namespace ae::app {

void App::release_demo() {
    if (demo_running) demo->stop();
    demo_running = demo_frame = false;
    demo_alpha = 0.0f;
    demo_card = -1;
    sel_rest_at = 0;
    for (SDL_Texture** t : {&demo_native, &demo_glow, &demo_sharp, &demo_picture}) {
        if (*t) SDL_DestroyTexture(*t);
        *t = nullptr;
    }
}

void App::start_demo(int card, int w, int h) {
    const ae::GameEntry& g = ae::game_catalogue()[size_t(card)];
    if (!demo) demo = std::make_unique<ae::AttractDemo>([] { SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW); });
    ae::AttractDemo::Request r;
    r.game = &g;
    r.rom = sel_roms[size_t(card)];
    r.language = settings.shown_game_language();
    r.own_texts = settings.profile == ae::ProfileOriginal;
    if (g.info == &ae::Machine::kInfo) {
        r.colour_map.resize(size_t(W) * size_t(H));
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) r.colour_map[size_t(y) * W + size_t(x)] = palette_color(settings.shown_palette(), x, y);
    }
    r.vector_height = std::min(h, w * g.info->height / g.info->width);
    r.vector_glow = float(settings.vector_glow) * 0.07f;
    r.vector_colors = settings.ast_colors;
    r.varied_rocks = settings.ast_rocks;
    const std::string_view id = g.info->id;
    const bool fr = settings.shown_game_language() == ae::GlFr && id != "gorf" && id != "spiders" && id != "shollow" && id != "defender"; // these translate it
    r.start1 = prompt_label(ae::Action::Start1, ae::JoyRole::Start1, fr);
    r.start2 = prompt_label(ae::Action::Start2, ae::JoyRole::Start2, fr);
    demo->start(std::move(r));
    demo_hz = g.info->refresh_hz;
    demo_due = 0.0;
    demo_running = true;
    demo_frame = false;
    if (demo_card != card) demo_alpha = 0.0f;
    demo_card = card;
}

void App::step_demo(int w, int h) {
    const uint64_t now = SDL_GetTicksNS();
    const float dt = demo_step_at ? std::min(0.1f, float(now - demo_step_at) * 1e-9f) : 0.0f;
    demo_step_at = now;

    const bool rest = sel_speed == 0.0f && sel_pos == float(sel_target);
    if (!rest) {
        sel_rest_at = 0;
        if (demo_running) demo->stop();
        demo_running = demo_frame = false;
    } else if (!sel_rest_at) {
        sel_rest_at = now;
    }
    const bool rom = last_card < int(sel_roms.size()) && !sel_roms[size_t(last_card)].empty();
    if (rest && !demo_running && rom && now - sel_rest_at > 250'000'000ull) start_demo(last_card, w, h);

    if (demo_running) {
        // How many of the game's frames this refresh is worth: counted in
        // refreshes, not in measured time, whose noise would make it stutter;
        // a display within 2 % of the game's rate shows one frame each time.
        double frames = double(dt) * demo_hz;
        if (vsync && pacer.refresh > 0.0f) {
            const double refreshes = std::max(1.0, std::round(double(dt) * double(pacer.refresh)));
            double per = demo_hz / double(pacer.refresh);
            const double n = std::max(1.0, std::round(1.0 / per));
            if (std::abs(per * n - 1.0) < 0.02) per = 1.0 / n;
            frames = refreshes * per;
        }
        demo_due = demo_frame ? std::min(demo_due + frames, 3.0) : 1.0;
        bool fresh = false;
        while (demo_due > 0.9999 && demo->take(demo_data)) {
            demo_due -= 1.0;
            fresh = true;
        }
        demo_due = std::min(demo_due, 1.0); // late: the time is dropped, not caught up
        if (fresh) {
            if (!demo_frame) SDL_Log("DEMO %s", ae::game_catalogue()[size_t(demo_card)].info->id);
            demo_frame = compose_demo(w, h, true);
        }
    }
    // The size of the window changed under a picture still shown.
    if (demo_alpha > 0.0f && (demo_w != w || demo_h != h) && demo_data.w) compose_demo(w, h, false);
    demo_alpha = std::clamp(demo_alpha + (demo_frame ? dt / 0.5f : -dt / 0.25f), 0.0f, 1.0f);
}

bool App::compose_demo(int w, int h, bool upload) {
    const ae::AttractDemo::Frame& f = demo_data;
    auto texture_of = [this](SDL_Texture*& t, SDL_TextureAccess access, int tw, int th, SDL_ScaleMode scale) {
        if (t && (t->w != tw || t->h != th)) {
            SDL_DestroyTexture(t);
            t = nullptr;
        }
        if (t) return true;
        t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, access, tw, th);
        if (!t) return false;
        SDL_SetTextureScaleMode(t, scale);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        return true;
    };
    constexpr int kGlow = ae::AttractDemo::kGlow;
    const float scale = std::min(float(w) / float(f.w), float(h) / float(f.h));
    // Whole pixels first, then down to size: even and sharp at any scale.
    const int k = std::clamp(int(std::ceil(scale - 0.01f)), 1, 6);
    const bool had = demo_native && demo_glow;
    if (!texture_of(demo_native, SDL_TEXTUREACCESS_STREAMING, f.w, f.h, k > 1 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR) ||
        !texture_of(demo_glow, SDL_TEXTUREACCESS_STREAMING, kGlow, kGlow, SDL_SCALEMODE_LINEAR) ||
        !texture_of(demo_picture, SDL_TEXTUREACCESS_TARGET, w, h, SDL_SCALEMODE_LINEAR) ||
        (k > 1 && !texture_of(demo_sharp, SDL_TEXTUREACCESS_TARGET, f.w * k, f.h * k, SDL_SCALEMODE_LINEAR)))
        return false;
    SDL_SetTextureScaleMode(demo_native, k > 1 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(demo_picture, SDL_BLENDMODE_BLEND); // the only one that fades
    demo_w = w;
    demo_h = h;
    if (upload || !had) {
        SDL_UpdateTexture(demo_native, nullptr, f.pixels.data(), f.w * int(sizeof(uint32_t)));
        SDL_UpdateTexture(demo_glow, nullptr, f.glow.data(), kGlow * int(sizeof(uint32_t)));
    }
    SDL_Texture* before = SDL_GetRenderTarget(renderer); // the canvas of a vertical screen
    SDL_Texture* sheet = demo_native;
    if (k > 1) {
        SDL_SetRenderTarget(renderer, demo_sharp);
        SDL_RenderTexture(renderer, demo_native, nullptr, nullptr);
        sheet = demo_sharp;
    }
    SDL_SetRenderTarget(renderer, demo_picture);
    SDL_SetTextureColorMod(demo_glow, 150, 150, 150);
    SDL_RenderTexture(renderer, demo_glow, nullptr, nullptr);
    const float gw = std::round(float(f.w) * scale), gh = std::round(float(f.h) * scale);
    const SDL_FRect dst{std::floor((float(w) - gw) / 2), std::floor((float(h) - gh) / 2), gw, gh};
    SDL_RenderTexture(renderer, sheet, nullptr, &dst);
    SDL_SetRenderTarget(renderer, before);
    return true;
}

} // namespace ae::app
