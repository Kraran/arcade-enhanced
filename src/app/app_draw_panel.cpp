#include "app.h"

// Drawing (panel and menu UI): side panel, hint bar, controls help,
// score table, initials entry, menu pages and grids, confirm and toast.

namespace ae::app {

float App::draw_info(float x, float y, float w) {
    const ae::Theme& th = ui.th();
    const float gap = ui.px(12);
    const float bw = (w - gap) / 2, bh = ui.line_height(ae::Font::Small) + ui.line_height(ae::Font::Score) +
                                           ui.px(20);
    auto box = [&](float bx, float by, const char* label, const std::string& value, const ae::Color* tint = nullptr) {
        ui.field_box({bx, by, bw, bh});
        if (th.shape.box_stripe) {
            const float cut = std::min(ui.px(th.shape.panel_corner), bh / 2);
            ui.fill({bx, by + cut, ui.px(4), bh - 2 * cut}, th.accent);
        }
        const float inner_w = std::max(ui.px(40), bw - ui.px(32));
        ui.text_fit(ae::Font::Small, bx + ui.px(16), by + ui.px(5), inner_w, ui.label(label), th.muted);
        ui.text_fit(ae::Font::Score, bx + ui.px(16), by + ui.px(12) + ui.line_height(ae::Font::Small), inner_w, value,
                    tint ? *tint : th.text);
    };
    bool running_game = game_running();
    box(x, y, second_player_turn() && running_game ? T("Score J2", "Score P2") : T("Score", "Score"),
        score_text(game_started ? current_score() : 0));
    box(x + bw + gap, y, T("Record", "High score"),
        score_text(std::max(best_score(), game_started ? board->high_score() : 0)));
    if (llander()) {
        // No ships and one player: the fuel left, and the mission.
        const auto& ll = static_cast<const ae::LunarLander&>(*board);
        // Low fuel: the number blinks red.
        static const ae::Color kAlarm{255, 74, 58, 255};
        const bool alarm = lander_fuel_alarm() && std::fmod(seconds(), 0.5) < 0.25;
        box(x, y + bh + gap, T("Carburant", "Fuel"), running_game ? std::to_string(ll.fuel()) : std::string("-"), alarm ? &kAlarm : nullptr);
        const std::string missions[4] = {T("Entraînement", "Training"), T("Cadet", "Cadet"), T("Prime", "Prime"),
                                         T("Commandant", "Command")};
        const int k = ll.mission();
        box(x + bw + gap, y + bh + gap, T("Mission", "Mission"), running_game && k >= 0 ? missions[k] : std::string("-"));
        return 2 * bh + gap;
    }
    std::string lives = running_game ? std::to_string(current_lives()) : std::string("-");
    box(x, y + bh + gap, T("Vies", "Lives"), lives);
    box(x + bw + gap, y + bh + gap, T("Joueurs", "Players"), running_game ? std::to_string(player_count()) : "-");
    return 2 * bh + gap;
}

SDL_GamepadButton App::hotkey_glyph_button() const {
    return select_is_hotkey() ? SDL_GAMEPAD_BUTTON_BACK : SDL_GAMEPAD_BUTTON_GUIDE;
}

std::vector<App::HintItem> App::hint_items() {
    std::vector<HintItem> h;
    const bool p = show_pad(), j = show_joy();
    auto K = [this](SDL_Scancode s) { return key_glyph(s); };
    auto B = [this](SDL_GamepadButton b) { return pad_glyph(b); };
    auto J = [this](ae::JoyRole r) { return joy_glyph(r); };
    // The same command on each device: keyboard key, gamepad button, joystick role.
    auto C = [&](SDL_Scancode k, SDL_GamepadButton b, ae::JoyRole r) { return j ? J(r) : p ? B(b) : K(k); };
    const ae::Glyph dpad_v{ae::Glyph::DpadVertical}, dpad_h{ae::Glyph::DpadHorizontal};
    if (initials_active()) {
        if (p || j) {
            // Most useful first: what does not fit is left out (the page explains the rest).
            h.push_back({{dpad_v}, T("Lettre", "Letter")});
            h.push_back({{C(SDL_SCANCODE_RETURN, confirm_button(), ae::JoyRole::Fire)}, T("Suivante", "Next")});
            h.push_back({{C(SDL_SCANCODE_RETURN, SDL_GAMEPAD_BUTTON_START, ae::JoyRole::Menu)}, T("Enregistrer", "Save")});
            h.push_back({{C(SDL_SCANCODE_ESCAPE, cancel_button(), ae::JoyRole::Back)}, T("Retour", "Back")});
        } else {
            h.push_back({{K(SDL_SCANCODE_UP), K(SDL_SCANCODE_DOWN)}, T("Lettre", "Letter")});
            h.push_back({{K(SDL_SCANCODE_RETURN)}, T("Enregistrer", "Save")});
            h.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Passer", "Skip")});
        }
        return h;
    }
    const ae::Glyph select = C(SDL_SCANCODE_RETURN, confirm_button(), ae::JoyRole::Fire);
    const ae::Glyph cancel = C(SDL_SCANCODE_ESCAPE, cancel_button(), ae::JoyRole::Back);
    if (selecting && !about) {
        if (confirm) {
            h.push_back({{select}, T("Valider", "Select")});
            h.push_back({{cancel}, T("Annuler", "Cancel")});
            return h;
        }
        if (p || j) h.push_back({{dpad_h, dpad_v}, T("Choisir", "Move")});
        else h.push_back({{K(SDL_SCANCODE_LEFT), K(SDL_SCANCODE_RIGHT)}, T("Choisir", "Move")});
        h.push_back({{select}, T("Jouer", "Play")});
        h.push_back({{cancel}, rom_loaded && game_started ? T("Retour", "Back") : T("Quitter", "Quit")});
        return h;
    }
    const bool skippable = !paused && spiders_intro();
    if (about) {
        if (p || j) h.push_back({{dpad_v, dpad_h}, T("Choisir", "Move")});
        else h.push_back({{K(SDL_SCANCODE_UP), K(SDL_SCANCODE_DOWN)}, T("Choisir", "Move")});
        h.push_back({{select}, T("Valider", "Select")});
        h.push_back({{cancel}, T("Fermer", "Close")});
    } else if (confirm) {
        h.push_back({{select}, T("Valider", "Select")});
        h.push_back({{cancel}, T("Annuler", "Cancel")});
    } else if (in_menu && (capture_key_for || capture_button_for || capture_joy_for)) {
        h.push_back({{}, capture_key_for      ? T("Appuie sur une touche", "Press a key")
                         : capture_button_for ? T("Appuie sur un bouton", "Press a button")
                                              : T("Appuie sur un bouton du joystick", "Press a joystick button")});
        h.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Annuler", "Cancel")});
    } else if (in_menu) {
        const MenuItem& it = current_page().items[size_t(current_page().cursor)];
        if (p || j) h.push_back({{dpad_v}, T("Choisir", "Move")});
        else h.push_back({{K(SDL_SCANCODE_UP), K(SDL_SCANCODE_DOWN)}, T("Choisir", "Move")});
        if (it.adjust && it.is_enabled()) {
            if (p || j) h.push_back({{dpad_h}, T("Régler", "Change")});
            else h.push_back({{K(SDL_SCANCODE_LEFT), K(SDL_SCANCODE_RIGHT)}, T("Régler", "Change")});
        }
        h.push_back({{select}, T("Valider", "Select")});
        if (stack.size() > 1 || game_started) h.push_back({{cancel}, T("Retour", "Back")});
    } else if (replaying()) {
        h.push_back({{select}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
        h.push_back({{cancel}, T("Retour", "Back")});
    } else if (j) {
        if (skippable) h.push_back({{J(ae::JoyRole::Fire)}, T("Passer", "Skip")});
        h.push_back({{J(ae::JoyRole::Back)}, T("Menu", "Menu")});
        h.push_back({{J(ae::JoyRole::Menu)}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
    } else if (p) {
        const ae::Glyph hk = B(hotkey_glyph_button());
        if (skippable) h.push_back({{B(settings.buttons[size_t(ae::Action::Fire)])}, T("Passer", "Skip")});
        h.push_back({{B(SDL_GAMEPAD_BUTTON_START)}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
        h.push_back({{B(SDL_GAMEPAD_BUTTON_GUIDE)}, T("Menu", "Menu")});
        h.push_back({{hk, B(SDL_GAMEPAD_BUTTON_START)}, T("Quitter", "Quit")});
    } else {
        if (skippable) h.push_back({{K(settings.keys[size_t(ae::Action::Fire)])}, T("Passer", "Skip")});
        h.push_back({{K(SDL_SCANCODE_F1)}, T("Menu", "Menu")});
        h.push_back({{K(SDL_SCANCODE_P)}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
        h.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Quitter", "Quit")});
        h.push_back({{K(SDL_SCANCODE_F)}, T("Plein écran", "Fullscreen")});
    }
    return h;
}

void App::draw_hint_bar(float x, float y, float w, float h) {
    const ae::Theme& th = ui.th();
    ui.fill({x, y, w, std::max(1.0f, ui.px(2))}, th.bar_line);
    float gh = ui.px(34);
    float cy = y + h / 2 + ui.px(2);
    float cx = x;
    float lh = ui.line_height(ae::Font::Small);
    for (const HintItem& it : hint_items()) {
        float need = ui.measure(ae::Font::Small, it.text).x;
        for (const auto& g : it.glyphs) need += ui.glyph_width(gh, g) + ui.px(6);
        if (cx + need > x + w) break;
        for (const auto& g : it.glyphs) cx += ui.glyph(cx, cy, gh, g) + ui.px(6);
        cx += ui.px(4);
        cx += ui.text(ae::Font::Small, cx, cy - lh / 2, it.text, th.text);
        cx += ui.px(28);
    }
}

void App::draw_controls_help(float x, float y, float w, float bottom) {
    const ae::Theme& th = ui.th();
    ui.text(ae::Font::Heading, x, y, ui.label(T("Commandes", "Controls")), th.title);
    y += ui.line_height(ae::Font::Heading) + ui.px(10);
    bool p = show_pad();
    float gh = ui.px(36), row = std::max(gh, ui.line_height(ae::Font::Body)) + ui.px(10);
    auto act = [&](ae::Action a) {
        return p ? pad_glyph(settings.buttons[size_t(a)]) : key_glyph(key_of(a));
    };
    std::vector<std::pair<std::vector<ae::Glyph>, std::string>> rows;
    const bool four = info().four_way;
    if (p && four) rows.push_back({{ae::Glyph{ae::Glyph::DpadHorizontal}, ae::Glyph{ae::Glyph::DpadVertical}, ae::Glyph{ae::Glyph::Stick}}, T("Déplacer", "Move")});
    else if (p) rows.push_back({{ae::Glyph{ae::Glyph::DpadHorizontal}, ae::Glyph{ae::Glyph::Stick}}, T("Déplacer", "Move")});
    else if (four) rows.push_back({{act(ae::Action::Left), act(ae::Action::Right), act(ae::Action::Up), act(ae::Action::Down)}, T("Déplacer", "Move")});
    else rows.push_back({{act(ae::Action::Left), act(ae::Action::Right)}, T("Déplacer", "Move")});
    if (info().has_button(0)) rows.push_back({{act(ae::Action::Fire)}, dkong() ? T("Sauter", "Jump") : T("Tirer", "Fire")});
    if (info().has_button(1)) rows.push_back({{act(ae::Action::Thrust)}, action_name(ae::Action::Thrust)});
    if (info().has_button(2) && !info().has_button(1))
        rows.push_back({{act(ae::Action::Shield), act(ae::Action::Thrust)}, action_name(ae::Action::Shield)});
    else if (info().has_button(2))
        rows.push_back({{act(ae::Action::Shield)}, action_name(ae::Action::Shield)});
    for (const auto a : {ae::Action::Hyperspace, ae::Action::Reverse})
        if (info().has_button(a == ae::Action::Hyperspace ? 3 : 4)) rows.push_back({{act(a)}, action_name(a)});
    rows.push_back({{act(ae::Action::Start1)}, action_name(ae::Action::Start1)});
    rows.push_back({{act(ae::Action::Start2)}, action_name(ae::Action::Start2)});
    // The shortcuts, RetroBat's: hotkey (Select) + a button on a gamepad.
    const ae::Glyph hk = pad_glyph(hotkey_glyph_button());
    auto P = [this](SDL_GamepadButton b) { return pad_glyph(b); };
    auto K = [this](SDL_Scancode sc) { return key_glyph(sc); };
    if (settings.rewind_seconds > 0) {
        if (p) rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_DPAD_LEFT)}, T("Retour arrière", "Rewind")});
        else rows.push_back({{K(SDL_SCANCODE_BACKSPACE)}, T("Retour arrière", "Rewind")});
    }
    if (p) rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)}, T("Avance rapide", "Fast forward")});
    else rows.push_back({{K(SDL_SCANCODE_L)}, T("Avance rapide", "Fast forward")});
    if (p) {
        rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_WEST), P(SDL_GAMEPAD_BUTTON_NORTH)}, T("Sauver / charger l'état", "Save / load state")});
        rows.push_back({{hk, ae::Glyph{ae::Glyph::DpadVertical}}, T("Emplacement", "Slot")});
        rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_RIGHT_STICK)}, T("Capture d'écran", "Screenshot")});
        rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_START)}, T("Quitter", "Quit")});
    } else {
        rows.push_back({{K(SDL_SCANCODE_F2), K(SDL_SCANCODE_F4)}, T("Sauver / charger l'état", "Save / load state")});
        rows.push_back({{K(SDL_SCANCODE_F6), K(SDL_SCANCODE_F7)}, T("Emplacement", "Slot")});
        rows.push_back({{K(SDL_SCANCODE_F8)}, T("Capture d'écran", "Screenshot")});
        rows.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Quitter", "Quit")});
    }
    // Labels line up after the widest group of glyphs.
    float column = 0.0f;
    for (const auto& [glyphs, label] : rows) {
        float gw = 0.0f;
        for (const auto& g : glyphs) gw += ui.glyph_width(gh, g) + ui.px(6);
        column = std::max(column, gw);
    }
    column += ui.px(16);
    for (const auto& [glyphs, label] : rows) {
        if (y + row > bottom) break;
        float cx = x;
        for (const auto& g : glyphs) cx += ui.glyph(cx, y + row / 2, gh, g) + ui.px(6);
        ui.text_fit(ae::Font::Body, x + column, y + (row - ui.line_height(ae::Font::Body)) / 2,
                    std::max(ui.px(80), w - column), label, th.text);
        y += row;
    }

    // A button for the mouse.
    float bh = ui.px(58);
    if (y + ui.px(16) + bh <= bottom) {
        SDL_FRect r{x, y + ui.px(16), w, bh};
        ae::Ui::ButtonState st;
        st.hovered = hover_item == kHitOpenMenu;
        ui.button(r, T("Menu", "Menu"), "", ae::Glyph{}, st, seconds());
        hits.push_back({r, kHitOpenMenu});
    }
}

