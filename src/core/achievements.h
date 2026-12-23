// Statistics and achievements: what a player did in each game, counted from
// the events and the work RAM the drivers already read, never by changing
// the game. A run is one player's part in one game; the totals add them all.
#pragma once

#include "core/board.h"
#include "core/galaga.h"
#include "core/galaxian.h"
#include "core/astdelux.h"
#include "core/llander.h"
#include "core/pacman.h"

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ae {

// What is counted. Kills and Special mean something else in each game (see
// metric_label): ghosts and sets of four ghosts for Pac-Man, birds and
// motherships for Phoenix...
enum class Metric {
    Score,    // points of the run (its total: every finished run's)
    Kills,
    Levels,   // waves, mazes, screens, rooms cleared; landings
    Flawless, // the longest series of levels without losing a life
    Special,
    Feat,     // a rarer thing: Moon Cresta's whole rocket
    Extra,    // bonus lives
    Survive,  // the longest time without losing a life, in seconds
    Deaths,
    Count
};
constexpr int kMetricCount = int(Metric::Count);
using MetricValues = std::array<int64_t, size_t(kMetricCount)>;

struct Achievement {
    const char* id;      // saved in stats.txt: never changed
    const char* game;    // GameInfo::id
    Metric metric;
    bool total;          // counted over every game, not in a single run
    int target;
    const char *fr, *en; // its name
    const char *what_fr, *what_en; // how to get it
};

// Every achievement, game by game, the easiest first.
const std::vector<Achievement>& achievements();
std::vector<const Achievement*> achievements_of(std::string_view game);

// The name of a metric's total on the statistics page ("Fantômes mangés"),
// or false when the game does not count it.
bool metric_label(std::string_view game, Metric m, const char*& fr, const char*& en);

// One game's file: save/<game>/stats.txt.
struct GameRecord {
    double seconds = 0.0;  // played, in the game's own time
    int games = 0;         // started
    int64_t runs = 0;      // finished runs that count, for the average score
    int64_t best = 0;      // best score of a run that counts
    MetricValues total{};  // over every run that counts
    MetricValues top{};    // the best run's
    std::map<std::string, std::string> done; // achievement id, day (YYYY-MM-DD)

    bool unlocked(const Achievement& a) const { return done.count(a.id) != 0; }
    int64_t progress(const Achievement& a) const; // 0..target
    int done_count(std::string_view game) const;
    int64_t average() const { return runs > 0 ? total[size_t(Metric::Score)] / runs : 0; }

    std::string serialize() const;
    void parse(const std::string& text);
    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;
};

// Follows a board frame after frame and fills its record.
class PlayTracker {
public:
    // The board was reset: no game in progress.
    void reset();
    // The board jumped to another moment of the game (a state loaded, the
    // end of a rewind): what changed since the last frame is not an event.
    void resync(const Board& b);

    // Call after each frame played. `counts`: false for a game that went
    // back in time or has other cabinet rules: only its time is counted, as
    // for the best scores. Returns the achievements just reached (added to
    // the record under `day`).
    std::vector<const Achievement*> update(const Board& b, bool counts, const std::string& day, GameRecord& rec);

    // The run in progress, kept in the saved states.
    std::vector<uint8_t> save() const;
    void load(const std::vector<uint8_t>& data); // anything else than save()'s: an empty run

    const MetricValues& run(int player) const { return run_[size_t(player)]; }

private:
    struct Events {
        MetricValues add{};
        bool death = false;
    };
    Events watch(const Board& b);

    bool running_ = false; // a game was played at the last frame
    bool valid_ = false;   // the values of the last frame can be compared
    int player_ = 0;
    std::array<MetricValues, 2> run_{};
    std::array<int64_t, 2> streak_{}, alive_{}; // levels, frames since the last death
    // The last game's scores, still in the RAM as a new one starts: not
    // this run's until the game clears them.
    std::array<int, 2> old_score_{};
    int settle_ = 0; // frames left before the level counters are trusted (a game or a turn starts)

    // The last frame, by game.
    int level_ = 0, x_ = 0, y_ = 0, lives_ = 0, mask_ = 0;
    int64_t docked_ = -1;
    bool dual_ = false;
    uint8_t port3_ = 0, port5_ = 0;
    std::array<uint8_t, 0x1B> status_{};
    int landing_wait_ = 0, landing_base_ = 0;
    bool flying_ = false;
    PacManWatcher pac_;
    GalaxianWatcher gal_;
    GalagaWatcher galaga_;
    AsteroidsWatcher ast_;
    LanderWatcher lander_;
};

} // namespace ae
