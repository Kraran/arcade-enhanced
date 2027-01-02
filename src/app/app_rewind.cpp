#include "app.h"

// Rewind, fast forward, hotkeys, frame emulation, per-board sound/game
// events, and shutdown.

namespace ae::app {

bool App::select_is_hotkey() const {
    for (int i = 0; i < ae::kActionCount; ++i)
        if (ae::Action(i) != ae::Action::Coin && settings.buttons[size_t(i)] == SDL_GAMEPAD_BUTTON_BACK) return false;
    return true;
}

bool App::is_hotkey_button(SDL_GamepadButton b) const {
    return b == SDL_GAMEPAD_BUTTON_GUIDE || (b == SDL_GAMEPAD_BUTTON_BACK && select_is_hotkey());
}

bool App::hotkey_held() const {
    return pad && (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_GUIDE) ||
                   (select_is_hotkey() && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK)));
}

void App::hotkey_button(SDL_GamepadButton b) {
    switch (b) {
    case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_EAST:
        open_menu();
        beep(UiSound::Select);
        break;
    case SDL_GAMEPAD_BUTTON_WEST: save_state_now(); break;
    case SDL_GAMEPAD_BUTTON_NORTH: load_state_now(); break;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: change_slot(1); break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: change_slot(-1); break;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: if (game_started) toggle_pause(); break;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: capture_pending = true; break;
    default: break;
    }
}

bool App::time_control_allowed() const {
    return game_running() && !launcher.busy() && !in_menu && !selecting && !paused && !initials_active() && !confirm;
}

void App::update_time_mode() {
    rewind.set_capacity(size_t(settings.rewind_seconds) * 60);
    bool back = false, fast = false;
    const bool* k = SDL_GetKeyboardState(nullptr);
    // Backspace rewinds, L (RetroBat) or Tab fast forwards, while held.
    back = k[SDL_SCANCODE_BACKSPACE] && !key_bound(SDL_SCANCODE_BACKSPACE);
    fast = (k[SDL_SCANCODE_L] && !key_bound(SDL_SCANCODE_L)) || (k[SDL_SCANCODE_TAB] && !key_bound(SDL_SCANCODE_TAB));
    if (hotkey_held()) {
        const bool l = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) ||
                       SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) < -16000;
        const bool r = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ||
                       SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) > 16000;
        if (l || r) guide_combo = true;
        back = back || l;
        fast = fast || r;
    }
    TimeMode want = TimeMode::Normal;
    if (time_control_allowed()) {
        if (back && settings.rewind_seconds > 0) want = TimeMode::Rewind;
        else if (fast && !back) want = TimeMode::Fast;
    }
    if (replaying()) want = fast && !in_menu && !paused && !confirm ? TimeMode::Fast : TimeMode::Normal;
    if (want == time_mode) return;
    if (want == TimeMode::Rewind) {
        // The sounds of the moment rewound from stop at once.
        audio.cut();
        audio.synth.reset();
        rewind_at_start = false;
        if (rewind.depth() == 0) notify(T("Rien à rembobiner", "Nothing to rewind"));
    }
    if (time_mode == TimeMode::Rewind) {
        // Back to play from the frame shown: what followed is forgotten.
        audio.cut();
        audio.synth.reset();
        last_port3 = machine.sound_port3();
        pac_watch.reset();
        gal_watch.reset();
        galaga_watch.reset();
        ast_watch.reset();
        lander_watch.reset();
        tracker.resync(*board);
        game_over.reset(*board);
        motion.reset();
        pac_motion.reset();
        gal_motion.reset();
        galaxian_fx.reset();
        galaga_motion.reset();
        dk_motion.reset();
        dk_fx.reset();
        dk_bezel.reset();
        ll_panel.reset();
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
    }
    if (!test_lines.empty())
        SDL_Log("TIME mode=%d f=%llu depth=%zu kb=%zu", int(want), (unsigned long long)board->frame_count(),
                rewind.depth(), rewind.bytes() / 1024);
    time_mode = want;
}

