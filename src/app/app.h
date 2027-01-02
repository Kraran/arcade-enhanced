// The application (struct App): its members and methods. The methods are
// defined in main.cpp for now; the F12 capture and the test input are
// defined in app_capture.cpp and app_test_input.cpp. App is in the internal
// namespace ae::app, next to the prelude (app_prelude.h), so that its
// methods can be defined in other files.
#pragma once

#include "../core/achievements.h"
#include "../core/games.h"
#include "../core/pacman.h"
#include "../core/astdelux.h"
#include "../core/llander.h"
#include "../core/galaxian.h"
#include "../core/galaga.h"
#include "../core/berzerk.h"
#include "../core/berzerk_fx.h"
#include "../core/phoenix.h"
#include "../core/phoenix_fx.h"
#include "../core/phoenix_sky.h"
#include "../core/dkong.h"
#include "../core/dkong_fx.h"
#include "../core/dkong_motion.h"
#include "../core/gorf_fx.h"
#include "../core/gorf_motion.h"
#include "../core/defender_alert.h"
#include "../core/defender_panel.h"
#include "../core/defender_fx.h"
#include "../core/defender_motion.h"
#include "../core/defender_warp.h"
#include "../core/frogger_fx.h"
#include "../core/frogger_motion.h"
#include "../core/frogger_home.h"
#include "../core/frogger_scene.h"
#include "../core/scramble_fx.h"
#include "../core/scramble_motion.h"
#include "../core/scramble_sky.h"
#include "../core/shollow_fx.h"
#include "../core/shollow_motion.h"
#include "../core/shollow_scene.h"
#include "../core/defender_scene.h"
#include "../core/spiders_fx.h"
#include "../core/spiders_motion.h"
#include "../core/game_text.h"
#include "../core/launcher.h"
#include "../core/machine.h"
#include "../core/motion.h"
#include "../core/pacman_motion.h"
#include "../core/galaxian_motion.h"
#include "../core/galaxian_fx.h"
#include "../core/mooncrst_fx.h"
#include "../core/mooncrst_plate.h"
#include "../core/spill.h"
#include "../core/galaga_motion.h"
#include "../core/starfield.h"
#include "../core/persistence.h"
#include "../core/replay.h"
#include "../core/rewind.h"
#include "../core/scoreboard.h"
#include "../core/vector_render.h"
#include "../core/state_file.h"
#include "../core/atomic_file.h"
#include "../core/path_utf8.h"
#include "../core/rom.h"
#include "../core/scale.h"
#include "../core/look_ahead.h"
#include "../core/late_start.h"
#include "../core/sound.h"
#include "../core/stereo.h"
#include "settings.h"
#include "artwork.h"
#include "crt.h"
#include "lang.h"
#include "ui.h"
#include "video_file.h"
#include "app_prelude.h"
#include "bezel_spider_show.h"
#include "bezel_frog_show.h"
#include "shollow_bezel_show.h"
#include "gorf_bezel_show.h"
#include "berzerk_bezel_show.h"
#include "dkong_bezel_show.h"
#include "lander_bezel_show.h"
#include "phoenix_bezel_show.h"
#include "galaga_bezel_show.h"
#include "galaxian_bezel_show.h"
#include "mooncrst_bezel_show.h"
#include "astdelux_bezel_show.h"
#include "pacman_bezel_show.h"
#include "scramble_bezel_show.h"
#include "bezel_walls_show.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace ae::app {

constexpr int kDefaultScale = 3;

// ---------------------------------------------------------------- app

struct App {
    ae::Settings settings;
    CmdLine cmd;
    fs::path base_dir, roms_dir, save_dir, artwork_dir, captures_dir, videos_dir;
    ae::Artwork artwork;
    std::string artwork_status; // shown in the artwork page

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Texture* upscaled = nullptr; // sharp scaling: integer upscale, then smooth to the final size
    // Galaxian's parallax sky, drawn under the game at the screen's resolution.
    ae::ParallaxStars sky;
    SDL_Texture* sky_texture = nullptr;
    SDL_Texture* spill_texture = nullptr; // what leaves the picture of its explosions, with margins around it
    int spill_w = 0, spill_h = 0;         // the picture's size there, in fine pixels
    int spill_margin = 0, spill_factor = 0; // the margins, in units of so many fine pixels
    ae::SpillBox spill_box;               // the part of it in use; empty: nothing leaves the picture
    std::vector<uint32_t> spill_pixels;
    ae::SpillGlow spill_glow;            // its afterglow
    int sky_w = 0, sky_h = 0;
    std::vector<uint32_t> sky_pixels;
    uint64_t sky_ticks = 0; // when the sky last followed the ship
    float galaga_ship = 0.0f; // the fighter's last place, -1..1
    // Phoenix's painted sky (artwork/phoenix_sky.png), shown in place of the
    // game's space: read and built in the background (a large picture),
    // then drawn by PhoenixFx.
    std::unique_ptr<ae::PhoenixSky> ph_sky;
    std::thread ph_sky_thread;
    std::atomic<int> ph_sky_state{0}; // 0 not looked for, 1 reading, 2 read, 3 ready, 4 none
    std::vector<uint8_t> ph_sky_mask; // where it goes in the last picture
    int upscaled_w = 0, upscaled_h = 0;
    // Every gamepad plugged in is opened; the last one used drives the game,
    // vibrates and gives its glyphs to the menus.
    SDL_Gamepad* pad = nullptr;
    std::vector<SDL_Gamepad*> pads;
    SDL_Joystick* joy = nullptr; // a joystick SDL does not know as a gamepad
    // The game played. Space Invaders' board is always there; another game's
    // board is made when that game is picked on the selection screen.
    ae::Machine machine;
    ae::Board* board = &machine;
    std::unique_ptr<ae::Board> other_board;
    // The board whose picture is shown: the one that plays, or its copy a
    // frame or two further (show_ahead()). Everything drawn reads this one;
    // the sound, the scores, the saved states and the replays read `board`.
    ae::Board* seen_board = &machine;
    std::unique_ptr<ae::Board> ahead_board; // none for a game that answers at once
    const ae::Machine& seen_machine() const { return static_cast<const ae::Machine&>(*seen_board); } // Space Invaders only
    const ae::GameEntry* game = ae::find_game("invaders");
    bool invaders() const { return board == &machine; }
    bool pacman() const { return !invaders() && std::string_view(board->info().id) == "pacman"; }
    bool galaxian() const { return !invaders() && std::string_view(board->info().id) == "galaxian"; }
    bool mooncrst() const { return !invaders() && std::string_view(board->info().id) == "mouncrst"; }
    // The Galaxian board (Galaxian, Moon Cresta): smooth motion, sky, events.
    bool gal_board() const { return galaxian() || mooncrst(); }
    bool galaga() const { return !invaders() && std::string_view(board->info().id) == "galaga"; }
    bool astdelux() const { return !invaders() && std::string_view(board->info().id) == "astdelux"; }
    bool llander() const { return !invaders() && std::string_view(board->info().id) == "llander"; }
    bool berzerk() const { return !invaders() && std::string_view(board->info().id) == "berzerkf"; }
    bool phoenix() const { return !invaders() && std::string_view(board->info().id) == "phoenix"; }
    bool dkong() const { return !invaders() && std::string_view(board->info().id) == "dkong"; }
    bool spiders() const { return !invaders() && std::string_view(board->info().id) == "spiders"; }
    bool shollow() const { return !invaders() && std::string_view(board->info().id) == "shollow"; }
    bool defender() const { return !invaders() && std::string_view(board->info().id) == "defender"; }
    bool frogger() const { return !invaders() && std::string_view(board->info().id) == "frogger"; }
    bool scramble() const { return !invaders() && std::string_view(board->info().id) == "scramble"; }
    bool gorf() const { return !invaders() && std::string_view(board->info().id) == "gorf"; }
    const ae::GameInfo& info() const { return board->info(); }
    int pic_w() const { return info().width; }  // the picture, upright, in game pixels
    int pic_h() const { return info().height; }
    Audio audio;
    UiSound ui_sound;
    ae::Ui ui;
    ae::Crt crt;
    Pacer pacer;
    // Hands read late, no picture queued in the driver (core/late_start.h):
    // OpenGL only, which alone lets us wait for the graphics card.
    ae::LateStart late;
    void(SDLCALL* gl_finish)() = nullptr;
    bool late_on() const { return settings.low_lag && gl_finish && vsync && pacer.refresh > 0.0f; }
    uint64_t hands_at = 0;      // when the hands of the picture being made were read; 0: no game is played
    double late_ms = 0.0;       // the last wait, for the on-screen information
    // Called at the start of each picture: waits, right after a refresh, for
    // the time the picture can do without.
    void wait_for_hands(bool playing);
    bool vsync = false;
    bool running = true;

