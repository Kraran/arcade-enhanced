// Saved states on disk: the state of the board (core/board.h) plus what the
// application remembers about the game, here whether the rewind was used (a
// game that went back in time does not enter the best scores).
//
// Files written before this wrapper are the bare board state: they still load,
// as a game without rewind. The rewind buffer in memory keeps bare board
// states too; only files go through this wrapper.
//
// Layout, little endian:
//   0  char[4]  "AEW1"
//   4  uint16   version of this wrapper (1)
//   6  uint16   header size in bytes (12, plus the progress), so that later
//               versions can add fields and older programs still find the board
//   8  uint32   flags, bit 0: the rewind was used
//                    bit 1: the game was played with cabinet rules other than
//                           the factory ones (it does not enter the best scores)
//   12 ...      progress: the counters of the run (core/achievements.h), if any
//   header size: board state
#pragma once

#include <cstdint>
#include <vector>

namespace ae {

struct SavedGame {
    std::vector<uint8_t> board; // bare board state
    bool rewind_used = false;
    bool rules_changed = false;
    std::vector<uint8_t> progress; // empty in the files of older versions
};

// Wraps a board state for a file.
std::vector<uint8_t> wrap_saved_game(const std::vector<uint8_t>& board, bool rewind_used, bool rules_changed = false,
                                     const std::vector<uint8_t>& progress = {});

// Unwraps a file. A bare board state (older versions) gives rewind_used =
// false and rules_changed = false. False when the file is a wrapper with a damaged header.
bool unwrap_saved_game(const std::vector<uint8_t>& file, SavedGame& out);

} // namespace ae
