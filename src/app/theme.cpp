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

    // Orbital: cyan on night blue, straight buttons. The default (first).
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

    // Bunker: the shelters the shots eat away, pixel-stepped corners.
    list.push_back(Theme{
        .id = "bunker", .name_fr = "Bunker", .name_en = "Bunker",
        .backdrop_center = hex("#1d2a12"), .backdrop_mid = hex("#10170a"), .backdrop_edge = hex("#090c06"),
        .rays = hex("#86d64e70"), .halftone = hex("#86d64e8c"),
        .panel = hex("#121b0ceb"), .panel_border = hex("#2f4420"),
        .button_top = hex("#1f2d14"), .button_bottom = hex("#172210"), .button_border = hex("#2f4420"),
        .button_text = hex("#dff2cc"), .hover_border = hex("#86d64e"),
        .focus_top = hex("#9be35e"), .focus_bottom = hex("#74c23e"), .focus_border = hex("#c8f0a8"),
        .focus_text = hex("#0b1206"), .focus_glow = hex("#86d64e40"),
        .title = hex("#dff2cc"), .title_shadow = hex("#2f4420"), .text = hex("#dff2cc"), .muted = hex("#7f9a6a"),
        .accent = hex("#86d64e"), .danger = hex("#ff7a3d"), .success = hex("#86d64e"), .bar_line = hex("#2f4420"),
        .field_dim = hex("#0c1208d9"),
        .shape = {.button_corner = 12, .panel_corner = 12, .border = 2, .box_border = 2, .glow = 0,
                  .corner = Corner::Steps, .box_stripe = false},
        .type = {.title_font = FontFile::PressStart, .body_font = FontFile::Teko, .score_font = FontFile::PressStart,
                 .title_px = 32, .heading_px = 18, .body_px = 36, .small_px = 28, .score_px = 22,
                 .subtitle = "ENHANCED", .subtitle_gap = 8},
        .decor = {.backdrop = Backdrop::Debris, .emblem = Emblem::Shelter},
    });

    // Canon: the cannon's gun sight, an amber radar screen.
    list.push_back(Theme{
        .id = "cannon", .name_fr = "Canon", .name_en = "Cannon",
        .backdrop_center = hex("#1a1206"), .backdrop_mid = hex("#0f0a04"), .backdrop_edge = hex("#0c0803"),
        .rays = hex("#ffb02038"), .halftone = hex("#ffb0201c"),
        .panel = hex("#0c0803d9"), .panel_border = hex("#ffb020"),
        .button_top = hex("#00000000"), .button_bottom = hex("#00000000"), .button_border = hex("#ffb02033"),
        .button_text = hex("#ffecc8"), .hover_border = hex("#ffb020"),
        .focus_top = hex("#ffb02038"), .focus_bottom = hex("#ffb0201a"), .focus_border = hex("#ffb020"),
        .focus_text = hex("#ffb020"), .focus_glow = hex("#ffb02060"),
        .title = hex("#ffecc8"), .title_shadow = hex("#00000000"), .text = hex("#ffecc8"), .muted = hex("#a88550"),
        .accent = hex("#ffb020"), .danger = hex("#ff5a3a"), .success = hex("#9be35e"), .bar_line = hex("#ffb0204d"),
        .field_dim = hex("#0c080399"),
        .shape = {.border = 2, .box_border = 1.5f, .glow = 0, .panel_frame = Frame::Brackets,
                  .box_frame = Frame::Brackets, .idle = ButtonFill::Underline, .box_stripe = false},
        .type = {.title_font = FontFile::Orbitron, .body_font = FontFile::Rajdhani, .score_font = FontFile::Orbitron,
                 .title_px = 44, .heading_px = 24, .body_px = 31, .small_px = 25, .score_px = 30},
        .decor = {.backdrop = Backdrop::Radar, .emblem = Emblem::Crosshair, .focus = FocusMark::Cannon},
    });

    // Nuit lunaire: the night the invaders come from, rounded glass panel.
    list.push_back(Theme{
        .id = "moon", .name_fr = "Nuit lunaire", .name_en = "Moonlit night",
        .backdrop_center = hex("#3a1550"), .backdrop_mid = hex("#22104a"), .backdrop_edge = hex("#0a0826"),
        .rays = hex("#ffffffdd"), .halftone = hex("#120826"),
        .panel = hex("#140c30e6"), .panel_border = hex("#8fd3ff4d"),
        .button_top = hex("#ffffff12"), .button_bottom = hex("#ffffff08"), .button_border = hex("#8fd3ff40"),
        .button_text = hex("#f3eaff"), .hover_border = hex("#8fd3ff"),
        .focus_top = hex("#ff5ad6"), .focus_bottom = hex("#b45cff"), .focus_border = hex("#ffc2f0"),
        .focus_text = hex("#ffffff"), .focus_glow = hex("#ff5ad660"),
        .title = hex("#f3eaff"), .title_shadow = hex("#5a2a8a"), .text = hex("#f3eaff"), .muted = hex("#a99cc8"),
        .accent = hex("#ff5ad6"), .danger = hex("#ff8a5c"), .success = hex("#7be3c0"), .bar_line = hex("#8fd3ff40"),
        .field_dim = hex("#0a061e8c"),
        .shape = {.button_corner = 14, .panel_corner = 18, .border = 1.5f, .box_border = 1.5f, .glow = 6,
                  .corner = Corner::Round, .box_stripe = false},
        .type = {.title_font = FontFile::Bebas, .body_font = FontFile::Rajdhani, .score_font = FontFile::Bebas,
                 .title_px = 80, .heading_px = 34, .body_px = 32, .small_px = 25, .score_px = 40, .upper = false},
        .decor = {.backdrop = Backdrop::NightSky, .emblem = Emblem::Moon, .emblem2 = hex("#8fd3ff")},
    });

    // Tube: the monitor itself, blue-white phosphor and scan lines.
    list.push_back(Theme{
        .id = "tube", .name_fr = "Tube", .name_en = "Tube",
        .backdrop_center = hex("#0d1a26"), .backdrop_mid = hex("#061019"), .backdrop_edge = hex("#02060a"),
        .rays = hex("#9fd4ff10"), .halftone = hex("#00000080"),
        .panel = hex("#03080df5"), .panel_border = hex("#1d3448"),
        .button_top = hex("#00000000"), .button_bottom = hex("#00000000"), .button_border = hex("#00000000"),
        .button_text = hex("#d8eeff"), .hover_border = hex("#9fd4ff"),
        .focus_top = hex("#9fd4ff"), .focus_bottom = hex("#86c6f8"), .focus_border = hex("#9fd4ff"),
        .focus_text = hex("#02101c"), .focus_glow = hex("#9fd4ff50"),
        .title = hex("#d8eeff"), .title_shadow = hex("#00000000"), .text = hex("#d8eeff"), .muted = hex("#5f88aa"),
        .accent = hex("#9fd4ff"), .danger = hex("#ffb070"), .success = hex("#9fffc8"), .bar_line = hex("#1d3448"),
        .field_dim = hex("#00000000"),
        .shape = {.panel_corner = 40, .border = 3, .glow = 0, .corner = Corner::Round, .box_frame = Frame::None,
                  .idle = ButtonFill::None, .box_stripe = false},
        .type = {.title_font = FontFile::VT323, .body_font = FontFile::VT323, .score_font = FontFile::VT323,
                 .title_px = 72, .heading_px = 34, .body_px = 38, .small_px = 30, .score_px = 40,
                 .subtitle = "ENHANCED"},
        .decor = {.backdrop = Backdrop::Tube, .emblem = Emblem::Invader, .focus = FocusMark::Cursor,
                  .text_glow = hex("#9fd4ff55"), .panel_scanlines = true},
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
