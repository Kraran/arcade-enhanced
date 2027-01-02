#include "app.h"
#include "../core/parallel.h"

// Video: motion interpolation timing, palettes, and uploading the game
// frame (vector, colour or monochrome) to its SDL texture.

namespace ae::app {

bool App::interpolating() const {
    if (filming()) return false; // one picture per frame of the game
    // Phoenix can advance twice on a 60 Hz refresh (its board runs at
    // 61.04 Hz). Compose only once, after all due emulation steps.
    if (phoenix() && settings.smoothing == 0 && vsync)
        return !pacer.locked || (pacer.refreshes_per_frame > 1 && settings.smooth_motion);
    return (invaders() || pacman() || gal_board() || galaga() || dkong() || gorf() || spiders() || shollow() || scramble() || frogger() || defender() || (berzerk() && settings.smoothing == 0) || astdelux() || llander()) && settings.smooth_motion && !pacer.locked && vsync;
}

double App::display_time() const {
    const double f = double(seen_board->frame_count());
    // Phoenix glides forward from the latest step, not the previous one.
    if (phoenix()) return interpolating() && settings.smooth_motion ? f + frame_alpha : f;
    return interpolating() ? f - 1.0 + frame_alpha : f;
}

bool App::ensure_game_texture(int k, bool linear) {
    if (vector_texture && texture) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }
    vector_texture = false;
    if (texture && k == texture_factor && linear == texture_linear) return true;
    if (texture && k != texture_factor) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }
    if (!texture) {
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, pic_w() * k,
                                    pic_h() * k);
        upload_all = true; // a new texture gets the whole picture
    }
    texture_factor = k;
    texture_linear = linear;
    if (!texture) return false;
    // Smoothed frames already have round edges: filter them when resizing.
    SDL_SetTextureScaleMode(texture, linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    return true;
}

std::string App::palette_name(int p) const {
    static const char* const fr[kPaletteCount] = {"Bandes", "Noir et blanc", "Phosphore vert", "Phosphore ambre",
                                                  "Arc-en-ciel", "Néon"};
    static const char* const en[kPaletteCount] = {"Overlay bands", "Black and white", "Green phosphor",
                                                  "Amber phosphor", "Rainbow", "Neon"};
    if (p < 0 || p >= kPaletteCount) p = 0;
    return T(fr[p], en[p]);
}

void App::cycle_palette(int dir) {
    if (settings.profile == ae::ProfileOriginal) return; // the cabinet's own
    settings.palette = (settings.palette + (dir < 0 ? kPaletteCount - 1 : 1)) % kPaletteCount;
    if (rom_loaded) upload_frame();
}

void App::upload_vector_frame(const ae::VectorList& lines) {
    spill_box = {};
    const uint64_t t_img = SDL_GetTicksNS();
    int w = vec_target_w, h = vec_target_h;
    if (w <= 0 || h <= 0) {
        w = pic_w();
        h = pic_h();
    }
    // Not past a 4K picture: the renderer works on the CPU.
    const float cap = std::min(1.0f, std::min(2560.0f / float(w), 2160.0f / float(h)));
    w = std::max(16, int(float(w) * cap));
    h = std::max(16, int(float(h) * cap));
    if (!texture || !vector_texture || w != vec_tex_w || h != vec_tex_h) {
        if (texture) SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!texture) return;
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        vector_texture = true;
        texture_factor = 1;
        texture_linear = true;
        vec_tex_w = w;
        vec_tex_h = h;
        trail.clear();
        spill_glow.clear();
    }
    const size_t n = size_t(w) * size_t(h);
    frame_rgb.resize(n);
    ae::VectorRenderer::Style style;
    style.glow = float(settings.vector_glow) * 0.07f;
    style.afterglow = settings.persistence;
    // The afterglow fades with the time since the last drawing.
    const uint64_t now_ns = clock_ns();
    style.dt = vec_drawn_ns ? float(double(now_ns - vec_drawn_ns) * 1e-9) : 1.0f / 60.0f;
    vec_drawn_ns = now_ns;
    vec_renderer.render(lines, float(pic_w()), float(pic_h()), frame_rgb.data(), w, h, style, &trail);
    // What of the explosions leaves it: the margin, a number of its pixels.
    const int margin = int(std::ceil(float(ae::kSpillMargin) * float(w) / float(pic_w())));
    ae::SpillBox box;
    spill_renderer.render_spilt(lines, float(pic_w()), float(pic_h()), w, h, margin, style, spill_pixels, box);
    if (spill_glow.apply(spill_pixels, box, w, h, margin, settings.persistence, style.dt)) show_spill(box, w, h, margin, 1);
    const uint64_t t_up = SDL_GetTicksNS();
    perf.img_colour += t_up - t_img;
    SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), w * int(sizeof(uint32_t)));
    upload_all = false;
    perf.img_upload += SDL_GetTicksNS() - t_up;
}

