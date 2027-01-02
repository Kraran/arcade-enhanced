#include "app.h"

#include "../core/score_format.h"

// Game: starting and resetting a board, cabinet rules, scores and NVRAM,
// rumble and controller light, initials entry, controller directions, and
// state save / load helpers.

namespace ae::app {

void App::skip_boot() {
    board->inputs = {};
    if (!replaying()) board->set_text_language(settings.shown_game_language()); // Defender writes its title once, as it boots
    for (int f = 0; f < 60 * 30 && board->booting(); ++f) board->run_frame();
}

void App::start_game() {
    if (replaying()) {
        replayer.stop();
        board->set_text_language(settings.shown_game_language());
    }
    recorder.clear();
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
    web_alarm.reset();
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
    rewind_used = false;
    audio.synth.reset();
    last_port3 = 0;
    pac_watch.reset();
    gal_watch.reset();
    galaga_watch.reset();
    ast_watch.reset();
    lander_watch.reset();
    tracker.reset();
    game_started = true;
    paused = false;
    launcher.cancel();
    game_over.reset(*board);
    fresh_ranks.clear();
    close_menu();
}

void App::launch(int players, int mission) {
    if (info().one_player) players = 1;
    if (mission >= 0) last_mission = mission;
    last_players = players;
    nvram_untrusted = false;
    // Rules changed in the menu since the board was reset: reset it, so
    // that they apply to this game and its scores are judged by them.
    if (!game_started || game_running() || rules_key() != applied_rules) start_game();
    rewind_used = false;
    launcher.request(players, mission);
    paused = false;
    close_menu();
}

void App::launch_from_menu(int players, int mission) {
    beep(UiSound::Select);
    if (game_running())
        ask(T("Abandonner la partie en cours ?", "Abandon the current game?"),
            [this, players, mission] { launch(players, mission); });
    else
        launch(players, mission);
}

void App::apply_settings_to_machine() {
    machine.dips.coin_info = false; // no "1 player 1 coin" table: coins are not the player's business
    audio.synth.volume = float(settings.volume) / 100.0f;
    audio.synth.muted = settings.muted;
    audio.synth.stereo = float(settings.shown_stereo()) / 100.0f;
    board->set_stereo(float(settings.shown_stereo()) / 100.0f); // boards that place their own sounds (Pac-Man)
    board->set_own_texts(settings.profile == ae::ProfileOriginal);
    if (mooncrst()) static_cast<ae::Galaxian&>(*board).dock_clunk = settings.mc_clunk;
    if (scramble()) {
        auto& sc = static_cast<ae::Scramble&>(*board);
        sc.cave_echo = settings.sc_echo;
    }
    if (defender()) static_cast<ae::Defender&>(*board).full_sound = settings.df_sound;
    if (dkong()) {
        auto& dk = static_cast<ae::DonkeyKong&>(*board);
        if (!replaying()) dk.repair_level_22(settings.dk_level22);
        dk.time_alert = settings.dk_time_alert;
    }
    if (astdelux() && !replaying()) static_cast<ae::AsteroidsDeluxe&>(*board).set_corrected(true);
    if (gorf()) {
        auto& g = static_cast<ae::Gorf&>(*board);
        g.clear_voice = settings.gorf_voice;
        if (!replaying()) {
            g.quick = settings.gorf_quick;
            g.cabinet_clock = true; // a replay made before them may have turned them off
            g.set_translated(true);
        }
    }
    if (spiders() && !replaying()) {
        auto& s = static_cast<ae::Spiders&>(*board);
        s.set_translated(true);
        s.set_skipping(ae::Spiders::Skip::All);
    }
    if (!replaying()) set_quick(settings.quick);
    if (berzerk()) {
        auto& bz = static_cast<ae::Berzerk&>(*board);
        bz.clear_voice = settings.bz_voice;
        const bool use_pad = show_pad();
        auto label = [&](ae::Action a) {
            return use_pad ? ui.button_name(settings.buttons[size_t(a)]) : ui.key_name(settings.keys[size_t(a)]);
        };
        bz.set_start_keys(label(ae::Action::Start1), label(ae::Action::Start2));
    }
}

void App::set_quick(bool on) {
    if (astdelux()) static_cast<ae::AsteroidsDeluxe&>(*board).quick = on;
    if (mooncrst()) static_cast<ae::Galaxian&>(*board).quick = on;
    if (spiders()) static_cast<ae::Spiders&>(*board).quick = on;
    if (defender()) static_cast<ae::Defender&>(*board).quick = on;
}

std::string App::rules_key() const {
    return std::to_string(settings.lives) + "/" + std::to_string(int(settings.bonus_at_1000)) + "/" +
           std::to_string(settings.pac_lives) + "/" + std::to_string(settings.pac_bonus) + "/" +
           std::to_string(int(settings.pac_hard)) + "/" + std::to_string(int(settings.pac_alt_names)) + "/" +
           std::to_string(settings.gal_lives) + "/" + std::to_string(settings.gal_bonus) + "/" +
           std::to_string(settings.ll_fuel_bonus) + "/" + std::to_string(settings.mc_bonus) + "/" +
           std::to_string(settings.dk_lives) + "/" + std::to_string(settings.dk_bonus);
}

void App::apply_text_language() {
    board->set_text_language(settings.shown_game_language());
    refresh_view();
    if (!rom_loaded || board->vectors()) return;
    if (invaders()) take_mono();
    upload_frame();
}

void App::apply_cabinet_rules() {
    machine.dips.lives = settings.lives;
    machine.dips.bonus_at_1000 = settings.bonus_at_1000;
    ae::PacManDips d;
    d.lives = settings.pac_lives;
    d.bonus = settings.pac_bonus;
    d.hard = settings.pac_hard;
    d.alt_names = settings.pac_alt_names;
    board->set_pacman_dips(d);
    ae::GalaxianDips gd;
    gd.lives = settings.gal_lives;
    gd.bonus = mooncrst() ? settings.mc_bonus : settings.gal_bonus;
    board->set_galaxian_dips(gd);
    if (llander()) static_cast<ae::LunarLander&>(*board).fuel_bonus = settings.ll_fuel_bonus;
    if (dkong()) static_cast<ae::DonkeyKong&>(*board).set_rules(settings.dk_lives, settings.dk_bonus);
    cabinet_rules.lives = settings.lives;
    cabinet_rules.bonus_at_1000 = settings.bonus_at_1000;
    cabinet_rules.pac_lives = d.lives;
    cabinet_rules.pac_bonus = d.bonus;
    cabinet_rules.pac_hard = d.hard;
    cabinet_rules.pac_alt_names = d.alt_names;
    cabinet_rules.gal_lives = gd.lives;
    cabinet_rules.gal_bonus = gd.bonus;
    cabinet_rules.ll_fuel_bonus = settings.ll_fuel_bonus;
    cabinet_rules.dk_lives = settings.dk_lives;
    cabinet_rules.dk_bonus = settings.dk_bonus;
    applied_rules = rules_key();
    rules_changed = rules_differ_from_factory();
}

bool App::rules_differ_from_factory() const {
    if (invaders()) return settings.lives != 3 || settings.bonus_at_1000;
    if (std::string_view(info().id) == "pacman")
        return settings.pac_lives != 3 || settings.pac_bonus != 10000 || settings.pac_hard || settings.pac_alt_names;
    if (std::string_view(info().id) == "galaxian") return settings.gal_lives != 3 || settings.gal_bonus != 7000;
    if (mooncrst()) return settings.mc_bonus != 30000;
    if (dkong()) return settings.dk_lives != 3 || settings.dk_bonus != 7000;
    // Lunar Lander: the cabinet adds fuel only for coins. The bonus of 2
    // per point is this application's rule, the records' reference;
    // less is harder, 3 makes the records too easy.
    if (llander()) return settings.ll_fuel_bonus > 2;
    return false;
}

void App::load_scores() {
    scoreboard.clear();
    if (keeps_own_scores()) return; // read from the board once its ROM is loaded
    if (scoreboard.load(scores_path())) return;
    {
        // The game's own table that earlier versions kept (Galaga's RAM
        // table, Asteroids Deluxe's EAROM): carried over once.
        std::ifstream n(nvram_path(), std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(n)), std::istreambuf_iterator<char>());
        const std::vector<ae::ScoreEntry> old = data.empty() ? std::vector<ae::ScoreEntry>{} : board->import_nvram(data);
        for (const ae::ScoreEntry& e : old)
            scoreboard.insert(ae::Scoreboard::valid_initials(e.initials) ? e.initials : "---", e.score);
        if (!old.empty()) {
            save_scores();
            return;
        }
    }
    std::ifstream f(hiscore_path());
    int v = 0;
    if (f >> v && v > 0) {
        scoreboard.insert("---", std::clamp(v, 0, 9999));
        save_scores();
    }
}