float App::draw_score_table(float x, float y, float w, float avail) {
    const ae::Theme& th = ui.th();
    ae::Font f = ae::Font::Body;
    float row = ui.line_height(f) + ui.px(4);
    const float head = ui.line_height(ae::Font::Small) + ui.px(6);
    if (head + row * ae::Scoreboard::kSize > avail) {
        f = ae::Font::Small;
        row = std::max(ui.line_height(f), (avail - head) / float(ae::Scoreboard::kSize));
    }
    const float lh = ui.line_height(f);
    const float c_rank = x + ui.px(26), c_name = x + w * 0.32f, c_score = x + w - ui.px(10);
    ui.text(ae::Font::Small, c_rank, y, ui.label(T("Rang", "Rank")), th.muted);
    ui.text(ae::Font::Small, c_name, y, ui.label(T("Initiales", "Initials")), th.muted);
    ui.text(ae::Font::Small, c_score, y, ui.label(T("Score", "Score")), th.muted, ae::Align::Right);
    y += head;
    const auto& e = scoreboard.entries();
    const float pulse = 0.5f + 0.5f * float(std::sin(seconds() * 5.0));
    for (int i = 0; i < ae::Scoreboard::kSize; ++i) {
        const float ry = y + row * float(i), ty = ry + (row - lh) / 2;
        const bool has = i < int(e.size());
        const bool fresh = has && std::find(fresh_ranks.begin(), fresh_ranks.end(), i) != fresh_ranks.end();
        if (fresh) {
            ae::Color bar = th.accent;
            bar.a = uint8_t(40 + 60 * pulse);
            ui.fill({x, ry, w, row}, bar);
            const float a = row * 0.22f, cy = ry + row / 2;
            ui.triangle({x + ui.px(6), cy - a}, {x + ui.px(6), cy + a}, {x + ui.px(6) + a * 1.4f, cy}, th.accent);
        } else if (i % 2 == 0) {
            ae::Color band = th.field_dim;
            band.a = uint8_t(band.a / 2);
            ui.fill({x, ry, w, row}, band);
        }
        const ae::Color c = !has ? th.muted : (fresh || i == 0) ? th.accent : th.text;
        char rank[8];
        SDL_snprintf(rank, sizeof rank, "%02d", i + 1);
        ui.text_tabular(f, c_rank, ty, rank, c);
        ui.text(f, c_name, ty, has ? e[size_t(i)].initials : "- - -", c);
        // The score keeps clear of the initials, whatever its length.
        const float score_w = c_score - (c_name + ui.measure(f, "WWW").x + ui.px(14));
        ui.text_tabular(f, c_score, ty, has ? score_text(e[size_t(i)].score) : std::string("----"), c,
                        ae::Align::Right, std::max(ui.px(40), score_w));
    }
    return head + row * float(ae::Scoreboard::kSize);
}