void App::vector_looks(ae::Board& b) {
    if (astdelux()) {
        auto& ast = static_cast<ae::AsteroidsDeluxe&>(b);
        if (settings.smooth_motion && game_started) ast.explosions = settings.invader_explosions;
        if (!game_started) return;
        ast.colors = settings.ast_colors;
        ast.varied_rocks = settings.ast_rocks;
    } else if (llander() && game_started) {
        auto& ll = static_cast<ae::LunarLander&>(b);
        ll.colors = settings.ast_colors;
        // The scenery: the dust goes with the lively flame.
        ll.stars = settings.ll_stars;
        ll.pads_glow = settings.ll_pads;
        ll.dust = settings.ast_flame;
        ll.fuel_alert = settings.ll_fuel_alert;
    }
}

const ae::VectorList* App::vector_lines() {
    if (!seen_board->vectors()) return nullptr;
    vector_looks(*seen_board);
    if (seen_board != board) vector_looks(*board); // the copy is made from it at each frame
    const ae::VectorList* lines = seen_board->vectors();
    if (settings.smooth_motion && game_started) {
        lines = seen_board->smooth_vectors(interpolating() ? float(frame_alpha) : 1.0f);
    }
    // Asteroids Deluxe: varied rocks, colours, a pulsing halo around the shield, a livelier thrust flame.
    if (astdelux() && game_started) {
        auto& ast = static_cast<ae::AsteroidsDeluxe&>(*seen_board);
        std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
        if (artwork_active()) tint = artwork.screen_tint(artwork_options());
        ast.set_screen_tint(tint[0], tint[1], tint[2]);
    }
    if (astdelux() && game_started && (settings.ast_halo || settings.ast_flame || settings.ast_colors || settings.ast_rocks)) {
        const auto& ast = static_cast<const ae::AsteroidsDeluxe&>(*seen_board);
        halo_lines = *lines;
        ast.colorize(halo_lines);
        ast.vary_rocks(halo_lines, interpolating() ? float(frame_alpha) : 1.0f, settings.smooth_motion);
        if (settings.ast_flame)
            ast.add_thrust_flame(halo_lines, interpolating() && settings.smooth_motion ? float(frame_alpha) : 1.0f);
        if (settings.ast_halo && ast.shield_on())
            ast.add_shield_halo(halo_lines, display_time() / ae::AsteroidsDeluxe::kRefreshHz);
        return &halo_lines;
    }
    // Lunar Lander: colours, a livelier thrust flame, the crash.
    if (llander() && game_started) {
        auto& ll = static_cast<ae::LunarLander&>(*seen_board);
        std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
        if (artwork_active()) tint = artwork.screen_tint(artwork_options());
        ll.set_screen_tint(tint[0], tint[1], tint[2]);
        const bool crash = settings.smooth_motion && settings.invader_explosions;
        const bool scenery = ll.stars || ll.pads_glow || ll.dust || ll.fuel_alert;
        if (settings.ast_flame || settings.ast_colors || crash || scenery) {
            const float alpha = interpolating() && settings.smooth_motion ? float(frame_alpha) : 1.0f;
            halo_lines = *lines;
            ll.colorize(halo_lines);
            if (scenery) ll.add_scenery(halo_lines, alpha, display_time() / ae::LunarLander::kRefreshHz);
            if (crash) ll.add_crash(halo_lines, alpha);
            if (settings.ast_flame) ll.add_thrust_flame(halo_lines, alpha);
            return &halo_lines;
        }
    }
    return lines;
}

std::string App::prompt_label(ae::Action action, ae::JoyRole role, bool fr) {
    const int joy_button = settings.joy_buttons[size_t(role)];
    if (show_joy() && joy_button >= 0)
        return (fr ? "BOUTON" : "BUTTON") + std::to_string(joy_button + 1);
    if (!show_pad()) {
        const auto key = settings.keys[size_t(action)];
        if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) return fr ? "ENTREE" : "ENTER";
        if (key == SDL_SCANCODE_SPACE) return fr ? "ESPACE" : "SPACE";
        std::string name = SDL_GetScancodeName(key);
        if (name.size() == 1 && name[0] >= '0' && name[0] <= '9')
            return (fr ? "TOUCHE " : "KEY ") + name;
        return name;
    }
    const auto button = settings.buttons[size_t(action)];
    switch (SDL_GetGamepadButtonLabelForType(ui.pad_type, button)) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return fr ? "CROIX" : "CROSS";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return fr ? "ROND" : "CIRCLE";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return fr ? "CARRE" : "SQUARE";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "TRIANGLE";
    default: break;
    }
    auto name = ui.button_name(button);
    if (name == "+") return "PLUS";
    if (name == "−") return fr ? "MOINS" : "MINUS";
    return name;
}

