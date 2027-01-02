#include "app.h"

// Drawing (game area): glyph helpers, monitor glass, artwork, in-game
// gauges, bezel frame, parallax sky, game texture, stats and time badge.

namespace ae::app {

ae::Glyph App::key_glyph(SDL_Scancode sc) const { return ae::Glyph{ae::Glyph::Key, sc}; }

ae::Glyph App::pad_glyph(SDL_GamepadButton b) const {
    ae::Glyph g{ae::Glyph::Button};
    g.button = b;
    return g;
}

ae::Glyph App::joy_glyph(ae::JoyRole r) const {
    ae::Glyph g{ae::Glyph::JoyButton};
    g.joy_button = settings.joy_buttons[size_t(r)];
    return g;
}

bool App::show_joy() const { return preview_joy || (joy && last_input_pad && last_input_joy); }

bool App::show_pad() const { return !show_joy() && (preview_pad || (pad && last_input_pad)); }

void App::draw_game_area() {
    if (game_started && artwork_active()) {
        draw_artwork();
        return;
    }
    const ae::Theme& th = ui.th();
    const SDL_FRect& g = layout.game;
    const SDL_FRect& s = layout.screen;
    const float cut = bezel_corner();
    // The theme's frame, around the monitor.
    const float m = cut > 0.0f ? std::max(ui.px(10), cut * 0.32f + ui.px(3)) : ui.px(10);
    const SDL_FRect f{s.x - m, s.y - m, s.w + 2 * m, s.h + 2 * m};
    if (cut > 0.0f) ui.shape_fill(f, th.field_dim, th.field_dim, 0.0f, cut);
    else ui.fill(f, th.field_dim);
    if (cut > 0.0f || th.shape.box_frame == ae::Frame::Brackets) draw_bezel_frame(f, cut);
    else ui.outline(f, th.panel_border, std::max(1.0f, ui.px(th.shape.border)));
    draw_glass(s);
    ui.fill(g, ae::Color{0, 0, 0, 255});
    if (game_started) {
        draw_game_texture();
        draw_spill(g, {0, 0, layout.w, layout.h}, (in_menu || (paused && !replaying())) ? 145 : 255);
        draw_shield_gauge({f.x - ui.px(6), g.y, f.w + ui.px(12), g.h}, {0, 0, layout.w, layout.h});
        draw_robot_counter({f.x - ui.px(6), g.y, f.w + ui.px(12), g.h}, {0, 0, layout.w, layout.h});
        draw_stage_counter({f.x - ui.px(6), g.y, f.w + ui.px(12), g.h}, {0, 0, layout.w, layout.h});
        draw_hammer_gauge({f.x - ui.px(6), g.y, f.w + ui.px(12), g.h}, {0, 0, layout.w, layout.h});
        bool preview = in_menu && !stack.empty() && stack.back() == Page::Crt;
        // A replay stays bright: it is paused to look at the picture.
        const bool halted = paused && !replaying();
        if ((in_menu || halted) && !preview) ui.fill(g, ae::Color{0, 0, 0, 110});
        if (pause_title_shown())
            ui.text_shadowed(ae::Font::Title, g.x + g.w / 2, g.y + g.h / 2 - ui.line_height(ae::Font::Title) / 2,
                             ui.label(T("Pause", "Pause")), th.title, th.title_shadow, ui.px(3), ae::Align::Center);
        draw_time_badge(g);
        draw_replay_bar(g);
    } else {
        // Nothing running yet: an original placeholder.
        float cx = g.x + g.w / 2, cy = g.y + g.h * 0.4f, size = std::min(g.w, g.h) * 0.16f;
        double t = seconds();
        SDL_FPoint d1[4] = {{cx, cy - size}, {cx + size, cy}, {cx, cy + size}, {cx - size, cy}};
        ui.polygon(d1, 4, th.accent.alpha(0.25f + 0.1f * float(std::sin(t * 2))));
        float s2 = size * 0.4f;
        SDL_FPoint d2[4] = {{cx, cy - s2}, {cx + s2, cy}, {cx, cy + s2}, {cx - s2, cy}};
        ui.polygon(d2, 4, th.accent.alpha(0.7f));
        std::string msg = rom_loaded ? T("Prêt", "Ready")
                                     : T("Glisse une ROM ici, ou mets-la dans le dossier roms.",
                                         "Drop a ROM here, or put it in the roms folder.");
        ui.paragraph(ae::Font::Small, g.x + g.w * 0.1f, cy + size * 1.6f, g.w * 0.8f, msg, th.muted);
    }
    if (settings.show_stats && !filming()) draw_stats();
}

void App::draw_glass(const SDL_FRect& s) {
    const float radius = s.w * 0.07f;
    const float rim = std::max(2.0f, ui.px(7));
    ui.round_fill({s.x - rim, s.y - rim, s.w + 2 * rim, s.h + 2 * rim}, radius + rim, ae::Color{10, 10, 12, 255});
    ui.round_fill({s.x - rim * 0.45f, s.y - rim * 0.45f, s.w + rim * 0.9f, s.h + rim * 0.9f}, radius + rim * 0.45f,
                  ae::Color{46, 48, 56, 255});
    ui.round_fill(s, radius, ae::Color{14, 15, 18, 255});
    // The glass gets darker from its middle to its edge.
    constexpr int kSteps = 6;
    const float edge = std::min(s.w - layout.game.w, s.h - layout.game.h) * 0.5f;
    for (int i = 1; i <= kSteps; ++i) {
        const float in = edge * float(i) / float(kSteps);
        const uint8_t v = uint8_t(14 - 14 * i / kSteps);
        ui.round_fill({s.x + in, s.y + in, s.w - 2 * in, s.h - 2 * in}, std::max(0.0f, radius - in * 0.6f),
                      ae::Color{v, v, uint8_t(v + (i < kSteps ? 2 : 0)), 255});
    }
}

ae::Artwork::Options App::artwork_options() const {
    ae::Artwork::Options o;
    o.view = settings.artwork_view;
    o.hidden = split_list(settings.artwork_hidden);
    o.zoom = settings.artwork_zoom;
    o.screen_size = float(settings.artwork_screen_size) / 100.0f;
    // A wide art shown whole on a vertical screen would leave a tiny game in
    // the middle: it is framed on the game, as wide as the screen.
    if (!layout.side && o.zoom == 0)
        if (const auto* v = artwork.view(o.view)) {
            const auto all = ae::layout::extent(*v, o.hidden);
            if (all.w > all.h) o.zoom = 2;
        }
    o.margin = float(settings.artwork_margin) / 100.0f;
    o.fill_sides = settings.artwork_fill_sides;
    o.port = dip_port();
    o.output = [b = board](const std::string& name) { return b->output(name); };
    return o;
}

void App::draw_artwork() {
    const ae::Theme& th = ui.th();
    const SDL_FRect region = layout.region, saved = layout.game;
    ui.fill(region, ae::Color{0, 0, 0, 255});
    ae::Artwork::Options o = artwork_options();
    const bool alive = step_shollow_bezel(o), works = step_gorf_bezel(o), hops = step_dkong_bezel(o), plays = step_berzerk_bezel(o), flies = step_lander_bezel(o), burns = step_phoenix_bezel(o), swarms = step_galaga_bezel(o), turns = step_galaxian_bezel(o), pilots = step_mooncrst_bezel(), drives = step_astdelux_bezel(o), plays_along = step_pacman_bezel(o), scrambles = step_scramble_bezel(o);
    SDL_FRect shown = saved;
    artwork.draw(renderer, region, o, [&](const SDL_FRect& s) {
        layout.game = s;
        shown = s;
        artwork_screen = true;
        draw_game_texture();
        artwork_screen = false;
    });
    if (alive) draw_shollow_bezel(region);
    if (works) draw_gorf_bezel(region);
    if (plays) draw_berzerk_bezel(region, o);
    if (hops) draw_dkong_bezel(region, o.shift);
    if (flies) draw_lander_bezel(region, o);
    if (burns) draw_phoenix_bezel(region);
    if (swarms) draw_galaga_bezel(region);
    if (turns) draw_galaxian_bezel(region);
    if (pilots) draw_mooncrst_bezel(region);
    if (drives) draw_astdelux_bezel(region, shown, o);
    if (plays_along) draw_pacman_bezel(region);
    if (scrambles) draw_scramble_bezel(region, o);
    draw_bezel_walls(region, o);
    draw_corridor_glow(region, o);
    draw_web_alarm(region, o);
    draw_bezel_spider(region, o);
    draw_bezel_frog(region, o);
    const bool plate = draw_stage_plate(region);
    draw_spill(shown, region);
    draw_shield_gauge(shown, region);
    draw_robot_counter(shown, region);
    if (!plate) draw_stage_counter(shown, region);
    draw_hammer_gauge(shown, region);
    bool preview = in_menu && !stack.empty() && (stack.back() == Page::Crt || stack.back() == Page::Artwork);
    const bool halted = paused && !replaying();
    if ((in_menu || halted) && !preview) ui.fill(region, ae::Color{0, 0, 0, 110});
    if (pause_title_shown())
        ui.text_shadowed(ae::Font::Title, shown.x + shown.w / 2,
                         shown.y + shown.h / 2 - ui.line_height(ae::Font::Title) / 2, ui.label(T("Pause", "Pause")), th.title,
                         th.title_shadow, ui.px(3), ae::Align::Center);
    draw_time_badge(shown);
    draw_replay_bar(shown);
    // The bezel takes the theme's corners (outside them, the window is black).
    const float cut = bezel_corner();
    ui.mask_corners(region, cut, ae::Color{0, 0, 0, 255});
    draw_bezel_frame(region, cut);
    if (settings.show_stats && !filming()) draw_stats();
    layout.game = saved;
}

App::GaugeSpot App::gauge_spot(const SDL_FRect& g, const SDL_FRect& bounds) const {
    if (layout.side) {
        const float right = std::min(bounds.x + bounds.w, g.x + g.w / 2 + g.h * 8.0f / 9.0f);
        const float band = right - (g.x + g.w);
        return {g.x + g.w + band / 2, band, g.y, g.h};
    }
    // A vertical screen has no room beside the game, but some under it.
    const float gap = ui.px(18), y = g.y + g.h + gap;
    const float h = std::max(0.0f, bounds.y + bounds.h - gap - y);
    return {g.x + g.w / 2, h * 0.6f, y, h};
}

void App::draw_shield_gauge(const SDL_FRect& g, const SDL_FRect& bounds) {
    if (!astdelux() || !settings.ast_gauge || !seen_board->game_running()) return;
    const auto& ast = static_cast<const ae::AsteroidsDeluxe&>(*seen_board);
    const float target = ast.shield_energy();
    gauge_shown += (target - gauge_shown) * 0.2f;
    if (std::fabs(target - gauge_shown) < 0.002f) gauge_shown = target;
    const GaugeSpot spot = gauge_spot(g, bounds);
    const float band = spot.band;
    if (band < ui.px(26)) return;
    const float w = std::clamp(band * 0.22f, ui.px(12), ui.px(34));
    const float cx = spot.cx, h = spot.h * 0.5f, top = spot.y + (spot.h - h) / 2 - w * 0.6f;
    const float t = std::max(1.0f, ui.px(2)), rail = w / 2 + ui.px(6);
    const ae::Color white{235, 235, 235, 255}, orange{255, 92, 28, 255}, dim{62, 22, 8, 255};
    const ae::Color cyan{143, 216, 255, 255}, red{255, 48, 40, 255};
    const double now = seconds();
    const bool up = ast.shield_on();
    const float pulse = 0.5f + 0.5f * float(std::sin(now * 1.6 * 6.2831853));
    // A dark backing, so it reads on any art.
    ui.fill({cx - rail - ui.px(10), top - w * 1.4f, 2 * (rail + ui.px(10)), h + w * 3.6f}, ae::Color{0, 0, 0, 200});
    // The rails and, above, three bars across, as on the bezel.
    ui.fill({cx - rail - t, top - w * 0.9f, t, h + w * 1.1f}, white);
    ui.fill({cx + rail, top - w * 0.9f, t, h + w * 1.1f}, white);
    for (int k = 0; k < 3; ++k)
        ui.fill({cx - rail - ui.px(8), top - w * 0.9f - float(k) * ui.px(6) - t, 2 * rail + ui.px(16), t}, white);
    // The lights, bottom up: one per twentieth of the energy.
    constexpr int kLights = 20;
    const float gap = std::max(1.0f, ui.px(3)), lh = (h - gap * (kLights - 1)) / kLights;
    const float lit = gauge_shown * kLights;
    const bool low = target < 0.2f && target > 0.0f;
    const bool blink = low && std::fmod(now * 3.0, 1.0) < 0.5;
    for (int i = 0; i < kLights; ++i) {
        const SDL_FRect r{cx - w / 2, top + h - float(i + 1) * lh - float(i) * gap, w, lh};
        ui.fill(r, dim);
        const float k = std::clamp(lit - float(i), 0.0f, 1.0f);
        if (k <= 0.0f) continue;
        ae::Color c = low ? (blink ? red : orange) : orange;
        if (up) c = ae::Color{255, uint8_t(92 + 70 * pulse), uint8_t(28 + 60 * pulse), 255};
        ui.fill(r, c.alpha(k));
    }
    if (up) {
        const float m = ui.px(4);
        ui.outline({cx - w / 2 - m, top - m, w + 2 * m, h + 2 * m}, cyan.alpha(0.35f + 0.6f * pulse), t);
    }
    // Under it, the shield's sign in an orange box, as the bezel's signs.
    const float box = w + ui.px(10), by = top + h + w * 0.7f;
    ui.outline({cx - box / 2, by, box, box}, orange, std::max(1.0f, ui.px(3)));
    auto octagon = [&](float r, ae::Color c) {
        SDL_FPoint p[8];
        for (int i = 0; i < 8; ++i) {
            const float a = 6.2831853f * (float(i) + 0.5f) / 8.0f;
            p[i] = {cx + r * std::cos(a), by + box / 2 + r * std::sin(a)};
        }
        ui.polygon(p, 8, c);
    };
    octagon(box * 0.36f, up ? cyan : orange);
    octagon(box * 0.36f - std::max(1.0f, ui.px(3)), ae::Color{0, 0, 0, 255});
    const float s = box * 0.14f, sy = by + box / 2;
    ui.triangle({cx + s * 1.3f, sy}, {cx - s, sy - s * 0.9f}, {cx - s, sy + s * 0.9f}, up ? cyan : orange);
}

void App::draw_robot_counter(const SDL_FRect& g, const SDL_FRect& bounds) {
    if (!berzerk() || !settings.bz_counter) return;
    const bool on = seen_board->game_running() && bz_fx.room_known();
    if (on) {
        if (bz_fx.robots_left() == 0 && counter_left > 0) bonus_since = seconds();
        counter_left = bz_fx.robots_left();
        counter_total = bz_fx.room_robots();
        counter_colour = bz_fx.robot_colour();
    } else if (!seen_board->game_running()) {
        counter_total = 0;
    }
    counter_shown += ((on ? 1.0f : 0.0f) - counter_shown) * 0.15f;
    if (std::fabs((on ? 1.0f : 0.0f) - counter_shown) < 0.01f) counter_shown = on ? 1.0f : 0.0f;
    if (counter_shown <= 0.0f || counter_total <= 0) return;
    const GaugeSpot spot = gauge_spot(g, bounds);
    const float band = spot.band;
    if (band < ui.px(40)) return;
    const auto& bz = static_cast<const ae::Berzerk&>(*seen_board);
    const std::vector<uint8_t> picture = ae::BerzerkFx::robot_picture(bz);
    const float k = counter_shown;
    const float cx = spot.cx;
    // Two columns beside the game, a wide and low panel under it.
    const int cols = layout.side ? 2 : 6;
    const float panel_w = layout.side ? std::min(band * 0.78f, ui.px(190)) : std::min(bounds.w * 0.8f, ui.px(420));
    const int rows_n = (counter_total + cols - 1) / cols;
    const float gap = std::min(panel_w * 0.10f, ui.px(19));
    const float cell = std::max(1.0f, std::floor((panel_w - gap * float(cols + 1)) / float(cols * 8)));
    const float icon_w = cell * 8, icon_h = cell * 11;
    const float label_h = ui.line_height(ae::Font::Small);
    const float score_h = ui.line_height(ae::Font::Heading);
    const float grid_h = float(rows_n) * icon_h + float(rows_n - 1) * gap * 0.7f;
    const float panel_h = gap + label_h + gap * 0.6f + grid_h + gap * 1.2f + label_h + score_h + gap;
    const float top = spot.y + (spot.h - panel_h) / 2;
    const ae::Theme& th = ui.th();
    ui.fill({cx - panel_w / 2, top, panel_w, panel_h}, ae::Color{0, 0, 0, uint8_t(255 * k)});
    ui.outline({cx - panel_w / 2, top, panel_w, panel_h}, ae::Color{0x20, 0x30, 0xA0, 255}.alpha(k),
               std::max(1.0f, ui.px(2)));
    float y = top + gap;
    ui.text(ae::Font::Small, cx, y, ui.label(T("Robots", "Robots")), th.text.alpha(k), ae::Align::Center);
    y += label_h + gap * 0.6f;
    // The robots, lit while they stand.
    // (at full brightness: some levels' robots are dark)
    const int cr = int((counter_colour >> 16) & 255), cg = int((counter_colour >> 8) & 255), cb = int(counter_colour & 255);
    const int cm = std::max({cr, cg, cb, 1});
    const ae::Color lit{uint8_t(cr * 235 / cm), uint8_t(cg * 235 / cm), uint8_t(cb * 235 / cm), 255};
    const ae::Color dark{48, 48, 58, 255};
    std::array<std::string, 11> rows;
    std::array<const char*, 11> ptrs{};
    for (int j = 0; j < 11; ++j) {
        const uint8_t bits = picture.size() == 11 ? picture[size_t(j)] : uint8_t(j == 0 || j == 10 ? 0x3C : 0x7E);
        for (int i = 0; i < 8; ++i) rows[size_t(j)] += (bits & (0x80 >> i)) ? 'X' : '.';
        ptrs[size_t(j)] = rows[size_t(j)].c_str();
    }
    const float grid_w = float(cols) * icon_w + float(cols - 1) * gap;
    for (int n = 0; n < counter_total; ++n) {
        const int col = n % cols, row = n / cols;
        const float x = cx - grid_w / 2 + float(col) * (icon_w + gap);
        const float iy = y + float(row) * (icon_h + gap * 0.7f);
        ui.pixels(ptrs.data(), 11, x, iy, cell, (n < counter_left ? lit : dark).alpha(k));
    }
    y += grid_h + gap * 1.2f;
    // The bonus: dim until earned, then lit (a pulse for a moment).
    const bool earned = counter_left == 0;
    const double since = earned && bonus_since >= 0.0 ? seconds() - bonus_since : 99.0;
    const float pulse = since < 2.0 ? 0.5f + 0.5f * float(std::cos(since * 2.0 * 6.2831853)) : 1.0f;
    const ae::Color gold{255, 214, 72, 255};
    const ae::Color bonus_c = earned ? gold.alpha(k * (0.55f + 0.45f * pulse)) : ae::Color{90, 90, 100, 255}.alpha(k);
    ui.text(ae::Font::Small, cx, y, ui.label(T("Bonus", "Bonus")), bonus_c, ae::Align::Center);
    y += label_h;
    ui.text(ae::Font::Heading, cx, y, std::to_string(counter_total * ae::BerzerkFx::kRobotPoints), bonus_c,
            ae::Align::Center);
}

float App::step_stage_counter() {
    const bool on = seen_board->game_running();
    if (on) stage_states = static_cast<const ae::Galaxian&>(*seen_board).rocket_stage_states();
    stages_shown += ((on ? 1.0f : 0.0f) - stages_shown) * 0.15f;
    if (std::fabs((on ? 1.0f : 0.0f) - stages_shown) < 0.01f) stages_shown = on ? 1.0f : 0.0f;
    return stages_shown;
}

std::array<ae::StagePlate::Dots, 3> App::stage_pictures() const {
    const auto& mc = static_cast<const ae::Galaxian&>(*seen_board);
    // The stages' pictures (sprites, as when they fly in or dock): I alone,
    // II and III each two halves, left then right.
    struct Part {
        int code, dx;
    };
    static const std::array<std::array<Part, 2>, 3> kParts = {{{{{0x10, 8}, {-1, 0}}}, {{{0x12, 0}, {0x11, 16}}}, {{{0x14, 0}, {0x13, 16}}}}};
    static const std::array<int, 3> kColours = {3, 4, 5};
    std::array<ae::StagePlate::Dots, 3> out;
    for (size_t k = 0; k < 3; ++k) {
        std::array<uint32_t, 32 * 16> pic;
        pic.fill(ae::Galaxian::kClear);
        int x0 = 32, y0 = 16, x1 = -1, y1 = -1;
        for (const Part& part : kParts[k]) {
            if (part.code < 0) continue;
            const auto sp = mc.sprite_picture(part.code, kColours[k]);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) {
                    const uint32_t v = sp[size_t(y * 16 + x)];
                    if (v == ae::Galaxian::kClear) continue;
                    pic[size_t(y * 32 + x + part.dx)] = v;
                    x0 = std::min(x0, x + part.dx);
                    x1 = std::max(x1, x + part.dx);
                    y0 = std::min(y0, y);
                    y1 = std::max(y1, y);
                }
        }
        if (x1 < 0) continue;
        ae::StagePlate::Dots& d = out[k];
        d.w = x1 - x0 + 1;
        d.h = y1 - y0 + 1;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const uint32_t v = pic[size_t(y * 32 + x)];
                d.rgb.push_back(v == ae::Galaxian::kClear ? ae::StagePlate::kNone : v & 0xFFFFFFu);
            }
    }
    return out;
}

