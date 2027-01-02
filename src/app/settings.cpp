#include "settings.h"

#include "lang.h"
#include "theme.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

#include "core/atomic_file.h"

namespace ae {

namespace {

const char* kActionKey[kActionCount] = {"left", "right", "fire", "coin", "start1", "start2", "up", "down", "thrust", "shield",
                                         "hyperspace", "reverse"};
const char* kJoyRoleKey[kJoyRoleCount] = {"fire", "start1", "start2", "back", "menu"};

bool to_bool(const std::string& v) { return v == "1" || v == "true" || v == "yes"; }

} // namespace

const char* pad_button_string(SDL_GamepadButton b) {
    if (b == kPadLeftTrigger) return "lefttrigger";
    if (b == kPadRightTrigger) return "righttrigger";
    const char* n = SDL_GetGamepadStringForButton(b);
    return n ? n : "";
}

SDL_GamepadButton pad_button_from_string(const std::string& s) {
    if (s == "lefttrigger") return kPadLeftTrigger;
    if (s == "righttrigger") return kPadRightTrigger;
    return SDL_GetGamepadButtonFromString(s.c_str());
}

void Settings::reset_controls() {
    keys = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_SPACE,
            SDL_SCANCODE_5,    SDL_SCANCODE_1,     SDL_SCANCODE_2,
            SDL_SCANCODE_UP,   SDL_SCANCODE_DOWN,  SDL_SCANCODE_UP,
            SDL_SCANCODE_DOWN, SDL_SCANCODE_V,     SDL_SCANCODE_B};
    buttons = {SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_SOUTH,
               SDL_GAMEPAD_BUTTON_BACK,      SDL_GAMEPAD_BUTTON_START,      SDL_GAMEPAD_BUTTON_NORTH,
               SDL_GAMEPAD_BUTTON_DPAD_UP,   SDL_GAMEPAD_BUTTON_DPAD_DOWN,  SDL_GAMEPAD_BUTTON_EAST,
               SDL_GAMEPAD_BUTTON_WEST,      SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};
    // Trigger and thumb button of most sticks, then the usual Select / Start
    // places of generic USB pads (buttons 9 and 10, counted from 1).
    joy_buttons = {0, 9, 8, 1, 9};
}

namespace {
const char* profile_name(int p) {
    static const char* const kProfiles[] = {"original", "enhanced", "manual"};
    return kProfiles[std::clamp(p, 0, 2)];
}
} // namespace

namespace {
// The settings the profiles decide, by their names in the file.
const char* const kLookKeys[] = {"smoothing", "smooth_motion", "invader_poses", "invader_explosions", "persistence",
                                 "gal_stars", "gal_fx",        "vector_glow",   "ast_halo",           "ast_flame",
                                 "ast_colors", "ast_rocks",    "ll_stars",      "ll_pads",            "bz_rooms"};
// Those Original alone decides, and their values on the cabinet.
const std::pair<const char*, const char*> kExtras[] = {
    {"ast_gauge", "0"},  {"ll_fuel_alert", "0"}, {"ll_fuel_bonus", "0"}, {"bz_voice", "0"},      {"bz_counter", "0"},
    {"gorf_voice", "0"}, {"gorf_quick", "0"},    {"quick", "0"},         {"mc_clunk", "0"},      {"mc_flame", "0"},
    {"mc_counter", "0"}, {"dk_gauge", "0"},      {"dk_level22", "0"},    {"dk_time_alert", "0"},
    {"sp_web_alert", "0"}, {"df_alert", "0"}, {"df_panel", "0"}, {"sp_spider", "0"}, {"fr_frog", "0"}, {"sh_bezel", "0"}, {"sc_echo", "0"}, {"df_sound", "0"},
};
bool is_look(const std::string& key) {
    return std::any_of(std::begin(kLookKeys), std::end(kLookKeys), [&](const char* k) { return key == k; });
}
bool is_extra(const std::string& key) {
    return std::any_of(std::begin(kExtras), std::end(kExtras), [&](const auto& e) { return key == e.first; });
}
} // namespace

std::string Settings::pack(bool (*wanted)(const std::string&)) const {
    std::string out;
    for (const auto& [k, v] : game_values())
        if (wanted(k)) out += (out.empty() ? "" : " ") + k + ":" + v;
    return out;
}

