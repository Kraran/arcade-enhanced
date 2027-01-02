// User settings, saved as a small key=value text file.
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <filesystem>
#include <map>
#include <string>

namespace ae {

// Up and Down come last, so that older settings files keep their order;
// only the games with a 4-way stick use them.
// Thrust and Shield: the extra buttons of Asteroids Deluxe's cabinet;
// Hyperspace and Reverse: two more, Defender's.
enum class Action { Left, Right, Fire, Coin, Start1, Start2, Up, Down, Thrust, Shield, Hyperspace, Reverse, Count };
constexpr int kActionCount = int(Action::Count);

// Buttons of a plain joystick (one SDL does not know as a gamepad: arcade
// stick, flight stick, old USB pad). Its buttons are only numbers, so each
// role is bound to one; the stick or hat moves, in the game and the menus.
// The analog triggers (L2/R2, ZL/ZR, LT/RT) can be bound like buttons: they
// take the two values after SDL's own buttons, and count as pressed past half way.
constexpr SDL_GamepadButton kPadLeftTrigger = SDL_GamepadButton(SDL_GAMEPAD_BUTTON_COUNT);
constexpr SDL_GamepadButton kPadRightTrigger = SDL_GamepadButton(SDL_GAMEPAD_BUTTON_COUNT + 1);
inline bool is_pad_trigger(SDL_GamepadButton b) { return b == kPadLeftTrigger || b == kPadRightTrigger; }
// Names in the settings file: SDL's ("a", "dpleft"...), "lefttrigger", "righttrigger".
const char* pad_button_string(SDL_GamepadButton b);
SDL_GamepadButton pad_button_from_string(const std::string& s);

enum class JoyRole { Fire, Start1, Start2, Back, Menu, Count };
constexpr int kJoyRoleCount = int(JoyRole::Count);

// Picture profile: Original and Enhanced fix the picture and animation settings
// listed in apply_profile(); Manual leaves every one of them to the user.
enum Profile { ProfileOriginal = 0, ProfileEnhanced = 1, ProfileManual = 2 };

struct Settings {
    int profile = ProfileEnhanced; // a settings file from before profiles loads as Manual
    std::string kept_extras;       // the settings Original alone decides (gauges, voices, pace...), as they were before it
    std::string custom_look;       // Manual's values while another profile is on: "smoothing:0 persistence:3..." (empty: never tuned)
    bool fullscreen = false;
    int tate = 0;                // vertical screen, as the player turned it: 0 no, 1 to the right (clockwise), 2 to the left
    int display = 1;             // the screen chosen, from 1 in the system's order...
    std::string display_name;    // ...and its name (empty: never chosen, the main screen)
    int palette = 0;             // 0 overlay bands, 1 white, 2 green, 3 amber, 4 rainbow, 5 neon
    bool exact_sync = false;     // false: lock to the display
    bool low_lag = true;         // the controls answer as soon as the PC and the screen allow (core/look_ahead.h, core/late_start.h)
    int frame_delay_ms = 0;      // 0..12, by hand, without low_lag
    int show_stats = 0;          // on-screen info: 0 off, 1 fps only, 2 full details
    std::string renderer = "auto"; // SDL render driver: auto, opengl, direct3d11, direct3d12, vulkan
    int volume = 70;             // 0..100
    bool muted = false;
    int stereo = 100;            // stereo width: 0 mono (as the board), 100 from far left to far right
    int rumble = 70;             // gamepad / joystick vibration strength: 0 (off) to 100
    bool nintendo_confirm_a = true; // Nintendo pads: A (right) selects and B (bottom) goes back, as on the Switch
    bool pad_light = true;       // PlayStation light bar in the theme colour, red flash when the cannon is hit
    int lives = 3;               // 3..6
    bool bonus_at_1000 = false;  // false: extra life at 1500
    // Pac-Man's cabinet rules (its DIP switches), kept per game.
    int pac_lives = 3;       // 1, 2, 3 or 5
    int pac_bonus = 10000;   // extra life at 10000, 15000, 20000, or 0 for none
    bool pac_hard = false;   // difficulty: false normal, true hard
    bool pac_alt_names = false; // ghost names: false normal, true alternate
    // Galaxian's cabinet rules, kept per game too.
    int gal_lives = 3;       // 2 or 3
    int gal_bonus = 7000;    // extra life at 7000, 10000, 12000 or 20000
    int dk_lives = 3;        // Donkey Kong: 3 to 6
    bool dk_time_alert = true; // Donkey Kong: the bonus blinks and the pad beats when time is nearly up
    bool sh_bezel = true;     // Satan's Hollow, Gorf, Donkey Kong, Berzerk, Lunar Lander, Phoenix, Galaga, Galaxian, Moon Cresta, Asteroids Deluxe, Pac-Man, Scramble: the supplied 21:9 bezel alive (each its own setting): flames or dashboard, the game lights its reliefs
    bool df_panel = true;    // Defender: the top of the picture in blue glass (defender_panel.h)
    bool df_alert = true;    // Defender: an arrow and the scanner show where a human is being carried off
    bool sp_web_alert = true; // Spiders: the bezel's red panels beat when the web is nearly closed
    int sp_spider = 1;        // Spiders: the lifelike spider on the 21:9 bezel: 0 none, 1 one by chance at each game, 2 to 4 always that kind
    int fr_frog = 1;          // Frogger: the lifelike frog on the 21:9 bezel: 0 none, 1 one by chance at each game, 2 to 4 always that kind
    bool dk_level22 = true;  // Donkey Kong: the bonus counter repaired from level 22
    bool dk_gauge = true;    // Donkey Kong: the hammer's time left shown beside the game
    int dk_bonus = 7000;     // extra life at 7000, 10000, 15000 or 20000
    bool gal_fx = true;      // Galaga: light effects (beam glow, shot trails, scores, fades); set by the profile
    bool gal_stars = true;   // Galaxian, Galaga: parallax star field (false: the board's own); Phoenix: the painted sky; Gorf: mission 1's matte sky; Satan's Hollow: the painted landscapes; Scramble: the deep sky; Frogger: the realistic river and road; Defender: the realistic sceneries; set by the profile
    bool ast_halo = true;    // Asteroids Deluxe: pulsing halo around the shield; set by the profile
    bool ast_colors = true;  // Asteroids Deluxe: coloured ship, shots, saucer, mines, explosions; set by the profile
    bool ast_flame = true;   // Asteroids Deluxe: a livelier thrust flame; set by the profile
    bool ast_rocks = true;   // Asteroids Deluxe: rocks of eight shapes, each turning its own way; set by the profile
    bool ast_gauge = true;   // Asteroids Deluxe: the shield's energy shown beside the game
    bool ll_stars = true;    // Lunar Lander: a faint starry sky behind the relief; set by the profile
    bool ll_pads = true;     // Lunar Lander: the landing sites lit (glow, beacons); set by the profile
    // Lunar Lander: fuel added per point scored by a landing (0 = none, as on
    // the cabinet, where only coins add fuel; 1 to 3).
    int ll_fuel_bonus = 2;
    bool mc_clunk = true;    // Moon Cresta: a metallic clunk when a stage docks (not on the board)
    bool mc_counter = true;  // Moon Cresta: the rocket's stages (docked, to come, lost) shown beside the game
    bool mc_flame = true;    // Moon Cresta: a livelier flame for the rocket's engine (in place of the game's); Scramble: the ship's follows its motion
    bool df_sound = true;    // Defender: deeper bass, and the explosions echo (full_sound.h; not on the board)
    bool sc_echo = true;     // Scramble: the sounds echo in the caves (not on the board)
    int mc_bonus = 30000;    // Moon Cresta: extra life at 30000 or 50000
    bool gorf_quick = true;  // Gorf: the missions without the cabinet's processor falling behind
    bool quick = true;       // Asteroids Deluxe, Moon Cresta, Spiders, Defender: no frame lost by the cabinet's processor
    bool gorf_voice = false; // Gorf: a voice easier to follow, off = the chip as the cabinet plays it
    bool bz_voice = false;   // Berzerk: a clearer voice (filtered), off = the chip as the cabinet plays it
    bool bz_rooms = true;    // Berzerk: smooth room changes (glide, fades); set by the profile
    bool bz_counter = true;  // Berzerk: the robots left and the room's bonus shown beside the game
    bool ll_fuel_alert = true; // Lunar Lander: low fuel blinks the FUEL line, shakes the pad, colours its light
    int rewind_seconds = 30;     // play kept for the rewind (hotkey + left): 0 (off), 10, 20, 30 or 60 s
    int fast_forward = 3;        // speed while fast forwarding (hotkey + right): 2, 3, 4 or 8 times
    int state_slot = 1;          // save state slot, 1..9 (hotkey + up/down, F6/F7)
    int theme = 0;               // index in the theme list (theme.h), saved by id
    bool menu_left = false;      // side panel on the left of the game
    bool menu_autohide = true;   // side panel slides away while a game is played
    int language = 1;            // interface language: index in ae::kLanguages (1 = French)
    int game_language = 0;       // the games' own texts: index in ae::kLanguages (0 = English, the original)
    bool ui_sounds = true;       // menu beeps
    bool announce_achievements = true; // an achievement just reached is shown over the game
    bool video_game_only = false; // videos of the replays: the game alone, without what surrounds it on the screen
    bool integer_scale = false;  // false: largest size, sharp scaling
    int smoothing = 0;           // pixel smoothing: 0 off, 1 Scale2x, 2 Scale3x, 3 Scale4x
    bool smooth_motion = true;   // invaders, shots and saucer glide between their steps
    bool invader_explosions = true; // animated explosions: invaders, cannon, saucer (with smooth_motion)
    bool invader_poses = true;   // in-between poses of the invaders and their shots (with smooth_motion)
    int persistence = 0;         // phosphor afterglow: 0 (off) to 10
    int vector_glow = 5;         // vector games: halo around the lines, 0 (off) to 10; set by the profile
    bool artwork = true;         // MAME artwork around the game, when one is found
    std::string artwork_view;    // view of the .lay file (empty: the first one)
    int artwork_zoom = 2;        // 0 the whole view, 1 fit the screen opening, 2 fit the game (art just above and below)
    int artwork_screen_size = 88; // game size inside the artwork screen opening, 60..100 %
    int artwork_margin = 3;       // screen framing: art shown above and below the opening, 0..20 % per side
    int artwork_fill_sides = 1;   // empty space at the sides: 0 black, 1 blurred art, 2 mirrored edges
    std::string artwork_hidden;  // collections not drawn, separated by '|'
    bool crt = false;            // CRT look on or off
    int crt_scanlines = 5;       // each CRT effect: 0 (off) to 10
    int crt_mask = 4;
    int crt_glow = 4;
    int crt_curve = 3;
    int crt_vignette = 4;
    std::string last_initials = "AAA"; // offered again at the next high score
    std::string last_game;             // the game picked last on the selection screen (its MAME set name)
    std::array<SDL_Scancode, kActionCount> keys{};
    std::array<SDL_GamepadButton, kActionCount> buttons{};
    std::array<int, kJoyRoleCount> joy_buttons{}; // joystick button numbers, from 0

