#include "core/games.h"

#include "core/machine.h"

#include <algorithm>
#include <cctype>

namespace ae {

namespace {

namespace fs = std::filesystem;

// Drivers still to write are listed with their facts, so the selection
// screen can show them as coming.
const GameInfo kPacManInfo = {
    "pacman", "Pac-Man", "Namco", 1980, 224, 288, 60.606060, true, 999990,
};

std::unique_ptr<Board> make_invaders() { return std::make_unique<Machine>(); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

} // namespace

const std::vector<GameEntry>& game_catalogue() {
    static const std::vector<GameEntry> games = {
        {&Machine::kInfo, {"invaders"}, &make_invaders},
        {&kPacManInfo, {"pacman", "puckman"}, nullptr},
    };
    return games;
}

const GameEntry* find_game(std::string_view id) {
    for (const GameEntry& g : game_catalogue())
        if (id == g.info->id) return &g;
    return nullptr;
}

const GameEntry* game_for_rom_name(const fs::path& p) {
    const std::string stem = lower(p.has_extension() ? p.stem().string() : p.filename().string());
    for (const GameEntry& g : game_catalogue())
        for (const std::string& n : g.rom_names)
            if (stem == n) return &g;
    return nullptr;
}

std::string find_game_rom(const GameEntry& g, const std::vector<fs::path>& dirs, bool scan_others) {
    if (!g.available()) return {};
    std::unique_ptr<Board> probe = g.make();
    std::error_code ec;
    auto loads = [&](const fs::path& c) { return fs::exists(c, ec) && probe->load_roms(c.string()).ok; };
    for (const fs::path& d : dirs)
        for (const std::string& n : g.rom_names)
            for (const fs::path& c : {d / (n + ".zip"), d / n})
                if (loads(c)) return c.string();
    if (!scan_others) return {};
    for (const fs::path& d : dirs) {
        std::vector<fs::path> zips;
        for (const auto& e : fs::directory_iterator(d, ec))
            if (e.is_regular_file(ec) && lower(e.path().extension().string()) == ".zip" && !game_for_rom_name(e.path()))
                zips.push_back(e.path());
        std::sort(zips.begin(), zips.end());
        for (const fs::path& z : zips)
            if (loads(z)) return z.string();
    }
    return {};
}

} // namespace ae
