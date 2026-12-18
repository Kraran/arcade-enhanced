#include "app.h"

// Messages: the short on-screen notice, and the menu sounds.

namespace ae::app {

void App::notify(const std::string& text) {
    osd = text;
    if (!test_lines.empty()) SDL_Log("NOTIFY %s", text.c_str());
    osd_until = SDL_GetTicksNS() + 2'500'000'000ull;
}

void App::beep(UiSound::Kind k) {
    if (settings.ui_sounds && !settings.muted) ui_sound.play(k, float(settings.volume) / 100.0f);
}

} // namespace ae::app