void App::draw_initials(float x, float y, float w, float bottom) {
    if (!initials) return;
    const ae::Theme& th = ui.th();
    const double t = seconds();
    const float gap = ui.px(22);
    const float tw = std::min(ui.px(124), (w - 2 * gap) / 3), tht = tw * 1.3f;
    const float arrow = ui.px(14);
    float tx = x + (w - 3 * tw - 2 * gap) / 2;
    y += arrow + ui.px(10);
    const float glow = 0.5f + 0.5f * float(std::sin(t * 6.0));
    for (int i = 0; i < 3; ++i) {
        SDL_FRect r{tx + float(i) * (tw + gap), y, tw, tht};
        const bool on = i == initials->cursor();
        if (on) {
            ui.shape_fill(r, th.focus_top, th.focus_bottom, 0.0f, ui.px(th.shape.panel_corner));
            ae::Color b = th.focus_border;
            b.a = uint8_t(150 + 105 * glow);
            ui.shape_outline(r, b, std::max(2.0f, ui.px(3)), 0.0f, ui.px(th.shape.panel_corner));
            const float mx = r.x + r.w / 2;
            ui.triangle({mx - arrow, r.y - ui.px(8)}, {mx + arrow, r.y - ui.px(8)}, {mx, r.y - ui.px(8) - arrow},
                        th.accent);
            const float by = r.y + r.h + ui.px(8);
            ui.triangle({mx - arrow, by}, {mx + arrow, by}, {mx, by + arrow}, th.accent);
        } else {
            ui.field_box(r);
        }
        const std::string letter(1, initials->text()[size_t(i)]);
        const float lh = ui.line_height(ae::Font::Title);
        ui.text(ae::Font::Title, r.x + r.w / 2, r.y + (r.h - lh) / 2, letter, on ? th.focus_text : th.text,
                ae::Align::Center);
        hits.push_back({r, kHitInitialsLetter - i});
    }
    y += tht + arrow + ui.px(26);
    const std::string help = show_joy()
        ? T("Le joystick change la lettre (haut, bas) et la place (gauche, droite). Le bouton de tir passe à "
            "la lettre suivante et enregistre sur la dernière, le bouton Retour revient en arrière.",
            "The stick changes the letter (up, down) and the place (left, right). The fire button moves on "
            "and saves on the last letter, the Back button goes back.")
        : show_pad()
        ? T("Haut et bas changent la lettre, gauche et droite la place. A passe à la lettre suivante et "
            "enregistre sur la dernière, B revient en arrière.",
            "Up and down change the letter, left and right the place. A moves on and saves on the last "
            "letter, B goes back.")
        : T("Tape tes initiales, ou choisis chaque lettre avec haut et bas, la place avec gauche et droite. "
            "Entrée enregistre.",
            "Type your initials, or pick each letter with up and down, the place with left and right. "
            "Enter saves.");
    y += ui.paragraph(ae::Font::Small, x, y, w, help, th.muted) + ui.px(20);
    const float bh = ui.px(56);
    if (y + bh > bottom) return;
    const float bw = (w - ui.px(16)) / 2;
    for (int i = 0; i < 2; ++i) {
        SDL_FRect r{x + float(i) * (bw + ui.px(16)), y, bw, bh};
        const int code = i == 0 ? kHitInitialsSave : kHitInitialsSkip;
        ae::Ui::ButtonState st;
        st.hovered = hover_item == code;
        ui.button(r, i == 0 ? T("Enregistrer", "Save") : T("Passer", "Skip"), "", ae::Glyph{}, st, t);
        hits.push_back({r, code});
    }
}