    // State
    bool rom_loaded = false;
    bool rom_verified = false;
    std::string rom_source;
    bool game_started = false;
    ae::Launcher launcher;          // starts 1 or 2 player games without coins
    int last_players = 1;           // for "Restart"
    bool start1_was_held = false, start2_was_held = false;
    bool fire_blocked = false; // fire ignored until released (the press that closed the menu)
    bool in_menu = false;
    bool paused = false;
    // Rewind and fast forward, while hotkey (Guide) + left / right or
    // Backspace / Tab are held during a game.
    enum class TimeMode { Normal, Rewind, Fast };
    TimeMode time_mode = TimeMode::Normal;
    ae::RewindBuffer rewind;
    bool rewind_at_start = false; // nothing older to go back to
    bool rewind_used = false;     // this game went back in time: its scores are not recorded
    // The cabinet rules in effect for this game are not the factory ones (taken
    // when the board boots, the moment the game reads its switches): its scores
    // are not recorded. Kept in saved states like rewind_used.
    bool rules_changed = false;
    bool guide_armed = false;     // Guide pressed during play: opens the menu when released...
    bool guide_combo = false;     // ...unless it was used as a hotkey meanwhile
    // Best scores: the table, the end of a game, the initials being entered.
    ae::Scoreboard scoreboard;
    ae::GameOverWatch game_over;
    struct PendingEntry {
        int player = 0, players = 1, score = 0;
    };
    std::vector<PendingEntry> pending_entries; // players still to ask, after the current one
    PendingEntry entry;                        // whose initials are being entered
    std::optional<ae::InitialsInput> initials; // set while the initials page is up
    uint64_t initials_opened_at = 0;
    // The machine's last words, finished behind the initials and the scores:
    // the game runs on until then.
    static constexpr int kLastWordsFrames = 900, kLastWordsPause = 30; // at most; a silence that ends them
    int last_words = 0, last_words_silence = 0; // frames left at most, frames since it last spoke
    std::vector<int> fresh_ranks;              // lines just entered, highlighted in the table
    int pad_dir_prev = 0;                      // gamepad or joystick direction (see poll_directions)
    bool pad_dir_latched = false;
    uint64_t pad_dir_repeat_at = 0;
    uint8_t last_port3 = 0;
    ae::PacManWatcher pac_watch; // Pac-Man's events, as Space Invaders' sound port 3 gives its own
    ae::GalaxianWatcher gal_watch; // and Galaxian's
    ae::GalagaWatcher galaga_watch; // and Galaga's
    ae::AsteroidsWatcher ast_watch; // and Asteroids Deluxe's
    ae::LanderWatcher lander_watch; // and Lunar Lander's
    // Statistics and achievements: every game's record, by GameInfo::id, the
    // counters of the game in progress, and the achievements to announce.
    std::map<std::string, ae::GameRecord> records;
    ae::PlayTracker tracker;
    bool record_dirty = false; // the current game's record is not saved yet
    uint64_t records_saved_at = 0;
    std::deque<const ae::Achievement*> announcements;
    double announce_since = -1.0; // when the first one came in, -1: not shown yet
    std::optional<int> slider_drag;            // menu item whose slider the mouse is dragging
    int vibration_item = -1;                   // the vibration slider in the Controls page
    float slider_drag_x0 = 0, slider_drag_x1 = 0;

    // Menu
    std::array<MenuPage, size_t(Page::Count)> pages;
    std::vector<Page> stack;
    std::optional<Confirm> confirm;
    // The About window, over the menu: the focused choice (0 the photo,
    // 1 GitHub profile, 2 GitHub project, 3 Close) and the last button.
    std::optional<int> about;
    int about_button = 3;
    std::optional<int> capture_key_for;    // action waiting for a key
    std::optional<int> capture_button_for; // action waiting for a pad button
    std::optional<int> capture_joy_for;    // joystick role waiting for a button
    bool rebuild_pending = false;
    uint32_t file_dialog_event = 0;
    bool last_input_pad = false;       // gamepad or joystick used last (not keyboard or mouse)
    bool last_input_joy = false;       // and it was the joystick
    std::vector<Hit> hits;
    uint64_t mouse_moved_at = 0;
    bool cursor_visible = true;
    float mouse_x = -1.0f, mouse_y = -1.0f; // last pointer position, render coordinates (-1: outside)
    // Auto-hidden side panel (menu_autohide), from 1 (out) to 0 (hidden past
    // the window edge): where the panel is, and how much room the game leaves it.
    float panel_slide = 1.0f, region_slide = 1.0f;
    uint64_t panel_slide_at = 0;
    bool panel_peek = false; // brought back by the pointer at the window edge
    bool menu_folded = false;    // put away after kMenuIdleNs without an action
    uint64_t menu_action_at = 0; // the last action, or when the panel came out

