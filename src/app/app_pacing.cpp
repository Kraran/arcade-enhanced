#include "app.h"

// Pacing: how the board's frames follow the display refresh.

namespace ae::app {

void App::configure_pacing() {
    float hz = 0.0f;
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    SDL_Rect bounds;
    screen_portrait = SDL_GetDisplayBounds(display, &bounds) && bounds.h > bounds.w;
    if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display))
        hz = mode->refresh_rate;
    pacer.configure(hz, vsync, settings.exact_sync, info().refresh_hz);
    SDL_Log("display %.2f Hz, vsync %s, %s", hz, vsync ? "on" : "off",
            pacer.locked ? "locked to display" : "timer at the board's rate");
}

} // namespace ae::app
