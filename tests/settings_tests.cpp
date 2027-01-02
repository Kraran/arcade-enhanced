// Unit tests of the settings file (src/app/settings.cpp): defaults, write and
// read back, keys of older versions, invalid values, per-game values.
// No window: only SDL's name tables are used (keys, gamepad buttons), which
// need no SDL_Init.
//
// usage: ae_settings_tests

#include "app/lang.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/path_utf8.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

int checks = 0, failures = 0;

void check(bool ok, const char* what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("  FAIL: %s\n", what);
    }
}

fs::path dir() {
    static const fs::path d = [] {
        std::error_code ec;
        fs::path p = fs::temp_directory_path(ec) / "ae_settings_tests";
        fs::remove_all(p, ec);
        fs::create_directories(p, ec);
        return p;
    }();
    return d;
}

// Writes `text` as a settings file and loads it into a fresh Settings.
ae::Settings load_text(const std::string& text, bool* ok = nullptr) {
    const fs::path p = dir() / "in.ini";
    {
        std::ofstream f(p, std::ios::binary);
        f << text;
    }
    ae::Settings s;
    const bool r = s.load(p);
    if (ok) *ok = r;
    return s;
}

std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void test_defaults() {
    std::printf("defaults\n");
    ae::Settings s;
    check(!s.load(dir() / "missing.ini"), "a missing file is reported");
    check(s.profile == ae::ProfileEnhanced, "no file: Enhanced profile");
    check(s.volume == 70 && s.lives == 3 && s.rewind_seconds == 30 && s.fast_forward == 3, "no file: defaults kept");
    check(s.language == ae::kFrench, "no file: French");
    check(s.game_language == ae::kEnglish, "no file: games in English (original)");
    check(s.menu_autohide, "no file: the menu slides away during a game");
    check(s.keys[size_t(ae::Action::Fire)] == SDL_SCANCODE_SPACE, "default fire key: Space");
    check(s.buttons[size_t(ae::Action::Fire)] == SDL_GAMEPAD_BUTTON_SOUTH, "default fire button: south");
}

void test_round_trip() {
    std::printf("write and read back\n");
    ae::Settings a;
    a.profile = ae::ProfileOriginal;
    a.fullscreen = true;
    a.palette = 3;
    a.exact_sync = true;
    a.frame_delay_ms = 7;
    a.low_lag = false;
    a.show_stats = 1;
    a.volume = 42;
    a.muted = true;
    a.stereo = 55;
    a.rumble = 0;
    a.nintendo_confirm_a = false;
    a.pad_light = false;
    a.lives = 5;
    a.bonus_at_1000 = true;
    a.rewind_seconds = 60;
    a.fast_forward = 8;
    a.state_slot = 4;
    a.theme = ae::theme_count() - 1;
    a.menu_left = true;
    a.menu_autohide = false;
    a.language = ae::kTurkish;
    a.game_language = ae::kFrench;
    a.ui_sounds = false;
    a.announce_achievements = false;
    a.video_game_only = true;
    a.integer_scale = true;
    a.smoothing = 2;
    a.renderer = "direct3d11";
    a.smooth_motion = false;
    a.invader_poses = false;
    a.invader_explosions = false;
    a.persistence = 9;
    a.artwork = false;
    a.artwork_view = "Upright_Artwork";
    a.artwork_zoom = 1;
    a.artwork_screen_size = 77;
    a.artwork_margin = 11;
    a.artwork_fill_sides = 2;
    a.artwork_hidden = "Bezel|Overlay";
    a.crt = true;
    a.crt_scanlines = 1;
    a.crt_mask = 2;
    a.crt_glow = 3;
    a.crt_curve = 9;
    a.crt_vignette = 10;
    a.last_initials = "FFC";
    a.last_game = "pacman";
    a.keys[size_t(ae::Action::Fire)] = SDL_SCANCODE_LCTRL;
    a.buttons[size_t(ae::Action::Coin)] = ae::kPadRightTrigger;
    a.joy_buttons[size_t(ae::JoyRole::Menu)] = 11;
    const fs::path p = dir() / "round.ini";
    check(a.save(p), "saved");

    ae::Settings b;
    check(b.load(p), "loaded");
    check(b.profile == a.profile && b.fullscreen && b.palette == 3 && b.exact_sync && b.frame_delay_ms == 7 && !b.low_lag &&
              b.show_stats == 1,
          "picture and timing");
    check(b.volume == 42 && b.muted && b.stereo == 55 && b.rumble == 0 && !b.nintendo_confirm_a && !b.pad_light,
          "sound and controllers");
    check(b.lives == 5 && b.bonus_at_1000 && b.rewind_seconds == 60 && b.fast_forward == 8 && b.state_slot == 4,
          "rules, rewind, slot");
    check(b.theme == a.theme && b.menu_left && !b.menu_autohide && b.language == ae::kTurkish && !b.ui_sounds &&
              !b.announce_achievements && b.video_game_only &&
              b.game_language == ae::kFrench,
          "interface");
    check(b.integer_scale && b.smoothing == 2 && b.renderer == "direct3d11" && !b.smooth_motion && !b.invader_poses &&
              !b.invader_explosions && b.persistence == 9,
          "scaling and motion");
    check(!b.artwork && b.artwork_view == "Upright_Artwork" && b.artwork_zoom == 1 && b.artwork_screen_size == 77 &&
              b.artwork_margin == 11 && b.artwork_fill_sides == 2 && b.artwork_hidden == "Bezel|Overlay",
          "artwork");
    check(b.crt && b.crt_scanlines == 1 && b.crt_mask == 2 && b.crt_glow == 3 && b.crt_curve == 9 && b.crt_vignette == 10,
          "CRT");
    check(b.last_initials == "FFC" && b.last_game == "pacman", "initials and last game");
    check(b.keys == a.keys && b.buttons == a.buttons && b.joy_buttons == a.joy_buttons, "keys, buttons, joystick");
    check(read(p).find("pad.coin=righttrigger") != std::string::npos, "a trigger is written by its name");

    // Saving again gives the same file.
    const fs::path p2 = dir() / "round2.ini";
    check(b.save(p2) && read(p2) == read(p), "same file after a second round trip");
}

