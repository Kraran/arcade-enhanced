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
    replayer.stop();
    recorder.clear();
    game = &g;
    if (g.info == &ae::Machine::kInfo) {
        board = &machine;
        other_board.reset();
    } else {
        other_board = g.make();
        board = other_board.get();
    }
    seen_board = board;
    ahead_board.reset();
    rom_loaded = rom_verified = false;
    game_started = false;
    rewind_used = false; // another game: its saved states carry their own flag
    rules_changed = false;
    launcher.cancel();
    settings.select_game(g.info->id);
    settings.apply_profile(); // the profile of this game
    if (shollow() && renderer) shollow_scene_poll();
    if (defender() && renderer) defender_scene_poll();
    if (phoenix() && renderer) phoenix_sky_poll(); // overlap decoding with artwork and ROM setup
    board->set_text_language(settings.shown_game_language());
    settings.last_game = g.info->id;
    scoreboard.set_max_score(g.info->max_score);
    load_scores();
    release_stage_plate();
    release_bezel_spider();
    release_bezel_frog();
    release_shollow_bezel();
    release_gorf_bezel();
    release_berzerk_bezel();
    release_dkong_bezel();
    release_lander_bezel();
    release_phoenix_bezel();
    release_galaga_bezel();
    release_galaxian_bezel();
    release_mooncrst_bezel();
    release_astdelux_bezel();
    release_pacman_bezel();
    release_scramble_bezel();
    release_bezel_walls();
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
    seen_board = board;
    ahead_board = ae::frames_ahead(info().id) > 0 ? game->make() : nullptr;
    if (ahead_board && !ahead_board->load_roms(path).ok) ahead_board.reset();
    motion.reset();
    pac_motion.reset();
    gal_motion.reset();
    galaxian_fx.reset();
    mc_fx.reset();
    spill_box = {};
    spill_glow.clear();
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
    last_words = 0;
    stack.clear();
    confirm.reset();
    about.reset();
    paused = false;
    audio.pause(true);
    const ae::GameEntry* last = ae::find_game(settings.last_game);
    sel_cursor = last_card = sel_target = catalogue_index(last ? last : game);
    sel_pos = float(sel_target);
    sel_speed = sel_zoom = sel_zoom_speed = sel_wheel = 0.0f;
    sel_step_at = 0;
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
    ask_to_quit();
}

void App::selector_move(int vertical, int horizontal) {
    if (confirm) {
        if (horizontal) confirm->choice = horizontal < 0 ? 0 : 1;
        else confirm->choice = 1 - confirm->choice;
        beep(UiSound::Move);
        return;
    }
    const int cards = sel_card_count();
    if (sel_cursor < cards) {
        if (horizontal) {
            selector_aim(((last_card + horizontal) % cards + cards) % cards, horizontal);
            return;
        }
        if (vertical <= 0) return;
        sel_cursor = cards; // the buttons, under the row
    } else if (vertical < 0) {
        sel_cursor = last_card;
    } else {
        const int c = std::clamp(sel_cursor + horizontal, cards, cards + 2);
        if (c == sel_cursor) return;
        sel_cursor = c;
    }
    beep(UiSound::Move);
}

void App::selector_aim(int card, int dir) {
    const int n = sel_card_count();
    if (sel_cursor == card && card == last_card) return;
    int step = dir;
    if (!step) {
        step = ((card - last_card) % n + n) % n;
        if (step > n / 2) step -= n;
    }
    sel_target += step;
    sel_cursor = last_card = card;
    beep(UiSound::Move);
}

void App::selector_wheel(float dy) {
    if (confirm) return;
    // Fine wheels and touchpads send fractions of a notch.
    if (sel_wheel * dy < 0.0f) sel_wheel = 0.0f;
    sel_wheel += dy;
    const int notches = int(sel_wheel);
    if (!notches) return;
    sel_wheel -= float(notches);
    const int n = sel_card_count(), dir = notches > 0 ? -1 : 1;
    selector_aim(((last_card + dir) % n + n) % n, dir);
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