void App::save_scores() {
    std::error_code ec;
    fs::create_directories(game_dir(), ec);
    if (!scoreboard.save(scores_path()))
        notify(T("Impossible d'enregistrer les scores", "Cannot save the scores"));
}

int App::best_score() const { return scoreboard.best(); }

bool App::keeps_own_scores() const { return !board->nvram().empty(); }

void App::load_nvram() {
    if (!keeps_own_scores()) return;
    std::ifstream f(nvram_path(), std::ios::binary);
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (!data.empty() && !board->set_nvram(data)) SDL_Log("nvram: %s ignored (wrong size)", path_str(nvram_path()).c_str());
    nvram_saved = board->nvram();
    nvram_untrusted = false;
    scores_from_board();
}

void App::scores_from_board() {
    scoreboard.clear();
    for (const ae::ScoreEntry& e : board->score_table()) scoreboard.insert(e.initials, e.score);
}

void App::check_nvram() {
    if (!keeps_own_scores() || !rom_loaded) return;
    std::vector<uint8_t> now = board->nvram();
    if (now == nvram_saved) return;
    if (nvram_untrusted) {
        board->set_nvram(nvram_saved);
        return;
    }
    std::error_code ec;
    fs::create_directories(game_dir(), ec);
    if (!ae::write_file_atomic(nvram_path(), now.data(), now.size()))
        notify(T("Impossible d'enregistrer les scores", "Cannot save the scores"));
    nvram_saved = std::move(now);
    const int before = best_score();
    scores_from_board();
    if (best_score() > before && before > 0) notify(T("Meilleur score !", "High score!"));
}