void App::release_stage_plate() {
    for (PlateLayer& l : plate_layers) {
        if (l.texture) SDL_DestroyTexture(l.texture);
        l.texture = nullptr;
    }
    plate_scale = plate_wanted = 0.0f;
}

bool App::cockpit_view() const {
    if (!mooncrst() || settings.artwork_view != "Moon_Cresta_21:9") return false;
    const auto* view = artwork.view(settings.artwork_view);
    if (!view || artwork.placing().scale <= 0.0f) return false;
    const auto all = ae::layout::extent(*view, {});
    return std::fabs(all.w - ae::StagePlate::kBezelWidth) <= 1.0f && std::fabs(all.h - ae::StagePlate::kBezelHeight) <= 1.0f;
}

bool App::draw_stage_plate(const SDL_FRect& region) {
    using Plate = ae::StagePlate;
    if (!settings.mc_counter || !cockpit_view()) return false;
    const auto& at = artwork.placing();
    // What the window shows of the bezel once the side panel is away; now,
    // when that panel stays.
    const bool leaves = settings.menu_autohide || filming();
    const float kw = leaves ? at.scale * layout.h / region.h : at.scale;
    const float middle = (region.x + region.w / 2 - at.origin.x) / at.scale;
    const float seen = middle + (leaves ? layout.w : region.w) / 2 / kw;
    const float low = (region.y + region.h - at.origin.y) / at.scale;
    const bool narrow = seen < Plate::right(false) + 3.0f;
    if (seen < Plate::right(narrow) + 1.0f || low < Plate::kBottom) return false;
    const float lit = step_stage_counter();

    // The pictures are made again for another size, once it holds still (the
    // side panel slides), and for another language.
    const std::string label = T("Fusée", "Rocket");
    const bool none = !plate_layers[0].texture, other = narrow != plate_narrow || label != plate_label;
    if (none || other || (at.scale != plate_scale && at.scale == plate_wanted)) {
        release_stage_plate();
        const Plate plate(at.scale, narrow, stage_pictures());
        auto make = [&](size_t i, const Plate::Picture& p) {
            PlateLayer& l = plate_layers[i];
            l.rect = {float(p.x), float(p.y), float(p.w), float(p.h)};
            l.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, p.w, p.h);
            if (!l.texture) return;
            SDL_UpdateTexture(l.texture, nullptr, p.argb.data(), p.w * int(sizeof(uint32_t)));
            SDL_SetTextureBlendMode(l.texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
            SDL_SetTextureScaleMode(l.texture, SDL_SCALEMODE_LINEAR);
        };
        make(0, plate.base(label));
        make(1, plate.edge());
        for (int s = 0; s < 3; ++s)
            for (int look = 0; look < 3; ++look) make(size_t(2 + s * 3 + look), plate.stage(s, Plate::Look(look)));
        plate_scale = at.scale;
        plate_narrow = narrow;
        plate_label = label;
    }
    plate_wanted = at.scale;
    if (!plate_layers[0].texture) return false;

    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    const float grown = at.scale / plate_scale;
    auto lay = [&](size_t i, float amount) {
        const PlateLayer& l = plate_layers[i];
        if (!l.texture || amount <= 0.0f) return;
        SDL_SetTextureColorModFloat(l.texture, amount, amount, amount); // premultiplied
        SDL_SetTextureAlphaModFloat(l.texture, amount);
        const SDL_FRect to{std::round(at.origin.x) + l.rect.x * grown, std::round(at.origin.y) + l.rect.y * grown, l.rect.w * grown,
                           l.rect.h * grown};
        SDL_RenderTexture(renderer, l.texture, nullptr, &to);
    };
    lay(0, 1.0f);
    for (size_t s = 0; s < 3; ++s) {
        const auto state = stage_states[s];
        const auto look = state == ae::Galaxian::RocketStage::InPlay ? Plate::Look::Docked
                          : state == ae::Galaxian::RocketStage::Lost ? Plate::Look::Lost
                                                                     : Plate::Look::Waiting;
        lay(2 + s * 3 + size_t(look), lit);
    }
    // The screen's edge is lit for two seconds after a docking.
    const int since = static_cast<const ae::Galaxian&>(*seen_board).frames_since_docking();
    if (since >= 0 && since < 120) lay(1, lit * (0.5f + 0.5f * float(std::cos(double(since) / 60.0 * 2.0 * 6.2831853))));
    SDL_SetRenderClipRect(renderer, nullptr);
    return true;
}