void test_old_keys() {
    std::printf("keys of older versions\n");
    bool ok = false;
    ae::Settings s = load_text("# before 1.1\nmono=1\nshow_stats=1\nvolume=50\n", &ok);
    check(ok, "an old file loads");
    check(s.profile == ae::ProfileManual, "no profile key: Manual (the old tuning is kept)");
    check(s.palette == 1, "mono=1 -> white palette");
    check(s.show_stats == 2, "show_stats=1 -> full details");
    check(s.volume == 50, "other keys read as usual");
    s = load_text("mono=1\npalette=4\nshow_stats=1\nstats=1\n");
    check(s.palette == 4 && s.show_stats == 1, "the new keys win over the old ones");
    s = load_text("profile=enhanced\n");
    check(s.profile == ae::ProfileEnhanced, "profile=enhanced");

    // Before the game choice, the artwork keys had no prefix: Space Invaders'.
    s = load_text("artwork_view=Cocktail\nstate_slot=3\npacman.artwork_view=Pac\npacman.state_slot=7\n");
    check(s.active_game == "invaders" && s.artwork_view == "Cocktail" && s.state_slot == 3, "unprefixed: Space Invaders");
    s.select_game("pacman");
    check(s.artwork_view == "Pac" && s.state_slot == 7, "pacman.<key>: Pac-Man's");
    s.select_game("invaders");
    check(s.artwork_view == "Cocktail" && s.state_slot == 3, "back to Space Invaders' values");
    s.select_game("pacman");
    s.select_game("digdug");
    check(s.artwork_view.empty() && s.state_slot == 1, "a game never played: defaults");
    check(s.artwork_zoom == 2, "framing: the game by default");
    s.select_game("galaga");
    check(s.artwork_zoom == 2, "Galaga: the game by default");
    s.select_game("llander");
    check(s.artwork_zoom == 2 && s.artwork_fill_sides == 0, "Lunar Lander: the game, black sides by default");
    s = load_text("llander.artwork_zoom=1\n");
    s.select_game("llander");
    check(s.artwork_zoom == 1, "Lunar Lander: the framing chosen is kept");
}

