// Menu look: fonts and drawing primitives for the side panel, styled by
// the current theme (theme.h).
// Fonts are SIL OFL 1.1 (assets/fonts), embedded in the executable.
#pragma once

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "theme.h"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace ae {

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
    int language = 1; // index in kLanguages (lang.h)
    const char* T(const char* fr, const char* en) const;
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
    // Same, shrinking the font (down to 50%) and then clipping with "..." if
    // needed so the string never exceeds max_w. Vertically centred in ref_h
    // (0: line_height(f)).
    float text_fit(Font f, float x, float y, float max_w, const std::string& s, Color c, Align a = Align::Left,
                   float ref_h = 0.0f);
    float text_fit_shadowed(Font f, float x, float y, float max_w, const std::string& s, Color c, Color shadow,
                            float off, Align a = Align::Left, float ref_h = 0.0f);
    // Numbers in a table: every digit takes the width of the widest one, so
    // columns of figures line up whatever the font. Shrinks like text_fit when
    // max_w is given (> 0). Returns the drawn width.
    float text_tabular(Font f, float x, float y, const std::string& s, Color c, Align a = Align::Left,
                       float max_w = 0.0f);
    float tabular_width(Font f, const std::string& s);
    SDL_FPoint measure(Font f, const std::string& s);
    float line_height(Font f);
    // How much of each pixel a text covers (0 to 255), cut to its ink: for what
    // is drawn in a game's own picture. Pixels: the size of the letters, whatever the window's.
    struct Ink {
        int w = 0, h = 0;
        std::vector<uint8_t> v;
    };
    Ink ink(FontFile f, int pixels, const std::string& s);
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
    void line(SDL_FPoint a, SDL_FPoint b, float thickness, Color c);
    void flag(const SDL_FRect& r, const std::string& language_id); // a language's flag
    // A box slanted by skew (a fraction of its height) with its corners cut
    // by cut pixels: filled with a vertical gradient, or outlined inside.
    void shape_fill(const SDL_FRect& r, Color top, Color bottom, float skew, float cut);
    void shape_outline(const SDL_FRect& r, Color c, float t, float skew, float cut);
    // Same with an explicit corner style.
    void shape_fill(const SDL_FRect& r, Color top, Color bottom, float skew, float cut, Corner style);
    void shape_outline(const SDL_FRect& r, Color c, float t, float skew, float cut, Corner style);
    // A themed box (the theme's panel corners): fill, then a border of t
    // pixels (none when t is 0).
    void box(const SDL_FRect& r, Color fill, Color border, float t);
    // Same with an explicit frame style; bracket = corner bracket length.
    void framed(const SDL_FRect& r, Color fill, Color border, float t, Frame frame, float bracket);
    // Paints c over what lies outside the theme's corner shape (cut pixels)
    // in the corners of r: clips a picture to the theme's corners.
    void mask_corners(const SDL_FRect& r, float cut, Color c);
    // A rectangle with round corners of the given radius, whatever the theme.
    void round_fill(const SDL_FRect& r, float radius, Color c);
    // Outline of r in the theme's corner shape, or brackets, or nothing.
    void frame_shape(const SDL_FRect& r, float cut, Color c, float t, Frame frame, float bracket);
    // Four corner brackets of len pixels, t thick.
    void brackets(const SDL_FRect& r, Color c, float t, float len);
    // A pixel sprite: rows of 'X' (lit) and '.', cell pixels per dot.
    void pixels(const char* const* rows, int n, float x, float y, float cell, Color c);
    // A horizontal gradient from left to right colour.
    void hgradient(const SDL_FRect& r, Color left, Color right);
    // A PNG embedded in the executable (assets.h), scaled to cover r and
    // cropped around its centre. False when it cannot be decoded.
    bool picture(const char* asset, const SDL_FRect& r);

    // Composite widgets.
    void backdrop(float w, float h, double t, float flash);
    void panel_box(const SDL_FRect& r);
    // A small themed box (scores, initials) and a dialog or toast frame.
    void field_box(const SDL_FRect& r);
    void dialog_box(const SDL_FRect& r);
    void logo(float x, float y, float w, double t);
    struct ButtonState {
        bool focused = false, hovered = false, enabled = true, adjustable = false;
        float slider = -1.0f; // 0..1: a slider bar is drawn before the value (negative: none)
        bool submenu = false; // opens a page: a chevron at the right end
        std::string flag;       // language id: its flag before the label
        std::string value_flag; // language id: its flag before the value
        bool checked = false;   // the current choice: a dot at the right end
    };
    void button(const SDL_FRect& r, const std::string& text, const std::string& value, const Glyph& glyph,
                ButtonState s, double t);
    // The profile switch: Original, Enhanced and Custom side by side in one
    // track, a lit thumb gliding under the one chosen.
    struct SwitchState {
        bool focused = false;
        int hovered = -1;          // the position under the pointer
        float position = 0.0f;     // where the thumb is, between two positions while it glides
        float speed = 0.0f;        // positions per second: the thumb stretches
        float since_change = 10.0f; // seconds since another position was chosen
    };
    void profile_switch(const SDL_FRect& r, const std::vector<std::string>& labels, const SwitchState& s, double t);
    // Where a button's slider bar lies (the knob travels from x to x + w).
    SDL_FRect slider_track(const SDL_FRect& button);
    // Draws a glyph vertically centred on cy, returns its width.
    float glyph(float x, float cy, float h, const Glyph& g, bool dim = false);
    float glyph_width(float h, const Glyph& g);
    std::string key_name(SDL_Scancode sc) const;
    std::string button_name(SDL_GamepadButton b) const;

private:
    // One function per decor style (theme.h); backdrop() and logo() pick one.
    void backdrop_radial(float w, float h, double t);
    void backdrop_debris(float w, float h, double t);
    void backdrop_radar(float w, float h, double t);
    void backdrop_night(float w, float h, double t);
    void backdrop_tube(float w, float h, double t);
    void emblem_diamonds(float cx, float cy, float size, double t);
    void emblem_pixels(float cx, float cy, float size, const char* const* rows, int n, Color c);
    void emblem_crosshair(float cx, float cy, float size);
    void emblem_moon(float cx, float cy, float size);
    // The small picture of a profile (0 a pixel invader, 1 a twinkling star,
    // 2 three sliders), centred, size pixels high.
    void profile_icon(int profile, float cx, float cy, float size, Color c, float lit, double t);
    void glow_text(TTF_Text* t, float x, float y, Color c);

    TTF_Text* cached(Font f, const std::string& s, int wrap = 0);
    TTF_Text* cached_scaled(Font f, int pct, const std::string& s);
    TTF_Font* scaled_font(Font f, int pct);
    void clear_cache();

    SDL_Renderer* r_ = nullptr;
    TTF_TextEngine* engine_ = nullptr;
    const Theme* theme_ = nullptr;
    int theme_index_ = -1;
    float scale_ = 0.0f;
    std::array<TTF_Font*, size_t(Font::Count)> fonts_{};
    std::array<TTF_Font*, 1> symbol_{}; // Rajdhani, for key caps in every theme
    std::unordered_map<int, TTF_Font*> scaled_fonts_; // (Font << 8) | pct
    std::vector<TTF_Font*> fallbacks_;  // opened with the fonts above, closed after them
    std::unordered_map<int, TTF_Font*> ink_fonts_; // (FontFile << 16) | pixels
    TTF_Font* open_font(FontFile f, float px);
    void close_fonts();
    std::unordered_map<std::string, TTF_Text*> cache_;
    std::unordered_map<std::string, SDL_Texture*> pictures_; // nullptr: could not be decoded
};

} // namespace ae