void App::rewind_frame() {
    seen_board = board;
    const std::vector<uint8_t>* st = rewind.step_back();
    if (!st) {
        rewind_at_start = true;
        return;
    }
    if (!board->load_state(*st)) {
        rewind.clear();
        recorder.clear();
        return;
    }
    recorder.rewound_to(*board); // the replay shows the game as if it had never happened
    if (!rewind_used) {
        rewind_used = true;
        notify(T("Retour arrière : cette partie ne comptera pas dans les records",
                 "Rewind: this game will not count for the best scores"));
    }
    if (pacman()) {
        // Going backwards, the gliding has no sense: every frame is shown as it was.
        pm_bezel.reset();
        pac_motion.reset();
        pac_motion.update(static_cast<const ae::PacMan&>(*board));
    }
    if (gal_board()) gal_motion.reset();
    if (galaxian()) {
        galaxian_fx.reset();
        gx_bezel.reset();
    }
    if (mooncrst()) {
        mc_fx.reset();
        mc_bezel.reset();
    }
    if (astdelux()) ad_bezel.reset();
    if (galaga()) {
        galaga_motion.reset();
        ga_bezel.reset();
    }
    if (dkong()) {
        dk_motion.reset();
        dk_fx.reset();
        dk_bezel.reset();
    }
    if (llander()) { // the instruments go back too
        ll_panel.reset();
        ll_panel.update(static_cast<const ae::LunarLander&>(*board));
    }
    if (gorf()) {
        gorf_motion.reset();
        gorf_fx.reset();
        gorf_panel.reset();
    }
    if (spiders()) {
        spiders_motion.reset();
        spiders_fx.reset();
        web_alarm.reset();
    }
    if (shollow()) {
        sh_motion.reset();
        sh_fx.reset();
    }
    if (scramble()) {
        sc_motion.reset();
        sc_fx.reset();
        sc_bezel.reset();
    }
    if (frogger()) {
        fg_motion.reset();
        fg_fx.reset();
    }
    if (defender()) {
        df_motion.reset();
        df_fx.reset();
        df_alarm.reset();
        df_warp.reset();
        if (df_scene) df_scene->reset();
    }
    // Berzerk's effects (sparks, flashes, room changes) kept from the
    // frames rewound past would be drawn over the frame shown.
    if (berzerk()) {
        bz_fx.reset();
        bz_bezel.reset();
    }
    if (phoenix()) {
        ph_fx.reset();
        ph_bezel.reset();
    }
    if (invaders()) {
        take_mono();
        // Going backwards, the gliding has no sense: every frame is shown as it was.
        motion.reset();
        motion.update(machine, mono.data());
        last_port3 = machine.sound_port3();
    }
    if (!interpolating()) upload_frame();
    ++stat_frames;
}

void App::emulate_frame() {
    if (time_mode == TimeMode::Rewind) {
        rewind_frame();
        return;
    }
    const int n = time_mode == TimeMode::Fast ? std::clamp(settings.fast_forward, 2, 8) : 1;
    for (int i = 0; i < n; ++i)
        if (!play_frame(i == n - 1)) break;
}

void App::run_board(const ae::ReplayRules& rules) { run_board(*board, rules); }

void App::run_board(ae::Board& b, const ae::ReplayRules& rules) {
    // The game clears its high score while booting: restore ours just
    // after (Space Invaders: at its second frame; other games keep it
    // up to date at every frame, the game only ever raising it).
    const bool restore_hs = invaders() ? b.frame_count() == 2 : !b.booting();
    if (restore_hs && rules.best > b.high_score() && rules.scored) b.set_high_score(rules.best);
    b.set_score_list(rules.scores); // games that show a whole table (Asteroids Deluxe)
    const uint64_t t_emu = SDL_GetTicksNS();
    b.run_frame();
    perf.emulate += SDL_GetTicksNS() - t_emu;
    if (!rules.scored && b.high_score() > rules.best) b.set_high_score(rules.best);
}

