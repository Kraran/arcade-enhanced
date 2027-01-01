#include "core/games.h"

#include "core/path_utf8.h"

#include "core/machine.h"
#include "core/pacman.h"
#include "core/galaxian.h"
#include "core/astdelux.h"
#include "core/llander.h"
#include "core/galaga.h"
#include "core/berzerk.h"
#include "core/phoenix.h"
#include "core/spiders.h"
#include "core/shollow.h"
#include "core/scramble.h"
#include "core/defender.h"
#include "core/dkong.h"
#include "core/frogger.h"
#include "core/gorf.h"

#include <algorithm>
#include <cctype>

namespace ae {

namespace {

namespace fs = std::filesystem;

std::unique_ptr<Board> make_invaders() { return std::make_unique<Machine>(); }
std::unique_ptr<Board> make_pacman() { return std::make_unique<PacMan>(); }
std::unique_ptr<Board> make_galaxian() { return std::make_unique<Galaxian>(); }
std::unique_ptr<Board> make_moon_cresta() { return std::make_unique<Galaxian>(Galaxian::Variant::MoonCresta); }
std::unique_ptr<Board> make_astdelux() { return std::make_unique<AsteroidsDeluxe>(); }
std::unique_ptr<Board> make_llander() { return std::make_unique<LunarLander>(); }
std::unique_ptr<Board> make_galaga() { return std::make_unique<Galaga>(); }
std::unique_ptr<Board> make_berzerk() { return std::make_unique<Berzerk>(); }
std::unique_ptr<Board> make_phoenix() { return std::make_unique<Phoenix>(); }
std::unique_ptr<Board> make_dkong() { return std::make_unique<DonkeyKong>(); }
std::unique_ptr<Board> make_gorf() { return std::make_unique<Gorf>(); }
std::unique_ptr<Board> make_spiders() { return std::make_unique<Spiders>(); }
std::unique_ptr<Board> make_scramble() { return std::make_unique<Scramble>(); }
std::unique_ptr<Board> make_frogger() { return std::make_unique<Frogger>(); }
std::unique_ptr<Board> make_defender() { return std::make_unique<Defender>(); }
std::unique_ptr<Board> make_shollow() { return std::make_unique<SatansHollow>(); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

} // namespace

const std::vector<GameEntry>& game_catalogue() {
    static const std::vector<GameEntry> games = {
        // By release date (GameInfo::year and month); Pac-Man, 22 May 1980,
        // came just before Moon Cresta, June 1980.
        {&Machine::kInfo, {"invaders"}, &make_invaders},
        {&LunarLander::kInfo, {"llander"}, &make_llander},
        {&Galaxian::kInfo, {"galaxian", "galaxianm"}, &make_galaxian},
        {&PacMan::kInfo, {"pacman", "puckman"}, &make_pacman},
        {&Galaxian::kMoonCrestaInfo, {"mouncrst", "mooncrst"}, &make_moon_cresta},
        {&Berzerk::kInfo, {"berzerkf", "berzerk"}, &make_berzerk},
        {&Phoenix::kInfo, {"phoenix"}, &make_phoenix},
        {&Scramble::kInfo, {"scramblebf", "scramble", "scrambles", "scrambles2"}, &make_scramble},
        {&Defender::kInfo, {"defender"}, &make_defender},
        {&Gorf::kInfo, {"gorf"}, &make_gorf},
        {&AsteroidsDeluxe::kInfo, {"astdelux"}, &make_astdelux},
        {&DonkeyKong::kInfo, {"dkong"}, &make_dkong},
        {&Frogger::kInfo, {"frogger", "froggers1"}, &make_frogger},
        {&Galaga::kInfo, {"galaga"}, &make_galaga},
        {&Spiders::kInfo, {"spiders"}, &make_spiders},
        {&SatansHollow::kInfo, {"shollow"}, &make_shollow},
    };
    return games;
}

const GameEntry* find_game(std::string_view id) {
    for (const GameEntry& g : game_catalogue())
        if (id == g.info->id) return &g;
    return nullptr;
}

const GameEntry* game_for_rom_name(const fs::path& p) {
    const std::string stem = lower(p.has_extension() ? path_to_utf8(p.stem()) : path_to_utf8(p.filename()));
    for (const GameEntry& g : game_catalogue())
        for (const std::string& n : g.rom_names)
            if (stem == n) return &g;
    return nullptr;
}

std::string find_game_rom(const GameEntry& g, const std::vector<fs::path>& dirs, bool scan_others) {
    if (!g.available()) return {};
    std::unique_ptr<Board> probe = g.make();
    std::error_code ec;
    auto loads = [&](const fs::path& c) { return fs::exists(c, ec) && probe->load_roms(path_to_utf8(c)).ok; };
    for (const fs::path& d : dirs)
        for (const std::string& n : g.rom_names)
            for (const fs::path& c : {d / (n + ".zip"), d / n})
                if (loads(c)) return path_to_utf8(c);
    if (!scan_others) return {};
    for (const fs::path& d : dirs) {
        std::vector<fs::path> zips;
        for (const auto& e : fs::directory_iterator(d, ec))
            if (e.is_regular_file(ec) && lower(path_to_utf8(e.path().extension())) == ".zip" && !game_for_rom_name(e.path()))
                zips.push_back(e.path());
        std::sort(zips.begin(), zips.end());
        for (const fs::path& z : zips)
            if (loads(z)) return path_to_utf8(z);
    }
    return {};
}

fs::path rom_copy_name(const GameEntry& g, const fs::path& source) {
    if (game_for_rom_name(source) == &g && source.has_filename()) return source.filename();
    return path_from_utf8(g.rom_names.front() + ".zip");
}

} // namespace ae