void test_invalid_values() {
    std::printf("invalid values\n");
    ae::Settings s = load_text("\xEF\xBB\xBFvolume=500\r\n"
                               "lives=1\r\n"
                               "rewind_seconds=15\r\n"
                               "fast_forward=5\r\n"
                               "frame_delay_ms=-4\r\n"
                               "palette=99\r\n"
                               "smoothing=7\r\n"
                               "persistence=abc\r\n"
                               "language=xx\r\n"
                               "game_language=yy\r\n"
                               "theme=no-such-theme\r\n"
                               "last_initials=ab1\r\n"
                               "key.fire=NoSuchKey\r\n"
                               "pad.fire=bogus\r\n"
                               "joy.fire=999\r\n"
                               "joy.menu=\r\n"
                               "artwork_sides=7\r\n"
                               "artwork_screen_size=10\r\n"
                               "state_slot=0\r\n"
                               "no equals sign\r\n"
                               "=empty key\r\n"
                               "stereo=60\r\n");
    check(s.volume == 100, "volume clamped to 100 (first line after a UTF-8 byte order mark)");
    check(s.lives == 3, "lives clamped to 3");
    check(s.rewind_seconds == 30, "rewind: an unknown length gives 30 s");
    check(s.fast_forward == 3, "fast forward: an unknown speed gives x3");
    check(s.frame_delay_ms == 0, "negative delay clamped to 0");
    check(s.palette == 5, "palette clamped");
    check(s.smoothing == 3, "smoothing clamped");
    check(s.persistence == 0, "not a number: 0");
    check(s.language == ae::kFrench, "unknown language: French");
    check(s.game_language == ae::kEnglish, "unknown game language: the original English");
    check(s.theme == 0, "unknown theme: the first one");
    check(s.last_initials == "AAA", "initials other than 3 capitals are refused");
    check(s.keys[size_t(ae::Action::Fire)] == SDL_SCANCODE_SPACE, "unknown key name: default kept");
    check(s.buttons[size_t(ae::Action::Fire)] == SDL_GAMEPAD_BUTTON_SOUTH, "unknown button name: default kept");
    check(s.joy_buttons[size_t(ae::JoyRole::Fire)] == 127, "joystick button clamped to 127");
    check(s.joy_buttons[size_t(ae::JoyRole::Menu)] == 9, "empty joystick button: default kept");
    check(s.artwork_fill_sides == 1 && s.artwork_screen_size == 60 && s.state_slot == 1, "per-game values clamped");
    check(s.stereo == 60, "Windows line ends, lines without '=' ignored, the rest read");
}

void test_unicode_path() {
    std::printf("folder with accents\n");
    const fs::path d = dir() / ae::path_from_utf8("Fran\xC3\xA7ois_\xE6\x97\xA5\xE6\x9C\xAC");
    std::error_code ec;
    fs::create_directories(d, ec);
    ae::Settings a;
    a.volume = 13;
    check(a.save(d / "settings.ini"), "saved in a folder with accents");
    ae::Settings b;
    check(b.load(d / "settings.ini") && b.volume == 13, "read from a folder with accents");
}

} // namespace

