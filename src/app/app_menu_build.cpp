#include "app.h"

// Menu pages: build_menus() makes every page of the menu, its items and
// their labels (rebuilt when the language changes).

namespace ae::app {

void App::build_menus() {
    auto back_item = [this] {
        return MenuItem{fixed(T("Retour", "Back")), nullptr, [this] { back(); }, nullptr, nullptr, nullptr};
    };
    // Options > About opens the About window, over the menu.
    auto about_item = [this] {
        return MenuItem{fixed(T("À propos", "About")), nullptr, [this] { open_about(); }, nullptr, nullptr, nullptr};
    };
    // The stereo, the colours and the texts' language are the cabinet's in
    // Original: shown as such, not to be changed there.
    const std::function<bool()> not_original = [this] { return settings.profile != ae::ProfileOriginal; };
    // Options > Game: marks a setting of Space Invaders alone (profile,
    // motion, cabinet rules), left out of the page for the other games.
    auto invaders_only = [](MenuItem m) {
        m.invaders_only = true;
        return m;
    };
    auto explosions_only = [](MenuItem m) {
        m.explosions_only = true;
        return m;
    };
    auto pacman_only = [](MenuItem m) {
        m.pacman_only = true;
        return m;
    };
    auto galaxian_only = [](MenuItem m) {
        m.galaxian_only = true;
        return m;
    };
    auto sky_only = [](MenuItem m) {
        m.sky_only = true;
        return m;
    };
    auto scenery_only = [](MenuItem m) {
        m.scenery_only = true;
        return m;
    };
    auto living_only = [](MenuItem m) {
        m.living_only = true;
        return m;
    };
    auto galaga_only = [](MenuItem m) {
        m.galaga_only = true;
        return m;
    };
    auto dkong_only = [](MenuItem m) {
        m.dkong_only = true;
        return m;
    };
    auto spiders_only = [](MenuItem m) {
        m.spiders_only = true;
        return m;
    };
    auto defender_only = [](MenuItem m) {
        m.defender_only = true;
        return m;
    };
    auto frogger_only = [](MenuItem m) {
        m.frogger_only = true;
        return m;
    };
    auto quick_only = [](MenuItem m) {
        m.quick_only = true;
        return m;
    };
    auto gorf_only = [](MenuItem m) {
        m.gorf_only = true;
        return m;
    };
    auto flame_only = [](MenuItem m) {
        m.flame_only = true;
        return m;
    };
    auto mooncrst_only = [](MenuItem m) {
        m.mooncrst_only = true;
        return m;
    };
    auto berzerk_only = [](MenuItem m) {
        m.berzerk_only = true;
        return m;
    };
    auto astdelux_only = [](MenuItem m) {
        m.astdelux_only = true;
        return m;
    };
    auto vector_fx_only = [](MenuItem m) {
        m.vector_fx_only = true;
        return m;
    };
    auto llander_only = [](MenuItem m) {
        m.llander_only = true;
        return m;
    };
    auto raster_only = [](MenuItem m) {
        m.raster_only = true;
        return m;
    };
    auto vector_only = [](MenuItem m) {
        m.vector_only = true;
        return m;
    };
    auto poses_only = [](MenuItem m) {
        m.poses_only = true;
        return m;
    };
    auto motion_only = [](MenuItem m) {
        m.motion_only = true;
        return m;
    };
    auto sub = [this](const char* fr, const char* en, Page p) {
        MenuItem m{fixed(T(fr, en)), nullptr, [this, p] { push_page(p); }, nullptr, nullptr, nullptr};
        m.submenu = true;
        return m;
    };
    // Interface > Language: the current language with its flag, opens the list.
    auto language_item = [this] {
        MenuItem m{fixed(T("Langue", "Language")),
                   [this] { return std::string(ae::kLanguages[settings.language].name); },
                   [this] { push_page(Page::Language); }, nullptr, nullptr, nullptr};
        m.submenu = true;
        m.value_flag = [this] { return std::string(ae::kLanguages[settings.language].id); };
        return m;
    };

    // Home and Pause, apart at the bottom: Original, Enhanced or Custom at once.
    auto profile_switch = [this] {
        MenuItem m{fixed(T("Profil", "Profile")), nullptr,
                   [this] {
                       set_profile((settings.profile + 1) % 3);
                       beep(UiSound::Toggle);
                   },
                   [this](int dir) { set_profile(std::clamp(settings.profile + dir, 0, 2)); }, nullptr, nullptr};
        for (int p = 0; p < 3; ++p) m.positions.push_back(profile_name(p));
        m.position = [this] { return settings.profile; };
        m.pick = [this](int p) {
            if (p == settings.profile) return;
            set_profile(p);
            beep(UiSound::Toggle);
        };
        return m;
    };

    // Main menu, when no game is in progress.
    auto& m = pages[size_t(Page::Home)];
    m.title = T("Accueil", "Home");
    m.items.clear();
    if (!rom_loaded) {
        MenuItem rom_item = sub("Charger une ROM", "Load a ROM", Page::Rom);
        m.items.push_back(rom_item);
    }
    if (info().mission_select) {
        // Lunar Lander: the cabinet's four missions, from the easiest.
        const std::string names[4] = {T("Mission Entraînement", "Training mission"), T("Mission Cadet", "Cadet mission"),
                                      T("Mission Prime", "Prime mission"), T("Mission Commandant", "Command mission")};
        for (int k = 0; k < 4; ++k)
            m.items.push_back({fixed(names[k]), nullptr, [this, k] { launch_from_menu(1, k); }, nullptr,
                               [this] { return rom_loaded; }, nullptr});
    } else if (info().one_player) {
        m.items.push_back({fixed(T("Jouer", "Play")), nullptr, [this] { launch_from_menu(1); }, nullptr,
                           [this] { return rom_loaded; }, nullptr});
    } else {
        m.items.insert(m.items.end(), {
            {fixed(T("1 joueur", "1 player")), nullptr, [this] { launch_from_menu(1); }, nullptr,
             [this] { return rom_loaded; }, nullptr},
            {fixed(T("2 joueurs", "2 players")), nullptr, [this] { launch_from_menu(2); }, nullptr,
             [this] { return rom_loaded; }, nullptr},
        });
    }
    m.items.insert(m.items.end(), {
        {fixed(T("Reprendre la dernière partie", "Resume last game")), nullptr,
         [this] {
             if (load_state_from(autosave_path())) {
                 beep(UiSound::Select);
                 close_menu();
             } else {
                 notify(T("Pas de partie à reprendre", "No game to resume"));
                 beep(UiSound::Error);
             }
         },
         nullptr, [this] { std::error_code ec; return rom_loaded && fs::exists(autosave_path(), ec); }, nullptr},
        load_state_item(),
        slot_item(),
        sub("Meilleurs scores", "Best scores", Page::Scores),
        sub("Replays", "Replays", Page::Replays),
        sub("Statistiques et succès", "Statistics and achievements", Page::Stats),
        {fixed(T("Changer de jeu", "Change game")), nullptr, [this] { change_game_from_menu(); }, nullptr, nullptr,
         nullptr},
        sub("Options", "Options", Page::Options),
        {fixed(T("Quitter", "Quit")), nullptr, [this] { quit_requested(); }, nullptr, nullptr, nullptr},
        profile_switch(),
    });
    m.note = [this] {
        if (!rom_loaded) return std::string(T("Aucune ROM chargée", "No ROM loaded"));
        return std::string();
    };

    // Pause menu, opened during a game.
    auto& pa = pages[size_t(Page::Pause)];
    pa.title = T("Pause", "Pause");
    pa.items = {
        {fixed(T("Continuer", "Continue")), nullptr,
         [this] {
             beep(UiSound::Select);
             close_menu();
         },
         nullptr, nullptr, nullptr},
        {fixed(T("Recommencer…", "Restart…")), nullptr,
         [this] { ask(T("Recommencer la partie depuis le début ?", "Restart the game from the beginning?"),
                      [this] { launch(last_players); }); },
         nullptr, nullptr, nullptr},
        {fixed(T("Sauver l'état", "Save state")), nullptr, [this] { save_state_now(); }, nullptr, nullptr, nullptr},
        load_state_item(),
        slot_item(),
        sub("Statistiques et succès", "Statistics and achievements", Page::Stats),
        sub("Options", "Options", Page::Options),
        {fixed(T("Changer de jeu…", "Change game…")), nullptr, [this] { change_game_from_menu(); }, nullptr, nullptr,
         nullptr},
        {fixed(T("Abandonner la partie…", "Abandon the game…")), nullptr,
         [this] {
             ask(T("Abandonner la partie ? Tu pourras la reprendre depuis l'accueil.",
                   "Abandon the game? You can resume it from the home menu."),
                 [this] { abandon_game(); });
         },
         nullptr, nullptr, nullptr},
        {fixed(T("Quitter…", "Quit…")), nullptr, [this] { quit_requested(); }, nullptr, nullptr, nullptr},
        profile_switch(),
    };
    pa.note = nullptr;

    auto& o = pages[size_t(Page::Options)];
    o.title = T("Options", "Options");
    o.items = {
        sub("Jeu", "Game", Page::Game),
        sub("Image", "Picture", Page::Picture),
        sub("Son", "Sound", Page::Sound),
        sub("Commandes", "Controls", Page::Controls),
        sub("Interface", "Interface", Page::Interface),
        sub("Avancé", "Advanced", Page::Advanced),
        about_item(),
        back_item(),
    };

    // Game: the profile with the five settings it decides, then the cabinet's rules.
    auto& g = pages[size_t(Page::Game)];
    g.title = T("Jeu", "Game");
    g.items = {
        invaders_only(group_header(T("Version du jeu", "Game version"))),
        // Every game, each with its own profile (kept per game in settings.ini).
        {fixed(T("Profil", "Profile")), [this] { return profile_name(settings.profile); }, nullptr,
         [this](int dir) { set_profile((settings.profile + (dir < 0 ? 2 : 1)) % 3); }, nullptr, nullptr},
        // Space Invaders' sprites glide between their steps, Pac-Man's and Galaxian's between two frames.
        motion_only({fixed(T("Mouvements fluides", "Smooth motion")), [this] { return on_off(settings.smooth_motion); },
         nullptr,
         [this](int) {
             settings.smooth_motion = !settings.smooth_motion;
             profile_touched();
         },
         nullptr, nullptr}),
        // The pictures between the game's own, for every game drawn with sprites.
        poses_only({fixed(T("Poses intermédiaires", "In-between poses")), [this] { return on_off(settings.invader_poses); },
         nullptr,
         [this](int) {
             settings.invader_poses = !settings.invader_poses;
             profile_touched();
         },
         [this] { return settings.smooth_motion; }, nullptr}),
        explosions_only({fixed(T("Explosions animées", "Animated explosions")),
         [this] { return on_off(settings.invader_explosions); }, nullptr,
         [this](int) {
             settings.invader_explosions = !settings.invader_explosions;
             profile_touched();
         },
         [this] { return settings.smooth_motion; }, nullptr}),
        // Asteroids Deluxe: rocks of several shapes, each turning its own way (profile).
        astdelux_only({fixed(T("Astéroïdes", "Asteroids")),
         [this] { return std::string(settings.ast_rocks ? T("Variés", "Varied") : T("Originaux", "Original")); }, nullptr,
         [this](int) {
             settings.ast_rocks = !settings.ast_rocks;
             profile_touched();
         },
         nullptr, nullptr}),
        // Asteroids Deluxe's shield: a pulsing halo (profile), its energy beside the game.
        astdelux_only({fixed(T("Halo du bouclier", "Shield halo")), [this] { return on_off(settings.ast_halo); }, nullptr,
         [this](int) {
             settings.ast_halo = !settings.ast_halo;
             profile_touched();
         },
         nullptr, nullptr}),
        vector_fx_only({fixed(T("Couleurs", "Colours")),
         [this] { return std::string(settings.ast_colors ? T("Enhanced", "Enhanced") : T("Blanc original", "Original white")); },
         nullptr,
         [this](int) {
             settings.ast_colors = !settings.ast_colors;
             profile_touched();
         },
         nullptr, nullptr}),
        vector_fx_only({fixed(T("Flamme du réacteur", "Thrust flame")),
         [this] { return std::string(settings.ast_flame ? T("Vivante", "Lively") : T("Originale", "Original")); }, nullptr,
         [this](int) {
             settings.ast_flame = !settings.ast_flame;
             profile_touched();
         },
         nullptr, nullptr}),
        astdelux_only({fixed(T("Jauge du bouclier", "Shield gauge")), [this] { return on_off(settings.ast_gauge); },
         nullptr, [this](int) { settings.ast_gauge = !settings.ast_gauge; profile_touched(); }, nullptr, nullptr}),
        // Lunar Lander: a starry sky, the landing sites lit (profile), the low fuel alert.
        llander_only({fixed(T("Ciel étoilé", "Starry sky")), [this] { return on_off(settings.ll_stars); }, nullptr,
         [this](int) {
             settings.ll_stars = !settings.ll_stars;
             profile_touched();
         },
         nullptr, nullptr}),
        llander_only({fixed(T("Zones d'atterrissage", "Landing sites")),
         [this] { return std::string(settings.ll_pads ? T("Éclairées", "Lit") : T("Originales", "Original")); }, nullptr,
         [this](int) {
             settings.ll_pads = !settings.ll_pads;
             profile_touched();
         },
         nullptr, nullptr}),
        llander_only({fixed(T("Alerte carburant", "Low fuel alert")), [this] { return on_off(settings.ll_fuel_alert); },
         nullptr, [this](int) { settings.ll_fuel_alert = !settings.ll_fuel_alert; profile_touched(); }, nullptr, nullptr}),
        raster_only({fixed(T("Lissage des pixels", "Pixel smoothing")),
         [this] {
             static const char* const fr[] = {"Non", "Scale2x", "Scale3x", "Scale4x"};
             static const char* const en[] = {"Off", "Scale2x", "Scale3x", "Scale4x"};
             const int level = settings.smoothing < 0 || settings.smoothing > 3 ? 0 : settings.smoothing;
             return std::string(T(fr[level], en[level]));
         },
         nullptr,
         [this](int dir) {
             settings.smoothing = (settings.smoothing + (dir < 0 ? 3 : 1)) % 4;
             profile_touched();
         },
         nullptr, nullptr}),
        // Vector games: the light around the lines, as the tube's phosphor spreads it.
        vector_only({fixed(T("Halo des lignes", "Line glow")),
         [this] { return level_text(settings.vector_glow); }, nullptr,
         [this](int dir) {
             settings.vector_glow = std::clamp(settings.vector_glow + dir, 0, 10);
             profile_touched();
             if (board->vectors()) upload_frame();
         },
         nullptr, nullptr}),
        {fixed(T("Rémanence", "Afterglow")),
         [this] { return level_text(settings.persistence); }, nullptr,
         [this](int dir) {
             settings.persistence = std::clamp(settings.persistence + dir, 0, 10);
             profile_touched();
         },
         nullptr, nullptr},
        // Galaxian, Galaga: the board's stars, or a parallax sky in the style of Swarm Attack. Scramble: scramble_sky.h.
        sky_only({fixed(T("Fond étoilé", "Star field")),
         [this] {
             if (phoenix()) return std::string(settings.gal_stars ? T("Peint (HD)", "Painted (HD)") : T("Original", "Original"));
             return std::string(settings.gal_stars ? T("Parallaxe", "Parallax") : T("Original", "Original"));
         },
         nullptr,
         [this](int) {
             settings.gal_stars = !settings.gal_stars;
             profile_touched();
         },
         nullptr, nullptr}),
        // Satan's Hollow, Frogger, Defender: the game's own landscapes, or painted ones (profile).
        scenery_only({fixed(T("Décor", "Scenery")),
         [this] {
             if (frogger() || defender()) return std::string(settings.gal_stars ? T("Réaliste", "Realistic") : T("Original", "Original"));
             return std::string(settings.gal_stars ? T("Peint (HD)", "Painted (HD)") : T("Original", "Original"));
         }, nullptr,
         [this](int) {
             settings.gal_stars = !settings.gal_stars;
             profile_touched();
             upload_frame();
         },
         nullptr, nullptr}),
        // Gorf: the first mission's bright blue sky, or a dark and dull one (profile).
        gorf_only({fixed(T("Ciel de la mission 1", "Mission 1 sky")),
         [this] { return std::string(settings.gal_stars ? T("Mat", "Matte") : T("Original", "Original")); }, nullptr,
         [this](int) {
             settings.gal_stars = !settings.gal_stars;
             profile_touched();
             upload_frame();
         },
         nullptr, nullptr}),
        // Galaga: the beam's glow, the shots' trails, the rising scores, the
        // docking flash, the texts fading in and out (profile).
        galaga_only({fixed(T("Effets lumineux", "Light effects")), [this] { return on_off(settings.gal_fx); }, nullptr,
         [this](int) {
             settings.gal_fx = !settings.gal_fx;
             profile_touched();
         },
         nullptr, nullptr}),
        // Donkey Kong: the fires' and the hammer's light, the dust, the heart
        // (profile); the hammer's time left beside the game.
        dkong_only({fixed(T("Lumières et petits effets", "Lights and small effects")), [this] { return on_off(settings.gal_fx); }, nullptr,
         [this](int) {
             settings.gal_fx = !settings.gal_fx;
             profile_touched();
         },
         nullptr, nullptr}),
        dkong_only({fixed(T("Jauge du marteau", "Hammer gauge")), [this] { return on_off(settings.dk_gauge); }, nullptr,
         [this](int) { settings.dk_gauge = !settings.dk_gauge; profile_touched(); }, nullptr, nullptr}),
        dkong_only({fixed(T("Alerte de temps", "Time alert")), [this] { return on_off(settings.dk_time_alert); }, nullptr,
         [this](int) { settings.dk_time_alert = !settings.dk_time_alert; profile_touched(); }, nullptr, nullptr}),
        spiders_only({fixed(T("Alerte de toile", "Web alert")), [this] { return on_off(settings.sp_web_alert); }, nullptr,
         [this](int) { settings.sp_web_alert = !settings.sp_web_alert; profile_touched(); }, nullptr, nullptr}),
        defender_only({fixed(T("Alerte d'enlèvement", "Abduction alert")), [this] { return on_off(settings.df_alert); }, nullptr,
         [this](int) { settings.df_alert = !settings.df_alert; profile_touched(); }, nullptr, nullptr}),
        defender_only({fixed(T("Haut de l'écran", "Top of the screen")), [this] { return std::string(settings.df_panel ? T("Verre", "Glass") : T("Original", "Original")); }, nullptr,
         [this](int) { settings.df_panel = !settings.df_panel; profile_touched(); }, nullptr, nullptr}),
        // The supplied 21:9 bezel: its flames burn, its dashboard works or its characters play, the game lights its reliefs.
        living_only({fixed(T("Cadre vivant", "Living bezel")), [this] { return on_off(settings.sh_bezel); }, nullptr,
         [this](int) { settings.sh_bezel = !settings.sh_bezel; profile_touched(); }, nullptr, nullptr}),
        // A lifelike spider, walking on the supplied 21:9 bezel.
        spiders_only({fixed(T("Araignée du cadre", "Spider on the bezel")),
         [this] {
             switch (settings.sp_spider) {
             case 0: return std::string(T("Aucune", "None"));
             case 2: return std::string(T("Tégénaire", "House spider"));
             case 3: return std::string(T("Épeire", "Cross spider"));
             case 4: return std::string(T("Malmignatte", "Malmignatte"));
             default: return std::string(T("Au hasard", "At random"));
             }
         },
         nullptr,
         [this](int dir) {
             settings.sp_spider = (settings.sp_spider + (dir < 0 ? 4 : 1)) % 5;
             profile_touched();
         },
         nullptr, nullptr}),
        // A lifelike little frog, on the supplied 21:9 bezel.
        frogger_only({fixed(T("Grenouille du cadre", "Frog on the bezel")),
         [this] {
             switch (settings.fr_frog) {
             case 0: return std::string(T("Aucune", "None"));
             case 2: return std::string(T("Grenouille verte", "Green frog"));
             case 3: return std::string(T("Rainette", "Tree frog"));
             case 4: return std::string(T("Dendrobate", "Poison dart frog"));
             default: return std::string(T("Au hasard", "At random"));
             }
         },
         nullptr,
         [this](int dir) {
             settings.fr_frog = (settings.fr_frog + (dir < 0 ? 4 : 1)) % 5;
             profile_touched();
         },
         nullptr, nullptr}),
        // Its bonus counter goes round from level 22: repaired, from the next screen on.
        dkong_only({fixed(T("Bug du niveau 22", "Level 22 bug")),
         [this] { return std::string(settings.dk_level22 ? T("Corrigé", "Repaired") : T("D'origine", "Original")); }, nullptr,
         [this](int) {
             settings.dk_level22 = !settings.dk_level22;
             profile_touched();
             apply_settings_to_machine();
         },
         nullptr, nullptr}),
        // Moon Cresta: a metallic clunk when a stage docks (the board has none).
        mooncrst_only({fixed(T("Bruit d'amarrage", "Docking sound")), [this] { return on_off(settings.mc_clunk); }, nullptr,
         [this](int) {
             settings.mc_clunk = !settings.mc_clunk;
             profile_touched();
             apply_settings_to_machine();
         },
         nullptr, nullptr}),
        // Moon Cresta: a livelier flame for the rocket's engine (drawn with the effects). Scramble: one that
        // follows the ship, long forward, short backward.
        flame_only({fixed(T("Flamme du réacteur", "Engine flame")),
         [this] { return std::string(settings.mc_flame ? T("Vivante", "Lively") : T("Originale", "Original")); }, nullptr,
         [this](int) { settings.mc_flame = !settings.mc_flame; profile_touched(); }, nullptr, nullptr}),
        // Moon Cresta: the rocket's stages beside the game.
        mooncrst_only({fixed(T("Compteur d'étages", "Stage counter")), [this] { return on_off(settings.mc_counter); }, nullptr,
         [this](int) { settings.mc_counter = !settings.mc_counter; profile_touched(); }, nullptr, nullptr}),
        // Gorf: things go on when the cabinet's processor keeps up with them, or at every frame.
        gorf_only({fixed(T("Cadence du jeu", "Game pace")),
         [this] { return std::string(settings.gorf_quick ? T("Fluide", "Smooth") : T("Originale", "Original")); }, nullptr,
         [this](int) {
             settings.gorf_quick = !settings.gorf_quick;
             profile_touched();
             apply_settings_to_machine();
         },
         nullptr, nullptr}),
        // Asteroids Deluxe, Moon Cresta, Spiders, Defender: the frames the cabinet's processor loses, or none.
        quick_only({fixed(T("Cadence du jeu", "Game pace")),
         [this] { return std::string(settings.quick ? T("Fluide", "Smooth") : T("Originale", "Original")); }, nullptr,
         [this](int) {
             settings.quick = !settings.quick;
             profile_touched();
             apply_settings_to_machine();
         },
         nullptr, nullptr}),
        // Gorf: the speech chip as it is, or easier to follow.
        gorf_only({fixed(T("Voix", "Voice")),
         [this] { return std::string(settings.gorf_voice ? T("Plus claire", "Clearer") : T("Originale", "Original")); }, nullptr,
         [this](int) {
             settings.gorf_voice = !settings.gorf_voice;
             profile_touched();
             apply_settings_to_machine();
         },
         nullptr, nullptr}),
        // Berzerk: the speech chip as it is, or filtered to a clearer voice.
        berzerk_only({fixed(T("Voix", "Voice")),
         [this] { return std::string(settings.bz_voice ? T("Plus claire", "Clearer") : T("Originale", "Original")); },
         nullptr, [this](int) { settings.bz_voice = !settings.bz_voice; profile_touched(); }, nullptr, nullptr}),
        // Berzerk: the room gliding out at an even pace and the rooms
        // fading in and out (profile), the robots counted beside the game.
        berzerk_only({fixed(T("Changement de salle", "Room change")),
         [this] { return std::string(settings.bz_rooms ? T("Fluide", "Smooth") : T("Original", "Original")); },
         nullptr,
         [this](int) {
             settings.bz_rooms = !settings.bz_rooms;
             profile_touched();
         },
         nullptr, nullptr}),
        berzerk_only({fixed(T("Compteur de robots", "Robot counter")), [this] { return on_off(settings.bz_counter); },
         nullptr, [this](int) { settings.bz_counter = !settings.bz_counter; profile_touched(); }, nullptr, nullptr}),
        // The texts the game prints itself (GAME OVER...), in a language of their own.
        [this, not_original] {
            MenuItem m{fixed(T("Langue du jeu", "Game language")),
                       [this] { return std::string(ae::kLanguages[settings.shown_game_language()].name); },
                       [this] { push_page(Page::GameLanguage); }, nullptr, nullptr, nullptr};
            m.submenu = true;
            m.enabled = not_original;
            m.value_flag = [this] { return std::string(ae::kLanguages[settings.shown_game_language()].id); };
            return m;
        }(),
        group_header(T("Retour arrière et avance rapide", "Rewind and fast forward")),
        {fixed(T("Retour arrière", "Rewind")),
         [this] { return settings.rewind_seconds ? std::to_string(settings.rewind_seconds) + " s" : on_off(false); },
         nullptr,
         [this](int dir) {
             static const int steps[] = {0, 10, 20, 30, 60};
             int i = 0;
             while (i < 4 && steps[i] != settings.rewind_seconds) ++i;
             settings.rewind_seconds = steps[(i + (dir < 0 ? 4 : 1)) % 5];
         },
         nullptr, nullptr},
        {fixed(T("Avance rapide", "Fast forward")),
         [this] { return "x" + std::to_string(settings.fast_forward); }, nullptr,
         [this](int dir) {
             static const int steps[] = {2, 3, 4, 8};
             int i = 0;
             while (i < 3 && steps[i] != settings.fast_forward) ++i;
             settings.fast_forward = steps[(i + (dir < 0 ? 3 : 1)) % 4];
         },
         nullptr, nullptr},
        invaders_only(group_header(T("Règles de la borne", "Cabinet rules"))),
        invaders_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.lives); }, nullptr,
         [this](int dir) { settings.lives = std::clamp(settings.lives + dir, 3, 6); }, nullptr, nullptr}),
        invaders_only({fixed(T("Vie bonus à", "Extra life at")),
         [this] { return std::string(settings.bonus_at_1000 ? "1000" : "1500"); }, nullptr,
         [this](int) { settings.bonus_at_1000 = !settings.bonus_at_1000; }, nullptr, nullptr}),
        pacman_only(group_header(T("Règles de la borne", "Cabinet rules"))),
        pacman_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.pac_lives); }, nullptr,
         [this](int dir) {
             static const int steps[] = {1, 2, 3, 5};
             int i = 0;
             while (i < 3 && steps[i] != settings.pac_lives) ++i;
             settings.pac_lives = steps[(i + (dir < 0 ? 3 : 1)) % 4];
         },
         nullptr, nullptr}),
        pacman_only({fixed(T("Vie bonus à", "Extra life at")),
         [this] {
             return settings.pac_bonus == 0 ? std::string(T("Aucune", "None")) : std::to_string(settings.pac_bonus);
         },
         nullptr,
         [this](int dir) {
             static const int steps[] = {10000, 15000, 20000, 0};
             int i = 0;
             while (i < 3 && steps[i] != settings.pac_bonus) ++i;
             settings.pac_bonus = steps[(i + (dir < 0 ? 3 : 1)) % 4];
         },
         nullptr, nullptr}),
        pacman_only({fixed(T("Difficulté", "Difficulty")),
         [this] { return settings.pac_hard ? std::string(T("Difficile", "Hard")) : std::string(T("Normale", "Normal")); },
         nullptr, [this](int) { settings.pac_hard = !settings.pac_hard; }, nullptr, nullptr}),
        pacman_only({fixed(T("Noms des fantômes", "Ghost names")),
         [this] {
             return settings.pac_alt_names ? std::string(T("Alternatifs", "Alternate")) : std::string(T("Normaux", "Normal"));
         },
         nullptr, [this](int) { settings.pac_alt_names = !settings.pac_alt_names; }, nullptr, nullptr}),
        llander_only(group_header(T("Règles de la borne", "Cabinet rules"))),
        // A mission landed adds fuel: 1 to 3 units per point it scored.
        llander_only({fixed(T("Bonus de carburant", "Fuel bonus")),
         [this] {
             if (settings.ll_fuel_bonus == 0) return std::string(T("Aucun", "None"));
             return std::to_string(settings.ll_fuel_bonus) + T(" par point", " per point");
         },
         nullptr, [this](int dir) { settings.ll_fuel_bonus = (settings.ll_fuel_bonus + (dir < 0 ? 3 : 1)) % 4; profile_touched(); },
         nullptr, nullptr}),
        galaxian_only(group_header(T("Règles de la borne", "Cabinet rules"))),
        galaxian_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.gal_lives); }, nullptr,
         [this](int) { settings.gal_lives = settings.gal_lives == 2 ? 3 : 2; }, nullptr, nullptr}),
        galaxian_only({fixed(T("Vie bonus à", "Extra life at")), [this] { return std::to_string(settings.gal_bonus); },
         nullptr,
         [this](int dir) {
             static const int steps[] = {7000, 10000, 12000, 20000};
             int i = 0;
             while (i < 3 && steps[i] != settings.gal_bonus) ++i;
             settings.gal_bonus = steps[(i + (dir < 0 ? 3 : 1)) % 4];
         },
         nullptr, nullptr}),
        mooncrst_only(group_header(T("Règles de la borne", "Cabinet rules"))),
        mooncrst_only({fixed(T("Vie bonus à", "Extra life at")), [this] { return std::to_string(settings.mc_bonus); },
         nullptr,
         [this](int) { settings.mc_bonus = settings.mc_bonus == 30000 ? 50000 : 30000; },
         nullptr, nullptr}),
        dkong_only(group_header(T("Règles de la borne", "Cabinet rules"))),
        dkong_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.dk_lives); }, nullptr,
         [this](int dir) { settings.dk_lives = std::clamp(settings.dk_lives + dir, 3, 6); }, nullptr, nullptr}),
        dkong_only({fixed(T("Vie bonus à", "Extra life at")), [this] { return std::to_string(settings.dk_bonus); },
         nullptr,
         [this](int dir) {
             static const int steps[] = {7000, 10000, 15000, 20000};
             int i = 0;
             while (i < 3 && steps[i] != settings.dk_bonus) ++i;
             settings.dk_bonus = steps[(i + (dir < 0 ? 3 : 1)) % 4];
         },
         nullptr, nullptr}),
        back_item(),
    };
    g.body = [this]() -> std::string {
        if (settings.profile == ae::ProfileOriginal)
            return T("Original : au plus près de la borne. Mouvements, dessins, cadence et textes d'origine, son mono, ni effets ni jauges ajoutés. Change une ligne pour passer en Personnalisé.",
                     "Original: as close to the cabinet as can be. Its own motion, drawings, pace and texts, mono sound, no added effects or gauges. Change a line to switch to Custom.");
        if (settings.profile == ae::ProfileEnhanced)
            return T("Enhanced : toutes les améliorations sur des pixels nets. Change une ligne pour passer en "
                     "Personnalisé.",
                     "Enhanced: every improvement on crisp pixels. Change a line to switch to Custom.");
        return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                 "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
    };
    g.note = [this] {
        std::string note = T("Règles : effet à la prochaine partie", "Rules: from the next game");
        if (rules_differ_from_factory())
            note += T(" · Règles modifiées : pas de record", " · Rules changed: no best score");
        return note;
    };
    // The profile and the motion are Space Invaders' own; the cabinet rules
    // (its DIP switches) exist for Space Invaders, Pac-Man and Galaxian.
    const bool is_pacman = !invaders() && std::string_view(info().id) == "pacman";
    const bool is_galaxian = !invaders() && std::string_view(info().id) == "galaxian";
    const bool is_vector = board->vectors() != nullptr;
    std::erase_if(g.items, [&](const MenuItem& m) {
        return (m.raster_only && is_vector) || (m.vector_only && !is_vector) ||
               (m.invaders_only && !invaders()) || (m.pacman_only && !is_pacman) ||
               (m.galaxian_only && !is_galaxian) || (m.sky_only && !gal_board() && !galaga() && !phoenix() && !scramble()) || (m.galaga_only && !galaga() && !berzerk() && !mooncrst() && !phoenix() && !gorf() && !spiders() && !shollow() && !scramble() && !frogger() && !defender()) || (m.berzerk_only && !berzerk()) || (m.mooncrst_only && !mooncrst()) || (m.flame_only && !mooncrst() && !scramble()) || (m.dkong_only && !dkong()) || (m.gorf_only && !gorf()) || (m.scenery_only && !shollow() && !frogger() && !defender()) || (m.living_only && !scramble() && !frogger() && !spiders() && !is_pacman && !astdelux() && !shollow() && !gorf() && !dkong() && !berzerk() && !llander() && !phoenix() && !galaga() && !gal_board()) || (m.spiders_only && !spiders()) || (m.frogger_only && !frogger()) || (m.defender_only && !defender()) || (m.quick_only && !astdelux() && !mooncrst() && !spiders() && !defender()) || (m.astdelux_only && !astdelux()) || (m.llander_only && !llander()) || (m.vector_fx_only && !astdelux() && !llander()) || (m.motion_only && !invaders() && !is_pacman && !gal_board() && !galaga() && !astdelux() && !llander() && !phoenix() && !dkong() && !gorf() && !berzerk() && !spiders() && !shollow() && !scramble() && !frogger() && !defender()) ||
               (m.poses_only && !invaders() && !is_pacman && !galaga() && !gal_board() && !dkong() && !gorf() && !berzerk() && !spiders() && !shollow() && !scramble() && !frogger() && !defender()) || (m.explosions_only && !invaders() && !astdelux() && !llander() && !galaga() && !berzerk() && !gal_board() && !phoenix() && !dkong() && !gorf() && !spiders() && !shollow() && !scramble() && !frogger() && !defender());
    });
    if (!invaders()) {
        // Pac-Man: the same profiles, without the explosions of Space Invaders.
        if (is_pacman)
            g.body = [this]() -> std::string {
                if (settings.profile == ae::ProfileOriginal)
                    return T("Original : au plus près de la borne. Mouvements, dessins, cadence et textes d'origine, son mono, ni effets ni jauges ajoutés. Change une ligne pour passer en Personnalisé.",
                     "Original: as close to the cabinet as can be. Its own motion, drawings, pace and texts, mono sound, no added effects or gauges. Change a line to switch to Custom.");
                if (settings.profile == ae::ProfileEnhanced)
                    return T("Enhanced : toutes les améliorations de Pac-Man sur des pixels nets. Change une ligne "
                             "pour passer en Personnalisé.",
                             "Enhanced: every Pac-Man improvement on crisp pixels. Change a line to switch to "
                             "Custom.");
                return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                         "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
            };
        else if (is_galaxian)
            g.body = [this]() -> std::string {
                if (settings.profile == ae::ProfileOriginal)
                    return T("Original : au plus près de la borne. Mouvements, dessins, cadence et textes d'origine, son mono, ni effets ni jauges ajoutés. Change une ligne pour passer en Personnalisé.",
                     "Original: as close to the cabinet as can be. Its own motion, drawings, pace and texts, mono sound, no added effects or gauges. Change a line to switch to Custom.");
                if (settings.profile == ae::ProfileEnhanced)
                    return T("Enhanced : toutes les améliorations de Galaxian sur des pixels nets. Change une "
                             "ligne pour passer en Personnalisé.",
                             "Enhanced: every Galaxian improvement on crisp pixels. Change a line to switch to "
                             "Custom.");
                return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                         "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
            };
        else if (galaga() || mooncrst())
            g.body = [this]() -> std::string {
                if (settings.profile == ae::ProfileOriginal)
                    return T("Original : au plus près de la borne. Mouvements, dessins, cadence et textes d'origine, son mono, ni effets ni jauges ajoutés. Change une ligne pour passer en Personnalisé.",
                     "Original: as close to the cabinet as can be. Its own motion, drawings, pace and texts, mono sound, no added effects or gauges. Change a line to switch to Custom.");
                if (settings.profile == ae::ProfileEnhanced)
                    return T("Enhanced : mouvements fluides et fond étoilé en parallaxe sur des pixels nets, sans "
                             "rémanence. Change une ligne pour passer en Personnalisé.",
                             "Enhanced: smooth motion and parallax star field on crisp pixels, no afterglow. Change a "
                             "line to switch to Custom.");
                return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                         "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
            };
        else if (is_vector)
            g.body = [this]() -> std::string {
                if (settings.profile == ae::ProfileOriginal)
                    return T("Original : au plus près de la borne. Mouvements, dessins, cadence et textes d'origine, son mono, ni effets ni jauges ajoutés. Change une ligne pour passer en Personnalisé.",
                     "Original: as close to the cabinet as can be. Its own motion, drawings, pace and texts, mono sound, no added effects or gauges. Change a line to switch to Custom.");
                if (settings.profile == ae::ProfileEnhanced && llander())
                    return T("Enhanced : lignes nettes à la résolution de l'écran, mouvements fluides, couleurs, flamme vivante et "
                             "poussière, crash animé, ciel étoilé, zones d'atterrissage éclairées, halo, sans rémanence. Change une "
                             "ligne pour passer en Personnalisé.",
                             "Enhanced: sharp lines at the screen's resolution, smooth motion, colours, lively flame and dust, animated "
                             "crash, starry sky, lit landing sites, glow, no afterglow. Change a line to switch to Custom.");
                if (settings.profile == ae::ProfileEnhanced)
                    return T("Enhanced : lignes nettes à la résolution de l'écran, mouvements fluides, astéroïdes variés, explosions animées, halo du "
                             "bouclier, halo, sans rémanence. Change une ligne pour passer en Personnalisé.",
                             "Enhanced: sharp lines at the screen's resolution, smooth motion, varied asteroids, animated explosions, shield halo, "
                             "glow, no afterglow. Change a line to switch to Custom.");
                return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                         "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
            };
        else
            g.body = nullptr;
        if (!is_pacman && !is_galaxian && !mooncrst() && !dkong()) g.note = nullptr; // no cabinet rules
    }

    auto& d = pages[size_t(Page::Picture)];
    d.title = T("Image", "Picture");
    d.items = {
        {fixed(T("Plein écran", "Fullscreen")), [this] { return on_off(settings.fullscreen); }, nullptr,
         [this](int) {
             set_fullscreen(!settings.fullscreen);
         },
         nullptr, nullptr},
        {fixed(T("Écran", "Display")), [this] { return display_label(); }, nullptr,
         [this](int dir) { cycle_display(dir); }, [] { return displays().size() > 1; }, nullptr},
        {fixed(T("Écran vertical (tate)", "Vertical screen (tate)")),
         [this] { return std::string(settings.tate == 1   ? T("Tourné à droite", "Turned right")
                                     : settings.tate == 2 ? T("Tourné à gauche", "Turned left")
                                                          : T("Non", "Off")); },
         nullptr, [this](int dir) { settings.tate = (settings.tate + (dir < 0 ? 2 : 1)) % 3; }, nullptr, nullptr},
        {fixed(T("Mise à l'échelle", "Scaling")),
         [this] { return std::string(settings.integer_scale ? T("Pixels entiers", "Integer pixels")
                                                            : T("Maximale", "Fill")); },
         nullptr, [this](int) { settings.integer_scale = !settings.integer_scale; }, nullptr, nullptr},
        {fixed(T("Couleurs", "Colours")), [this] { return palette_name(settings.shown_palette()); }, nullptr,
         [this](int dir) { cycle_palette(dir); },
         not_original, nullptr},
        {fixed(T("Effet CRT", "CRT look")), [this] { return on_off(settings.crt); },
         [this] { push_page(Page::Crt); }, nullptr, nullptr, nullptr},
        {fixed(T("Habillage", "Artwork")),
         [this] {
             if (!artwork.loaded()) return std::string(T("Introuvable", "Not found"));
             return artwork_active() ? pretty(settings.artwork_view) : std::string(T("Non", "Off"));
         },
         [this] { push_page(Page::Artwork); }, nullptr, nullptr, nullptr},
        back_item(),
    };
    d.items[5].submenu = d.items[6].submenu = true;
    if (!invaders()) d.items.erase(d.items.begin() + 4); // the colours are the game's own
    d.note = [this] {
        return std::string(settings.tate && screen_portrait
                               ? T("Le système affiche déjà cet écran à la verticale : l'image n'est pas tournée en plus.",
                                   "The system already shows this screen upright: the picture is not turned again.")
                               : "");
    };

    auto& adv = pages[size_t(Page::Advanced)];
    adv.title = T("Avancé", "Advanced");
    adv.items = {
        {fixed(T("Synchronisation", "Sync")),
         [this] {
             if (!settings.exact_sync) return std::string(T("Écran", "Display"));
             char buf[64];
             SDL_snprintf(buf, sizeof buf, T("%.2f Hz exacts", "Exact %.2f Hz"), info().refresh_hz);
             return std::string(buf);
         },
         nullptr,
         [this](int) {
             settings.exact_sync = !settings.exact_sync;
             configure_pacing();
         },
         nullptr, nullptr},
        {fixed(T("Réactivité", "Responsiveness")),
         [this] { return std::string(settings.low_lag ? T("Maximale", "Highest") : T("Normale", "Standard")); }, nullptr,
         [this](int) {
             settings.low_lag = !settings.low_lag;
             late.reset();
         },
         nullptr, nullptr},
        {fixed(T("Délai d'image", "Frame delay")),
         [this] { return settings.low_lag ? std::string(T("Auto", "Auto")) : std::to_string(settings.frame_delay_ms) + " ms"; },
         nullptr,
         [this](int dir) { settings.frame_delay_ms = std::clamp(settings.frame_delay_ms + 2 * dir, 0, 12); },
         [this] { return !settings.low_lag && vsync; }, nullptr},
        {fixed(T("Moteur de rendu", "Renderer")),
         [this] {
             const std::string& r = settings.renderer;
             std::string name = r == "opengl" ? "OpenGL" : r == "direct3d11" ? "Direct3D 11"
                                : r == "direct3d12" ? "Direct3D 12" : r == "vulkan" ? "Vulkan"
                                : T("Auto", "Auto");
             return name + " (" + renderer_name + ")";
         },
         nullptr,
         [this](int dir) {
             static const char* const kDrivers[] = {"auto", "opengl", "direct3d11", "direct3d12", "vulkan"};
             int i = 0;
             for (int j = 0; j < 5; ++j)
                 if (settings.renderer == kDrivers[j]) i = j;
             settings.renderer = kDrivers[(i + (dir < 0 ? 4 : 1)) % 5];
             notify(T("Pris en compte au prochain lancement", "Applies at the next launch"));
         },
         nullptr, nullptr},
        {fixed(T("Infos à l'écran", "On-screen info")),
         [this] {
             return std::string(settings.show_stats == 0   ? T("Non", "Off")
                                : settings.show_stats == 1 ? T("Simple", "Simple")
                                                           : T("Détails", "Details"));
         },
         nullptr, [this](int dir) { settings.show_stats = (settings.show_stats + (dir < 0 ? 2 : 1)) % 3; }, nullptr,
         nullptr},
        sub("ROM", "ROM", Page::Rom),
        back_item(),
    };
    adv.note = [this] {
        char buf[128], timer[64];
        SDL_snprintf(timer, sizeof timer, T("minuterie %.2f Hz", "%.2f Hz timer"), pacer.game_hz);
        SDL_snprintf(buf, sizeof buf, T("Écran %.2f Hz, %s", "Display %.2f Hz, %s"), double(pacer.refresh),
                     pacer.locked ? T("jeu calé sur l'écran", "game locked to display") : timer);
        return std::string(buf);
    };
    auto& crt_page = pages[size_t(Page::Crt)];
    crt_page.title = T("Effet CRT", "CRT look");
    auto level_item = [this](const char* fr, const char* en, int ae::Settings::*field) {
        return MenuItem{fixed(T(fr, en)),
                        [this, field] { return level_text(settings.*field); },
                        nullptr,
                        [this, field](int dir) { settings.*field = std::clamp(settings.*field + dir, 0, 10); },
                        [this] { return settings.crt; }, nullptr};
    };
    crt_page.items = {
        {fixed(T("Effet CRT", "CRT look")), [this] { return on_off(settings.crt); }, nullptr,
         [this](int) { settings.crt = !settings.crt; }, nullptr, nullptr},
        raster_only(level_item("Lignes de balayage", "Scanlines", &ae::Settings::crt_scanlines)),
        raster_only(level_item("Phosphore", "Phosphor mask", &ae::Settings::crt_mask)),
        raster_only(level_item("Halo", "Glow", &ae::Settings::crt_glow)),
        level_item("Écran bombé", "Curvature", &ae::Settings::crt_curve),
        level_item("Vignettage", "Vignette", &ae::Settings::crt_vignette),
        {fixed(T("Valeurs par défaut", "Defaults")), nullptr,
         [this] {
             ae::Settings d;
             settings.crt_scanlines = d.crt_scanlines;
             settings.crt_mask = d.crt_mask;
             settings.crt_glow = d.crt_glow;
             settings.crt_curve = d.crt_curve;
             settings.crt_vignette = d.crt_vignette;
             beep(UiSound::Select);
         },
         nullptr, [this] { return settings.crt; }, nullptr},
        back_item(),
    };
    // A vector monitor has no scanlines nor phosphor stripes, and the
    // lines have their own glow: only the curve and the vignette.
    std::erase_if(crt_page.items, [&](const MenuItem& m) { return m.raster_only && is_vector; });
    crt_page.note = [this] {
        return std::string(T("Chaque effet de 0 à 10, visible en direct", "Each effect from 0 to 10, live preview"));
    };

    auto& art = pages[size_t(Page::Artwork)];
    art.title = T("Habillage", "Artwork");
    art.items = {
        {fixed(T("Habillage", "Artwork")), [this] { return on_off(settings.artwork); }, nullptr,
         [this](int) {
             settings.artwork = !settings.artwork;
             if (rom_loaded) upload_frame();
         },
         [this] { return artwork.loaded(); }, nullptr},
        {fixed(T("Vue", "View")), [this] { return pretty(settings.artwork_view); }, nullptr,
         [this](int dir) {
             std::vector<std::string> v = artwork.view_names();
             if (v.empty()) return;
             auto it = std::find(v.begin(), v.end(), settings.artwork_view);
             int i = it == v.end() ? 0 : int(it - v.begin());
             i = (i + (dir < 0 ? int(v.size()) - 1 : 1)) % int(v.size());
             select_artwork_view(v[size_t(i)]);
         },
         [this] { return artwork_active(); }, nullptr},
        {fixed(T("Cadrage", "Framing")),
         [this] {
             return std::string(settings.artwork_zoom >= 2   ? T("Jeu", "Game")
                                : settings.artwork_zoom == 1 ? T("Écran", "Screen")
                                                             : T("Vue entière", "Whole view"));
         },
         nullptr, [this](int dir) { settings.artwork_zoom = (settings.artwork_zoom + (dir < 0 ? 2 : 1)) % 3; },
         [this] { return artwork_active(); }, nullptr},
        {fixed(T("Taille de l'écran", "Screen size")),
         [this] { return std::to_string(settings.artwork_screen_size) + " %"; }, nullptr,
         [this](int dir) {
             settings.artwork_screen_size = std::clamp(settings.artwork_screen_size + 2 * dir, 60, 100);
         },
         [this] { return artwork_active(); }, nullptr},
        {fixed(T("Cadre en haut et en bas", "Frame above and below")),
         [this] { return std::to_string(settings.artwork_margin) + " %"; }, nullptr,
         [this](int dir) { settings.artwork_margin = std::clamp(settings.artwork_margin + dir, 0, 20); },
         [this] { return artwork_active() && settings.artwork_zoom > 0; }, nullptr},
        {fixed(T("Prolonger sur les côtés", "Extend at the sides")),
         [this] {
             static const char* const fr[] = {"Non", "Flou", "Miroir"};
             static const char* const en[] = {"No", "Blurred", "Mirrored"};
             const int k = settings.artwork_fill_sides % 3;
             return std::string(T(fr[k], en[k]));
         },
         nullptr, [this](int dir) { settings.artwork_fill_sides = (settings.artwork_fill_sides + (dir < 0 ? 2 : 1)) % 3; },
         [this] { return artwork_active(); }, nullptr},
    };
    if (const ae::layout::View* view = artwork.view(settings.artwork_view)) {
        for (const std::string& c : view->collections)
            art.items.push_back(
                {fixed(pretty(c)),
                 [this, c] {
                     auto h = split_list(settings.artwork_hidden);
                     return on_off(std::find(h.begin(), h.end(), c) == h.end());
                 },
                 nullptr,
                 [this, c](int) {
                     auto h = split_list(settings.artwork_hidden);
                     auto it = std::find(h.begin(), h.end(), c);
                     if (it == h.end()) h.push_back(c);
                     else h.erase(it);
                     settings.artwork_hidden = join_list(h);
                     if (rom_loaded) upload_frame();
                 },
                 [this] { return artwork_active(); }, nullptr});
    }
    art.items.push_back({fixed(T("Ouvrir le dossier artwork", "Open the artwork folder")), nullptr,
                         [this] {
                             std::string url = "file:///" + path_str(artwork_dir);
                             if (!SDL_OpenURL(url.c_str()))
                                 notify(T("Impossible d'ouvrir le dossier", "Cannot open the folder"));
                         },
                         nullptr, nullptr, nullptr});
    art.items.push_back({fixed(T("Rechercher à nouveau", "Search again")), nullptr,
                         [this] {
                             load_artwork(find_artwork());
                             notify(artwork_status);
                         },
                         nullptr, nullptr, nullptr});
    art.items.push_back(back_item());
    art.note = [this] { return artwork_status; };
    art.body = [this] {
        if (artwork.loaded()) return std::string();
        return std::string(T("Mets un artwork MAME (le zip du jeu avec son fichier .lay, invaders.zip...) dans le "
                             "dossier artwork, ou glisse-le sur la fenêtre.",
                             "Put a MAME artwork (the game's zip with its .lay file, invaders.zip...) in the "
                             "artwork folder, or drop it on the window."));
    };

    auto& s = pages[size_t(Page::Sound)];
    s.title = T("Son", "Sound");
    s.body = [this] {
        if (astdelux())
            return std::string(T("Stéréo : le tir et la poussée viennent de la place du vaisseau, la soucoupe et ses "
                                 "tirs de la sienne, chaque explosion de l'endroit où elle a lieu ; le battement reste au centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: the shots and the thrust come from where the ship is, the saucer and its "
                                 "shots from where it is, each explosion from where it happens; the beat stays in the middle. "
                                 "Mono: as the cabinet."));
        if (llander())
            return std::string(T("Stéréo : la poussée et le crash viennent de la place du module ; les bips restent au centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: the thrust and the crash come from where the lander is; the beeps stay in the middle. "
                                 "Mono: as the cabinet."));
        if (galaga())
            return std::string(T("Stéréo : le tir et l'explosion du chasseur viennent de sa place, un ennemi touché "
                                 "s'entend là où il explose. Les musiques restent au centre. Mono : comme la borne.",
                                 "Stereo: the fighter's shot and explosion come from where it is, a hit enemy is heard "
                                 "where it blows up. Tunes stay in the middle. Mono: as the cabinet."));
        if (mooncrst())
            return std::string(T("Stéréo : le tir et l'explosion de la fusée viennent de sa place, le chant des aliens "
                                 "suit ceux qui volent, un alien touché s'entend là où il explose. Les musiques restent au centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: the rocket's shot and explosion come from where it is, the aliens' warble "
                                 "follows the ones flying, a hit alien is heard where it blows up. Tunes stay in the middle. "
                                 "Mono: as the cabinet."));
        if (galaxian())
            return std::string(T("Stéréo : le tir et l'explosion du vaisseau viennent de sa place, le bourdonnement "
                                 "de l'essaim du centre des aliens restants. Le sifflement des piqués suit les aliens qui plongent, un alien touché s'entend là où il explose, les musiques restent au centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: the shot and the ship's explosion come from where it is, the swarm's hum "
                                 "from the middle of the aliens left. The dive whistle follows the diving aliens, a hit alien is heard where it blows up, tunes stay in the middle. "
                                 "Mono: as the cabinet."));
        if (phoenix())
            return std::string(T("Stéréo : le tir, le bouclier et l'explosion du vaisseau viennent de sa place, un oiseau "
                                 "touché s'entend là où il explose, le chant des oiseaux vient du centre de ceux qui restent. "
                                 "Les musiques restent au centre. Mono : comme la borne.",
                                 "Stereo: the ship's shot, shield and explosion come from where it is, a hit bird is heard "
                                 "where it blows up, the birds' warble comes from the middle of those left. "
                                 "Tunes stay in the middle. Mono: as the cabinet."));
        if (gorf())
            return std::string(T("Stéréo : le tir et l'explosion du vaisseau viennent de sa place, un ennemi touché "
                                 "s'entend là où il explose, les plongeurs et les vaisseaux qui approchent là où ils volent. "
                                 "La voix et les musiques restent au centre. Mono : comme la borne.",
                                 "Stereo: the ship's shot and explosion come from where it is, a hit enemy is heard "
                                 "where it blows up, the divers and the ships coming nearer where they fly. "
                                 "The voice and the tunes stay in the middle. Mono: as the cabinet."));
        if (spiders())
            return std::string(T("Stéréo : le tir et l'explosion du vaisseau viennent de sa place, une araignée s'entend "
                                 "là où elle s'envole, se pose ou explose, et ce qui tombe là où il tombe. "
                                 "Les musiques restent au centre. Mono : comme la borne.",
                                 "Stereo: the ship's shot and explosion come from where it is, a spider is heard where it "
                                 "takes off, lands or blows up, and what falls where it falls. "
                                 "Tunes stay in the middle. Mono: as the cabinet."));
        if (shollow())
            return std::string(T("Stéréo : le tir, le bouclier et l'explosion du vaisseau viennent de sa place, un démon touché "
                                 "s'entend là où il explose, ce qui tombe et Satan là où ils sont. Le reste vient des deux puces de son "
                                 "de la borne, l'une à gauche, l'autre à droite. Mono : tout au centre.",
                                 "Stereo: the ship's shot, shield and explosion come from where it is, a hit demon is heard "
                                 "where it blows up, what falls and Satan where they are. The rest comes from the cabinet's two "
                                 "sound chips, one on the left, the other on the right. Mono: all in the middle."));
        if (scramble())
            return std::string(T("Stéréo : le tir et l'explosion du vaisseau viennent de sa place, une bombe s'entend siffler là où "
                                 "elle tombe et une cible là où elle explose. Le reste vient du centre, et les voix des musiques "
                                 "des deux côtés. Mono : comme la borne.",
                                 "Stereo: the ship's shot and explosion come from where it is, a bomb is heard whistling where it "
                                 "falls and a target where it blows up. The rest comes from the middle, and the voices of the tunes "
                                 "from both sides. Mono: as the cabinet."));
        if (frogger())
            return std::string(T("Stéréo : les bonds de la grenouille, sa chute dans l'eau ou sous une voiture viennent de sa place, "
                                 "la mouche avalée de son abri. Les voix des musiques viennent des deux côtés, le reste du centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: the frog's hops, its fall in the water or under a car come from where it is, an eaten fly "
                                 "from its home. The voices of the tunes come from both sides, the rest from the middle. "
                                 "Mono: as the cabinet."));
        if (defender())
            return std::string(T("Stéréo : le tir, la poussée et l'explosion du vaisseau viennent de sa place, un ennemi s'entend là où il apparaît, tire ou explose, et un humain là où il crie. Le reste vient du centre. Mono : comme la borne.",
                                 "Stereo: the ship's shot, thrust and explosion come from where it is, an enemy is heard where it appears, fires or blows up, and a human where it cries. The rest comes from the middle. Mono: as the cabinet."));
        if (dkong())
            return std::string(T("Stéréo : les pas et le saut de Mario viennent de sa place, les coups de Kong de la sienne, "
                                 "les points gagnés et les chutes de l'endroit où ils ont lieu. Les musiques restent au centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: Mario's steps and jump come from where he is, Kong's stomps from where he is, "
                                 "points won and falls from where they happen. Tunes stay in the middle. "
                                 "Mono: as the cabinet."));
        if (!invaders())
            return std::string(T("Stéréo : les bruits de Pac-Man (pastilles, fruit, fantôme mangé, mort) viennent "
                                 "de sa place, la sirène du centre des fantômes. Les musiques restent au centre. "
                                 "Mono : comme la borne.",
                                 "Stereo: Pac-Man's sounds (dots, fruit, ghost eaten, death) come from where he is, "
                                 "the siren from the middle of the ghosts. Tunes stay in the middle. "
                                 "Mono: as the cabinet."));
        return std::string(T("Stéréo : chaque bruit vient de la place de ce qui le fait (canon, tir, envahisseur, "
                             "soucoupe), la marche du centre du groupe d'envahisseurs. Mono : comme la borne.",
                             "Stereo: each sound comes from where its source is (cannon, shot, invader, saucer), "
                             "the march from the middle of the invaders. Mono: as the cabinet."));
    };
    s.items = {
        {fixed(T("Volume", "Volume")), [this] { return std::to_string(settings.volume) + " %"; }, nullptr,
         [this](int dir) { settings.volume = std::clamp(settings.volume + 5 * dir, 0, 100); }, nullptr, nullptr,
         [this] { return float(settings.volume) / 100.0f; },
         [this](float f) { settings.volume = std::clamp(int(std::lround(f * 20.0f)) * 5, 0, 100); }},
        {fixed(T("Muet", "Mute")), [this] { return on_off(settings.muted); }, nullptr,
         [this](int) { settings.muted = !settings.muted; }, nullptr, nullptr},
        {fixed(T("Stéréo", "Stereo")),
         [this] { return settings.shown_stereo() == 0 ? std::string(T("Mono", "Mono")) : std::to_string(settings.shown_stereo()) + " %"; },
         nullptr, [this](int dir) { settings.stereo = std::clamp(settings.stereo + 10 * dir, 0, 100); },
         not_original, nullptr, [this] { return float(settings.shown_stereo()) / 100.0f; },
         [this](float f) { settings.stereo = std::clamp(int(std::lround(f * 10.0f)) * 10, 0, 100); }},
        {fixed(T("Sons du menu", "Menu sounds")), [this] { return on_off(settings.ui_sounds); }, nullptr,
         [this](int) { settings.ui_sounds = !settings.ui_sounds; }, nullptr, nullptr},
        back_item(),
    };
    if (scramble())
        s.items.insert(s.items.begin() + 3,
                       {fixed(T("Écho des cavernes", "Cave echo")), [this] { return on_off(settings.sc_echo); }, nullptr,
                        [this](int) { settings.sc_echo = !settings.sc_echo; profile_touched(); }, nullptr, nullptr});
    if (defender())
        s.items.insert(s.items.begin() + 3,
                       {fixed(T("Son ample", "Fuller sound")), [this] { return on_off(settings.df_sound); }, nullptr,
                        [this](int) { settings.df_sound = !settings.df_sound; profile_touched(); }, nullptr, nullptr});
    // Positional stereo: Space Invaders (synthesized sound), Pac-Man (its
    // voices) and Galaxian (its four sources). A board that does not place
    // its sounds gets no such setting.
    if (!invaders() && !pacman() && !gal_board() && !galaga() && !astdelux() && !llander() && !berzerk() && !phoenix() && !dkong() && !gorf() && !spiders() && !shollow() && !scramble() && !frogger() && !defender()) {
        s.items.erase(s.items.begin() + 2);
        s.body = nullptr;
    }

    // Controls: keyboard, gamepad (with its vibration and light bar), joystick.
    auto& c = pages[size_t(Page::Controls)];
    c.title = T("Commandes", "Controls");
    c.items.clear();
    c.items.push_back(group_header(T("Clavier", "Keyboard")));
    // No coin key: credits are handled by the launcher.
    for (int a : game_actions()) {
        c.items.push_back({[this, a] { return action_name(ae::Action(a)); },
                           [this, a] {
                               return capture_key_for == a ? std::string(T("Appuie…", "Press…")) : std::string();
                           },
                           [this, a] {
                               capture_key_for = a;
                               beep(UiSound::Toggle);
                           },
                           nullptr, nullptr,
                           [this, a] {
                               if (capture_key_for == a) return ae::Glyph{};
                               return ae::Glyph{ae::Glyph::Key, key_of(ae::Action(a))};
                           }});
    }
    c.items.push_back(group_header(T("Manette", "Gamepad")));
    for (int a : game_actions()) {
        c.items.push_back({[this, a] { return action_name(ae::Action(a)); },
                           [this, a] {
                               return capture_button_for == a ? std::string(T("Appuie…", "Press…"))
                                                              : std::string();
                           },
                           [this, a] {
                               capture_button_for = a;
                               beep(UiSound::Toggle);
                           },
                           nullptr, nullptr,
                           [this, a] {
                               if (capture_button_for == a) return ae::Glyph{};
                               ae::Glyph g{ae::Glyph::Button};
                               g.button = settings.buttons[size_t(a)];
                               return g;
                           }});
    }
    // Nintendo habit: A (right) selects in the menus, B (bottom) goes back.
    c.items.push_back({fixed(T("Valider (Nintendo)", "Select (Nintendo)")),
                       [this] {
                           return std::string(settings.nintendo_confirm_a ? T("Bouton A", "A button")
                                                                          : T("Bouton B", "B button"));
                       },
                       nullptr, [this](int) { settings.nintendo_confirm_a = !settings.nintendo_confirm_a; },
                       nullptr, nullptr});
    vibration_item = int(c.items.size());
    c.items.push_back(
        {fixed(T("Vibration", "Vibration")),
         [this] { return settings.rumble == 0 ? std::string(T("Non", "Off")) : std::to_string(settings.rumble) + " %"; },
         nullptr,
         [this](int dir) {
             settings.rumble = std::clamp(settings.rumble + 5 * dir, 0, 100);
             rumble(Rumble::Test);
         },
         nullptr, nullptr, [this] { return float(settings.rumble) / 100.0f; },
         [this](float f) { settings.rumble = std::clamp(int(std::lround(f * 20.0f)) * 5, 0, 100); }});
    c.items.push_back({fixed(T("Essayer la vibration", "Try the vibration")), nullptr,
                       [this] {
                           beep(UiSound::Select);
                           rumble(Rumble::Death);
                       },
                       nullptr, [this] { return settings.rumble > 0 && can_rumble(); }, nullptr});
    c.items.push_back({fixed(T("Barre lumineuse", "Light bar")),
                       [this] {
                           return std::string(settings.pad_light ? T("Couleur du thème", "Theme colour")
                                                                 : T("Normale", "Standard"));
                       },
                       nullptr, [this](int) { settings.pad_light = !settings.pad_light; }, nullptr, nullptr});
    // A plain joystick: its roles, shown while one is plugged in.
    if (joy) c.items.push_back(group_header("Joystick"));
    for (int r = 0; joy && r < ae::kJoyRoleCount; ++r) {
        c.items.push_back({[this, r] { return joy_role_name(ae::JoyRole(r)); },
                           [this, r] {
                               return capture_joy_for == r ? std::string(T("Appuie…", "Press…")) : std::string();
                           },
                           [this, r] {
                               capture_joy_for = r;
                               beep(UiSound::Toggle);
                           },
                           nullptr, nullptr,
                           [this, r] {
                               if (capture_joy_for == r) return ae::Glyph{};
                               return joy_glyph(ae::JoyRole(r));
                           }});
    }
    c.items.push_back({fixed(T("Valeurs par défaut", "Defaults")), nullptr,
                       [this] {
                           settings.reset_controls();
                           notify(T("Commandes par défaut", "Default controls"));
                           beep(UiSound::Select);
                       },
                       nullptr, nullptr, nullptr});
    c.items.push_back(back_item());
    c.note = [this] {
        std::string n = pad ? std::string(T("Manette : ", "Gamepad: ")) + pad_name()
                            : std::string(T("Pas de manette", "No gamepad"));
        if (pad && !pad_kind().empty() && pad_name().find(pad_kind()) == std::string::npos) n += " (" + pad_kind() + ")";
        if (pads.size() > 1) n += T(" · ", " · ") + std::to_string(pads.size()) + T(" manettes", " gamepads");
        if (joy) n += T(" · ", " · ") + std::string(T("Joystick : ", "Joystick: ")) + joy_name();
        if ((pad || joy) && !can_rumble()) n += T(" · ne vibre pas", " · cannot vibrate");
        return n;
    };

    auto& i = pages[size_t(Page::Interface)];
    i.title = T("Interface", "Interface");
    i.items = {
        language_item(),
        {fixed(T("Thème", "Theme")), [this] { return std::string(T(ae::theme(settings.theme).name_fr, ae::theme(settings.theme).name_en)); }, nullptr,
         [this](int dir) { settings.theme = (settings.theme + dir + ae::theme_count()) % ae::theme_count(); },
         nullptr, nullptr},
        {fixed(T("Position du menu", "Menu side")),
         [this] { return std::string(settings.menu_left ? T("À gauche", "Left") : T("À droite", "Right")); },
         nullptr, [this](int) { settings.menu_left = !settings.menu_left; }, nullptr, nullptr},
        {fixed(T("Masquer le menu en partie", "Hide menu while playing")),
         [this] { return on_off(settings.menu_autohide); }, nullptr,
         [this](int) { settings.menu_autohide = !settings.menu_autohide; }, nullptr, nullptr},
        {fixed(T("Annonce des succès", "Announce achievements")),
         [this] { return on_off(settings.announce_achievements); }, nullptr,
         [this](int) { settings.announce_achievements = !settings.announce_achievements; }, nullptr, nullptr},
        back_item(),
    };

    // Every language with its flag, in two columns as in Swarm Attack.
    auto& lp = pages[size_t(Page::Language)];
    lp.title = T("Langue", "Language");
    lp.columns = 2;
    lp.items.clear();
    for (int k = 0; k < ae::kLanguageCount; ++k) {
        MenuItem li{fixed(ae::kLanguages[k].name), nullptr,
                    [this, k] {
                        if (settings.language == k) return;
                        settings.language = k;
                        rebuild_pending = true;
                    },
                    nullptr, nullptr, nullptr};
        li.flag = ae::kLanguages[k].id;
        li.checked = [this, k] { return settings.language == k; };
        lp.items.push_back(std::move(li));
    }
    lp.items.push_back(back_item());

    // The games' own texts: the same list.
    auto& glp = pages[size_t(Page::GameLanguage)];
    glp.title = T("Langue du jeu", "Game language");
    glp.columns = 2;
    glp.items.clear();
    for (int k = 0; k < ae::kLanguageCount; ++k) {
        MenuItem li{fixed(ae::kLanguages[k].name), nullptr,
                    [this, k] {
                        settings.game_language = k;
                        apply_text_language();
                    },
                    nullptr, nullptr, nullptr};
        li.flag = ae::kLanguages[k].id;
        li.checked = [this, k] { return settings.game_language == k; };
        glp.items.push_back(std::move(li));
    }
    glp.items.push_back(back_item());

    auto& sc = pages[size_t(Page::Scores)];
    sc.title = T("Meilleurs scores", "Best scores");
    sc.items = {
        {fixed(T("Effacer les scores…", "Clear the scores…")), nullptr,
         [this] {
             ask(T("Effacer les dix meilleurs scores ?", "Clear the ten best scores?"), [this] {
                 scoreboard.clear();
                 fresh_ranks.clear();
                 if (keeps_own_scores()) {
                     // The game's own table: its memory blank, as a new board's.
                     board->set_nvram(std::vector<uint8_t>(board->nvram().size(), 0));
                     nvram_untrusted = false;
                     check_nvram();
                 }
                 save_scores();
                 std::error_code ec;
                 fs::remove(hiscore_path(), ec);
                 if (rom_loaded) board->set_high_score(0);
                 notify(T("Meilleurs scores effacés", "Best scores cleared"));
             });
         },
         nullptr, [this] { return !scoreboard.entries().empty(); }, nullptr},
        back_item(),
    };
    sc.note = nullptr;

    build_replay_pages();

    // Statistics and achievements of the game shown behind the menu.
    auto& st = pages[size_t(Page::Stats)];
    st.title = T("Statistiques", "Statistics");
    MenuItem done_item = sub("Succès", "Achievements", Page::Achievements);
    done_item.value = [this] {
        return std::to_string(record().done_count(info().id)) + "/" + std::to_string(ae::achievements_of(info().id).size());
    };
    st.items = {
        done_item,
        sub("Tous les jeux", "All games", Page::AllStats),
        {fixed(T("Effacer les statistiques…", "Clear the statistics…")), nullptr,
         [this] {
             ask(T("Effacer les statistiques et les succès de ce jeu ?", "Clear this game's statistics and achievements?"), [this] {
                 clear_record();
                 notify(T("Statistiques effacées", "Statistics cleared"));
             });
         },
         nullptr, [this] { return record().seconds > 0.0 || !record().done.empty(); }, nullptr},
        back_item(),
    };
    st.note = [this] {
        return std::string(info().title) + ". " +
               T("Une partie avec retour arrière ou règles modifiées ne compte que pour le temps de jeu.",
                 "A game with rewind or changed rules only counts for the time played.");
    };
    auto& ac = pages[size_t(Page::Achievements)];
    ac.title = T("Succès", "Achievements");
    ac.items = {back_item()};
    ac.note = [this] {
        return std::string(info().title) + " · " +
               done_text(record().done_count(info().id), int(ae::achievements_of(info().id).size()));
    };
    auto& al = pages[size_t(Page::AllStats)];
    al.title = T("Tous les jeux", "All games");
    al.items = {back_item()};
    al.note = [this] { return done_text(achievements_done(), int(ae::achievements().size())); };

    auto& in = pages[size_t(Page::Initials)];
    in.title = T("Meilleur score !", "High score!");
    in.items.clear();
    in.note = [this] { return initials_note(); };

    auto& r = pages[size_t(Page::Rom)];
    r.title = "ROM";
    r.items = {
        {fixed(T("Ouvrir un fichier", "Open a file")), nullptr, [this] { open_file_dialog(); }, nullptr, nullptr,
         nullptr},
        {fixed(T("Ouvrir le dossier roms", "Open the roms folder")), nullptr,
         [this] {
             std::string url = "file:///" + path_str(roms_dir);
             if (!SDL_OpenURL(url.c_str())) notify(T("Impossible d'ouvrir le dossier", "Cannot open the folder"));
         },
         nullptr, nullptr, nullptr},
        {fixed(T("Rechercher à nouveau", "Search again")), nullptr,
         [this] {
             std::string p = find_rom();
             if (p.empty()) {
                 notify(T("Aucune ROM trouvée", "No ROM found"));
                 beep(UiSound::Error);
             } else {
                 open_rom_file(p);
             }
         },
         nullptr, nullptr, nullptr},
        back_item(),
    };
    r.note = [this] {
        if (!rom_loaded) return std::string(T("Aucune ROM chargée", "No ROM loaded"));
        return std::string(rom_verified ? T("ROM vérifiée", "ROM verified")
                                        : T("ROM chargée, version non vérifiée", "ROM loaded, unknown version"));
    };
    r.body = [this] {
        return std::string(T("Place les ROM (pacman.zip, invaders.zip...) dans le dossier roms, à côté du "
                             "programme : l'écran de choix des jeux les trouve. Tu peux aussi glisser un fichier "
                             "sur la fenêtre.",
                             "Put the ROMs (pacman.zip, invaders.zip...) in the roms folder next to the program: "
                             "the game selection screen finds them. You can also drop a file on the window."));
    };
}

} // namespace ae::app
