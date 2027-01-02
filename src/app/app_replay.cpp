#include "app.h"

#include "../core/score_format.h"

// Replays: every game recorded as it is played, kept at its end, and played
// again from the menu (core/replay.h).

namespace ae::app {

namespace {
constexpr double kTailSecs = 3.0;  // shown after the last frame recorded: "GAME OVER"
constexpr double kBarSecs = 3.0;   // the bar over the game, once called for
constexpr size_t kBestReplays = 5;

std::string local_time() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char buf[24];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    return buf;
}
} // namespace

fs::path App::recording_path(const fs::path& state) {
    fs::path p = state;
    return p.replace_extension(".aereplay");
}

ae::ReplayRules App::current_rules() const {
    ae::ReplayRules r = cabinet_rules;
    r.language = settings.shown_game_language();
    r.best = best_score();
    r.scored = !rewind_used && !rules_changed;
    r.dk_level22 = settings.dk_level22;
    r.gorf_quick = settings.gorf_quick;
    r.gorf_clock = true;
    r.gorf_texts = r.spiders_texts = r.ast_texts = true;
    r.spiders_skip = int(ae::Spiders::Skip::All);
    r.quick = r.spiders_quick = r.defender_quick = settings.quick;
    if (defender() && df_scene && df_scene->chosen()) r.defender_world = int(df_scene->world());
    r.scores = scoreboard.entries();
    if (initials && (scramble() || frogger() || defender())) {
        // Their ranking comes while the initials are asked: the new score is
        // in it already, with the initials as they are typed, and leaves it
        // if it is not kept.
        const auto add = [&](const std::string& name, int score) {
            const auto after = std::find_if(r.scores.begin(), r.scores.end(), [&](const ae::ScoreEntry& e) { return e.score < score; });
            r.scores.insert(after, {name, score});
        };
        add(initials->text(), entry.score);
        for (const PendingEntry& e : pending_entries) add("---", e.score);
    }
    return r;
}

void App::apply_replay_rules(const ae::ReplayRules& r) {
    if (board->text_language() != r.language) board->set_text_language(r.language);
    machine.dips.lives = r.lives;
    machine.dips.bonus_at_1000 = r.bonus_at_1000;
    ae::PacManDips d;
    d.lives = r.pac_lives;
    d.bonus = r.pac_bonus;
    d.hard = r.pac_hard;
    d.alt_names = r.pac_alt_names;
    board->set_pacman_dips(d);
    ae::GalaxianDips gd;
    gd.lives = r.gal_lives;
    gd.bonus = r.gal_bonus;
    board->set_galaxian_dips(gd);
    if (llander()) static_cast<ae::LunarLander&>(*board).fuel_bonus = r.ll_fuel_bonus;
    if (astdelux()) static_cast<ae::AsteroidsDeluxe&>(*board).set_corrected(r.ast_texts);
    if (gorf()) {
        auto& g = static_cast<ae::Gorf&>(*board);
        g.quick = r.gorf_quick;
        g.cabinet_clock = r.gorf_clock;
        g.set_translated(r.gorf_texts);
    }
    if (spiders()) {
        auto& s = static_cast<ae::Spiders&>(*board);
        s.set_translated(r.spiders_texts);
        s.set_skipping(ae::Spiders::Skip(r.spiders_skip));
    }
    set_quick(spiders() ? r.spiders_quick : defender() ? r.defender_quick : r.quick);
    if (defender() && df_scene) df_scene->follow(r.defender_world);
    if (dkong()) {
        auto& dk = static_cast<ae::DonkeyKong&>(*board);
        dk.set_rules(r.dk_lives, r.dk_bonus);
        dk.repair_level_22(r.dk_level22);
    }
}

void App::keep_replay() {
    if (!recorder.active()) return;
    ae::Replay r = recorder.finish(*board);
    recorder.clear();
    r.date = local_time();
    r.players = recorded_players;
    for (int p = 0; p < 2; ++p) r.score[p] = p < r.players ? game_over.score(p) : 0;
    r.rewound = rewind_used;
    r.rules_changed = rules_changed;
    const fs::path p = ae::store_replay(replays_dir(), r, kBestReplays);
    if (p.empty()) notify(T("Impossible d'enregistrer le replay", "Cannot save the replay"));
    if (!test_lines.empty())
        SDL_Log("REPLAY kept %s frames=%u score=%d", path_str(p.filename()).c_str(), r.frames(), r.best_score());
}