    // Display
    Layout layout;
    std::array<uint8_t, W * H> mono{};
    std::vector<uint32_t> pixels;   // last picture sent, coloured, with its afterglow
    std::vector<uint8_t> row_live;  // rows of `pixels` with something lit (or still glowing)
    std::vector<uint32_t> pixels_rest; // Space Invaders' timed afterglow: the part of each channel below 1
    std::vector<uint32_t> row_colours;
    bool upload_all = true;         // the texture needs the whole picture
    std::vector<uint8_t> smoothed; // mono frame after pixel smoothing
    std::vector<uint32_t> smoothed_rgb; // colour frame after pixel smoothing (Pac-Man)
    std::vector<uint32_t> frame_rgb; // another game's picture, as its board draws it
    std::vector<uint32_t> trail;     // its afterglow
    std::vector<uint32_t> trail_rest; // the timed afterglow's part of each channel below 1 (persistence.h)
    uint64_t afterglow_ns = 0;       // when the raster afterglow was last applied
    size_t afterglow_n = 0;          // size of its trail then (0: none yet)
    // Seconds since the raster afterglow was last applied, for its fade to
    // follow real time (as vec_drawn_ns for the vector games). The first
    // application, or one after the trail was reset or resized, counts as one
    // 1/60 s step, as the vector path does. For the colour games, a trail
    // resized or cleared (new picture size, vector texture) is seen here; for
    // Space Invaders, `pixels` reset is signalled by the caller.
    float afterglow_dt(size_t n) {
        const uint64_t now_ns = clock_ns();
        const bool fresh = !afterglow_ns || afterglow_n != n || (!invaders() && trail.size() != n);
        const float dt = fresh ? 1.0f / 60.0f : float(double(now_ns - afterglow_ns) * 1e-9);
        afterglow_ns = now_ns;
        afterglow_n = n;
        return dt;
    }
    std::vector<uint32_t> colour_map; // colour of each lit pixel for the current palette
    int colour_map_palette = -1;
    int texture_factor = 1;         // the game texture is (W x H) times this
    // Vector games: the texture is the picture's size on the screen.
    ae::VectorRenderer vec_renderer;
    ae::VectorRenderer spill_renderer{0}; // what leaves its picture
    bool vector_texture = false;
    int vec_tex_w = 0, vec_tex_h = 0;   // the texture's size
    int vec_target_w = 0, vec_target_h = 0; // the picture's size when last drawn
    bool texture_linear = false;    // smoothed picture: filtered when resized
    ae::MotionSmoother motion;      // smooth motion of the invaders, shots and saucer
    ae::PacManMotion pac_motion;    // smooth motion of Pac-Man's sprites
    ae::DonkeyKongMotion dk_motion; // and of Donkey Kong's sprites
    ae::DonkeyKongFx dk_fx;         // and its explosions
    ae::GorfMotion gorf_motion;     // and of what Gorf draws
    ae::GorfFx gorf_fx;             // and its explosions
    ae::SpidersMotion spiders_motion; // the same for Spiders
    ae::SpidersFx spiders_fx;
    ae::ShollowMotion sh_motion; // and for Satan's Hollow
    ae::ShollowFx sh_fx;
    ae::ScrambleMotion sc_motion; // and for Scramble
    ae::ScrambleFx sc_fx;
    ae::ScrambleSky sc_sky;
    ae::FroggerMotion fg_motion; // and for Frogger
    ae::FroggerFx fg_fx;
    ae::DefenderMotion df_motion; // and for Defender
    ae::DefenderFx df_fx;
    ae::DefenderAlert df_alarm;
    ae::DefenderWarp df_warp;
    ae::DefenderPanel df_panel;
    ae::FroggerScene fg_scene;
    ae::FroggerHome fg_home;     // the frogs in their bays, of the bezel's kind
    // Its painted landscapes (artwork/shollow_hd), read in the background.
    std::unique_ptr<ae::ShollowScene> sh_scene;
    std::thread sh_scene_thread;
    std::atomic<int> sh_scene_state{0}; // as ph_sky_state
    // Defender's sceneries (artwork/defender_hd), the same way: df_loaded, then df_scene, the one in use.
    std::unique_ptr<ae::DefenderScene> df_loaded, df_scene;
    std::thread df_scene_thread;
    std::atomic<int> df_scene_state{0};
    ae::WebAlarm web_alarm;
    ae::GorfPanel gorf_panel;       // Gorf's bezel, a dashboard at work
    std::unique_ptr<GorfBezelShow> gorf_bezel_show; // as the next one
    ae::DonkeyKongBezel dk_bezel;   // Donkey Kong's, alive
    std::unique_ptr<DonkeyKongBezelShow> dk_bezel_show;
    ae::LanderPanel ll_panel;       // Lunar Lander's, its instruments at work
    std::unique_ptr<LanderBezelShow> ll_bezel_show;
    std::unique_ptr<ShollowBezelShow> sh_bezel_show; // made the first time that bezel is seen
    std::unique_ptr<BezelSpiderShow> bezel_spider; // made the first time it is seen
    int bezel_spider_kind = -1;    // the one chance gave
    bool bezel_spider_met = false; // since Spiders was opened
    std::unique_ptr<BezelFrogShow> bezel_frog; // the same for Frogger's
    int bezel_frog_kind = -1;
    bool bezel_frog_met = false;
    ae::GalaxianMotion gal_motion;  // and of Galaxian's swarm, ship, aliens and shots
    ae::GalaxianFx galaxian_fx;     // Galaxian's explosions
    ae::MoonCrestaFx mc_fx;         // Moon Cresta's light effects
    ae::GalagaMotion galaga_motion; // and of Galaga's sprites and stars
    ae::BerzerkFx bz_fx;            // Berzerk's light effects
    ae::BerzerkBezel bz_bezel;      // its bezel, alive
    std::unique_ptr<BerzerkBezelShow> bz_bezel_show;
    ae::PhoenixFx ph_fx;            // Phoenix's light effects
    ae::PhoenixBezel ph_bezel;      // its bezel, alive
    std::unique_ptr<PhoenixBezelShow> ph_bezel_show;
    ae::GalagaBezel ga_bezel;       // Galaga's bezel, alive
    std::unique_ptr<GalagaBezelShow> ga_bezel_show;
    ae::GalaxianBezel gx_bezel;     // Galaxian's bezel, alive
    std::unique_ptr<GalaxianBezelShow> gx_bezel_show;
    ae::MoonCrestaBezel mc_bezel;   // Moon Cresta's bezel, alive
    std::unique_ptr<MoonCrestaBezelShow> mc_bezel_show;
    ae::AstdeluxBezel ad_bezel;     // Asteroids Deluxe's bezel, alive
    std::unique_ptr<AstdeluxBezelShow> ad_bezel_show;
    ae::PacManBezel pm_bezel;       // Pac-Man's bezel, alive
    std::unique_ptr<PacManBezelShow> pm_bezel_show;
    ae::ScrambleBezel sc_bezel;     // Scramble's bezel, alive
    std::unique_ptr<ScrambleBezelShow> sc_bezel_show;
    std::unique_ptr<BezelWallsShow> bezel_walls; // the recess around the game, for those that have one
    std::vector<uint32_t> pac_canvas; // Pac-Man's picture, PacManMotion::kFactor times larger
    std::vector<uint8_t> canvas;    // picture composed by `motion`, finer than the game
    double frame_alpha = 1.0;       // display between the last two frames (timer pacing)
    Perf perf;
    std::string renderer_name;
    std::string osd;
    uint64_t osd_until = 0;
    uint64_t stat_t0 = 0;
    int stat_frames = 0;
    double measured_fps = 0.0;
    uint64_t t0 = SDL_GetTicksNS();
    float flash = 0.0f;

    const char* T(const char* fr, const char* en) const { return ae::translate(settings.language, fr, en); }
    // The time the pictures follow: the real one, or, while a video is made,
    // the video's own, which goes on by one frame at each picture.
    uint64_t film_clock = 0;
    uint64_t clock_ns() const { return film_clock ? film_clock : SDL_GetTicksNS(); }
    double seconds() const { return double(clock_ns() - t0) / 1e9; }

    // ------------------------------------------------------------ paths

    void setup_paths();
    fs::path settings_path() const;
    // Each game keeps its scores and states in its own folder, save/<game>.
    fs::path game_dir() const;
    fs::path hiscore_path() const; // before the table: read once
    fs::path scores_path() const;
    fs::path nvram_path() const; // games that keep their own table (EAROM)
    fs::path autosave_path() const;
    // Save state slots 1 to 9 (slot 1 keeps the name of the single slot of
    // the first versions).
    fs::path slot_path() const;
    // Versions before the game choice kept Space Invaders' files right in
    // "save": they move to save/invaders once (a file already there wins).
    void migrate_save_files();
    bool slot_used() const;
    std::string slot_suffix() const;
    bool save_state_now();
    bool load_state_now();
    void change_slot(int dir);

    void save_settings();
    bool settings_save_failed = false;

    // ------------------------------------------------------------ messages

    void notify(const std::string& text);
    void beep(UiSound::Kind k);

    // ------------------------------------------------------------ ROM

    // ------------------------------------------------------------ artwork

    // MAME artwork is supplied by the player, like the ROM: "<game>.zip" (or
    // a "<game>" folder, invaders.zip for Space Invaders) in the artwork
    // folder next to the program, or in an artwork folder up to three levels above it.
    std::string find_artwork() const;

    static std::vector<std::string> split_list(const std::string& s);
    static std::string join_list(const std::vector<std::string>& v);

    void select_artwork_view(const std::string& name);

    // The view chosen when none is saved: a widened one (its name says
    // "wide" or "21:9", like the 21:9 bezels made for wide screens) fills
    // the screens of today; otherwise the first one, as MAME does.
    std::string default_artwork_view() const;

    bool load_artwork(const std::string& path);

    // True while the game is drawn into an artwork screen: like MAME, the
    // screen is added to what the layout drew before it.
    bool artwork_screen = false;
    // The game added over what is under it: the artwork's screen, or
    // Galaxian's parallax sky (black adds nothing).
    bool game_added() const;
    bool parallax_sky() const;
    bool phoenix_sky() const; // the painted sky goes under Phoenix's picture now
    void phoenix_sky_poll();
    void release_phoenix_sky();
    bool shollow_scene() const; // the painted landscapes take the place of the game's
    void shollow_scene_poll();
    void release_shollow_scene();
    bool defender_scene() const; // a realistic scenery behind the game
    void defender_scene_poll();
    void release_defender_scene();
    fs::path supplied_folder(const char* name, const char* file) const;
    fs::path shollow_files() const; // the folder of its pictures, empty if there is none

    bool artwork_active() const;

    // The artwork's colour overlay already tints the screen: the colour bands
    // would tint it twice, so the picture stays white under it.
    int effective_palette() const;

    // Port 2 as the cabinet's DIP switches set it (drives artwork element states).
    uint32_t dip_port() const;

    static std::string pretty(std::string s);

    // A dropped artwork is copied into the artwork folder for next time.
    void install_artwork(const std::string& path);

    // Looks for a game's ROM set in the roms folder (its MAME names, then any
    // other zip for the first game), then next to the executable and in the
    // current folder. Space Invaders' loose chips may also lie in roms itself.
    std::string find_rom(const ae::GameEntry& g) const;
    std::string find_rom() const;

    // Makes the board of a game (nothing to do when it is already the one).
    void select_board(const ae::GameEntry& g);

    bool load_rom(const std::string& path, bool start);