// The 21:9 bezel supplied for Spiders is there, not another drawing under its name.
bool App::spiders_corridor(const ae::Artwork::Options& o) const {
    if (!spiders() || o.view != "Spiders_21:9") return false;
    const auto* view = artwork.view(o.view);
    if (!view) return false;
    const auto all = ae::layout::extent(*view, {});
    return std::fabs(all.w - 8684.0f) <= 1.0f && std::fabs(all.h - 3722.0f) <= 1.0f;
}

// Spiders: the bezel's inner red panels, round the screen, light up and beat
// when the web is nearly closed (that ends the game, whatever the ships left).
void App::draw_web_alarm(const SDL_FRect& region, const ae::Artwork::Options& o) {
    if (!settings.sp_web_alert || !spiders_corridor(o)) return;
    // Nothing but them, black and the recess, which takes their reflection.
    artwork.light(renderer, region, o, {2818, 421, 3052, 3059}, 1.9f * web_alarm.light(), {1.0f, 0.4f, 0.35f});
}

// Spiders: the explosions light the walls in relief round the screen, the
// nearest most.
void App::draw_corridor_glow(const SDL_FRect& region, const ae::Artwork::Options& o) {
    if (!spiders_corridor(o)) return;
    const auto glows = spiders_fx.glows(display_time());
    if (glows.empty()) return;
    const ae::layout::Rect glass = artwork.view(o.view)->screen;
    artwork.light(renderer, region, o, {2512, 112, 3660, 3534}, 40, 40, [&](float x, float y) {
        auto c = ae::SpidersFx::lit(glows, (x - glass.x) * float(pic_w()) / glass.w, (y - glass.y) * float(pic_h()) / glass.h);
        for (float& v : c) v = std::min(2.0f, 3.0f * v);
        return c;
    });
}

