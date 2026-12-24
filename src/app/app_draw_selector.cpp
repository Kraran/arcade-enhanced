#include "app.h"

// Drawing (game selector): the row of pictures that glides sideways, the
// game picked zoomed in the middle, its name under it, the three buttons.

namespace ae::app {

namespace {

constexpr float kSideScale = 0.62f; // the other cards, against the middle one
constexpr float kZoomPop = 0.08f;   // what the pop adds to the middle card

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

ae::Color blend(ae::Color a, ae::Color b, float k) {
    auto m = [k](uint8_t x, uint8_t y) { return uint8_t(std::lround(float(x) + (float(y) - float(x)) * k)); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

} // namespace

void App::release_emblems() {
    for (EmblemPicture& e : emblems)
        if (e.texture) SDL_DestroyTexture(e.texture);
    emblems.clear();
    if (emblem_large) SDL_DestroyTexture(emblem_large);
    emblem_large = nullptr;
}

SDL_Texture* App::emblem_picture(int card, int w, int h) {
    if (w != emblem_w || h != emblem_h || settings.theme != emblem_theme) {
        for (EmblemPicture& e : emblems) {
            if (e.texture) SDL_DestroyTexture(e.texture);
            e.texture = nullptr;
        }
        if (emblem_large) SDL_DestroyTexture(emblem_large);
        emblem_large = nullptr;
        emblem_w = w;
        emblem_h = h;
        emblem_theme = settings.theme;
    }
    auto target = [this](int tw, int th) {
        SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, tw, th);
        if (tex) {
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
        }
        return tex;
    };
    EmblemPicture& e = emblems[size_t(card)];
    if (!e.texture) {
        e.texture = target(w, h);
        if (!e.texture) return nullptr;
        e.drawn_at = -1.0;
    }
    // Drawn at twice the size then halved: smooth edges. A 4K screen has
    // pixels small enough to do without.
    const bool large = h <= 900;
    if (large && !emblem_large) emblem_large = target(2 * w, 2 * h);
    const float k = large && emblem_large ? 2.0f : 1.0f;
    if (e.drawn_at != e.clock) {
        SDL_Texture* before = SDL_GetRenderTarget(renderer); // the canvas of a vertical screen
        if (!SDL_SetRenderTarget(renderer, k > 1.0f ? emblem_large : e.texture)) return nullptr;
        SDL_SetRenderDrawColor(renderer, 6, 10, 18, 255);
        SDL_RenderClear(renderer);
        draw_game_emblem(*ae::game_catalogue()[size_t(card)].info, {0, 0, float(w) * k, float(h) * k}, true, e.clock);
        if (k > 1.0f) {
            SDL_SetRenderTarget(renderer, e.texture);
            SDL_RenderTexture(renderer, emblem_large, nullptr, nullptr);
        }
        SDL_SetRenderTarget(renderer, before);
        e.drawn_at = e.clock;
    }
    return e.texture;
}

void App::step_selector() {
    const uint64_t now = SDL_GetTicksNS();
    const float dt = sel_step_at ? std::min(0.05f, float(now - sel_step_at) * 1e-9f) : 0.0f;
    sel_step_at = now;

    // The row: a critically damped spring, exact whatever the refresh rate.
    // It keeps its speed when the target moves on, so a held key glides.
    constexpr float kPull = 13.0f;
    const float gap = sel_pos - float(sel_target);
    const float c = sel_speed + kPull * gap, fall = std::exp(-kPull * dt);
    sel_pos = float(sel_target) + (gap + c * dt) * fall;
    sel_speed = (sel_speed - kPull * c * dt) * fall;
    if (std::abs(sel_pos - float(sel_target)) < 0.0005f && std::abs(sel_speed) < 0.01f) {
        // At rest. Back to the first turn of the loop, to keep the numbers small.
        sel_target = last_card;
        sel_pos = float(sel_target);
        sel_speed = 0.0f;
    }

    // The pop: a looser spring, which goes a little too far and comes back.
    const bool picked = sel_cursor < sel_card_count();
    const float want = picked ? smooth(1.0f - 2.0f * std::abs(sel_pos - float(sel_target))) : 0.0f;
    constexpr float kStiff = 15.0f, kDamp = 0.5f;
    for (float left = dt; left > 0.0f; left -= 0.004f) {
        const float h = std::min(left, 0.004f);
        sel_zoom_speed += (kStiff * kStiff * (want - sel_zoom) - 2.0f * kDamp * kStiff * sel_zoom_speed) * h;
        sel_zoom += sel_zoom_speed * h;
    }

    // Each scene plays as much as its card is in the middle.
    const int n = sel_card_count();
    emblems.resize(size_t(n));
    for (int i = 0; i < n; ++i) {
        float d = float(i) - sel_pos;
        d -= float(n) * std::round(d / float(n));
        if (i == demo_card && demo_alpha >= 1.0f) continue; // hidden by its demo
        emblems[size_t(i)].clock += double(dt * smooth(1.0f - std::abs(d)));
    }
}

void App::draw_selector() {
    step_selector();
    const ae::Theme& th = ui.th();
    const double t = seconds();
    const float W_ = layout.w, H_ = layout.h;
    const float m = ui.px(56);
    ui.logo(m, m * 0.7f, ui.px(600), t);
    // On a wide screen the title goes beside the logo: more height for the row.
    const float logo_h = ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading);
    float y = m * 0.7f + logo_h + ui.px(30);
    const std::string title = ui.label(T("Choisis un jeu", "Pick a game"));
    const float title_off = ui.px(th.shape.shadow_offset * 0.5f);
    if (layout.side) {
        ui.text_shadowed(ae::Font::Heading, W_ * 0.5f, m * 0.7f + (logo_h - ui.line_height(ae::Font::Heading)) * 0.5f,
                         title, th.title, th.title_shadow, title_off, ae::Align::Center);
        y -= ui.px(8);
    } else {
        ui.text_shadowed(ae::Font::Heading, m, y, title, th.title, th.title_shadow, title_off);
        y += ui.line_height(ae::Font::Heading) + ui.px(16);
    }