void test_profiles_per_game() {
    std::printf("profiles kept for each game\n");
    const fs::path p = dir() / "profiles.ini";
    // An old file: the profile and the picture settings were shared.
    {
        std::ofstream f(p);
        f << "profile=original\nsmoothing=0\nsmooth_motion=0\ninvader_poses=0\ninvader_explosions=0\npersistence=0\n";
    }
    ae::Settings s;
    check(s.load(p), "old file loads");
    check(s.profile == ae::ProfileOriginal && !s.smooth_motion && s.persistence == 0, "Space Invaders: Original");
    s.select_game("pacman");
    s.apply_profile();
    check(s.profile == ae::ProfileOriginal && !s.smooth_motion && !s.invader_poses && s.persistence == 0,
          "Pac-Man starts with the shared profile of before: Original");
    // Pac-Man goes to Enhanced: Space Invaders stays Original.
    s.profile = ae::ProfileEnhanced;
    s.apply_profile();
    check(s.smooth_motion && s.invader_poses && s.persistence == 2, "Pac-Man: Enhanced, every improvement");
    s.select_game("invaders");
    s.apply_profile();
    check(s.profile == ae::ProfileOriginal && !s.smooth_motion && s.persistence == 0, "Space Invaders: still Original");
    // Space Invaders goes to Custom; Pac-Man keeps Enhanced.
    s.profile = ae::ProfileManual;
    s.persistence = 5;
    s.select_game("pacman");
    s.apply_profile();
    check(s.profile == ae::ProfileEnhanced && s.persistence == 2, "Pac-Man: still Enhanced");
    check(s.save(p), "saved");
    ae::Settings b;
    check(b.load(p), "loaded again");
    check(b.active_game == "invaders" && b.profile == ae::ProfileManual && b.persistence == 5, "Space Invaders: Custom, 5");
    b.select_game("pacman");
    b.apply_profile();
    check(b.profile == ae::ProfileEnhanced && b.persistence == 2 && b.smooth_motion, "Pac-Man: Enhanced after a round trip");
    {
        // The switch of the menu: Custom finds its own tuning again.
        ae::Settings v;
        v.switch_profile(ae::ProfileOriginal);
        v.switch_profile(ae::ProfileManual);
        check(!v.smooth_motion && v.persistence == 0, "Custom never tuned: starts from the profile it leaves");
        v.smooth_motion = true;
        v.persistence = 7;
        v.smoothing = 2;
        v.switch_profile(ae::ProfileEnhanced);
        check(v.persistence == 2 && v.smoothing == 0 && v.profile_matches(), "Enhanced over a tuned Custom");
        v.switch_profile(ae::ProfileOriginal);
        v.select_game("galaxian");
        v.apply_profile();
        v.switch_profile(ae::ProfileManual);
        check(v.persistence == 2, "Custom's tuning is each game's own");
        v.select_game("invaders");
        check(v.save(p), "saved");
        ae::Settings r;
        check(r.load(p) && r.profile == ae::ProfileOriginal && r.persistence == 0, "Original after a round trip");
        r.switch_profile(ae::ProfileManual);
        check(r.persistence == 7 && r.smoothing == 2 && r.smooth_motion && !r.invader_poses, "Custom's tuning back after a round trip");
        r.custom_look = "volume:3 persistence:99 bad";
        r.profile = ae::ProfileOriginal;
        r.switch_profile(ae::ProfileManual);
        check(r.persistence == 10 && r.volume != 3, "a file changed by hand sets only the picture, within its range");
    }
    {
        // Original is the cabinet as it was; the player's choices come back with Enhanced.
        ae::Settings v;
        v.game_language = 1;
        v.palette = 3;
        v.select_game("gorf");
        v.apply_profile();
        v.gorf_voice = true;
        v.mc_counter = false;
        check(v.profile_matches(), "Enhanced leaves the voice and the counters to the player");
        v.switch_profile(ae::ProfileOriginal);
        check(!v.gorf_voice && !v.gorf_quick && !v.quick && !v.mc_clunk && !v.mc_flame && !v.dk_level22 && !v.dk_gauge &&
                  !v.dk_time_alert && !v.sp_web_alert && !v.df_alert && !v.df_panel && v.sp_spider == 0 && v.fr_frog == 0 && !v.sh_bezel && !v.sc_echo && !v.df_sound && !v.ast_gauge, "Original: the cabinet's voice and pace, nothing added");
        check(v.shown_stereo() == 0 && v.shown_palette() == 0 && v.shown_game_language() == 0, "Original: mono, its own colours and texts");
        v.apply_profile(); // the game chosen again
        check(v.save(p), "saved");
        ae::Settings r;
        check(r.load(p), "loaded");
        r.select_game("gorf");
        r.apply_profile();
        check(!r.gorf_voice && !r.mc_clunk, "Original after a round trip");
        r.gorf_quick = true;
        check(!r.profile_matches(), "a smooth pace: no longer Original");
        r.gorf_quick = false;
        r.switch_profile(ae::ProfileEnhanced);
        check(r.gorf_voice && r.gorf_quick && r.quick && r.mc_clunk && !r.mc_counter && r.dk_level22, "Enhanced: the player's choices are back");
        check(r.shown_stereo() == 100 && r.shown_palette() == 3 && r.shown_game_language() == 1, "Enhanced: stereo, colours and language back");
        // An Original of before, saved with the gauges on.
        ae::Settings old = load_text("dkong.profile=original\ndkong.dk_gauge=1\ndkong.dk_level22=0\n");
        old.select_game("dkong");
        old.apply_profile();
        check(!old.dk_gauge, "an older Original loses the gauge");
        old.switch_profile(ae::ProfileEnhanced);
        check(old.dk_gauge && !old.dk_level22, "and Enhanced finds it again");
    }
    {
        ae::Settings v;
        v.select_game("astdelux");
        v.profile = ae::ProfileEnhanced;
        v.apply_profile();
        check(v.persistence == 0 && v.profile_matches(), "Asteroids Deluxe: Enhanced, no afterglow by default");
        check(v.ast_halo && v.ast_gauge && v.ast_flame && v.ast_colors && v.ast_rocks, "Asteroids Deluxe: Enhanced, the shield's halo and gauge, the lively flame, the varied rocks");
        v.ast_halo = false;
        check(!v.profile_matches(), "Asteroids Deluxe: no halo, no longer Enhanced");
        v.ast_gauge = false;
        v.profile = ae::ProfileOriginal;
        v.apply_profile();
        check(!v.ast_halo && !v.ast_flame && !v.ast_colors && !v.ast_rocks && !v.ast_gauge && v.profile_matches(), "Asteroids Deluxe: Original, no halo, the game's flame, no gauge");
        v.ast_flame = true;
        check(!v.profile_matches(), "Asteroids Deluxe: the lively flame alone, no longer Original");
        v.ast_flame = false;
        v.ast_colors = true;
        check(!v.profile_matches(), "Asteroids Deluxe: colours alone, no longer Original");
        v.ast_colors = false;
        v.ast_rocks = true;
        check(!v.profile_matches(), "Asteroids Deluxe: varied rocks alone, no longer Original");
        v.ast_rocks = false;
        v.select_game("invaders");
        v.select_game("astdelux");
        check(!v.ast_gauge && !v.ast_halo, "Asteroids Deluxe: its shield settings kept for it");
    }
    {
        // Lunar Lander: the starry sky and the lit landing sites follow the
        // profile; the low fuel alert and the fuel bonus go with Original only.
        ae::Settings v;
        v.select_game("llander");
        v.profile = ae::ProfileEnhanced;
        v.apply_profile();
        check(v.ll_stars && v.ll_pads && v.ll_fuel_alert && v.profile_matches(), "Lunar Lander: Enhanced, stars and lit sites");
        v.ll_stars = false;
        check(!v.profile_matches(), "Lunar Lander: no stars, no longer Enhanced");
        v.profile = ae::ProfileOriginal;
        v.apply_profile();
        check(!v.ll_stars && !v.ll_pads && !v.ll_fuel_alert && v.ll_fuel_bonus == 0 && v.profile_matches(), "Lunar Lander: Original, the game's sky and sites, no alert, no fuel bonus");
        v.ll_pads = true;
        check(!v.profile_matches(), "Lunar Lander: lit sites alone, no longer Original");
        check(ae::Settings().ll_fuel_bonus == 2, "Lunar Lander: fuel bonus 2 per point by default");
        v.ll_fuel_alert = false;
        v.ll_fuel_bonus = 0;
        v.select_game("invaders");
        v.select_game("llander");
        check(v.ll_pads && !v.ll_fuel_alert && v.ll_fuel_bonus == 0, "Lunar Lander: its settings kept for it");
        ae::Settings bad = load_text("llander.ll_fuel_bonus=7\n");
        bad.select_game("llander");
        check(bad.ll_fuel_bonus == 2, "Lunar Lander: unknown fuel bonus, the default");
    }
    // Pac-Man: a line changed by hand makes it Custom; the explosions of Space Invaders do not count.
    b.smooth_motion = false;
    check(!b.profile_matches(), "Pac-Man: a changed line, no longer the profile");
    b.smooth_motion = true;
    b.invader_explosions = false;
    check(b.profile_matches(), "Pac-Man: the explosions of Space Invaders are not part of its profile");
    b.profile = ae::ProfileOriginal;
    b.apply_profile();
    check(!b.smooth_motion && !b.invader_poses && b.smoothing == 0 && b.persistence == 0, "Pac-Man: Original, all off");
    check(b.profile_matches(), "Pac-Man: Original matches");
    // The cabinet rules are not touched by the profiles.
    b.pac_lives = 5;
    b.profile = ae::ProfileEnhanced;
    b.apply_profile();
    check(b.pac_lives == 5, "the cabinet rules stay as they are");
}

