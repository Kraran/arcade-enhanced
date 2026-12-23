#include "app.h"

#include "../core/score_format.h"

// Drawing (statistics and achievements): the pages' tables, the list of
// achievements, and the announcement over the game.

namespace ae::app {

namespace {
constexpr ae::Color kGold{255, 200, 64, 255}, kGoldDark{150, 96, 18, 255};
constexpr double kAnnounceSecs = 4.5;
} // namespace

// A star on a disc: gold once reached, dim before.
void App::draw_medal(float cx, float cy, float radius, bool done) {
    const ae::Theme& th = ui.th();
    const ae::Color edge = done ? kGold : th.muted.alpha(0.45f);
    const ae::Color inside = done ? kGoldDark : th.field_dim;
    const ae::Color star = done ? ae::Color{255, 240, 190, 255} : th.muted.alpha(0.45f);
    ui.circle(cx, cy, radius, edge);
    ui.circle(cx, cy, radius * 0.84f, th.panel.with_alpha(255)); // the dim colours are see-through
    ui.circle(cx, cy, radius * 0.84f, inside);
    SDL_FPoint tip[5], dent[5];
    for (int i = 0; i < 5; ++i) {
        const float a = -1.5707963f + float(i) * 1.2566371f, b = a + 0.62831853f;
        tip[i] = {cx + std::cos(a) * radius * 0.62f, cy + std::sin(a) * radius * 0.62f};
        dent[i] = {cx + std::cos(b) * radius * 0.27f, cy + std::sin(b) * radius * 0.27f};
    }
    ui.polygon(dent, 5, star);
    for (int i = 0; i < 5; ++i) ui.triangle(tip[i], dent[i], dent[(i + 4) % 5], star);
}

float App::draw_stats_table(float x, float y, float w, float avail) {
    const ae::Theme& th = ui.th();
    const auto rows = stats_rows();
    ae::Font f = ae::Font::Body;
    float row = ui.line_height(f) + ui.px(4);
    if (row * float(rows.size()) > avail) {
        f = ae::Font::Small;
        row = std::max(ui.line_height(f), avail / float(rows.size()));
    }
    row = std::min(row, ui.line_height(f) + ui.px(10));
    for (size_t i = 0; i < rows.size(); ++i) {
        const float ry = y + row * float(i), ty = ry + (row - ui.line_height(f)) / 2;
        if (i % 2 == 0) {
            ae::Color band = th.field_dim;
            band.a = uint8_t(band.a / 2);
            ui.fill({x, ry, w, row}, band);
        }
        const float vw = std::max(ui.px(40), ui.tabular_width(f, rows[i].second));
        ui.text_fit(f, x + ui.px(12), ty, std::max(ui.px(60), w - vw - ui.px(40)), rows[i].first, th.muted);
        ui.text_tabular(f, x + w - ui.px(12), ty, rows[i].second, th.text, ae::Align::Right);
    }
    return row * float(rows.size());
}

float App::draw_achievements(float x, float y, float w, float avail) {
    const ae::Theme& th = ui.th();
    const auto list = ae::achievements_of(info().id);
    const ae::GameRecord& rec = record();
    if (list.empty()) return 0.0f;
    const float gap = ui.px(8);
    const float bh = ui.line_height(ae::Font::Body), sh = ui.line_height(ae::Font::Small);
    const float h = std::min((avail - gap * float(list.size() - 1)) / float(list.size()), bh + sh + ui.px(28));
    const bool two_lines = h >= bh * 0.8f + sh; // a very low window: the names alone
    const float medal = std::min(h * 0.36f, ui.px(30));
    for (size_t i = 0; i < list.size(); ++i) {
        const ae::Achievement& a = *list[i];
        const bool done = rec.unlocked(a);
        const SDL_FRect r{x, y + float(i) * (h + gap), w, h};
        ui.field_box(r);
        draw_medal(r.x + ui.px(14) + medal, r.y + h / 2, medal, done);
        const float tx = r.x + 2 * medal + ui.px(30), right = r.x + w - ui.px(14);
        const int64_t now = rec.progress(a);
        const std::string state = done ? day_text(rec.done.at(a.id))
                                  : a.target > 1 ? ae::format_score(now) + " / " + ae::format_score(a.target)
                                                 : std::string();
        const float sw = state.empty() ? 0.0f : ui.measure(ae::Font::Small, state).x + ui.px(14);
        const bool bar = two_lines && !done && a.target > 1;
        const float body = two_lines ? bh + sh : bh;
        const float top = r.y + (h - body) / 2 - (bar ? ui.px(3) : 0.0f);
        ui.text_fit(ae::Font::Body, tx, top, std::max(ui.px(60), right - tx - sw), T(a.fr, a.en),
                    done ? th.title : th.text);
        if (!state.empty())
            ui.text(ae::Font::Small, right, top + (bh - sh) / 2, state, done ? th.success : th.muted, ae::Align::Right);
        if (two_lines) ui.text_fit(ae::Font::Small, tx, top + bh, right - tx, T(a.what_fr, a.what_en), th.muted);
        if (bar) {
            const SDL_FRect t{tx, r.y + h - ui.px(10), right - tx, ui.px(4)};
            ui.fill(t, th.muted.alpha(0.3f));
            ui.fill({t.x, t.y, t.w * float(double(now) / double(a.target)), t.h}, th.accent);
        }
    }
    return (h + gap) * float(list.size()) - gap;
}

float App::draw_all_stats(float x, float y, float w, float avail) {
    const ae::Theme& th = ui.th();
    std::vector<const ae::GameEntry*> games;
    for (const ae::GameEntry& g : ae::game_catalogue())
        if (g.available()) games.push_back(&g);
    const float sh = ui.line_height(ae::Font::Small), head = sh + ui.px(6);
    const int n = int(games.size()) + 1; // and the total
    ae::Font f = ae::Font::Body;
    float row = ui.line_height(f) + ui.px(6);
    if (head + row * float(n) > avail) {
        f = ae::Font::Small;
        row = std::max(sh, (avail - head) / float(n));
    }
    const float c_name = x + ui.px(12), c_time = x + w * 0.66f, c_games = x + w * 0.82f, c_done = x + w - ui.px(12);
    ui.text(ae::Font::Small, c_name, y, ui.label(T("Jeu", "Game")), th.muted);
    ui.text_fit(ae::Font::Small, c_time, y, w * 0.2f, ui.label(T("Temps", "Time")), th.muted, ae::Align::Right);
    ui.text_fit(ae::Font::Small, c_games, y, w * 0.15f, ui.label(T("Parties", "Games")), th.muted, ae::Align::Right);
    ui.text_fit(ae::Font::Small, c_done, y, w * 0.17f, ui.label(T("Succès", "Achievements")), th.muted, ae::Align::Right);
    y += head;
    double seconds_all = 0.0;
    long long games_all = 0;
    int done_all = 0, list_all = 0;
    auto line = [&](int i, const std::string& name, double secs, long long count, int done, int all, ae::Color c) {
        const float ry = y + row * float(i), ty = ry + (row - ui.line_height(f)) / 2;
        if (i % 2 == 0) {
            ae::Color band = th.field_dim;
            band.a = uint8_t(band.a / 2);
            ui.fill({x, ry, w, row}, band);
        }
        ui.text_fit(f, c_name, ty, w * 0.46f, name, c);
        ui.text_tabular(f, c_time, ty, duration_text(secs), c, ae::Align::Right, w * 0.18f);
        ui.text_tabular(f, c_games, ty, ae::format_score(count), c, ae::Align::Right, w * 0.14f);
        ui.text_tabular(f, c_done, ty, std::to_string(done) + "/" + std::to_string(all),
                        all > 0 && done == all ? kGold : c, ae::Align::Right, w * 0.15f);
    };
    for (int i = 0; i < int(games.size()); ++i) {
        const ae::GameInfo& gi = *games[size_t(i)]->info;
        const ae::GameRecord& rec = records[gi.id];
        const int done = rec.done_count(gi.id), all = int(ae::achievements_of(gi.id).size());
        line(i, gi.title, rec.seconds, rec.games, done, all, &gi == &info() ? th.accent : th.text);
        seconds_all += rec.seconds;
        games_all += rec.games;
        done_all += done;
        list_all += all;
    }
    line(n - 1, T("Total", "Total"), seconds_all, games_all, done_all, list_all, th.title);
    return head + row * float(n);
}

void App::draw_announcement() {
    if (announcements.empty()) return;
    const double now = seconds();
    if (announce_since < 0.0) {
        announce_since = now;
        beep(UiSound::Trophy);
    }
    const double t = now - announce_since;
    if (t >= kAnnounceSecs) {
        announcements.pop_front();
        announce_since = -1.0;
        return;
    }
    const ae::Theme& th = ui.th();
    const ae::Achievement& a = *announcements.front();
    const SDL_FRect& area = layout.region;
    const float sh = ui.line_height(ae::Font::Small), bh = ui.line_height(ae::Font::Body);
    const float h = sh + bh + ui.px(26), medal = h * 0.32f;
    const std::string head = ui.label(T("Succès débloqué", "Achievement unlocked")), name = T(a.fr, a.en);
    const float text_w = std::max(ui.measure(ae::Font::Small, head).x, ui.measure(ae::Font::Body, name).x);
    const float side = 2 * medal + ui.px(34);
    const float w = std::min(area.w - ui.px(16), side + text_w + ui.px(26));
    // Slides in from the top edge, then back.
    const float in = float(std::clamp(t / 0.35, 0.0, 1.0)), out = float(std::clamp((kAnnounceSecs - t) / 0.3, 0.0, 1.0));
    const float k = std::min(in, out), ease = 1.0f - (1.0f - k) * (1.0f - k) * (1.0f - k);
    const float rest = area.y + ui.px(18);
    const SDL_FRect r{area.x + (area.w - w) / 2, -h + (rest + h) * ease, w, h};
    ui.dialog_box(r);
    // A ring of light as it lands.
    const float cx = r.x + ui.px(16) + medal, cy = r.y + h / 2;
    const float shine = float(std::clamp((t - 0.35) / 0.6, 0.0, 1.0));
    if (shine > 0.0f && shine < 1.0f)
        ui.ring(cx, cy, medal * (1.0f + 0.7f * shine), ui.px(3), kGold.alpha(1.0f - shine));
    draw_medal(cx, cy, medal, true);
    ui.text_fit(ae::Font::Small, r.x + side, r.y + ui.px(12), w - side - ui.px(14), head, kGold);
    ui.text_fit(ae::Font::Body, r.x + side, r.y + ui.px(12) + sh, w - side - ui.px(14), name, th.text);
}

} // namespace ae::app
