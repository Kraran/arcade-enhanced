// Arcade Enhanced: the game beside a side panel menu (themes, mouse, keyboard,
// gamepad, plain joystick).
//
// usage: arcade_enhanced [options] [path/to/invaders.zip]
//   --sync=auto|exact, --frame-delay=MS, --volume=0..100, --mono, --fullscreen, --no-vsync,
//   --motion=on|off: smooth motion (Space Invaders, Pac-Man)
//   --perf-log: write the time spent per frame in each step, once a second
//   --shot=FILE [--shot-after=SECONDS]: save a PNG of the window after a delay, then quit
// Tests: AE_TEST_INPUT=FILE plays timed input lines (virtual gamepad and
// joystick, plugged and unplugged, keys, screenshots), see run_test_input().
// Command line options override the saved settings for this session only.
//
// The ROM is never bundled. The player puts it in the "roms" folder next to
// the executable (created on first launch): the game then starts by itself.
// It can also be given on the command line, dropped on the window or picked
// from the menu; it is then copied into "roms" for the next launches.

#include "../core/games.h"
#include "../core/pacman.h"
#include "../core/astdelux.h"
#include "../core/llander.h"
#include "../core/galaxian.h"
#include "../core/galaga.h"
#include "../core/berzerk.h"
#include "../core/berzerk_fx.h"
#include "../core/game_text.h"
#include "../core/launcher.h"
#include "../core/machine.h"
#include "../core/motion.h"
#include "../core/pacman_motion.h"
#include "../core/galaxian_motion.h"
#include "../core/galaga_motion.h"
#include "../core/starfield.h"
#include "../core/persistence.h"
#include "../core/rewind.h"
#include "../core/scoreboard.h"
#include "../core/vector_render.h"
#include "../core/state_file.h"
#include "../core/atomic_file.h"
#include "../core/path_utf8.h"
#include "../core/rom.h"
#include "../core/scale.h"
#include "../core/sound.h"
#include "../core/stereo.h"
#include "settings.h"
#include "artwork.h"
#include "crt.h"
#include "lang.h"
#include "ui.h"
#include "app_prelude.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "app.h"

using namespace ae::app;

// AE_TEST_LOG=FILE: every log line also goes to FILE, for the UI tests
// (the log of a Windows program is not on any console).
static std::FILE* g_test_log = nullptr;
static void test_log_output(void* userdata, int category, SDL_LogPriority priority, const char* message) {
    if (g_test_log) {
        std::fprintf(g_test_log, "%s\n", message);
        std::fflush(g_test_log);
    }
    SDL_GetDefaultLogOutputFunction()(userdata, category, priority, message);
}

