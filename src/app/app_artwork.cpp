#include "app.h"

// Artwork: finding and loading the player's MAME artwork, its views, and what
// depends on it (colour overlay, DIP switches shown by the artwork).

namespace ae::app {

std::string App::find_artwork() const {
    const std::string id = info().id;
    // SDL_GetBasePath() ends with a separator: drop it, or the first
    // parent_path() would only remove that separator.
    fs::path dir = base_dir;
    if (!dir.has_filename()) dir = dir.parent_path();
    std::error_code ec;
    for (int up = 0; up < 4 && !dir.empty(); ++up) {
        fs::path a = up == 0 ? artwork_dir : dir / "artwork";
        for (const fs::path& c : {a / (id + ".zip"), a / id})
            if (fs::exists(c, ec)) return path_str(c);
        fs::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

std::vector<std::string> App::split_list(const std::string& s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find('|', a);
        if (b == std::string::npos) b = s.size();
        if (b > a) out.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return out;
}

std::string App::join_list(const std::vector<std::string>& v) {
    std::string s;
    for (const auto& x : v) s += (s.empty() ? "" : "|") + x;
    return s;
}

void App::select_artwork_view(const std::string& name) {
    const ae::layout::View* v = artwork.view(name);
    if (!v) return;
    settings.artwork_view = name;
    settings.artwork_hidden = join_list(v->hidden_by_default);
    rebuild_pending = true;
    if (rom_loaded) upload_frame();
}

std::string App::default_artwork_view() const {
    if (mooncrst() && artwork.view("Moon_Cresta_21:9")) return "Moon_Cresta_21:9";
    if (phoenix() && artwork.view("Phoenix_21:9")) return "Phoenix_21:9";
    const std::vector<std::string> names = artwork.view_names();
    for (const auto& n : names) {
        std::string low = n;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (low.find("wide") != std::string::npos || low.find("21:9") != std::string::npos) return n;
    }
    // Berzerk: without Franck's 21:9 view, hausjam's widescreen one (16:9)
    // rather than the 4:3 cabinet bezel MAME lists first.
    if (berzerk())
        for (const auto& n : names)
            if (n == "Hausjam_Artwork") return n;
    // Phoenix: hausjam's widescreen view (16:9) rather than the cocktail
    // table MAME lists first.
    if (phoenix())
        for (const auto& n : names)
            if (n == "Hausjam_Artwork") return n;
    // Donkey Kong: the same, hausjam's rather than the cabinet's bezel.
    if (dkong())
        for (const auto& n : names)
            if (n == "Hausjam_Artwork") return n;
    // Galaga: MAME's artwork has no wide view; without Franck's 21:9 one,
    // the Xbox Live Arcade view (16:9).
    if (galaga())
        for (const auto& n : names)
            if (n == "XBLA_Artwork") return n;
    return names.front();
}

bool App::load_artwork(const std::string& path) {
    if (path.empty()) {
        artwork.close();
        artwork_status = T("Aucun artwork trouvé", "No artwork found");
        rebuild_pending = true;
        return false;
    }
    std::string err;
    if (!artwork.open(path, err)) {
        SDL_Log("artwork %s: %s", path.c_str(), err.c_str());
        artwork_status = std::string(T("Artwork illisible : ", "Unreadable artwork: ")) + err;
        rebuild_pending = true;
        return false;
    }
    if (!artwork.view(settings.artwork_view)) {
        const auto name = default_artwork_view();
        // The supplied 21:9 bezels are framed on the game itself (Franck).
        // Phoenix 21:9: the game is at the bottom of a recess. The margin shows
        // its walls and stops at the edge of the art: more would add black bands.
        if (phoenix() && name == "Phoenix_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 4;
        }
        // Moon Cresta 21:9: the game fills its opening.
        if (mooncrst() && name == "Moon_Cresta_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
        }
        // Gorf 21:9: the same, at the bottom of a recess. The margin shows its
        // walls.
        if (gorf() && name == "Gorf_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 6;
        }
        // Berzerk 21:9: the game is sized to clear the robot's and
        // the hero's arms, which reach into the opening. The margin shows the
        // walls of the recess above and below it.
        if (berzerk() && name == "Berzerk_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 14;
        }
        // Donkey Kong 21:9: the same, at the bottom of a recess. The margin
        // shows its walls and the first of the stripes that go down to it.
        if (dkong() && name == "Donkey_Kong_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 10;
        }
        // Spiders 21:9: the game is at the bottom of a recess. The margin shows its
        // walls and, below it, the green panel whole.
        if (spiders() && name == "Spiders_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 11;
        }
        // Satan's Hollow 21:9: the game is at the bottom of a recess. The margin
        // shows its walls, the tridents' points and the flames at the bottom.
        if (shollow() && name == "Satans_Hollow_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 8;
        }
        // Scramble 21:9: the game is at the bottom of a recess. The margin shows its
        // walls, the nose of the ship above it and the flute player below.
        if (scramble() && name == "Scramble_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 16;
        }
        // Frogger 21:9: the game is at the bottom of a hole in the road. The margin
        // shows its walls and the road around it, short of the drawing's lower edge:
        // more would add a black band.
        if (frogger() && name == "Frogger_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 11;
        }
        // Lunar Lander 21:9: the lunar module panel, the game filling its opening.
        // The margin shows the panel whole on a 21:9 screen: all its instruments work.
        if (llander() && name == "Lunar_Module_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 5;
        }
        // The other wide bezels supplied with the program, framed as Franck
        // set them: Galaxian's game nearly fills the black centre, with a good
        // part of the planets above it. The view was "Upright_Artwork_Midway_Wide"
        // up to 1.4.1, with a smaller game: its new name makes these values
        // replace the ones saved for it.
        if (galaxian() && name == "Galaxian_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 98;
            settings.artwork_margin = 7;
        }
        // ... Space Invaders is framed on the game, a little art around it.
        if (invaders() && name == "Upright_Artwork_Midway_Wide") {
            settings.artwork_zoom = 2;
            settings.artwork_margin = 6;
        }
        // Galaga 21:9: the game is as tall as its opening. The margin shows the
        // recess around it and the copyright line just below.
        if (galaga() && name == "Galaga_21:9") {
            settings.artwork_zoom = 2;
            settings.artwork_screen_size = 100;
            settings.artwork_margin = 4;
        }
        select_artwork_view(name);
    }
    artwork_status = path_str(path_of(path).filename()) + " : " + std::to_string(artwork.view_names().size()) +
                     T(" vues", " views");
    SDL_Log("artwork: %s", path.c_str());
    rebuild_pending = true;
    if (rom_loaded) upload_frame();
    return true;
}

bool App::game_added() const { return artwork_screen || parallax_sky(); }

bool App::parallax_sky() const { return (gal_board() || galaga()) && settings.gal_stars && game_started; }

bool App::artwork_active() const {
    if (filming() && film->game_only) return false;
    return settings.artwork && artwork.loaded() && artwork.view(settings.artwork_view) != nullptr;
}

int App::effective_palette() const {
    if (settings.shown_palette() != 0 || !artwork_active()) return settings.shown_palette();
    const std::vector<std::string> hidden = split_list(settings.artwork_hidden);
    for (const auto& it : artwork.view(settings.artwork_view)->items)
        if (it.blend == ae::layout::Blend::Multiply &&
            std::find(hidden.begin(), hidden.end(), it.collection) == hidden.end())
            return kPaletteUnderOverlay;
    return 0;
}

uint32_t App::dip_port() const {
    if (!invaders()) return 0;
    return uint32_t((std::clamp(settings.lives, 3, 6) - 3) & 0x03) | (settings.bonus_at_1000 ? 0x08u : 0u);
}

std::string App::pretty(std::string s) {
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}

void App::install_artwork(const std::string& path) {
    std::error_code ec;
    fs::path src = path_of(path), dst = artwork_dir / (std::string(info().id) + ".zip");
    if (!fs::is_directory(src, ec) && !fs::equivalent(src, dst, ec)) {
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (!ec) src = dst;
    }
    settings.artwork = true;
    load_artwork(path_str(src));
    notify(artwork_status);
}

} // namespace ae::app