void App::rumble(Rumble kind, float amount) {
    if (replaying()) return;
    float low = 1.0f, high = 1.0f;
    uint32_t ms = 500;
    switch (kind) {
    case Rumble::Thrust: low = 0.04f + 0.18f * amount; high = 0.0f; ms = 160; break; // a hum, by the push
    case Rumble::Landing: low = 0.45f; high = 0.1f; ms = 220; break; // the legs touch down
    case Rumble::Stomp: low = 0.85f; high = 0.3f; ms = 200; break;   // Kong, all his weight
    case Rumble::Hurry: low = 0.25f + 0.35f * amount; high = 0.35f; ms = 110; break; // time nearly up: a beat, harder at the end
    case Rumble::FuelLow: low = 0.0f; high = 0.4f; ms = 90; break;    // a short tick with each low fuel beep
    case Rumble::Shield: low = 0.16f; high = 0.0f; ms = 160; break;   // soft hum, renewed while the shield is up
    case Rumble::Shot: low = 0.15f; high = 0.45f; ms = 80; break;     // light and short
    case Rumble::Death: ms = 800; break;                              // very strong
    case Rumble::GameOver: ms = 1600; break;                          // last cannon: very strong, longer
    case Rumble::Test: ms = 250; break;                               // the strength chosen
    }
    // Square root: the middle of the slider already shakes firmly (50 % gives 71 %).
    const float k = std::sqrt(float(std::clamp(settings.rumble, 0, 100)) / 100.0f);
    auto level = [k](float v) { return uint16_t(std::lround(std::clamp(v * k, 0.0f, 1.0f) * 65535.0f)); };
    const uint16_t lo = level(low), hi = level(high);
    if (kind != Rumble::Shield && kind != Rumble::Thrust) rumble_busy_until = seconds() + ms / 1000.0;
    if (!test_lines.empty()) SDL_Log("RUMBLE kind=%d low=%u high=%u ms=%u", int(kind), lo, hi, ms);
    if (lo == 0 && hi == 0) return;
    if (pad) SDL_RumbleGamepad(pad, lo, hi, ms);
    if (joy) SDL_RumbleJoystick(joy, lo, hi, ms);
}

