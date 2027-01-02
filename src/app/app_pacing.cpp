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
    // Tests: AE_DISPLAY_HZ=N, for a display that does not tell its rate.
    if (const char* given = SDL_getenv("AE_DISPLAY_HZ")) hz = float(SDL_atof(given));
    late.reset();
    pacer.configure(hz, vsync, settings.exact_sync, info().refresh_hz);
    SDL_Log("display %.2f Hz, vsync %s, %s", hz, vsync ? "on" : "off",
            pacer.locked ? "locked to display" : "timer at the board's rate");
}

void App::wait_for_hands(bool playing) {
    late_ms = 0.0;
    hands_at = 0;
    if (!playing || !vsync) return;
    const uint64_t ns = late_on()           ? late.delay(uint64_t(1e9 / double(pacer.refresh)))
                        : !settings.low_lag ? uint64_t(settings.frame_delay_ms) * 1'000'000ull
                                            : 0;
    if (ns > 0) SDL_DelayPrecise(ns);
    late_ms = double(ns) * 1e-6;
    hands_at = SDL_GetTicksNS();
}

} // namespace ae::app
