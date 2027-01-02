#include "app.h"

// The screen: which one shows the window, fullscreen, and the vertical
// screen (tate).
//
// A screen turned on its side is still a wide one for a system that was not
// told: the whole interface is then drawn upright on a canvas as tall as the
// window is wide, and the canvas is copied onto the window with a quarter
// turn. A system that turns the picture itself already gives a tall window:
// nothing is turned a second time.

namespace ae::app {

std::vector<SDL_DisplayID> App::displays() {
    int n = 0;
    std::vector<SDL_DisplayID> list;
    if (SDL_DisplayID* ids = SDL_GetDisplays(&n)) {
        list.assign(ids, ids + n);
        SDL_free(ids);
    }
    return list;
}

std::string App::display_name(SDL_DisplayID id) {
    const char* name = SDL_GetDisplayName(id);
    return name && *name ? name : "?";
}

// 16:9 on a wide screen, 9:16 on an upright one, within the usable area.
void App::default_window_size(SDL_DisplayID id, int& w, int& h) {
    SDL_Rect usable;
    if (!SDL_GetDisplayUsableBounds(id, &usable)) return;
    const int along = usable.h > usable.w ? 9 : 16, down = 25 - along;
    h = std::max(540, int(float(usable.h) * 0.82f));
    w = h * along / down;
    if (w > int(float(usable.w) * 0.95f)) {
        w = int(float(usable.w) * 0.95f);
        h = w * down / along;
    }
}

// The number alone may name another screen once one is unplugged, the name
// alone cannot tell two screens of the same model apart.
SDL_DisplayID App::chosen_display() const {
    if (settings.display_name.empty()) return 0;
    const auto list = displays();
    const size_t i = size_t(settings.display - 1);
    if (i < list.size() && display_name(list[i]) == settings.display_name) return list[i];
    for (SDL_DisplayID id : list)
        if (display_name(id) == settings.display_name) return id;
    return 0;
}

void App::move_to_display(SDL_DisplayID id) {
    if (!id) return;
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    if (!(flags & SDL_WINDOW_FULLSCREEN)) {
        if (flags & SDL_WINDOW_MAXIMIZED) {
            SDL_RestoreWindow(window); // a maximized window cannot be moved
            SDL_SyncWindow(window);
        }
        int w = 0, h = 0;
        SDL_Rect usable;
        SDL_GetWindowSize(window, &w, &h);
        if (SDL_GetDisplayUsableBounds(id, &usable) && (w > usable.w || h > usable.h)) {
            default_window_size(id, w, h);
            SDL_SetWindowSize(window, w, h);
        }
    }
    const int at = int(SDL_WINDOWPOS_CENTERED_DISPLAY(id));
    if (!SDL_SetWindowPosition(window, at, at)) SDL_Log("display: %s", SDL_GetError());
    SDL_SyncWindow(window);
    configure_pacing(); // another refresh rate, perhaps
}

void App::cycle_display(int dir) {
    const auto list = displays();
    if (list.size() < 2) return;
    const int n = int(list.size());
    const auto at = std::find(list.begin(), list.end(), SDL_GetDisplayForWindow(window));
    const int i = at == list.end() ? 0 : (int(at - list.begin()) + (dir < 0 ? n - 1 : 1)) % n;
    settings.display = i + 1;
    settings.display_name = display_name(list[size_t(i)]);
    SDL_Log("display: %d, %s", settings.display, settings.display_name.c_str());
    move_to_display(list[size_t(i)]);
}

// A screen plugged in, unplugged or turned. The chosen one coming back takes
// the fullscreen picture again.
void App::displays_changed() {
    const SDL_DisplayID id = chosen_display();
    if (settings.fullscreen && id && id != SDL_GetDisplayForWindow(window)) move_to_display(id);
    else configure_pacing();
}

std::string App::display_label() const {
    const auto list = displays();
    const SDL_DisplayID id = SDL_GetDisplayForWindow(window);
    const auto at = std::find(list.begin(), list.end(), id);
    const std::string name = display_name(id);
    return at == list.end() ? name : std::to_string(at - list.begin() + 1) + " · " + name;
}

void App::set_fullscreen(bool on) {
    settings.fullscreen = on;
    const SDL_DisplayID id = SDL_GetDisplayForWindow(window);
    SDL_SetWindowFullscreen(window, on);
    if (on) return;
    // The window goes back where it was before: perhaps on another screen
    // than the one chosen since.
    SDL_SyncWindow(window);
    if (SDL_GetDisplayForWindow(window) != id) move_to_display(id);
}

int App::canvas_turn() const {
    if (!settings.tate || screen_portrait) return 0;
    return settings.tate == 1 ? -90 : 90; // against the way the screen was turned
}

void App::begin_frame() {
    int w = 0, h = 0;
    shown_turn = canvas_turn();
    if (shown_turn) SDL_GetCurrentRenderOutputSize(renderer, &w, &h);
    if (tate_canvas && (!shown_turn || canvas_w != h || canvas_h != w)) {
        SDL_DestroyTexture(tate_canvas);
        tate_canvas = nullptr;
    }
    if (!shown_turn) return;
    if (!tate_canvas) {
        tate_canvas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, h, w);
        canvas_w = h;
        canvas_h = w;
        if (tate_canvas) {
            SDL_SetTextureBlendMode(tate_canvas, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(tate_canvas, SDL_SCALEMODE_NEAREST); // one pixel for one pixel
        }
    }
    if (!tate_canvas || !SDL_SetRenderTarget(renderer, tate_canvas)) {
        SDL_Log("vertical screen: %s", SDL_GetError());
        shown_turn = 0;
    }
}

void App::present_frame() {
    if (shown_turn) {
        SDL_SetRenderTarget(renderer, nullptr);
        // Centred on the window, then turned about its centre.
        const float w = float(canvas_w), h = float(canvas_h);
        const SDL_FRect dst{(h - w) / 2, (w - h) / 2, w, h};
        SDL_RenderTextureRotated(renderer, tate_canvas, nullptr, &dst, double(shown_turn), nullptr, SDL_FLIP_NONE);
    }
    const bool timed = hands_at && late_on();
    const bool sync = timed && late.sync();
    if (sync) {
        SDL_FlushRenderer(renderer);
        gl_finish(); // the picture is ready
    }
    const uint64_t ready = SDL_GetTicksNS();
    SDL_RenderPresent(renderer);
    if (sync) gl_finish(); // and handed to the screen, not to the driver's queue
    if (timed) {
        const uint64_t period = uint64_t(1e9 / double(pacer.refresh));
        const bool missed = perf.last_present && SDL_GetTicksNS() - perf.last_present > period * 3 / 2;
        late.shown(ready - hands_at, missed, period);
    }
}

SDL_FPoint App::to_canvas(float x, float y) const {
    if (shown_turn > 0) return {y, float(canvas_h) - x};
    if (shown_turn < 0) return {float(canvas_w) - y, x};
    return {x, y};
}

} // namespace ae::app