void Settings::unpack(const std::string& packed, bool (*wanted)(const std::string&)) {
    std::istringstream in(packed);
    for (std::string item; in >> item;) {
        const auto colon = item.find(':');
        // Only the keys wanted: a file changed by hand sets nothing else from here.
        if (colon != std::string::npos && wanted(item.substr(0, colon)))
            set_game_value(item.substr(0, colon), item.substr(colon + 1));
    }
}

bool Settings::profile_matches() const {
    if (profile == ProfileManual) return true;
    Settings ref = *this;
    ref.apply_profile();
    if (ref.pack(is_extra) != pack(is_extra)) return false;
    return ref.smoothing == smoothing && ref.smooth_motion == smooth_motion && ref.invader_poses == invader_poses &&
           ref.persistence == persistence && (profile_pacman() || ref.invader_explosions == invader_explosions) &&
           ((active_game != "galaxian" && active_game != "mouncrst" && active_game != "galaga" && active_game != "phoenix" && active_game != "gorf" && active_game != "shollow" && active_game != "scramble" && active_game != "frogger" && active_game != "defender") || ref.gal_stars == gal_stars) &&
           ((active_game != "galaga" && active_game != "berzerkf" && active_game != "mouncrst" && active_game != "phoenix" && active_game != "dkong" && active_game != "gorf" && active_game != "spiders" && active_game != "shollow" && active_game != "scramble" && active_game != "frogger" && active_game != "defender") || ref.gal_fx == gal_fx) && ref.vector_glow == vector_glow &&
           (active_game != "astdelux" || (ref.ast_halo == ast_halo && ref.ast_rocks == ast_rocks)) &&
           ((active_game != "astdelux" && active_game != "llander") || (ref.ast_flame == ast_flame && ref.ast_colors == ast_colors)) &&
           (active_game != "llander" || (ref.ll_stars == ll_stars && ref.ll_pads == ll_pads)) &&
           (active_game != "berzerkf" || ref.bz_rooms == bz_rooms);
}

void Settings::apply_profile() {
    if (profile == ProfileOriginal) {
        const auto now = game_values();
        if (std::any_of(std::begin(kExtras), std::end(kExtras), [&](const auto& e) { return now.at(e.first) != e.second; }))
            kept_extras = pack(is_extra);
        for (const auto& [k, v] : kExtras) set_game_value(k, v);
        // What the cabinet showed: square pixels, the game's own steps and drawings, no afterglow.
        smoothing = 0;
        smooth_motion = false;
        invader_poses = false;
        invader_explosions = false;
        persistence = 0;
        gal_stars = false;
        gal_fx = false;
        ast_halo = false;
        ast_flame = false;
        ast_colors = false;
        ast_rocks = false;
        ll_stars = false;
        ll_pads = false;
        bz_rooms = false;
        vector_glow = 3; // the tube's own bloom
    } else if (profile == ProfileEnhanced) {
        unpack(kept_extras, is_extra); // back from Original
        kept_extras.clear();
        // Every improvement on, on square pixels (Franck prefers them unsmoothed).
        smoothing = 0;
        smooth_motion = true;
        invader_poses = true;
        invader_explosions = true;
        // The vector games: no afterglow by default (Franck), the lines stay
        // crisp; Galaga neither, its fast stars would streak.
        persistence = active_game == "astdelux" || active_game == "llander" || active_game == "galaga" ? 0 : 2;
        gal_stars = true;
        gal_fx = true;
        ast_halo = true;
        ast_flame = true;
        ast_colors = true;
        ast_rocks = true;
        ll_stars = true;
        ll_pads = true;
        bz_rooms = true;
        vector_glow = 5;
    }
}

void Settings::switch_profile(int p) {
    if (p == profile) return;
    const auto custom = [](const std::string& k) { return is_look(k) || is_extra(k); };
    if (profile == ProfileManual) custom_look = pack(custom);
    profile = p;
    apply_profile();
    if (p == ProfileManual && !custom_look.empty()) unpack(custom_look, custom);
}