    const auto& games = ae::game_catalogue();
    const int n = int(games.size());
    const float hint_h = ui.px(58), bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
    const float by = H_ - m * 0.5f - hint_h - ui.px(20) - bh;
    const float avail_w = W_ - 2 * m;
    const float title_h = ui.line_height(ae::Font::Title), small_h = ui.line_height(ae::Font::Small);
    const float body_h = ui.line_height(ae::Font::Body);
    const float dots_h = ui.px(34);
    const float info_h = ui.px(16) + title_h + ui.px(2) + body_h + small_h + dots_h;

    // The middle card, picture and frame, as large as the screen allows.
    const float corner = ui.px(th.shape.panel_corner);
    const float rim = std::max(ui.px(12), corner * 0.5f);
    const float aspect = layout.side ? 1.5f : 1.2f;
    const float avail_h = std::max(ui.px(200), by - ui.px(18) - info_h - y);
    const float ph = std::round(std::min(avail_h - 2 * rim, (W_ * (layout.side ? 0.5f : 0.74f) - 2 * rim) / aspect));
    const float pw = std::round(ph * aspect);
    const float cw = pw + 2 * rim, ch = ph + 2 * rim;
    const float gap = ui.px(layout.side ? 40.0f : 30.0f);
    const float y0 = y + (avail_h - ch) * 0.5f;
    step_demo(int(pw), int(ph));
    const float mid_x = W_ * 0.5f, mid_y = y0 + ch * 0.5f;