int main(int argc, char** argv) {
    if (const char* f = SDL_getenv("AE_TEST_LOG")) {
        g_test_log = ae::open_file(path_of(f), "w");
        if (g_test_log) SDL_SetLogOutputFunction(test_log_output, nullptr);
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    App app;
    app.cmd = parse_cmdline(argc, argv);
    for (const std::string& u : app.cmd.unknown) {
        // The log, and stderr for a console (useless but harmless for a
        // Windows program started from the Explorer).
        SDL_Log("command line: unknown option or extra argument ignored: %s", u.c_str());
        std::fprintf(stderr, "arcade_enhanced: ignored argument: %s\n", u.c_str());
    }
    app.setup_paths();
    app.migrate_save_files();
    app.settings.load(app.settings_path());
    if (app.cmd.exact_sync) app.settings.exact_sync = *app.cmd.exact_sync;
    if (app.cmd.mono) app.settings.palette = *app.cmd.mono ? 1 : 0;
    if (app.cmd.fullscreen) app.settings.fullscreen = *app.cmd.fullscreen;
    if (app.cmd.frame_delay_ms) app.settings.frame_delay_ms = *app.cmd.frame_delay_ms;
    if (app.cmd.volume) app.settings.volume = *app.cmd.volume;
    app.settings.apply_profile();
    app.file_dialog_event = SDL_RegisterEvents(1);

    // A 16:9 window (9:16 on an upright screen) sized from the screen chosen in the menu.
    int win_w = 1280, win_h = 720;
    const SDL_DisplayID display = app.chosen_display();
    App::default_window_size(display ? display : SDL_GetPrimaryDisplay(), win_w, win_h);
    // Tests: AE_WINDOW_SIZE=WxH opens the window at that size (another
    // screen shape, a 21:9 one for instance).
    if (const char* size = SDL_getenv("AE_WINDOW_SIZE")) {
        int w = 0, h = 0;
        if (SDL_sscanf(size, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 200) {
            win_w = w;
            win_h = h;
        }
    }
    // Render driver. "auto" means OpenGL on Windows: on an Intel UHD 630 the
    // Direct3D drivers skip about 15 refreshes a second at 60 Hz, OpenGL none.
    // The SDL_RENDER_DRIVER environment variable still wins.
    std::string driver = app.settings.renderer;
#ifdef _WIN32
    if (driver == "auto") driver = "opengl";
#endif
    if (driver != "auto" && !SDL_getenv("SDL_RENDER_DRIVER")) SDL_SetHint(SDL_HINT_RENDER_DRIVER, driver.c_str());
    const SDL_WindowFlags win_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                      (display ? SDL_WINDOW_HIDDEN : 0); // shown once on its screen
    if (!SDL_CreateWindowAndRenderer("Arcade Enhanced", win_w, win_h, win_flags, &app.window, &app.renderer)) {
        SDL_Log("renderer %s: %s, trying the default one", driver.c_str(), SDL_GetError());
        SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
        if (!SDL_CreateWindowAndRenderer("Arcade Enhanced", win_w, win_h, win_flags, &app.window, &app.renderer)) {
            std::fprintf(stderr, "window: %s\n", SDL_GetError());
            return 1;
        }
    }
    if (const char* name = SDL_GetRendererName(app.renderer)) app.renderer_name = name;
    SDL_Log("renderer: %s", app.renderer_name.c_str());
    SDL_SetWindowMinimumSize(app.window, 640, 400);

    if (display) {
        SDL_SetWindowPosition(app.window, int(SDL_WINDOWPOS_CENTERED_DISPLAY(display)),
                              int(SDL_WINDOWPOS_CENTERED_DISPLAY(display)));
        SDL_ShowWindow(app.window);
    }
    if (app.settings.fullscreen) SDL_SetWindowFullscreen(app.window, true);
    if (display) {
        // A window manager may have placed the new window elsewhere.
        SDL_SyncWindow(app.window);
        if (SDL_GetDisplayForWindow(app.window) != display) app.move_to_display(display);
    }
    if (!app.ui.init(app.renderer)) {
        std::fprintf(stderr, "fonts: %s\n", SDL_GetError());
        return 1;
    }

    app.df_panel.set_writer([&app](ae::DefenderPanel::Face face, int pixels, const std::string& text) {
        ae::Ui::Ink ink = app.ui.ink(face == ae::DefenderPanel::Face::Number ? ae::FontFile::Orbitron : ae::FontFile::Rajdhani, pixels, text);
        return ae::DefenderPanel::Ink{ink.w, ink.h, std::move(ink.v)};
    });

    app.vsync = app.cmd.vsync && SDL_SetRenderVSync(app.renderer, 1);
    if (!app.cmd.vsync) SDL_SetRenderVSync(app.renderer, 0);
    if (app.renderer_name == "opengl")
        app.gl_finish = reinterpret_cast<void(SDLCALL*)()>(SDL_GL_GetProcAddress("glFinish"));
    app.configure_pacing();
    app.load_records();
    app.audio.open();
    app.ui_sound.open();
    app.build_menus();
    app.load_test_input();
    if (const char* p = SDL_getenv("AE_PREVIEW_PAD")) {
        std::string f = p;
        app.preview_pad = true;
        app.preview_joy = f == "joy";
        app.ui.set_pad_type(f == "ps5"         ? SDL_GAMEPAD_TYPE_PS5
                            : f == "ps"        ? SDL_GAMEPAD_TYPE_PS4
                            : f == "nintendo"  ? SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO
                            : f == "joycon"    ? SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT
                            : f == "gamecube"  ? SDL_GAMEPAD_TYPE_GAMECUBE
                                               : SDL_GAMEPAD_TYPE_XBOXONE);
    }

    // The last game picked is the one behind the selection screen.
    const ae::GameEntry* last = ae::find_game(app.settings.last_game);
    app.select_board(last && last->available() ? *last : ae::game_catalogue().front());
    if (app.cmd.motion) app.settings.smooth_motion = *app.cmd.motion; // after the game's profile
    // A ROM given on the command line starts at once; otherwise the game
    // selection screen opens.
    if (app.cmd.rom.empty() || !app.open_rom_file(app.cmd.rom)) app.open_selector();
    else if (!app.cmd.load_state.empty() && !app.load_state_from(path_of(app.cmd.load_state)))
        SDL_Log("cannot load the state %s", app.cmd.load_state.c_str());

    uint64_t next_deadline = SDL_GetTicksNS();
    uint64_t refresh_index = 0, emulated = 0, last_draw = 0;
    double phoenix_tick = 0.0;
    bool playing = false; // the last picture was the game's
#ifdef _WIN32
    bool phoenix_priority = false;
#endif

    while (app.running) {
        const bool was_selecting = app.selecting;
        // The game's clock is read at the refresh, before the wait: the wait
        // changes when the hands are read, not how evenly things move.
        const uint64_t tick = SDL_GetTicksNS();
        app.wait_for_hands(playing);
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) app.handle_event(ev);
        app.after_events();
        if (app.filming()) {
            app.run_test_input();
            app.film_tick();
            next_deadline = SDL_GetTicksNS();
            refresh_index = emulated = last_draw = 0;
            phoenix_tick = 0.0;
            continue;
        }
        app.poll_directions();
        app.update_light();
        app.run_test_input();
        app.update_time_mode();

        // Time spent selecting and preloading a ROM is not emulation debt.
        if (was_selecting && !app.selecting && app.phoenix()) {
            next_deadline = SDL_GetTicksNS();
            refresh_index = emulated = last_draw = 0;
            phoenix_tick = 0;
        }
        const bool active = app.game_started && !app.paused && (!app.in_menu || app.finishing_words()) && !app.selecting;
        playing = active;
        if (app.in_menu && !active) app.follow_ranking();
#ifdef _WIN32
        // Keep the presentation thread ahead of background work only while
        // Phoenix is running. Never request real-time scheduling.
        const bool priority = active && app.phoenix() && app.vsync && app.settings.smooth_motion;
        if (priority != phoenix_priority) {
            SDL_SetCurrentThreadPriority(priority ? SDL_THREAD_PRIORITY_HIGH : SDL_THREAD_PRIORITY_NORMAL);
            phoenix_priority = priority;
        }
#endif
        if (app.pacer.locked) {
            // One game frame per refresh (or per 2 / 4). When the driver
            // skips a refresh, the frames it would have shown are emulated
            // anyway, so that the game keeps its speed.
            const uint64_t rpf = uint64_t(app.pacer.refreshes_per_frame);
            const uint64_t due = refresh_index / rpf + 1;
            if (!active) {
                emulated = due;
            } else if (emulated < due) {
                for (int n = 0; emulated < due && n < 4; ++n, ++emulated) app.emulate_frame();
                emulated = due;
            }
            if (active && app.phoenix()) app.frame_alpha = double(refresh_index % rpf) / double(rpf);
            app.draw();
            const uint64_t now = SDL_GetTicksNS();
            uint64_t refreshes = 1;
            if (last_draw && app.pacer.refresh > 0.0f) {
                const double r = double(now - last_draw) * double(app.pacer.refresh) / 1e9;
                refreshes = uint64_t(std::clamp<long>(std::lround(r), 1, 4));
            }
            last_draw = now;
            refresh_index += refreshes;
        } else if (app.vsync) {
            // Display not a multiple of the game's rate: the game runs on a
            // timer and every refresh is drawn, the picture placed between the
            // last two frames. The display's vsync paces the loop.
            const uint64_t frame_ns = app.pacer.frame_ns();
            const uint64_t draw_start = SDL_GetTicksNS();
            uint64_t now = tick;
            // Filter sub-refresh scheduling jitter, but keep the original
            // board clock and resynchronise immediately after a missed tick.
            if (active && app.phoenix() && app.settings.smooth_motion && app.pacer.refresh > 0) {
                const double period = 1e9 / app.pacer.refresh;
                const double predicted = phoenix_tick + period;
                const double error = double(now) - predicted;
                phoenix_tick = std::abs(error) < 0.45 * period ? predicted + 0.08 * error : double(now);
                now = uint64_t(phoenix_tick);
            } else {
                phoenix_tick = 0;
            }
            // A slow refresh is caught up, up to 8 frames; beyond, time is dropped.
            if (now > next_deadline + 8 * frame_ns) next_deadline = now - 7 * frame_ns;
            while (now >= next_deadline) {
                if (active) app.emulate_frame();
                next_deadline += frame_ns;
            }
            if (active || !app.phoenix())
                app.frame_alpha = active ? std::clamp(1.0 - double(next_deadline - now) / double(frame_ns), 0.0, 1.0) : 1.0;
            app.draw();
            // A driver that ignores vsync would spin: leave the CPU some rest.
            if (SDL_GetTicksNS() - draw_start < 1'000'000ull) SDL_DelayPrecise(1'000'000ull);
        } else {
            uint64_t now = SDL_GetTicksNS();
            if (now >= next_deadline) {
                if (active) app.emulate_frame();
                app.draw();
                next_deadline += app.pacer.frame_ns();
                if (now > next_deadline + 4 * app.pacer.frame_ns()) next_deadline = now + app.pacer.frame_ns();
            } else {
                SDL_DelayPrecise(next_deadline - now);
            }
        }
    }

#ifdef _WIN32
    if (phoenix_priority) SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_NORMAL);
#endif
    app.finish_captures();
    app.shutdown();
    app.ui.shutdown();
    for (SDL_Gamepad* p : app.pads) SDL_CloseGamepad(p);
    if (app.joy) SDL_CloseJoystick(app.joy);
    if (app.audio.stream) SDL_DestroyAudioStream(app.audio.stream);
    if (app.ui_sound.stream) SDL_DestroyAudioStream(app.ui_sound.stream);
    app.crt.release();
    if (app.upscaled) SDL_DestroyTexture(app.upscaled);
    app.artwork.close();
    app.release_stage_plate();
    app.release_bezel_spider();
    app.release_bezel_frog();
    app.release_shollow_bezel();
    app.release_gorf_bezel();
    app.release_berzerk_bezel();
    app.release_dkong_bezel();
    app.release_lander_bezel();
    app.release_phoenix_bezel();
    app.release_galaga_bezel();
    app.release_galaxian_bezel();
    app.release_mooncrst_bezel();
    app.release_astdelux_bezel();
    app.release_pacman_bezel();
    app.release_scramble_bezel();
    app.release_bezel_walls();
    app.release_demo();
    app.demo.reset();
    app.release_emblems();
    if (app.tate_canvas) SDL_DestroyTexture(app.tate_canvas);
    SDL_DestroyTexture(app.texture);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