bool App::attract_scores_turn() const {
    return !replaying() && !scoreboard.entries().empty() && game_started && !game_running() && !launcher.busy() &&
           std::fmod(seconds(), 20.0) >= 10.0;
}

void App::draw_menu_page(float x, float y, float w, float bottom) {
    const ae::Theme& th = ui.th();
    MenuPage& p = current_page();
    ui.text_fit_shadowed(ae::Font::Heading, x, y, w, ui.label(p.title), th.title, th.title_shadow,
                         ui.px(th.shape.shadow_offset * 0.5f));
    y += ui.line_height(ae::Font::Heading) + ui.px(6);
    if (p.note) {
        std::string n = p.note();
        if (!n.empty()) y += ui.paragraph(ae::Font::Small, x, y, w, n, th.muted);
    }
    y += ui.px(10);
    if (p.body && (stack.back() != Page::Rom || !rom_loaded)) {
        const std::string b = p.body();
        if (!b.empty()) y += ui.paragraph(ae::Font::Small, x, y, w, b, th.text) + ui.px(16);
    }
    if (stack.back() == Page::Initials) {
        draw_initials(x, y, w, bottom);
        return;
    }
    if (stack.back() == Page::Scores) {
        const float button = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
        y += draw_score_table(x, y, w, bottom - y - button - ui.px(20)) + ui.px(20);
    } else if (stack.back() == Page::Stats || stack.back() == Page::Achievements || stack.back() == Page::AllStats) {
        const float button = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
        const float avail = bottom - y - float(p.items.size()) * (button + ui.px(10)) - ui.px(10);
        y += (stack.back() == Page::Stats          ? draw_stats_table(x, y, w, avail)
              : stack.back() == Page::Achievements ? draw_achievements(x, y, w, avail)
                                                   : draw_all_stats(x, y, w, avail)) + ui.px(20);
    }

    const float bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
    const float gap = ui.px(10);
    if (p.columns > 1) {
        draw_menu_grid(p, x, y, w, bh, gap);
        return;
    }
    const float hh = ui.line_height(ae::Font::Small) + ui.px(8); // group title row
    int n = int(p.items.size());
    if (n > 1 && !p.items.back().positions.empty()) {
        // The switch keeps its place at the bottom, a line between it and the
        // others, whatever the list scrolled above it.
        --n;
        const float sh = std::max(ui.px(60), ui.line_height(ae::Font::Small) + ui.px(28));
        const float top = bottom - sh - ui.px(4);
        ui.fill({x, top - ui.px(20), w, std::max(1.0f, ui.px(1.5f))}, th.panel_border);
        draw_switch(p.items[size_t(n)], n, p.cursor == n && !confirm && !about, {x, top, w, sh});
        bottom = top - ui.px(34);
    }
    const int cursor = p.cursor < n ? p.cursor : std::min(p.scroll, n - 1); // on the switch: the list stays put
    auto row_h = [&](int i) { return p.items[size_t(i)].header ? hh : bh; };
    // How many rows from first fit above bottom.
    auto fit_from = [&](int first) {
        float used = 0;
        int k = first;
        while (k < n && used + row_h(k) <= bottom - y + ui.px(1)) used += row_h(k++) + gap;
        return std::max(1, k - first);
    };
    if (cursor < p.scroll) p.scroll = cursor;
    // Keep the group title above the focused line in view.
    if (p.scroll == cursor && p.scroll > 0 && p.items[size_t(p.scroll - 1)].header) --p.scroll;
    while (p.scroll < n - 1 && cursor >= p.scroll + fit_from(p.scroll)) ++p.scroll;
    // Fill the panel when scrolled too far down.
    while (p.scroll > 0 && fit_from(p.scroll - 1) >= n - (p.scroll - 1) && cursor >= p.scroll - 1) --p.scroll;
    int visible = fit_from(p.scroll);
    // A group title is never the last line shown, away from its lines.
    while (visible > 1 && p.items[size_t(p.scroll + visible - 1)].header) --visible;
    const double t = seconds();
    for (int i = p.scroll; i < std::min(n, p.scroll + visible); ++i) {
        const MenuItem& it = p.items[size_t(i)];
        if (it.header) {
            const float ty = y + hh - ui.line_height(ae::Font::Small) - ui.px(4);
            ui.text_fit(ae::Font::Small, x + ui.px(4), ty, std::max(ui.px(40), w - ui.px(8)), ui.label(it.label()), th.muted);
            ui.fill({x, y + hh - ui.px(2), w, std::max(1.0f, ui.px(1.5f))}, th.panel_border);
            y += hh + gap;
            continue;
        }
        SDL_FRect r{x, y, w, bh};
        ae::Ui::ButtonState st;
        st.focused = i == p.cursor && !confirm && !about;
        st.hovered = i == hover_item;
        st.enabled = it.is_enabled();
        st.adjustable = bool(it.adjust);
        if (it.slider) st.slider = it.slider();
        st.submenu = it.submenu;
        st.flag = it.flag;
        if (it.value_flag) st.value_flag = it.value_flag();
        st.checked = it.checked && it.checked();
        ae::Glyph g = it.glyph ? it.glyph() : ae::Glyph{};
        std::string value = it.value ? it.value() : std::string();
        ui.button(r, it.label(), value, g, st, t);
        Hit hit{r, i};
        if (it.slide) {
            const SDL_FRect tr = ui.slider_track(r);
            hit.slide_x0 = tr.x;
            hit.slide_x1 = tr.x + tr.w;
        } else if (it.adjust) { // left third of the value area decreases
            hit.minus_x0 = r.x + r.w * 0.55f;
            hit.minus_x1 = r.x + r.w * 0.72f;
        }
        hits.push_back(hit);
        y += bh + gap;
    }
    // More items above or below.
    float a = ui.px(9);
    float mx = x + w / 2;
    if (p.scroll + visible < n) {
        float yy = y - gap + ui.px(4);
        ui.triangle({mx - a, yy}, {mx + a, yy}, {mx, yy + a}, th.accent);
    }
}