    // From the middle: one step to the first card beside it, then even ones.
    const float step1 = cw * (1.0f + kSideScale) * 0.5f + gap, step2 = cw * kSideScale + gap;
    struct Card { int i; float d; };
    std::vector<Card> cards;
    for (int i = 0; i < n; ++i) {
        float d = float(i) - sel_pos;
        d -= float(n) * std::round(d / float(n)); // the loop: the turn nearest to the middle
        cards.push_back({i, d});
    }
    // The middle card last, over its neighbours.
    std::sort(cards.begin(), cards.end(), [](const Card& a, const Card& b) { return std::abs(a.d) > std::abs(b.d); });
    for (const Card& card : cards) {
        const ae::GameEntry& g = games[size_t(card.i)];
        const float away = std::abs(card.d);
        const float close = smooth(1.0f - away); // 1 in the middle, 0 from the next place on
        const float scale = kSideScale + (1.0f - kSideScale) * close + kZoomPop * (sel_zoom - 1.0f) * close;
        const float off = std::min(away, 1.0f) * step1 + std::max(away - 1.0f, 0.0f) * step2;
        const float cx = mid_x + (card.d < 0.0f ? -off : off);
        const float w = cw * scale, h = ch * scale;
        if (cx + w * 0.5f < -ui.px(20) || cx - w * 0.5f > W_ + ui.px(20)) continue;
        SDL_FRect r{cx - w * 0.5f, mid_y - h * 0.5f, w, h};
        const float p = rim * scale, cut = corner * scale;
        SDL_FRect pic{r.x + p, r.y + p, pw * scale, ph * scale};
        if (away == 0.0f && std::abs(scale - 1.0f) < 0.001f) {
            // At rest: one pixel of the picture for one of the screen.
            pic = {std::round(mid_x - pw * 0.5f), std::round(mid_y - ph * 0.5f), pw, ph};
            r = {pic.x - rim, pic.y - rim, cw, ch};
        }
        const float focus = std::clamp(sel_zoom, 0.0f, 1.0f) * close;
        const bool hover = hover_item == kHitCard - card.i && !confirm;

        if (focus > 0.02f && th.decor.focus == ae::FocusMark::Glow && th.shape.glow > 0.0f) {
            const float glow = ui.px(th.shape.glow) * (1.4f + 0.3f * float(std::sin(t * 4.0)));
            ui.shape_outline({r.x - glow, r.y - glow, r.w + 2 * glow, r.h + 2 * glow}, th.focus_glow.alpha(focus),
                             glow, 0.0f, cut > 0.0f ? cut + glow * 0.41f : 0.0f);
        }
        ui.shape_fill(r, blend(th.panel, th.focus_top.alpha(0.55f), focus),
                      blend(th.panel, th.focus_bottom.alpha(0.55f), focus), 0.0f, cut);
        // The pictures beside are dimmed, the more so the further they are.
        const float light = std::clamp(0.50f + 0.50f * close + (hover ? 0.25f : 0.0f), 0.0f, 1.0f);
        if (SDL_Texture* tex = emblem_picture(card.i, int(pw), int(ph))) {
            SDL_SetTextureColorModFloat(tex, light, light, light);
            SDL_RenderTexture(renderer, tex, nullptr, &pic);
        }
        if (card.i == demo_card && demo_alpha > 0.0f && demo_picture) {
            SDL_SetTextureColorModFloat(demo_picture, light, light, light);
            SDL_SetTextureAlphaModFloat(demo_picture, smooth(demo_alpha));
            SDL_RenderTexture(renderer, demo_picture, nullptr, &pic);
        }
        ui.box(r, ae::Color{0, 0, 0, 0}, blend(hover ? th.hover_border : th.panel_border, th.focus_border, focus),
               std::max(1.0f, ui.px(th.shape.border + (3.0f - th.shape.border) * focus)));
        hits.push_back({r, kHitCard - card.i});

        const bool ready = g.available() && card.i < int(sel_roms.size()) && !sel_roms[size_t(card.i)].empty();
        std::string status;
        ae::Color sc = th.muted;
        if (!g.available()) status = T("Bientôt", "Coming soon");
        else if (ready) { status = T("Prêt à jouer", "Ready to play"); sc = th.success; }
        else { status = std::string(T("ROM manquante : ", "Missing ROM: ")) + g.rom_names.front() + ".zip"; sc = th.danger; }
        if (const auto rec = records.find(g.info->id); ready && rec != records.end() && rec->second.games > 0)
            status += " · " + done_text(rec->second.done_count(g.info->id), int(ae::achievements_of(g.info->id).size()));
        const std::string released = ae::month_text(settings.language, g.info->year, g.info->month);
        // Beside the middle, the name and the date, and what is missing if anything.
        const float side = smooth(2.0f * away - 1.0f);
        if (side > 0.02f) {
            float ty = r.y + r.h + ui.px(10);
            ui.text_fit(ae::Font::Body, cx, ty, r.w, ui.label(g.info->title), (hover ? th.title : th.muted).alpha(side),
                        ae::Align::Center);
            ty += body_h;
            ui.text_fit(ae::Font::Small, cx, ty, r.w, ui.label(released), (hover ? th.title : th.muted).alpha(side),
                        ae::Align::Center);
            ty += small_h;
            if (!ready)
                ui.text_fit(ae::Font::Small, cx, ty, r.w, ui.label(status), sc.alpha(side * 0.8f), ae::Align::Center);
        }
        // Under the middle, the whole description, which fades as it changes.
        const float shown = smooth(1.0f - 2.2f * away);
        if (shown > 0.02f) {
            const float tx = mid_x + card.d * ui.px(120);
            const float text_w = std::min(avail_w, cw * 1.1f);
            float ty = y0 + ch + ui.px(16);
            ui.text_fit_shadowed(ae::Font::Title, tx, ty, text_w, ui.label(g.info->title), th.title.alpha(shown),
                                 th.title_shadow.alpha(shown), ui.px(th.shape.shadow_offset), ae::Align::Center, title_h);
            ty += title_h + ui.px(2);
            ui.text_fit(ae::Font::Body, tx, ty, text_w, ui.label(std::string(g.info->maker) + " · " + released),
                        th.text.alpha(shown), ae::Align::Center, body_h);
            ty += body_h;
            ui.text_fit(ae::Font::Small, tx, ty, text_w, ui.label(status), sc.alpha(shown), ae::Align::Center, small_h);
        }
    }