    // A ROM picked elsewhere is copied into the roms folder so that the
    // game starts by itself next time. It keeps its name when it is one of
    // the game's set names (puckman.zip), see ae::rom_copy_name.
    void copy_into_roms(const std::string& path);

    // ------------------------------------------------------------ game

    // The power-on tests some boards show (Pac-Man's memory test and grid,
    // about 5 s) run unseen and unheard, at full speed.
    void skip_boot();

    void start_game();

    // There are no credits: picking 1 or 2 players starts the game at once.
    // The machine is reset unless it is already in its attract mode, then
    // the launcher inserts the coins and presses start for the player.
    int last_mission = -1;
    void launch(int players, int mission = -1);
    void launch_from_menu(int players, int mission = -1);

    void apply_settings_to_machine();

    // The cabinet rules (DIP switches) are set on the board only when it is
    // reset, never during play: Space Invaders reads its switches at each new
    // game and Pac-Man only while it boots, so rules changed live would apply
    // (Space Invaders) or not (Pac-Man) without rules_changed knowing it.
    // applied_rules is what the board holds; launch() resets the board when
    // the menu's rules are no longer those, so they apply to the next game.
    std::string rules_key() const;
    void set_quick(bool on); // Asteroids Deluxe, Moon Cresta, Spiders, Defender
    std::string applied_rules;
    // The games' own texts (core/game_text.h): set at once, the picture follows.
    void apply_text_language();
    void apply_cabinet_rules();

    // Whether the cabinet rules chosen for this game differ from the factory
    // ones (Space Invaders: 3 lives, extra life at 1500; Pac-Man: 3 lives,
    // extra life at 10000, normal difficulty, normal ghost names).
    bool rules_differ_from_factory() const;

    // The table of best scores. The single record of earlier versions
    // becomes its first line, with "---" for initials.
    void load_scores();
    void save_scores();
    int best_score() const;

    // Statistics and achievements (core/achievements.h), a file per game:
    // save/<game>/stats.txt.
    fs::path stats_path(const std::string& id) const;
    ae::GameRecord& record(); // the current game's
    void load_records();      // every game's, at the start
    void save_record();       // the current game's, if it changed
    void track_play();        // after each frame played
    void clear_record();
    int achievements_done() const; // over every game
    std::string done_text(int done, int all) const;      // "3 succès sur 6"
    std::string duration_text(double secs) const;        // "12 min", "3 h 05"
    std::string day_text(const std::string& day) const;  // a YYYY-MM-DD day, as the language writes it
    std::vector<std::pair<std::string, std::string>> stats_rows();

    // Games that keep their own table of best scores, initials included, in
    // a memory kept at power off: the game asks for the initials itself,
    // that memory is saved in nvram.bin, and the table shown is the game's.
    // (None now: Asteroids Deluxe and Galaga did, until the application's
    // top 10 and initials page took over.)
    bool keeps_own_scores() const;
    std::vector<uint8_t> nvram_saved;
    bool nvram_untrusted = false; // the last game was rewound: what it writes there is undone
    void load_nvram();
    void scores_from_board();
    // Called now and then: the game wrote into its memory (a new best score).
    void check_nvram();

    // At the end of a game, each player whose score enters the table types
    // three initials, player 1 first; then the table is shown.
    // Vibration of the gamepad or joystick, scaled by the Vibration setting.
    enum class Rumble { Shot, Death, GameOver, Test, Shield, Thrust, Landing, FuelLow, Stomp, Hurry };
    double rumble_busy_until = 0.0, shield_rumble_next = 0.0;
    double web_pulse_after = 0.0, web_pulse_until = 0.0; // Spiders' web alert: not over a strong shake, nor cut by a shot
    // amount (0..1): the lever's push for Thrust, how near the end for Hurry.
    void rumble(Rumble kind, float amount = 1.0f);

    // Light bar (DualShock 4, DualSense): the theme accent, red while the
    // cannon explodes. Only sent when the colour changes.
    double light_flash_until = 0.0;
    uint32_t light_sent = 0xFFFFFFFF;
    SDL_Gamepad* light_pad = nullptr;
    bool has_light() const;
    void flash_light(double secs);
    // Lunar Lander's low fuel alert is on (the game's own alarm: under 100 units, flying).
    bool lander_fuel_alarm() const;
    void update_light();
    bool can_rumble() const;

    // The cannon just hit was the last one of the game: no reserve left for
    // this player nor for the other one (a reserve counts the cannons still
    // to come out, so a player whose count is 0 has finished).
    bool last_cannon() const;

    void on_game_over();
    // Opens the initials page for the next player who qualifies, if any.
    bool next_entry();
    bool initials_active() const;
    bool finishing_words() const;
    void follow_last_words(); // after each frame run meanwhile
    void follow_ranking();    // the game's page of scores behind a menu: Frogger's, as the initials are typed
    // The first moments of the page ignore the buttons: a shot fired as the
    // game ended must not pick a letter.
    bool initials_ready() const;

    void submit_initials();
    void skip_initials();
    void show_scores_after_game();

    std::string initials_note() const;

    // Direction in the menus: 1 up, 2 down, 3 left, 4 right. Vertical wins on
    // a diagonal. Gamepad: d-pad or left stick.
    static int direction_of(bool up, bool down, bool left, bool right);
    int pad_direction() const;
    // Joystick: its first hat or its first two axes (digital arcade sticks
    // give one or the other). Half travel counts, for worn analogue sticks.
    struct JoyDirs {
        bool up = false, down = false, left = false, right = false;
    };
    JoyDirs joy_dirs() const;
    int joy_direction() const;
    int controller_direction() const;
    bool joy_held(ae::JoyRole r) const;
    bool joy_is(int button, ae::JoyRole r) const;
    void initials_step(int dir);
    // Gamepad and joystick directions in the menus and on the initials page,
    // read at every frame (the d-pad sends no repeats of its own). A held
    // direction repeats after 0.35 s, then every 0.08 s. One held as a menu
    // opens (moving the cannon, say) waits for its release.
    bool directions_active() const;
    void direction_step(int dir);
    void poll_directions();
    // Confirm: next letter, saved on the last one. Back: previous letter,
    // skipped from the first one.
    void initials_next();
    void initials_previous();
    void initials_key(const SDL_KeyboardEvent& k);
    void initials_button(SDL_GamepadButton b);
    void initials_joy_button(int b);

    // Files hold the board state wrapped with the application's own flags
    // (rewind used), see core/state_file.h.
    bool save_state_to(const fs::path& p);
    // Autosave of the game in progress (kept for "Resume last game").
    void autosave();
    // in_play: the load is asked from the pause menu, during a game. Then a
    // game that already went back in time stays out of the best scores, even
    // if the loaded state was saved before the rewind (otherwise loading an
    // older state would wash the rewind away). Outside a game (home menu,
    // "Resume last game", command line), the loaded state brings its own flag.
    bool load_state_from(const fs::path& p, bool in_play = false);

    // Values the side panel shows, read from the game's work RAM.
    bool game_running() const;
    bool second_player_turn() const;
    int current_score() const;
    int current_lives() const;
    int player_count() const;
    // A score as the game shows it: Space Invaders' four digits, or the plain number.
    std::string score_text(int v) const;

    // ------------------------------------------------------------ pacing

    void configure_pacing();

    // ------------------------------------------------------------ input

    bool key_down(ae::Action a, const bool* k) const;
    // The key of an action in this game: Thrust and Shield are also Up and Down
    // by default (Asteroids Deluxe), which a stick that goes up and down needs.
    SDL_Scancode key_of(ae::Action a) const;
    bool pad_pressed(SDL_GamepadButton b) const;
    bool button_down(ae::Action a) const;

    // Select and back on a gamepad: bottom and right buttons, swapped on a
    // Nintendo pad when the user keeps the Switch habit (A selects, on the right).
    bool nintendo_swap() const;
    SDL_GamepadButton confirm_button() const;
    SDL_GamepadButton cancel_button() const;

    void read_inputs();

    // Lunar Lander's thrust lever. A gamepad's right trigger, or its left
    // stick pushed up, sets it directly (the further, the stronger); the
    // thrust button or key moves it up while held and back down once let
    // go, over a third of a second each way, so short taps give a little
    // thrust. -1 for the other games (their thrust is a button).
    float lander_lever = 0.0f;
    int lander_pedal(bool thrust_held, bool hotkey);

    // ------------------------------------------------------------ rewind, fast forward

