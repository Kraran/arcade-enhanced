// The ten best scores, with the three initials each player enters at the
// end of a game, and the editing of those initials, arcade style.
#pragma once

#include "core/machine.h"

#include <array>
#include <string>
#include <vector>

namespace ae {

struct ScoreEntry {
    std::string initials; // three capital letters, or "---" (record kept from before the table)
    int score = 0;
};

class Scoreboard {
public:
    static constexpr int kSize = 10;
    static constexpr const char* kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

    const std::vector<ScoreEntry>& entries() const { return entries_; }
    int best() const { return entries_.empty() ? 0 : entries_.front().score; }

    // True when the score enters the table: a free line, or better than the last one.
    bool qualifies(int score) const;
    // The rank that score would take (0 for the first line), or -1. A new
    // score goes after the equal ones already there.
    int rank_for(int score) const;
    // Inserts and returns the rank, or -1 when the score does not enter.
    int insert(const std::string& initials, int score);
    void clear() { entries_.clear(); }

    static bool valid_initials(const std::string& s);

    // Text form: one "ABC 1230" line per entry, best first.
    std::string serialize() const;
    void parse(const std::string& text);
    bool load(const std::string& path);
    bool save(const std::string& path) const;

private:
    std::vector<ScoreEntry> entries_;
};

// Three letters chosen one at a time. Up and down change the letter under the
// cursor, left and right move the cursor (both wrap around); a letter typed
// on the keyboard is set and the cursor moves on.
class InitialsInput {
public:
    explicit InitialsInput(const std::string& start = "AAA");

    const std::string& text() const { return text_; }
    int cursor() const { return cursor_; }

    void change_letter(int dir);   // +1: next letter (down), -1: previous (up)
    void move(int dir);            // cursor, wraps around
    void set_cursor(int i) { cursor_ = i < 0 ? 0 : i > 2 ? 2 : i; }
    void type(char c);             // sets a letter, moves on (stays on the last one)
    void erase();                  // backspace: the cursor goes back one place
    // Confirm button: moves on, and returns true on the last letter (save).
    bool next();
    // Back button: goes back one letter, and returns true on the first (skip).
    bool previous();

private:
    std::string text_;
    int cursor_ = 0;
};

// Watches the game's work RAM for the end of a game: the game mode byte
// (0x20EF) falls back to 0 once "GAME OVER" is shown, and both players'
// scores stay in RAM until the next game starts.
class GameOverWatch {
public:
    static constexpr uint16_t kGameMode = 0x20EF;
    static constexpr uint16_t kTwoPlayers = 0x20CE;
    static constexpr uint16_t kScore1 = 0x20F8; // BCD, low byte first
    static constexpr uint16_t kScore2 = 0x20FC;

    // Forget the game in progress: the machine was reset or a state loaded.
    void reset(const Machine& m) { running_ = m.peek(kGameMode) != 0; }
    // Call after each frame. True once, on the frame where a game ends.
    bool update(const Machine& m);

    int players() const { return players_; }
    int score(int player) const { return scores_[size_t(player)]; } // player 0 or 1

private:
    bool running_ = false;
    int players_ = 1;
    std::array<int, 2> scores_{};
};

} // namespace ae
