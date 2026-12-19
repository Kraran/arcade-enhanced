#include "app.h"

// Drawing (full screens and entry point): game emblems, game selector
// screen, About dialog and draw().

namespace ae::app {

void App::draw_game_emblem(const ae::GameInfo& g, const SDL_FRect& r, bool lit, double t) {
    const ae::Theme& th = ui.th();
    const ae::Color c = lit ? th.accent : th.accent.alpha(0.7f);
    const ae::Color dim = th.muted.alpha(0.6f);
    const float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    const float u = std::min(r.w, r.h) / 10.0f;
    if (std::string_view(g.id) == "invaders") {
        // A formation of blocks stepping sideways, a base and a shot.
        const float step = lit ? float(std::fmod(t * 1.5, 2.0) < 1.0 ? -0.25 : 0.25) * u : 0.0f;
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 5; ++col) {
                const float s = u * (row == 0 ? 0.55f : 0.75f);
                const float x = cx + (float(col) - 2.0f) * u * 1.25f + step - s / 2;
                const float y = r.y + u * (1.4f + float(row) * 1.15f);
                ui.fill({x, y, s, s * 0.7f}, row == 0 ? c : c.alpha(0.85f));
            }
        ui.fill({cx - u * 0.7f, r.y + r.h - u * 1.6f, u * 1.4f, u * 0.5f}, c);
        ui.fill({cx - u * 0.15f, r.y + r.h - u * 2.0f, u * 0.3f, u * 0.4f}, c);
        if (lit) {
            const float sy = r.y + r.h - u * 2.4f - float(std::fmod(t * 3.0, 1.0)) * u * 3.0f;
            ui.fill({cx - u * 0.06f, sy, u * 0.12f, u * 0.5f}, th.title);
        }
        for (int k = 0; k < 3; ++k)
            ui.fill({cx + (float(k) - 1.0f) * u * 2.6f - u * 0.6f, r.y + r.h - u * 3.0f, u * 1.2f, u * 0.6f}, dim);
        return;
    }
    if (std::string_view(g.id) == "pacman") {
        // A corner of a maze with its rows of dots and a big one.
        const float lw = std::max(2.0f, u * 0.22f);
        const float x0 = r.x + u * 1.0f, x1 = r.x + r.w - u * 1.0f, y0 = r.y + u * 1.0f, y1 = r.y + r.h - u * 1.0f;
        ui.fill({x0, y0, x1 - x0, lw}, dim);
        ui.fill({x0, y1 - lw, x1 - x0, lw}, dim);
        ui.fill({x0, y0, lw, y1 - y0}, dim);
        ui.fill({x1 - lw, y0, lw, y1 - y0}, dim);
        ui.fill({cx - u * 1.6f, cy - u * 0.9f, u * 3.2f, lw}, dim);
        ui.fill({cx - u * 1.6f, cy + u * 0.9f, u * 3.2f, lw}, dim);
        const int eaten = lit ? int(std::fmod(t * 4.0, 8.0)) : -1;
        for (int k = 0; k < 7; ++k) {
            if (k <= eaten) continue;
            const float dx = x0 + u * 1.0f + float(k) * (x1 - x0 - u * 2.0f) / 6.0f;
            ui.circle(dx, y0 + u * 1.0f, u * 0.16f, c);
            ui.circle(dx, y1 - u * 1.0f, u * 0.16f, c);
        }
        const float pulse = lit ? 0.75f + 0.25f * float(std::sin(t * 6.0)) : 0.85f;
        ui.circle(x0 + u * 1.0f, cy, u * 0.42f * pulse, c);
        ui.circle(x1 - u * 1.0f, cy, u * 0.42f * pulse, c);
        return;
    }
    if (std::string_view(g.id) == "galaxian") {
        // A swarm of winged arrows over a few stars, one of them peeling
        // off in a dive, and a ship firing up from the bottom.
        auto wing = [&](float x, float y, float s, ae::Color col) {
            ui.triangle({x - s, y - s * 0.35f}, {x, y + s * 0.45f}, {x - s * 0.25f, y - s * 0.1f}, col);
            ui.triangle({x + s, y - s * 0.35f}, {x, y + s * 0.45f}, {x + s * 0.25f, y - s * 0.1f}, col);
            ui.fill({x - s * 0.12f, y - s * 0.4f, s * 0.24f, s * 0.7f}, col);
        };
        for (int k = 0; k < 9; ++k) {
            const float sx = r.x + r.w * float((k * 37 + 11) % 97) / 97.0f;
            const float sy = r.y + r.h * float((k * 53 + 29) % 89) / 89.0f;
            const float drift = lit ? float(std::fmod(t * 0.08 + k * 0.11, 1.0)) * r.h : 0.0f;
            const float y = r.y + std::fmod(sy - r.y + drift, r.h);
            ui.fill({sx, y, std::max(1.5f, u * 0.08f), std::max(1.5f, u * 0.08f)}, dim);
        }
        const float sway = lit ? float(std::sin(t * 1.6)) * u * 0.4f : 0.0f;
        const float s = u * 0.42f;
        for (int row = 0; row < 3; ++row) {
            const int count = 3 + row * 2;
            for (int col = 0; col < count; ++col) {
                const float x = cx + sway + (float(col) - float(count - 1) / 2.0f) * u * 1.1f;
                const float y = r.y + u * (1.5f + float(row) * 1.05f);
                if (row == 2 && col == count - 1 && lit) continue; // the one diving
                wing(x, y, s, row == 0 ? c : c.alpha(0.8f));
            }
        }
        if (lit) {
            // The diver: leaves the right of the last row on a loop down.
            const float p = float(std::fmod(t * 0.5, 1.0));
            const float x0 = cx + sway + 2.0f * u * 1.1f, y0 = r.y + u * 3.6f;
            const float x = x0 + float(std::sin(p * 3.1416f * 1.5f)) * u * 1.6f;
            const float y = y0 + p * (r.h - u * 4.5f);
            wing(x, y, s, th.title);
        }
        const float shipx = cx + (lit ? float(std::sin(t * 1.1)) * u * 1.5f : 0.0f);
        const float base = r.y + r.h - u * 0.9f;
        ui.triangle({shipx - u * 0.6f, base}, {shipx + u * 0.6f, base}, {shipx, base - u * 0.9f}, c);
        ui.fill({shipx - u * 0.06f, base - u * 1.15f, u * 0.12f, u * 0.3f}, c);
        if (lit) {
            const float sy = base - u * 1.4f - float(std::fmod(t * 2.5, 1.0)) * u * 3.5f;
            ui.fill({shipx - u * 0.05f, sy, u * 0.1f, u * 0.4f}, th.title);
        }
        return;
    }
    if (std::string_view(g.id) == "galaga") {
        // A big winged boss at the top casting a widening beam of bands
        // down towards a fighter, two smaller wings at its sides.
        auto boss = [&](float x, float y, float s, ae::Color col) {
            ui.triangle({x - s * 1.3f, y - s * 0.2f}, {x - s * 0.2f, y + s * 0.5f}, {x - s * 0.3f, y - s * 0.6f}, col);
            ui.triangle({x + s * 1.3f, y - s * 0.2f}, {x + s * 0.2f, y + s * 0.5f}, {x + s * 0.3f, y - s * 0.6f}, col);
            ui.circle(x, y, s * 0.45f, col);
        };
        const float top = r.y + u * 1.6f;
        boss(cx, top, u * 0.8f, c);
        const float sway = lit ? float(std::sin(t * 2.0)) * u * 0.3f : 0.0f;
        boss(cx - u * 3.0f + sway, top + u * 0.4f, u * 0.5f, c.alpha(0.75f));
        boss(cx + u * 3.0f - sway, top + u * 0.4f, u * 0.5f, c.alpha(0.75f));
        const float beam0 = top + u * 0.9f, beam1 = r.y + r.h - u * 2.2f;
        const float phase = lit ? float(std::fmod(t * 1.2, 1.0)) : 0.0f;
        for (int k = 0; k < 5; ++k) {
            const float p = std::fmod(float(k) / 5.0f + phase, 1.0f);
            const float y = beam0 + p * (beam1 - beam0);
            const float w = u * (0.6f + p * 2.6f);
            ui.fill({cx - w / 2, y, w, std::max(1.5f, u * 0.14f)}, th.title.alpha(0.35f + 0.5f * p));
        }
        const float base = r.y + r.h - u * 0.8f;
        ui.triangle({cx - u * 0.7f, base}, {cx + u * 0.7f, base}, {cx, base - u * 1.1f}, c);
        ui.fill({cx - u * 0.9f, base - u * 0.35f, u * 1.8f, u * 0.2f}, c);
        return;
    }
    if (std::string_view(g.id) == "berzerkf") {
        // A room of the maze: walls with a gap, a stick man firing at
        // two robots, and the bouncing smiley coming in at the door.
        const float lw = std::max(2.0f, u * 0.22f);
        const float x0 = r.x + u * 0.9f, x1 = r.x + r.w - u * 0.9f, y0 = r.y + u * 0.9f, y1 = r.y + r.h - u * 0.9f;
        const float gap = u * 1.6f;
        ui.fill({x0, y0, (x1 - x0 - gap) / 2, lw}, dim);
        ui.fill({x0 + (x1 - x0 + gap) / 2, y0, (x1 - x0 - gap) / 2, lw}, dim);
        ui.fill({x0, y1 - lw, x1 - x0, lw}, dim);
        ui.fill({x0, y0, lw, (y1 - y0 - gap) / 2}, dim);
        ui.fill({x0, y0 + (y1 - y0 + gap) / 2, lw, (y1 - y0 - gap) / 2}, dim);
        ui.fill({x1 - lw, y0, lw, y1 - y0}, dim);
        ui.fill({cx + u * 0.6f, y0, lw, (y1 - y0) * 0.45f}, dim);
        auto man = [&](float x, float y, float s, ae::Color col) {
            ui.circle(x, y - s * 1.1f, s * 0.28f, col);
            ui.fill({x - s * 0.1f, y - s * 0.8f, s * 0.2f, s * 0.9f}, col);
            ui.fill({x - s * 0.1f, y - s * 0.6f, s * 0.7f, s * 0.16f}, col); // the arm, firing right
            ui.fill({x - s * 0.35f, y + s * 0.1f, s * 0.16f, s * 0.6f}, col);
            ui.fill({x + s * 0.2f, y + s * 0.1f, s * 0.16f, s * 0.6f}, col);
        };
        auto robot = [&](float x, float y, float s, ae::Color col) {
            ui.fill({x - s * 0.35f, y - s * 1.2f, s * 0.7f, s * 0.45f}, col);
            ui.fill({x - s * 0.55f, y - s * 0.7f, s * 1.1f, s * 0.75f}, col);
            ui.fill({x - s * 0.4f, y + s * 0.05f, s * 0.22f, s * 0.6f}, col);
            ui.fill({x + s * 0.18f, y + s * 0.05f, s * 0.22f, s * 0.6f}, col);
        };
        const float s = u * 0.7f;
        const float mx = x0 + u * 2.2f, my = cy + u * 0.6f;
        man(mx, my, s, c);
        const float bob = lit ? float(std::sin(t * 5.0)) * u * 0.08f : 0.0f;
        robot(x1 - u * 2.0f, cy - u * 1.2f + bob, s, th.title);
        robot(x1 - u * 3.4f, y1 - u * 1.3f - bob, s, th.title.alpha(0.8f));
        if (lit) {
            const float p = float(std::fmod(t * 1.5, 1.0));
            const float sx = mx + s * 0.6f + p * (x1 - u * 2.6f - mx);
            ui.fill({sx, my - s * 0.55f, u * 0.6f, std::max(1.5f, u * 0.08f)}, th.title);
        }
        const float hop = lit ? std::abs(float(std::sin(t * 4.0))) * u * 0.9f : 0.0f;
        const float ox = x0 + u * 0.6f, oy = y1 - u * 1.2f - hop;
        ui.circle(ox, oy, u * 0.55f, c);
        ui.circle(ox - u * 0.18f, oy - u * 0.12f, u * 0.08f, ae::Color{0, 0, 0, 255});
        ui.circle(ox + u * 0.18f, oy - u * 0.12f, u * 0.08f, ae::Color{0, 0, 0, 255});
        return;
    }
    ui.ring(cx, cy, u * 2.5f, std::max(2.0f, u * 0.2f), c);
}

