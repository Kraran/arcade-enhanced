// The games Arcade Enhanced knows, from the oldest to the newest: the
// order of the selection screen.
// Only the biggest arcade hits are added, one driver each (core/board.h).
#pragma once

#include "core/board.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ae {

struct GameEntry {
    const GameInfo* info;
    // ROM set names looked for in the roms folder, as MAME names them: the
    // first one is the usual set, the others are accepted versions.
    std::vector<std::string> rom_names;
    // Makes the game's board; nullptr while its driver is not written yet.
    std::unique_ptr<Board> (*make)();
    bool available() const { return make != nullptr; }
};

const std::vector<GameEntry>& game_catalogue();
const GameEntry* find_game(std::string_view id);
// The game a ROM set belongs to, from its file or folder name (pacman.zip...).
const GameEntry* game_for_rom_name(const std::filesystem::path& p);

// Looks for a game's ROM set in each folder: its set names first (.zip or a
// folder of loose chips), then, for `scan_others`, every other zip of the
// folder whose content loads as that game. Empty when none is found.
std::string find_game_rom(const GameEntry& g, const std::vector<std::filesystem::path>& dirs, bool scan_others);

// The name a ROM file picked elsewhere gets in the roms folder: its own name
// when it is one of the game's set names (puckman.zip stays puckman.zip, which
// find_game_rom finds), else the game's usual set name (pacman.zip), so that
// the game finds it at the next start without scanning every zip.
std::filesystem::path rom_copy_name(const GameEntry& g, const std::filesystem::path& source);

} // namespace ae