// The picture comes from a board run a little further than the one that plays
// (core/look_ahead.h). Not in a replay or its video: nobody waits for them.
void App::show_ahead(const ae::ReplayRules& rules) {
    const bool wanted = settings.low_lag && ahead_board && !replaying() && !filming();
    seen_board = wanted && ae::look_ahead(*board, *ahead_board, ae::frames_ahead(info().id),
                                    [&](ae::Board& b) { run_board(b, rules); })
               ? ahead_board.get()
               : board;
}

bool App::play_frame(bool shown) {
    apply_settings_to_machine();
    const bool replay = replaying();
    const bool words = finishing_words(); // behind the initials: the keys are theirs
    if (replay) board->inputs = replayer.inputs();
    else if (words) board->inputs = {};
    else read_inputs();
    // What the game is given besides the inputs: a replay's own.
    const ae::ReplayRules rules = replay ? replayer.rules() : current_rules();
    if (replay) apply_replay_rules(rules);
    if (!replay) recorder.before_frame(*board, rules);
    run_board(rules);
    if (replay) {
        if (replayer.after_frame(*board)) {
            SDL_Log("replay: put back on its rails at frame %u", replayer.position());
            reset_effects();
        }
    } else if (recorder.active()) {
        recorder.after_frame(*board);
        if (game_running()) recorded_players = board->players();
    } else if (game_running()) {
        recorder.begin(*board, launcher.busy()); // not busy: taken up from a loaded state
    }
    show_ahead(rules);
    const ae::Machine* inv = invaders() ? &machine : nullptr;
    if (inv) {
        take_mono();
        motion.update(seen_machine(), mono.data());
    } else if (pacman()) {
        pac_motion.update(static_cast<const ae::PacMan&>(*seen_board));
        pm_bezel.update(static_cast<const ae::PacMan&>(*seen_board));
    } else if (gal_board()) {
        gal_motion.update(static_cast<const ae::Galaxian&>(*seen_board));
        if (galaxian()) {
            galaxian_fx.update(static_cast<const ae::Galaxian&>(*seen_board));
            gx_bezel.update(static_cast<const ae::Galaxian&>(*seen_board));
        }
        if (mooncrst()) {
            mc_fx.update(static_cast<const ae::Galaxian&>(*seen_board));
            mc_bezel.update(static_cast<const ae::Galaxian&>(*seen_board));
        }
    } else if (astdelux()) {
        ad_bezel.update(static_cast<const ae::AsteroidsDeluxe&>(*seen_board));
    } else if (galaga()) {
        galaga_motion.update(static_cast<const ae::Galaga&>(*seen_board));
        ga_bezel.update(static_cast<const ae::Galaga&>(*seen_board));
    } else if (berzerk()) {
        bz_fx.explosions = settings.invader_explosions;
        bz_fx.glow = settings.gal_fx;
        bz_fx.rooms = settings.bz_rooms;
        bz_fx.motion = settings.smooth_motion;
        bz_fx.poses = settings.invader_poses;
        bz_fx.update(static_cast<const ae::Berzerk&>(*seen_board));
        bz_bezel.update(static_cast<const ae::Berzerk&>(*seen_board), bz_fx);
    } else if (phoenix()) {
        ph_fx.explosions = settings.invader_explosions;
        ph_fx.glow = settings.gal_fx;
        ph_fx.motion = settings.smooth_motion;
        ph_fx.update(static_cast<const ae::Phoenix&>(*seen_board));
        ph_bezel.update(static_cast<const ae::Phoenix&>(*seen_board));
    } else if (dkong()) {
        dk_motion.update(static_cast<const ae::DonkeyKong&>(*seen_board));
        dk_fx.update(static_cast<const ae::DonkeyKong&>(*seen_board));
        dk_bezel.update(static_cast<const ae::DonkeyKong&>(*seen_board));
    } else if (llander()) {
        ll_panel.update(static_cast<const ae::LunarLander&>(*seen_board));
    } else if (gorf()) {
        const auto& g = static_cast<const ae::Gorf&>(*seen_board);
        gorf_motion.update(g);
        gorf_fx.explosions = settings.invader_explosions;
        gorf_fx.update(g, gorf_motion);
        gorf_panel.update(g, gorf_motion);
    } else if (spiders()) {
        const auto& s = static_cast<const ae::Spiders&>(*seen_board);
        spiders_motion.update(s);
        spiders_fx.explosions = settings.invader_explosions;
        spiders_fx.update(s, spiders_motion);
        web_alarm.update(s);
    } else if (shollow()) {
        const auto& s = static_cast<const ae::SatansHollow&>(*seen_board);
        sh_motion.update(s);
        sh_fx.explosions = settings.invader_explosions;
        sh_fx.update(s, sh_motion);
    } else if (scramble()) {
        const auto& s = static_cast<const ae::Scramble&>(*seen_board);
        sc_motion.update(s);
        sc_fx.explosions = settings.invader_explosions;
        sc_fx.update(s, sc_motion);
        sc_sky.update(s);
        sc_bezel.update(s);
    } else if (frogger()) {
        const auto& s = static_cast<const ae::Frogger&>(*seen_board);
        fg_motion.update(s);
        fg_fx.explosions = settings.invader_explosions;
        fg_fx.update(s, fg_motion);
    } else if (defender()) {
        const auto& s = static_cast<const ae::Defender&>(*seen_board);
        df_motion.bare = defender_scene();
        df_motion.update(s);
        df_fx.explosions = settings.invader_explosions;
        df_warp.on = df_fx.waves = settings.gal_fx;
        df_warp.update(s);
        df_fx.update(s, df_motion);
        df_alarm.update(s);
        if (df_scene) {
            if (!replay) df_scene->follow(-1);
            df_scene->update(s, df_motion);
        }
    }
    audio.raining = frogger() && settings.gal_stars ? fg_fx.rain().rain() : 0.0f; // it is heard when it is seen
    if (game_running() && !launcher.busy() && !replay) rewind.push(board->save_state());
    if (filming()) {
        film->samples_due += kAudioRate / info().refresh_hz;
        const int n = int(film->samples_due);
        film->samples_due -= n;
        audio.synth.volume = 1.0f;
        audio.synth.muted = false;
        audio.render(*board, inv, n);
        film->sound = audio.buf;
    } else if (shown) audio.push(*board, inv, pacer.emu_rate);
    else audio.skip(*board, inv, pacer.emu_rate);
    if (words) follow_last_words();
    if (inv) on_sound_events();
    else on_pacman_events();
    if (replay) {
        if (replayer.position() >= replay_end() && !filming()) {
            leave_replay();
            return false;
        }
        if (shown && !interpolating()) upload_frame();
        if (shown) ++stat_frames;
        return true;
    }
    if (board->frame_count() % 30 == 0) check_nvram();
    track_play();
    if (game_over.update(*board)) {
        time_mode = TimeMode::Normal;
        on_game_over();
        if (!interpolating()) upload_frame();
        ++stat_frames;
        return false;
    }
    if (!shown) return true;
    // Between two frames (a display faster than the game), the picture is
    // composed at every refresh instead.
    if (!interpolating()) upload_frame();
    ++stat_frames;
    return true;
}