    Settings() { reset_controls(); }
    void reset_controls();
    // Sets the settings the profile decides (nothing for Manual). Original
    // also puts what the application adds back as on the cabinet (gauges,
    // alerts, clearer voices, smooth pace, fuel bonus); Enhanced leaves these
    // to the player and finds them as they were before Original.
    void apply_profile();
    // Goes to another profile. Leaving Manual keeps its values aside, going
    // back to it brings them back (the first time, it starts from the values
    // of the profile it leaves).
    void switch_profile(int p);
    // Original overrides what every game shares: the cabinets are mono, their
    // overlay and their texts are their own. The player's choices come back
    // with the other profiles.
    int shown_stereo() const { return profile == ProfileOriginal ? 0 : stereo; }
    int shown_palette() const { return profile == ProfileOriginal ? 0 : palette; }
    int shown_game_language() const { return profile == ProfileOriginal ? 0 : game_language; }
    // The current game is Pac-Man (its own explosions setting does not exist).
    bool profile_pacman() const { return active_game == "pacman"; }
    // True when the settings the profile decides are the profile's own values.
    bool profile_matches() const;

    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;

    // Settings kept for each game: its artwork and how it is framed, its
    // save state slot. The fields above hold the current game's; the others
    // wait in `games`. In the file, Space Invaders' keep their names of
    // before the game choice and the other games' get their set name in
    // front ("pacman.artwork_view=...").
    static const std::array<const char*, 57> kGameKeys;
    // Leaves the current game's values in `games` and takes those of `id`
    // (defaults for a game never played).
    //
    // Space Invaders' cabinet rules have their own keys (lives, bonus_at_1000);
    // the Pac-Man ones (pac_*) are only written for the other games.
    void select_game(const std::string& id);
    std::string active_game = "invaders";
    std::map<std::string, std::map<std::string, std::string>> games;

private:
    std::map<std::string, std::string> game_values() const;
    // "name:value name:value" of the settings wanted, and back.
    std::string pack(bool (*wanted)(const std::string&)) const;
    void unpack(const std::string& packed, bool (*wanted)(const std::string&));
    void set_game_value(const std::string& key, const std::string& v);
};

} // namespace ae
