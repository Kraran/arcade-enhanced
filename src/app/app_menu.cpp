#include "app.h"

// Menu: opening and closing the menu, moving through pages and grids,
// confirmation and About dialogs, and menu helpers and actions.

namespace ae::app {

bool App::game_in_progress() const { return rom_loaded && !replaying() && (game_running() || launcher.busy()); }

Page App::root_page() const { return game_in_progress() ? Page::Pause : Page::Home; }

void App::open_menu(Page p) {
    in_menu = true;
    confirm.reset();
    about.reset();
    stack = {root_page()};
    if (p == Page::Replays) refresh_replays();
    if (p != Page::Home && p != stack.front()) stack.push_back(p);
    auto& page = pages[size_t(stack.back())];
    page.cursor = first_enabled(page, 0, 1);
    page.scroll = 0;
    last_words = 0;
    audio.pause(true);
}

void App::close_menu() {
    if (!game_started) return; // nothing to go back to
    in_menu = false;
    last_words = 0;
    stack.clear();
    confirm.reset();
    about.reset();
    capture_key_for.reset();
    capture_button_for.reset();
    capture_joy_for.reset();
    // The menu is the pause: leaving it resumes the game, whatever paused it.
    paused = false;
    audio.pause(false);
    // A start button still held from closing the menu does not start a game.
    start1_was_held = start2_was_held = true;
    // Nor does the button that picked Continue fire a shot.
    fire_blocked = true;
    save_settings();
}

void App::push_page(Page p) {
    if (p == Page::Replays) refresh_replays();
    stack.push_back(p);
    auto& page = pages[size_t(p)];
    page.cursor = first_enabled(page, 0, 1);
    if (p == Page::Scores) page.cursor = int(page.items.size()) - 1; // "Back", not "Clear"
    if (p == Page::Language) page.cursor = settings.language;
    if (p == Page::GameLanguage) page.cursor = settings.game_language;
    page.scroll = 0;
    beep(UiSound::Select);
}

void App::back() {
    if (about) {
        close_about();
        return;
    }
    if (confirm) {
        confirm.reset();
        beep(UiSound::Back);
        return;
    }
    if (capture_key_for || capture_button_for || capture_joy_for) {
        capture_key_for.reset();
        capture_button_for.reset();
        capture_joy_for.reset();
        return;
    }
    save_settings();
    if (stack.size() > 1) {
        stack.pop_back();
        beep(UiSound::Back);
    } else if (game_started) {
        close_menu();
        beep(UiSound::Back);
    }
}

void App::ask(const std::string& question, std::function<void()> yes) {
    confirm = Confirm{question, std::move(yes), 1};
    beep(UiSound::Toggle);
}

void App::open_about() {
    if (initials_active()) return;
    if (!in_menu) open_menu();
    confirm.reset();
    capture_key_for.reset();
    capture_button_for.reset();
    capture_joy_for.reset();
    about = about_button = 3;
    beep(UiSound::Select);
}

void App::close_about() {
    about.reset();
    beep(UiSound::Back);
}

void App::about_move(int vertical, int horizontal) {
    int c = *about;
    if (vertical < 0) c = 0;
    else if (vertical > 0 && c == 0) c = about_button;
    else if (horizontal != 0) c = c == 0 ? (horizontal > 0 ? 1 : 0) : 1 + ((c - 1 + horizontal) % 3 + 3) % 3;
    if (c == *about) return;
    about = c;
    if (c > 0) about_button = c;
    beep(UiSound::Move);
}

void App::about_activate() {
    switch (*about) {
    case 0: case 1: open_link(kAuthorUrl); break;
    case 2: open_link(kProjectUrl); break;
    default: close_about(); break;
    }
}

void App::open_link(const char* url) {
    beep(UiSound::Select);
    if (SDL_getenv("AE_TEST_INPUT")) {
        SDL_Log("OPEN_URL %s", url);
        return;
    }
    if (!SDL_OpenURL(url)) notify(T("Impossible d'ouvrir le lien", "Cannot open the link"));
}

int App::first_enabled(const MenuPage& p, int from, int dir) {
    int n = int(p.items.size());
    for (int i = 0; i < n; ++i) {
        int idx = ((from + dir * i) % n + n) % n;
        if (p.items[size_t(idx)].is_enabled()) return idx;
    }
    return 0;
}

MenuPage& App::current_page() { return pages[size_t(stack.back())]; }

void App::menu_move(int dir) {
    if (about) {
        about_move(dir, 0);
        return;
    }
    if (confirm) {
        confirm->choice = 1 - confirm->choice;
        beep(UiSound::Move);
        return;
    }
    auto& p = current_page();
    int c = p.columns > 1 ? grid_step(p, dir, 0) : first_enabled(p, p.cursor + dir, dir);
    if (c != p.cursor) beep(UiSound::Move);
    p.cursor = c;
}

int App::grid_step(const MenuPage& p, int vertical, int horizontal) {
    const int count = int(p.items.size()) - 1, cols = p.columns, from = p.cursor;
    if (horizontal != 0) {
        if (from >= count) return from;
        const int col = from % cols, other = from + horizontal;
        if (col + horizontal < 0 || col + horizontal >= cols || other >= count) return from;
        return other;
    }
    if (from >= count) { // on Back
        if (vertical > 0) return 0;
        const int last_row = (count - 1) / cols * cols;
        return last_row;
    }
    const int next = from + vertical * cols;
    if (next >= count) return count;
    if (next < 0) return count; // wraps to Back, as the list does
    return next;
}

void App::menu_jump(int dir) {
    if (confirm || about) return;
    auto& p = current_page();
    int c = p.cursor;
    for (int moved = 0, i = p.cursor + dir; i >= 0 && i < int(p.items.size()) && moved < 5; i += dir)
        if (p.items[size_t(i)].is_enabled()) {
            c = i;
            ++moved;
        }
    if (c != p.cursor) beep(UiSound::Move);
    p.cursor = c;
}

void App::menu_adjust(int dir) {
    if (about) {
        about_move(0, dir);
        return;
    }
    if (confirm) {
        confirm->choice = dir < 0 ? 0 : 1;
        beep(UiSound::Move);
        return;
    }
    if (current_page().columns > 1) {
        auto& p = current_page();
        const int c = grid_step(p, 0, dir);
        if (c != p.cursor) beep(UiSound::Move);
        p.cursor = c;
        return;
    }
    auto& item = current_page().items[size_t(current_page().cursor)];
    if (item.is_enabled() && item.adjust) {
        item.adjust(dir);
        beep(UiSound::Toggle);
    }
}

void App::menu_activate() {
    if (about) {
        about_activate();
        return;
    }
    if (confirm) {
        Confirm c = *confirm;
        confirm.reset();
        if (c.choice == 0) {
            beep(UiSound::Select);
            c.yes();
        } else {
            beep(UiSound::Back);
        }
        return;
    }
    auto& item = current_page().items[size_t(current_page().cursor)];
    if (!item.is_enabled()) {
        beep(UiSound::Error);
        return;
    }
    if (item.activate) {
        item.activate();
    } else if (item.adjust) {
        item.adjust(1);
        beep(UiSound::Toggle);
    }
}

std::string App::on_off(bool v) const { return v ? T("Oui", "On") : T("Non", "Off"); }

std::string App::level_text(int v) const { return v == 0 ? std::string(T("Non", "Off")) : std::to_string(v) + " / 10"; }

std::string App::profile_name(int p) const {
    return p == ae::ProfileOriginal ? T("Original", "Original")
           : p == ae::ProfileEnhanced ? T("Enhanced", "Enhanced")
                                      : T("Personnalisé", "Custom");
}

void App::set_profile(int p) {
    if (p == settings.profile) return;
    settings.switch_profile(p);
    profile_changed();
}

void App::profile_changed() {
    apply_settings_to_machine();
    if (!replaying()) board->set_text_language(settings.shown_game_language());
    refresh_view();
    if (rom_loaded && invaders()) take_mono();
    if (rom_loaded) upload_frame();
}

void App::profile_touched() {
    if (rom_loaded) upload_frame();
    if (settings.profile == ae::ProfileManual) return;
    if (settings.profile_matches()) return;
    settings.profile = ae::ProfileManual;
    profile_changed(); // out of Original: the stereo, the colours and the language chosen are back
}

MenuItem App::load_state_item() {
    return {fixed(T("Charger l'état", "Load state")), nullptr,
            [this] {
                if (load_state_now()) close_menu();
            },
            nullptr, [this] { return rom_loaded && slot_used(); }, nullptr};
}

MenuItem App::slot_item() {
    return {fixed(T("Emplacement", "Slot")),
            [this] { return std::to_string(settings.state_slot) + (slot_used() ? "" : T(" (vide)", " (empty)")); },
            nullptr,
            [this](int dir) { settings.state_slot = (settings.state_slot - 1 + dir + 9) % 9 + 1; },
            [this] { return rom_loaded; }, nullptr};
}

void App::abandon_game() {
    autosave();
    apply_settings_to_machine();
    apply_cabinet_rules(); // the game reads its DIP switches while it boots
    board->reset();
    seen_board = board;
    skip_boot();
    motion.reset();
    pac_motion.reset();
    gal_motion.reset();
    galaxian_fx.reset();
    galaga_motion.reset();
    dk_motion.reset();
    dk_fx.reset();
    dk_bezel.reset();
    ll_panel.reset();
    gorf_motion.reset();
    gorf_fx.reset();
    gorf_panel.reset();
    spiders_motion.reset();
    spiders_fx.reset();
    sh_motion.reset();
    sh_fx.reset();
    sc_motion.reset();
    sc_fx.reset();
    fg_motion.reset();
    fg_fx.reset();
    df_motion.reset();
    df_fx.reset();
    df_alarm.reset();
    df_warp.reset();
    if (df_scene) df_scene->reset();
    bz_fx.reset();
    bz_bezel.reset();
    ph_fx.reset();
    ph_bezel.reset();
    ga_bezel.reset();
    gx_bezel.reset();
    mc_bezel.reset();
    ad_bezel.reset();
    pm_bezel.reset();
    sc_bezel.reset();
    rewind.clear();
    recorder.clear();
    audio.synth.reset();
    last_port3 = 0;
    pac_watch.reset();
    gal_watch.reset();
    galaga_watch.reset();
    ast_watch.reset();
    lander_watch.reset();
    tracker.reset();
    launcher.cancel();
    game_over.reset(*board);
    pending_entries.clear();
    stack = {Page::Home};
    auto& page = pages[size_t(Page::Home)];
    page.cursor = first_enabled(page, 0, 1);
    page.scroll = 0;
}

std::function<std::string()> App::fixed(std::string s) {
    return [s = std::move(s)] { return s; };
}

std::string App::joy_role_name(ae::JoyRole r) const {
    switch (r) {
    case ae::JoyRole::Fire: return T("Tir / Valider", "Fire / Select");
    case ae::JoyRole::Start1: return T("1 joueur", "1 player");
    case ae::JoyRole::Start2: return T("2 joueurs", "2 players");
    case ae::JoyRole::Back: return T("Retour / Menu", "Back / Menu");
    case ae::JoyRole::Menu: return T("Pause", "Pause");
    default: return "?";
    }
}

std::string App::pad_name() const {
    const char* n = pad ? SDL_GetGamepadName(pad) : nullptr;
    return n ? n : "?";
}

std::string App::joy_name() const {
    const char* n = joy ? SDL_GetJoystickName(joy) : nullptr;
    return n ? n : "?";
}

std::vector<int> App::game_actions() const {
    using A = ae::Action;
    std::vector<A> v = {A::Left, A::Right};
    if (info().four_way) v.insert(v.end(), {A::Up, A::Down});
    if (info().has_button(0)) v.push_back(A::Fire);
    if (info().has_button(1)) v.push_back(A::Thrust);
    if (info().has_button(2)) v.push_back(A::Shield);
    if (info().has_button(3)) v.push_back(A::Hyperspace);
    if (info().has_button(4)) v.push_back(A::Reverse);
    v.push_back(A::Start1);
    v.push_back(A::Start2);
    std::vector<int> out;
    for (A a : v) out.push_back(int(a));
    return out;
}

std::string App::action_name(ae::Action a) const {
    switch (a) {
    case ae::Action::Left: return T("Gauche", "Left");
    case ae::Action::Right: return T("Droite", "Right");
    case ae::Action::Fire: return dkong() ? T("Saut", "Jump") : T("Tir", "Fire");
    case ae::Action::Coin: return T("Crédit", "Coin");
    case ae::Action::Start1: return info().one_player ? T("Partie", "Game") : T("Partie 1 joueur", "1 player game");
    case ae::Action::Start2:
        return info().missions_select() ? T("Choix de la mission", "Mission select") : T("Partie 2 joueurs", "2 player game");
    case ae::Action::Up: return T("Haut", "Up");
    case ae::Action::Down: return T("Bas", "Down");
    case ae::Action::Thrust: return scramble() ? T("Bombe", "Bomb") : T("Poussée", "Thrust");
    case ae::Action::Shield: return llander() ? T("Abandon", "Abort") : defender() ? T("Super bombe", "Smart bomb") : T("Bouclier", "Shield");
    case ae::Action::Hyperspace: return T("Hyperespace", "Hyperspace");
    case ae::Action::Reverse: return T("Demi-tour", "Reverse");
    default: return "?";
    }
}

void App::quit_requested() {
    if (game_in_progress()) ask_to_quit();
    else running = false;
}

void App::ask_to_quit() {
    about.reset(); // the question would be under it
    capture_key_for.reset();
    capture_button_for.reset();
    capture_joy_for.reset();
    ask(game_in_progress() ? T("Quitter ? La partie en cours sera gardée pour « Reprendre ».",
                               "Quit? The current game is kept for \"Resume\".")
                           : T("Quitter Arcade Enhanced ?", "Quit Arcade Enhanced?"),
        [this] { running = false; });
}

void App::open_file_dialog() {
    static const SDL_DialogFileFilter filters[] = {{"ROM (zip)", "zip"}, {"*", "*"}};
    std::string start = path_str(roms_dir);
    SDL_ShowOpenFileDialog(
        [](void* userdata, const char* const* files, int) {
            auto* self = static_cast<App*>(userdata);
            if (!files || !files[0]) return;
            SDL_Event ev{};
            ev.type = self->file_dialog_event;
            ev.user.data1 = SDL_strdup(files[0]);
            SDL_PushEvent(&ev);
        },
        this, window, filters, 2, start.c_str(), false);
}

} // namespace ae::app