bool App::has_light() const {
    return pad && SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false);
}

void App::flash_light(double secs) {
    if (!replaying()) light_flash_until = seconds() + secs;
}

bool App::lander_fuel_alarm() const {
    return llander() && settings.ll_fuel_alert && game_started && static_cast<const ae::LunarLander&>(*board).fuel_low();
}

void App::update_light() {
    if (!has_light()) return;
    uint8_t r, g, b;
    const double now = seconds();
    if (!settings.pad_light) {
        r = 0; g = 0; b = 64; // SDL's own colour for player 1
    } else if (now < light_flash_until) {
        // Pulses four times a second, fading with the explosion.
        const double left = light_flash_until - now;
        const float pulse = 0.55f + 0.45f * float(std::cos(left * 25.0));
        r = uint8_t(std::lround(std::round(pulse * 4.0f) / 4.0f * 255.0f)); g = 0; b = 0; // 5 levels: few reports
    } else if (lander_fuel_alarm()) {
        // Lunar Lander's low fuel: amber, blinking twice a second.
        const bool on = std::fmod(now, 0.5) < 0.25;
        r = on ? 255 : 64; g = on ? 110 : 24; b = 0;
    } else {
        const ae::Color c = ui.th().accent;
        r = c.r; g = c.g; b = c.b;
    }
    const uint32_t rgb = (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
    if (rgb == light_sent && pad == light_pad) return;
    light_sent = rgb;
    light_pad = pad;
    SDL_SetGamepadLED(pad, r, g, b);
}

bool App::can_rumble() const {
    auto caps = [](SDL_PropertiesID p) {
        return SDL_GetBooleanProperty(p, SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false);
    };
    return (pad && caps(SDL_GetGamepadProperties(pad))) || (joy && caps(SDL_GetJoystickProperties(joy)));
}

bool App::last_cannon() const {
    const int me = machine.current_player();
    return machine.reserve(me) == 0 && (machine.players() == 1 || machine.reserve(1 - me) == 0);
}

void App::on_game_over() {
    if (!test_lines.empty()) SDL_Log("GAMEOVER f=%llu", (unsigned long long)board->frame_count());
    rewind.clear(); // the scores are taken: no going back into this game
    keep_replay();
    save_record();
    pending_entries.clear();
    if (keeps_own_scores()) {
        // The game asks for the initials itself; a rewound game's entry is undone.
        nvram_untrusted = rewind_used || rules_changed;
        if (rewind_used) notify(T("Retour arrière utilisé : score non retenu", "Rewind used: score not recorded"));
        fresh_ranks.clear();
        return;
    }
    if (rewind_used || rules_changed) {
        // A rewound game, or one played with cabinet rules other than the
        // factory ones, does not enter the best scores (fast forward gives no edge: it counts).
        if (!test_lines.empty())
            SDL_Log("GAMEOVER %s: scores not recorded", rewind_used ? "rewound" : "rules changed");
        if (rewind_used)
            notify(T("Retour arrière utilisé : score non retenu", "Rewind used: score not recorded"));
        else
            notify(T("Règles modifiées : score non retenu", "Rules changed: score not recorded"));
        if (board->high_score() > best_score()) board->set_high_score(best_score());
        fresh_ranks.clear();
        return;
    }
    for (int p = 0; p < game_over.players(); ++p)
        pending_entries.push_back({p, game_over.players(), game_over.score(p)});
    fresh_ranks.clear();
    next_entry();
}

bool App::next_entry() {
    while (!pending_entries.empty()) {
        PendingEntry e = pending_entries.front();
        pending_entries.erase(pending_entries.begin());
        if (!scoreboard.qualifies(e.score)) continue;
        entry = e;
        initials.emplace(settings.last_initials);
        initials_opened_at = SDL_GetTicksNS();
        pad_dir_prev = controller_direction();
        pad_dir_latched = pad_dir_prev != 0; // a direction already held waits for its release
        if (!in_menu) {
            in_menu = true;
            last_words = gorf() || berzerk() || scramble() || frogger() || defender() ? kLastWordsFrames : 0; // Scramble, Frogger: their tune; Defender: its last noise
            last_words_silence = 0;
            if (!last_words) audio.pause(true);
        }
        confirm.reset();
        capture_key_for.reset();
        capture_button_for.reset();
        capture_joy_for.reset();
        stack = {Page::Initials};
        beep(UiSound::Select);
        return true;
    }
    return false;
}

bool App::initials_active() const {
    return in_menu && initials && !confirm && !stack.empty() && stack.back() == Page::Initials;
}

bool App::finishing_words() const {
    return last_words > 0 && in_menu && !stack.empty() && (stack.back() == Page::Initials || stack.back() == Page::Scores);
}

void App::follow_last_words() {
    last_words_silence = board->speaking() ? 0 : last_words_silence + 1;
    if (--last_words > 0 && last_words_silence < kLastWordsPause) return;
    if (!test_lines.empty()) SDL_Log("LASTWORDS end f=%llu", (unsigned long long)board->frame_count());
    last_words = 0;
    audio.pause(true); // back to a menu's stillness
}

void App::follow_ranking() {
    if (!frogger() || !game_started || !rom_loaded || selecting || replaying()) return;
    const auto& s = static_cast<const ae::Frogger&>(*board);
    const int before = s.texts_version();
    board->set_score_list(current_rules().scores);
    if (s.texts_version() == before) return;
    refresh_view();
    upload_frame();
}

bool App::initials_ready() const { return SDL_GetTicksNS() - initials_opened_at > 400'000'000ull; }

void App::submit_initials() {
    if (!initials) return;
    const std::string text = initials->text();
    const int rank = scoreboard.insert(text, entry.score);
    if (rank >= 0) {
        for (int& r : fresh_ranks)
            if (r >= rank) ++r;
        std::erase_if(fresh_ranks, [](int r) { return r >= ae::Scoreboard::kSize; });
        fresh_ranks.push_back(rank);
        save_scores();
    }
    settings.last_initials = text;
    save_settings();
    initials.reset();
    beep(UiSound::Select);
    if (next_entry()) return;
    show_scores_after_game();
}

void App::skip_initials() {
    initials.reset();
    beep(UiSound::Back);
    if (next_entry()) return;
    if ((scramble() || frogger() || defender()) && board->high_score() > best_score()) board->set_high_score(best_score()); // not kept: not the game's record either
    if (!fresh_ranks.empty()) show_scores_after_game();
    else close_menu();
}

void App::show_scores_after_game() {
    stack = {Page::Scores}; // "Back" returns to the game
    pages[size_t(Page::Scores)].cursor = int(pages[size_t(Page::Scores)].items.size()) - 1;
}

std::string App::initials_note() const {
    if (!initials) return {};
    const int rank = scoreboard.rank_for(entry.score);
    std::string s;
    if (entry.players == 2) s += entry.player == 0 ? T("Joueur 1 · ", "Player 1 · ") : T("Joueur 2 · ", "Player 2 · ");
    s += ae::format_score(entry.score) + T(" points · ", " points · ");
    s += ae::place_text(settings.language, rank);
    return s;
}

int App::direction_of(bool up, bool down, bool left, bool right) {
    if (up != down) return up ? 1 : 2;
    if (left != right) return left ? 3 : 4;
    return 0;
}

int App::pad_direction() const {
    if (!pad) return 0;
    const int16_t ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
    const int16_t ay = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    return direction_of(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP) || ay < -20000,
                        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || ay > 20000,
                        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || ax < -20000,
                        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || ax > 20000);
}