    // The hotkey, as in RetroBat: Select (unless a game action is bound to
    // it), and Guide as well.
    bool select_is_hotkey() const;
    bool is_hotkey_button(SDL_GamepadButton b) const;
    bool hotkey_held() const;
    // Hotkey + a button during play (RetroBat's hotkeys). Left and right,
    // rewind and fast forward, are read by update_time_mode().
    void hotkey_button(SDL_GamepadButton b);
    bool time_control_allowed() const;
    // Called once per loop: what the held keys and buttons ask for.
    void update_time_mode();

    // One frame back in time, shown like a played one but silent.
    void rewind_frame();

    void emulate_frame();

    // One frame of the game. Only the last one of a fast forward step is
    // heard and drawn.
    // False when the game just ended.
    bool play_frame(bool shown);
    // The board's part of it: the best scores the game is given, then its frame.
    void run_board(const ae::ReplayRules& rules);
    void run_board(ae::Board& b, const ae::ReplayRules& rules);
    void show_ahead(const ae::ReplayRules& rules);
    // The playing board was given another language or other settings while
    // the game stands still: its copy gets them too.
    void refresh_view() {
        if (seen_board != board) show_ahead(current_rules());
    }

    // Space Invaders' picture, without the credit counter and "INSERT COIN".
    void take_mono();

    // Space Invaders' sound port 3: vibration and light bar on the shots and
    // explosions, a flash for an extra life.
    void on_sound_events();

    // Pac-Man's events, read from its work RAM, as Space Invaders' sound port 3
    // gives theirs: Pac-Man caught (the last life: stronger and longer), a
    // ghost eaten, the bonus life.
    // Galaxian: the shot, the ship blowing up, the bonus ship, as Space Invaders.
    void on_galaxian_events();

    // Galaga: the shot, the fighter blowing up, the bonus fighter.
    void on_galaga_events();

    // Berzerk: the shot, a robot blowing up, the player hit, the bonus life.
    void on_berzerk_events();
    // Phoenix: the shot, a bird or the mothership blowing up, the ship hit,
    // the force field (a hum while it is up), the bonus ship.
    void on_phoenix_events();
    void on_dkong_events();
    void on_gorf_events();
    void on_spiders_events();
    void on_shollow_events();
    void on_scramble_events();
    void on_frogger_events();
    void on_defender_events();

    // Asteroids Deluxe: the shot, the ship blowing up, the bonus ship.
    void on_asteroids_events();

    bool fuel_beep = false; // the game's low fuel beep, the frame before
    void on_lander_events();
    // The fuel bonus of a landing, told once (the board adds it).
    uint64_t bonus_told = 0;
    void tell_fuel_bonus();

    void on_pacman_events();

    // The picture is placed between the last two emulated frames: timer
    // pacing with vsync, on a display that is not a multiple of the game's rate.
    // Only the smooth motion (Space Invaders, Pac-Man, Galaxian, Asteroids Deluxe,
    // Lunar Lander) knows where things go between frames.
    bool interpolating() const;
    double display_time() const;

    // The streaming texture the frame is uploaded to, sized for the smoothing.
    bool ensure_game_texture(int k, bool linear);

    std::string palette_name(int p) const;

    void cycle_palette(int dir);

    // Another game than Space Invaders: its board draws in colour, the
    // afterglow is the only touch added.
    // A vector game: its lines drawn at the size the picture has on the
    // screen (the last size drawn), so they stay sharp at any resolution.
    uint64_t vec_drawn_ns = 0; // when the vector picture was last drawn (afterglow)
    void upload_vector_frame(const ae::VectorList& lines);

    // A vector game's lines to draw: with the smooth motion, the objects at
    // their exact places (and between the last two frames when the display
    // is not locked to the game).
    const ae::VectorList* vector_lines();
    void vector_looks(ae::Board& b);     // the settings its pictures follow
    void picture_settings(ae::Board& b); // the same, for the games of tiles and sprites
    ae::VectorList halo_lines;

    // The key or button of an action, for the games that write it in their
    // own letters (capitals and digits).
    std::string prompt_label(ae::Action action, ae::JoyRole role, bool fr);
    void upload_colour_frame();

    void upload_frame();
    void finish_colour_frame(double t, int k);
    bool galaxian_booms() const;
    void upload_spill(double t, int k, float glow_dt);
    void show_spill(const ae::SpillBox& box, int w, int h, int margin, int k);

    // ------------------------------------------------------------ game selection
    //
    // The screen that opens at launch (Franck's choice): one row of large
    // pictures, one per game of the catalogue, drawn by the program in the
    // theme's colours (no original art), then three buttons. The row turns in
    // a loop and glides sideways; the game picked sits in the middle, zoomed.
    // A game whose ROM set is found starts in its attract mode; the others say
    // what is missing.

    bool selecting = false;
    int sel_cursor = 0;                 // a card, then kSelOpen, kSelFolder, kSelQuit after them
    std::vector<std::string> sel_roms;  // each game's ROM set, empty when not found
    int sel_card_count() const;
    static constexpr int kHitCard = -200;   // -200, -201...: the cards
    static constexpr int kHitSelButton = -300; // -300, -301, -302: the buttons

    void scan_games();
    int catalogue_index(const ae::GameEntry* g) const;
    void open_selector();
    // From the menu: a game in progress is kept for "Resume last game".
    void change_game_from_menu();
    // Back: to the game behind the screen, or quit when there is none.
    void selector_back();
    void selector_move(int vertical, int horizontal);
    void selector_wheel(float dy);
    // Brings a card to the middle: dir -1 or 1 for the next one that way,
    // 0 for the shortest way to this card.
    void selector_aim(int card, int dir);
    int last_card = 0;       // the card in the middle, also while on a button
    int sel_target = 0;      // the same, counted on through the loop's turns
    float sel_pos = 0.0f;    // where the row is, gliding towards sel_target
    float sel_speed = 0.0f;  // in cards per second
    float sel_zoom = 0.0f;   // 0..1, springy: the pop of the card picked
    float sel_zoom_speed = 0.0f;
    float sel_wheel = 0.0f;  // part of a wheel notch not used yet
    uint64_t sel_step_at = 0;
    void step_selector();
    void selector_activate();
    void open_roms_folder();
    std::string missing_rom_text(const ae::GameEntry& g) const;
    void choose_game(int i);
    // A ROM given on the command line, dropped or picked in a file dialog:
    // the game it belongs to is found from its name, else from its content.
    bool open_rom_file(const std::string& path);

    void selector_key(const SDL_KeyboardEvent& k);
    void selector_button(SDL_GamepadButton b);
    void selector_joy_button(int b);

    // An original emblem per game, drawn in the theme's accent: shapes that
    // recall how the game plays, never its characters.
    void draw_game_emblem(const ae::GameInfo& g, const SDL_FRect& r, bool lit, double t);

    void draw_selector();
    // Each card's picture, kept in a texture so that it slides and zooms
    // smoothly. Its scene has its own clock, which only runs in the middle:
    // the other cards stand still and are not drawn again.
    struct EmblemPicture {
        SDL_Texture* texture = nullptr;
        double clock = 1.0, drawn_at = -1.0;
    };
    std::vector<EmblemPicture> emblems;
    SDL_Texture* emblem_large = nullptr; // twice the size, reduced to smooth the edges
    int emblem_w = 0, emblem_h = 0, emblem_theme = -1;
    void release_emblems();
    // The live demo in the middle card (app_demo.cpp): it fades in over the
    // drawn picture once the row is at rest, and out when the row leaves.
    std::unique_ptr<ae::AttractDemo> demo; // made at the first demo
    ae::AttractDemo::Frame demo_data;
    int demo_card = -1;
    bool demo_running = false, demo_frame = false; // asked for; its pictures have come
    float demo_alpha = 0.0f;
    double demo_hz = 60.0, demo_due = 0.0; // frames of the game due now
    uint64_t demo_step_at = 0, sel_rest_at = 0;
    int demo_w = 0, demo_h = 0;
    SDL_Texture* demo_native = nullptr;  // the game's own pixels
    SDL_Texture* demo_sharp = nullptr;   // the same, a whole number of times larger
    SDL_Texture* demo_glow = nullptr;    // its light, blurred, on the sides
    SDL_Texture* demo_picture = nullptr; // all together, as the card shows it
    void start_demo(int card, int w, int h);
    void step_demo(int w, int h);
    bool compose_demo(int w, int h, bool upload);
    void release_demo();
    SDL_Texture* emblem_picture(int card, int w, int h);