void App::draw_switch(const MenuItem& item, int index, bool focused, const SDL_FRect& r) {
    const int count = int(item.positions.size()), target = item.position();
    const uint64_t now = SDL_GetTicksNS();
    const float dt = float(now - switch_step_at) * 1e-9f;
    if (switch_step_at == 0 || dt > 0.3f) { // the page has just opened: no glide
        switch_pos = float(target);
        switch_speed = 0.0f;
        switch_target = target;
    } else {
        if (target != switch_target) {
            switch_target = target;
            switch_changed = seconds();
        }
        constexpr float kStiff = 19.0f, kDamp = 0.72f; // goes a little past, then settles
        for (float left = std::min(dt, 0.05f); left > 0.0f; left -= 0.004f) {
            const float h = std::min(left, 0.004f);
            switch_speed += (kStiff * kStiff * (float(target) - switch_pos) - 2.0f * kDamp * kStiff * switch_speed) * h;
            switch_pos += switch_speed * h;
        }
    }
    switch_step_at = now;
    ae::Ui::SwitchState st;
    st.focused = focused;
    st.hovered = hover_item == index ? hover_position : -1;
    st.position = switch_pos;
    st.speed = switch_speed;
    st.since_change = float(std::min(10.0, seconds() - switch_changed));
    ui.profile_switch(r, item.positions, st, seconds());
    const float seg = r.w / float(count);
    for (int i = 0; i < count; ++i) {
        Hit hit{{r.x + seg * float(i), r.y, seg, r.h}, index};
        hit.position = i;
        hits.push_back(hit);
    }
}

