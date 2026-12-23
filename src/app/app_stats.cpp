#include "app.h"

#include "../core/score_format.h"

// Statistics and achievements: each game's record (save/<game>/stats.txt),
// the counting while a game is played, and the announcements.

namespace ae::app {

namespace {

std::string today() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

} // namespace

fs::path App::stats_path(const std::string& id) const { return save_dir / id / "stats.txt"; }

ae::GameRecord& App::record() { return records[info().id]; }

void App::load_records() {
    for (const ae::GameEntry& g : ae::game_catalogue()) {
        if (!g.available()) continue;
        ae::GameRecord rec;
        if (!rec.load(stats_path(g.info->id))) {
            // The first time: the best scores already in the table count,
            // with no announcement and no date.
            ae::Scoreboard table;
            table.set_max_score(g.info->max_score);
            table.load(save_dir / g.info->id / "scores.txt");
            rec.best = table.best();
            for (const ae::Achievement* a : ae::achievements_of(g.info->id))
                if (a->metric == ae::Metric::Score && !a->total && rec.best >= a->target) rec.done[a->id] = "";
        }
        records[g.info->id] = std::move(rec);
    }
}

void App::save_record() {
    records_saved_at = SDL_GetTicksNS();
    if (!record_dirty) return;
    record_dirty = false; // one try, one message: the next change tries again
    const fs::path p = stats_path(info().id);
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    if (!record().save(p)) notify(T("Impossible d'enregistrer les statistiques", "Cannot save the statistics"));
}

void App::track_play() {
    if (!rom_loaded || !game_started) return;
    ae::GameRecord& rec = record();
    const auto reached = tracker.update(*board, !rewind_used && !rules_changed, today(), rec);
    if (board->game_running()) record_dirty = true;
    for (const ae::Achievement* a : reached) {
        if (!test_lines.empty()) SDL_Log("ACHIEVEMENT %s", a->id);
        if (settings.announce_achievements) announcements.push_back(a);
    }
    // Kept now and then too, for a program that is not closed properly.
    if (!reached.empty() || (record_dirty && SDL_GetTicksNS() - records_saved_at > 60'000'000'000ull)) save_record();
}

void App::clear_record() {
    record() = {};
    tracker.reset();
    tracker.resync(*board); // a game in progress counts from here
    record_dirty = true;
    save_record(); // an empty file: the best scores do not count again at the next start
}

int App::achievements_done() const {
    int n = 0;
    for (const auto& [id, rec] : records) n += rec.done_count(id);
    return n;
}

std::string App::done_text(int done, int all) const {
    char buf[96];
    SDL_snprintf(buf, sizeof buf, T("%d succès sur %d", "%d of %d achievements"), done, all);
    return buf;
}

std::string App::duration_text(double secs) const {
    const long long minutes = (long long)(secs / 60.0);
    char buf[48];
    if (minutes < 60) SDL_snprintf(buf, sizeof buf, T("%d min", "%d min"), int(minutes));
    else SDL_snprintf(buf, sizeof buf, T("%d h %02d", "%d h %02d"), int(minutes / 60), int(minutes % 60));
    return buf;
}

std::string App::day_text(const std::string& day) const {
    if (day.size() != 10) return T("Obtenu", "Unlocked"); // already reached when the statistics began
    const std::string y = day.substr(0, 4), m = day.substr(5, 2), d = day.substr(8, 2);
    const std::string_view lang = ae::kLanguages[settings.language].id;
    if (lang == "en" || lang == "sv") return day;
    const char* sep = lang == "fr" || lang == "es" || lang == "pt" || lang == "it" ? "/" : lang == "nl" ? "-" : ".";
    return d + sep + m + sep + y;
}

std::vector<std::pair<std::string, std::string>> App::stats_rows() {
    using ae::Metric;
    const ae::GameRecord& rec = record();
    std::vector<std::pair<std::string, std::string>> rows = {
        {T("Temps de jeu", "Time played"), duration_text(rec.seconds)},
        {T("Parties jouées", "Games played"), ae::format_score(rec.games)},
        {T("Meilleur score", "Best score"), ae::format_score(rec.best)},
        {T("Score moyen", "Average score"), rec.runs > 0 ? ae::format_score(rec.average()) : std::string("-")},
    };
    for (Metric m : {Metric::Levels, Metric::Kills, Metric::Special, Metric::Feat, Metric::Deaths}) {
        const char *fr = nullptr, *en = nullptr;
        if (ae::metric_label(info().id, m, fr, en)) rows.push_back({T(fr, en), ae::format_score(rec.total[size_t(m)])});
    }
    return rows;
}

} // namespace ae::app