void App::take_mono() {
    const ae::Machine& seen = seen_machine();
    seen.render_mono(mono);
    ae::Launcher::hide_credit_counter(mono.data());
    ae::Launcher::hide_insert_coin(seen, mono.data());
    ae::translate_invaders(seen, mono.data(), seen.text_language());
}

void App::on_sound_events() {
    for (const auto& e : machine.sound_events()) {
        if (e.port != 3) continue;
        uint8_t rise = uint8_t(e.value & ~last_port3);
        if (game_running()) {
            if (rise & 0x02) rumble(Rumble::Shot);
            if (rise & 0x04) {
                const bool last = last_cannon();
                if (!test_lines.empty())
                    SDL_Log("DEATH f=%llu p1=%u p2=%u turn=%02x players=%d last=%d",
                            (unsigned long long)machine.frame_count(), machine.peek(0x21FF), machine.peek(0x22FF),
                            machine.peek(0x2067), player_count(), int(last));
                rumble(last ? Rumble::GameOver : Rumble::Death);
                flash_light(last ? 1.6 : 0.8);
            }
        }
        if (rise & 0x10) flash = 1.0f; // extra life: the background flashes
        last_port3 = e.value;
    }
}

void App::on_galaxian_events() {
    const auto ev = gal_watch.update(static_cast<const ae::Galaxian&>(*board));
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("GALAXIAN f=%llu shot=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), int(ev.death), int(ev.last_life), int(ev.extra_life));
    if (ev.shot) rumble(Rumble::Shot);
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_galaga_events() {
    const auto ev = galaga_watch.update(static_cast<const ae::Galaga&>(*board));
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("GALAGA f=%llu shot=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), int(ev.death), int(ev.last_life), int(ev.extra_life));
    if (ev.shot) rumble(Rumble::Shot);
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_berzerk_events() {
    const auto& ev = static_cast<const ae::Berzerk&>(*board).events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("BERZERK f=%llu shot=%d robot_shot=%d robot_hit=%d death=%d last=%d bonus=%d",
                (unsigned long long)board->frame_count(), int(ev.shot), int(ev.robot_shot), int(ev.robot_hit),
                int(ev.death), int(ev.last_life), int(ev.extra_life));
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.shot || ev.robot_hit) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_phoenix_events() {
    const auto& px = static_cast<const ae::Phoenix&>(*board);
    // The force field: a soft hum, renewed while it is up.
    const double now = seconds();
    if (px.shield_on() && now >= rumble_busy_until && now >= shield_rumble_next) {
        rumble(Rumble::Shield);
        shield_rumble_next = now + 0.1;
    }
    const auto& ev = px.events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("PHOENIX f=%llu shot=%d bird=%d death=%d last=%d bonus=%d mothership=%d",
                (unsigned long long)board->frame_count(), int(ev.shot), int(ev.bird_hit), int(ev.death),
                int(ev.last_life), int(ev.extra_life), int(ev.mothership));
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.mothership) {
        rumble(Rumble::Death);
        flash_light(1.2);
    } else if (ev.shot || ev.bird_hit) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_dkong_events() {
    const auto& dk = static_cast<const ae::DonkeyKong&>(*board);
    const auto& ev = dk.events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("DKONG f=%llu death=%d last=%d smash=%d kong=%d jump=%d hurry=%d won=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.death), int(ev.last_life), int(ev.smash), int(ev.kong_falls), int(ev.kong_lands), int(ev.hurry), int(ev.stage_won), int(ev.extra_life));
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.kong_falls) {
        rumble(Rumble::Death);
        flash_light(0.8);
    } else if (ev.smash) {
        rumble(Rumble::Shot);
    } else if (ev.kong_lands) {
        rumble(Rumble::Stomp);
    } else if (ev.stage_won) {
        rumble(Rumble::Landing);
    } else if (ev.hurry && settings.dk_time_alert) {
        rumble(Rumble::Hurry, float(dk.time_alarm() - 1) / 2.0f);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_gorf_events() {
    const auto& ev = static_cast<const ae::Gorf&>(*board).events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("GORF f=%llu shot=%d hit=%d death=%d last=%d blown=%d won=%d flagship=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), int(ev.hit), int(ev.death), int(ev.last_life), int(ev.blown), int(ev.mission_won), int(ev.flagship), int(ev.extra_life));
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.blown) {
        rumble(Rumble::GameOver); // the flagship: the longest shake
        flash_light(1.6);
    } else if (ev.mission_won) {
        rumble(Rumble::Landing);
    } else if (ev.shot || ev.hit) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_spiders_events() {
    const auto& ev = static_cast<const ae::Spiders&>(*board).events();
    // The web nearly closed: a pulse with each flash of the bezel's red panels
    // (with any bezel, or none), harder at each step.
    const double now = seconds();
    if (settings.sp_web_alert && web_alarm.beat() && !ev.blown && !ev.wave && now >= web_pulse_after) {
        rumble(Rumble::Hurry, web_alarm.strength());
        web_pulse_until = rumble_busy_until;
    }
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("SPIDERS f=%llu shot=%d hit=%d blown=%d last=%d death=%d wave=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), int(ev.hit), int(ev.blown), int(ev.last_life), int(ev.death), int(ev.wave), int(ev.extra_life));
    if (ev.blown) { // as the ship starts to blow up: the game counts it long after
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        web_pulse_after = rumble_busy_until;
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.wave) {
        rumble(Rumble::Landing);
        web_pulse_after = rumble_busy_until;
    } else if ((ev.shot || ev.hit) && now >= web_pulse_until) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_shollow_events() {
    const auto& sh = static_cast<const ae::SatansHollow&>(*board);
    // The shield: a soft hum while it is up (after a stronger shake).
    const double now = seconds();
    if (sh.shield_on() && now >= rumble_busy_until && now >= shield_rumble_next) {
        rumble(Rumble::Shield);
        shield_rumble_next = now + 0.1;
    }
    const auto& ev = sh.events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("SHOLLOW f=%llu shot=%d demons=%d satans=%d death=%d last=%d crossed=%d castle=%d flag=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), ev.demons, ev.satans, int(ev.death), int(ev.last_life), int(ev.crossed), int(ev.castle), int(ev.flag), int(ev.extra_life));
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.satans) {
        rumble(Rumble::Death); // the only one in his battle
        flash_light(0.8);
    } else if (ev.crossed || ev.castle || ev.flag) {
        rumble(Rumble::Landing);
    } else if (ev.shot || ev.demons) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_scramble_events() {
    const auto& ev = static_cast<const ae::Scramble&>(*board).events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("SCRAMBLE f=%llu shot=%d hits=%d tanks=%d death=%d last=%d sector=%d base=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), ev.hits, ev.tanks, int(ev.death), int(ev.last_life), int(ev.sector), int(ev.base), int(ev.extra_life));
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.base) {
        rumble(Rumble::Death); // the only one of the mission
        flash_light(0.8);
    } else if (ev.sector || ev.tanks) {
        rumble(Rumble::Landing);
    } else if (ev.shot || ev.hits) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_frogger_events() {
    const auto& ev = static_cast<const ae::Frogger&>(*board).events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("FROGGER f=%llu homes=%d flies=%d ladies=%d level=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(), ev.homes, ev.flies,
                ev.ladies, int(ev.level), int(ev.death), int(ev.last_life), int(ev.extra_life));
    tell_bezel_frog(ev);
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.homes || ev.level) {
        rumble(Rumble::Landing);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_defender_events() {
    const auto& ev = static_cast<const ae::Defender&>(*board).events();
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("DEFENDER f=%llu shot=%d bomb=%d kills=%d pods=%d rescued=%d wave=%d death=%d burst=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), int(ev.bomb), ev.kills, ev.pods, ev.rescued, int(ev.wave), int(ev.death), int(ev.burst), int(ev.last_life), int(ev.extra_life));
    if (ev.burst) { // the ship flashes for a moment before
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    } else if (ev.bomb) {
        rumble(Rumble::Landing);
        flash_light(0.25);
    } else if (ev.wave || ev.rescued) {
        rumble(Rumble::Landing);
    } else if (ev.shot || ev.kills) {
        rumble(Rumble::Shot);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_asteroids_events() {
    const auto& ast = static_cast<const ae::AsteroidsDeluxe&>(*board);
    // The shield: a soft hum, renewed while it is up (after a stronger shake).
    const double now = seconds();
    if (ast.shield_on() && now >= rumble_busy_until && now >= shield_rumble_next) {
        rumble(Rumble::Shield);
        shield_rumble_next = now + 0.1;
    }
    const auto ev = ast_watch.update(ast);
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("ASTEROIDS f=%llu shot=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.shot), int(ev.death), int(ev.last_life), int(ev.extra_life));
    if (ev.shot) rumble(Rumble::Shot);
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::on_lander_events() {
    const auto& ll = static_cast<const ae::LunarLander&>(*board);
    // The thrust: a hum as strong as the engine's sound (8 steps),
    // renewed while it burns (after a stronger shake).
    const double now = seconds();
    const int thrust = (ll.peek(ae::LunarLander::kPhase) & 0x40) ? ll.sound().latch() & 7 : 0;
    if (thrust > 1 && now >= rumble_busy_until && now >= shield_rumble_next) {
        rumble(Rumble::Thrust, float(thrust - 1) / 6.0f);
        shield_rumble_next = now + 0.1;
    }
    // Low fuel: a tick with each of the game's alarm beeps.
    const bool beep = (ll.sound().latch() & 0x10) != 0;
    if (settings.ll_fuel_alert && ll.fuel_low() && beep && !fuel_beep) {
        rumble(Rumble::FuelLow);
        if (!test_lines.empty()) SDL_Log("LANDER f=%llu fuel_low=%d", (unsigned long long)board->frame_count(), ll.fuel());
    }
    fuel_beep = beep;
    tell_fuel_bonus();
    const auto ev = lander_watch.update(ll);
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("LANDER f=%llu crash=%d landed=%d", (unsigned long long)board->frame_count(), int(ev.crash),
                int(ev.landed));
    if (ev.crash) {
        rumble(Rumble::Death);
        flash_light(0.8);
    }
    if (ev.landed) rumble(Rumble::Landing);
}

void App::tell_fuel_bonus() {
    const auto& ll = static_cast<const ae::LunarLander&>(*board);
    if (ll.last_bonus_frame() == 0 || ll.last_bonus_frame() == bonus_told) return;
    bonus_told = ll.last_bonus_frame();
    if (ll.last_bonus() <= 0) return;
    notify(std::string(T("Bonus de carburant : +", "Fuel bonus: +")) + std::to_string(ll.last_bonus()));
    if (!test_lines.empty())
        SDL_Log("LANDER f=%llu fuel_bonus=%d fuel=%d", (unsigned long long)board->frame_count(), ll.last_bonus(), ll.fuel());
}

void App::on_pacman_events() {
    if (llander()) {
        on_lander_events();
        return;
    }
    if (gal_board()) {
        on_galaxian_events();
        return;
    }
    if (galaga()) {
        on_galaga_events();
        return;
    }
    if (astdelux()) {
        on_asteroids_events();
        return;
    }
    if (berzerk()) {
        on_berzerk_events();
        return;
    }
    if (phoenix()) {
        on_phoenix_events();
        return;
    }
    if (dkong()) {
        on_dkong_events();
        return;
    }
    if (gorf()) {
        on_gorf_events();
        return;
    }
    if (spiders()) {
        on_spiders_events();
        return;
    }
    if (shollow()) {
        on_shollow_events();
        return;
    }
    if (scramble()) {
        on_scramble_events();
        return;
    }
    if (frogger()) {
        on_frogger_events();
        return;
    }
    if (defender()) {
        on_defender_events();
        return;
    }
    if (std::string_view(info().id) != "pacman") return;
    const auto ev = pac_watch.update(static_cast<const ae::PacMan&>(*board));
    if (!ev.any()) return;
    if (!test_lines.empty())
        SDL_Log("PACMAN f=%llu death=%d last=%d eaten=%d bonus=%d", (unsigned long long)board->frame_count(),
                int(ev.death), int(ev.last_life), int(ev.ghost_eaten), int(ev.extra_life));
    if (ev.ghost_eaten) rumble(Rumble::Shot);
    if (ev.death) {
        rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
        flash_light(ev.last_life ? 1.6 : 0.8);
    }
    if (ev.extra_life) flash = 1.0f;
}

void App::shutdown() {
    end_film(false);
    // Only a game being played: an abandoned game stays the one to resume.
    autosave();
    save_record();
    save_settings();
    release_phoenix_sky();
    release_shollow_scene();
    release_defender_scene();
    if (sky_texture) {
        SDL_DestroyTexture(sky_texture);
        sky_texture = nullptr;
    }
    if (spill_texture) {
        SDL_DestroyTexture(spill_texture);
        spill_texture = nullptr;
    }
}

} // namespace ae::app