void test_pacman_rules() {
    std::printf("Pac-Man cabinet rules (per game)\n");
    ae::Settings d;
    check(d.pac_lives == 3 && d.pac_bonus == 10000 && !d.pac_hard && !d.pac_alt_names,
          "defaults: 3 lives, bonus at 10000, normal difficulty, normal ghost names (factory DIPs)");

    ae::Settings s;
    s.select_game("pacman");
    s.pac_lives = 5;
    s.pac_bonus = 0;
    s.pac_hard = true;
    s.pac_alt_names = true;
    const auto p = dir() / "pac_rules.ini";
    check(s.save(p), "saved");
    const std::string text = read(p);
    check(text.find("pacman.pac_lives=5") != std::string::npos && text.find("pacman.pac_bonus=0") != std::string::npos &&
              text.find("pacman.pac_hard=1") != std::string::npos && text.find("pacman.pac_alt_names=1") != std::string::npos,
          "written with the pacman. prefix");
    check(text.find("\npac_lives=") == std::string::npos, "no unprefixed Pac-Man rule for Space Invaders");

    ae::Settings b;
    check(b.load(p), "loaded");
    check(b.active_game == "invaders" && b.pac_lives == 3 && b.pac_bonus == 10000 && !b.pac_hard && !b.pac_alt_names,
          "Space Invaders is current: Pac-Man's rules are not its own");
    b.select_game("pacman");
    check(b.pac_lives == 5 && b.pac_bonus == 0 && b.pac_hard && b.pac_alt_names, "Pac-Man gets its rules back");
    b.select_game("invaders");
    check(b.pac_lives == 3 && !b.pac_hard, "back to Space Invaders: defaults");
    b.select_game("pacman");
    check(b.pac_lives == 5 && b.pac_bonus == 0, "and to Pac-Man again");

    // Bad values: the factory setting.
    ae::Settings bad = load_text("pacman.pac_lives=4\npacman.pac_bonus=5000\npacman.pac_hard=1\n");
    bad.select_game("pacman");
    check(bad.pac_lives == 3 && bad.pac_bonus == 10000 && bad.pac_hard, "unknown lives or bonus: the default, others kept");
}

