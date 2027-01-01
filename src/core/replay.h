// Replays: a whole game kept as what the player did at each frame, from the
// state of the board at its start. Played again on the same board, the same
// inputs give the same game, picture and sound included; a few minutes take
// some tens of kilobytes on disk.
//
// Every few seconds the state of the board is kept too (a key). Keys are where
// the replay can jump to, and they bring it back on its rails if the board
// ever strays from the recording (a later version of the emulation).
#pragma once

#include "core/board.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ae {

// What the application sets on the board besides the inputs and that can
// change the course of a game: the cabinet's rules, the language (Atari's
// games read it on their switches), the best scores written into its memory.
struct ReplayRules {
    int language = 0;
    int best = 0;                  // the best score the game is given
    bool scored = true;            // false: rewound, or other rules (its high score is held down to `best`)
    int lives = 3;                 // Space Invaders
    bool bonus_at_1000 = false;
    int pac_lives = 3, pac_bonus = 10000;
    bool pac_hard = false, pac_alt_names = false;
    int gal_lives = 3, gal_bonus = 7000; // Galaxian, Moon Cresta (its bonus)
    int dk_lives = 3, dk_bonus = 7000;
    bool dk_level22 = true;
    bool gorf_quick = false; // the recordings made before it have the cabinet's pace
    bool gorf_clock = false; // Gorf::cabinet_clock: the same
    bool gorf_texts = false; // Gorf::set_translated: the same
    bool spiders_texts = false; // Spiders::set_translated: the same
    bool ast_texts = false;  // AsteroidsDeluxe::set_corrected: the same
    int spiders_skip = 0;    // Spiders::Skip: how much of its instructions a press skipped then
    bool quick = false;      // the same for Asteroids Deluxe and Moon Cresta
    bool spiders_quick = false; // and for Spiders
    bool defender_quick = false; // and for Defender
    int defender_world = -1; // Defender: the scenery of the game, drawn at random (DefenderScene::World); -1: unknown
    int ll_fuel_bonus = 2;
    std::vector<ScoreEntry> scores; // the table, for the games that show one

    std::string text() const;                 // "name=value" lines
    static ReplayRules parse(const std::string& text);
    bool operator==(const ReplayRules& o) const { return text() == o.text(); }
};

// The inputs of a frame in 32 bits: the buttons, then the pedal (0: none).
uint32_t pack_inputs(const Inputs& in);
Inputs unpack_inputs(uint32_t v);

struct Replay {
    std::string game;      // GameInfo::id
    std::string date;      // local, "YYYY-MM-DD HH:MM"
    int players = 1;
    int score[2] = {0, 0};
    bool rewound = false;       // the player went back in time (what was undone is not in the replay)
    bool rules_changed = false; // cabinet rules other than the factory ones
    bool from_start = true;     // false: the recording begins in the middle of a game (a state loaded)

    struct Key {
        uint32_t at = 0;            // frames played since the start
        uint32_t picture = 0;       // hash of the picture then
        std::vector<uint8_t> state;
    };
    struct Change {
        uint32_t at = 0;            // the frame about to be played
        ReplayRules rules;
    };
    std::vector<uint32_t> inputs;   // one per frame
    std::vector<Key> keys;          // keys.front() is the start
    std::vector<Change> changes;

    int best_score() const { return score[1] > score[0] ? score[1] : score[0]; }
    // Its score may stand among the best: neither rewound nor with other rules.
    bool counts() const { return !rewound && !rules_changed; }
    uint32_t frames() const { return uint32_t(inputs.size()); }

    std::vector<uint8_t> serialize() const;
    // False when the data is damaged or comes from another version.
    static bool parse(const std::vector<uint8_t>& data, Replay& out);
    // What the lists show, without unpacking the rest.
    struct Summary {
        std::string game, date;
        int players = 1, score[2] = {0, 0};
        bool rewound = false, rules_changed = false, from_start = true;
        uint32_t frames = 0;
        int best_score() const { return score[1] > score[0] ? score[1] : score[0]; }
        bool counts() const { return !rewound && !rules_changed; }
    };
    static std::optional<Summary> summary(const std::vector<uint8_t>& data);
};

// Hash of the board's picture, to compare a replay with its recording.
uint32_t picture_hash(const Board& b);

class ReplayRecorder {
public:
    static constexpr uint32_t kKeyFrames = 300;  // frames between two keys, at first
    static constexpr size_t kMaxKeys = 720;      // past it, one key in two goes and the interval doubles

    bool active() const { return !replay_.keys.empty(); }
    void clear();
    // The game starts, or is taken up from a loaded state: the board as it is now.
    void begin(const Board& b, bool from_start);
    // Before each frame, with the inputs and rules it is played with...
    void before_frame(const Board& b, const ReplayRules& rules);
    // ...and after it.
    void after_frame(const Board& b);
    // The board went back in time: what followed is forgotten.
    void rewound_to(const Board& b);
    // The recording as it stands, ending on a key at the board's state.
    Replay finish(const Board& b);
    // Takes up a recording kept with a saved state. False (and cleared) when
    // it does not end on the board's present state.
    bool resume(Replay r, const Board& b);

private:
    void add_key(const Board& b);

    Replay replay_;
    uint64_t first_frame_ = 0; // Board::frame_count() at the start
    uint32_t interval_ = kKeyFrames;
};

// Plays a replay on a board that has its ROM loaded.
class ReplayPlayer {
public:
    // Puts the board at the start. False when it refuses the state (another version).
    bool start(Replay r, Board& b);
    void stop() { replay_ = {}; pos_ = 0; }
    bool active() const { return !replay_.keys.empty(); }

    const Replay& replay() const { return replay_; }
    uint32_t position() const { return pos_; }
    uint32_t length() const { return replay_.frames(); }
    bool ended() const { return pos_ >= replay_.frames(); }

    // The rules of the frame about to be played.
    const ReplayRules& rules() const;
    // The inputs of the frame about to be played (nothing pressed past the end).
    Inputs inputs() const;
    // After Board::run_frame(). True when the board had strayed from the
    // recording and was put back.
    bool after_frame(Board& b);

    // The last key at or before a frame: puts the board there, and gives its
    // frame. The frames from there on are the caller's to play.
    bool jump(uint32_t frame, Board& b);
    int corrections() const { return corrections_; }

private:
    Replay replay_;
    uint32_t pos_ = 0;
    int corrections_ = 0;
};

// The replays kept for a game, in a folder: the last game, and the best ones.
struct ReplayFile {
    std::filesystem::path path;
    Replay::Summary info;
};
// Best score first.
std::vector<ReplayFile> list_replays(const std::filesystem::path& dir, const std::string& game);
// The one of the last game, or -1.
int latest_replay(const std::vector<ReplayFile>& list);
// Writes a finished game's replay, then removes those that are neither the
// last game nor among the `keep` best that count. Empty when it cannot write.
std::filesystem::path store_replay(const std::filesystem::path& dir, const Replay& r, size_t keep = 5);
std::optional<Replay> load_replay(const std::filesystem::path& p);

} // namespace ae
