// Menu themes: every colour, font, size and shape the side panel uses.
//
// A theme is pure data. The drawing code (ui.cpp, main.cpp) only reads it,
// so a new theme is one entry in theme.cpp: no drawing code to touch unless
// it needs a decor style that does not exist yet (Backdrop, Emblem,
// FocusMark below are the hooks for that).
//
// Sizes are in pixels at 1080p; the menu scales them with the window.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace ae {

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    SDL_FColor f() const { return {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f}; }
    Color alpha(float k) const { return {r, g, b, uint8_t(std::min(255.0f, a * k))}; }
    Color with_alpha(uint8_t na) const { return {r, g, b, na}; }
};

// "#rrggbb" or "#rrggbbaa".
Color hex(const char* s);

// Fonts embedded in the executable (assets/fonts, SIL OFL 1.1).
enum class FontFile { Orbitron, Rajdhani, Bebas, Teko, PressStart, Count };

// Animated background behind the panel and the game.
enum class Backdrop {
    Radial, // radial glow, slowly turning rays, scrolling line screen
};

// The small emblem before the name in the panel header.
enum class Emblem {
    Diamonds, // three nested diamonds, the outer one pulsing
};

// How the focused button stands out, on top of its focus colours.
enum class FocusMark {
    Glow, // a pulsing halo around the button
};

struct ThemeShape {
    float skew = 0.0f;           // button slant, as a fraction of the height
    float button_corner = 0.0f;  // cut corners on buttons (0: square)
    float panel_corner = 0.0f;   // cut corners on the panel, boxes and dialogs
    float border = 2.0f;         // panel and button border width
    float box_border = 1.5f;     // border of the small boxes (score, initials)
    float glow = 5.0f;           // focus halo width
    float shadow_offset = 0.0f;  // title and button drop shadow (0: none)
};

struct ThemeType {
    FontFile title_font = FontFile::Orbitron, body_font = FontFile::Rajdhani, score_font = FontFile::Rajdhani;
    float title_px = 50, heading_px = 30, body_px = 33, small_px = 26, score_px = 46;
    bool upper = true;           // labels in capitals
    const char* subtitle = "E N H A N C E D"; // under "Arcade" in the header
};

struct ThemeDecor {
    Backdrop backdrop = Backdrop::Radial;
    Emblem emblem = Emblem::Diamonds;
    FocusMark focus = FocusMark::Glow;
    int rays = 14;               // Radial: number of rays (0: none)
    float line_step = 7.0f;      // Radial: line screen pitch (0: none)
    float line_speed = 18.0f;    // Radial: line screen scroll, pixels per second
};

struct Theme {
    const char* id;              // saved in settings.ini: never rename one
    const char* name_fr;
    const char* name_en;

    // Colours.
    Color backdrop_center, backdrop_mid, backdrop_edge, rays, halftone;
    Color panel, panel_border;
    Color button_top, button_bottom, button_border, button_text, hover_border;
    Color focus_top, focus_bottom, focus_border, focus_text, focus_glow;
    Color title, title_shadow, text, muted, accent, danger, success, bar_line, field_dim;

    ThemeShape shape;
    ThemeType type;
    ThemeDecor decor;

    const char* name(bool french) const { return french ? name_fr : name_en; }
};

int theme_count();
const Theme& theme(int index);                 // clamped to the valid range
int theme_index(std::string_view id);          // 0 when unknown

} // namespace ae