App::JoyDirs App::joy_dirs() const {
    JoyDirs d;
    if (!joy) return d;
    if (SDL_GetNumJoystickHats(joy) > 0) {
        const uint8_t hat = SDL_GetJoystickHat(joy, 0);
        d.up = (hat & SDL_HAT_UP) != 0;
        d.down = (hat & SDL_HAT_DOWN) != 0;
        d.left = (hat & SDL_HAT_LEFT) != 0;
        d.right = (hat & SDL_HAT_RIGHT) != 0;
    }
    constexpr int16_t kHalf = 16000;
    if (SDL_GetNumJoystickAxes(joy) >= 2) {
        const int16_t ax = SDL_GetJoystickAxis(joy, 0), ay = SDL_GetJoystickAxis(joy, 1);
        d.left = d.left || ax < -kHalf;
        d.right = d.right || ax > kHalf;
        d.up = d.up || ay < -kHalf;
        d.down = d.down || ay > kHalf;
    }
    return d;
}

int App::joy_direction() const {
    const JoyDirs d = joy_dirs();
    return direction_of(d.up, d.down, d.left, d.right);
}

int App::controller_direction() const {
    const int p = pad_direction();
    return p ? p : joy_direction();
}

bool App::joy_held(ae::JoyRole r) const {
    return joy && SDL_GetJoystickButton(joy, settings.joy_buttons[size_t(r)]);
}