const std::array<const char*, 57> Settings::kGameKeys = {
    "artwork", "artwork_view", "artwork_zoom", "artwork_hidden", "artwork_screen_size", "artwork_frame",
    "artwork_sides", "state_slot",
    "pac_lives", "pac_bonus", "pac_hard", "pac_alt_names",
    "gal_lives", "gal_bonus", "ast_gauge", "ll_fuel_alert", "bz_voice", "gorf_voice", "gorf_quick", "quick", "bz_counter", "mc_clunk", "mc_flame", "mc_counter", "mc_bonus",
    "ll_fuel_bonus", "dk_lives", "dk_bonus", "dk_gauge", "dk_level22", "dk_time_alert", "sp_web_alert", "df_alert", "df_panel", "sp_spider", "fr_frog", "sh_bezel", "sc_echo", "df_sound",
    // The picture profile and the settings it decides: each game has its own.
    "profile", "smoothing", "smooth_motion", "invader_poses", "invader_explosions", "persistence", "gal_stars", "gal_fx",
    "vector_glow", "ast_halo", "ast_flame", "ast_colors", "ast_rocks", "ll_stars", "ll_pads", "bz_rooms",
    "custom_look", "kept_extras",
};

std::map<std::string, std::string> Settings::game_values() const {
    return {
        {"artwork", artwork ? "1" : "0"},
        {"artwork_view", artwork_view},
        {"artwork_zoom", std::to_string(artwork_zoom)},
        {"artwork_hidden", artwork_hidden},
        {"artwork_screen_size", std::to_string(artwork_screen_size)},
        {"artwork_frame", std::to_string(artwork_margin)},
        {"artwork_sides", std::to_string(artwork_fill_sides)},
        {"state_slot", std::to_string(state_slot)},
        {"pac_lives", std::to_string(pac_lives)},
        {"pac_bonus", std::to_string(pac_bonus)},
        {"pac_hard", pac_hard ? "1" : "0"},
        {"pac_alt_names", pac_alt_names ? "1" : "0"},
        {"gal_lives", std::to_string(gal_lives)},
        {"gal_bonus", std::to_string(gal_bonus)},
        {"dk_lives", std::to_string(dk_lives)},
        {"dk_bonus", std::to_string(dk_bonus)},
        {"dk_gauge", dk_gauge ? "1" : "0"},
        {"dk_level22", dk_level22 ? "1" : "0"},
        {"dk_time_alert", dk_time_alert ? "1" : "0"},
        {"sp_web_alert", sp_web_alert ? "1" : "0"},
        {"df_alert", df_alert ? "1" : "0"},
        {"df_panel", df_panel ? "1" : "0"},
        {"sh_bezel", sh_bezel ? "1" : "0"},
        {"sp_spider", std::to_string(sp_spider)},
        {"fr_frog", std::to_string(fr_frog)},
        {"profile", profile_name(profile)},
        {"custom_look", custom_look},
        {"kept_extras", kept_extras},
        {"smoothing", std::to_string(smoothing)},
        {"smooth_motion", smooth_motion ? "1" : "0"},
        {"invader_poses", invader_poses ? "1" : "0"},
        {"invader_explosions", invader_explosions ? "1" : "0"},
        {"persistence", std::to_string(persistence)},
        {"gal_stars", gal_stars ? "1" : "0"},
        {"gal_fx", gal_fx ? "1" : "0"},
        {"vector_glow", std::to_string(vector_glow)},
        {"ast_halo", ast_halo ? "1" : "0"},
        {"ast_flame", ast_flame ? "1" : "0"},
        {"ast_colors", ast_colors ? "1" : "0"},
        {"ast_rocks", ast_rocks ? "1" : "0"},
        {"ast_gauge", ast_gauge ? "1" : "0"},
        {"ll_stars", ll_stars ? "1" : "0"},
        {"ll_pads", ll_pads ? "1" : "0"},
        {"ll_fuel_alert", ll_fuel_alert ? "1" : "0"},
        {"bz_voice", bz_voice ? "1" : "0"},
        {"gorf_voice", gorf_voice ? "1" : "0"},
        {"gorf_quick", gorf_quick ? "1" : "0"},
        {"quick", quick ? "1" : "0"},
        {"mc_clunk", mc_clunk ? "1" : "0"},
        {"mc_flame", mc_flame ? "1" : "0"},
        {"sc_echo", sc_echo ? "1" : "0"},
        {"df_sound", df_sound ? "1" : "0"},
        {"mc_counter", mc_counter ? "1" : "0"},
        {"mc_bonus", std::to_string(mc_bonus)},
        {"bz_counter", bz_counter ? "1" : "0"},
        {"bz_rooms", bz_rooms ? "1" : "0"},
        {"ll_fuel_bonus", std::to_string(ll_fuel_bonus)},
    };
}