void test_galaxian_rules() {
    std::printf("Galaxian cabinet rules (per game)\n");
    ae::Settings d;
    check(d.gal_lives == 3 && d.gal_bonus == 7000, "defaults: 3 lives, bonus at 7000 (factory DIPs)");
    ae::Settings s;
    s.select_game("galaxian");
    s.gal_lives = 2;
    s.gal_bonus = 12000;
    const auto p = dir() / "gal_rules.ini";
    check(s.save(p), "saved");
    const std::string text = read(p);
    check(text.find("galaxian.gal_lives=2") != std::string::npos && text.find("galaxian.gal_bonus=12000") != std::string::npos,
          "written with the galaxian. prefix");
    ae::Settings b;
    check(b.load(p), "loaded");
    check(b.gal_lives == 3 && b.gal_bonus == 7000, "Space Invaders is current: Galaxian's rules are not its own");
    b.select_game("galaxian");
    check(b.gal_lives == 2 && b.gal_bonus == 12000, "Galaxian gets its rules back");
    ae::Settings bad = load_text("galaxian.gal_lives=5\ngalaxian.gal_bonus=15000\n");
    bad.select_game("galaxian");
    check(bad.gal_lives == 3 && bad.gal_bonus == 7000, "unknown lives or bonus: the default");
    // Donkey Kong: 3 to 6 lives, extra life at 7000, 10000, 15000 or 20000.
    check(d.dk_lives == 3 && d.dk_bonus == 7000, "Donkey Kong defaults: 3 lives, bonus at 7000");
    ae::Settings dk = load_text("dkong.dk_lives=5\ndkong.dk_bonus=15000\n");
    check(dk.dk_lives == 3 && dk.dk_bonus == 7000, "Donkey Kong's rules are its own");
    dk.select_game("dkong");
    check(dk.dk_lives == 5 && dk.dk_bonus == 15000, "Donkey Kong gets its rules back");
    dk = load_text("dkong.dk_lives=9\ndkong.dk_bonus=12000\n");
    dk.select_game("dkong");
    check(dk.dk_lives == 3 && dk.dk_bonus == 7000, "unknown lives or bonus: the default");
    // Donkey Kong's level 22: repaired unless told otherwise, whatever the profile.
    check(d.dk_level22, "Donkey Kong default: level 22 repaired");
    dk = load_text("dkong.dk_level22=0\n");
    dk.select_game("dkong");
    dk.profile = ae::ProfileOriginal;
    dk.apply_profile();
    check(!dk.dk_level22 && dk.profile_matches(), "Donkey Kong gets its level 22 back as it was");
    // Gorf's missions: at an even pace unless told otherwise.
    check(d.gorf_quick, "Gorf default: an even pace");
    dk = load_text("gorf.gorf_quick=0\n");
    check(dk.gorf_quick, "Gorf's pace is its own");
    dk.select_game("gorf");
    check(!dk.gorf_quick, "Gorf gets its original pace back");
    // The same for the other games whose processor falls behind.
    check(d.quick, "default: no frame lost");
    dk = load_text("astdelux.quick=0\n");
    check(dk.quick, "Asteroids Deluxe's pace is its own");
    dk.select_game("astdelux");
    check(!dk.quick, "Asteroids Deluxe gets its original pace back");
    check(d.dk_time_alert, "Donkey Kong default: the time alert");
    dk = load_text("dkong.dk_time_alert=0\n");
    check(dk.dk_time_alert, "Donkey Kong's time alert is its own");
    dk.select_game("dkong");
    check(!dk.dk_time_alert, "Donkey Kong gets its time alert back");
    check(d.sp_web_alert, "Spiders default: the web alert");
    dk = load_text("spiders.sp_web_alert=0\n");
    check(dk.sp_web_alert, "Spiders' web alert is its own");
    dk.select_game("spiders");
    check(!dk.sp_web_alert, "Spiders gets its web alert back");
    check(d.sh_bezel, "Satan's Hollow default: its bezel alive");
    dk = load_text("shollow.sh_bezel=0\n");
    check(dk.sh_bezel, "Satan's Hollow's bezel is its own");
    dk.select_game("shollow");
    check(!dk.sh_bezel, "Satan's Hollow gets its bezel back");
    dk = load_text("gorf.sh_bezel=0\n");
    dk.select_game("gorf");
    check(!dk.sh_bezel, "Gorf's living bezel is its own setting");
    dk.select_game("shollow");
    check(dk.sh_bezel, "... and leaves Satan's Hollow's alone");
    dk = load_text("dkong.sh_bezel=0\n");
    dk.select_game("dkong");
    check(!dk.sh_bezel, "Donkey Kong's living bezel is its own setting");
    dk = load_text("llander.sh_bezel=0\n");
    dk.select_game("llander");
    check(!dk.sh_bezel, "Lunar Lander's living bezel is its own setting");
    dk = load_text("galaxian.sh_bezel=0\n");
    dk.select_game("galaxian");
    check(!dk.sh_bezel, "Galaxian's living bezel is its own setting");
    dk = load_text("phoenix.sh_bezel=0\n");
    dk.select_game("phoenix");
    check(!dk.sh_bezel, "Phoenix's living bezel is its own setting");
    dk = load_text("galaga.sh_bezel=0\n");
    dk.select_game("galaga");
    check(!dk.sh_bezel, "Galaga's living bezel is its own setting");
    dk = load_text("astdelux.sh_bezel=0\n");
    dk.select_game("astdelux");
    check(!dk.sh_bezel, "Asteroids Deluxe's living bezel is its own setting");
    dk = load_text("pacman.sh_bezel=0\n");
    dk.select_game("pacman");
    check(!dk.sh_bezel, "Pac-Man's living bezel is its own setting");
    dk = load_text("scramble.sh_bezel=0\n");
    dk.select_game("scramble");
    check(!dk.sh_bezel, "Scramble's living bezel is its own setting");
    check(d.sp_spider == 1, "Spiders default: a spider by chance on the bezel");
    dk = load_text("spiders.sp_spider=3\n");
    dk.select_game("spiders");
    check(dk.sp_spider == 3, "Spiders gets its chosen spider back");
    dk = load_text("spiders.sp_spider=9\n");
    dk.select_game("spiders");
    check(dk.sp_spider == 4, "Spiders: only the kinds there are");
    check(d.fr_frog == 1, "Frogger default: a frog by chance on the bezel");
    dk = load_text("frogger.fr_frog=3\n");
    dk.select_game("frogger");
    check(dk.fr_frog == 3, "Frogger gets its chosen frog back");
    dk = load_text("frogger.fr_frog=9\n");
    dk.select_game("frogger");
    check(dk.fr_frog == 4, "Frogger: only the kinds there are");
    // Donkey Kong's lights follow the profile, the hammer's gauge does not.
    dk = load_text("dkong.dk_gauge=0\n");
    check(dk.dk_gauge, "Donkey Kong's gauge is its own");
    dk.select_game("dkong");
    dk.profile = ae::ProfileEnhanced;
    dk.apply_profile();
    check(!dk.dk_gauge && dk.gal_fx && dk.profile_matches(), "Donkey Kong: Enhanced, its lights; the gauge is apart");
    dk.gal_fx = false;
    check(!dk.profile_matches(), "Donkey Kong: without its lights, not the profile any more");
    // Moon Cresta: extra life at 30000 (factory) or 50000.
    check(d.mc_bonus == 30000, "Moon Cresta default: extra life at 30000");
    ae::Settings ms;
    ms.select_game("mouncrst");
    ms.mc_bonus = 50000;
    const auto mp = dir() / "mc_rules.ini";
    check(ms.save(mp), "Moon Cresta rules saved");
    const std::string mtext = read(mp);
    check(mtext.find("mouncrst.mc_bonus=50000") != std::string::npos, "Moon Cresta bonus saved under its game");
    ae::Settings mb;
    check(mb.load(mp), "Moon Cresta rules loaded");
    check(mb.mc_bonus == 30000, "Space Invaders is current: Moon Cresta's bonus is not its own");
    mb.select_game("mouncrst");
    check(mb.mc_bonus == 50000, "Moon Cresta gets its bonus back");
    ae::Settings mbad = load_text("mouncrst.mc_bonus=40000\n");
    mbad.select_game("mouncrst");
    check(mbad.mc_bonus == 30000, "unknown Moon Cresta bonus: the default");
}