bool App::joy_is(int button, ae::JoyRole r) const { return button == settings.joy_buttons[size_t(r)]; }

void App::initials_step(int dir) {
    if (!initials) return;
    switch (dir) {
    case 1: initials->change_letter(-1); break;
    case 2: initials->change_letter(1); break;
    case 3: initials->move(-1); break;
    case 4: initials->move(1); break;
    default: return;
    }
    beep(UiSound::Move);
}

bool App::directions_active() const {
    if (initials_active() || (selecting && !about)) return true;
    if (filming()) return false;
    if (replaying() && !in_menu) return !hotkey_held();
    return in_menu && !capture_key_for && !capture_button_for && !capture_joy_for;
}

void App::direction_step(int dir) {
    if (initials_active()) {
        initials_step(dir);
        return;
    }
    if (selecting && !about) {
        selector_move(dir == 1 ? -1 : dir == 2 ? 1 : 0, dir == 3 ? -1 : dir == 4 ? 1 : 0);
        return;
    }
    if (replaying() && !in_menu) {
        if (dir == 3 || dir == 4) seek_replay(dir == 3 ? -10.0 : 10.0);
        return;
    }
    switch (dir) {
    case 1: menu_move(-1); break;
    case 2: menu_move(1); break;
    case 3: menu_adjust(-1); break;
    case 4: menu_adjust(1); break;
    default: break;
    }
}

void App::poll_directions() {
    const int pd = pad_direction();
    const int dir = pd ? pd : joy_direction();
    const bool active = directions_active();
    const uint64_t now = SDL_GetTicksNS();
    if (dir && menu_action()) return;
    if (dir != pad_dir_prev) {
        pad_dir_prev = dir;
        pad_dir_latched = !active;
        if (dir && active) {
            last_input_pad = true;
            last_input_joy = pd == 0;
            direction_step(dir);
            pad_dir_repeat_at = now + 350'000'000ull;
        }
    } else if (!active) {
        pad_dir_latched = true;
    } else if (dir && !pad_dir_latched && !confirm && !about && now >= pad_dir_repeat_at) {
        direction_step(dir);
        // The selector's row needs a little time to glide from card to card.
        pad_dir_repeat_at = now + (replaying() ? 350'000'000ull : selecting ? 170'000'000ull : 80'000'000ull);
    }
}

void App::initials_next() {
    if (!initials) return;
    if (initials->next()) submit_initials();
    else beep(UiSound::Move);
}

void App::initials_previous() {
    if (!initials) return;
    if (initials->previous()) skip_initials();
    else beep(UiSound::Back);
}

