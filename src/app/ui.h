// Menu look: themes, fonts and drawing primitives for the side panel.
// Fonts are SIL OFL 1.1 (assets/fonts), embedded in the executable.
#pragma once

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>

namespace ae {

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    SDL_FColor f() const { return {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f}; }
    Color alpha(float k) const { return {r, g, b, uint8_t(std::min(255.0f, a * k))}; }
};

enum class FontFile { Orbitron, Rajdhani, Bebas, Teko, PressStart, Count };

struct Theme {
    const char* id;
    const char* name;
    Color backdrop_center, backdrop_mid, backdrop_edge, rays, halftone;
    Color panel, panel_border;
    Color button_top, button_bottom, button_border, button_text, hover_border;
    Color focus_top, focus_bottom, focus_border, focus_text, focus_glow;
    Color title, title_shadow, text, muted, accent, danger, success, bar_line, field_dim;
    float skew;          // button slant, as a fraction of the height
    float shadow_offset; // title and button drop shadow, in 1080p pixels
    FontFile title_font, body_font, score_font;
    float title_px, heading_px, body_px, small_px, score_px; // sizes at 1080p
    bool upper;          // labels in capitals
};

constexpr int kThemeCount = 3;
const Theme& theme(int index);

enum class Font { Title, Heading, Body, Small, Score, Count };
enum class Align { Left, Center, Right };

// What a hint or a binding shows: a keyboard key, a gamepad button or a
// joystick button (its number, counted from 1 as joystick panels do).
struct Glyph {
    enum Kind { None, Key, Button, DpadHorizontal, DpadVertical, Stick, JoyButton } kind = None;
    SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
    SDL_GamepadButton button = SDL_GAMEPAD_BUTTON_INVALID;
    int joy_button = -1; // from 0
};

enum class PadFamily { Xbox, PlayStation, PlayStation5, Nintendo };

// The family whose button names and glyphs a gamepad of this type shows.
PadFamily pad_family_of(SDL_GamepadType type);

class Ui {
public:
    bool init(SDL_Renderer* renderer);
    void shutdown();

    // Reopens the fonts when the theme or the window scale changes.
    void configure(int theme_index, float scale);

    const Theme& th() const { return *theme_; }
    float u() const { return scale_; } // 1.0 at 1080p
    float px(float v) const { return v * scale_; }
    bool french = true;
    // The gamepad whose buttons the glyphs show (the last one used). The type
    // tells a single Joy-Con, held sideways, from a Switch Pro pad.
    void set_pad_type(SDL_GamepadType type) {
        pad_type = type;
        pad_family = pad_family_of(type);
    }
    SDL_GamepadType pad_type = SDL_GAMEPAD_TYPE_XBOXONE;
    PadFamily pad_family = PadFamily::Xbox;
    bool single_joycon() const {
        return pad_type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT ||
               pad_type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT;
    }

    // Text. Returns the drawn width.
    float text(Font f, float x, float y, const std::string& s, Color c, Align a = Align::Left);
    float text_shadowed(Font f, float x, float y, const std::string& s, Color c, Color shadow, float off,
                        Align a = Align::Left);
    SDL_FPoint measure(Font f, const std::string& s);
    float line_height(Font f);
    // Wrapped paragraph. Returns its height.
    float paragraph(Font f, float x, float y, float width, const std::string& s, Color c);
    std::string label(const std::string& s) const; // capitals when the theme asks for it

    // Shapes.
    void fill(const SDL_FRect& r, Color c);
    void outline(const SDL_FRect& r, Color c, float t);
    void gradient(const SDL_FRect& r, Color top, Color bottom, float skew = 0.0f);
    void slanted_outline(const SDL_FRect& r, Color c, float t, float skew);
    void circle(float cx, float cy, float radius, Color c);
    void ring(float cx, float cy, float radius, float t, Color c);
    void triangle(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, Color col);
    void polygon(const SDL_FPoint* pts, int n, Color c); // convex

    // Composite widgets.
    void backdrop(float w, float h, double t, float flash);
    void panel_box(const SDL_FRect& r);
    void logo(float x, float y, float w, double t);
    struct ButtonState {
        bool focused = false, hovered = false, enabled = true, adjustable = false;
        float slider = -1.0f; // 0..1: a slider bar is drawn before the value (negative: none)
    };
    void button(const SDL_FRect& r, const std::string& text, const std::string& value, const Glyph& glyph,
                ButtonState s, double t);
    // Where a button's slider bar lies (the knob travels from x to x + w).
    SDL_FRect slider_track(const SDL_FRect& button);
    // Draws a glyph vertically centred on cy, returns its width.
    float glyph(float x, float cy, float h, const Glyph& g, bool dim = false);
    float glyph_width(float h, const Glyph& g);
    std::string key_name(SDL_Scancode sc) const;
    std::string button_name(SDL_GamepadButton b) const;

private:
    TTF_Text* cached(Font f, const std::string& s, int wrap = 0);
    void clear_cache();

    SDL_Renderer* r_ = nullptr;
    TTF_TextEngine* engine_ = nullptr;
    const Theme* theme_ = nullptr;
    int theme_index_ = -1;
    float scale_ = 0.0f;
    std::array<TTF_Font*, size_t(Font::Count)> fonts_{};
    std::array<TTF_Font*, 1> symbol_{}; // Rajdhani, for key caps in every theme
    std::unordered_map<std::string, TTF_Text*> cache_;
};

} // namespace ae