void App::draw_stage_counter(const SDL_FRect& g, const SDL_FRect& bounds) {
    if (!mooncrst() || !settings.mc_counter) return;
    const auto& mc = static_cast<const ae::Galaxian&>(*seen_board);
    if (step_stage_counter() <= 0.0f) return;
    const GaugeSpot spot = gauge_spot(g, bounds);
    const float band = spot.band;
    if (band < ui.px(40)) return;
    const auto pics = stage_pictures();
    const float k = stages_shown;
    const float cx = spot.cx;
    const float panel_w = std::min(band * 0.78f, ui.px(190));
    const float gap = panel_w * 0.10f;
    const float cell = std::max(1.0f, std::floor((panel_w - 2 * gap) / 32.0f));
    const float label_h = ui.line_height(ae::Font::Small), count_h = ui.line_height(ae::Font::Heading);
    float pics_h = 0.0f;
    for (const auto& pic : pics) pics_h += float(pic.h) * cell;
    pics_h += 2.0f * gap * 0.8f;
    const float panel_h = gap + label_h + gap * 0.8f + pics_h + gap + count_h + gap;
    const float top = spot.y + (spot.h - panel_h) / 2;
    const ae::Theme& th = ui.th();
    // A glow around the panel for two seconds after a docking.
    const int since = mc.frames_since_docking();
    const float glow = since >= 0 && since < 120 ? 0.5f + 0.5f * float(std::cos(double(since) / 60.0 * 2.0 * 6.2831853)) : 0.0f;
    ui.fill({cx - panel_w / 2, top, panel_w, panel_h}, ae::Color{0, 0, 0, uint8_t(255 * k)});
    const ae::Color edge = since >= 0 && since < 120 ? ae::Color{150, 225, 255, 255}.alpha(k * (0.4f + 0.6f * glow))
                                                      : ae::Color{0x20, 0x30, 0xA0, 255}.alpha(k);
    ui.outline({cx - panel_w / 2, top, panel_w, panel_h}, edge, std::max(1.0f, ui.px(2)));
    float y = top + gap;
    ui.text(ae::Font::Small, cx, y, ui.label(T("Fusée", "Rocket")), th.text.alpha(k), ae::Align::Center);
    y += label_h + gap * 0.8f;
    // Stage I on top, II, then III: in play in colour; to come dim; lost dark.
    int docked = 0;
    for (int s = 0; s < 3; ++s) {
        const bool in = stage_states[size_t(s)] == ae::Galaxian::RocketStage::InPlay;
        const bool lost = stage_states[size_t(s)] == ae::Galaxian::RocketStage::Lost;
        docked += in;
        const auto& pic = pics[size_t(s)];
        const float x0 = cx - std::ceil(float(pic.w) / 2.0f) * cell;
        for (int py = 0; py < pic.h; ++py)
            for (int px = 0; px < pic.w; ++px) {
                const uint32_t v = pic.rgb[size_t(py * pic.w + px)];
                if (v == ae::StagePlate::kNone) continue;
                ae::Color c{uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v), 255};
                if (lost) c = ae::Color{44, 44, 54, 255};
                else if (!in) c = c.alpha(0.32f);
                ui.fill({x0 + float(px) * cell, y + float(py) * cell, cell, cell}, c.alpha(k));
            }
        y += float(pic.h) * cell + gap * 0.8f;
    }
    y += gap * 0.2f;
    ui.text(ae::Font::Heading, cx, y, std::to_string(docked) + " / 3", ae::Color{255, 214, 72, 255}.alpha(k), ae::Align::Center);
}