void App::draw_selector() {
    const ae::Theme& th = ui.th();
    const double t = seconds();
    const float W_ = layout.w, H_ = layout.h;
    const float m = ui.px(56);
    ui.logo(m, m * 0.7f, ui.px(600), t);
    float y = m * 0.7f + ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(30);
    ui.text_shadowed(ae::Font::Heading, m, y, ui.label(T("Choisis un jeu", "Pick a game")), th.title,
                     th.title_shadow, ui.px(th.shape.shadow_offset * 0.5f));
    y += ui.line_height(ae::Font::Heading) + ui.px(24);

    const auto& games = ae::game_catalogue();
    const int n = int(games.size());
    const float hint_h = ui.px(58), bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
    const float bottom = H_ - m * 0.5f - hint_h - ui.px(20) - bh - ui.px(30);
    const float avail_w = W_ - 2 * m;
    const int rows = n > 4 ? 2 : 1;
    const int row0 = rows == 2 ? (n + 1) / 2 : n;
    const float gap = ui.px(rows > 1 ? 24.0f : 36.0f);
    const float row_gap = ui.px(22);
    const float avail_h = std::max(ui.px(200), bottom - y);
    float cw = std::min(ui.px(420), (avail_w - gap * float(row0 - 1)) / float(row0));
    float ch = std::min((avail_h - row_gap * float(rows - 1)) / float(rows), cw * (rows > 1 ? 0.90f : 1.20f));
    if (rows == 1) cw = std::min(cw, ch / 1.15f);
    const float grid_h = float(rows) * ch + float(rows - 1) * row_gap;
    const float y0 = y + std::max(0.0f, (avail_h - grid_h) * 0.35f);
    for (int i = 0; i < n; ++i) {
        const int row = (rows == 2 && i >= row0) ? 1 : 0;
        const int col = row == 0 ? i : i - row0;
        const int rc = row == 0 ? row0 : (n - row0);
        const float row_total = float(rc) * cw + float(rc - 1) * gap;
        const float cx = (W_ - row_total) / 2 + float(col) * (cw + gap);
        const float cy = y0 + float(row) * (ch + row_gap);
        const ae::GameEntry& g = games[size_t(i)];
        const SDL_FRect r{cx, cy, cw, ch};
        const bool focus = sel_cursor == i && !confirm, hover = hover_item == kHitCard - i;
        const bool ready = g.available() && i < int(sel_roms.size()) && !sel_roms[size_t(i)].empty();
        const float cut = ui.px(th.shape.panel_corner);
        if (focus) {
            if (th.decor.focus == ae::FocusMark::Glow && th.shape.glow > 0.0f) {
                const float glow = ui.px(th.shape.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
                ui.shape_outline({r.x - glow, r.y - glow, r.w + 2 * glow, r.h + 2 * glow}, th.focus_glow, glow, 0.0f,
                                 cut > 0.0f ? cut + glow * 0.41f : 0.0f);
            }
            ui.shape_fill(r, th.focus_top.alpha(0.55f), th.focus_bottom.alpha(0.55f), 0.0f, cut);
            ui.box(r, ae::Color{0, 0, 0, 0}, th.focus_border, std::max(2.0f, ui.px(3)));
        } else {
            ui.box(r, th.panel, hover ? th.hover_border : th.panel_border, std::max(1.0f, ui.px(th.shape.border)));
        }
        const float inset = ui.px(20);
        const float text_w = std::max(ui.px(60), r.w - 2 * inset);
        const ae::Color tc = focus ? th.focus_text : th.title;
        const std::string title = ui.label(g.info->title);
        const ae::Font tf = (rows == 1 && ui.measure(ae::Font::Title, title).x <= text_w) ? ae::Font::Title
                                                                                          : ae::Font::Heading;
        const float title_h = ui.line_height(tf);
        const float meta_h = ui.line_height(ae::Font::Small);
        const float status_h = ui.line_height(ae::Font::Small);
        const float text_block = title_h + ui.px(4) + meta_h + ui.px(6) + status_h;
        const float em_h = std::max(ui.px(56), r.h - 2 * inset - text_block - ui.px(14));
        const SDL_FRect em{r.x + inset, r.y + inset, text_w, em_h};
        ui.fill(em, ae::Color{0, 0, 0, 120});
        draw_game_emblem(*g.info, em, focus || hover, t);
        float ty = em.y + em.h + ui.px(14);
        ui.text_fit(tf, r.x + r.w / 2, ty, text_w, title, tc, ae::Align::Center, title_h);
        ty += title_h + ui.px(4);
        ui.text_fit(ae::Font::Small, r.x + r.w / 2, ty, text_w,
                    std::string(g.info->maker) + " · " + std::to_string(g.info->year),
                    focus ? th.focus_text.alpha(0.8f) : th.muted, ae::Align::Center, meta_h);
        ty += meta_h + ui.px(6);
        std::string status;
        ae::Color sc = focus ? th.focus_text.alpha(0.8f) : th.muted;
        if (!g.available()) status = T("Bientôt", "Coming soon");
        else if (ready) { status = T("Prêt à jouer", "Ready to play"); sc = th.success; }
        else { status = std::string(T("ROM manquante : ", "Missing ROM: ")) + g.rom_names.front() + ".zip"; sc = th.danger; }
        ui.text_fit(ae::Font::Small, r.x + r.w / 2, ty, text_w, ui.label(status), sc, ae::Align::Center, status_h);
        hits.push_back({r, kHitCard - i});
    }

    // The buttons, under the cards.
    const char* labels[3] = {T("Ouvrir une ROM", "Open a ROM"), T("Dossier roms", "roms folder"), T("Quitter", "Quit")};
    const float bw = std::min(ui.px(340), (avail_w - 2 * ui.px(20)) / 3);
    float bx = (W_ - 3 * bw - 2 * ui.px(20)) / 2;
    const float by = y0 + grid_h + ui.px(26);
    for (int k = 0; k < 3; ++k, bx += bw + ui.px(20)) {
        const SDL_FRect br{bx, by, bw, bh};
        ae::Ui::ButtonState st;
        st.focused = sel_cursor == n + k && !confirm;
        st.hovered = hover_item == kHitSelButton - k;
        ui.button(br, labels[k], "", ae::Glyph{}, st, t);
        hits.push_back({br, kHitSelButton - k});
    }

    const float hx = m, hw = W_ - 2 * m, hy = H_ - m * 0.5f - hint_h;
    if (confirm) {
        const float dw = std::min(ui.px(700), W_ - 2 * m);
        ui.fill({0, 0, W_, H_}, th.backdrop_edge.with_alpha(160));
        draw_confirm((W_ - dw) / 2, H_ * 0.35f, dw);
    }
    draw_toast((W_ - std::min(ui.px(760), hw)) / 2, hy - ui.px(10), std::min(ui.px(760), hw));
    draw_hint_bar(hx, hy, hw, hint_h);
}

void App::draw_about() {
    const ae::Theme& th = ui.th();
    const double t = seconds();
    const ae::Color solid = th.panel.with_alpha(255);
    const float lw = layout.w, lh = layout.h;
    hits.push_back({{0, 0, lw, lh}, kHitAboutVeil});
    ui.fill({0, 0, lw, lh}, th.backdrop_edge.with_alpha(200));

    const float margin = ui.px(40), gap = ui.px(36);
    const float ww = std::min(ui.px(1240), lw - ui.px(40));
    const float photo_w = std::round(std::min(ui.px(250), ww * 0.27f)), photo_h = std::round(photo_w * 1.425f);
    const float info_w = ww - 2 * margin - photo_w - gap;
    const float small = ui.line_height(ae::Font::Small);
    auto measure_par = [&](const std::string& s, float width) {
        return ui.paragraph(ae::Font::Small, -10000, -10000, width, s, th.text);
    };
    const std::string desc = T("Versions PC natives des plus grands jeux d'arcade : émulateurs, sons, synchro "
                               "écran et menus écrits pour le projet.",
                               "Native PC versions of the greatest arcade games: emulators, sound, display sync "
                               "and menus written for the project.");
    const std::string note = T("Créé pour retrouver le plaisir de l’arcade.",
                               "Created to bring back the joy of arcade games.");
    const std::string legal =
        std::string(T("Les ROM, noms et graphismes des jeux d'origine appartiennent à leurs ayants droit ; "
                      "les ROM et graphismes ne sont pas fournis.",
                      "The ROMs, names and artwork of the original games belong to their owners; the ROMs and "
                      "artwork are not included.")) +
        " " + T("Polices : ", "Fonts: ") +
        "Orbitron, Rajdhani, Bebas Neue, Teko, Press Start 2P, VT323, Russo One, Exo 2, Oswald "
        "(SIL Open Font License 1.1).";
    const int sdl = SDL_GetVersion();
    const std::string engine = "C++20 · SDL " + std::to_string(SDL_VERSIONNUM_MAJOR(sdl)) + "." +
                               std::to_string(SDL_VERSIONNUM_MINOR(sdl)) + "." +
                               std::to_string(SDL_VERSIONNUM_MICRO(sdl));
    const std::string link = "github.com/Kraran/arcade-enhanced";
    struct Row { std::string label, value; };
    const Row rows[] = {{T("Version", "Version"), AE_VERSION},
                        {T("Création", "Created by"), kAuthorName},
                        {T("Moteur", "Engine"), engine},
                        {T("Projet", "Project"), link}};

    // Heights first, to centre the window.
    const float logo_h = ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(6);
    const float desc_h = measure_par(desc, info_w);
    const float row_h = small + ui.px(6);
    const float note_in = ui.px(14);
    const float note_h = measure_par(note, info_w - 2 * note_in - ui.px(6)) + 2 * note_in;
    const float info_h = logo_h + ui.px(14) + desc_h + ui.px(14) + 4 * row_h + ui.px(14) + note_h;
    const float caption_h = small + ui.px(10);
    const float body_h = std::max(photo_h + caption_h, info_h);
    const float legal_h = measure_par(legal, ww - 2 * margin);
    const float title_h = ui.line_height(ae::Font::Title);
    const float bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
    const float wh = margin + title_h + ui.px(24) + body_h + ui.px(22) + legal_h + ui.px(22) + bh + margin;
    const SDL_FRect win{std::round((lw - ww) / 2), std::round(std::max(ui.px(20), (lh - wh) / 2)), ww, wh};
    hits.push_back({win, kHitAboutWindow});

    // The window: drop shadow, an opaque base, then the theme's panel.
    if (th.shape.shadow_offset > 0.0f) {
        const float o = ui.px(th.shape.shadow_offset) * 2;
        ui.box({win.x + o, win.y + o, win.w, win.h}, ae::Color{0, 0, 0, 150}, ae::Color{0, 0, 0, 0}, 0);
    }
    ui.box(win, solid, ae::Color{0, 0, 0, 0}, 0);
    ui.panel_box(win);
    const float x = win.x + margin;
    float y = win.y + margin;

    // Title, underlined in the accent colour.
    ui.text_shadowed(ae::Font::Title, x, y, ui.label(T("À propos", "About")), th.title, th.title_shadow,
                     ui.px(th.shape.shadow_offset));
    ui.fill({x, y + title_h + ui.px(4), ui.px(96), std::max(2.0f, ui.px(4))}, th.accent);
    y += title_h + ui.px(24);

    // The photo, fading into the window on its right, in the theme's corners.
    const SDL_FRect ph{x, y, photo_w, photo_h};
    const bool photo_focus = *about == 0, photo_hover = hover_item == kHitAboutPhoto;
    if (!ui.picture("about_author", ph)) ui.fill(ph, th.field_dim);
    ui.hgradient({ph.x + ph.w * 0.6f, ph.y, ph.w * 0.4f + 1, ph.h}, solid.with_alpha(0), solid);
    const float cut = std::min(ui.px(th.shape.panel_corner) * 0.7f, photo_w * 0.2f);
    ui.mask_corners(ph, cut, solid);
    const ae::Frame frame = th.shape.panel_frame == ae::Frame::Brackets ? ae::Frame::Brackets : ae::Frame::Line;
    if (photo_focus) {
        if (th.decor.focus == ae::FocusMark::Glow && th.shape.glow > 0.0f) {
            const float glow = ui.px(th.shape.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
            ui.shape_outline({ph.x - glow, ph.y - glow, ph.w + 2 * glow, ph.h + 2 * glow}, th.focus_glow, glow,
                             0.0f, cut > 0.0f ? cut + glow * 0.41f : 0.0f);
        }
        ui.frame_shape(ph, cut, th.focus_border, std::max(2.0f, ui.px(3)), frame, ui.px(22));
    } else {
        ui.frame_shape(ph, cut, photo_hover ? th.hover_border : th.panel_border,
                       std::max(1.0f, ui.px(th.shape.border)), frame, ui.px(22));
    }
    // Under the photo, where it leads (Swarm shows it as a tooltip).
    const bool lit = photo_focus || photo_hover;
    std::string caption = "github.com/Kraran";
    if (th.decor.focus == ae::FocusMark::Cursor && photo_focus) caption = "> " + caption;
    ui.text_fit(ae::Font::Small, ph.x + ph.w / 2, ph.y + ph.h + ui.px(8), ph.w - ui.px(8), caption,
                lit ? th.accent : th.muted, ae::Align::Center);
    hits.push_back({{ph.x, ph.y, ph.w, ph.h + caption_h}, kHitAboutPhoto});

    // Beside it: logo, description, facts, note.
    const float ix = x + photo_w + gap;
    float iy = y;
    ui.logo(ix, iy, info_w, t);
    iy += logo_h + ui.px(14);
    iy += ui.paragraph(ae::Font::Small, ix, iy, info_w, desc, th.text) + ui.px(14);
    float label_w = 0;
    for (const Row& r : rows) label_w = std::max(label_w, ui.measure(ae::Font::Small, ui.label(r.label)).x);
    label_w += ui.px(24);
    for (const Row& r : rows) {
        ui.text(ae::Font::Small, ix, iy, ui.label(r.label), th.muted);
        const float val_w = std::max(ui.px(80), info_w - label_w);
        if (&r == &rows[3]) {
            const bool hl = hover_item == kHitAboutLink;
            const float tw = ui.text_fit(ae::Font::Small, ix + label_w, iy, val_w, r.value, hl ? th.title : th.accent);
            ui.fill({ix + label_w, iy + small - ui.px(3), tw, std::max(1.0f, ui.px(hl ? 2.0f : 1.0f))},
                    hl ? th.title : th.accent.alpha(0.6f));
            hits.push_back({{ix + label_w, iy, tw, small}, kHitAboutLink});
        } else {
            ui.text_fit(ae::Font::Small, ix + label_w, iy, val_w, r.value, th.text);
        }
        iy += row_h;
    }
    iy += ui.px(14);
    const SDL_FRect nb{ix, iy, info_w, note_h};
    ui.field_box(nb);
    float nx = ix + note_in;
    if (th.shape.box_stripe) {
        const float c2 = std::min(ui.px(th.shape.panel_corner), note_h / 2);
        ui.fill({ix, iy + c2, ui.px(4), note_h - 2 * c2}, th.accent);
        nx += ui.px(6);
    }
    ui.paragraph(ae::Font::Small, nx, iy + note_in, info_w - (nx - ix) - note_in, note, th.muted);
    y += body_h + ui.px(22);

    // The legal line, a separator, the three buttons.
    ui.paragraph(ae::Font::Small, x, y, ww - 2 * margin, legal, th.muted.alpha(0.85f));
    y += legal_h + ui.px(11);
    ui.fill({x, y, ww - 2 * margin, std::max(1.0f, ui.px(1.5f))}, th.panel_border);
    y += ui.px(11);
    const float bgap = ui.px(16), bw = (ww - 2 * margin - 2 * bgap) / 3;
    const char* labels[3] = {T("Profil GitHub", "GitHub profile"), T("Projet GitHub", "GitHub project"),
                             T("Fermer", "Close")};
    const int codes[3] = {kHitAboutProfile, kHitAboutProject, kHitAboutClose};
    for (int i = 0; i < 3; ++i) {
        const SDL_FRect r{x + float(i) * (bw + bgap), y, bw, bh};
        ae::Ui::ButtonState st;
        st.focused = *about == i + 1;
        st.hovered = hover_item == codes[i];
        ui.button(r, labels[i], "", ae::Glyph{}, st, t);
        hits.push_back({r, codes[i]});
    }
}

void App::draw() {
    if (rom_loaded && game_started && interpolating() && !selecting) upload_frame();
    const uint64_t t_render = SDL_GetTicksNS();
    if (capture_pending) osd_until = 0; // no old message in the capture
    compute_layout();
    ui.language = settings.language;
    hits.clear();
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    flash = std::max(0.0f, flash - 0.025f);
    if (selecting) {
        ui.backdrop(layout.w, layout.h, seconds(), 0.0f);
        draw_selector();
    } else {
        // With an artwork, the bezel is the backdrop: the rest stays black.
        if (!(game_started && artwork_active())) ui.backdrop(layout.w, layout.h, seconds(), flash);
        draw_game_area();
        draw_panel();
    }
    if (about) draw_about();
    if (!cmd.shot.empty() && seconds() >= cmd.shot_after) {
        save_shot(cmd.shot);
        running = false;
    }
    if (!test_shot.empty()) {
        save_shot(test_shot);
        test_shot.clear();
    }
    if (capture_pending) {
        capture_pending = false;
        take_capture();
    }
    if (capture_failed.exchange(false)) notify(T("Échec de la capture d'écran", "Screenshot failed"));
    const uint64_t t_present = SDL_GetTicksNS();
    perf.render += t_present - t_render;
    SDL_RenderPresent(renderer);
    uint64_t now = SDL_GetTicksNS();
    perf.present += now - t_present;
    if (perf.last_present) {
        const uint64_t gap = now - perf.last_present;
        perf.worst = std::max(perf.worst, gap);
        if (vsync && pacer.refresh > 0.0f && double(gap) > 1.5e9 / double(pacer.refresh)) ++perf.missed;
    }
    perf.last_present = now;
    ++perf.draws;
    update_hover();

    bool want_cursor = in_menu || selecting || !game_started || paused || now - mouse_moved_at < 2'000'000'000ull;
    if (want_cursor != cursor_visible) {
        cursor_visible = want_cursor;
        if (want_cursor) SDL_ShowCursor();
        else SDL_HideCursor();
    }
    if (stat_t0 == 0) stat_t0 = now;
    if (now - stat_t0 >= 1'000'000'000ull) {
        measured_fps = stat_frames * 1e9 / double(now - stat_t0);
        stat_frames = 0;
        stat_t0 = now;
        perf.roll();
        if (cmd.perf_log)
            SDL_Log("perf: game %.2f/s, %d draws/s, %d missed, per draw: emulate %.2f ms, picture %.2f ms, "
                    "render %.2f ms, present %.2f ms, worst gap %.1f ms",
                    measured_fps, perf.draws_per_s, perf.missed_per_s, perf.emulate_ms, perf.image_ms,
                    perf.render_ms, perf.present_ms, perf.worst_ms);
        if (cmd.perf_log)
            SDL_Log("perf: picture = compose %.2f + colour and afterglow %.2f + upload %.2f ms",
                    perf.compose_ms, perf.colour_ms, perf.upload_ms);
    }
}

} // namespace ae::app