void App::picture_settings(ae::Board& b) {
    if (gorf()) {
        auto& g = static_cast<ae::Gorf&>(b);
        g.set_matte_sky(settings.gal_stars);
        g.set_start_key(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, false)); // it translates it
    }
    if (spiders()) static_cast<ae::Spiders&>(b).set_start_key(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, false)); // the same
    if (shollow()) static_cast<ae::SatansHollow&>(b).set_start_key(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, false));
    if (frogger()) static_cast<ae::Frogger&>(b).set_start_key(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, false));
    if (defender()) static_cast<ae::Defender&>(b).set_start_key(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, false));
    if (phoenix()) {
        auto& p = static_cast<ae::Phoenix&>(b);
        if (p.start_prompt()) {
            const bool fr = p.text_language() == ae::GlFr;
            p.set_start_keys(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, fr),
                             prompt_label(ae::Action::Start2, ae::JoyRole::Start2, fr));
        }
    }
    if (dkong()) {
        auto& d = static_cast<ae::DonkeyKong&>(b);
        if (d.start_prompt()) {
            const bool fr = d.text_language() == ae::GlFr;
            d.set_start_keys(prompt_label(ae::Action::Start1, ae::JoyRole::Start1, fr),
                             prompt_label(ae::Action::Start2, ae::JoyRole::Start2, fr));
        }
    }
    if (gal_board()) static_cast<ae::Galaxian&>(b).draw_stars = !parallax_sky();
    if (galaga()) static_cast<ae::Galaga&>(b).draw_stars = !parallax_sky();
}