    // ------------------------------------------------------------ menu

    // A game is being played (or being started): the menu opens on Pause.
    bool game_in_progress() const;
    Page root_page() const;
    void open_menu(Page p = Page::Home);
    void close_menu();
    void push_page(Page p);
    void back();
    void ask(const std::string& question, std::function<void()> yes);

    // The About window opens over the menu (opened first when needed), on Close.
    void open_about();
    void close_about();
    // Up: the photo. Down: back to the buttons. Left / right: along the buttons.
    void about_move(int vertical, int horizontal);
    void about_activate();
    // Opens a web page in the browser (only logged when driven by a test script).
    void open_link(const char* url);

    static int first_enabled(const MenuPage& p, int from, int dir);
    MenuPage& current_page();

    void menu_move(int dir);
    // Grid pages (languages): up and down by row, left and right by column.
    // The last line (Back) spans the width, below the grid.
    static int grid_step(const MenuPage& p, int vertical, int horizontal);
    // L1 / R1, Page Up / Down: five rows at once, stopping at the ends.
    void menu_jump(int dir);
    void menu_adjust(int dir);
    void menu_activate();

    std::string on_off(bool v) const;
    // A 0..10 level: "Non" at 0.
    std::string level_text(int v) const;
    std::string profile_name(int p) const;
    // Custom (ProfileManual) finds its own values again; never tuned, it
    // starts from those of the profile it leaves.
    void set_profile(int p);
    // The board and the picture follow the profile.
    void profile_changed();
    // One of the settings a profile decides was changed by hand: the profile
    // becomes Custom unless the values still are the profile's.
    void profile_touched();
    MenuItem load_state_item();
    MenuItem slot_item();
    // Leaves the game for the home menu; "Resume last game" brings it back.
    void abandon_game();
    static std::function<std::string()> fixed(std::string s);
    std::string joy_role_name(ae::JoyRole r) const;
    std::string pad_name() const;
    std::string joy_name() const;
    // The actions the game's cabinet has, in the order of the Controls page.
    // The coin is never listed: credits are handled by the launcher.
    std::vector<int> game_actions() const;
    std::string action_name(ae::Action a) const;

    // The Quit buttons: ask first only when a game is in progress.
    void quit_requested();
    // The Escape key and its gamepad shortcuts, easy to press by mistake: always ask.
    void ask_to_quit();

    // Labels are rebuilt when the language changes (see rebuild_pending).
    void build_menus();

    void open_file_dialog();

    // Keyboard, gamepad and joystick buttons while the menu is open. The
    // gamepad and joystick directions are read by poll_directions().
    // As in RetroBat: X selects and Z (W on a QWERTY keyboard, the same key
    // place) goes back, besides Enter and Escape; Page Up / Down jump.
    void menu_key(const SDL_KeyboardEvent& k);
    void menu_button(SDL_GamepadButton b);
    void menu_joy_button(int b);
    // Start in the menu: starts a game, or goes back to the one in progress.
    void menu_start();

    // ------------------------------------------------------------ layout

    // Glass of the simulated monitor around the picture, in picture widths / heights.
    static constexpr float kGlassSide = 0.075f, kGlassTop = 0.03f;

    void compute_layout();

    // The screen (app_screen.cpp): which one shows the window, and the
    // vertical screen (tate): everything is drawn upright on a canvas, then
    // turned a quarter turn onto the window.
    static std::vector<SDL_DisplayID> displays();
    static std::string display_name(SDL_DisplayID id);
    static void default_window_size(SDL_DisplayID id, int& w, int& h);
    SDL_DisplayID chosen_display() const; // 0: none chosen, or not plugged in
    void move_to_display(SDL_DisplayID id);
    void cycle_display(int dir);
    void displays_changed();
    std::string display_label() const;
    void set_fullscreen(bool on);
    int canvas_turn() const;   // degrees the picture is turned, clockwise: 0, 90 or -90
    void begin_frame();        // every drawing of a frame goes between the two
    void present_frame();
    SDL_FPoint to_canvas(float x, float y) const; // from window pixels
    bool screen_portrait = false; // the system already shows this screen upright
    SDL_Texture* tate_canvas = nullptr;
    int canvas_w = 0, canvas_h = 0;
    int shown_turn = 0;        // of the last frame, for the mouse

    // Whether the side panel should be out, and whether the game makes room
    // for it. Both, unless menu_autohide is on and a game is being played with
    // nothing to show in the panel. Like a taskbar, the pointer touching the
    // window edge on the panel's side brings the panel back over the game, and
    // keeps it while it stays over the panel.
    bool panel_needed() const;
    bool panel_wanted() const; // the same, left alone or not
    // With a game open, the menu left alone for 7 seconds goes away too, until
    // the next action. Never while it waits for an answer (a question, the
    // initials, a key to bind...).
    static constexpr uint64_t kMenuIdleNs = 7'000'000'000ull;
    void update_menu_idle();
    // The player did something. True when that only brought an open menu back:
    // the action goes no further, its line was out of sight.
    bool menu_action();
    bool pause_title_shown() const; // "Pause" over the picture
    // Only the edge opens it: a pointer left over the panel after clicking
    // "1 player" does not keep it out.
    bool panel_peeked(const Layout& l, const SDL_FRect& panel);
    // Moves both slides toward their wanted state, at the real time elapsed.
    void step_panel_slide(const Layout& l, const SDL_FRect& panel);
    static float panel_ease(float t);
    bool panel_hidden() const;

    // ------------------------------------------------------------ drawing

    ae::Glyph key_glyph(SDL_Scancode sc) const;
    ae::Glyph pad_glyph(SDL_GamepadButton b) const;
    ae::Glyph joy_glyph(ae::JoyRole r) const;
    bool preview_pad = false; // AE_PREVIEW_PAD=xbox|ps|ps5|nintendo|joycon|gamecube|joy: controller glyphs without one (screenshots)
    bool preview_joy = false;
    bool show_joy() const;
    bool show_pad() const;

    void draw_game_area();

    // The monitor without artwork: a dark rim, then the black glass with
    // round corners, darker toward its edge as a tube is.
    void draw_glass(const SDL_FRect& s);

    // The game inside the artwork view: the screen rectangle comes from the
    // layout, the rest of the region shows the backdrop, bezel and overlay.
    ae::Artwork::Options artwork_options() const;

    void draw_artwork();

    // Asteroids Deluxe: the shield's energy, a vertical gauge in the band at
    // the right of the game (within 16:9 of the game's height), drawn like
    // the bezel's side bands: white rails and bars, orange lights; it
    // glows with the shield's colour while the shield is up.
    float gauge_shown = 1.0f;
    // Where a gauge goes: beside the game, or under it on a vertical screen.
    struct GaugeSpot {
        float cx, band, y, h; // its centre, the width to share, the height to centre it in
    };
    GaugeSpot gauge_spot(const SDL_FRect& g, const SDL_FRect& bounds) const;
    void draw_shield_gauge(const SDL_FRect& g, const SDL_FRect& bounds);