void test_galaxian_stars() {
    std::printf("Galaxian star field (per game, set by the profile)\n");
    ae::Settings s;
    check(s.gal_stars, "default: the parallax sky (Enhanced)");
    s.select_game("galaxian");
    s.profile = ae::ProfileOriginal;
    s.apply_profile();
    check(!s.gal_stars, "Original: the board's stars");
    s.profile = ae::ProfileEnhanced;
    s.apply_profile();
    check(s.gal_stars && s.profile_matches(), "Enhanced: the parallax sky");
    s.gal_stars = false;
    check(!s.profile_matches(), "the board's stars by hand: no longer Enhanced");
    const auto p = dir() / "gal_stars.ini";
    check(s.save(p), "saved");
    check(read(p).find("galaxian.gal_stars=0") != std::string::npos, "written with the galaxian. prefix");
    ae::Settings b;
    check(b.load(p), "loaded");
    b.select_game("galaxian");
    check(!b.gal_stars, "Galaxian gets its choice back");
    ae::Settings inv;
    inv.profile = ae::ProfileOriginal;
    inv.apply_profile();
    check(inv.profile_matches(), "Space Invaders' profile ignores the Galaxian sky");
    ae::Settings g;
    g.select_game("gorf");
    g.profile = ae::ProfileEnhanced;
    g.apply_profile();
    check(g.gal_stars && g.profile_matches(), "Gorf, Enhanced: the matte sky");
    g.gal_stars = false;
    check(!g.profile_matches(), "Gorf: its bright sky by hand: no longer Enhanced");
    ae::Settings h;
    h.select_game("shollow");
    h.profile = ae::ProfileEnhanced;
    h.apply_profile();
    check(h.gal_stars && h.profile_matches(), "Satan's Hollow, Enhanced: the painted landscapes");
    h.gal_stars = false;
    check(!h.profile_matches(), "Satan's Hollow: its own landscapes by hand: no longer Enhanced");
    h.profile = ae::ProfileOriginal;
    h.apply_profile();
    check(!h.gal_stars && h.profile_matches(), "Satan's Hollow, Original: its own landscapes");
    ae::Settings d;
    d.select_game("defender");
    d.profile = ae::ProfileEnhanced;
    d.apply_profile();
    check(d.gal_stars && d.profile_matches(), "Defender, Enhanced: the realistic sceneries");
    d.gal_stars = false;
    check(!d.profile_matches(), "Defender: its black sky by hand: no longer Enhanced");
}