void App::reset_effects() {
    seen_board = board;
    motion.reset();
    pac_motion.reset();
    gal_motion.reset();
    galaxian_fx.reset();
    mc_fx.reset();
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
    last_port3 = machine.sound_port3();
    pac_watch.reset();
    gal_watch.reset();
    galaga_watch.reset();
    ast_watch.reset();
    lander_watch.reset();
    // The picture as it is now, with nothing to glide from.
    if (invaders()) {
        take_mono();
        motion.update(machine, mono.data());
    } else if (pacman()) {
        pac_motion.update(static_cast<const ae::PacMan&>(*board));
    }
}

// ---------------------------------------------------------------- the menu

std::string App::time_text(double secs) const {
    const int s = std::max(0, int(secs));
    char buf[32];
    if (s >= 3600) SDL_snprintf(buf, sizeof buf, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else SDL_snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}

std::string App::replay_name(const ae::Replay::Summary& s) const {
    std::string t = day_text(s.date.substr(0, 10));
    if (s.date.size() > 11) t += " " + s.date.substr(11);
    t += " · " + time_text(replay_seconds(s.frames));
    if (s.players == 2)
        t += std::string(" · ") + T("2 joueurs", "2 players") + " (" + ae::format_score(s.score[0]) + " / " +
             ae::format_score(s.score[1]) + ")";
    return t;
}

void App::refresh_replays() {
    replays = ae::list_replays(replays_dir(), info().id);
    auto& p = pages[size_t(Page::Replays)];
    p.items.clear();
    auto line = [this](std::string label, int i) {
        MenuItem m;
        m.label = fixed(std::move(label));
        m.value = [this, i] {
            return i < int(replays.size()) ? time_text(replay_seconds(replays[size_t(i)].info.frames)) : std::string();
        };
        m.activate = [this, i] {
            replay_chosen = i;
            push_page(Page::Replay);
        };
        m.enabled = [this] { return rom_loaded; };
        m.submenu = true;
        return m;
    };
    const int last = ae::latest_replay(replays);
    if (last >= 0) {
        p.items.push_back(group_header(T("Dernière partie", "Last game")));
        p.items.push_back(line(ae::format_score(replays[size_t(last)].info.best_score()), last));
    }
    int rank = 0;
    for (size_t i = 0; i < replays.size(); ++i) {
        // Rewound, with other rules, or nothing scored: only as the last game.
        if (!replays[i].info.counts() || replays[i].info.best_score() <= 0) continue;
        if (++rank == 1) p.items.push_back(group_header(T("Meilleures parties", "Best games")));
        p.items.push_back(line(std::to_string(rank) + " · " + ae::format_score(replays[i].info.best_score()), int(i)));
    }
    MenuItem folder;
    folder.label = fixed(T("Ouvrir le dossier des vidéos", "Open the videos folder"));
    folder.activate = [this] { open_videos_folder(); };
    folder.enabled = [this] {
        std::error_code ec;
        return fs::is_directory(videos_dir, ec);
    };
    p.items.push_back(folder);
    MenuItem out;
    out.label = fixed(T("Retour", "Back"));
    out.activate = [this] { back(); };
    p.items.push_back(out);
    p.cursor = first_enabled(p, 0, 1);
}

void App::build_replay_pages() {
    auto& p = pages[size_t(Page::Replays)];
    p.title = T("Replays", "Replays");
    p.note = [this] {
        return std::string(info().title) + ". " +
               (replays.empty() ? T("Joue une partie jusqu'au bout : elle sera ici, prête à être revue.",
                                    "Play a game to its end: it will be here, ready to watch.")
                                : T("La dernière partie et les cinq meilleures sont gardées.",
                                    "The last game and the five best ones are kept."));
    };
    refresh_replays();

    auto& r = pages[size_t(Page::Replay)];
    r.title = T("Replay", "Replay");
    auto chosen = [this]() -> const ae::ReplayFile* {
        return replay_chosen >= 0 && replay_chosen < int(replays.size()) ? &replays[size_t(replay_chosen)] : nullptr;
    };
    r.note = [this, chosen] {
        const ae::ReplayFile* f = chosen();
        if (!f) return std::string();
        std::string s = ae::format_score(f->info.best_score()) + " points · " + replay_name(f->info);
        if (f->info.rewound) s += std::string(". ") + T("Avec retour arrière : montrée sans ce qui a été rejoué.",
                                                        "With rewind: shown without what was played again.");
        else if (f->info.rules_changed) s += std::string(". ") + T("Avec des règles modifiées.", "With changed rules.");
        if (!f->info.from_start) s += std::string(". ") + T("Commence en cours de partie, à l'état chargé.",
                                                            "Begins during the game, at the state loaded.");
        return s;
    };
    auto there = [chosen] { return chosen() != nullptr; };
    r.items = {
        {fixed(T("Revoir la partie", "Watch the game")), nullptr, [this] { start_replay(replay_chosen); }, nullptr, there, nullptr},
        {fixed(T("Enregistrer en vidéo", "Save as a video")), nullptr, [this] { start_film(replay_chosen); }, nullptr, there, nullptr},
        {fixed(T("Cadre de la vidéo", "Video frame")),
         [this] { return std::string(settings.video_game_only ? T("Jeu seul", "Game only") : T("Écran 16:9", "16:9 screen")); }, nullptr,
         [this](int) { settings.video_game_only = !settings.video_game_only; }, nullptr, nullptr},
        {fixed(T("Supprimer ce replay…", "Delete this replay…")), nullptr,
         [this, chosen] {
             if (!chosen()) return;
             ask(T("Supprimer ce replay ? Le score reste dans le tableau.", "Delete this replay? The score stays in the table."),
                 [this, chosen] {
                     std::error_code ec;
                     if (const ae::ReplayFile* f = chosen()) fs::remove(f->path, ec);
                     replay_chosen = -1;
                     back();
                     refresh_replays();
                     notify(T("Replay supprimé", "Replay deleted"));
                 });
         },
         nullptr, there, nullptr},
        {fixed(T("Retour", "Back")), nullptr, [this] { back(); }, nullptr, nullptr, nullptr},
    };
}

// ---------------------------------------------------------------- playing one

uint32_t App::replay_end() const { return replayer.length() + uint32_t(kTailSecs * info().refresh_hz); }

bool App::start_replay(int i) {
    if (i < 0 || i >= int(replays.size()) || !rom_loaded || game_in_progress()) return false;
    std::optional<ae::Replay> r = ae::load_replay(replays[size_t(i)].path);
    launcher.cancel();
    if (!r || !replayer.start(std::move(*r), *board)) {
        notify(T("Ce replay vient d'une autre version : impossible de le lire", "This replay comes from another version: it cannot be played"));
        beep(UiSound::Error);
        return false;
    }
    rewind.clear();
    recorder.clear();
    apply_settings_to_machine();
    apply_replay_rules(replayer.rules());
    reset_effects();
    audio.synth.reset();
    fresh_ranks.clear();
    game_started = true;
    time_mode = TimeMode::Normal;
    beep(UiSound::Select);
    close_menu();
    replay_seen_at = SDL_GetTicksNS();
    if (!test_lines.empty()) SDL_Log("REPLAY start frames=%u", replayer.length());
    return true;
}

void App::leave_replay() {
    if (!replaying()) return;
    if (!test_lines.empty())
        SDL_Log("REPLAY end frame=%u of %u score=%d corrections=%d", replayer.position(), replayer.length(),
                std::max(board->score(0), board->players() == 2 ? board->score(1) : 0), replayer.corrections());
    time_mode = TimeMode::Normal;
    start_game(); // stops it, and brings the game's demo back
    open_menu(Page::Replays);
    push_page(Page::Replay); // the one just seen: again, or as a video
    beep(UiSound::Back);
}

void App::seek_replay(double secs) {
    const double at = double(std::min(replayer.position(), replayer.length())) + secs * info().refresh_hz;
    seek_replay_to(uint32_t(std::clamp(at, 0.0, double(replayer.length()))));
}

void App::seek_replay_to(uint32_t frame) {
    const uint64_t now = SDL_GetTicksNS();
    replay_seen_at = now;
    if (!replaying() || now - replay_jump_at < 100'000'000ull) return;
    frame = std::min(frame, replayer.length());
    // From the last key before it, unless the board is already closer.
    if ((frame < replayer.position() || frame - replayer.position() > ae::ReplayRecorder::kKeyFrames) &&
        !replayer.jump(frame, *board))
        return;
    while (replayer.position() < frame) {
        const ae::ReplayRules& rules = replayer.rules();
        apply_replay_rules(rules);
        board->inputs = replayer.inputs();
        run_board(rules);
        replayer.after_frame(*board);
    }
    reset_effects();
    audio.cut();
    audio.synth.reset();
    upload_frame();
    replay_seen_at = replay_jump_at = SDL_GetTicksNS();
    if (!test_lines.empty()) SDL_Log("REPLAY at %u", replayer.position());
}

void App::replay_key(const SDL_KeyboardEvent& k) {
    switch (k.key) {
    case SDLK_LEFT: seek_replay(-10.0); return;
    case SDLK_RIGHT: seek_replay(10.0); return;
    case SDLK_PAGEUP: seek_replay(-60.0); return;
    case SDLK_PAGEDOWN: seek_replay(60.0); return;
    default: break;
    }
    if (k.repeat && k.key != SDLK_K) return;
    if (k.scancode == SDL_SCANCODE_W) { // back, as in the menus
        leave_replay();
        return;
    }
    switch (k.key) {
    case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_F1: leave_replay(); break;
    case SDLK_HOME: seek_replay_to(0); break;
    case SDLK_SPACE: case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_P: toggle_pause(); break;
    case SDLK_K: frame_advance(); break;
    // The shortcuts of the picture and the sound, as in a game.
    case SDLK_F3: case SDLK_F: case SDLK_M: case SDLK_N: case SDLK_O:
    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: case SDLK_MINUS: case SDLK_KP_MINUS: game_key(k); break;
    default: break;
    }
}

void App::replay_button(SDL_GamepadButton b) {
    if (b == confirm_button() || b == SDL_GAMEPAD_BUTTON_START) toggle_pause();
    else if (b == cancel_button()) leave_replay();
    else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) seek_replay(-60.0);
    else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) seek_replay(60.0);
}