void App::upload_colour_frame() {
    if (const ae::VectorList* lines = vector_lines()) {
        upload_vector_frame(*lines);
        return;
    }
    const uint64_t t_img = SDL_GetTicksNS();
    picture_settings(*seen_board);
    if (seen_board != board) picture_settings(*board); // the copy is made from it at each frame
    // Pac-Man's smooth motion: a finer picture, the sprites between their
    // last two places. A screenshot shows the true frame. The pixel
    // smoothing (Scale2x/3x/4x on the colours) is the last step: on the
    // game's own picture, or, while the sprites glide, on the maze and on
    // each sprite apart, the sprites then placed on the finer grid.
    const int level = settings.smoothing < 0 || settings.smoothing > 3 ? 0 : settings.smoothing;
    const int sf = ae::smooth_factor(level);
    const bool gliding = pacman() && interpolating();
    // Moon Cresta's light effects (aliens bursting, the rocket's flash and
    // embers, docking, glowing shots) on the smooth motion's grid, with or
    // without the motion; not in a screenshot, which shows the true frame.
    const bool mc_shot = capture_pending || !test_shot.empty();
    // The aliens turning smoothly, Galaxian's swarm and explosions too.
    gal_motion.turning = gal_board() && settings.smooth_motion && settings.invader_poses;
    if (mooncrst() && level == 0 && (settings.invader_explosions || settings.gal_fx || settings.mc_flame) && !mc_shot) {
        const auto& gal = static_cast<const ae::Galaxian&>(*seen_board);
        const int kg = ae::GalaxianMotion::factor(0);
        if (!ensure_game_texture(kg, false)) return;
        // The motion also at 60 Hz (locked): the aliens moving every other
        // frame glide half a step a frame.
        const bool gl = interpolating() || settings.smooth_motion;
        const double tg = interpolating() ? display_time() : double(seen_board->frame_count());
        ae::Galaxian::Placement pl = gl ? gal_motion.placement(tg) : ae::Galaxian::placement_of(gal.object_ram());
        pl.hide_flame = settings.mc_flame;                    // drawn by the effects
        pl.hide_rocket_boom = settings.invader_explosions;    // the effects' whole explosions only
        pl.hide_enemy_boom = settings.invader_explosions;
        if (gl)
            gal_motion.compose(gal, tg, 0, frame_rgb, settings.mc_flame, settings.invader_explosions,
                               settings.invader_explosions);
        else {
            frame_rgb.resize(size_t(ae::Galaxian::kScreenWidth) * ae::Galaxian::kScreenHeight * size_t(kg) * size_t(kg));
            gal.render_scaled(frame_rgb.data(), kg, pl, 0);
        }
        mc_fx.explosions = settings.invader_explosions;
        mc_fx.glow = settings.gal_fx;
        mc_fx.flame = settings.mc_flame;
        mc_fx.draw(gal, pl, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Galaxian's: everything that moves, each layer smoothed on its own;
    // also at 60 Hz (locked), for the sprites moving every other frame.
    const bool gal_true_shot = capture_pending || !test_shot.empty();
    if (gal_board() && (interpolating() || (settings.smooth_motion && !gal_true_shot))) {
        const bool true_shot = gal_true_shot;
        const double tg = true_shot ? double(seen_board->frame_count()) : display_time();
        const int kg = ae::GalaxianMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1)) return;
        // Galaxian's explosions replace the game's (Moon Cresta's: above); a
        // screenshot shows the true frame.
        const bool booms = galaxian_booms() && !true_shot;
        gal_motion.compose(static_cast<const ae::Galaxian&>(*seen_board), tg, level, frame_rgb, false, booms, booms);
        if (booms) galaxian_fx.draw(tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Donkey Kong's: each sprite at a constant speed, also at 60 Hz (locked),
    // the barrels rolling, and the explosions and lights, with or without the motion.
    if (dkong() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx) && !(capture_pending || !test_shot.empty())) {
        const int kd = ae::DonkeyKongMotion::factor(level);
        if (!ensure_game_texture(kd, sf > 1)) return;
        dk_motion.glide = settings.smooth_motion;
        dk_motion.roll = settings.smooth_motion && settings.invader_poses;
        dk_motion.poses = settings.smooth_motion && settings.invader_poses;
        dk_motion.hide_impact = settings.invader_explosions;
        dk_motion.hide_heart = settings.gal_fx;
        const double td = display_time();
        dk_motion.compose(static_cast<ae::DonkeyKong&>(*seen_board), td, level, frame_rgb);
        dk_fx.explosions = settings.invader_explosions;
        dk_fx.lights = settings.gal_fx;
        if (dk_fx.explosions || dk_fx.lights) dk_fx.draw(dk_motion, td, kd, frame_rgb);
        finish_colour_frame(td, kd);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kd * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Gorf's: what the game draws again and again, gliding, also at 60 Hz
    // (locked), and the explosions and lights, with or without the motion.
    if (gorf() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx) && !(capture_pending || !test_shot.empty())) {
        const int kg = ae::GorfMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1)) return;
        gorf_motion.glide = settings.smooth_motion;
        gorf_motion.poses = settings.invader_poses;
        gorf_motion.hide_blasts = settings.invader_explosions;
        const double tg = display_time();
        gorf_motion.compose(static_cast<const ae::Gorf&>(*seen_board), tg, level, frame_rgb);
        gorf_fx.explosions = settings.invader_explosions;
        gorf_fx.lights = settings.gal_fx;
        gorf_fx.draw(gorf_motion, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Spiders', the same way.
    if (spiders() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx) && !(capture_pending || !test_shot.empty())) {
        const int kg = ae::SpidersMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1)) return;
        spiders_motion.glide = settings.smooth_motion;
        spiders_motion.poses = settings.invader_poses;
        spiders_motion.hide_blasts = settings.invader_explosions;
        const double tg = display_time();
        spiders_motion.compose(static_cast<const ae::Spiders&>(*seen_board), tg, level, frame_rgb);
        spiders_fx.explosions = settings.invader_explosions;
        spiders_fx.lights = settings.gal_fx;
        spiders_fx.draw(spiders_motion, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Scramble's, the same way.
    if (scramble() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx || settings.gal_stars || settings.mc_flame) && !(capture_pending || !test_shot.empty())) {
        const int kg = ae::ScrambleMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1)) return;
        sc_motion.glide = settings.smooth_motion;
        sc_motion.poses = settings.invader_poses;
        sc_motion.lively_flame = settings.mc_flame;
        sc_motion.hide_blasts = settings.invader_explosions;
        const double tg = display_time();
        sc_motion.compose(static_cast<const ae::Scramble&>(*seen_board), tg, level, frame_rgb, settings.gal_stars ? &sc_sky : nullptr);
        sc_fx.explosions = settings.invader_explosions;
        sc_fx.lights = settings.gal_fx;
        sc_fx.draw(sc_motion, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Frogger's, the same way.
    if (frogger() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx || settings.gal_stars) && !(capture_pending || !test_shot.empty())) {
        const int kg = ae::FroggerMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1)) return;
        fg_motion.glide = settings.smooth_motion;
        fg_motion.poses = settings.invader_poses;
        fg_motion.hide_deaths = settings.invader_explosions;
        fg_fx.textured = settings.gal_stars;
        fg_motion.marks = fg_fx.weather(); // the night and the clouds darken what it says
        const double tg = display_time();
        fg_motion.compose(static_cast<const ae::Frogger&>(*seen_board), tg, level, frame_rgb, settings.gal_stars ? &fg_scene : nullptr, &fg_home, frog_kind());
        fg_fx.explosions = settings.invader_explosions;
        fg_fx.lights = settings.gal_fx;
        fg_fx.draw(fg_motion, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Defender's, the same way.
    if (defender()) defender_scene_poll();
    if (defender() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx || settings.df_alert || settings.df_panel || defender_scene()) && !(capture_pending || !test_shot.empty())) {
        ae::DefenderScene* scene = defender_scene() ? df_scene.get() : nullptr;
        const int kg = ae::DefenderMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1 || scene)) return; // a painting is filtered
        df_motion.glide = settings.smooth_motion;
        df_motion.poses = settings.invader_poses;
        df_motion.hide_blasts = settings.invader_explosions;
        df_motion.hide_top = settings.df_panel;
        const double tg = display_time();
        df_warp.on = settings.gal_fx;
        df_warp.keep(frame_rgb);
        df_motion.calm = df_warp.calm(tg);
        df_motion.compose(static_cast<const ae::Defender&>(*seen_board), tg, level, frame_rgb, scene);
        df_fx.explosions = settings.invader_explosions;
        df_fx.lights = settings.gal_fx;
        df_fx.draw(df_motion, tg, kg, frame_rgb);
        df_warp.draw(df_motion, tg, kg, frame_rgb);
        if (settings.df_panel) {
            df_panel.set_language(seen_board->text_language());
            df_panel.draw(static_cast<const ae::Defender&>(*seen_board), df_motion, tg, kg, scene, frame_rgb);
        }
        df_alarm.climb = settings.df_panel;
        if (settings.df_alert) df_alarm.draw(df_motion, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Satan's Hollow's, the same way.
    if (shollow()) shollow_scene_poll();
    if (shollow() && (settings.smooth_motion || settings.invader_explosions || settings.gal_fx || shollow_scene()) && !(capture_pending || !test_shot.empty())) {
        ae::ShollowScene* scene = shollow_scene() ? sh_scene.get() : nullptr;
        const int kg = scene ? ae::ShollowScene::factor(level) : ae::ShollowMotion::factor(level);
        if (!ensure_game_texture(kg, sf > 1 || scene)) return; // a painting is filtered
        sh_motion.glide = settings.smooth_motion;
        sh_motion.poses = settings.invader_poses;
        sh_motion.aura = settings.gal_fx;
        sh_motion.hide_blasts = settings.invader_explosions;
        const double tg = display_time();
        sh_motion.compose(static_cast<const ae::SatansHollow&>(*seen_board), tg, level, frame_rgb, scene);
        sh_fx.explosions = settings.invader_explosions;
        sh_fx.lights = settings.gal_fx;
        sh_fx.draw(static_cast<const ae::SatansHollow&>(*seen_board), sh_motion, tg, kg, frame_rgb);
        finish_colour_frame(tg, kg);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Galaga's: the sprites and the stars between their last two places
    // (without the pixel smoothing, which then shows the true frames);
    // the turns and wing beats also at 60 Hz, one step per frame, as
    // Pac-Man's poses. The light effects (beam glow, shot trails, rising
    // scores, docking pulse, fades) also without smooth motion. Not in a
    // screenshot.
    // Berzerk's light effects: robots bursting, the death flash, the
    // halos (not in a screenshot, which shows the true frame).
    const bool bz_shot = capture_pending || !test_shot.empty();
    if (berzerk() && level == 0 && (settings.invader_explosions || settings.gal_fx || settings.bz_rooms || settings.smooth_motion) && !bz_shot) {
        if (!ensure_game_texture(ae::BerzerkFx::kFactor, false)) return;
        const double bz_when = display_time();
        bz_fx.explosions = settings.invader_explosions;
        bz_fx.glow = settings.gal_fx;
        bz_fx.rooms = settings.bz_rooms;
        bz_fx.motion = settings.smooth_motion;
        bz_fx.poses = settings.invader_poses;
        bz_fx.compose(static_cast<const ae::Berzerk&>(*seen_board), bz_when, frame_rgb);
        finish_colour_frame(bz_when, ae::BerzerkFx::kFactor);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * ae::BerzerkFx::kFactor * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Phoenix's light effects: bursts, halos, gliding birds, and the
    // painted sky in place of its space (not in a screenshot).
    if (phoenix()) phoenix_sky_poll();
    if (phoenix() && level == 0 && (settings.invader_explosions || settings.gal_fx || settings.smooth_motion || phoenix_sky()) &&
        !bz_shot) {
        if (!ensure_game_texture(ae::PhoenixFx::kFactor, false)) return;
        ph_fx.sky = phoenix_sky();
        ph_fx.sky_picture = ph_fx.sky ? ph_sky.get() : nullptr;
        ph_fx.explosions = settings.invader_explosions;
        ph_fx.glow = settings.gal_fx;
        ph_fx.motion = settings.smooth_motion;
        const double when = display_time();
        ph_fx.compose(static_cast<const ae::Phoenix&>(*seen_board), when, frame_rgb, ph_fx.sky ? &ph_sky_mask : nullptr);
        const uint64_t composed = SDL_GetTicksNS();
        perf.img_compose += composed - t_img;
        const size_t nb = frame_rgb.size();
        // Each worker finishes a band while its trails are still in cache.
        // Only the presentation thread touches SDL and resizes buffers.
        static ae::ParallelFor workers(std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 3));
        constexpr int width = ae::PhoenixSky::kWidth * ae::PhoenixFx::kFactor;
        constexpr int height = ae::PhoenixSky::kLines * ae::PhoenixFx::kFactor;
        constexpr int band = 32;
        const bool fade = settings.persistence > 0;
        uint32_t factor = 0;
        float glow_dt = 0.0f;
        if (trail.size() != nb) spill_glow.clear();
        if (fade) {
            glow_dt = afterglow_dt(nb);
            factor = ae::persistence_factor(settings.persistence, glow_dt);
            if (trail.size() != nb) trail.assign(nb, 0);
            if (trail_rest.size() != nb) trail_rest.assign(nb, 0);
        }
        upload_spill(when, ae::PhoenixFx::kFactor, glow_dt);
        const double rows = ph_fx.sky_rows(when);
        static_assert(height % band == 0);
#ifdef _WIN32
        const auto caller = std::this_thread::get_id();
#endif
        if (fade || ph_fx.sky) workers.run(height / band, [&](int index) {
#ifdef _WIN32
            // Only the dedicated Phoenix workers. The caller follows the
            // active game and must return to normal priority in menus.
            if (std::this_thread::get_id() != caller) {
                [[maybe_unused]] static thread_local const bool raised = SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
            }
#endif
            const int y = index * band, offset = y * width;
            if (fade) ae::apply_persistence_range(frame_rgb.data() + offset, band * width,
                                                  trail.data() + offset, trail_rest.data() + offset, factor);
            if (ph_fx.sky) ph_fx.sky_picture->paint_rows(frame_rgb.data(), ph_sky_mask.data(), rows, when, y, y + band);
        });
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - composed;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * ae::PhoenixFx::kFactor * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    const bool galaga_shot = capture_pending || !test_shot.empty();
    if (galaga() && level == 0 &&
        (interpolating() ||
         ((settings.gal_fx ||
           (settings.smooth_motion && (settings.invader_poses || settings.invader_explosions))) &&
          !galaga_shot))) {
        const bool true_shot = galaga_shot;
        const double tg = true_shot ? double(seen_board->frame_count()) : display_time();
        if (!ensure_game_texture(ae::GalagaMotion::kFactor, false)) return;
        galaga_motion.turning = settings.smooth_motion && settings.invader_poses;
        galaga_motion.explosions = settings.smooth_motion && settings.invader_explosions;
        galaga_motion.effects = settings.gal_fx;
        galaga_motion.compose(static_cast<const ae::Galaga&>(*seen_board), tg, frame_rgb, true_shot);
        finish_colour_frame(tg, ae::GalagaMotion::kFactor);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * ae::GalagaMotion::kFactor * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
        return;
    }
    // Pac-Man's in-between poses, with the smooth motion, as Space Invaders':
    // also at 60 Hz, one step per frame. On the finer grid; with the pixel
    // smoothing, only those of its death. Not in a screenshot.
    const bool true_frame = capture_pending || !test_shot.empty();
    const bool poses = pacman() && settings.smooth_motion && settings.invader_poses && !true_frame;
    const double t = true_frame ? double(seen_board->frame_count()) : display_time();
    const bool posing = poses && (sf == 1 || pac_motion.posing(t));
    const int k = sf > 1 ? sf : gliding || posing ? ae::PacManMotion::kFactor : 1;
    if (!ensure_game_texture(k, sf > 1)) return;
    const size_t n = size_t(pic_w()) * size_t(pic_h()) * size_t(k) * size_t(k);
    const size_t n1 = size_t(pic_w()) * size_t(pic_h());
    if (gliding || posing) {
        const auto& pac = static_cast<const ae::PacMan&>(*seen_board);
        if (sf > 1) pac_motion.compose_smooth(pac, t, level, frame_rgb, poses);
        else pac_motion.compose(pac, t, k, frame_rgb, poses);
    } else {
        frame_rgb.resize(n1);
        seen_board->render_rgb(frame_rgb.data());
        if (sf > 1) {
            ae::smooth(frame_rgb.data(), pic_w(), pic_h(), level, smoothed_rgb);
            frame_rgb.swap(smoothed_rgb);
        }
    }
    const int glow = settings.persistence;
    if (glow > 0) ae::apply_persistence(frame_rgb.data(), n, glow, trail, afterglow_dt(n), trail_rest);
    const uint64_t t_up = SDL_GetTicksNS();
    perf.img_colour += t_up - t_img;
    SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * k * int(sizeof(uint32_t)));
    upload_all = false;
    const uint64_t t_end = SDL_GetTicksNS();
    perf.img_upload += t_end - t_up;
    perf.image += t_end - t_img;
}

// Galaxian's explosions drawn by galaxian_fx in place of the game's.
bool App::galaxian_booms() const {
    return galaxian() && settings.smooth_motion && settings.invader_explosions &&
           galaxian_fx.live(static_cast<const ae::Galaxian&>(*seen_board));
}

// The colour picture just made, t its time, k its fine pixels per game pixel:
// what of its explosions leaves it goes to draw_spill(), then the afterglow.
void App::finish_colour_frame(double t, int k) {
    const size_t n = frame_rgb.size();
    if (trail.size() != n) spill_glow.clear(); // as the picture's
    const float glow_dt = settings.persistence > 0 ? afterglow_dt(n) : 0.0f;
    upload_spill(t, k, glow_dt);
    if (settings.persistence > 0) ae::apply_persistence(frame_rgb.data(), n, settings.persistence, trail, glow_dt, trail_rest);
}

// What of the explosions leaves the picture, for draw_spill(). It fades with
// the picture's afterglow (glow_dt: the time since the last picture); Gorf's
// does not.
void App::upload_spill(double t, int k, float glow_dt) {
    ae::SpillBox box;
    if (gorf()) {
        if (gorf_fx.spill(t, k, spill_pixels, box)) show_spill(box, pic_w() * k, pic_h() * k, ae::kSpillMargin, k);
        return;
    }
    if (mooncrst()) mc_fx.spill(t, k, spill_pixels, box);
    else if (galaxian_booms()) galaxian_fx.spill(t, k, spill_pixels, box);
    else if (gal_board()) gal_motion.spill(static_cast<const ae::Galaxian&>(*seen_board), spill_pixels, box);
    else if (galaga()) galaga_motion.spill(static_cast<const ae::Galaga&>(*seen_board), t, spill_pixels, box);
    else if (spiders()) spiders_fx.spill(t, k, spill_pixels, box);
    else if (shollow()) sh_fx.spill(t, k, spill_pixels, box);
    else if (scramble()) sc_fx.spill(sc_motion, t, k, spill_pixels, box);
    else if (frogger()) fg_fx.spill(t, k, spill_pixels, box);
    else if (defender()) df_fx.spill(df_motion, t, k, spill_pixels, box, &df_warp);
    else if (phoenix()) ph_fx.spill(t, spill_pixels, box);
    else if (dkong()) dk_fx.spill(t, k, spill_pixels, box);
    else if (berzerk()) bz_fx.spill(t, spill_pixels, box);
    else if (invaders()) motion.spill(settings.smoothing, palette_color, settings.shown_palette(), spill_pixels, box);
    if (spill_glow.apply(spill_pixels, box, pic_w() * k, pic_h() * k, ae::kSpillMargin * k, settings.persistence, glow_dt))
        show_spill(box, pic_w() * k, pic_h() * k, ae::kSpillMargin, k);
}

// spill_pixels, the part `box` around a picture of w x h pixels, to its
// texture. The margin is in units of k pixels.
void App::show_spill(const ae::SpillBox& box, int w, int h, int margin, int k) {
    const int m = margin * k;
    if (spill_texture && (spill_w != w || spill_h != h || spill_margin != margin || spill_factor != k)) { // another picture
        SDL_DestroyTexture(spill_texture);
        spill_texture = nullptr;
    }
    if (!spill_texture) {
        spill_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w + 2 * m, h + 2 * m);
        if (!spill_texture) return;
        SDL_SetTextureBlendMode(spill_texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_SetTextureScaleMode(spill_texture, SDL_SCALEMODE_LINEAR);
        spill_w = w;
        spill_h = h;
        spill_margin = margin;
        spill_factor = k;
    }
    const SDL_Rect at{box.x0 + m, box.y0 + m, box.width(), box.height()};
    SDL_UpdateTexture(spill_texture, &at, spill_pixels.data(), box.width() * int(sizeof(uint32_t)));
    spill_box = box;
}

void App::upload_frame() {
    spill_box = {};
    if (!invaders()) {
        upload_colour_frame();
        return;
    }
    const uint64_t t_img = SDL_GetTicksNS();
    take_mono();
    const bool smoothed_picture = ae::smooth_factor(settings.smoothing) > 1;
    const bool moving = settings.smooth_motion && game_started;
    const int k = moving ? ae::MotionSmoother::canvas_factor(settings.smoothing) : ae::smooth_factor(settings.smoothing);
    if (!ensure_game_texture(k, smoothed_picture)) return;
    const uint8_t* src = mono.data();
    if (moving) {
        motion.set_morph(settings.invader_poses);
        motion.set_bursts(settings.invader_explosions);
        motion.compose(mono.data(), display_time(), settings.smoothing, canvas);
        src = canvas.data();
    } else if (k > 1) {
        ae::smooth(mono.data(), W, H, settings.smoothing, smoothed);
        src = smoothed.data();
    }
    const uint64_t t_composed = SDL_GetTicksNS();
    perf.img_compose += t_composed - t_img;
    const int palette = effective_palette();
    if (colour_map_palette != palette) {
        colour_map.resize(size_t(W) * size_t(H));
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) colour_map[size_t(y) * W + size_t(x)] = palette_color(palette, x, y);
        colour_map_palette = palette;
    }
    // Colour and afterglow in one pass, written over the last picture, which
    // `pixels` still holds: the afterglow fades from it, and only the band
    // of rows that changed goes to the texture (the scores, the ground and
    // the empty sky usually don't). Rows dark before and now are skipped.
    const int tw = W * k, th = H * k;
    const size_t row = size_t(tw);
    bool fresh_pixels = false;
    if (pixels.size() != row * size_t(th) || row_live.size() != size_t(th)) {
        pixels.assign(row * size_t(th), 0);
        row_live.assign(size_t(th), 0);
        upload_all = true;
        fresh_pixels = true;
    }
    const int glow = settings.persistence;
    // The afterglow fades with the time since it was last applied.
    if (fresh_pixels) afterglow_ns = 0; // pixels reset: one 1/60 s step
    const float glow_dt = glow > 0 ? afterglow_dt(row * size_t(th)) : 0.0f;
    const uint32_t decay = glow > 0 ? ae::persistence_factor(glow, glow_dt) : 0;
    if (pixels_rest.size() != pixels.size() || fresh_pixels) pixels_rest.assign(pixels.size(), 0);
    if (fresh_pixels) spill_glow.clear();
    if (moving) upload_spill(display_time(), k, glow_dt);
    int y0 = th, y1 = -1;
    for (int y = 0; y < th; ++y) {
        if (y % k == 0) { // the colours of this game row, one per fine pixel
            const uint32_t* cm = colour_map.data() + size_t(y / k) * W;
            row_colours.resize(row);
            for (int x = 0, cx = 0; cx < W; ++cx)
                for (int j = 0; j < k; ++j, ++x) row_colours[size_t(x)] = cm[cx];
        }
        const uint32_t* colours = row_colours.data();
        const uint8_t* in = src + size_t(y) * row;
        uint32_t* out = pixels.data() + size_t(y) * row;
        bool any_in = false;
        for (int x = 0; x < tw && !any_in; x += 8) {
            uint64_t v = 0;
            std::memcpy(&v, in + x, std::min<size_t>(8, size_t(tw - x)));
            any_in = v != 0;
        }
        if (!any_in && !row_live[size_t(y)]) continue; // dark before, dark now
        uint32_t diff = 0, live = 0;
        for (int x = 0; x < tw; ++x) {
            uint32_t c = colours[x] & (0u - uint32_t(in[x] != 0));
            const uint32_t old = out[x];
            uint32_t rest = 0;
            if (glow > 0 && old != 0 && c != 0xFFFFFF) {
                // Each channel: the brighter of the new colour and the faded old one,
                // the part below 1 kept in pixels_rest.
                const uint32_t old_rest = pixels_rest[size_t(y) * row + size_t(x)];
                uint32_t m = 0;
                for (int sh = 0; sh < 24; sh += 8) {
                    uint32_t shown = (old >> sh) & 0xFF, r = (old_rest >> sh) & 0xFF;
                    m |= ae::persistence_fade((c >> sh) & 0xFF, shown, r, decay) << sh;
                    rest |= r << sh;
                }
                c = m;
            }
            if (glow > 0) pixels_rest[size_t(y) * row + size_t(x)] = rest;
            diff |= old ^ c;
            live |= c;
            out[x] = c;
        }
        row_live[size_t(y)] = live != 0;
        if (diff) {
            y0 = std::min(y0, y);
            y1 = y;
        }
    }
    const uint64_t t_coloured = SDL_GetTicksNS();
    perf.img_colour += t_coloured - t_composed;
    const uint64_t t_trail = t_coloured;
    if (upload_all) {
        SDL_UpdateTexture(texture, nullptr, pixels.data(), tw * int(sizeof(uint32_t)));
        upload_all = false;
    } else if (y1 >= y0) {
        const SDL_Rect r{0, y0, tw, y1 - y0 + 1};
        SDL_UpdateTexture(texture, &r, pixels.data() + size_t(y0) * row, tw * int(sizeof(uint32_t)));
    }
    const uint64_t t_end = SDL_GetTicksNS();
    perf.img_upload += t_end - t_trail;
    perf.image += t_end - t_img;
}

} // namespace ae::app