void test_galaga_fx() {
    std::printf("Galaga light effects (per game, set by the profile)\n");
    ae::Settings s;
    check(s.gal_fx, "default: on (Enhanced)");
    s.select_game("galaga");
    s.profile = ae::ProfileOriginal;
    s.apply_profile();
    check(!s.gal_fx, "Original: off");
    s.profile = ae::ProfileEnhanced;
    s.apply_profile();
    check(s.gal_fx && s.profile_matches(), "Enhanced: on");
    s.gal_fx = false;
    check(!s.profile_matches(), "off by hand: no longer Enhanced");
    const auto p = dir() / "gal_fx.ini";
    check(s.save(p), "saved");
    check(read(p).find("galaga.gal_fx=0") != std::string::npos, "written with the galaga. prefix");
    ae::Settings b;
    check(b.load(p), "loaded");
    b.select_game("galaga");
    check(!b.gal_fx, "Galaga gets its choice back");
    ae::Settings inv;
    inv.profile = ae::ProfileOriginal;
    inv.apply_profile();
    check(inv.profile_matches(), "Space Invaders' profile ignores the Galaga effects");
}

void test_berzerk_rooms() {
    std::printf("Berzerk room changes (profile) and robot counter (per game)\n");
    ae::Settings s;
    s.select_game("berzerkf");
    check(s.bz_rooms && s.bz_counter, "default: smooth room changes, the counter shown");
    s.profile = ae::ProfileOriginal;
    s.apply_profile();
    check(!s.bz_rooms && !s.bz_counter && s.profile_matches(), "Original: the game's own room changes, no counter");
    s.profile = ae::ProfileEnhanced;
    s.apply_profile();
    check(s.bz_rooms && s.bz_counter && s.profile_matches(), "Enhanced: smooth, the counter back");
    s.bz_rooms = false;
    check(!s.profile_matches(), "off by hand: no longer Enhanced");
    s.bz_counter = false;
    const auto p = dir() / "bz_rooms.ini";
    check(s.save(p), "saved");
    check(read(p).find("berzerkf.bz_rooms=0") != std::string::npos &&
              read(p).find("berzerkf.bz_counter=0") != std::string::npos,
          "written with the berzerkf. prefix");
    ae::Settings b;
    check(b.load(p), "loaded");
    b.select_game("berzerkf");
    check(!b.bz_rooms && !b.bz_counter, "Berzerk gets its choices back");
    b.select_game("galaga");
    check(b.bz_counter, "other games keep the default");
}

void test_screen() {
    ae::Settings s;
    check(s.tate == 0 && s.display == 1 && s.display_name.empty(), "no vertical screen, no screen chosen by default");
    s.tate = 2;
    s.display = 3;
    s.display_name = "DELL U2515H = 2";
    const auto p = dir() / "screen.ini";
    check(s.save(p), "saved");
    ae::Settings b;
    check(b.load(p), "loaded");
    check(b.tate == 2 && b.display == 3 && b.display_name == s.display_name, "the screen and its side come back");
    check(load_text("tate=sideways\ndisplay=-4\n").tate == 0, "an unknown side is no vertical screen");
    check(load_text("display=-4\n").display == 1, "screens count from 1");
}

int main() {
    test_defaults();
    test_round_trip();
    test_old_keys();
    test_invalid_values();
    test_unicode_path();
    test_profiles_per_game();
    test_pacman_rules();
    test_galaxian_rules();
    test_galaxian_stars();
    test_galaga_fx();
    test_berzerk_rooms();
    test_screen();
    std::error_code ec;
    fs::remove_all(dir(), ec);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