void App::replay_joy_button(int b) {
    if (joy_is(b, ae::JoyRole::Fire) || joy_is(b, ae::JoyRole::Menu)) toggle_pause();
    else if (joy_is(b, ae::JoyRole::Back)) leave_replay();
}

// ---------------------------------------------------------------- drawing

void App::draw_replay_bar(const SDL_FRect& g) {
    // The panel shows the same beside the picture, when it is there.
    if (!replaying() || filming() || in_menu || (layout.side && !panel_hidden())) return;
    // Out of the way of the picture: there for a moment after a jump or a
    // move of the mouse, and while it is paused.
    const uint64_t now = SDL_GetTicksNS(), seen = std::max(replay_seen_at, mouse_moved_at);
    const double since = double(now - std::min(now, seen)) / 1e9;
    const float k = paused ? 1.0f : float(std::clamp((kBarSecs - since) / 0.4, 0.0, 1.0));
    if (k <= 0.0f) return;
    const ae::Theme& th = ui.th();
    const float edge = ui.px(12), lh = ui.line_height(ae::Font::Small), bar = std::max(3.0f, ui.px(8));
    const float h = lh + bar + 3 * edge * 0.7f;
    const SDL_FRect box{g.x, g.y + g.h - h, g.w, h};
    ui.fill(box, ae::Color{0, 0, 0, 200}.alpha(k));
    const float x = box.x + edge, w = box.w - 2 * edge, ty = box.y + edge * 0.7f, by = ty + lh + edge * 0.7f;
    // A triangle while it plays, two bars in a pause.
    const float s = lh * 0.34f, cy = ty + lh / 2;
    if (paused) {
        ui.fill({x, cy - s, s * 0.6f, 2 * s}, th.accent.alpha(k));
        ui.fill({x + s, cy - s, s * 0.6f, 2 * s}, th.accent.alpha(k));
    } else {
        ui.triangle({x, cy - s}, {x, cy + s}, {x + s * 1.7f, cy}, th.accent.alpha(k));
    }
    const uint32_t at = std::min(replayer.position(), replayer.length());
    ui.text(ae::Font::Small, x + s * 2 + edge * 0.7f, ty, ui.label(T("Replay", "Replay")), th.text.alpha(k));
    ui.text(ae::Font::Small, x + w, ty, time_text(replay_seconds(at)) + " / " + time_text(replay_seconds(replayer.length())),
            th.text.alpha(k), ae::Align::Right);
    ui.fill({x, by, w, bar}, th.muted.alpha(0.35f * k));
    ui.fill({x, by, w * float(at) / float(std::max(1u, replayer.length())), bar}, th.accent.alpha(k));
    hits.push_back({{x, by - edge, w, bar + 2 * edge}, kHitReplayBar});
}