void App::draw_menu_grid(MenuPage& p, float x, float y, float w, float bh, float gap) {
    const int count = int(p.items.size()) - 1, cols = p.columns;
    const float cw = (w - gap * float(cols - 1)) / float(cols);
    const double t = seconds();
    for (int i = 0; i <= count; ++i) {
        const MenuItem& it = p.items[size_t(i)];
        const int row = i < count ? i / cols : (count + cols - 1) / cols;
        const SDL_FRect r = i < count ? SDL_FRect{x + float(i % cols) * (cw + gap), y + float(row) * (bh + gap), cw, bh}
                                      : SDL_FRect{x, y + float(row) * (bh + gap), w, bh};
        ae::Ui::ButtonState st;
        st.focused = i == p.cursor && !confirm && !about;
        st.hovered = i == hover_item;
        st.enabled = it.is_enabled();
        st.flag = it.flag;
        st.checked = it.checked && it.checked();
        ui.button(r, it.label(), std::string(), ae::Glyph{}, st, t);
        hits.push_back(Hit{r, i});
    }
    p.scroll = 0;
}

void App::draw_confirm(float x, float y, float w) {
    const ae::Theme& th = ui.th();
    float inset = ui.px(24);
    float qh = ui.paragraph(ae::Font::Body, -10000, -10000, w - 2 * inset, confirm->question, th.text);
    float bh = ui.px(56);
    float h = inset + qh + ui.px(20) + bh + inset;
    SDL_FRect box{x, y, w, h};
    ui.dialog_box(box);
    ui.paragraph(ae::Font::Body, x + inset, y + inset, w - 2 * inset, confirm->question, th.text);
    float bw = (w - 2 * inset - ui.px(16)) / 2, by = y + inset + qh + ui.px(20);
    const double t = seconds();
    for (int i = 0; i < 2; ++i) {
        SDL_FRect r{x + inset + float(i) * (bw + ui.px(16)), by, bw, bh};
        ae::Ui::ButtonState st;
        st.focused = confirm->choice == i;
        st.hovered = hover_item == (i == 0 ? kHitConfirmYes : kHitConfirmNo);
        ui.button(r, i == 0 ? T("Oui", "Yes") : T("Non", "No"), "", ae::Glyph{}, st, t);
        hits.push_back({r, i == 0 ? kHitConfirmYes : kHitConfirmNo});
    }
}

