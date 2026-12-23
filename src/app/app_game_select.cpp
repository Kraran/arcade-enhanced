#include "app.h"

// Game selection: the screen that opens at launch (finding each game's ROM,
// choosing a game, opening a ROM file), and loading ROM sets.

namespace ae::app {

std::string App::find_rom(const ae::GameEntry& g) const {
    std::error_code ec;
    const bool first = &g == &ae::game_catalogue().front();
    std::string p = ae::find_game_rom(g, {roms_dir}, first);
    if (p.empty() && first) {
        ae::Machine probe;
        if (probe.load_roms(path_str(roms_dir)).ok) p = path_str(roms_dir);
    }
    if (p.empty()) p = ae::find_game_rom(g, {base_dir, fs::current_path(ec)}, false);
    return p;
}

std::string App::find_rom() const { return find_rom(*game); }

void App::select_board(const ae::GameEntry& g) {
    if (&g == game && rom_loaded) return;
    autosave();
    game = &g;
    if (g.info == &ae::Machine::kInfo) {
        board = &machine;
        other_board.reset();
    } else {
        other_board = g.make();
        board = other_board.get();
    }
    rom_loaded = rom_verified = false;
    game_started = false;
    rewind_used = false; // another game: its saved states carry their own flag
    rules_changed = false;
    launcher.cancel();
    settings.select_game(g.info->id);
    settings.apply_profile(); // the profile of this game
    if (phoenix() && renderer) phoenix_sky_poll(); // overlap decoding with artwork and ROM setup
    board->set_text_language(settings.game_language);
    settings.last_game = g.info->id;
    scoreboard.set_max_score(g.info->max_score);
    load_scores();
    upscaled_w = upscaled_h = 0; // the picture size may change
    if (upscaled) {
        SDL_DestroyTexture(upscaled);
        upscaled = nullptr;
    }
    if (texture) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }
    vector_texture = false;
    vec_target_w = vec_target_h = 0;
    pixels.clear();
    colour_map_palette = -1;
    if (renderer) {
        load_artwork(find_artwork());
        configure_pacing();
    }
    rebuild_pending = true;
}

bool App::load_rom(const std::string& path, bool start) {
    ae::RomLoadResult r = board->load_roms(path);
    for (const auto& m : r.messages) SDL_Log("rom: %s", m.c_str());
    if (!r.ok) {
        notify(r.messages.empty() ? std::string(T("ROM invalide", "Invalid ROM"))
                                  : std::string(T("ROM invalide : ", "Invalid ROM: ")) + r.messages.back());
        beep(UiSound::Error);
        return false;
    }
    motion.reset();
    pac_motion.reset();
    gal_motion.reset();
    galaga_motion.reset();
    dk_motion.reset();
    dk_fx.reset();
    bz_fx.reset();
    ph_fx.reset();
    rewind.clear();
    audio.synth.reset();
    rom_loaded = true;
    load_nvram();
    rebuild_pending = true; // the home menu drops "Load a ROM"
    rom_verified = r.verified;
    rom_source = path;
    copy_into_roms(path);
    if (start && phoenix() && settings.gal_stars) {
        // Never start the board clock while the three large PNGs are being
        // decoded. Keep the window responsive without dispatching a second
        // ROM launch recursively. Input remains queued for the normal loop.
        phoenix_sky_poll();
        const auto begin = SDL_GetTicksNS();
        while (ph_sky_state.load() == 1) {
            SDL_PumpEvents();
            if (SDL_HasEvent(SDL_EVENT_QUIT)) return false;
            if (SDL_GetTicksNS() - begin > 100'000'000ull) {
                begin_frame();
                compute_layout();
                ui.language = settings.language;
                SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                SDL_RenderClear(renderer);
                ui.backdrop(layout.w, layout.h, seconds(), 0.0f);
                const float cx = float(layout.w) * 0.5f, cy = float(layout.h) * 0.5f;
                ui.text(ae::Font::Heading, cx, cy - ui.px(42), "PHOENIX", ui.th().title, ae::Align::Center);
                ui.text(ae::Font::Small, cx, cy + ui.px(14), T("Chargement du ciel…", "Loading sky…"),
                        ui.th().accent, ae::Align::Center);
                present_frame();
            }
            SDL_Delay(8);
        }
        phoenix_sky_poll();
        if (cmd.perf_log) SDL_Log("Phoenix preload: %.1f ms waiting before boot", double(SDL_GetTicksNS() - begin) / 1e6);
    }
    if (start) start_game();
    if (!r.verified) notify(T("ROM chargée, version non vérifiée", "ROM loaded, unknown version"));
    return true;
}

void App::copy_into_roms(const std::string& path) {
    std::error_code ec;
    fs::path src = path_of(path);
    if (!fs::is_regular_file(src, ec)) return;
    if (fs::equivalent(src.parent_path(), roms_dir, ec)) return;
    // The roms folder already holds a set of this game: it starts with it.
    if (!ae::find_game_rom(*game, {roms_dir}, false).empty()) {
        SDL_Log("rom: a set of %s is already in %s, %s not copied", info().id, path_str(roms_dir).c_str(), path.c_str());
        return;
    }
    const fs::path dst = roms_dir / ae::rom_copy_name(*game, src);
    if (fs::exists(dst, ec)) {
        // A file of that name that does not load as this game: kept as it is.
        SDL_Log("rom: %s already exists, not replaced", path_str(dst).c_str());
        notify(std::string(T("Déjà dans le dossier roms, non remplacé : ", "Already in the roms folder, not replaced: ")) +
               path_str(dst.filename()));
        return;
    }
    if (fs::copy_file(src, dst, fs::copy_options::none, ec)) {
        notify(T("ROM copiée dans le dossier roms", "ROM copied into the roms folder"));
        rom_source = path_str(dst);
    } else {
        SDL_Log("rom: cannot copy %s to %s: %s", path.c_str(), path_str(dst).c_str(), ec.message().c_str());
    }
}