void Settings::set_game_value(const std::string& k, const std::string& v) {
    const int n = std::atoi(v.c_str());
    if (k == "artwork") artwork = to_bool(v);
    else if (k == "artwork_view") artwork_view = v;
    else if (k == "artwork_zoom") artwork_zoom = std::clamp(n, 0, 2);
    else if (k == "artwork_hidden") artwork_hidden = v;
    else if (k == "artwork_screen_size") artwork_screen_size = std::clamp(n, 60, 100);
    else if (k == "artwork_frame") artwork_margin = std::clamp(n, 0, 20);
    else if (k == "artwork_sides") artwork_fill_sides = n >= 0 && n <= 2 ? n : 1;
    else if (k == "state_slot") state_slot = std::clamp(n, 1, 9);
    else if (k == "pac_lives") pac_lives = n == 1 || n == 2 || n == 3 || n == 5 ? n : 3;
    else if (k == "pac_bonus") pac_bonus = n == 0 || n == 10000 || n == 15000 || n == 20000 ? n : 10000;
    else if (k == "pac_hard") pac_hard = to_bool(v);
    else if (k == "pac_alt_names") pac_alt_names = to_bool(v);
    else if (k == "gal_lives") gal_lives = n == 2 || n == 3 ? n : 3;
    else if (k == "gal_bonus") gal_bonus = n == 7000 || n == 10000 || n == 12000 || n == 20000 ? n : 7000;
    else if (k == "dk_lives") dk_lives = n >= 3 && n <= 6 ? n : 3;
    else if (k == "dk_time_alert") dk_time_alert = to_bool(v);
    else if (k == "sh_bezel") sh_bezel = to_bool(v);
    else if (k == "sp_web_alert") sp_web_alert = to_bool(v);
    else if (k == "df_alert") df_alert = to_bool(v);
    else if (k == "df_panel") df_panel = to_bool(v);
    else if (k == "sp_spider") sp_spider = std::clamp(n, 0, 4);
    else if (k == "fr_frog") fr_frog = std::clamp(n, 0, 4);
    else if (k == "dk_level22") dk_level22 = to_bool(v);
    else if (k == "dk_gauge") dk_gauge = to_bool(v);
    else if (k == "dk_bonus") dk_bonus = n == 7000 || n == 10000 || n == 15000 || n == 20000 ? n : 7000;
    else if (k == "profile") profile = v == "original" ? ProfileOriginal : v == "enhanced" ? ProfileEnhanced : ProfileManual;
    else if (k == "custom_look") custom_look = v;
    else if (k == "kept_extras") kept_extras = v;
    else if (k == "smoothing") smoothing = std::clamp(n, 0, 3);
    else if (k == "smooth_motion") smooth_motion = to_bool(v);
    else if (k == "invader_poses") invader_poses = to_bool(v);
    else if (k == "invader_explosions") invader_explosions = to_bool(v);
    else if (k == "persistence") persistence = std::clamp(n, 0, 10);
    else if (k == "gal_stars") gal_stars = to_bool(v);
    else if (k == "gal_fx") gal_fx = to_bool(v);
    else if (k == "vector_glow") vector_glow = std::clamp(n, 0, 10);
    else if (k == "ast_halo") ast_halo = to_bool(v);
    else if (k == "ast_flame") ast_flame = to_bool(v);
    else if (k == "ast_colors") ast_colors = to_bool(v);
    else if (k == "ast_rocks") ast_rocks = to_bool(v);
    else if (k == "ast_gauge") ast_gauge = to_bool(v);
    else if (k == "ll_stars") ll_stars = to_bool(v);
    else if (k == "ll_pads") ll_pads = to_bool(v);
    else if (k == "ll_fuel_alert") ll_fuel_alert = to_bool(v);
    else if (k == "bz_voice") bz_voice = to_bool(v);
    else if (k == "gorf_voice") gorf_voice = to_bool(v);
    else if (k == "gorf_quick") gorf_quick = to_bool(v);
    else if (k == "quick") quick = to_bool(v);
    else if (k == "mc_clunk") mc_clunk = to_bool(v);
    else if (k == "mc_flame") mc_flame = to_bool(v);
    else if (k == "sc_echo") sc_echo = to_bool(v);
    else if (k == "df_sound") df_sound = to_bool(v);
    else if (k == "mc_counter") mc_counter = to_bool(v);
    else if (k == "mc_bonus") mc_bonus = n == 30000 || n == 50000 ? n : 30000;
    else if (k == "bz_counter") bz_counter = to_bool(v);
    else if (k == "bz_rooms") bz_rooms = to_bool(v);
    else if (k == "ll_fuel_bonus") ll_fuel_bonus = n >= 0 && n <= 3 ? n : 2;
}