    // Where the row is: a dot per game, the mark sliding along with it.
    const float dot = ui.px(8), pitch = ui.px(24);
    const float dy = y0 + ch + info_h - dots_h * 0.4f, dx = mid_x - pitch * float(n - 1) * 0.5f;
    for (const Card& card : cards) {
        const float close = smooth(1.0f - std::abs(card.d));
        const float cx = dx + pitch * float(card.i), half = pitch * 0.27f * close;
        const ae::Color c = blend(blend(th.backdrop_edge.with_alpha(255), th.muted, 0.6f), th.accent, close);
        ui.circle(cx - half, dy, dot * 0.5f, c);
        if (half < 0.5f) continue;
        ui.circle(cx + half, dy, dot * 0.5f, c);
        ui.fill({cx - half, dy - dot * 0.5f, 2 * half, dot}, c);
    }

    // The buttons, under the row.
    const char* labels[3] = {T("Ouvrir une ROM", "Open a ROM"), T("Dossier roms", "roms folder"), T("Quitter", "Quit")};
    const float bw = std::min(ui.px(340), (avail_w - 2 * ui.px(20)) / 3);
    float bx = (W_ - 3 * bw - 2 * ui.px(20)) / 2;
    for (int k = 0; k < 3; ++k, bx += bw + ui.px(20)) {
        const SDL_FRect br{bx, by, bw, bh};
        ae::Ui::ButtonState st;
        st.focused = sel_cursor == n + k && !confirm;
        st.hovered = hover_item == kHitSelButton - k;
        ui.button(br, labels[k], "", ae::Glyph{}, st, t);
        hits.push_back({br, kHitSelButton - k});
    }

    const float hx = m, hw = W_ - 2 * m, hy = H_ - m * 0.5f - hint_h;
    if (confirm) {
        const float dw = std::min(ui.px(700), W_ - 2 * m);
        ui.fill({0, 0, W_, H_}, th.backdrop_edge.with_alpha(160));
        draw_confirm((W_ - dw) / 2, H_ * 0.35f, dw);
    }
    draw_toast((W_ - std::min(ui.px(760), hw)) / 2, hy - ui.px(10), std::min(ui.px(760), hw));
    draw_hint_bar(hx, hy, hw, hint_h);
}

} // namespace ae::app
