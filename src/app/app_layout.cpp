#include "app.h"

// Layout: where the game and the side panel go, and the panel sliding out of the way.

namespace ae::app {

void App::compute_layout() {
    update_menu_idle();
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
    Layout l;
    l.w = float(ow);
    l.h = float(oh);
    l.side = l.w / std::max(1.0f, l.h) >= 1.2f;
    float u = l.side ? std::min(l.w / 1920.0f, l.h / 1080.0f) : std::min(l.w / 1080.0f, l.h / 1920.0f);
    ui.configure(settings.theme, u);
    const float m = ui.px(22);
    SDL_FRect region;
    if (filming()) {
        // A video: the game and what surrounds it, without the panel.
        const float e = game_started && artwork_active() ? 0.0f : m;
        region = {e, e, l.w - 2 * e, l.h - 2 * e};
    } else if (l.side) {
        float pw = std::min(ui.px(660), l.w * 0.46f);
        SDL_FRect panel{settings.menu_left ? m : l.w - pw - m, m, pw, l.h - 2 * m};
        region = {settings.menu_left ? pw + 2 * m : m, m, l.w - pw - 3 * m, l.h - 2 * m};
        // Auto-hide: the panel slides out past its edge and the game (or its
        // artwork, then edge to edge) grows into the whole window.
        step_panel_slide(l, panel);
        const float kp = panel_ease(panel_slide), kr = panel_ease(region_slide);
        const float hidden_x = settings.menu_left ? -pw - m : l.w + m;
        panel.x = hidden_x + (panel.x - hidden_x) * kp;
        if (kr < 1.0f) {
            const float e = (game_started && artwork_active()) ? 0.0f : m;
            const SDL_FRect full{e, e, l.w - 2 * e, l.h - 2 * e};
            region = {full.x + (region.x - full.x) * kr, full.y + (region.y - full.y) * kr,
                      full.w + (region.w - full.w) * kr, full.h + (region.h - full.h) * kr};
        }
        l.panel = panel;
    } else {
        float pw = std::min(l.w - 2 * m, ui.px(720));
        l.panel = {(l.w - pw) / 2, m, pw, l.h - 2 * m};
        region = {0, 0, l.w, l.h};
    }
    l.region = region;
    const float pw = float(pic_w()), ph = float(pic_h());
    // Without artwork the game sits on a monitor's glass, a bit wider
    // and taller than the picture, with round corners. On a vertical screen
    // the picture takes the whole width, as on the cabinet.
    const bool glass = l.side && !(game_started && artwork_active());
    const float mx = glass ? kGlassSide * pw : 0.0f, my = glass ? kGlassTop * ph : 0.0f;
    float fit = std::min(region.w / (pw + 2 * mx), region.h / (ph + 2 * my));
    float scale = fit;
    if (settings.integer_scale && fit >= 1.0f) scale = std::floor(fit);
    float gw = std::floor(pw * scale), gh = std::floor(ph * scale);
    l.game = {std::floor(region.x + (region.w - gw) / 2), std::floor(region.y + (region.h - gh) / 2), gw, gh};
    const float sx = std::floor(mx * scale), sy = std::floor(my * scale);
    l.screen = {l.game.x - sx, l.game.y - sy, gw + 2 * sx, gh + 2 * sy};
    layout = l;
}

bool App::panel_needed() const { return panel_wanted() && !menu_folded; }

bool App::panel_wanted() const {
    if (!settings.menu_autohide || in_menu || paused || confirm || initials) return true;
    if (replaying()) return false;
    return !(game_running() || launcher.busy());
}

void App::update_menu_idle() {
    const uint64_t now = SDL_GetTicksNS();
    const bool answer = confirm || about || initials || slider_drag || capture_key_for || capture_button_for || capture_joy_for;
    if (!settings.menu_autohide || !game_started || selecting || filming() || answer || !panel_wanted()) {
        menu_folded = false;
        menu_action_at = now;
    } else if (now - menu_action_at >= kMenuIdleNs) {
        menu_folded = true;
    }
}

bool App::menu_action() {
    menu_action_at = SDL_GetTicksNS();
    if (!menu_folded) return false;
    menu_folded = false;
    // A direction that brings the menu back waits for its release.
    pad_dir_prev = controller_direction();
    pad_dir_latched = true;
    return in_menu;
}

bool App::pause_title_shown() const {
    return in_menu ? menu_folded && game_in_progress() : paused && !replaying();
}

bool App::panel_peeked(const Layout& l, const SDL_FRect& panel) {
    const float edge = std::max(2.0f, ui.px(6));
    const float m = panel.y; // the margin around the panel
    if (mouse_x < 0.0f) panel_peek = false;
    else if (settings.menu_left ? mouse_x <= edge : mouse_x >= l.w - edge) panel_peek = true;
    else if (settings.menu_left ? mouse_x > panel.x + panel.w + m : mouse_x < panel.x - m) panel_peek = false;
    return panel_peek;
}

void App::step_panel_slide(const Layout& l, const SDL_FRect& panel) {
    const uint64_t now = SDL_GetTicksNS();
    const float dt = panel_slide_at ? std::min(0.1f, float(now - panel_slide_at) * 1e-9f) : 1.0f;
    panel_slide_at = now;
    constexpr float kSlideSeconds = 0.45f;
    const float step = dt / kSlideSeconds;
    auto move = [step](float& v, bool out) { v = out ? std::min(1.0f, v + step) : std::max(0.0f, v - step); };
    const bool needed = panel_needed();
    if (needed) panel_peek = false;
    move(panel_slide, needed || (!menu_folded && panel_peeked(l, panel)));
    move(region_slide, needed);
}

float App::panel_ease(float t) { return t * t * (3.0f - 2.0f * t); }

bool App::panel_hidden() const { return layout.side && panel_slide <= 0.0f; }

} // namespace ae::app