void App::initials_key(const SDL_KeyboardEvent& k) {
    if (!initials_ready()) return;
    const SDL_Keycode key = k.key;
    const bool plain = !(k.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI));
    if (key >= SDLK_A && key <= SDLK_Z && plain) {
        if (k.repeat) return;
        initials->type(char('A' + (key - SDLK_A)));
        beep(UiSound::Move);
        return;
    }
    switch (key) {
    case SDLK_UP: initials_step(1); return;
    case SDLK_DOWN: initials_step(2); return;
    case SDLK_LEFT: initials_step(3); return;
    case SDLK_RIGHT: initials_step(4); return;
    case SDLK_BACKSPACE: initials->erase(); beep(UiSound::Back); return;
    case SDLK_RETURN: case SDLK_KP_ENTER: if (!k.repeat) submit_initials(); return;
    case SDLK_ESCAPE: if (!k.repeat) skip_initials(); return;
    default: break;
    }
    // The game's own keys work too, for an arcade stick wired as a keyboard.
    if (k.repeat) return;
    if (k.scancode == settings.keys[size_t(ae::Action::Fire)]) initials_next();
    else if (k.scancode == settings.keys[size_t(ae::Action::Left)]) initials_step(3);
    else if (k.scancode == settings.keys[size_t(ae::Action::Right)]) initials_step(4);
}

void App::initials_button(SDL_GamepadButton b) {
    if (!initials_ready()) return;
    switch (b) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        return; // poll_initials_pad(), with repeat
    case SDL_GAMEPAD_BUTTON_START: submit_initials(); return;
    default: break;
    }
    if (b == confirm_button()) { initials_next(); return; }
    if (b == cancel_button()) { initials_previous(); return; }
    if (b == settings.buttons[size_t(ae::Action::Fire)]) initials_next();
}

void App::initials_joy_button(int b) {
    if (!initials_ready()) return;
    if (joy_is(b, ae::JoyRole::Fire)) initials_next();
    else if (joy_is(b, ae::JoyRole::Back)) initials_previous();
    else if (joy_is(b, ae::JoyRole::Menu)) submit_initials();
}

bool App::save_state_to(const fs::path& p) {
    if (!game_started) return false;
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    if (!write_file(p, ae::wrap_saved_game(board->save_state(), rewind_used, rules_changed, tracker.save()))) return false;
    // Its recording so far goes along; without one, an older file must not stay.
    if (!recorder.active() || !write_file(recording_path(p), recorder.finish(*board).serialize())) fs::remove(recording_path(p), ec);
    return true;
}

void App::autosave() {
    check_nvram(); // a best score just entered
    save_record();
    if (!game_in_progress()) return;
    if (!save_state_to(autosave_path())) {
        SDL_Log("save: cannot write %s", path_str(autosave_path()).c_str());
        notify(T("Impossible d'enregistrer la partie à reprendre", "Cannot save the game to resume"));
    }
}

bool App::load_state_from(const fs::path& p, bool in_play) {
    if (!rom_loaded) return false;
    auto file = read_file(p);
    ae::SavedGame saved;
    if (!file || !ae::unwrap_saved_game(*file, saved)) return false;
    if (!board->load_state(saved.board)) return false;
    seen_board = board;
    // The recording goes on where the saved one stopped; else a new one begins here.
    std::optional<ae::Replay> recording = ae::load_replay(recording_path(p));
    if (!recording || !recorder.resume(std::move(*recording), *board)) recorder.clear();
    rewind_used = saved.rewind_used || (in_play && rewind_used);
    rules_changed = saved.rules_changed || (in_play && rules_changed);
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
    web_alarm.reset();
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
    audio.synth.reset();
    last_port3 = machine.sound_port3();
    pac_watch.reset();
    gal_watch.reset();
    galaga_watch.reset();
    ast_watch.reset();
    lander_watch.reset();
    tracker.load(saved.progress);
    tracker.resync(*board);
    game_started = true;
    if (board->high_score() < best_score()) board->set_high_score(best_score());
    // Kept with an older record: the scores may have been cleared since.
    if (scramble() || frogger() || defender()) board->set_high_score(std::max({best_score(), board->score(0), board->score(1)}));
    game_over.reset(*board);
    return true;
}

bool App::game_running() const { return game_started && board->game_running(); }

bool App::second_player_turn() const { return board->current_player() == 1; }

int App::current_score() const { return board->score(board->current_player()); }

int App::current_lives() const { return board->lives(); }

int App::player_count() const { return board->players(); }

std::string App::score_text(int v) const {
    return ae::format_score(v, info().max_score <= 9999 ? 4 : 2);
}

} // namespace ae::app