void Settings::select_game(const std::string& id) {
    if (id == active_game) return;
    games[active_game] = game_values();
    // A file from before the profiles were kept for each game: the picture
    // settings were shared, so Pac-Man starts with those of Space Invaders
    // (nothing changes for anyone), until one of them is changed in Pac-Man.
    if (id == "pacman" && games["pacman"].find("profile") == games["pacman"].end()) {
        auto& pac = games["pacman"];
        const auto si = games["invaders"];
        for (const char* k : {"profile", "smoothing", "smooth_motion", "invader_poses", "invader_explosions", "persistence"})
            if (auto it = si.find(k); it != si.end()) pac[k] = it->second;
    }
    const Settings d;
    for (const auto& [k, v] : d.game_values()) set_game_value(k, v);
    // Lunar Lander: black at the sides (a blurred copy of the lamp panel
    // there looked like a ghost).
    if (id == "llander") artwork_fill_sides = 0;
    if (auto it = games.find(id); it != games.end())
        for (const auto& [k, v] : it->second) set_game_value(k, v);
    active_game = id;
}

bool Settings::load(const std::filesystem::path& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::map<std::string, std::string> kv;
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        // A file saved by a text editor may start with a UTF-8 byte order mark.
        if (first && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        first = false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    auto get = [&](const char* k) -> const std::string* {
        auto it = kv.find(k);
        return it == kv.end() ? nullptr : &it->second;
    };
    // Files written before profiles keep their own tuning: they load as Manual.
    profile = ProfileManual;
    if (auto v = get("profile")) {
        if (*v == "original") profile = ProfileOriginal;
        else if (*v == "enhanced") profile = ProfileEnhanced;
    }
    if (auto v = get("fullscreen")) fullscreen = to_bool(*v);
    if (auto v = get("mono")) palette = to_bool(*v) ? 1 : 0; // before 1.1
    if (auto v = get("palette")) palette = std::clamp(std::atoi(v->c_str()), 0, 5);
    if (auto v = get("exact_sync")) exact_sync = to_bool(*v);
    if (auto v = get("low_lag")) low_lag = to_bool(*v);
    if (auto v = get("frame_delay_ms")) frame_delay_ms = std::clamp(std::atoi(v->c_str()), 0, 12);
    if (auto v = get("show_stats")) show_stats = to_bool(*v) ? 2 : 0; // before 1.2: on/off
    if (auto v = get("stats")) show_stats = std::clamp(std::atoi(v->c_str()), 0, 2);
    if (auto v = get("volume")) volume = std::clamp(std::atoi(v->c_str()), 0, 100);
    if (auto v = get("muted")) muted = to_bool(*v);
    if (auto v = get("stereo")) stereo = std::clamp(std::atoi(v->c_str()), 0, 100);
    if (auto v = get("rumble")) rumble = std::clamp(std::atoi(v->c_str()), 0, 100);
    if (auto v = get("nintendo_confirm_a")) nintendo_confirm_a = to_bool(*v);
    if (auto v = get("pad_light")) pad_light = to_bool(*v);
    if (auto v = get("lives")) lives = std::clamp(std::atoi(v->c_str()), 3, 6);
    if (auto v = get("bonus_at_1000")) bonus_at_1000 = to_bool(*v);
    if (auto v = get("rewind_seconds")) {
        const int n = std::atoi(v->c_str());
        rewind_seconds = n == 0 || n == 10 || n == 20 || n == 30 || n == 60 ? n : 30;
    }
    if (auto v = get("fast_forward")) {
        const int n = std::atoi(v->c_str());
        fast_forward = n == 2 || n == 3 || n == 4 || n == 8 ? n : 3;
    }
    if (auto v = get("tate")) tate = *v == "right" ? 1 : *v == "left" ? 2 : 0;
    if (auto v = get("display")) display = std::max(1, std::atoi(v->c_str()));
    if (auto v = get("display_name")) display_name = *v;
    if (auto v = get("theme")) theme = theme_index(*v);
    if (auto v = get("menu_left")) menu_left = to_bool(*v);
    if (auto v = get("menu_autohide")) menu_autohide = to_bool(*v);
    if (auto v = get("language")) language = language_index(*v);
    if (auto v = get("game_language")) {
        // Unknown: the original texts.
        game_language = language_index(*v);
        if (game_language == kFrench && *v != "fr") game_language = kEnglish;
    }
    if (auto v = get("ui_sounds")) ui_sounds = to_bool(*v);
    if (auto v = get("video_game_only")) video_game_only = to_bool(*v);
    if (auto v = get("announce_achievements")) announce_achievements = to_bool(*v);
    if (auto v = get("integer_scale")) integer_scale = to_bool(*v);
    if (auto v = get("smoothing")) smoothing = std::clamp(std::atoi(v->c_str()), 0, 3);
    if (auto v = get("renderer")) renderer = *v;
    if (auto v = get("smooth_motion")) smooth_motion = to_bool(*v);
    if (auto v = get("invader_poses")) invader_poses = to_bool(*v);
    if (auto v = get("invader_explosions")) invader_explosions = to_bool(*v);
    if (auto v = get("persistence")) persistence = std::clamp(std::atoi(v->c_str()), 0, 10);
    // Per game: unprefixed keys are Space Invaders' (files from before the
    // game choice), "<set>.<key>" another game's.
    active_game = "invaders";
    games.clear();
    for (const char* k : kGameKeys)
        if (auto v = get(k)) set_game_value(k, *v);
    for (const auto& [key, value] : kv) {
        const auto dot = key.find('.');
        if (dot == std::string::npos) continue;
        const std::string id = key.substr(0, dot), k = key.substr(dot + 1);
        if (id == "key" || id == "pad" || id == "joy") continue;
        if (std::find_if(kGameKeys.begin(), kGameKeys.end(), [&](const char* g) { return k == g; }) != kGameKeys.end())
            games[id][k] = value;
    }
    if (auto v = get("last_game")) last_game = *v;
    if (auto v = get("crt")) crt = std::atoi(v->c_str()) > 0 || *v == "true";
    auto level = [&](const char* k, int& out) {
        if (auto v = get(k)) out = std::clamp(std::atoi(v->c_str()), 0, 10);
    };
    level("crt_scanlines", crt_scanlines);
    level("crt_mask", crt_mask);
    level("crt_glow", crt_glow);
    level("crt_curve", crt_curve);
    level("crt_vignette", crt_vignette);
    if (auto v = get("last_initials")) {
        if (v->size() == 3 && std::all_of(v->begin(), v->end(), [](char c) { return c >= 'A' && c <= 'Z'; }))
            last_initials = *v;
    }
    for (int i = 0; i < kActionCount; ++i) {
        if (auto v = get((std::string("key.") + kActionKey[i]).c_str())) {
            SDL_Scancode sc = SDL_GetScancodeFromName(v->c_str());
            if (sc != SDL_SCANCODE_UNKNOWN) keys[size_t(i)] = sc;
        }
        if (auto v = get((std::string("pad.") + kActionKey[i]).c_str())) {
            SDL_GamepadButton b = pad_button_from_string(*v);
            if (b != SDL_GAMEPAD_BUTTON_INVALID) buttons[size_t(i)] = b;
        }
    }
    for (int i = 0; i < kJoyRoleCount; ++i) {
        if (auto v = get((std::string("joy.") + kJoyRoleKey[i]).c_str()); v && !v->empty())
            joy_buttons[size_t(i)] = std::clamp(std::atoi(v->c_str()), 0, 127);
    }
    return true;
}

bool Settings::save(const std::filesystem::path& path) const {
    std::ostringstream out;
    std::ostream& f = out;
    f << "# Arcade Enhanced settings\n";
    f << "fullscreen=" << fullscreen << "\n";
    f << "tate=" << (tate == 1 ? "right" : tate == 2 ? "left" : "off") << "\n";
    f << "display=" << display << "\n";
    f << "display_name=" << display_name << "\n";
    f << "palette=" << palette << "\n";
    f << "exact_sync=" << exact_sync << "\n";
    f << "low_lag=" << low_lag << "\n";
    f << "frame_delay_ms=" << frame_delay_ms << "\n";
    f << "stats=" << show_stats << "\n";
    f << "volume=" << volume << "\n";
    f << "muted=" << muted << "\n";
    f << "stereo=" << stereo << "\n";
    f << "rumble=" << rumble << "\n";
    f << "nintendo_confirm_a=" << nintendo_confirm_a << "\n";
    f << "pad_light=" << pad_light << "\n";
    f << "lives=" << lives << "\n";
    f << "bonus_at_1000=" << bonus_at_1000 << "\n";
    f << "rewind_seconds=" << rewind_seconds << "\n";
    f << "fast_forward=" << fast_forward << "\n";
    f << "theme=" << ae::theme(theme).id << "\n";
    f << "menu_left=" << menu_left << "\n";
    f << "menu_autohide=" << menu_autohide << "\n";
    f << "language=" << kLanguages[std::clamp(language, 0, kLanguageCount - 1)].id << "\n";
    f << "game_language=" << kLanguages[std::clamp(game_language, 0, kLanguageCount - 1)].id << "\n";
    f << "ui_sounds=" << ui_sounds << "\n";
    f << "video_game_only=" << video_game_only << "\n";
    f << "announce_achievements=" << announce_achievements << "\n";
    f << "integer_scale=" << integer_scale << "\n";
    f << "renderer=" << renderer << "\n";
    auto all = games;
    all[active_game] = game_values();
    for (const auto& [id, values] : all)
        for (const auto& [k, v] : values) {
            // Space Invaders' cabinet rules have their own keys (lives, bonus_at_1000).
            if (id == "invaders" && k.rfind("pac_", 0) == 0) continue;
            f << (id == "invaders" ? "" : id + ".") << k << "=" << v << "\n";
        }
    f << "last_game=" << last_game << "\n";
    f << "crt=" << crt << "\n";
    f << "crt_scanlines=" << crt_scanlines << "\n";
    f << "crt_mask=" << crt_mask << "\n";
    f << "crt_glow=" << crt_glow << "\n";
    f << "crt_curve=" << crt_curve << "\n";
    f << "crt_vignette=" << crt_vignette << "\n";
    f << "last_initials=" << last_initials << "\n";
    for (int i = 0; i < kActionCount; ++i) {
        f << "key." << kActionKey[i] << "=" << SDL_GetScancodeName(keys[size_t(i)]) << "\n";
        f << "pad." << kActionKey[i] << "=" << pad_button_string(buttons[size_t(i)]) << "\n";
    }
    for (int i = 0; i < kJoyRoleCount; ++i) f << "joy." << kJoyRoleKey[i] << "=" << joy_buttons[size_t(i)] << "\n";
    const std::string bytes = out.str();
    // Closing a menu also calls save when nothing changed. Avoid forcing
    // a synchronous disk flush on the first frame of a game in that case.
    std::ifstream existing(path, std::ios::binary | std::ios::ate);
    if (existing && existing.tellg() == std::streamoff(bytes.size())) {
        std::string previous(bytes.size(), '\0');
        existing.seekg(0);
        if (existing.read(previous.data(), std::streamsize(previous.size())) && previous == bytes) return true;
    }
    existing.close();
    return write_file_atomic(path, bytes);
}

} // namespace ae