void App::draw_hammer_gauge(const SDL_FRect& g, const SDL_FRect& bounds) {
    if (!dkong() || !settings.dk_gauge) return;
    auto& dk = static_cast<ae::DonkeyKong&>(*seen_board);
    const float left = seen_board->game_running() ? float(dk.hammer_left()) : 0.0f;
    if (left > 0.0f) hammer_level = left;
    const float seen = left > 0.0f ? 1.0f : 0.0f;
    hammer_shown += (seen - hammer_shown) * 0.18f;
    if (std::fabs(seen - hammer_shown) < 0.01f) hammer_shown = seen;
    if (hammer_shown <= 0.0f) return;
    const GaugeSpot spot = gauge_spot(g, bounds);
    const float band = spot.band;
    if (band < ui.px(40)) return;
    const float k = hammer_shown, cx = spot.cx;
    const float panel_w = std::min(band * 0.62f, ui.px(130)), gap = panel_w * 0.12f;
    // The hammer's own picture (12 x 8 dots of it), the bar, the seconds.
    const float cell = std::max(1.0f, std::floor((panel_w - 2 * gap) / 12.0f));
    const float label_h = ui.line_height(ae::Font::Small), count_h = ui.line_height(ae::Font::Heading);
    const float bar_h = spot.h * 0.30f, bar_w = panel_w * 0.34f, picture_h = 9.0f * cell;
    const float panel_h = gap + label_h + gap * 0.6f + picture_h + gap + bar_h + gap * 0.6f + count_h + gap * 0.6f;
    const float top = spot.y + (spot.h - panel_h) / 2;
    const ae::Theme& th = ui.th();
    const double seconds_left = double(hammer_level) * ae::DonkeyKong::kHammerFrames / ae::DonkeyKong::kRefreshHz;
    const bool low = seconds_left < 2.0 && left > 0.0f;
    const float blink = low ? 0.5f + 0.5f * float(std::cos(seconds_left * 4.0 * 6.2831853)) : 1.0f;
    // Yellow, then orange, then red.
    const float warm = std::clamp((hammer_level - 0.25f) / 0.45f, 0.0f, 1.0f);
    const ae::Color colour{255, uint8_t(60 + 154 * warm), uint8_t(40 + 32 * warm), 255};
    ui.fill({cx - panel_w / 2, top, panel_w, panel_h}, ae::Color{0, 0, 0, 255}.alpha(k));
    ui.outline({cx - panel_w / 2, top, panel_w, panel_h}, (low ? colour.alpha(0.35f + 0.65f * blink) : ae::Color{0x20, 0x30, 0xA0, 255}).alpha(k * (low ? 0.35f + 0.65f * blink : 1.0f)),
               std::max(1.0f, ui.px(2)));
    float y = top + gap;
    ui.text(ae::Font::Small, cx, y, ui.label(T("Marteau", "Hammer")), th.text.alpha(k), ae::Align::Center);
    y += label_h + gap * 0.6f;
    constexpr uint32_t kNone = 0x01000000u;
    const uint8_t sprite[4] = {100, 0x1E, 0x07, 100};
    std::array<uint32_t, 256> picture;
    dk.sprite_upright(sprite, picture.data(), kNone);
    for (int py = 6; py < 15; ++py)
        for (int px = 2; px < 14; ++px) {
            const uint32_t v = picture[size_t(py * 16 + px)];
            if (v == kNone) continue;
            ui.fill({cx + (float(px) - 8.5f) * cell, y + float(py - 6) * cell, cell, cell},
                    ae::Color{uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v), 255}.alpha(k));
        }
    y += picture_h + gap;
    const float line = std::max(1.0f, ui.px(2));
    ui.outline({cx - bar_w / 2 - 2 * line, y - 2 * line, bar_w + 4 * line, bar_h + 4 * line}, th.text.alpha(k * 0.8f), line);
    ui.fill({cx - bar_w / 2, y, bar_w, bar_h}, ae::Color{40, 26, 14, 255}.alpha(k));
    const float full = bar_h * hammer_level;
    ui.fill({cx - bar_w / 2, y + bar_h - full, bar_w, full}, colour.alpha(k * (0.4f + 0.6f * blink)));
    y += bar_h + gap * 0.6f;
    ui.text(ae::Font::Heading, cx, y, std::to_string(int(std::ceil(seconds_left))) + " s", colour.alpha(k), ae::Align::Center);
}

