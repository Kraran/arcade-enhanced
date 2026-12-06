#include "theme.h"

#include <vector>

namespace ae {

Color hex(const char* s) {
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    if (*s == '#') ++s;
    size_t n = SDL_strlen(s);
    if (n < 6) return {};
    auto byte = [&](size_t i) { return uint8_t(nib(s[i]) * 16 + nib(s[i + 1])); };
    Color c{byte(0), byte(2), byte(4), 255};
    if (n >= 8) c.a = byte(6);
    return c;
}

namespace {

std::vector<Theme> make_themes() {
    std::vector<Theme> list;

    // Orbital: cyan on night blue, straight buttons.
    list.push_back(Theme{
        .id = "orbital", .name_fr = "Orbital", .name_en = "Orbital",
        .backdrop_center = hex("#0f2a44"), .backdrop_mid = hex("#0a1626"), .backdrop_edge = hex("#03070d"),
        .rays = hex("#3ff0d214"), .halftone = hex("#7fc8ff26"),
        .panel = hex("#06101ce8"), .panel_border = hex("#2a5a7a"),
        .button_top = hex("#14304a"), .button_bottom = hex("#0a1a2c"), .button_border = hex("#2a5a7a"),
        .button_text = hex("#d8f2ff"), .hover_border = hex("#3ff0d2"),
        .focus_top = hex("#6ffbe2"), .focus_bottom = hex("#1fbfa6"), .focus_border = hex("#e6fffb"),
        .focus_text = hex("#03221c"), .focus_glow = hex("#3ff0d255"),
        .title = hex("#e6f4ff"), .title_shadow = hex("#1aa58f"), .text = hex("#e6f4ff"), .muted = hex("#7d93a8"),
        .accent = hex("#3ff0d2"), .danger = hex("#ff6a5f"), .success = hex("#7be368"), .bar_line = hex("#3ff0d2"),
        .field_dim = hex("#03070d8c"),
        .shape = {},
        .type = {.title_font = FontFile::Orbitron, .body_font = FontFile::Rajdhani, .score_font = FontFile::Rajdhani,
                 .title_px = 50, .heading_px = 30, .body_px = 33, .small_px = 26, .score_px = 46},
        .decor = {},
    });

    // Arcade: yellow and red on violet, slanted buttons.
    list.push_back(Theme{
        .id = "arcade", .name_fr = "Arcade", .name_en = "Arcade",
        .backdrop_center = hex("#4a1257"), .backdrop_mid = hex("#2a0b3a"), .backdrop_edge = hex("#0b0418"),
        .rays = hex("#ff782826"), .halftone = hex("#ffb43c30"),
        .panel = hex("#1e082ceb"), .panel_border = hex("#7a2a8a"),
        .button_top = hex("#3a1050"), .button_bottom = hex("#22072f"), .button_border = hex("#7a2a8a"),
        .button_text = hex("#f2d7ff"), .hover_border = hex("#c25ad6"),
        .focus_top = hex("#fff36a"), .focus_bottom = hex("#ff9d14"), .focus_border = hex("#d81e2c"),
        .focus_text = hex("#120614"), .focus_glow = hex("#ffc8264d"),
        .title = hex("#ffd21f"), .title_shadow = hex("#d81e2c"), .text = hex("#fff4d6"), .muted = hex("#b79ac7"),
        .accent = hex("#ffd21f"), .danger = hex("#ff5a1f"), .success = hex("#7be368"), .bar_line = hex("#d81e2c"),
        .field_dim = hex("#0b04188c"),
        .shape = {.skew = 0.21f, .shadow_offset = 4.0f},
        .type = {.title_font = FontFile::Bebas, .body_font = FontFile::Teko, .score_font = FontFile::PressStart,
                 .title_px = 84, .heading_px = 44, .body_px = 40, .small_px = 31, .score_px = 30},
        .decor = {},
    });

    // Phosphore: green monochrome, high contrast.
    list.push_back(Theme{
        .id = "phosphor", .name_fr = "Phosphore", .name_en = "Phosphor",
        .backdrop_center = hex("#06200b"), .backdrop_mid = hex("#031207"), .backdrop_edge = hex("#010601"),
        .rays = hex("#5dff7a10"), .halftone = hex("#5dff7a26"),
        .panel = hex("#020a03f0"), .panel_border = hex("#2b7a38"),
        .button_top = hex("#03140a"), .button_bottom = hex("#020a03"), .button_border = hex("#2b7a38"),
        .button_text = hex("#9dffb0"), .hover_border = hex("#5dff7a"),
        .focus_top = hex("#7dff95"), .focus_bottom = hex("#3ddc5c"), .focus_border = hex("#c8ffd2"),
        .focus_text = hex("#001a05"), .focus_glow = hex("#5dff7a55"),
        .title = hex("#5dff7a"), .title_shadow = hex("#1d6b2a"), .text = hex("#c8ffd2"), .muted = hex("#5fae6c"),
        .accent = hex("#5dff7a"), .danger = hex("#ffd24a"), .success = hex("#5dff7a"), .bar_line = hex("#2b7a38"),
        .field_dim = hex("#0106018c"),
        .shape = {},
        .type = {.title_font = FontFile::PressStart, .body_font = FontFile::PressStart,
                 .score_font = FontFile::PressStart, .title_px = 38, .heading_px = 22, .body_px = 20,
                 .small_px = 16, .score_px = 30, .upper = false, .subtitle = "enhanced"},
        .decor = {},
    });

    return list;
}

const std::vector<Theme>& themes() {
    static const std::vector<Theme> list = make_themes();
    return list;
}

} // namespace

int theme_count() { return int(themes().size()); }

const Theme& theme(int index) { return themes()[size_t(std::clamp(index, 0, theme_count() - 1))]; }

int theme_index(std::string_view id) {
    for (int i = 0; i < theme_count(); ++i)
        if (id == themes()[size_t(i)].id) return i;
    return 0;
}

} // namespace ae