void App::draw_replay_help(float x, float y, float w, float bottom) {
    const ae::Theme& th = ui.th();
    ui.text(ae::Font::Heading, x, y, ui.label(T("Replay", "Replay")), th.title);
    y += ui.line_height(ae::Font::Heading) + ui.px(6);
    const ae::Replay& r = replayer.replay();
    ae::Replay::Summary s;
    s.date = r.date;
    s.players = r.players;
    s.score[0] = r.score[0];
    s.score[1] = r.score[1];
    s.frames = r.frames();
    y += ui.paragraph(ae::Font::Small, x, y, w, replay_name(s), th.muted) + ui.px(14);

    // Where it is.
    const uint32_t at = std::min(replayer.position(), replayer.length());
    const float bar = std::max(4.0f, ui.px(12));
    ui.fill({x, y, w, bar}, th.field_dim);
    ui.fill({x, y, w * float(at) / float(std::max(1u, replayer.length())), bar}, th.accent);
    hits.push_back({{x, y - ui.px(8), w, bar + ui.px(16)}, kHitReplayBar});
    y += bar + ui.px(8);
    ui.text(ae::Font::Small, x, y, time_text(replay_seconds(at)), th.text);
    ui.text(ae::Font::Small, x + w, y, time_text(replay_seconds(replayer.length())), th.muted, ae::Align::Right);
    y += ui.line_height(ae::Font::Small) + ui.px(18);

    const bool p = show_pad(), j = show_joy();
    auto P = [this](SDL_GamepadButton b) { return pad_glyph(b); };
    auto K = [this](SDL_Scancode sc) { return key_glyph(sc); };
    std::vector<std::pair<std::vector<ae::Glyph>, std::string>> rows;
    const std::string pause = T("Pause / reprendre", "Pause / resume"), jump = T("Reculer / avancer de 10 s", "Back / forward 10 s"),
                      far_jump = T("Reculer / avancer d'une minute", "Back / forward one minute"),
                      fast = T("Avance rapide", "Fast forward"), leave = T("Retour au menu", "Back to the menu");
    if (j) {
        rows.push_back({{joy_glyph(ae::JoyRole::Fire)}, pause});
        rows.push_back({{ae::Glyph{ae::Glyph::DpadHorizontal}}, jump});
        rows.push_back({{joy_glyph(ae::JoyRole::Back)}, leave});
    } else if (p) {
        rows.push_back({{P(confirm_button())}, pause});
        rows.push_back({{ae::Glyph{ae::Glyph::DpadHorizontal}}, jump});
        rows.push_back({{P(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), P(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)}, far_jump});
        rows.push_back({{pad_glyph(hotkey_glyph_button()), P(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)}, fast});
        rows.push_back({{P(cancel_button())}, leave});
    } else {
        rows.push_back({{K(SDL_SCANCODE_SPACE)}, pause});
        rows.push_back({{K(SDL_SCANCODE_LEFT), K(SDL_SCANCODE_RIGHT)}, jump});
        rows.push_back({{K(SDL_SCANCODE_PAGEUP), K(SDL_SCANCODE_PAGEDOWN)}, far_jump});
        rows.push_back({{K(SDL_SCANCODE_L)}, fast});
        rows.push_back({{K(SDL_SCANCODE_K)}, T("Image par image", "Frame by frame")});
        rows.push_back({{K(SDL_SCANCODE_ESCAPE)}, leave});
    }
    const float gh = ui.px(36), row = std::max(gh, ui.line_height(ae::Font::Body)) + ui.px(10);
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
        ui.text_fit(ae::Font::Body, x + column, y + (row - ui.line_height(ae::Font::Body)) / 2, std::max(ui.px(80), w - column),
                    label, th.text);
        y += row;
    }
    // Buttons for the mouse.
    const float bh = ui.px(58), gap = ui.px(12), bw = (w - gap) / 2;
    y += ui.px(16);
    if (y + bh > bottom) return;
    const std::pair<int, std::string> buttons[] = {{kHitReplayPause, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")},
                                                   {kHitReplayLeave, T("Retour", "Back")}};
    float bx = x;
    for (const auto& [code, label] : buttons) {
        const SDL_FRect box{bx, y, bw, bh};
        ae::Ui::ButtonState st;
        st.hovered = hover_item == code;
        ui.button(box, label, "", ae::Glyph{}, st, seconds());
        hits.push_back({box, code});
        bx += bw + gap;
    }
}

} // namespace ae::app