    // Berzerk: the robots left in the room and its bonus, in the band at the
    // right of the game (within 16:9 of the game's height): a robot for each
    // of the room's, lit in the robots' colour while it stands, dark once
    // destroyed; under them the bonus (10 points a robot), dim until the
    // last one falls, then lit. Fades out between rooms.
    float counter_shown = 0.0f;
    int counter_left = 0, counter_total = 0;
    uint32_t counter_colour = 0;
    double bonus_since = -1.0;
    void draw_robot_counter(const SDL_FRect& g, const SDL_FRect& bounds);
    // Moon Cresta: the rocket's three stages in the band at the right of
    // the game, drawn with the game's own pictures, stacked as docked (I on
    // II on III): in colour those in play, dim those still to come, dark those
    // lost; a glow for a moment at a docking. Fades out between games.
    float stages_shown = 0.0f;
    float hammer_shown = 0.0f, hammer_level = 0.0f; // Donkey Kong's gauge: how visible, how full
    std::array<ae::Galaxian::RocketStage, 3> stage_states{}; // kept after the game's end, while it fades out
    void draw_stage_counter(const SDL_FRect& g, const SDL_FRect& bounds);
    float step_stage_counter(); // once a frame: the states, and the fade (returned)
    std::array<ae::StagePlate::Dots, 3> stage_pictures() const;
    // The same on the supplied 21:9 bezel: an instrument of its right wall,
    // in its perspective. False (nothing drawn) with another view, or when
    // the window does not show that part of the bezel.
    bool draw_stage_plate(const SDL_FRect& region);
    bool spiders_corridor(const ae::Artwork::Options& o) const;
    void draw_corridor_glow(const SDL_FRect& region, const ae::Artwork::Options& o);
    void draw_web_alarm(const SDL_FRect& region, const ae::Artwork::Options& o);
    // The spider that walks on that bezel (app_bezel_spider.cpp).
    void draw_bezel_spider(const SDL_FRect& region, const ae::Artwork::Options& o);
    void release_bezel_spider();
    // The frog that lives on Frogger's (app_bezel_frog.cpp).
    bool frogger_road(const ae::Artwork::Options& o) const;
    void draw_bezel_frog(const SDL_FRect& region, const ae::Artwork::Options& o);
    ae::FrogKind frog_kind(); // the one chance or the setting gave
    void tell_bezel_frog(const ae::Frogger::Events& ev);
    void release_bezel_frog();
    // Satan's Hollow's 21:9 bezel, alive (app_shollow_bezel.cpp).
    bool shollow_reliefs(const ae::Artwork::Options& o) const;
    bool step_shollow_bezel(ae::Artwork::Options& o);
    void draw_shollow_bezel(const SDL_FRect& region);
    void release_shollow_bezel();
    // Gorf's (app_gorf_bezel.cpp).
    bool gorf_reliefs(const ae::Artwork::Options& o) const;
    bool step_gorf_bezel(ae::Artwork::Options& o);
    void draw_gorf_bezel(const SDL_FRect& region);
    void release_gorf_bezel();
    // Berzerk's (app_berzerk_bezel.cpp).
    bool berzerk_reliefs(const ae::Artwork::Options& o) const;
    bool step_berzerk_bezel(ae::Artwork::Options& o);
    void draw_berzerk_bezel(const SDL_FRect& region, const ae::Artwork::Options& o);
    void release_berzerk_bezel();
    // Donkey Kong's (app_dkong_bezel.cpp).
    bool dkong_reliefs(const ae::Artwork::Options& o) const;
    bool step_dkong_bezel(ae::Artwork::Options& o);
    void draw_dkong_bezel(const SDL_FRect& region, const SDL_FPoint& shift);
    void release_dkong_bezel();
    // Lunar Lander's (app_lander_bezel.cpp).
    bool lander_reliefs(const ae::Artwork::Options& o) const;
    bool step_lander_bezel(ae::Artwork::Options& o);
    void draw_lander_bezel(const SDL_FRect& region, const ae::Artwork::Options& o);
    void release_lander_bezel();
    // Phoenix's (app_phoenix_bezel.cpp).
    bool phoenix_reliefs(const ae::Artwork::Options& o) const;
    bool step_phoenix_bezel(ae::Artwork::Options& o);
    void draw_phoenix_bezel(const SDL_FRect& region);
    void release_phoenix_bezel();
    // Galaga's (app_galaga_bezel.cpp).
    bool galaga_reliefs(const ae::Artwork::Options& o) const;
    bool step_galaga_bezel(ae::Artwork::Options& o);
    void draw_galaga_bezel(const SDL_FRect& region);
    void release_galaga_bezel();
    // Galaxian's (app_galaxian_bezel.cpp).
    bool galaxian_reliefs(const ae::Artwork::Options& o) const;
    bool step_galaxian_bezel(ae::Artwork::Options& o);
    void draw_galaxian_bezel(const SDL_FRect& region);
    void release_galaxian_bezel();
    // Moon Cresta's (app_mooncrst_bezel.cpp).
    bool step_mooncrst_bezel();
    void draw_mooncrst_bezel(const SDL_FRect& region);
    void release_mooncrst_bezel();
    // Asteroids Deluxe's (app_astdelux_bezel.cpp).
    bool step_astdelux_bezel(ae::Artwork::Options& o);
    void draw_astdelux_bezel(const SDL_FRect& region, const SDL_FRect& played, const ae::Artwork::Options& o);
    void release_astdelux_bezel();
    // Pac-Man's (app_pacman_bezel.cpp).
    bool step_pacman_bezel(ae::Artwork::Options& o);
    void draw_pacman_bezel(const SDL_FRect& region);
    void release_pacman_bezel();
    // Scramble's (app_scramble_bezel.cpp).
    bool scramble_reliefs(const ae::Artwork::Options& o) const;
    bool step_scramble_bezel(ae::Artwork::Options& o);
    void draw_scramble_bezel(const SDL_FRect& region, const ae::Artwork::Options& o);
    void release_scramble_bezel();
    // The walls of the recess around the game (app_bezel_walls.cpp).
    bool mirror_picture(BezelWallsShow& show);
    void draw_bezel_walls(const SDL_FRect& region, const ae::Artwork::Options& o);
    void release_bezel_walls();
    void release_stage_plate();
    struct PlateLayer {
        SDL_Texture* texture = nullptr;
        SDL_FRect rect{}; // from the bezel's corner, at plate_scale
    };
    std::array<PlateLayer, 11> plate_layers{}; // the plate, its lit edge, each stage in its three looks
    float plate_scale = 0.0f, plate_wanted = 0.0f; // the pictures' size, and the one of the last frame
    bool plate_narrow = false;
    std::string plate_label;
    // Moon Cresta: whether the view shown is the supplied 21:9 bezel (its own places hold).
    bool cockpit_view() const;
    // Donkey Kong: the time left with the hammer, beside the game while he holds it.
    void draw_hammer_gauge(const SDL_FRect& g, const SDL_FRect& bounds);

    // Corner size of the game frame and the bezel: the theme's panel corners,
    // a bit larger to read on the big picture.
    float bezel_corner() const;

    // The theme's outline (line in its corner shape, or corner brackets).
    void draw_bezel_frame(const SDL_FRect& r, float cut);

    // Galaxian's and Galaga's star fields, replaced by a parallax sky in the
    // style of Swarm Attack: shown when the game shows its stars, scrolling
    // with the game's time (still in a pause, backwards in a rewind), sliding
    // sideways against the ship. Galaga's sky follows the speed the game
    // gives its own stars (still, or rushing between stages).
    void draw_sky(const SDL_FRect& g);

    void draw_game_texture();
    ae::CrtParams crt_params() const;
    void draw_spill(const SDL_FRect& g, const SDL_FRect& bounds, uint8_t bright = 255);

    // On-screen info, at the far left of the window (right of the panel when
    // the panel sits on the left): the frame rate alone, or every detail.
    void draw_stats();

    // Score, high score, lives and players in four boxes.
    float draw_info(float x, float y, float w);

    // The hotkey drawn in the help: Select, unless a game action took it.
    SDL_GamepadButton hotkey_glyph_button() const;

    struct HintItem {
        std::vector<ae::Glyph> glyphs;
        std::string text;
    };

    std::vector<HintItem> hint_items();

    void draw_hint_bar(float x, float y, float w, float h);

    // Rewinding or fast forwarding: two arrows and a word near the top of the game.
    void draw_time_badge(const SDL_FRect& g);

    // While playing: the controls, with the glyphs of the last device used.
    void draw_controls_help(float x, float y, float w, float bottom);

    int hover_item = -100;
    int hover_position = -1;  // the position of a switch under the pointer
    // The profile switch of the menu: its thumb glides, with a little spring.
    float switch_pos = 0.0f, switch_speed = 0.0f;
    uint64_t switch_step_at = 0; // when it was last drawn
    int switch_target = 0;
    double switch_changed = -10.0; // seconds(): the thumb's flash

    // The ten best scores, from y; returns the height used.
    float draw_score_table(float x, float y, float w, float avail);

    // Statistics and achievements, from y; each returns the height used.
    void draw_medal(float cx, float cy, float radius, bool done);
    float draw_stats_table(float x, float y, float w, float avail);
    float draw_achievements(float x, float y, float w, float avail);
    float draw_all_stats(float x, float y, float w, float avail);
    // The achievement just reached, at the top of the game for a few seconds.
    void draw_announcement();

    // The three letters, as big tiles, with Save and Skip under them.
    void draw_initials(float x, float y, float w, float bottom);

    // In the attract mode, the panel shows the controls and the best scores in turn.
    bool attract_scores_turn() const;

    void draw_menu_page(float x, float y, float w, float bottom);