float App::bezel_corner() const { return ui.px(ui.th().shape.panel_corner * 1.5f); }

void App::draw_bezel_frame(const SDL_FRect& r, float cut) {
    const ae::Theme& th = ui.th();
    const float t = std::max(1.0f, ui.px(th.shape.border));
    const ae::Frame frame = th.shape.panel_frame;
    if (frame == ae::Frame::Brackets) ui.frame_shape(r, cut, th.accent, t, frame, ui.px(34));
    else if (cut > 0.0f) ui.frame_shape(r, cut, th.panel_border, t, ae::Frame::Line, 0.0f);
}

void App::draw_sky(const SDL_FRect& g) {
    const uint64_t now = clock_ns();
    const double dt = sky_ticks && !paused && !in_menu ? double(now - sky_ticks) / 1e9 : 0.0;
    sky_ticks = now;
    if (galaga()) {
        const auto& gg = static_cast<const ae::Galaga&>(*seen_board);
        if (!gg.stars_on()) return;
        // The game's stars move a whole pixel per frame at most speeds:
        // glide between the last two frames like the sprites.
        double scroll = double(gg.star_scroll());
        if (interpolating()) scroll -= double(gg.last_star_step()) * (1.0 - frame_alpha);
        sky.set_time(scroll / ae::ParallaxStars::kReferenceHz);
        if (const auto x = gg.fighter_place()) galaga_ship = *x;
        sky.steer(galaga_ship, std::min(dt, 0.1));
    } else {
        const auto& gal = static_cast<const ae::Galaxian&>(*seen_board);
        if (!gal.stars_on()) return;
        sky.set_time(display_time() / ae::Galaxian::kRefreshHz);
        sky.steer(gal.sound_places().ship, std::min(dt, 0.1));
    }
    const int w = std::max(1, int(std::lround(g.w))), h = std::max(1, int(std::lround(g.h)));
    if (!sky_texture || w != sky_w || h != sky_h) {
        if (sky_texture) SDL_DestroyTexture(sky_texture);
        sky_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        sky_w = w;
        sky_h = h;
        if (!sky_texture) return;
        SDL_SetTextureScaleMode(sky_texture, SDL_SCALEMODE_NEAREST);
    }
    int out_w = 0, out_h = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &out_w, &out_h);
    sky_pixels.resize(size_t(w) * size_t(h));
    sky.render(sky_pixels.data(), w, h, ae::ParallaxStars::texel_scale(out_h));
    SDL_UpdateTexture(sky_texture, nullptr, sky_pixels.data(), w * int(sizeof(uint32_t)));
    SDL_SetTextureBlendMode(sky_texture, SDL_BLENDMODE_NONE);
    const SDL_FRect dst{std::round(g.x), std::round(g.y), float(w), float(h)};
    SDL_RenderTexture(renderer, sky_texture, nullptr, &dst);
}