int App::sel_card_count() const { return int(ae::game_catalogue().size()); }

// Two rows on a wide screen; three cards per row on a vertical one.
int App::sel_columns() const {
    const int n = sel_card_count();
    if (!layout.side) return std::min(n, 3);
    return n > 4 ? (n + 1) / 2 : n;
}

int App::sel_count() const { return sel_card_count() + 3; }

bool App::sel_on_card() const { return sel_cursor < sel_card_count(); }

void App::scan_games() {
    sel_roms.clear();
    for (const ae::GameEntry& g : ae::game_catalogue()) sel_roms.push_back(find_rom(g));
}

int App::catalogue_index(const ae::GameEntry* g) const {
    const auto& c = ae::game_catalogue();
    for (size_t i = 0; i < c.size(); ++i)
        if (&c[i] == g) return int(i);
    return 0;
}

void App::open_selector() {
    autosave();
    scan_games();
    selecting = true;
    in_menu = false;
    stack.clear();
    confirm.reset();
    about.reset();
    paused = false;
    audio.pause(true);
    const ae::GameEntry* last = ae::find_game(settings.last_game);
    sel_cursor = catalogue_index(last ? last : game);
    pad_dir_prev = controller_direction();
    pad_dir_latched = pad_dir_prev != 0;
}

void App::change_game_from_menu() {
    beep(UiSound::Select);
    if (game_running())
        ask(T("Changer de jeu ? La partie en cours sera gardée pour « Reprendre ».",
              "Change game? The current game is kept for \"Resume\"."),
            [this] {
                abandon_game();
                open_selector();
            });
    else
        open_selector();
}

void App::selector_back() {
    if (confirm) {
        confirm.reset();
        beep(UiSound::Back);
        return;
    }
    if (rom_loaded && game_started) {
        selecting = false;
        beep(UiSound::Back);
        open_menu();
        return;
    }
    quit_requested();
}

void App::selector_move(int vertical, int horizontal) {
    if (confirm) {
        if (horizontal) confirm->choice = horizontal < 0 ? 0 : 1;
        else confirm->choice = 1 - confirm->choice;
        beep(UiSound::Move);
        return;
    }
    const int cards = sel_card_count();
    const int cols = sel_columns();
    int c = sel_cursor;
    if (vertical > 0) {
        if (c < cards) // the row below, or the buttons under the last one
            c = c / cols < (cards - 1) / cols ? std::min(cards - 1, c + cols) : cards;
    } else if (vertical < 0) {
        if (c >= cards) c = std::min(cards - 1, std::max(0, last_card)); // back up
        else if (c >= cols) c -= cols;
    } else if (horizontal != 0) {
        if (c < cards) c = std::clamp(c + horizontal, 0, cards - 1);
        else c = std::clamp(c + horizontal, cards, cards + 2);
    }
    if (c < cards) last_card = c;
    if (c == sel_cursor) return;
    sel_cursor = c;
    beep(UiSound::Move);
}

void App::selector_activate() {
    if (confirm) {
        menu_activate();
        return;
    }
    const int cards = sel_card_count();
    if (sel_cursor >= cards) {
        switch (sel_cursor - cards) {
        case 0: beep(UiSound::Select); open_file_dialog(); break;
        case 1: open_roms_folder(); break;
        default: quit_requested(); break;
        }
        return;
    }
    choose_game(sel_cursor);
}

void App::open_roms_folder() {
    beep(UiSound::Select);
    std::string url = "file:///" + path_str(roms_dir);
    if (!SDL_OpenURL(url.c_str())) notify(T("Impossible d'ouvrir le dossier", "Cannot open the folder"));
}

std::string App::missing_rom_text(const ae::GameEntry& g) const {
    char buf[160];
    SDL_snprintf(buf, sizeof buf, T("Mets %s dans le dossier roms", "Put %s in the roms folder"),
                 (g.rom_names.front() + ".zip").c_str());
    return buf;
}

void App::choose_game(int i) {
    const ae::GameEntry& g = ae::game_catalogue()[size_t(i)];
    if (!g.available()) {
        char buf[160];
        SDL_snprintf(buf, sizeof buf, T("%s : bientôt dans Arcade Enhanced", "%s: coming soon to Arcade Enhanced"),
                     g.info->title);
        notify(buf);
        beep(UiSound::Error);
        return;
    }
    const std::string rom = i < int(sel_roms.size()) ? sel_roms[size_t(i)] : std::string();
    if (rom.empty()) {
        notify(missing_rom_text(g));
        beep(UiSound::Error);
        return;
    }
    beep(UiSound::Select);
    const bool same = &g == game && rom_loaded;
    select_board(g);
    selecting = false;
    if (same) {
        if (!game_started) start_game();
        audio.pause(false);
        return;
    }
    if (!load_rom(rom, true)) {
        selecting = true;
        return;
    }
    save_settings();
}

bool App::open_rom_file(const std::string& path) {
    const ae::GameEntry* g = ae::game_for_rom_name(path_of(path));
    if (!g || !g->available()) {
        g = nullptr;
        for (const ae::GameEntry& e : ae::game_catalogue()) {
            if (!e.available()) continue;
            if (e.make()->load_roms(path).ok) {
                g = &e;
                break;
            }
        }
    }
    if (!g) {
        notify(T("ROM invalide", "Invalid ROM"));
        beep(UiSound::Error);
        return false;
    }
    autosave();
    rom_loaded = false;
    select_board(*g);
    if (!load_rom(path, true)) return false;
    selecting = false;
    save_settings();
    return true;
}

} // namespace ae::app