void App::draw_toast(float x, float y_bottom, float w) {
    if (SDL_GetTicksNS() >= osd_until) return;
    const ae::Theme& th = ui.th();
    float inset = ui.px(14);
    float th_ = ui.paragraph(ae::Font::Small, -10000, -10000, w - 2 * inset, osd, th.text);
    SDL_FRect r{x, y_bottom - th_ - 2 * inset, w, th_ + 2 * inset};
    ui.dialog_box(r);
    ui.paragraph(ae::Font::Small, x + inset, r.y + inset, w - 2 * inset, osd, th.text);
}

ae::Color App::th_title() const { return ui.th().title; }

void App::draw_panel() {
    const SDL_FRect& P = layout.panel;
    const bool overlay = !layout.side;
    if (overlay && (!in_menu || menu_folded)) {
        draw_toast(P.x, layout.h - ui.px(30), P.w);
        return;
    }
    if (panel_hidden()) {
        draw_toast((layout.w - P.w) / 2, layout.h - ui.px(30), P.w);
        return;
    }
    if (overlay) ui.fill({0, 0, layout.w, layout.h}, ae::Color{0, 0, 0, 120});
    ui.panel_box(P);
    const float inset = ui.px(34);
    const float x = P.x + inset, w = P.w - 2 * inset;
    float y = P.y + inset;
    const double t = seconds();
    // Sub-pages take the whole panel height: no logo, no score boxes.
    const bool full_page = in_menu && !stack.empty() && (stack.size() > 1 || stack.back() == Page::Scores);
    if (!full_page) {
        ui.logo(x, y, w, t);
        // Clicking the logo opens About, as in Swarm Attack.
        hits.push_back({{x, y, w * 0.8f, ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading)},
                        kHitLogo});
        y += ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(14);
        // The game played, as on the selection screen.
        ui.text_fit(ae::Font::Small, x, y, w,
                    ui.label(std::string(info().title) + " · " + info().maker + " " + std::to_string(info().year)),
                    ui.th().muted);
        y += ui.line_height(ae::Font::Small) + ui.px(12);
        y += draw_info(x, y, w) + ui.px(26);
    }

    const float hint_h = ui.px(58);
    const float hint_y = P.y + P.h - inset - hint_h + ui.px(14);
    const float bottom = hint_y - ui.px(14);
    if (in_menu) {
        draw_menu_page(x, y, w, bottom);
    } else if (replaying()) {
        draw_replay_help(x, y, w, bottom);
    } else if (attract_scores_turn()) {
        ui.text(ae::Font::Heading, x, y, ui.label(T("Meilleurs scores", "Best scores")), th_title());
        const float top = y + ui.line_height(ae::Font::Heading) + ui.px(10);
        draw_score_table(x, top, w, bottom - top);
    } else {
        draw_controls_help(x, y, w, bottom);
    }
    if (confirm) {
        ui.fill({P.x + ui.px(2), y - ui.px(8), P.w - ui.px(4), bottom - y + ui.px(8)},
                ui.th().panel.with_alpha(215));
        draw_confirm(x, y + ui.px(60), w);
    }
    draw_toast(x, bottom, w);
    draw_hint_bar(x, hint_y, w, hint_h);
}

} // namespace ae::app