    // A grid of buttons (the languages), the last one (Back) across the width.
    void draw_menu_grid(MenuPage& p, float x, float y, float w, float bh, float gap);
    // The switch at the bottom of a page (MenuItem::positions).
    void draw_switch(const MenuItem& item, int index, bool focused, const SDL_FRect& r);

    void draw_confirm(float x, float y, float w);

    // The About window, modelled on Swarm Attack's: the author's photo (a
    // link to his GitHub profile), the logo, a few facts, the project link,
    // then GitHub profile / GitHub project / Close. Drawn in the theme's
    // colours, fonts, corners, frame and focus mark, over a veil.
    void draw_about();

    void draw_toast(float x, float y_bottom, float w);

    ae::Color th_title() const;

    void draw_panel();

    void draw();

    // ------------------------------------------------------------ events

    const Hit* hit_at(float x, float y) const;

    // Hover follows the pointer, using the areas of the frame just drawn.
    void update_hover();
    SDL_Cursor* hand_cursor = nullptr;
    bool hand_cursor_on = false;

    void mouse_motion(float x, float y);

    void mouse_click(float x, float y, int button);
    void slider_drag_to(float x);
    void mouse_release(int button);

    void handle_event(SDL_Event ev);

    // A joystick button, by its role (Controls page).
    void joy_button_down(int b);

    // Start (gamepad) or Pause (joystick) pauses or resumes a running game,
    // however long it is held: the menu is on Guide (gamepad) or Back
    // (joystick). In the attract mode the same button starts a game instead
    // (read_inputs).
    void start_pressed();
    bool spiders_intro() const; // its pages before a ship or a wave: fire or start skips them
    // The gamepad or joystick playing a game was unplugged, ran out of battery
    // or went out of range: the game stops on the Pause menu. Plugging it back
    // in does not resume it, the player picks Continue.
    void controller_lost(const std::string& what);
    void toggle_pause();

    void update_pad_family();
    // Makes the gamepad that just sent something the active one.
    SDL_Gamepad* use_pad(SDL_JoystickID id);
    std::string pad_kind() const;

    // A key bound to a game action (Controls page) is never also a shortcut.
    bool key_bound(SDL_Scancode sc) const;
    // Shortcuts during play, laid out as RetroBat's keyboard hotkeys.
    void game_key(const SDL_KeyboardEvent& k);
    // K: pauses, then each press plays one more frame.
    void frame_advance();
    void toggle_fullscreen();

    // Menus are rebuilt outside of their own callbacks.
    void after_events();

    void save_shot(const std::string& file);

    // ------------------------------------------------------------ F12 capture
    //
    // F12 saves the picture on screen, as shown (menu, bezel, CRT look
    // included), in "captures" next to the program, named after the local
    // date and time. The pixels are read here; the PNG is written by a
    // worker thread so that the game does not stutter.
    bool capture_pending = false;
    std::atomic<bool> capture_failed{false};
    std::vector<std::thread> capture_workers;

    fs::path next_capture_path() const;

    void take_capture();

    void finish_captures();

    // ------------------------------------------------------------ replays (app_replay.cpp)
    //
    // Every game is recorded as it is played (core/replay.h). At its end it is
    // kept in save/<game>/replays: the last game, and the five best. A saved
    // state takes its recording along (slot1.aereplay beside slot1.state).
    // The menu plays them again on the game's own board, where nothing is then
    // counted, saved or recorded.
    ae::ReplayRecorder recorder;
    ae::ReplayPlayer replayer;
    ae::ReplayRules cabinet_rules;  // the switches the board was given when it was reset
    std::vector<ae::ReplayFile> replays; // the current game's, best first
    int replay_chosen = -1;         // in `replays`, for the Replay page
    uint64_t replay_seen_at = 0;    // when its bar was last called for
    uint64_t replay_jump_at = 0;
    int recorded_players = 1;       // while the game runs: Moon Cresta changes it at its end
    bool replaying() const { return replayer.active(); }
    fs::path replays_dir() const { return game_dir() / "replays"; }
    static fs::path recording_path(const fs::path& state);
    ae::ReplayRules current_rules() const;
    void apply_replay_rules(const ae::ReplayRules& r);
    void keep_replay();             // the game just ended
    void reset_effects();           // motion, effects and watchers, after a jump in time
    void refresh_replays();         // the folder, and the Replays page
    void build_replay_pages();
    std::string replay_name(const ae::Replay::Summary& s) const;
    std::string time_text(double secs) const; // "4:07"
    double replay_seconds(uint32_t frames) const { return double(frames) / info().refresh_hz; }
    uint32_t replay_end() const;    // its last frame, the "GAME OVER" that follows included
    bool start_replay(int i);
    void leave_replay();            // back to the game's demo, the menu on the Replays page
    void seek_replay(double secs);  // from where it is
    void seek_replay_to(uint32_t frame);
    void replay_key(const SDL_KeyboardEvent& k);
    void replay_button(SDL_GamepadButton b);
    void replay_joy_button(int b);
    void draw_replay_bar(const SDL_FRect& g);
    void draw_replay_help(float x, float y, float w, float bottom);

    // ------------------------------------------------------------ videos (app_film.cpp)
    //
    // A replay played as fast as the PC can, each picture drawn at the size of
    // the video on a texture, read back and given to the encoder with its sound.
    struct Film {
        ae::VideoFile file;
        ae::VideoFormat format;
        fs::path path, final_path;
        SDL_Texture* target = nullptr;
        double samples_due = 0.0;
        uint64_t drawn_at = 0, began_at = 0; // real time
        uint32_t pictures = 0;
        std::vector<float> sound;            // of the picture being made
        bool game_only = false;
    };
    std::unique_ptr<Film> film;
    bool filming() const { return film != nullptr; }
    void start_film(int i);
    void film_tick();               // called in place of the usual loop: some pictures, then the progress
    void film_picture();
    void end_film(bool keep);
    void draw_film_progress();
    void film_event(const SDL_Event& ev);
    void open_videos_folder();

    // ------------------------------------------------------------ test input
    //
    // AE_TEST_INPUT=FILE: one command per line, "SECONDS COMMAND ARGS", run
    // when the app has been up that long. Plugs SDL virtual devices, so the
    // real gamepad and joystick paths run without the hardware:
    //   pad [MODEL] | joy              plug a virtual gamepad (MODEL: ps4, ps5, switch, joycon-left,
    //                                  joycon-right, xbox) / plain joystick (2 axes, 1 hat, 12 buttons)
    //   pad-button NAME 0|1            NAME as SDL names it: a, b, start, dpup...
    //   pad-axis NAME VALUE            leftx, lefty...
    //   joy-button N 0|1 | joy-hat up|down|left|right|centered | joy-axis N VALUE
    //   key NAME                       a key press and release (SDL key name)
    //   wheel UP|DOWN | rclick         mouse wheel step / right button
    //   mouse-down|mouse-move|mouse-up X Y  left button, render coordinates (sliders)
    //   shot FILE | state | quit       PNG of the next picture / log the menu state / stop
    //   game ID                        select a game without its ROM (invaders, pacman): its menus
    //   menu PAGE                      open the menu on a page (home, options, game, picture, crt,
    //                                  artwork, sound, controls, interface, language, game-language,
    //                                  advanced)
    //   items                          log the lines of the page on screen ("ITEMS ...")
    // "state" also logs SCREEN: selection screen, its cursor, game, ROM loaded, language.
    // At most one command runs per frame (see run_test_input()).
    // AE_TEST_LOG=FILE: the log is also written to FILE (UI tests, see tests/ui).
    // AE_WINDOW_SIZE=WxH: the window at that size (a 21:9 screen for instance).
    //   (key F12 takes a real capture, in "captures" next to the program)
    struct TestLine {
        double at = 0;
        std::vector<std::string> words;
    };
    std::vector<TestLine> test_lines;
    size_t test_next = 0;
    std::string test_shot;
    std::string test_view_shot; // test input "view-shot": the screen as shown, effects and all
    SDL_Joystick* test_pad = nullptr;
    SDL_Joystick* test_joy = nullptr;

    void load_test_input();
    SDL_Joystick* plug_virtual(bool gamepad, const std::string& model = "");
    void push_key(const std::string& name);
    // One command per frame at most: a key pushed now is handled by the next
    // frame's events before the next command runs, so that "key Return" then
    // "items" log the new page even on a slow machine (UI tests).
    void run_test_input();

    void shutdown();
};

} // namespace ae::app