ae::CrtParams App::crt_params() const {
    ae::CrtParams p;
    p.scanlines = settings.crt_scanlines;
    p.mask = settings.crt_mask;
    p.glow = settings.crt_glow;
    p.curve = settings.crt_curve;
    p.vignette = settings.crt_vignette;
    p.additive = game_added();
    if (vector_texture) {
        p.scanlines = p.mask = p.glow = 0;
        p.factor = 1;
    } else if (pic_h() > 400) {
        p.fineness = 2; // Satan's Hollow: a line for each would be too thin to be seen
    }
    return p;
}

void App::draw_game_texture() {
    const SDL_FRect& g = layout.game;
    if (const ae::VectorList* lines = vector_lines()) {
        // Redrawn when the picture's size on the screen changes.
        const int w = std::max(1, int(std::lround(g.w))), h = std::max(1, int(std::lround(g.h)));
        if (w != vec_target_w || h != vec_target_h) {
            vec_target_w = w;
            vec_target_h = h;
            upload_vector_frame(*lines);
        }
        if (!texture) return;
        if (!settings.crt) {
            SDL_SetTextureBlendMode(texture, game_added() ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_NONE);
            SDL_RenderTexture(renderer, texture, nullptr, &g);
            return;
        }
        // The CRT look of a vector monitor: the texture is already at
        // the picture's size on the screen; only the curve and vignette.
        crt.draw(renderer, texture, vec_tex_w, vec_tex_h, g, crt_params());
        return;
    }
    if (parallax_sky()) draw_sky(g);
    if (settings.crt) {
        crt.draw(renderer, texture, pic_w(), pic_h(), g, crt_params());
        return;
    }
    const SDL_BlendMode over = game_added() ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_NONE;
    SDL_SetTextureBlendMode(texture, over);
    const int tw = pic_w() * texture_factor, th = pic_h() * texture_factor;
    float scale = g.w / float(tw);
    bool integer = std::fabs(scale - std::round(scale)) < 0.01f;
    if (integer || scale < 1.0f) {
        SDL_RenderTexture(renderer, texture, nullptr, &g);
        return;
    }
    // Sharp scaling: nearest to the next integer size, then smooth down.
    int k = std::clamp(int(std::ceil(scale)), 1, 8);
    if (!upscaled || upscaled_w != tw * k || upscaled_h != th * k) {
        if (upscaled) SDL_DestroyTexture(upscaled);
        upscaled = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, tw * k, th * k);
        if (upscaled) SDL_SetTextureScaleMode(upscaled, SDL_SCALEMODE_LINEAR);
        upscaled_w = tw * k;
        upscaled_h = th * k;
    }
    if (!upscaled) {
        SDL_RenderTexture(renderer, texture, nullptr, &g);
        return;
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    SDL_Texture* const out = SDL_GetRenderTarget(renderer); // the canvas of a vertical screen
    SDL_SetRenderTarget(renderer, upscaled);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    SDL_SetRenderTarget(renderer, out);
    SDL_SetTextureScaleMode(texture, texture_linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(upscaled, over);
    SDL_RenderTexture(renderer, upscaled, nullptr, &g);
}

// The explosions going on around the game's picture g, over its frame, within
// bounds. The picture has its own part already.
void App::draw_spill(const SDL_FRect& g, const SDL_FRect& bounds, uint8_t bright) {
    if (spill_box.empty() || !spill_texture) return;
    const float m = float(spill_margin * spill_factor), w = float(spill_w), h = float(spill_h), sx = g.w / w, sy = g.h / h;
    SDL_SetTextureColorMod(spill_texture, bright, bright, bright);
    SDL_Rect clip_before{};
    const bool clipped = SDL_RenderClipEnabled(renderer);
    if (clipped) SDL_GetRenderClipRect(renderer, &clip_before);
    const SDL_Rect clip{int(bounds.x), int(bounds.y), int(std::ceil(bounds.w)), int(std::ceil(bounds.h))};
    SDL_SetRenderClipRect(renderer, &clip);
    const auto& b = spill_box;
    if (settings.crt) { // the picture's lines and curve go on
        SDL_SetTextureColorMod(spill_texture, 255, 255, 255);
        const SDL_Rect box{b.x0 + int(m), b.y0 + int(m), b.width(), b.height()};
        if (crt.draw_around(renderer, spill_texture, box, spill_margin, spill_factor, g, float(bright) / 255.0f, crt_params())) {
            SDL_SetRenderClipRect(renderer, clipped ? &clip_before : nullptr);
            return;
        }
    }
    auto part = [&](float x0, float y0, float x1, float y1) {
        x0 = std::max(x0, float(b.x0) + 0.5f);
        y0 = std::max(y0, float(b.y0) + 0.5f);
        x1 = std::min(x1, float(b.x1) - 0.5f);
        y1 = std::min(y1, float(b.y1) - 0.5f);
        if (x1 <= x0 || y1 <= y0) return;
        const SDL_FRect from{x0 + m, y0 + m, x1 - x0, y1 - y0};
        const SDL_FRect to{g.x + x0 * sx, g.y + y0 * sy, (x1 - x0) * sx, (y1 - y0) * sy};
        SDL_RenderTexture(renderer, spill_texture, &from, &to);
    };
    part(-m, -m, 0, h + m); // left, right, above, below
    part(w, -m, w + m, h + m);
    part(0, -m, w, 0);
    part(0, h, w, h + m);
    SDL_SetRenderClipRect(renderer, clipped ? &clip_before : nullptr);
}

void App::draw_stats() {
    const ae::Theme& th = ui.th();
    const float m = ui.px(22);
    float lh = ui.line_height(ae::Font::Small);
    float x = (layout.side && settings.menu_left ? layout.panel.x + layout.panel.w + m : 0) + ui.px(8);
    float y = ui.px(8);
    if (settings.show_stats == 1) {
        char fps[32];
        SDL_snprintf(fps, sizeof fps, "%d fps", perf.draws_per_s);
        ui.fill({x - ui.px(4), y - ui.px(2), ui.measure(ae::Font::Small, fps).x + ui.px(8), lh + ui.px(4)},
                ae::Color{0, 0, 0, 170});
        ui.text(ae::Font::Small, x, y, fps, th.text);
        return;
    }
    char lines[5][112];
    SDL_snprintf(lines[0], sizeof lines[0], "%.2f Hz %s, %s", double(pacer.refresh),
                 pacer.locked ? T("calé écran", "locked") : T("minuterie", "timer"), renderer_name.c_str());
    SDL_snprintf(lines[1], sizeof lines[1], T("jeu %.2f/s, audio %d ms", "game %.2f/s, audio %d ms"),
                 measured_fps, audio.queued_samples() * 1000 / kAudioRate);
    SDL_snprintf(lines[2], sizeof lines[2], T("délai %d ms, volume %d", "delay %d ms, volume %d"),
                 int(std::lround(late_ms)), settings.volume);
    SDL_snprintf(lines[3], sizeof lines[3],
                 T("émul %.1f, image %.1f, rendu %.1f, attente %.1f ms", "emu %.1f, picture %.1f, render %.1f, wait %.1f ms"),
                 perf.emulate_ms, perf.image_ms, perf.render_ms, perf.present_ms);
    SDL_snprintf(lines[4], sizeof lines[4], T("%d images/s, %d ratées, pire écart %.1f ms", "%d frames/s, %d missed, worst gap %.1f ms"),
                 perf.draws_per_s, perf.missed_per_s, perf.worst_ms);
    float w = 0;
    for (auto& l : lines) w = std::max(w, ui.measure(ae::Font::Small, l).x);
    ui.fill({x - ui.px(4), y - ui.px(2), w + ui.px(8), lh * 5 + ui.px(4)}, ae::Color{0, 0, 0, 170});
    for (int i = 0; i < 5; ++i) ui.text(ae::Font::Small, x, y + lh * float(i), lines[i], th.text);
}

void App::draw_time_badge(const SDL_FRect& g) {
    if (time_mode == TimeMode::Normal || !game_started || filming()) return;
    const ae::Theme& th = ui.th();
    const bool back = time_mode == TimeMode::Rewind;
    std::string word = back ? (rewind_at_start ? T("Début du retour", "Rewind limit") : T("Retour", "Rewind"))
                            : "x" + std::to_string(std::clamp(settings.fast_forward, 2, 8));
    word = ui.label(word);
    const float lh = ui.line_height(ae::Font::Heading);
    const float a = lh * 0.55f;            // arrow size
    const float tw = ui.measure(ae::Font::Heading, word).x;
    const float pad_x = ui.px(14), gap = ui.px(10);
    const float w = 2 * a + gap + tw + 2 * pad_x, h = lh + ui.px(8);
    // Under the score lines, above the invaders' starting rows.
    const float x = g.x + (g.w - w) / 2, y = g.y + g.h * 0.165f;
    ui.fill({x, y, w, h}, ae::Color{0, 0, 0, 225});
    ui.outline({x, y, w, h}, th.accent, std::max(1.0f, ui.px(2)));
    const float cy = y + h / 2;
    float ax = x + pad_x;
    const ae::Color c = th.accent;
    for (int i = 0; i < 2; ++i, ax += a) {
        if (back) ui.triangle({ax + a, cy - a / 2 * 1.2f}, {ax + a, cy + a / 2 * 1.2f}, {ax, cy}, c);
        else ui.triangle({ax, cy - a / 2 * 1.2f}, {ax, cy + a / 2 * 1.2f}, {ax + a, cy}, c);
    }
    ui.text(ae::Font::Heading, ax + gap, y + (h - lh) / 2, word, th.title);
}

} // namespace ae::app
