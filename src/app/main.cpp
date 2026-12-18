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

namespace fs = std::filesystem;

namespace {

// The Space Invaders picture, kept as one byte per pixel for its own
// colouring, smoothing and motion (other games are drawn in colour by their board).
constexpr int W = ae::Machine::kScreenWidth;
constexpr int H = ae::Machine::kScreenHeight;
constexpr int kDefaultScale = 3;
constexpr int kAudioRate = 48000;
constexpr double kAudioTargetSec = 0.045;
constexpr uint64_t kLongPressNs = 600'000'000ull;

// ---------------------------------------------------------------- options

struct CmdLine {
    std::string rom;
    std::optional<bool> exact_sync, mono, fullscreen, motion;
    bool perf_log = false;
    std::optional<int> frame_delay_ms, volume;
    bool vsync = true;
    std::string shot;         // --shot=FILE: save a PNG of the window, then quit (tests)
    double shot_after = 45.0; // --shot-after=SECONDS
    std::string load_state;   // --load-state=FILE: start from a saved state (tests)
    std::vector<std::string> unknown; // options not understood: reported, then ignored
};

CmdLine parse_cmdline(int argc, char** argv) {
    CmdLine o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&](const char* key) -> const char* {
            size_t n = std::strlen(key);
            return a.compare(0, n, key) == 0 ? a.c_str() + n : nullptr;
        };
        if (const char* v = value("--sync=")) o.exact_sync = std::string(v) == "exact";
        else if (const char* d = value("--frame-delay=")) o.frame_delay_ms = std::clamp(std::atoi(d), 0, 12);
        else if (const char* vol = value("--volume=")) o.volume = std::clamp(std::atoi(vol), 0, 100);
        else if (a == "--mono") o.mono = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (const char* mo = value("--motion=")) o.motion = std::string(mo) != "off";
        else if (a == "--perf-log") o.perf_log = true;
        else if (const char* f = value("--shot=")) o.shot = f;
        else if (const char* t = value("--shot-after=")) o.shot_after = std::atof(t);
        else if (const char* ls = value("--load-state=")) o.load_state = ls;
        else if (a.rfind("--", 0) == 0) o.unknown.push_back(a);
        else if (o.rom.empty()) o.rom = a;
        else o.unknown.push_back(a); // a second ROM
    }
    return o;
}

// ---------------------------------------------------------------- display

uint32_t band_color(int x, int y) {
    const uint32_t white = 0xFFFFFF, red = 0xFF3030, green = 0x30FF50;
    if (y >= 32 && y < 64) return red;
    if (y >= 184 && y < 240) return green;
    if (y >= 240 && x >= 16 && x < 134) return green;
    return white;
}

constexpr int kPaletteCount = 6;
// Not in the menu: white with a green ground line, used under an artwork's
// colour overlay (the overlays leave most of that line white).
constexpr int kPaletteUnderOverlay = 100;
constexpr int kGroundLine = 239; // row of the line under the player's base

uint32_t rgb(float r, float g, float b) {
    auto c = [](float v) { return uint32_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return (c(r) << 16) | (c(g) << 8) | c(b);
}

// Hue 0..1 to a bright colour.
uint32_t hue_color(float h) {
    h = h - std::floor(h);
    float r = std::fabs(h * 6 - 3) - 1, g = 2 - std::fabs(h * 6 - 2), b = 2 - std::fabs(h * 6 - 4);
    auto lift = [](float v) { return 0.35f + 0.65f * std::clamp(v, 0.0f, 1.0f); };
    return rgb(lift(r), lift(g), lift(b));
}

// Colour of a lit pixel at (x, y) of the 224x256 picture.
uint32_t palette_color(int palette, int x, int y) {
    const float t = float(y) / float(H - 1);
    switch (palette) {
    case 1: return 0xFFFFFF;
    case kPaletteUnderOverlay: return y == kGroundLine ? 0x30FF50 : 0xFFFFFF;
    case 2: return 0x40FF70; // green phosphor
    case 3: return 0xFFB43C; // amber phosphor
    case 4: return hue_color(0.83f - 0.83f * t); // rainbow, magenta at the top to red at the bottom
    case 5: return rgb(0.25f + 0.75f * t, 0.95f - 0.6f * t, 1.0f); // neon, cyan to magenta
    default: return band_color(x, y);
    }
}

struct Pacer {
    bool locked = false;
    int refreshes_per_frame = 1;
    double game_hz = ae::Machine::kRefreshHz; // the original board's frame rate
    double emu_rate = ae::Machine::kRefreshHz;
    float refresh = 0.0f;

    void configure(float display_hz, bool vsync, bool exact, double board_hz) {
        refresh = display_hz;
        game_hz = board_hz;
        locked = false;
        refreshes_per_frame = 1;
        emu_rate = game_hz;
        if (!exact && vsync && display_hz > 0.0f) {
            int n = std::max(1, int(std::lround(display_hz / game_hz)));
            double r = double(display_hz) / n;
            if (std::fabs(r / game_hz - 1.0) < 0.02) {
                locked = true;
                refreshes_per_frame = n;
                emu_rate = r;
            }
        }
    }
    uint64_t frame_ns() const { return uint64_t(1e9 / emu_rate); }
};

// Time spent in each step, summed over one second, to find what slows a PC.
struct Perf {
    uint64_t emulate = 0, image = 0, render = 0, present = 0; // nanoseconds
    // The picture step, split: motion compose, colouring, afterglow, texture upload.
    uint64_t img_compose = 0, img_colour = 0, img_trail = 0, img_upload = 0;
    double compose_ms = 0, colour_ms = 0, trail_ms = 0, upload_ms = 0;
    uint64_t draws = 0, worst = 0, last_present = 0;
    int missed = 0; // refreshes skipped: the display waited more than one refresh
    // Last second, per drawn frame, in milliseconds.
    double emulate_ms = 0, image_ms = 0, render_ms = 0, present_ms = 0, worst_ms = 0;
    int draws_per_s = 0, missed_per_s = 0;

    void roll() {
        const double n = double(std::max<uint64_t>(1, draws));
        emulate_ms = double(emulate) / n / 1e6;
        image_ms = double(image) / n / 1e6;
        render_ms = double(render) / n / 1e6;
        present_ms = double(present) / n / 1e6;
        worst_ms = double(worst) / 1e6;
        compose_ms = double(img_compose) / n / 1e6;
        colour_ms = double(img_colour) / n / 1e6;
        trail_ms = double(img_trail) / n / 1e6;
        upload_ms = double(img_upload) / n / 1e6;
        img_compose = img_colour = img_trail = img_upload = 0;
        draws_per_s = int(draws);
        missed_per_s = missed;
        emulate = image = render = present = draws = worst = 0;
        missed = 0;
    }
};

// ---------------------------------------------------------------- audio

struct Audio {
    SDL_AudioStream* stream = nullptr;
    ae::SoundSynth synth{kAudioRate};
    std::vector<float> buf;
    double acc = 0.0;
    bool paused = false;

    void open() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kAudioRate}; // stereo: each effect placed where its source is
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!stream) SDL_Log("audio unavailable: %s", SDL_GetError());
        else SDL_ResumeAudioStreamDevice(stream);
    }
    int queued_samples() const { return stream ? SDL_GetAudioStreamQueued(stream) / int(2 * sizeof(float)) : 0; }

    // One frame of sound: Space Invaders' is synthesized here from its sound
    // ports, every other board makes its own (Board::mix_sound).
    void render(ae::Board& b, const ae::Machine* inv, int n) {
        buf.resize(size_t(2 * n));
        if (inv) {
            synth.set_positions(ae::read_sound_positions(*inv));
            synth.render_frame(inv->sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), n);
            return;
        }
        std::fill(buf.begin(), buf.end(), 0.0f);
        b.mix_sound(buf.data(), n, kAudioRate);
        const float g = synth.muted ? 0.0f : synth.volume;
        for (float& s : buf) s *= g;
    }
    void push(ae::Board& b, const ae::Machine* inv, double emu_rate) {
        if (!stream) return;
        const double target = kAudioRate * kAudioTargetSec;
        int queued = queued_samples();
        if (queued > target * 3) {
            SDL_ClearAudioStream(stream);
            queued = 0;
        }
        double correction = std::clamp((target - queued) / target * 0.01, -0.01, 0.01);
        acc += kAudioRate / emu_rate * (1.0 + correction);
        int n = int(acc);
        acc -= n;
        render(b, inv, n);
        if (queued < target / 3) {
            // The queue is nearly empty (start, resume from pause, underrun):
            // fill it ahead with silence. Stretching this frame's sound over
            // more samples, as before, lowered its pitch for that frame.
            const std::vector<float> silence(size_t(2 * int(target / 2)), 0.0f);
            SDL_PutAudioStreamData(stream, silence.data(), int(silence.size() * sizeof(float)));
        }
        SDL_PutAudioStreamData(stream, buf.data(), n * int(2 * sizeof(float)));
    }
    // A frame played but not heard (fast forward): the synthesizer follows
    // the game, nothing is queued.
    void skip(ae::Board& b, const ae::Machine* inv, double emu_rate) {
        render(b, inv, std::max(1, int(kAudioRate / emu_rate)));
    }
    void cut() {
        if (stream) SDL_ClearAudioStream(stream);
    }
    void pause(bool p) {
        if (!stream || p == paused) return;
        paused = p;
        if (p) {
            SDL_PauseAudioStreamDevice(stream);
        } else {
            SDL_ClearAudioStream(stream);
            SDL_ResumeAudioStreamDevice(stream);
        }
    }
};

// ---------------------------------------------------------------- files

// Paths held in a std::string are UTF-8 (SDL's convention, and ours: see
// core/path_utf8.h). Never p.string() or fs::path(std::string) directly: on
// Windows they go through the ANSI code page.
std::string path_str(const fs::path& p) { return ae::path_to_utf8(p); }
fs::path path_of(const std::string& utf8) { return ae::path_from_utf8(utf8); }

std::optional<std::vector<uint8_t>> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::nullopt;
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Atomic (core/atomic_file.h): a crash in the middle keeps the previous file.
bool write_file(const fs::path& p, const std::vector<uint8_t>& data) {
    return ae::write_file_atomic(p, data.data(), data.size());
}

// ---------------------------------------------------------------- menu sounds

// Short synthesized beeps for the menu, on their own stream so that they
// play while the game sound is paused.
struct UiSound {
    SDL_AudioStream* stream = nullptr;
    enum Kind { Move, Select, Back, Toggle, Error };

    void open() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kAudioRate};
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (stream) SDL_ResumeAudioStreamDevice(stream);
    }
    void play(Kind k, float volume) {
        if (!stream || volume <= 0.0f) return;
        struct Note { float f0, f1, dur; };
        std::vector<Note> notes;
        switch (k) {
        case Move: notes = {{1320, 1320, 0.028f}}; break;
        case Select: notes = {{880, 880, 0.035f}, {1320, 1320, 0.05f}}; break;
        case Back: notes = {{700, 700, 0.03f}, {470, 470, 0.045f}}; break;
        case Toggle: notes = {{990, 1180, 0.04f}}; break;
        case Error: notes = {{220, 180, 0.09f}}; break;
        }
        std::vector<float> buf;
        double phase = 0.0;
        for (const Note& n : notes) {
            int count = int(n.dur * kAudioRate);
            for (int i = 0; i < count; ++i) {
                float t = float(i) / float(count);
                float f = n.f0 + (n.f1 - n.f0) * t;
                phase += f / kAudioRate;
                float env = std::min(1.0f, float(i) / 96.0f) * (1.0f - t) * (1.0f - t);
                float sq = std::sin(float(phase * 6.283185307)) > 0.0f ? 1.0f : -1.0f;
                float s = 0.7f * std::sin(float(phase * 6.283185307)) + 0.3f * sq;
                buf.push_back(s * env * 0.16f * volume);
            }
        }
        if (SDL_GetAudioStreamQueued(stream) > kAudioRate) SDL_ClearAudioStream(stream);
        SDL_PutAudioStreamData(stream, buf.data(), int(buf.size() * sizeof(float)));
    }
};

// ---------------------------------------------------------------- menu model

struct MenuItem {
    // Every member has a default: the menus are written as {label, value,
    // activate...} and stop at the last one they need.
    std::function<std::string()> label = {};
    std::function<std::string()> value = {};   // optional: shown on the right
    std::function<void()> activate = {};       // Enter / A / click
    std::function<void(int)> adjust = {};      // Left / Right
    std::function<bool()> enabled = {};        // optional: greyed out when false
    std::function<ae::Glyph()> glyph = {};     // optional: a key or button shown on the right
    std::function<float()> slider = {};        // optional: drawn as a slider, position 0..1
    std::function<void(float)> slide = {};     // sets the value from a slider position (mouse drag)
    bool header = false;                       // a group title: drawn small, never focused or clicked
    bool submenu = false;                      // opens a page (drawn with a chevron)
    std::string flag = {};                     // language id: a flag before the label
    std::function<std::string()> value_flag = {}; // language id: a flag before the value
    std::function<bool()> checked = {};        // the current choice among the page's lines
    bool invaders_only = false;                // Options > Game: a Space Invaders setting, hidden for the other games
    bool explosions_only = false;              // Options > Game: animated explosions (Space Invaders, Asteroids Deluxe, Lunar Lander)
    bool pacman_only = false;                  // Options > Game: a Pac-Man setting, hidden for the other games
    bool galaxian_only = false;                // Options > Game: a Galaxian setting, hidden for the other games
    bool sky_only = false;                     // Options > Game: the parallax sky (Galaxian, Galaga)
    bool berzerk_only = false;                 // Options > Game: a Berzerk setting
    bool galaga_only = false;                  // Options > Game: a Galaga setting, hidden for the other games
    bool astdelux_only = false;                // Options > Game: an Asteroids Deluxe setting, hidden for the other games
    bool vector_fx_only = false;               // Options > Game: colours and flame of Asteroids Deluxe and Lunar Lander
    bool llander_only = false;                 // Options > Game: a Lunar Lander setting, hidden for the other games
    bool motion_only = false;                  // Options > Game: smooth motion, for the games that have it
    bool poses_only = false;                   // Options > Game: in-between poses (Space Invaders, Pac-Man)
    bool raster_only = false;                  // Options > Game: pixel settings, hidden for the vector games
    bool vector_only = false;                  // Options > Game: a vector game setting
    bool is_enabled() const { return !header && (!enabled || enabled()); }
};

// A group title inside a page (Keyboard, Gamepad...).
inline MenuItem group_header(std::string title) {
    MenuItem m;
    m.label = [t = std::move(title)] { return t; };
    m.header = true;
    return m;
}

struct MenuPage {
    std::string title;
    std::vector<MenuItem> items;
    int cursor = 0;
    int scroll = 0;
    std::function<std::string()> note;    // optional line under the title
    std::function<std::string()> body;    // optional paragraph above the items
    int columns = 1;                      // 2: a grid, the last line (Back) across the width
};

// Home is the main menu (no game in progress), Pause the menu opened during a game.
// About is no longer a page (the About window), kept so the numbers stay put.
enum class Page { Home, Pause, Options, Game, Picture, Crt, Artwork, Sound, Controls, Interface, Language, Advanced,
                  Rom, About, Scores, Initials, GameLanguage, Count };

struct Confirm {
    std::string question;
    std::function<void()> yes;
    int choice = 1; // 0 yes, 1 no: "no" is focused first
};

struct Layout {
    float w = 0, h = 0;
    SDL_FRect game{}, panel{};
    SDL_FRect screen{}; // without artwork: the monitor's glass around the game, a bit wider
    SDL_FRect region{}; // where the game (or its artwork) goes
    bool side = true; // panel beside the game, else drawn over it
};

// A clickable area recorded while drawing.
struct Hit {
    SDL_FRect rect;
    int item;          // menu item, or one of the codes below
    float minus_x0 = 0, minus_x1 = 0; // click there to decrease the value
    float slide_x0 = 0, slide_x1 = 0; // slider bar: press or drag there to set the value
};
constexpr int kHitConfirmYes = -10, kHitConfirmNo = -11, kHitOpenMenu = -12;
constexpr int kHitInitialsSave = -20, kHitInitialsSkip = -21, kHitInitialsLetter = -30; // -30, -31, -32: the letters
// The About window (as in Swarm Attack) and the panel logo that opens it.
constexpr int kHitAboutPhoto = -40, kHitAboutProfile = -41, kHitAboutProject = -42, kHitAboutClose = -43;
constexpr int kHitAboutLink = -44, kHitAboutWindow = -45, kHitAboutVeil = -46, kHitLogo = -47;
constexpr const char* kAuthorName = "Franck Fornasari (Kraran)";
constexpr const char* kAuthorUrl = "https://github.com/Kraran";
constexpr const char* kProjectUrl = "https://github.com/Kraran/arcade-enhanced";

// ---------------------------------------------------------------- app

struct App {
    ae::Settings settings;
    CmdLine cmd;
    fs::path base_dir, roms_dir, save_dir, artwork_dir, captures_dir;
    ae::Artwork artwork;
    std::string artwork_status; // shown in the artwork page

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Texture* upscaled = nullptr; // sharp scaling: integer upscale, then smooth to the final size
    // Galaxian's parallax sky, drawn under the game at the screen's resolution.
    ae::ParallaxStars sky;
    SDL_Texture* sky_texture = nullptr;
    int sky_w = 0, sky_h = 0;
    std::vector<uint32_t> sky_pixels;
    uint64_t sky_ticks = 0; // when the sky last followed the ship
    float galaga_ship = 0.0f; // the fighter's last place, -1..1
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
    const ae::GameEntry* game = ae::find_game("invaders");
    bool invaders() const { return board == &machine; }
    bool pacman() const { return !invaders() && std::string_view(board->info().id) == "pacman"; }
    bool galaxian() const { return !invaders() && std::string_view(board->info().id) == "galaxian"; }
    bool galaga() const { return !invaders() && std::string_view(board->info().id) == "galaga"; }
    bool astdelux() const { return !invaders() && std::string_view(board->info().id) == "astdelux"; }
    bool llander() const { return !invaders() && std::string_view(board->info().id) == "llander"; }
    bool berzerk() const { return !invaders() && std::string_view(board->info().id) == "berzerkf"; }
    const ae::GameInfo& info() const { return board->info(); }
    int pic_w() const { return info().width; }  // the picture, upright, in game pixels
    int pic_h() const { return info().height; }
    Audio audio;
    UiSound ui_sound;
    ae::Ui ui;
    ae::Crt crt;
    Pacer pacer;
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
    uint64_t start_pressed_at = 0;
    bool start_long_fired = false;
    bool start_press_pauses = false;   // a short press of Start pauses (a game was running)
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
        const uint64_t now_ns = SDL_GetTicksNS();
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
    bool vector_texture = false;
    int vec_tex_w = 0, vec_tex_h = 0;   // the texture's size
    int vec_target_w = 0, vec_target_h = 0; // the picture's size when last drawn
    bool texture_linear = false;    // smoothed picture: filtered when resized
    ae::MotionSmoother motion;      // smooth motion of the invaders, shots and saucer
    ae::PacManMotion pac_motion;    // smooth motion of Pac-Man's sprites
    ae::GalaxianMotion gal_motion;  // and of Galaxian's swarm, ship, aliens and shots
    ae::GalagaMotion galaga_motion; // and of Galaga's sprites and stars
    ae::BerzerkFx bz_fx;            // Berzerk's light effects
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
    double seconds() const { return double(SDL_GetTicksNS() - t0) / 1e9; }

    // ------------------------------------------------------------ paths

    void setup_paths() {
        const char* base = SDL_GetBasePath();
        base_dir = base ? path_of(base) : fs::current_path();
        roms_dir = base_dir / "roms";
        save_dir = base_dir / "save";
        artwork_dir = base_dir / "artwork";
        captures_dir = base_dir / "captures"; // made on the first F12
        std::error_code ec;
        fs::create_directories(roms_dir, ec);
        fs::create_directories(artwork_dir, ec);
        fs::create_directories(save_dir, ec);
        if (ec || !fs::is_directory(save_dir)) {
            if (char* pref = SDL_GetPrefPath("ArcadeEnhanced", "ArcadeEnhanced")) {
                save_dir = path_of(pref);
                SDL_free(pref);
            }
        }
        SDL_Log("roms: %s", path_str(roms_dir).c_str());
        SDL_Log("save: %s", path_str(save_dir).c_str());
    }
    fs::path settings_path() const { return save_dir / "settings.ini"; }
    // Each game keeps its scores and states in its own folder, save/<game>.
    fs::path game_dir() const { return save_dir / info().id; }
    fs::path hiscore_path() const { return game_dir() / "hiscore.txt"; } // before the table: read once
    fs::path scores_path() const { return game_dir() / "scores.txt"; }
    fs::path nvram_path() const { return game_dir() / "nvram.bin"; } // games that keep their own table (EAROM)
    fs::path autosave_path() const { return game_dir() / "autosave.state"; }
    // Save state slots 1 to 9 (slot 1 keeps the name of the single slot of
    // the first versions).
    fs::path slot_path() const {
        return game_dir() / ("slot" + std::to_string(std::clamp(settings.state_slot, 1, 9)) + ".state");
    }
    // Versions before the game choice kept Space Invaders' files right in
    // "save": they move to save/invaders once (a file already there wins).
    void migrate_save_files() {
        std::error_code ec;
        const fs::path dst = save_dir / "invaders";
        fs::create_directories(dst, ec);
        std::vector<std::string> names = {"scores.txt", "hiscore.txt", "autosave.state"};
        for (int i = 1; i <= 9; ++i) names.push_back("slot" + std::to_string(i) + ".state");
        for (const std::string& n : names) {
            const fs::path from = save_dir / n, to = dst / n;
            if (!fs::exists(from, ec) || fs::exists(to, ec)) continue;
            fs::rename(from, to, ec);
            if (ec) { // another drive, a locked file: copy instead
                ec.clear();
                fs::copy_file(from, to, ec);
            }
            SDL_Log("save: %s moved to %s", n.c_str(), path_str(dst).c_str());
        }
    }
    bool slot_used() const { std::error_code ec; return fs::exists(slot_path(), ec); }
    std::string slot_suffix() const {
        return std::string(T(" (emplacement ", " (slot ")) + std::to_string(settings.state_slot) + ")";
    }
    bool save_state_now() {
        const bool ok = rom_loaded && save_state_to(slot_path());
        notify(ok ? T("État sauvé", "State saved") + slot_suffix() : std::string(T("Échec de la sauvegarde", "Save failed")));
        beep(ok ? UiSound::Select : UiSound::Error);
        return ok;
    }
    bool load_state_now() {
        const bool ok = rom_loaded && load_state_from(slot_path(), game_in_progress());
        notify(ok ? T("État chargé", "State loaded") + slot_suffix()
                  : T("Pas d'état sauvé", "No saved state") + slot_suffix());
        beep(ok ? UiSound::Select : UiSound::Error);
        return ok;
    }
    void change_slot(int dir) {
        settings.state_slot = (settings.state_slot - 1 + dir + 9) % 9 + 1;
        notify(std::string(T("Emplacement ", "Slot ")) + std::to_string(settings.state_slot) +
               (slot_used() ? "" : T(" (vide)", " (empty)")));
        beep(UiSound::Move);
    }

    void save_settings() {
        if (settings.save(settings_path())) {
            settings_save_failed = false;
            return;
        }
        SDL_Log("settings: cannot write %s", path_str(settings_path()).c_str());
        // Once per failure, not at every menu page closed.
        if (!settings_save_failed) notify(T("Impossible d'enregistrer les réglages", "Cannot save the settings"));
        settings_save_failed = true;
    }
    bool settings_save_failed = false;

    // ------------------------------------------------------------ messages

    void notify(const std::string& text) {
        osd = text;
        if (!test_lines.empty()) SDL_Log("NOTIFY %s", text.c_str());
        osd_until = SDL_GetTicksNS() + 2'500'000'000ull;
    }
    void beep(UiSound::Kind k) {
        if (settings.ui_sounds && !settings.muted) ui_sound.play(k, float(settings.volume) / 100.0f);
    }

    // ------------------------------------------------------------ ROM

    // ------------------------------------------------------------ artwork

    // MAME artwork is supplied by the player, like the ROM: "<game>.zip" (or
    // a "<game>" folder, invaders.zip for Space Invaders) in the artwork
    // folder next to the program, or in an artwork folder up to three levels above it.
    std::string find_artwork() const {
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

    static std::vector<std::string> split_list(const std::string& s) {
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
    static std::string join_list(const std::vector<std::string>& v) {
        std::string s;
        for (const auto& x : v) s += (s.empty() ? "" : "|") + x;
        return s;
    }

    void select_artwork_view(const std::string& name) {
        const ae::layout::View* v = artwork.view(name);
        if (!v) return;
        settings.artwork_view = name;
        settings.artwork_hidden = join_list(v->hidden_by_default);
        rebuild_pending = true;
        if (rom_loaded) upload_frame();
    }

    // The view chosen when none is saved: a widened one (its name says
    // "wide" or "21:9", like the 21:9 bezels made for wide screens) fills
    // the screens of today; otherwise the first one, as MAME does.
    std::string default_artwork_view() const {
        const std::vector<std::string> names = artwork.view_names();
        for (const auto& n : names) {
            std::string low = n;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (low.find("wide") != std::string::npos || low.find("21:9") != std::string::npos) return n;
        }
        // Berzerk: hausjam's widescreen view (16:9) rather than the 4:3
        // cabinet bezel MAME lists first.
        if (berzerk())
            for (const auto& n : names)
                if (n == "Hausjam_Artwork") return n;
        // Galaga: MAME's artwork has no wide view; Franck's choice is the
        // Xbox Live Arcade one (16:9), zoomed on the game.
        if (galaga())
            for (const auto& n : names)
                if (n == "XBLA_Artwork") return n;
        return names.front();
    }

    bool load_artwork(const std::string& path) {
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
        if (!artwork.view(settings.artwork_view)) select_artwork_view(default_artwork_view());
        artwork_status = path_str(path_of(path).filename()) + " : " + std::to_string(artwork.view_names().size()) +
                         T(" vues", " views");
        SDL_Log("artwork: %s", path.c_str());
        rebuild_pending = true;
        if (rom_loaded) upload_frame();
        return true;
    }

    // True while the game is drawn into an artwork screen: like MAME, the
    // screen is added to what the layout drew before it.
    bool artwork_screen = false;
    // The game added over what is under it: the artwork's screen, or
    // Galaxian's parallax sky (black adds nothing).
    bool game_added() const { return artwork_screen || parallax_sky(); }
    bool parallax_sky() const { return (galaxian() || galaga()) && settings.gal_stars && game_started; }

    bool artwork_active() const {
        return settings.artwork && artwork.loaded() && artwork.view(settings.artwork_view) != nullptr;
    }

    // The artwork's colour overlay already tints the screen: the colour bands
    // would tint it twice, so the picture stays white under it.
    int effective_palette() const {
        if (settings.palette != 0 || !artwork_active()) return settings.palette;
        const std::vector<std::string> hidden = split_list(settings.artwork_hidden);
        for (const auto& it : artwork.view(settings.artwork_view)->items)
            if (it.blend == ae::layout::Blend::Multiply &&
                std::find(hidden.begin(), hidden.end(), it.collection) == hidden.end())
                return kPaletteUnderOverlay;
        return 0;
    }

    // Port 2 as the cabinet's DIP switches set it (drives artwork element states).
    uint32_t dip_port() const {
        if (!invaders()) return 0;
        return uint32_t((std::clamp(settings.lives, 3, 6) - 3) & 0x03) | (settings.bonus_at_1000 ? 0x08u : 0u);
    }

    static std::string pretty(std::string s) {
        std::replace(s.begin(), s.end(), '_', ' ');
        return s;
    }

    // A dropped artwork is copied into the artwork folder for next time.
    void install_artwork(const std::string& path) {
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

    // Looks for a game's ROM set in the roms folder (its MAME names, then any
    // other zip for the first game), then next to the executable and in the
    // current folder. Space Invaders' loose chips may also lie in roms itself.
    std::string find_rom(const ae::GameEntry& g) const {
        std::error_code ec;
        const bool first = &g == &ae::game_catalogue().front();
        std::string p = ae::find_game_rom(g, {roms_dir}, first);
        if (p.empty() && first) {
            ae::Machine probe;
            if (probe.load_roms(path_str(roms_dir)).ok) p = path_str(roms_dir);
        }
        if (p.empty()) p = ae::find_game_rom(g, {base_dir, fs::current_path(ec)}, false);
        return p;
    }
    std::string find_rom() const { return find_rom(*game); }

    // Makes the board of a game (nothing to do when it is already the one).
    void select_board(const ae::GameEntry& g) {
        if (&g == game && rom_loaded) return;
        autosave();
        game = &g;
        if (g.info == &ae::Machine::kInfo) {
            board = &machine;
            other_board.reset();
        } else {
            other_board = g.make();
            board = other_board.get();
        }
        rom_loaded = rom_verified = false;
        game_started = false;
        rewind_used = false; // another game: its saved states carry their own flag
        rules_changed = false;
        launcher.cancel();
        settings.select_game(g.info->id);
        settings.apply_profile(); // the profile of this game
        board->set_text_language(settings.game_language);
        settings.last_game = g.info->id;
        scoreboard.set_max_score(g.info->max_score);
        load_scores();
        upscaled_w = upscaled_h = 0; // the picture size may change
        if (upscaled) {
            SDL_DestroyTexture(upscaled);
            upscaled = nullptr;
        }
        if (texture) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
        vector_texture = false;
        vec_target_w = vec_target_h = 0;
        pixels.clear();
        colour_map_palette = -1;
        if (renderer) {
            load_artwork(find_artwork());
            configure_pacing();
        }
        rebuild_pending = true;
    }

    bool load_rom(const std::string& path, bool start) {
        ae::RomLoadResult r = board->load_roms(path);
        for (const auto& m : r.messages) SDL_Log("rom: %s", m.c_str());
        if (!r.ok) {
            notify(r.messages.empty() ? std::string(T("ROM invalide", "Invalid ROM"))
                                      : std::string(T("ROM invalide : ", "Invalid ROM: ")) + r.messages.back());
            beep(UiSound::Error);
            return false;
        }
        motion.reset();
        pac_motion.reset();
        gal_motion.reset();
        galaga_motion.reset();
        bz_fx.reset();
        rewind.clear();
        audio.synth.reset();
        rom_loaded = true;
        load_nvram();
        rebuild_pending = true; // the home menu drops "Load a ROM"
        rom_verified = r.verified;
        rom_source = path;
        copy_into_roms(path);
        if (start) start_game();
        if (!r.verified) notify(T("ROM chargée, version non vérifiée", "ROM loaded, unknown version"));
        return true;
    }

    // A ROM picked elsewhere is copied into the roms folder so that the
    // game starts by itself next time. It keeps its name when it is one of
    // the game's set names (puckman.zip), see ae::rom_copy_name.
    void copy_into_roms(const std::string& path) {
        std::error_code ec;
        fs::path src = path_of(path);
        if (!fs::is_regular_file(src, ec)) return;
        if (fs::equivalent(src.parent_path(), roms_dir, ec)) return;
        // The roms folder already holds a set of this game: it starts with it.
        if (!ae::find_game_rom(*game, {roms_dir}, false).empty()) {
            SDL_Log("rom: a set of %s is already in %s, %s not copied", info().id, path_str(roms_dir).c_str(), path.c_str());
            return;
        }
        const fs::path dst = roms_dir / ae::rom_copy_name(*game, src);
        if (fs::exists(dst, ec)) {
            // A file of that name that does not load as this game: kept as it is.
            SDL_Log("rom: %s already exists, not replaced", path_str(dst).c_str());
            notify(std::string(T("Déjà dans le dossier roms, non remplacé : ", "Already in the roms folder, not replaced: ")) +
                   path_str(dst.filename()));
            return;
        }
        if (fs::copy_file(src, dst, fs::copy_options::none, ec)) {
            notify(T("ROM copiée dans le dossier roms", "ROM copied into the roms folder"));
            rom_source = path_str(dst);
        } else {
            SDL_Log("rom: cannot copy %s to %s: %s", path.c_str(), path_str(dst).c_str(), ec.message().c_str());
        }
    }

    // ------------------------------------------------------------ game

    // The power-on tests some boards show (Pac-Man's memory test and grid,
    // about 5 s) run unseen and unheard, at full speed.
    void skip_boot() {
        board->inputs = {};
        for (int f = 0; f < 60 * 30 && board->booting(); ++f) board->run_frame();
    }

    void start_game() {
        apply_settings_to_machine();
        apply_cabinet_rules(); // the game reads its DIP switches while it boots
        board->reset();
        skip_boot();
        motion.reset();
        pac_motion.reset();
        gal_motion.reset();
        galaga_motion.reset();
        bz_fx.reset();
        rewind.clear();
        rewind_used = false;
        audio.synth.reset();
        last_port3 = 0;
        pac_watch.reset();
        gal_watch.reset();
        galaga_watch.reset();
        ast_watch.reset();
        lander_watch.reset();
        game_started = true;
        paused = false;
        launcher.cancel();
        game_over.reset(*board);
        fresh_ranks.clear();
        close_menu();
    }

    // There are no credits: picking 1 or 2 players starts the game at once.
    // The machine is reset unless it is already in its attract mode, then
    // the launcher inserts the coins and presses start for the player.
    int last_mission = -1;
    void launch(int players, int mission = -1) {
        if (info().one_player) players = 1;
        if (mission >= 0) last_mission = mission;
        last_players = players;
        nvram_untrusted = false;
        // Rules changed in the menu since the board was reset: reset it, so
        // that they apply to this game and its scores are judged by them.
        if (!game_started || game_running() || rules_key() != applied_rules) start_game();
        rewind_used = false;
        launcher.request(players, mission);
        paused = false;
        close_menu();
    }
    void launch_from_menu(int players, int mission = -1) {
        beep(UiSound::Select);
        if (game_running())
            ask(T("Abandonner la partie en cours ?", "Abandon the current game?"),
                [this, players, mission] { launch(players, mission); });
        else
            launch(players, mission);
    }

    void apply_settings_to_machine() {
        machine.dips.coin_info = false; // no "1 player 1 coin" table: coins are not the player's business
        audio.synth.volume = float(settings.volume) / 100.0f;
        audio.synth.muted = settings.muted;
        audio.synth.stereo = float(settings.stereo) / 100.0f;
        board->set_stereo(float(settings.stereo) / 100.0f); // boards that place their own sounds (Pac-Man)
        if (berzerk()) static_cast<ae::Berzerk&>(*board).clear_voice = settings.bz_voice;
    }

    // The cabinet rules (DIP switches) are set on the board only when it is
    // reset, never during play: Space Invaders reads its switches at each new
    // game and Pac-Man only while it boots, so rules changed live would apply
    // (Space Invaders) or not (Pac-Man) without rules_changed knowing it.
    // applied_rules is what the board holds; launch() resets the board when
    // the menu's rules are no longer those, so they apply to the next game.
    std::string rules_key() const {
        return std::to_string(settings.lives) + "/" + std::to_string(int(settings.bonus_at_1000)) + "/" +
               std::to_string(settings.pac_lives) + "/" + std::to_string(settings.pac_bonus) + "/" +
               std::to_string(int(settings.pac_hard)) + "/" + std::to_string(int(settings.pac_alt_names)) + "/" +
               std::to_string(settings.gal_lives) + "/" + std::to_string(settings.gal_bonus) + "/" +
               std::to_string(settings.ll_fuel_bonus);
    }
    std::string applied_rules;
    // The games' own texts (core/game_text.h): set at once, the picture follows.
    void apply_text_language() {
        board->set_text_language(settings.game_language);
        if (!rom_loaded || board->vectors()) return;
        if (invaders()) take_mono();
        upload_frame();
    }
    void apply_cabinet_rules() {
        machine.dips.lives = settings.lives;
        machine.dips.bonus_at_1000 = settings.bonus_at_1000;
        ae::PacManDips d;
        d.lives = settings.pac_lives;
        d.bonus = settings.pac_bonus;
        d.hard = settings.pac_hard;
        d.alt_names = settings.pac_alt_names;
        board->set_pacman_dips(d);
        ae::GalaxianDips gd;
        gd.lives = settings.gal_lives;
        gd.bonus = settings.gal_bonus;
        board->set_galaxian_dips(gd);
        if (llander()) static_cast<ae::LunarLander&>(*board).fuel_bonus = settings.ll_fuel_bonus;
        applied_rules = rules_key();
        rules_changed = rules_differ_from_factory();
    }

    // Whether the cabinet rules chosen for this game differ from the factory
    // ones (Space Invaders: 3 lives, extra life at 1500; Pac-Man: 3 lives,
    // extra life at 10000, normal difficulty, normal ghost names).
    bool rules_differ_from_factory() const {
        if (invaders()) return settings.lives != 3 || settings.bonus_at_1000;
        if (std::string_view(info().id) == "pacman")
            return settings.pac_lives != 3 || settings.pac_bonus != 10000 || settings.pac_hard || settings.pac_alt_names;
        if (std::string_view(info().id) == "galaxian") return settings.gal_lives != 3 || settings.gal_bonus != 7000;
        // Lunar Lander: the cabinet adds fuel only for coins. The bonus of 2
        // per point is this application's rule, the records' reference;
        // less is harder, 3 makes the records too easy.
        if (llander()) return settings.ll_fuel_bonus > 2;
        return false;
    }

    // The table of best scores. The single record of earlier versions
    // becomes its first line, with "---" for initials.
    void load_scores() {
        scoreboard.clear();
        if (keeps_own_scores()) return; // read from the board once its ROM is loaded
        if (scoreboard.load(scores_path())) return;
        {
            // The game's own table that earlier versions kept (Galaga's RAM
            // table, Asteroids Deluxe's EAROM): carried over once.
            std::ifstream n(nvram_path(), std::ios::binary);
            const std::vector<uint8_t> data((std::istreambuf_iterator<char>(n)), std::istreambuf_iterator<char>());
            const std::vector<ae::ScoreEntry> old = data.empty() ? std::vector<ae::ScoreEntry>{} : board->import_nvram(data);
            for (const ae::ScoreEntry& e : old)
                scoreboard.insert(ae::Scoreboard::valid_initials(e.initials) ? e.initials : "---", e.score);
            if (!old.empty()) {
                save_scores();
                return;
            }
        }
        std::ifstream f(hiscore_path());
        int v = 0;
        if (f >> v && v > 0) {
            scoreboard.insert("---", std::clamp(v, 0, 9999));
            save_scores();
        }
    }
    void save_scores() {
        std::error_code ec;
        fs::create_directories(game_dir(), ec);
        if (!scoreboard.save(scores_path()))
            notify(T("Impossible d'enregistrer les scores", "Cannot save the scores"));
    }
    int best_score() const { return scoreboard.best(); }

    // Games that keep their own table of best scores, initials included, in
    // a memory kept at power off: the game asks for the initials itself,
    // that memory is saved in nvram.bin, and the table shown is the game's.
    // (None now: Asteroids Deluxe and Galaga did, until the application's
    // top 10 and initials page took over.)
    bool keeps_own_scores() const { return !board->nvram().empty(); }
    std::vector<uint8_t> nvram_saved;
    bool nvram_untrusted = false; // the last game was rewound: what it writes there is undone
    void load_nvram() {
        if (!keeps_own_scores()) return;
        std::ifstream f(nvram_path(), std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (!data.empty() && !board->set_nvram(data)) SDL_Log("nvram: %s ignored (wrong size)", path_str(nvram_path()).c_str());
        nvram_saved = board->nvram();
        nvram_untrusted = false;
        scores_from_board();
    }
    void scores_from_board() {
        scoreboard.clear();
        for (const ae::ScoreEntry& e : board->score_table()) scoreboard.insert(e.initials, e.score);
    }
    // Called now and then: the game wrote into its memory (a new best score).
    void check_nvram() {
        if (!keeps_own_scores() || !rom_loaded) return;
        std::vector<uint8_t> now = board->nvram();
        if (now == nvram_saved) return;
        if (nvram_untrusted) {
            board->set_nvram(nvram_saved);
            return;
        }
        std::error_code ec;
        fs::create_directories(game_dir(), ec);
        if (!ae::write_file_atomic(nvram_path(), now.data(), now.size()))
            notify(T("Impossible d'enregistrer les scores", "Cannot save the scores"));
        nvram_saved = std::move(now);
        const int before = best_score();
        scores_from_board();
        if (best_score() > before && before > 0) notify(T("Meilleur score !", "High score!"));
    }

    // At the end of a game, each player whose score enters the table types
    // three initials, player 1 first; then the table is shown.
    // Vibration of the gamepad or joystick, scaled by the Vibration setting.
    enum class Rumble { Shot, Death, GameOver, Test, Shield, Thrust, Landing, FuelLow };
    double rumble_busy_until = 0.0, shield_rumble_next = 0.0;
    // amount: Thrust only, the lever's push (0..1).
    void rumble(Rumble kind, float amount = 1.0f) {
        float low = 1.0f, high = 1.0f;
        uint32_t ms = 500;
        switch (kind) {
        case Rumble::Thrust: low = 0.04f + 0.18f * amount; high = 0.0f; ms = 160; break; // a hum, by the push
        case Rumble::Landing: low = 0.45f; high = 0.1f; ms = 220; break; // the legs touch down
        case Rumble::FuelLow: low = 0.0f; high = 0.4f; ms = 90; break;    // a short tick with each low fuel beep
        case Rumble::Shield: low = 0.16f; high = 0.0f; ms = 160; break;   // soft hum, renewed while the shield is up
        case Rumble::Shot: low = 0.15f; high = 0.45f; ms = 80; break;     // light and short
        case Rumble::Death: ms = 800; break;                              // very strong
        case Rumble::GameOver: ms = 1600; break;                          // last cannon: very strong, longer
        case Rumble::Test: ms = 250; break;                               // the strength chosen
        }
        // Square root: the middle of the slider already shakes firmly (50 % gives 71 %).
        const float k = std::sqrt(float(std::clamp(settings.rumble, 0, 100)) / 100.0f);
        auto level = [k](float v) { return uint16_t(std::lround(std::clamp(v * k, 0.0f, 1.0f) * 65535.0f)); };
        const uint16_t lo = level(low), hi = level(high);
        if (kind != Rumble::Shield && kind != Rumble::Thrust) rumble_busy_until = seconds() + ms / 1000.0;
        if (!test_lines.empty()) SDL_Log("RUMBLE kind=%d low=%u high=%u ms=%u", int(kind), lo, hi, ms);
        if (lo == 0 && hi == 0) return;
        if (pad) SDL_RumbleGamepad(pad, lo, hi, ms);
        if (joy) SDL_RumbleJoystick(joy, lo, hi, ms);
    }

    // Light bar (DualShock 4, DualSense): the theme accent, red while the
    // cannon explodes. Only sent when the colour changes.
    double light_flash_until = 0.0;
    uint32_t light_sent = 0xFFFFFFFF;
    SDL_Gamepad* light_pad = nullptr;
    bool has_light() const {
        return pad && SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false);
    }
    void flash_light(double secs) { light_flash_until = seconds() + secs; }
    // Lunar Lander's low fuel alert is on (the game's own alarm: under 100 units, flying).
    bool lander_fuel_alarm() const {
        return llander() && settings.ll_fuel_alert && game_started && static_cast<const ae::LunarLander&>(*board).fuel_low();
    }
    void update_light() {
        if (!has_light()) return;
        uint8_t r, g, b;
        const double now = seconds();
        if (!settings.pad_light) {
            r = 0; g = 0; b = 64; // SDL's own colour for player 1
        } else if (now < light_flash_until) {
            // Pulses four times a second, fading with the explosion.
            const double left = light_flash_until - now;
            const float pulse = 0.55f + 0.45f * float(std::cos(left * 25.0));
            r = uint8_t(std::lround(std::round(pulse * 4.0f) / 4.0f * 255.0f)); g = 0; b = 0; // 5 levels: few reports
        } else if (lander_fuel_alarm()) {
            // Lunar Lander's low fuel: amber, blinking twice a second.
            const bool on = std::fmod(now, 0.5) < 0.25;
            r = on ? 255 : 64; g = on ? 110 : 24; b = 0;
        } else {
            const ae::Color c = ui.th().accent;
            r = c.r; g = c.g; b = c.b;
        }
        const uint32_t rgb = (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
        if (rgb == light_sent && pad == light_pad) return;
        light_sent = rgb;
        light_pad = pad;
        SDL_SetGamepadLED(pad, r, g, b);
    }
    bool can_rumble() const {
        auto caps = [](SDL_PropertiesID p) {
            return SDL_GetBooleanProperty(p, SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false);
        };
        return (pad && caps(SDL_GetGamepadProperties(pad))) || (joy && caps(SDL_GetJoystickProperties(joy)));
    }

    // The cannon just hit was the last one of the game: no reserve left for
    // this player nor for the other one (a reserve counts the cannons still
    // to come out, so a player whose count is 0 has finished).
    bool last_cannon() const {
        const int me = machine.current_player();
        return machine.reserve(me) == 0 && (machine.players() == 1 || machine.reserve(1 - me) == 0);
    }

    void on_game_over() {
        if (!test_lines.empty()) SDL_Log("GAMEOVER f=%llu", (unsigned long long)board->frame_count());
        rewind.clear(); // the scores are taken: no going back into this game
        pending_entries.clear();
        if (keeps_own_scores()) {
            // The game asks for the initials itself; a rewound game's entry is undone.
            nvram_untrusted = rewind_used || rules_changed;
            if (rewind_used) notify(T("Retour arrière utilisé : score non retenu", "Rewind used: score not recorded"));
            fresh_ranks.clear();
            return;
        }
        if (rewind_used || rules_changed) {
            // A rewound game, or one played with cabinet rules other than the
            // factory ones, does not enter the best scores (fast forward gives no edge: it counts).
            if (!test_lines.empty())
                SDL_Log("GAMEOVER %s: scores not recorded", rewind_used ? "rewound" : "rules changed");
            if (rewind_used)
                notify(T("Retour arrière utilisé : score non retenu", "Rewind used: score not recorded"));
            else
                notify(T("Règles modifiées : score non retenu", "Rules changed: score not recorded"));
            if (board->high_score() > best_score()) board->set_high_score(best_score());
            fresh_ranks.clear();
            return;
        }
        for (int p = 0; p < game_over.players(); ++p)
            pending_entries.push_back({p, game_over.players(), game_over.score(p)});
        fresh_ranks.clear();
        next_entry();
    }
    // Opens the initials page for the next player who qualifies, if any.
    bool next_entry() {
        while (!pending_entries.empty()) {
            PendingEntry e = pending_entries.front();
            pending_entries.erase(pending_entries.begin());
            if (!scoreboard.qualifies(e.score)) continue;
            entry = e;
            initials.emplace(settings.last_initials);
            initials_opened_at = SDL_GetTicksNS();
            pad_dir_prev = controller_direction();
            pad_dir_latched = pad_dir_prev != 0; // a direction already held waits for its release
            if (!in_menu) {
                in_menu = true;
                audio.pause(true);
            }
            confirm.reset();
            capture_key_for.reset();
            capture_button_for.reset();
            capture_joy_for.reset();
            stack = {Page::Initials};
            beep(UiSound::Select);
            return true;
        }
        return false;
    }
    bool initials_active() const {
        return in_menu && initials && !confirm && !stack.empty() && stack.back() == Page::Initials;
    }
    // The first moments of the page ignore the buttons: a shot fired as the
    // game ended must not pick a letter.
    bool initials_ready() const { return SDL_GetTicksNS() - initials_opened_at > 400'000'000ull; }

    void submit_initials() {
        if (!initials) return;
        const std::string text = initials->text();
        const int rank = scoreboard.insert(text, entry.score);
        if (rank >= 0) {
            for (int& r : fresh_ranks)
                if (r >= rank) ++r;
            std::erase_if(fresh_ranks, [](int r) { return r >= ae::Scoreboard::kSize; });
            fresh_ranks.push_back(rank);
            save_scores();
        }
        settings.last_initials = text;
        save_settings();
        initials.reset();
        beep(UiSound::Select);
        if (next_entry()) return;
        show_scores_after_game();
    }
    void skip_initials() {
        initials.reset();
        beep(UiSound::Back);
        if (next_entry()) return;
        if (!fresh_ranks.empty()) show_scores_after_game();
        else close_menu();
    }
    void show_scores_after_game() {
        stack = {Page::Scores}; // "Back" returns to the game
        pages[size_t(Page::Scores)].cursor = int(pages[size_t(Page::Scores)].items.size()) - 1;
    }

    std::string initials_note() const {
        if (!initials) return {};
        const int rank = scoreboard.rank_for(entry.score);
        std::string s;
        if (entry.players == 2) s += entry.player == 0 ? T("Joueur 1 · ", "Player 1 · ") : T("Joueur 2 · ", "Player 2 · ");
        s += std::to_string(entry.score) + T(" points · ", " points · ");
        s += ae::place_text(settings.language, rank);
        return s;
    }

    // Direction in the menus: 1 up, 2 down, 3 left, 4 right. Vertical wins on
    // a diagonal. Gamepad: d-pad or left stick.
    static int direction_of(bool up, bool down, bool left, bool right) {
        if (up != down) return up ? 1 : 2;
        if (left != right) return left ? 3 : 4;
        return 0;
    }
    int pad_direction() const {
        if (!pad) return 0;
        const int16_t ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        const int16_t ay = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        return direction_of(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP) || ay < -20000,
                            SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || ay > 20000,
                            SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || ax < -20000,
                            SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || ax > 20000);
    }
    // Joystick: its first hat or its first two axes (digital arcade sticks
    // give one or the other). Half travel counts, for worn analogue sticks.
    struct JoyDirs {
        bool up = false, down = false, left = false, right = false;
    };
    JoyDirs joy_dirs() const {
        JoyDirs d;
        if (!joy) return d;
        if (SDL_GetNumJoystickHats(joy) > 0) {
            const uint8_t hat = SDL_GetJoystickHat(joy, 0);
            d.up = (hat & SDL_HAT_UP) != 0;
            d.down = (hat & SDL_HAT_DOWN) != 0;
            d.left = (hat & SDL_HAT_LEFT) != 0;
            d.right = (hat & SDL_HAT_RIGHT) != 0;
        }
        constexpr int16_t kHalf = 16000;
        if (SDL_GetNumJoystickAxes(joy) >= 2) {
            const int16_t ax = SDL_GetJoystickAxis(joy, 0), ay = SDL_GetJoystickAxis(joy, 1);
            d.left = d.left || ax < -kHalf;
            d.right = d.right || ax > kHalf;
            d.up = d.up || ay < -kHalf;
            d.down = d.down || ay > kHalf;
        }
        return d;
    }
    int joy_direction() const {
        const JoyDirs d = joy_dirs();
        return direction_of(d.up, d.down, d.left, d.right);
    }
    int controller_direction() const {
        const int p = pad_direction();
        return p ? p : joy_direction();
    }
    bool joy_held(ae::JoyRole r) const {
        return joy && SDL_GetJoystickButton(joy, settings.joy_buttons[size_t(r)]);
    }
    bool joy_is(int button, ae::JoyRole r) const { return button == settings.joy_buttons[size_t(r)]; }
    void initials_step(int dir) {
        if (!initials) return;
        switch (dir) {
        case 1: initials->change_letter(-1); break;
        case 2: initials->change_letter(1); break;
        case 3: initials->move(-1); break;
        case 4: initials->move(1); break;
        default: return;
        }
        beep(UiSound::Move);
    }
    // Gamepad and joystick directions in the menus and on the initials page,
    // read at every frame (the d-pad sends no repeats of its own). A held
    // direction repeats after 0.35 s, then every 0.08 s. One held as a menu
    // opens (moving the cannon, say) waits for its release.
    bool directions_active() const {
        if (initials_active() || (selecting && !about)) return true;
        return in_menu && !capture_key_for && !capture_button_for && !capture_joy_for;
    }
    void direction_step(int dir) {
        if (initials_active()) {
            initials_step(dir);
            return;
        }
        if (selecting && !about) {
            selector_move(dir == 1 ? -1 : dir == 2 ? 1 : 0, dir == 3 ? -1 : dir == 4 ? 1 : 0);
            return;
        }
        switch (dir) {
        case 1: menu_move(-1); break;
        case 2: menu_move(1); break;
        case 3: menu_adjust(-1); break;
        case 4: menu_adjust(1); break;
        default: break;
        }
    }
    void poll_directions() {
        const int pd = pad_direction();
        const int dir = pd ? pd : joy_direction();
        const bool active = directions_active();
        const uint64_t now = SDL_GetTicksNS();
        if (dir != pad_dir_prev) {
            pad_dir_prev = dir;
            pad_dir_latched = !active;
            if (dir && active) {
                last_input_pad = true;
                last_input_joy = pd == 0;
                direction_step(dir);
                pad_dir_repeat_at = now + 350'000'000ull;
            }
        } else if (!active) {
            pad_dir_latched = true;
        } else if (dir && !pad_dir_latched && !confirm && !about && now >= pad_dir_repeat_at) {
            direction_step(dir);
            pad_dir_repeat_at = now + 80'000'000ull;
        }
    }
    // Confirm: next letter, saved on the last one. Back: previous letter,
    // skipped from the first one.
    void initials_next() {
        if (!initials) return;
        if (initials->next()) submit_initials();
        else beep(UiSound::Move);
    }
    void initials_previous() {
        if (!initials) return;
        if (initials->previous()) skip_initials();
        else beep(UiSound::Back);
    }
    void initials_key(const SDL_KeyboardEvent& k) {
        if (!initials_ready()) return;
        const SDL_Keycode key = k.key;
        const bool plain = !(k.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI));
        if (key >= SDLK_A && key <= SDLK_Z && plain) {
            if (k.repeat) return;
            initials->type(char('A' + (key - SDLK_A)));
            beep(UiSound::Move);
            return;
        }
        switch (key) {
        case SDLK_UP: initials_step(1); return;
        case SDLK_DOWN: initials_step(2); return;
        case SDLK_LEFT: initials_step(3); return;
        case SDLK_RIGHT: initials_step(4); return;
        case SDLK_BACKSPACE: initials->erase(); beep(UiSound::Back); return;
        case SDLK_RETURN: case SDLK_KP_ENTER: if (!k.repeat) submit_initials(); return;
        case SDLK_ESCAPE: if (!k.repeat) skip_initials(); return;
        default: break;
        }
        // The game's own keys work too, for an arcade stick wired as a keyboard.
        if (k.repeat) return;
        if (k.scancode == settings.keys[size_t(ae::Action::Fire)]) initials_next();
        else if (k.scancode == settings.keys[size_t(ae::Action::Left)]) initials_step(3);
        else if (k.scancode == settings.keys[size_t(ae::Action::Right)]) initials_step(4);
    }
    void initials_button(SDL_GamepadButton b) {
        if (!initials_ready()) return;
        switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            return; // poll_initials_pad(), with repeat
        case SDL_GAMEPAD_BUTTON_START: submit_initials(); return;
        default: break;
        }
        if (b == confirm_button()) { initials_next(); return; }
        if (b == cancel_button()) { initials_previous(); return; }
        if (b == settings.buttons[size_t(ae::Action::Fire)]) initials_next();
    }
    void initials_joy_button(int b) {
        if (!initials_ready()) return;
        if (joy_is(b, ae::JoyRole::Fire)) initials_next();
        else if (joy_is(b, ae::JoyRole::Back)) initials_previous();
        else if (joy_is(b, ae::JoyRole::Menu)) submit_initials();
    }

    // Files hold the board state wrapped with the application's own flags
    // (rewind used), see core/state_file.h.
    bool save_state_to(const fs::path& p) {
        if (!game_started) return false;
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
        return write_file(p, ae::wrap_saved_game(board->save_state(), rewind_used, rules_changed));
    }
    // Autosave of the game in progress (kept for "Resume last game").
    void autosave() {
        check_nvram(); // a best score just entered
        if (!game_in_progress()) return;
        if (!save_state_to(autosave_path())) {
            SDL_Log("save: cannot write %s", path_str(autosave_path()).c_str());
            notify(T("Impossible d'enregistrer la partie à reprendre", "Cannot save the game to resume"));
        }
    }
    // in_play: the load is asked from the pause menu, during a game. Then a
    // game that already went back in time stays out of the best scores, even
    // if the loaded state was saved before the rewind (otherwise loading an
    // older state would wash the rewind away). Outside a game (home menu,
    // "Resume last game", command line), the loaded state brings its own flag.
    bool load_state_from(const fs::path& p, bool in_play = false) {
        if (!rom_loaded) return false;
        auto file = read_file(p);
        ae::SavedGame saved;
        if (!file || !ae::unwrap_saved_game(*file, saved)) return false;
        if (!board->load_state(saved.board)) return false;
        rewind_used = saved.rewind_used || (in_play && rewind_used);
        rules_changed = saved.rules_changed || (in_play && rules_changed);
        motion.reset();
        pac_motion.reset();
        gal_motion.reset();
        galaga_motion.reset();
        bz_fx.reset();
        rewind.clear();
        audio.synth.reset();
        last_port3 = machine.sound_port3();
        pac_watch.reset();
        gal_watch.reset();
        galaga_watch.reset();
        ast_watch.reset();
        lander_watch.reset();
        game_started = true;
        if (board->high_score() < best_score()) board->set_high_score(best_score());
        game_over.reset(*board);
        return true;
    }

    // Values the side panel shows, read from the game's work RAM.
    bool game_running() const { return game_started && board->game_running(); }
    bool second_player_turn() const { return board->current_player() == 1; }
    int current_score() const { return board->score(board->current_player()); }
    int current_lives() const { return board->lives(); }
    int player_count() const { return board->players(); }
    // A score as the game shows it: Space Invaders' four digits, or the plain number.
    std::string score_text(int v) const {
        char buf[16];
        if (info().max_score <= 9999) SDL_snprintf(buf, sizeof buf, "%04d", v);
        else SDL_snprintf(buf, sizeof buf, "%02d", v);
        return buf;
    }

    // ------------------------------------------------------------ pacing

    void configure_pacing() {
        float hz = 0.0f;
        if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)))
            hz = mode->refresh_rate;
        pacer.configure(hz, vsync, settings.exact_sync, info().refresh_hz);
        SDL_Log("display %.2f Hz, vsync %s, %s", hz, vsync ? "on" : "off",
                pacer.locked ? "locked to display" : "timer at the board's rate");
    }

    // ------------------------------------------------------------ input

    bool key_down(ae::Action a, const bool* k) const { return k[settings.keys[size_t(a)]]; }
    bool pad_pressed(SDL_GamepadButton b) const {
        if (!pad) return false;
        if (b == ae::kPadLeftTrigger) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000;
        if (b == ae::kPadRightTrigger) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
        return SDL_GetGamepadButton(pad, b);
    }
    bool button_down(ae::Action a) const { return pad_pressed(settings.buttons[size_t(a)]); }

    // Select and back on a gamepad: bottom and right buttons, swapped on a
    // Nintendo pad when the user keeps the Switch habit (A selects, on the right).
    bool nintendo_swap() const { return ui.pad_family == ae::PadFamily::Nintendo && settings.nintendo_confirm_a; }
    SDL_GamepadButton confirm_button() const { return nintendo_swap() ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH; }
    SDL_GamepadButton cancel_button() const { return nintendo_swap() ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST; }

    void read_inputs() {
        const bool* k = SDL_GetKeyboardState(nullptr);
        // While the hotkey is held, the pad drives rewind and fast forward, not the cannon.
        const bool hotkey = hotkey_held();
        auto held = [&](ae::Action a) { return key_down(a, k) || (!hotkey && button_down(a)); };
        ae::Inputs in;
        // The start keys pick the number of players, from the attract mode;
        // coins and the real start buttons are handled by the launcher.
        const bool s1 = held(ae::Action::Start1) || joy_held(ae::JoyRole::Start1);
        const bool s2 = held(ae::Action::Start2) || joy_held(ae::JoyRole::Start2);
        if (!in_menu && game_started && !game_running() && !launcher.busy()) {
            // Lunar Lander: its start button replays the last mission; the
            // missions are picked in the menu.
            if (s1 && !start1_was_held) launch(1, last_mission);
            else if (s2 && !start2_was_held && !info().mission_select) launch(2);
        }
        // A start button still held when the hotkey is let go (hotkey + Y
        // loads a state) does not start a game.
        start1_was_held = s1 || (hotkey && button_down(ae::Action::Start1));
        start2_was_held = s2 || (hotkey && button_down(ae::Action::Start2));
        if (launcher.drive(*board, in) == ae::Launcher::Result::Failed)
            notify(T("La partie n'a pas pu démarrer", "The game could not be started"));
        const bool four_way = info().four_way;
        bool left = held(ae::Action::Left);
        bool right = held(ae::Action::Right);
        bool up = four_way && held(ae::Action::Up);
        bool down = four_way && held(ae::Action::Down);
        bool fire = info().has_button(0) && (held(ae::Action::Fire) || joy_held(ae::JoyRole::Fire));
        if (fire_blocked) {
            if (fire) fire = false;
            else fire_blocked = false;
        }
        if (pad && !hotkey) {
            const int ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            const int ay = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            // On a 4-way game the analogue stick at an angle gives its main direction only.
            if (four_way && std::abs(ay) > std::abs(ax)) {
                up = up || ay < -12000;
                down = down || ay > 12000;
            } else {
                left = left || ax < -12000;
                right = right || ax > 12000;
            }
        }
        // Asteroids Deluxe's thrust and shields: their own buttons, and on a
        // left / right cabinet up and down too (stick, pad, joystick).
        const bool b2 = info().has_button(1), b3 = info().has_button(2);
        bool thrust = b2 && (held(ae::Action::Thrust) || (!four_way && held(ae::Action::Up)));
        bool shield = b3 && (held(ae::Action::Shield) || (!four_way && held(ae::Action::Down)));
        if (pad && !hotkey && b2 && !four_way)
            thrust = thrust || SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) < -16000;
        if (joy) {
            const JoyDirs d = joy_dirs();
            left = left || d.left;
            right = right || d.right;
            up = up || (four_way && d.up);
            down = down || (four_way && d.down);
            if (!four_way) {
                thrust = thrust || (b2 && d.up);
                shield = shield || (b3 && d.down);
            }
        }
        in.pedal = lander_pedal(thrust, hotkey);
        in.p1_button2 = in.p2_button2 = thrust;
        in.p1_button3 = in.p2_button3 = shield;
        in.p1_up = in.p2_up = up;
        in.p1_down = in.p2_down = down;
        in.p1_left = in.p2_left = left;
        in.p1_right = in.p2_right = right;
        in.p1_fire = in.p2_fire = fire;
        board->inputs = in;
    }

    // Lunar Lander's thrust lever. A gamepad's right trigger, or its left
    // stick pushed up, sets it directly (the further, the stronger); the
    // thrust button or key moves it up while held and back down once let
    // go, over a third of a second each way, so short taps give a little
    // thrust. -1 for the other games (their thrust is a button).
    float lander_lever = 0.0f;
    int lander_pedal(bool thrust_held, bool hotkey) {
        if (!llander()) return -1;
        constexpr float kStep = 1.0f / (0.33f * float(ae::LunarLander::kRefreshHz));
        lander_lever = std::clamp(lander_lever + (thrust_held ? kStep : -kStep), 0.0f, 1.0f);
        float v = lander_lever;
        if (pad && !hotkey) {
            const float trigger = float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) / 32767.0f;
            const float stick = -float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f;
            auto live = [](float a) { return std::clamp((a - 0.12f) / 0.83f, 0.0f, 1.0f); };
            v = std::max({v, live(trigger), live(stick)});
        }
        return int(std::lround(v * 254.0f));
    }

    // ------------------------------------------------------------ rewind, fast forward

    // The hotkey, as in RetroBat: Select (unless a game action is bound to
    // it), and Guide as well.
    bool select_is_hotkey() const {
        for (int i = 0; i < ae::kActionCount; ++i)
            if (ae::Action(i) != ae::Action::Coin && settings.buttons[size_t(i)] == SDL_GAMEPAD_BUTTON_BACK) return false;
        return true;
    }
    bool is_hotkey_button(SDL_GamepadButton b) const {
        return b == SDL_GAMEPAD_BUTTON_GUIDE || (b == SDL_GAMEPAD_BUTTON_BACK && select_is_hotkey());
    }
    bool hotkey_held() const {
        return pad && (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_GUIDE) ||
                       (select_is_hotkey() && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK)));
    }
    // Hotkey + a button during play (RetroBat's hotkeys). Left and right,
    // rewind and fast forward, are read by update_time_mode().
    void hotkey_button(SDL_GamepadButton b) {
        switch (b) {
        case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_EAST:
            open_menu();
            beep(UiSound::Select);
            break;
        case SDL_GAMEPAD_BUTTON_WEST: save_state_now(); break;
        case SDL_GAMEPAD_BUTTON_NORTH: load_state_now(); break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: change_slot(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: change_slot(-1); break;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: if (game_started) toggle_pause(); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: capture_pending = true; break;
        default: break;
        }
    }
    bool time_control_allowed() const {
        return game_running() && !launcher.busy() && !in_menu && !selecting && !paused && !initials_active() && !confirm;
    }
    // Called once per loop: what the held keys and buttons ask for.
    void update_time_mode() {
        rewind.set_capacity(size_t(settings.rewind_seconds) * 60);
        bool back = false, fast = false;
        const bool* k = SDL_GetKeyboardState(nullptr);
        // Backspace rewinds, L (RetroBat) or Tab fast forwards, while held.
        back = k[SDL_SCANCODE_BACKSPACE] && !key_bound(SDL_SCANCODE_BACKSPACE);
        fast = (k[SDL_SCANCODE_L] && !key_bound(SDL_SCANCODE_L)) || (k[SDL_SCANCODE_TAB] && !key_bound(SDL_SCANCODE_TAB));
        if (hotkey_held()) {
            const bool l = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) ||
                           SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) < -16000;
            const bool r = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ||
                           SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) > 16000;
            if (l || r) guide_combo = true;
            back = back || l;
            fast = fast || r;
        }
        TimeMode want = TimeMode::Normal;
        if (time_control_allowed()) {
            if (back && settings.rewind_seconds > 0) want = TimeMode::Rewind;
            else if (fast && !back) want = TimeMode::Fast;
        }
        if (want == time_mode) return;
        if (want == TimeMode::Rewind) {
            // The sounds of the moment rewound from stop at once.
            audio.cut();
            audio.synth.reset();
            rewind_at_start = false;
            if (rewind.depth() == 0) notify(T("Rien à rembobiner", "Nothing to rewind"));
        }
        if (time_mode == TimeMode::Rewind) {
            // Back to play from the frame shown: what followed is forgotten.
            audio.cut();
            audio.synth.reset();
            last_port3 = machine.sound_port3();
            pac_watch.reset();
            gal_watch.reset();
            galaga_watch.reset();
            ast_watch.reset();
            lander_watch.reset();
            game_over.reset(*board);
            motion.reset();
            pac_motion.reset();
            gal_motion.reset();
            galaga_motion.reset();
        bz_fx.reset();
        }
        if (!test_lines.empty())
            SDL_Log("TIME mode=%d f=%llu depth=%zu kb=%zu", int(want), (unsigned long long)board->frame_count(),
                    rewind.depth(), rewind.bytes() / 1024);
        time_mode = want;
    }

    // One frame back in time, shown like a played one but silent.
    void rewind_frame() {
        const std::vector<uint8_t>* st = rewind.step_back();
        if (!st) {
            rewind_at_start = true;
            return;
        }
        if (!board->load_state(*st)) {
            rewind.clear();
            return;
        }
        if (!rewind_used) {
            rewind_used = true;
            notify(T("Retour arrière : cette partie ne comptera pas dans les records",
                     "Rewind: this game will not count for the best scores"));
        }
        if (pacman()) {
            // Going backwards, the gliding has no sense: every frame is shown as it was.
            pac_motion.reset();
            pac_motion.update(static_cast<const ae::PacMan&>(*board));
        }
        if (galaxian()) gal_motion.reset();
        if (galaga()) galaga_motion.reset();
        // Berzerk's effects (sparks, flashes, room changes) kept from the
        // frames rewound past would be drawn over the frame shown.
        if (berzerk()) bz_fx.reset();
        if (invaders()) {
            take_mono();
            // Going backwards, the gliding has no sense: every frame is shown as it was.
            motion.reset();
            motion.update(machine, mono.data());
            last_port3 = machine.sound_port3();
        }
        if (!interpolating()) upload_frame();
        ++stat_frames;
    }

    void emulate_frame() {
        if (time_mode == TimeMode::Rewind) {
            rewind_frame();
            return;
        }
        const int n = time_mode == TimeMode::Fast ? std::clamp(settings.fast_forward, 2, 8) : 1;
        for (int i = 0; i < n; ++i)
            if (!play_frame(i == n - 1)) break;
    }

    // One frame of the game. Only the last one of a fast forward step is
    // heard and drawn.
    // False when the game just ended.
    bool play_frame(bool shown) {
        apply_settings_to_machine();
        read_inputs();
        // The game clears its high score while booting: restore ours just
        // after (Space Invaders: at its second frame; other games keep it
        // up to date at every frame, the game only ever raising it).
        bool restore_hs = invaders() ? board->frame_count() == 2 : !board->booting();
        if (restore_hs && best_score() > board->high_score() && !rewind_used && !rules_changed) board->set_high_score(best_score());
        board->set_score_list(scoreboard.entries()); // games that show a whole table (Asteroids Deluxe)
        const uint64_t t_emu = SDL_GetTicksNS();
        board->run_frame();
        perf.emulate += SDL_GetTicksNS() - t_emu;
        const ae::Machine* inv = invaders() ? &machine : nullptr;
        if (inv) {
            take_mono();
            motion.update(machine, mono.data());
        } else if (pacman()) {
            pac_motion.update(static_cast<const ae::PacMan&>(*board));
        } else if (galaxian()) {
            gal_motion.update(static_cast<const ae::Galaxian&>(*board));
        } else if (galaga()) {
            galaga_motion.update(static_cast<const ae::Galaga&>(*board));
        } else if (berzerk()) {
            bz_fx.explosions = settings.invader_explosions;
            bz_fx.glow = settings.gal_fx;
            bz_fx.rooms = settings.bz_rooms;
            bz_fx.update(static_cast<const ae::Berzerk&>(*board));
        }
        if (game_running() && !launcher.busy()) rewind.push(board->save_state());
        if (shown) audio.push(*board, inv, pacer.emu_rate);
        else audio.skip(*board, inv, pacer.emu_rate);
        if (inv) on_sound_events();
        else on_pacman_events();
        if ((rewind_used || rules_changed) && board->high_score() > best_score()) board->set_high_score(best_score());
        if (board->frame_count() % 30 == 0) check_nvram();
        if (game_over.update(*board)) {
            time_mode = TimeMode::Normal;
            on_game_over();
            if (!interpolating()) upload_frame();
            ++stat_frames;
            return false;
        }
        if (!shown) return true;
        // Between two frames (a display faster than the game), the picture is
        // composed at every refresh instead.
        if (!interpolating()) upload_frame();
        ++stat_frames;
        return true;
    }

    // Space Invaders' picture, without the credit counter and "INSERT COIN".
    void take_mono() {
        machine.render_mono(mono);
        ae::Launcher::hide_credit_counter(mono.data());
        ae::Launcher::hide_insert_coin(machine, mono.data());
        ae::translate_invaders(machine, mono.data(), machine.text_language());
    }

    // Space Invaders' sound port 3: vibration and light bar on the shots and
    // explosions, a flash for an extra life.
    void on_sound_events() {
        for (const auto& e : machine.sound_events()) {
            if (e.port != 3) continue;
            uint8_t rise = uint8_t(e.value & ~last_port3);
            if (game_running()) {
                if (rise & 0x02) rumble(Rumble::Shot);
                if (rise & 0x04) {
                    const bool last = last_cannon();
                    if (!test_lines.empty())
                        SDL_Log("DEATH f=%llu p1=%u p2=%u turn=%02x players=%d last=%d",
                                (unsigned long long)machine.frame_count(), machine.peek(0x21FF), machine.peek(0x22FF),
                                machine.peek(0x2067), player_count(), int(last));
                    rumble(last ? Rumble::GameOver : Rumble::Death);
                    flash_light(last ? 1.6 : 0.8);
                }
            }
            if (rise & 0x10) flash = 1.0f; // extra life: the background flashes
            last_port3 = e.value;
        }
    }

    // Pac-Man's events, read from its work RAM, as Space Invaders' sound port 3
    // gives theirs: Pac-Man caught (the last life: stronger and longer), a
    // ghost eaten, the bonus life.
    // Galaxian: the shot, the ship blowing up, the bonus ship, as Space Invaders.
    void on_galaxian_events() {
        const auto ev = gal_watch.update(static_cast<const ae::Galaxian&>(*board));
        if (!ev.any()) return;
        if (!test_lines.empty())
            SDL_Log("GALAXIAN f=%llu shot=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                    int(ev.shot), int(ev.death), int(ev.last_life), int(ev.extra_life));
        if (ev.shot) rumble(Rumble::Shot);
        if (ev.death) {
            rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
            flash_light(ev.last_life ? 1.6 : 0.8);
        }
        if (ev.extra_life) flash = 1.0f;
    }

    // Galaga: the shot, the fighter blowing up, the bonus fighter.
    void on_galaga_events() {
        const auto ev = galaga_watch.update(static_cast<const ae::Galaga&>(*board));
        if (!ev.any()) return;
        if (!test_lines.empty())
            SDL_Log("GALAGA f=%llu shot=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                    int(ev.shot), int(ev.death), int(ev.last_life), int(ev.extra_life));
        if (ev.shot) rumble(Rumble::Shot);
        if (ev.death) {
            rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
            flash_light(ev.last_life ? 1.6 : 0.8);
        }
        if (ev.extra_life) flash = 1.0f;
    }

    // Berzerk: the shot, a robot blowing up, the player hit, the bonus life.
    void on_berzerk_events() {
        const auto& ev = static_cast<const ae::Berzerk&>(*board).events();
        if (!ev.any()) return;
        if (!test_lines.empty())
            SDL_Log("BERZERK f=%llu shot=%d robot_shot=%d robot_hit=%d death=%d last=%d bonus=%d",
                    (unsigned long long)board->frame_count(), int(ev.shot), int(ev.robot_shot), int(ev.robot_hit),
                    int(ev.death), int(ev.last_life), int(ev.extra_life));
        if (ev.death) {
            rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
            flash_light(ev.last_life ? 1.6 : 0.8);
        } else if (ev.shot || ev.robot_hit) {
            rumble(Rumble::Shot);
        }
        if (ev.extra_life) flash = 1.0f;
    }

    // Asteroids Deluxe: the shot, the ship blowing up, the bonus ship.
    void on_asteroids_events() {
        const auto& ast = static_cast<const ae::AsteroidsDeluxe&>(*board);
        // The shield: a soft hum, renewed while it is up (after a stronger shake).
        const double now = seconds();
        if (ast.shield_on() && now >= rumble_busy_until && now >= shield_rumble_next) {
            rumble(Rumble::Shield);
            shield_rumble_next = now + 0.1;
        }
        const auto ev = ast_watch.update(ast);
        if (!ev.any()) return;
        if (!test_lines.empty())
            SDL_Log("ASTEROIDS f=%llu shot=%d death=%d last=%d bonus=%d", (unsigned long long)board->frame_count(),
                    int(ev.shot), int(ev.death), int(ev.last_life), int(ev.extra_life));
        if (ev.shot) rumble(Rumble::Shot);
        if (ev.death) {
            rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
            flash_light(ev.last_life ? 1.6 : 0.8);
        }
        if (ev.extra_life) flash = 1.0f;
    }

    bool fuel_beep = false; // the game's low fuel beep, the frame before
    void on_lander_events() {
        const auto& ll = static_cast<const ae::LunarLander&>(*board);
        // The thrust: a hum as strong as the engine's sound (8 steps),
        // renewed while it burns (after a stronger shake).
        const double now = seconds();
        const int thrust = (ll.peek(ae::LunarLander::kPhase) & 0x40) ? ll.sound().latch() & 7 : 0;
        if (thrust > 1 && now >= rumble_busy_until && now >= shield_rumble_next) {
            rumble(Rumble::Thrust, float(thrust - 1) / 6.0f);
            shield_rumble_next = now + 0.1;
        }
        // Low fuel: a tick with each of the game's alarm beeps.
        const bool beep = (ll.sound().latch() & 0x10) != 0;
        if (settings.ll_fuel_alert && ll.fuel_low() && beep && !fuel_beep) {
            rumble(Rumble::FuelLow);
            if (!test_lines.empty()) SDL_Log("LANDER f=%llu fuel_low=%d", (unsigned long long)board->frame_count(), ll.fuel());
        }
        fuel_beep = beep;
        tell_fuel_bonus();
        const auto ev = lander_watch.update(ll);
        if (!ev.any()) return;
        if (!test_lines.empty())
            SDL_Log("LANDER f=%llu crash=%d landed=%d", (unsigned long long)board->frame_count(), int(ev.crash),
                    int(ev.landed));
        if (ev.crash) {
            rumble(Rumble::Death);
            flash_light(0.8);
        }
        if (ev.landed) rumble(Rumble::Landing);
    }
    // The fuel bonus of a landing, told once (the board adds it).
    uint64_t bonus_told = 0;
    void tell_fuel_bonus() {
        const auto& ll = static_cast<const ae::LunarLander&>(*board);
        if (ll.last_bonus_frame() == 0 || ll.last_bonus_frame() == bonus_told) return;
        bonus_told = ll.last_bonus_frame();
        if (ll.last_bonus() <= 0) return;
        notify(std::string(T("Bonus de carburant : +", "Fuel bonus: +")) + std::to_string(ll.last_bonus()));
        if (!test_lines.empty())
            SDL_Log("LANDER f=%llu fuel_bonus=%d fuel=%d", (unsigned long long)board->frame_count(), ll.last_bonus(), ll.fuel());
    }

    void on_pacman_events() {
        if (llander()) {
            on_lander_events();
            return;
        }
        if (galaxian()) {
            on_galaxian_events();
            return;
        }
        if (galaga()) {
            on_galaga_events();
            return;
        }
        if (astdelux()) {
            on_asteroids_events();
            return;
        }
        if (berzerk()) {
            on_berzerk_events();
            return;
        }
        if (std::string_view(info().id) != "pacman") return;
        const auto ev = pac_watch.update(static_cast<const ae::PacMan&>(*board));
        if (!ev.any()) return;
        if (!test_lines.empty())
            SDL_Log("PACMAN f=%llu death=%d last=%d eaten=%d bonus=%d", (unsigned long long)board->frame_count(),
                    int(ev.death), int(ev.last_life), int(ev.ghost_eaten), int(ev.extra_life));
        if (ev.ghost_eaten) rumble(Rumble::Shot);
        if (ev.death) {
            rumble(ev.last_life ? Rumble::GameOver : Rumble::Death);
            flash_light(ev.last_life ? 1.6 : 0.8);
        }
        if (ev.extra_life) flash = 1.0f;
    }

    // The picture is placed between the last two emulated frames: timer
    // pacing with vsync, on a display that is not a multiple of 59.54 Hz.
    // Only the smooth motion (Space Invaders, Pac-Man, Galaxian, Asteroids Deluxe,
    // Lunar Lander) knows where things go between frames.
    bool interpolating() const {
        return (invaders() || pacman() || galaxian() || galaga() || astdelux() || llander()) && settings.smooth_motion && !pacer.locked && vsync;
    }
    double display_time() const {
        const double f = double(board->frame_count());
        return interpolating() ? f - 1.0 + frame_alpha : f;
    }

    // The streaming texture the frame is uploaded to, sized for the smoothing.
    bool ensure_game_texture(int k, bool linear) {
        if (vector_texture && texture) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
        vector_texture = false;
        if (texture && k == texture_factor && linear == texture_linear) return true;
        if (texture && k != texture_factor) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
        if (!texture) {
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, pic_w() * k,
                                        pic_h() * k);
            upload_all = true; // a new texture gets the whole picture
        }
        texture_factor = k;
        texture_linear = linear;
        if (!texture) return false;
        // Smoothed frames already have round edges: filter them when resizing.
        SDL_SetTextureScaleMode(texture, linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        return true;
    }

    std::string palette_name(int p) const {
        static const char* const fr[kPaletteCount] = {"Bandes", "Noir et blanc", "Phosphore vert", "Phosphore ambre",
                                                      "Arc-en-ciel", "Néon"};
        static const char* const en[kPaletteCount] = {"Overlay bands", "Black and white", "Green phosphor",
                                                      "Amber phosphor", "Rainbow", "Neon"};
        if (p < 0 || p >= kPaletteCount) p = 0;
        return T(fr[p], en[p]);
    }

    void cycle_palette(int dir) {
        settings.palette = (settings.palette + (dir < 0 ? kPaletteCount - 1 : 1)) % kPaletteCount;
        if (rom_loaded) upload_frame();
    }

    // Another game than Space Invaders: its board draws in colour, the
    // afterglow is the only touch added.
    // A vector game: its lines drawn at the size the picture has on the
    // screen (the last size drawn), so they stay sharp at any resolution.
    uint64_t vec_drawn_ns = 0; // when the vector picture was last drawn (afterglow)
    void upload_vector_frame(const ae::VectorList& lines) {
        const uint64_t t_img = SDL_GetTicksNS();
        int w = vec_target_w, h = vec_target_h;
        if (w <= 0 || h <= 0) {
            w = pic_w();
            h = pic_h();
        }
        // Not past a 4K picture: the renderer works on the CPU.
        const float cap = std::min(1.0f, std::min(2560.0f / float(w), 2160.0f / float(h)));
        w = std::max(16, int(float(w) * cap));
        h = std::max(16, int(float(h) * cap));
        if (!texture || !vector_texture || w != vec_tex_w || h != vec_tex_h) {
            if (texture) SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            if (!texture) return;
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
            vector_texture = true;
            texture_factor = 1;
            texture_linear = true;
            vec_tex_w = w;
            vec_tex_h = h;
            trail.clear();
        }
        const size_t n = size_t(w) * size_t(h);
        frame_rgb.resize(n);
        ae::VectorRenderer::Style style;
        style.glow = float(settings.vector_glow) * 0.07f;
        style.afterglow = settings.persistence;
        // The afterglow fades with the time since the last drawing.
        const uint64_t now_ns = SDL_GetTicksNS();
        style.dt = vec_drawn_ns ? float(double(now_ns - vec_drawn_ns) * 1e-9) : 1.0f / 60.0f;
        vec_drawn_ns = now_ns;
        vec_renderer.render(lines, float(pic_w()), float(pic_h()), frame_rgb.data(), w, h, style, &trail);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), w * int(sizeof(uint32_t)));
        upload_all = false;
        perf.img_upload += SDL_GetTicksNS() - t_up;
    }

    // A vector game's lines to draw: with the smooth motion, the objects at
    // their exact places (and between the last two frames when the display
    // is not locked to the game).
    const ae::VectorList* vector_lines() {
        if (!board->vectors()) return nullptr;
        const ae::VectorList* lines = board->vectors();
        if (settings.smooth_motion && game_started) {
            if (astdelux()) static_cast<ae::AsteroidsDeluxe&>(*board).explosions = settings.invader_explosions;
            lines = board->smooth_vectors(interpolating() ? float(frame_alpha) : 1.0f);
        }
        // Asteroids Deluxe: colours, a pulsing halo around the shield, a livelier thrust flame.
        if (astdelux() && game_started) {
            auto& ast = static_cast<ae::AsteroidsDeluxe&>(*board);
            ast.colors = settings.ast_colors;
            std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
            if (artwork_active()) tint = artwork.screen_tint(artwork_options());
            ast.set_screen_tint(tint[0], tint[1], tint[2]);
        }
        if (astdelux() && game_started && (settings.ast_halo || settings.ast_flame || settings.ast_colors)) {
            const auto& ast = static_cast<const ae::AsteroidsDeluxe&>(*board);
            halo_lines = *lines;
            ast.colorize(halo_lines);
            if (settings.ast_flame)
                ast.add_thrust_flame(halo_lines, interpolating() && settings.smooth_motion ? float(frame_alpha) : 1.0f);
            if (settings.ast_halo && ast.shield_on())
                ast.add_shield_halo(halo_lines, display_time() / ae::AsteroidsDeluxe::kRefreshHz);
            return &halo_lines;
        }
        // Lunar Lander: colours, a livelier thrust flame, the crash.
        if (llander() && game_started) {
            auto& ll = static_cast<ae::LunarLander&>(*board);
            ll.colors = settings.ast_colors;
            std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
            if (artwork_active()) tint = artwork.screen_tint(artwork_options());
            ll.set_screen_tint(tint[0], tint[1], tint[2]);
            // The scenery: the dust goes with the lively flame.
            ll.stars = settings.ll_stars;
            ll.pads_glow = settings.ll_pads;
            ll.dust = settings.ast_flame;
            ll.fuel_alert = settings.ll_fuel_alert;
            const bool crash = settings.smooth_motion && settings.invader_explosions;
            const bool scenery = ll.stars || ll.pads_glow || ll.dust || ll.fuel_alert;
            if (settings.ast_flame || settings.ast_colors || crash || scenery) {
                const float alpha = interpolating() && settings.smooth_motion ? float(frame_alpha) : 1.0f;
                halo_lines = *lines;
                ll.colorize(halo_lines);
                if (scenery) ll.add_scenery(halo_lines, alpha, display_time() / ae::LunarLander::kRefreshHz);
                if (crash) ll.add_crash(halo_lines, alpha);
                if (settings.ast_flame) ll.add_thrust_flame(halo_lines, alpha);
                return &halo_lines;
            }
        }
        return lines;
    }
    ae::VectorList halo_lines;

    void upload_colour_frame() {
        if (const ae::VectorList* lines = vector_lines()) {
            upload_vector_frame(*lines);
            return;
        }
        const uint64_t t_img = SDL_GetTicksNS();
        if (galaxian()) static_cast<ae::Galaxian&>(*board).draw_stars = !parallax_sky();
        if (galaga()) static_cast<ae::Galaga&>(*board).draw_stars = !parallax_sky();
        // Pac-Man's smooth motion: a finer picture, the sprites between their
        // last two places. A screenshot shows the true frame. The pixel
        // smoothing (Scale2x/3x/4x on the colours) is the last step: on the
        // game's own picture, or, while the sprites glide, on the maze and on
        // each sprite apart, the sprites then placed on the finer grid.
        const int level = settings.smoothing < 0 || settings.smoothing > 3 ? 0 : settings.smoothing;
        const int sf = ae::smooth_factor(level);
        const bool gliding = pacman() && interpolating();
        // Galaxian's: everything that moves, each layer smoothed on its own.
        if (galaxian() && interpolating()) {
            const bool true_shot = capture_pending || !test_shot.empty();
            const double tg = true_shot ? double(board->frame_count()) : display_time();
            const int kg = ae::GalaxianMotion::factor(level);
            if (!ensure_game_texture(kg, sf > 1)) return;
            gal_motion.compose(static_cast<const ae::Galaxian&>(*board), tg, level, frame_rgb);
            const size_t ng = frame_rgb.size();
            if (settings.persistence > 0) ae::apply_persistence(frame_rgb.data(), ng, settings.persistence, trail, afterglow_dt(ng), trail_rest);
            const uint64_t t_up = SDL_GetTicksNS();
            perf.img_colour += t_up - t_img;
            SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * kg * int(sizeof(uint32_t)));
            upload_all = false;
            const uint64_t t_end = SDL_GetTicksNS();
            perf.img_upload += t_end - t_up;
            perf.image += t_end - t_img;
            return;
        }
        // Galaga's: the sprites and the stars between their last two places
        // (without the pixel smoothing, which then shows the true frames);
        // the turns and wing beats also at 60 Hz, one step per frame, as
        // Pac-Man's poses. The light effects (beam glow, shot trails, rising
        // scores, docking pulse, fades) also without smooth motion. Not in a
        // screenshot.
        // Berzerk's light effects: robots bursting, the death flash, the
        // halos (not in a screenshot, which shows the true frame).
        const bool bz_shot = capture_pending || !test_shot.empty();
        if (berzerk() && level == 0 && (settings.invader_explosions || settings.gal_fx || settings.bz_rooms) && !bz_shot) {
            if (!ensure_game_texture(ae::BerzerkFx::kFactor, false)) return;
            bz_fx.explosions = settings.invader_explosions;
            bz_fx.glow = settings.gal_fx;
            bz_fx.rooms = settings.bz_rooms;
            bz_fx.compose(static_cast<const ae::Berzerk&>(*board), display_time(), frame_rgb);
            const size_t nb = frame_rgb.size();
            if (settings.persistence > 0) ae::apply_persistence(frame_rgb.data(), nb, settings.persistence, trail, afterglow_dt(nb), trail_rest);
            const uint64_t t_up = SDL_GetTicksNS();
            perf.img_colour += t_up - t_img;
            SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * ae::BerzerkFx::kFactor * int(sizeof(uint32_t)));
            upload_all = false;
            const uint64_t t_end = SDL_GetTicksNS();
            perf.img_upload += t_end - t_up;
            perf.image += t_end - t_img;
            return;
        }
        const bool galaga_shot = capture_pending || !test_shot.empty();
        if (galaga() && level == 0 &&
            (interpolating() ||
             ((settings.gal_fx ||
               (settings.smooth_motion && (settings.invader_poses || settings.invader_explosions))) &&
              !galaga_shot))) {
            const bool true_shot = galaga_shot;
            const double tg = true_shot ? double(board->frame_count()) : display_time();
            if (!ensure_game_texture(ae::GalagaMotion::kFactor, false)) return;
            galaga_motion.turning = settings.smooth_motion && settings.invader_poses;
            galaga_motion.explosions = settings.smooth_motion && settings.invader_explosions;
            galaga_motion.effects = settings.gal_fx;
            galaga_motion.compose(static_cast<const ae::Galaga&>(*board), tg, frame_rgb, true_shot);
            const size_t ng = frame_rgb.size();
            if (settings.persistence > 0) ae::apply_persistence(frame_rgb.data(), ng, settings.persistence, trail, afterglow_dt(ng), trail_rest);
            const uint64_t t_up = SDL_GetTicksNS();
            perf.img_colour += t_up - t_img;
            SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * ae::GalagaMotion::kFactor * int(sizeof(uint32_t)));
            upload_all = false;
            const uint64_t t_end = SDL_GetTicksNS();
            perf.img_upload += t_end - t_up;
            perf.image += t_end - t_img;
            return;
        }
        // Pac-Man's in-between poses (its death), with the smooth motion, as
        // Space Invaders': also at 60 Hz, one step per frame. Not in a screenshot.
        const bool true_frame = capture_pending || !test_shot.empty();
        const bool poses = pacman() && settings.smooth_motion && settings.invader_poses && !true_frame;
        const double t = true_frame ? double(board->frame_count()) : display_time();
        const bool posing = poses && pac_motion.posing(t);
        const int k = sf > 1 ? sf : gliding ? ae::PacManMotion::kFactor : 1;
        if (!ensure_game_texture(k, sf > 1)) return;
        const size_t n = size_t(pic_w()) * size_t(pic_h()) * size_t(k) * size_t(k);
        const size_t n1 = size_t(pic_w()) * size_t(pic_h());
        if (gliding || posing) {
            const auto& pac = static_cast<const ae::PacMan&>(*board);
            if (sf > 1) pac_motion.compose_smooth(pac, t, level, frame_rgb, poses);
            else pac_motion.compose(pac, t, k, frame_rgb, poses);
        } else {
            frame_rgb.resize(n1);
            board->render_rgb(frame_rgb.data());
            if (sf > 1) {
                ae::smooth(frame_rgb.data(), pic_w(), pic_h(), level, smoothed_rgb);
                frame_rgb.swap(smoothed_rgb);
            }
        }
        const int glow = settings.persistence;
        if (glow > 0) ae::apply_persistence(frame_rgb.data(), n, glow, trail, afterglow_dt(n), trail_rest);
        const uint64_t t_up = SDL_GetTicksNS();
        perf.img_colour += t_up - t_img;
        SDL_UpdateTexture(texture, nullptr, frame_rgb.data(), pic_w() * k * int(sizeof(uint32_t)));
        upload_all = false;
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_up;
        perf.image += t_end - t_img;
    }

    void upload_frame() {
        if (!invaders()) {
            upload_colour_frame();
            return;
        }
        const uint64_t t_img = SDL_GetTicksNS();
        take_mono();
        const bool smoothed_picture = ae::smooth_factor(settings.smoothing) > 1;
        const bool moving = settings.smooth_motion && game_started;
        const int k = moving ? ae::MotionSmoother::canvas_factor(settings.smoothing) : ae::smooth_factor(settings.smoothing);
        if (!ensure_game_texture(k, smoothed_picture)) return;
        const uint8_t* src = mono.data();
        if (moving) {
            motion.set_morph(settings.invader_poses);
            motion.set_bursts(settings.invader_explosions);
            motion.compose(mono.data(), display_time(), settings.smoothing, canvas);
            src = canvas.data();
        } else if (k > 1) {
            ae::smooth(mono.data(), W, H, settings.smoothing, smoothed);
            src = smoothed.data();
        }
        const uint64_t t_composed = SDL_GetTicksNS();
        perf.img_compose += t_composed - t_img;
        const int palette = effective_palette();
        if (colour_map_palette != palette) {
            colour_map.resize(size_t(W) * size_t(H));
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) colour_map[size_t(y) * W + size_t(x)] = palette_color(palette, x, y);
            colour_map_palette = palette;
        }
        // Colour and afterglow in one pass, written over the last picture, which
        // `pixels` still holds: the afterglow fades from it, and only the band
        // of rows that changed goes to the texture (the scores, the ground and
        // the empty sky usually don't). Rows dark before and now are skipped.
        const int tw = W * k, th = H * k;
        const size_t row = size_t(tw);
        bool fresh_pixels = false;
        if (pixels.size() != row * size_t(th) || row_live.size() != size_t(th)) {
            pixels.assign(row * size_t(th), 0);
            row_live.assign(size_t(th), 0);
            upload_all = true;
            fresh_pixels = true;
        }
        const int glow = settings.persistence;
        // The afterglow fades with the time since it was last applied.
        if (fresh_pixels) afterglow_ns = 0; // pixels reset: one 1/60 s step
        const float glow_dt = glow > 0 ? afterglow_dt(row * size_t(th)) : 0.0f;
        const uint32_t decay = glow > 0 ? ae::persistence_factor(glow, glow_dt) : 0;
        if (pixels_rest.size() != pixels.size() || fresh_pixels) pixels_rest.assign(pixels.size(), 0);
        int y0 = th, y1 = -1;
        for (int y = 0; y < th; ++y) {
            if (y % k == 0) { // the colours of this game row, one per fine pixel
                const uint32_t* cm = colour_map.data() + size_t(y / k) * W;
                row_colours.resize(row);
                for (int x = 0, cx = 0; cx < W; ++cx)
                    for (int j = 0; j < k; ++j, ++x) row_colours[size_t(x)] = cm[cx];
            }
            const uint32_t* colours = row_colours.data();
            const uint8_t* in = src + size_t(y) * row;
            uint32_t* out = pixels.data() + size_t(y) * row;
            bool any_in = false;
            for (int x = 0; x < tw && !any_in; x += 8) {
                uint64_t v = 0;
                std::memcpy(&v, in + x, std::min<size_t>(8, size_t(tw - x)));
                any_in = v != 0;
            }
            if (!any_in && !row_live[size_t(y)]) continue; // dark before, dark now
            uint32_t diff = 0, live = 0;
            for (int x = 0; x < tw; ++x) {
                uint32_t c = colours[x] & (0u - uint32_t(in[x] != 0));
                const uint32_t old = out[x];
                uint32_t rest = 0;
                if (glow > 0 && old != 0 && c != 0xFFFFFF) {
                    // Each channel: the brighter of the new colour and the faded old one,
                    // the part below 1 kept in pixels_rest.
                    const uint32_t old_rest = pixels_rest[size_t(y) * row + size_t(x)];
                    uint32_t m = 0;
                    for (int sh = 0; sh < 24; sh += 8) {
                        uint32_t shown = (old >> sh) & 0xFF, r = (old_rest >> sh) & 0xFF;
                        m |= ae::persistence_fade((c >> sh) & 0xFF, shown, r, decay) << sh;
                        rest |= r << sh;
                    }
                    c = m;
                }
                if (glow > 0) pixels_rest[size_t(y) * row + size_t(x)] = rest;
                diff |= old ^ c;
                live |= c;
                out[x] = c;
            }
            row_live[size_t(y)] = live != 0;
            if (diff) {
                y0 = std::min(y0, y);
                y1 = y;
            }
        }
        const uint64_t t_coloured = SDL_GetTicksNS();
        perf.img_colour += t_coloured - t_composed;
        const uint64_t t_trail = t_coloured;
        if (upload_all) {
            SDL_UpdateTexture(texture, nullptr, pixels.data(), tw * int(sizeof(uint32_t)));
            upload_all = false;
        } else if (y1 >= y0) {
            const SDL_Rect r{0, y0, tw, y1 - y0 + 1};
            SDL_UpdateTexture(texture, &r, pixels.data() + size_t(y0) * row, tw * int(sizeof(uint32_t)));
        }
        const uint64_t t_end = SDL_GetTicksNS();
        perf.img_upload += t_end - t_trail;
        perf.image += t_end - t_img;
    }

    // ------------------------------------------------------------ game selection
    //
    // The screen that opens at launch (Franck's choice): one card per game
    // of the catalogue, drawn by the program in the theme's colours (no
    // original art), then three buttons. A game whose ROM set is found starts
    // in its attract mode; the others say what is missing.

    bool selecting = false;
    int sel_cursor = 0;                 // a card, then kSelOpen, kSelFolder, kSelQuit after them
    std::vector<std::string> sel_roms;  // each game's ROM set, empty when not found
    int sel_card_count() const { return int(ae::game_catalogue().size()); }
    int sel_count() const { return sel_card_count() + 3; }
    bool sel_on_card() const { return sel_cursor < sel_card_count(); }
    static constexpr int kHitCard = -200;   // -200, -201...: the cards
    static constexpr int kHitSelButton = -300; // -300, -301, -302: the buttons

    void scan_games() {
        sel_roms.clear();
        for (const ae::GameEntry& g : ae::game_catalogue()) sel_roms.push_back(find_rom(g));
    }
    int catalogue_index(const ae::GameEntry* g) const {
        const auto& c = ae::game_catalogue();
        for (size_t i = 0; i < c.size(); ++i)
            if (&c[i] == g) return int(i);
        return 0;
    }
    void open_selector() {
        autosave();
        scan_games();
        selecting = true;
        in_menu = false;
        stack.clear();
        confirm.reset();
        about.reset();
        paused = false;
        audio.pause(true);
        const ae::GameEntry* last = ae::find_game(settings.last_game);
        sel_cursor = catalogue_index(last ? last : game);
        pad_dir_prev = controller_direction();
        pad_dir_latched = pad_dir_prev != 0;
    }
    // From the menu: a game in progress is kept for "Resume last game".
    void change_game_from_menu() {
        beep(UiSound::Select);
        if (game_running())
            ask(T("Changer de jeu ? La partie en cours sera gardée pour « Reprendre ».",
                  "Change game? The current game is kept for \"Resume\"."),
                [this] {
                    abandon_game();
                    open_selector();
                });
        else
            open_selector();
    }
    // Back: to the game behind the screen, or quit when there is none.
    void selector_back() {
        if (confirm) {
            confirm.reset();
            beep(UiSound::Back);
            return;
        }
        if (rom_loaded && game_started) {
            selecting = false;
            beep(UiSound::Back);
            open_menu();
            return;
        }
        quit_requested();
    }
    void selector_move(int vertical, int horizontal) {
        if (confirm) {
            if (horizontal) confirm->choice = horizontal < 0 ? 0 : 1;
            else confirm->choice = 1 - confirm->choice;
            beep(UiSound::Move);
            return;
        }
        const int cards = sel_card_count();
        int c = sel_cursor;
        if (vertical > 0 && c < cards) c = cards;               // down to the buttons
        else if (vertical < 0 && c >= cards) c = std::min(cards - 1, std::max(0, last_card)); // back up
        else if (horizontal != 0) {
            if (c < cards) c = std::clamp(c + horizontal, 0, cards - 1);
            else c = std::clamp(c + horizontal, cards, cards + 2);
        }
        if (c < cards) last_card = c;
        if (c == sel_cursor) return;
        sel_cursor = c;
        beep(UiSound::Move);
    }
    int last_card = 0;
    void selector_activate() {
        if (confirm) {
            menu_activate();
            return;
        }
        const int cards = sel_card_count();
        if (sel_cursor >= cards) {
            switch (sel_cursor - cards) {
            case 0: beep(UiSound::Select); open_file_dialog(); break;
            case 1: open_roms_folder(); break;
            default: quit_requested(); break;
            }
            return;
        }
        choose_game(sel_cursor);
    }
    void open_roms_folder() {
        beep(UiSound::Select);
        std::string url = "file:///" + path_str(roms_dir);
        if (!SDL_OpenURL(url.c_str())) notify(T("Impossible d'ouvrir le dossier", "Cannot open the folder"));
    }
    std::string missing_rom_text(const ae::GameEntry& g) const {
        char buf[160];
        SDL_snprintf(buf, sizeof buf, T("Mets %s dans le dossier roms", "Put %s in the roms folder"),
                     (g.rom_names.front() + ".zip").c_str());
        return buf;
    }
    void choose_game(int i) {
        const ae::GameEntry& g = ae::game_catalogue()[size_t(i)];
        if (!g.available()) {
            char buf[160];
            SDL_snprintf(buf, sizeof buf, T("%s : bientôt dans Arcade Enhanced", "%s: coming soon to Arcade Enhanced"),
                         g.info->title);
            notify(buf);
            beep(UiSound::Error);
            return;
        }
        const std::string rom = i < int(sel_roms.size()) ? sel_roms[size_t(i)] : std::string();
        if (rom.empty()) {
            notify(missing_rom_text(g));
            beep(UiSound::Error);
            return;
        }
        beep(UiSound::Select);
        const bool same = &g == game && rom_loaded;
        select_board(g);
        selecting = false;
        if (same) {
            if (!game_started) start_game();
            audio.pause(false);
            return;
        }
        if (!load_rom(rom, true)) {
            selecting = true;
            return;
        }
        save_settings();
    }
    // A ROM given on the command line, dropped or picked in a file dialog:
    // the game it belongs to is found from its name, else from its content.
    bool open_rom_file(const std::string& path) {
        const ae::GameEntry* g = ae::game_for_rom_name(path_of(path));
        if (!g || !g->available()) {
            g = nullptr;
            for (const ae::GameEntry& e : ae::game_catalogue()) {
                if (!e.available()) continue;
                if (e.make()->load_roms(path).ok) {
                    g = &e;
                    break;
                }
            }
        }
        if (!g) {
            notify(T("ROM invalide", "Invalid ROM"));
            beep(UiSound::Error);
            return false;
        }
        autosave();
        rom_loaded = false;
        select_board(*g);
        if (!load_rom(path, true)) return false;
        selecting = false;
        save_settings();
        return true;
    }

    void selector_key(const SDL_KeyboardEvent& k) {
        if (k.scancode == SDL_SCANCODE_X) { if (!k.repeat) selector_activate(); return; }
        if (k.scancode == SDL_SCANCODE_W) { if (!k.repeat) selector_back(); return; }
        switch (k.key) {
        case SDLK_UP: selector_move(-1, 0); break;
        case SDLK_DOWN: selector_move(1, 0); break;
        case SDLK_LEFT: selector_move(0, -1); break;
        case SDLK_RIGHT: selector_move(0, 1); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: if (!k.repeat) selector_activate(); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: if (!k.repeat) selector_back(); break;
        default: break;
        }
    }
    void selector_button(SDL_GamepadButton b) {
        if (b == confirm_button() || b == SDL_GAMEPAD_BUTTON_START) selector_activate();
        else if (b == cancel_button()) selector_back();
    }
    void selector_joy_button(int b) {
        if (joy_is(b, ae::JoyRole::Fire) || joy_is(b, ae::JoyRole::Menu)) selector_activate();
        else if (joy_is(b, ae::JoyRole::Back)) selector_back();
    }

    // An original emblem per game, drawn in the theme's accent: shapes that
    // recall how the game plays, never its characters.
    void draw_game_emblem(const ae::GameInfo& g, const SDL_FRect& r, bool lit, double t) {
        const ae::Theme& th = ui.th();
        const ae::Color c = lit ? th.accent : th.accent.alpha(0.7f);
        const ae::Color dim = th.muted.alpha(0.6f);
        const float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        const float u = std::min(r.w, r.h) / 10.0f;
        if (std::string_view(g.id) == "invaders") {
            // A formation of blocks stepping sideways, a base and a shot.
            const float step = lit ? float(std::fmod(t * 1.5, 2.0) < 1.0 ? -0.25 : 0.25) * u : 0.0f;
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 5; ++col) {
                    const float s = u * (row == 0 ? 0.55f : 0.75f);
                    const float x = cx + (float(col) - 2.0f) * u * 1.25f + step - s / 2;
                    const float y = r.y + u * (1.4f + float(row) * 1.15f);
                    ui.fill({x, y, s, s * 0.7f}, row == 0 ? c : c.alpha(0.85f));
                }
            ui.fill({cx - u * 0.7f, r.y + r.h - u * 1.6f, u * 1.4f, u * 0.5f}, c);
            ui.fill({cx - u * 0.15f, r.y + r.h - u * 2.0f, u * 0.3f, u * 0.4f}, c);
            if (lit) {
                const float sy = r.y + r.h - u * 2.4f - float(std::fmod(t * 3.0, 1.0)) * u * 3.0f;
                ui.fill({cx - u * 0.06f, sy, u * 0.12f, u * 0.5f}, th.title);
            }
            for (int k = 0; k < 3; ++k)
                ui.fill({cx + (float(k) - 1.0f) * u * 2.6f - u * 0.6f, r.y + r.h - u * 3.0f, u * 1.2f, u * 0.6f}, dim);
            return;
        }
        if (std::string_view(g.id) == "pacman") {
            // A corner of a maze with its rows of dots and a big one.
            const float lw = std::max(2.0f, u * 0.22f);
            const float x0 = r.x + u * 1.0f, x1 = r.x + r.w - u * 1.0f, y0 = r.y + u * 1.0f, y1 = r.y + r.h - u * 1.0f;
            ui.fill({x0, y0, x1 - x0, lw}, dim);
            ui.fill({x0, y1 - lw, x1 - x0, lw}, dim);
            ui.fill({x0, y0, lw, y1 - y0}, dim);
            ui.fill({x1 - lw, y0, lw, y1 - y0}, dim);
            ui.fill({cx - u * 1.6f, cy - u * 0.9f, u * 3.2f, lw}, dim);
            ui.fill({cx - u * 1.6f, cy + u * 0.9f, u * 3.2f, lw}, dim);
            const int eaten = lit ? int(std::fmod(t * 4.0, 8.0)) : -1;
            for (int k = 0; k < 7; ++k) {
                if (k <= eaten) continue;
                const float dx = x0 + u * 1.0f + float(k) * (x1 - x0 - u * 2.0f) / 6.0f;
                ui.circle(dx, y0 + u * 1.0f, u * 0.16f, c);
                ui.circle(dx, y1 - u * 1.0f, u * 0.16f, c);
            }
            const float pulse = lit ? 0.75f + 0.25f * float(std::sin(t * 6.0)) : 0.85f;
            ui.circle(x0 + u * 1.0f, cy, u * 0.42f * pulse, c);
            ui.circle(x1 - u * 1.0f, cy, u * 0.42f * pulse, c);
            return;
        }
        if (std::string_view(g.id) == "galaxian") {
            // A swarm of winged arrows over a few stars, one of them peeling
            // off in a dive, and a ship firing up from the bottom.
            auto wing = [&](float x, float y, float s, ae::Color col) {
                ui.triangle({x - s, y - s * 0.35f}, {x, y + s * 0.45f}, {x - s * 0.25f, y - s * 0.1f}, col);
                ui.triangle({x + s, y - s * 0.35f}, {x, y + s * 0.45f}, {x + s * 0.25f, y - s * 0.1f}, col);
                ui.fill({x - s * 0.12f, y - s * 0.4f, s * 0.24f, s * 0.7f}, col);
            };
            for (int k = 0; k < 9; ++k) {
                const float sx = r.x + r.w * float((k * 37 + 11) % 97) / 97.0f;
                const float sy = r.y + r.h * float((k * 53 + 29) % 89) / 89.0f;
                const float drift = lit ? float(std::fmod(t * 0.08 + k * 0.11, 1.0)) * r.h : 0.0f;
                const float y = r.y + std::fmod(sy - r.y + drift, r.h);
                ui.fill({sx, y, std::max(1.5f, u * 0.08f), std::max(1.5f, u * 0.08f)}, dim);
            }
            const float sway = lit ? float(std::sin(t * 1.6)) * u * 0.4f : 0.0f;
            const float s = u * 0.42f;
            for (int row = 0; row < 3; ++row) {
                const int count = 3 + row * 2;
                for (int col = 0; col < count; ++col) {
                    const float x = cx + sway + (float(col) - float(count - 1) / 2.0f) * u * 1.1f;
                    const float y = r.y + u * (1.5f + float(row) * 1.05f);
                    if (row == 2 && col == count - 1 && lit) continue; // the one diving
                    wing(x, y, s, row == 0 ? c : c.alpha(0.8f));
                }
            }
            if (lit) {
                // The diver: leaves the right of the last row on a loop down.
                const float p = float(std::fmod(t * 0.5, 1.0));
                const float x0 = cx + sway + 2.0f * u * 1.1f, y0 = r.y + u * 3.6f;
                const float x = x0 + float(std::sin(p * 3.1416f * 1.5f)) * u * 1.6f;
                const float y = y0 + p * (r.h - u * 4.5f);
                wing(x, y, s, th.title);
            }
            const float shipx = cx + (lit ? float(std::sin(t * 1.1)) * u * 1.5f : 0.0f);
            const float base = r.y + r.h - u * 0.9f;
            ui.triangle({shipx - u * 0.6f, base}, {shipx + u * 0.6f, base}, {shipx, base - u * 0.9f}, c);
            ui.fill({shipx - u * 0.06f, base - u * 1.15f, u * 0.12f, u * 0.3f}, c);
            if (lit) {
                const float sy = base - u * 1.4f - float(std::fmod(t * 2.5, 1.0)) * u * 3.5f;
                ui.fill({shipx - u * 0.05f, sy, u * 0.1f, u * 0.4f}, th.title);
            }
            return;
        }
        if (std::string_view(g.id) == "galaga") {
            // A big winged boss at the top casting a widening beam of bands
            // down towards a fighter, two smaller wings at its sides.
            auto boss = [&](float x, float y, float s, ae::Color col) {
                ui.triangle({x - s * 1.3f, y - s * 0.2f}, {x - s * 0.2f, y + s * 0.5f}, {x - s * 0.3f, y - s * 0.6f}, col);
                ui.triangle({x + s * 1.3f, y - s * 0.2f}, {x + s * 0.2f, y + s * 0.5f}, {x + s * 0.3f, y - s * 0.6f}, col);
                ui.circle(x, y, s * 0.45f, col);
            };
            const float top = r.y + u * 1.6f;
            boss(cx, top, u * 0.8f, c);
            const float sway = lit ? float(std::sin(t * 2.0)) * u * 0.3f : 0.0f;
            boss(cx - u * 3.0f + sway, top + u * 0.4f, u * 0.5f, c.alpha(0.75f));
            boss(cx + u * 3.0f - sway, top + u * 0.4f, u * 0.5f, c.alpha(0.75f));
            const float beam0 = top + u * 0.9f, beam1 = r.y + r.h - u * 2.2f;
            const float phase = lit ? float(std::fmod(t * 1.2, 1.0)) : 0.0f;
            for (int k = 0; k < 5; ++k) {
                const float p = std::fmod(float(k) / 5.0f + phase, 1.0f);
                const float y = beam0 + p * (beam1 - beam0);
                const float w = u * (0.6f + p * 2.6f);
                ui.fill({cx - w / 2, y, w, std::max(1.5f, u * 0.14f)}, th.title.alpha(0.35f + 0.5f * p));
            }
            const float base = r.y + r.h - u * 0.8f;
            ui.triangle({cx - u * 0.7f, base}, {cx + u * 0.7f, base}, {cx, base - u * 1.1f}, c);
            ui.fill({cx - u * 0.9f, base - u * 0.35f, u * 1.8f, u * 0.2f}, c);
            return;
        }
        if (std::string_view(g.id) == "berzerkf") {
            // A room of the maze: walls with a gap, a stick man firing at
            // two robots, and the bouncing smiley coming in at the door.
            const float lw = std::max(2.0f, u * 0.22f);
            const float x0 = r.x + u * 0.9f, x1 = r.x + r.w - u * 0.9f, y0 = r.y + u * 0.9f, y1 = r.y + r.h - u * 0.9f;
            const float gap = u * 1.6f;
            ui.fill({x0, y0, (x1 - x0 - gap) / 2, lw}, dim);
            ui.fill({x0 + (x1 - x0 + gap) / 2, y0, (x1 - x0 - gap) / 2, lw}, dim);
            ui.fill({x0, y1 - lw, x1 - x0, lw}, dim);
            ui.fill({x0, y0, lw, (y1 - y0 - gap) / 2}, dim);
            ui.fill({x0, y0 + (y1 - y0 + gap) / 2, lw, (y1 - y0 - gap) / 2}, dim);
            ui.fill({x1 - lw, y0, lw, y1 - y0}, dim);
            ui.fill({cx + u * 0.6f, y0, lw, (y1 - y0) * 0.45f}, dim);
            auto man = [&](float x, float y, float s, ae::Color col) {
                ui.circle(x, y - s * 1.1f, s * 0.28f, col);
                ui.fill({x - s * 0.1f, y - s * 0.8f, s * 0.2f, s * 0.9f}, col);
                ui.fill({x - s * 0.1f, y - s * 0.6f, s * 0.7f, s * 0.16f}, col); // the arm, firing right
                ui.fill({x - s * 0.35f, y + s * 0.1f, s * 0.16f, s * 0.6f}, col);
                ui.fill({x + s * 0.2f, y + s * 0.1f, s * 0.16f, s * 0.6f}, col);
            };
            auto robot = [&](float x, float y, float s, ae::Color col) {
                ui.fill({x - s * 0.35f, y - s * 1.2f, s * 0.7f, s * 0.45f}, col);
                ui.fill({x - s * 0.55f, y - s * 0.7f, s * 1.1f, s * 0.75f}, col);
                ui.fill({x - s * 0.4f, y + s * 0.05f, s * 0.22f, s * 0.6f}, col);
                ui.fill({x + s * 0.18f, y + s * 0.05f, s * 0.22f, s * 0.6f}, col);
            };
            const float s = u * 0.7f;
            const float mx = x0 + u * 2.2f, my = cy + u * 0.6f;
            man(mx, my, s, c);
            const float bob = lit ? float(std::sin(t * 5.0)) * u * 0.08f : 0.0f;
            robot(x1 - u * 2.0f, cy - u * 1.2f + bob, s, th.title);
            robot(x1 - u * 3.4f, y1 - u * 1.3f - bob, s, th.title.alpha(0.8f));
            if (lit) {
                const float p = float(std::fmod(t * 1.5, 1.0));
                const float sx = mx + s * 0.6f + p * (x1 - u * 2.6f - mx);
                ui.fill({sx, my - s * 0.55f, u * 0.6f, std::max(1.5f, u * 0.08f)}, th.title);
            }
            const float hop = lit ? std::abs(float(std::sin(t * 4.0))) * u * 0.9f : 0.0f;
            const float ox = x0 + u * 0.6f, oy = y1 - u * 1.2f - hop;
            ui.circle(ox, oy, u * 0.55f, c);
            ui.circle(ox - u * 0.18f, oy - u * 0.12f, u * 0.08f, ae::Color{0, 0, 0, 255});
            ui.circle(ox + u * 0.18f, oy - u * 0.12f, u * 0.08f, ae::Color{0, 0, 0, 255});
            return;
        }
        ui.ring(cx, cy, u * 2.5f, std::max(2.0f, u * 0.2f), c);
    }

    void draw_selector() {
        const ae::Theme& th = ui.th();
        const double t = seconds();
        const float W_ = layout.w, H_ = layout.h;
        const float m = ui.px(56);
        ui.logo(m, m * 0.7f, ui.px(600), t);
        float y = m * 0.7f + ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(30);
        ui.text_shadowed(ae::Font::Heading, m, y, ui.label(T("Choisis un jeu", "Pick a game")), th.title,
                         th.title_shadow, ui.px(th.shape.shadow_offset * 0.5f));
        y += ui.line_height(ae::Font::Heading) + ui.px(24);

        const auto& games = ae::game_catalogue();
        const int n = int(games.size());
        const float hint_h = ui.px(58), bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
        const float bottom = H_ - m * 0.5f - hint_h - ui.px(20) - bh - ui.px(30);
        const float gap = ui.px(36);
        const float avail_w = W_ - 2 * m;
        float cw = std::min(ui.px(440), (avail_w - gap * float(n - 1)) / float(n));
        float ch = std::min(bottom - y, cw * 1.22f);
        cw = std::min(cw, ch / 1.2f);
        const float total = float(n) * cw + float(n - 1) * gap;
        float cx = (W_ - total) / 2;
        for (int i = 0; i < n; ++i, cx += cw + gap) {
            const ae::GameEntry& g = games[size_t(i)];
            const SDL_FRect r{cx, y, cw, ch};
            const bool focus = sel_cursor == i && !confirm, hover = hover_item == kHitCard - i;
            const bool ready = g.available() && i < int(sel_roms.size()) && !sel_roms[size_t(i)].empty();
            const float cut = ui.px(th.shape.panel_corner);
            if (focus) {
                if (th.decor.focus == ae::FocusMark::Glow && th.shape.glow > 0.0f) {
                    const float glow = ui.px(th.shape.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
                    ui.shape_outline({r.x - glow, r.y - glow, r.w + 2 * glow, r.h + 2 * glow}, th.focus_glow, glow, 0.0f,
                                     cut > 0.0f ? cut + glow * 0.41f : 0.0f);
                }
                ui.shape_fill(r, th.focus_top.alpha(0.55f), th.focus_bottom.alpha(0.55f), 0.0f, cut);
                ui.box(r, ae::Color{0, 0, 0, 0}, th.focus_border, std::max(2.0f, ui.px(3)));
            } else {
                ui.box(r, th.panel, hover ? th.hover_border : th.panel_border, std::max(1.0f, ui.px(th.shape.border)));
            }
            const float inset = ui.px(26);
            const SDL_FRect em{r.x + inset, r.y + inset, r.w - 2 * inset, r.h * 0.5f};
            ui.fill(em, ae::Color{0, 0, 0, 120});
            draw_game_emblem(*g.info, em, focus || hover, t);
            float ty = em.y + em.h + ui.px(18);
            const ae::Color tc = focus ? th.focus_text : th.title;
            const std::string title = ui.label(g.info->title);
            const ae::Font tf = ui.measure(ae::Font::Title, title).x <= r.w - 2 * inset ? ae::Font::Title : ae::Font::Heading;
            ui.text(tf, r.x + r.w / 2, ty, title, tc, ae::Align::Center);
            ty += ui.line_height(tf) + ui.px(4);
            ui.text(ae::Font::Body, r.x + r.w / 2, ty, std::string(g.info->maker) + " · " + std::to_string(g.info->year),
                    focus ? th.focus_text.alpha(0.8f) : th.muted, ae::Align::Center);
            ty += ui.line_height(ae::Font::Body) + ui.px(10);
            std::string status;
            ae::Color sc = focus ? th.focus_text.alpha(0.8f) : th.muted;
            if (!g.available()) status = T("Bientôt", "Coming soon");
            else if (ready) { status = T("Prêt à jouer", "Ready to play"); sc = th.success; }
            else { status = std::string(T("ROM manquante : ", "Missing ROM: ")) + g.rom_names.front() + ".zip"; sc = th.danger; }
            ui.text(ae::Font::Small, r.x + r.w / 2, ty, ui.label(status), sc, ae::Align::Center);
            hits.push_back({r, kHitCard - i});
        }

        // The buttons, under the cards.
        const char* labels[3] = {T("Ouvrir une ROM", "Open a ROM"), T("Dossier roms", "roms folder"), T("Quitter", "Quit")};
        const float bw = std::min(ui.px(340), (avail_w - 2 * ui.px(20)) / 3);
        float bx = (W_ - 3 * bw - 2 * ui.px(20)) / 2;
        const float by = y + ch + ui.px(30);
        for (int k = 0; k < 3; ++k, bx += bw + ui.px(20)) {
            const SDL_FRect br{bx, by, bw, bh};
            ae::Ui::ButtonState st;
            st.focused = sel_cursor == n + k && !confirm;
            st.hovered = hover_item == kHitSelButton - k;
            ui.button(br, labels[k], "", ae::Glyph{}, st, t);
            hits.push_back({br, kHitSelButton - k});
        }

        const float hx = m, hw = W_ - 2 * m, hy = H_ - m * 0.5f - hint_h;
        if (confirm) {
            const float dw = std::min(ui.px(700), W_ - 2 * m);
            ui.fill({0, 0, W_, H_}, th.backdrop_edge.with_alpha(160));
            draw_confirm((W_ - dw) / 2, H_ * 0.35f, dw);
        }
        draw_toast((W_ - std::min(ui.px(760), hw)) / 2, hy - ui.px(10), std::min(ui.px(760), hw));
        draw_hint_bar(hx, hy, hw, hint_h);
    }

    // ------------------------------------------------------------ menu

    // A game is being played (or being started): the menu opens on Pause.
    bool game_in_progress() const { return rom_loaded && (game_running() || launcher.busy()); }
    Page root_page() const { return game_in_progress() ? Page::Pause : Page::Home; }
    void open_menu(Page p = Page::Home) {
        in_menu = true;
        confirm.reset();
        about.reset();
        stack = {root_page()};
        if (p != Page::Home && p != stack.front()) stack.push_back(p);
        auto& page = pages[size_t(stack.back())];
        page.cursor = first_enabled(page, 0, 1);
        page.scroll = 0;
        audio.pause(true);
    }
    void close_menu() {
        if (!game_started) return; // nothing to go back to
        in_menu = false;
        stack.clear();
        confirm.reset();
        about.reset();
        capture_key_for.reset();
        capture_button_for.reset();
        capture_joy_for.reset();
        // The menu is the pause: leaving it resumes the game, whatever paused it.
        paused = false;
        audio.pause(false);
        // A start button still held from closing the menu does not start a game.
        start1_was_held = start2_was_held = true;
        // Nor does the button that picked Continue fire a shot.
        fire_blocked = true;
        save_settings();
    }
    void push_page(Page p) {
        stack.push_back(p);
        auto& page = pages[size_t(p)];
        page.cursor = first_enabled(page, 0, 1);
        if (p == Page::Scores) page.cursor = int(page.items.size()) - 1; // "Back", not "Clear"
        if (p == Page::Language) page.cursor = settings.language;
        if (p == Page::GameLanguage) page.cursor = settings.game_language;
        page.scroll = 0;
        beep(UiSound::Select);
    }
    void back() {
        if (about) {
            close_about();
            return;
        }
        if (confirm) {
            confirm.reset();
            beep(UiSound::Back);
            return;
        }
        if (capture_key_for || capture_button_for || capture_joy_for) {
            capture_key_for.reset();
            capture_button_for.reset();
            capture_joy_for.reset();
            return;
        }
        save_settings();
        if (stack.size() > 1) {
            stack.pop_back();
            beep(UiSound::Back);
        } else if (game_started) {
            close_menu();
            beep(UiSound::Back);
        }
    }
    void ask(const std::string& question, std::function<void()> yes) {
        confirm = Confirm{question, std::move(yes), 1};
        beep(UiSound::Toggle);
    }

    // The About window opens over the menu (opened first when needed), on Close.
    void open_about() {
        if (initials_active()) return;
        if (!in_menu) open_menu();
        confirm.reset();
        capture_key_for.reset();
        capture_button_for.reset();
        capture_joy_for.reset();
        about = about_button = 3;
        beep(UiSound::Select);
    }
    void close_about() {
        about.reset();
        beep(UiSound::Back);
    }
    // Up: the photo. Down: back to the buttons. Left / right: along the buttons.
    void about_move(int vertical, int horizontal) {
        int c = *about;
        if (vertical < 0) c = 0;
        else if (vertical > 0 && c == 0) c = about_button;
        else if (horizontal != 0) c = c == 0 ? (horizontal > 0 ? 1 : 0) : 1 + ((c - 1 + horizontal) % 3 + 3) % 3;
        if (c == *about) return;
        about = c;
        if (c > 0) about_button = c;
        beep(UiSound::Move);
    }
    void about_activate() {
        switch (*about) {
        case 0: case 1: open_link(kAuthorUrl); break;
        case 2: open_link(kProjectUrl); break;
        default: close_about(); break;
        }
    }
    // Opens a web page in the browser (only logged when driven by a test script).
    void open_link(const char* url) {
        beep(UiSound::Select);
        if (SDL_getenv("AE_TEST_INPUT")) {
            SDL_Log("OPEN_URL %s", url);
            return;
        }
        if (!SDL_OpenURL(url)) notify(T("Impossible d'ouvrir le lien", "Cannot open the link"));
    }

    static int first_enabled(const MenuPage& p, int from, int dir) {
        int n = int(p.items.size());
        for (int i = 0; i < n; ++i) {
            int idx = ((from + dir * i) % n + n) % n;
            if (p.items[size_t(idx)].is_enabled()) return idx;
        }
        return 0;
    }
    MenuPage& current_page() { return pages[size_t(stack.back())]; }

    void menu_move(int dir) {
        if (about) {
            about_move(dir, 0);
            return;
        }
        if (confirm) {
            confirm->choice = 1 - confirm->choice;
            beep(UiSound::Move);
            return;
        }
        auto& p = current_page();
        int c = p.columns > 1 ? grid_step(p, dir, 0) : first_enabled(p, p.cursor + dir, dir);
        if (c != p.cursor) beep(UiSound::Move);
        p.cursor = c;
    }
    // Grid pages (languages): up and down by row, left and right by column.
    // The last line (Back) spans the width, below the grid.
    static int grid_step(const MenuPage& p, int vertical, int horizontal) {
        const int count = int(p.items.size()) - 1, cols = p.columns, from = p.cursor;
        if (horizontal != 0) {
            if (from >= count) return from;
            const int col = from % cols, other = from + horizontal;
            if (col + horizontal < 0 || col + horizontal >= cols || other >= count) return from;
            return other;
        }
        if (from >= count) { // on Back
            if (vertical > 0) return 0;
            const int last_row = (count - 1) / cols * cols;
            return last_row;
        }
        const int next = from + vertical * cols;
        if (next >= count) return count;
        if (next < 0) return count; // wraps to Back, as the list does
        return next;
    }
    // L1 / R1, Page Up / Down: five rows at once, stopping at the ends.
    void menu_jump(int dir) {
        if (confirm || about) return;
        auto& p = current_page();
        int c = p.cursor;
        for (int moved = 0, i = p.cursor + dir; i >= 0 && i < int(p.items.size()) && moved < 5; i += dir)
            if (p.items[size_t(i)].is_enabled()) {
                c = i;
                ++moved;
            }
        if (c != p.cursor) beep(UiSound::Move);
        p.cursor = c;
    }
    void menu_adjust(int dir) {
        if (about) {
            about_move(0, dir);
            return;
        }
        if (confirm) {
            confirm->choice = dir < 0 ? 0 : 1;
            beep(UiSound::Move);
            return;
        }
        if (current_page().columns > 1) {
            auto& p = current_page();
            const int c = grid_step(p, 0, dir);
            if (c != p.cursor) beep(UiSound::Move);
            p.cursor = c;
            return;
        }
        auto& item = current_page().items[size_t(current_page().cursor)];
        if (item.is_enabled() && item.adjust) {
            item.adjust(dir);
            beep(UiSound::Toggle);
        }
    }
    void menu_activate() {
        if (about) {
            about_activate();
            return;
        }
        if (confirm) {
            Confirm c = *confirm;
            confirm.reset();
            if (c.choice == 0) {
                beep(UiSound::Select);
                c.yes();
            } else {
                beep(UiSound::Back);
            }
            return;
        }
        auto& item = current_page().items[size_t(current_page().cursor)];
        if (!item.is_enabled()) {
            beep(UiSound::Error);
            return;
        }
        if (item.activate) {
            item.activate();
        } else if (item.adjust) {
            item.adjust(1);
            beep(UiSound::Toggle);
        }
    }

    std::string on_off(bool v) const { return v ? T("Oui", "On") : T("Non", "Off"); }
    // A 0..10 level: "Non" at 0.
    std::string level_text(int v) const { return v == 0 ? std::string(T("Non", "Off")) : std::to_string(v) + " / 10"; }
    std::string profile_name(int p) const {
        return p == ae::ProfileOriginal ? T("Original", "Original")
               : p == ae::ProfileEnhanced ? T("Enhanced", "Enhanced")
                                          : T("Personnalisé", "Custom");
    }
    // Custom (ProfileManual) starts from the values of the profile it leaves.
    void set_profile(int p) {
        settings.profile = p;
        settings.apply_profile();
        if (rom_loaded) upload_frame();
    }
    // One of the settings a profile decides was changed by hand: the profile
    // becomes Custom unless the values still are the profile's.
    void profile_touched() {
        if (rom_loaded) upload_frame();
        if (settings.profile == ae::ProfileManual) return;
        if (!settings.profile_matches()) settings.profile = ae::ProfileManual;
    }
    MenuItem load_state_item() {
        return {fixed(T("Charger l'état", "Load state")), nullptr,
                [this] {
                    if (load_state_now()) close_menu();
                },
                nullptr, [this] { return rom_loaded && slot_used(); }, nullptr};
    }
    MenuItem slot_item() {
        return {fixed(T("Emplacement", "Slot")),
                [this] { return std::to_string(settings.state_slot) + (slot_used() ? "" : T(" (vide)", " (empty)")); },
                nullptr,
                [this](int dir) { settings.state_slot = (settings.state_slot - 1 + dir + 9) % 9 + 1; },
                [this] { return rom_loaded; }, nullptr};
    }
    // Leaves the game for the home menu; "Resume last game" brings it back.
    void abandon_game() {
        autosave();
        apply_settings_to_machine();
        apply_cabinet_rules(); // the game reads its DIP switches while it boots
        board->reset();
        skip_boot();
        motion.reset();
        pac_motion.reset();
        gal_motion.reset();
        galaga_motion.reset();
        bz_fx.reset();
        rewind.clear();
        audio.synth.reset();
        last_port3 = 0;
        pac_watch.reset();
        gal_watch.reset();
        galaga_watch.reset();
        ast_watch.reset();
        lander_watch.reset();
        launcher.cancel();
        game_over.reset(*board);
        pending_entries.clear();
        stack = {Page::Home};
        auto& page = pages[size_t(Page::Home)];
        page.cursor = first_enabled(page, 0, 1);
        page.scroll = 0;
    }
    static std::function<std::string()> fixed(std::string s) {
        return [s = std::move(s)] { return s; };
    }
    std::string joy_role_name(ae::JoyRole r) const {
        switch (r) {
        case ae::JoyRole::Fire: return T("Tir / Valider", "Fire / Select");
        case ae::JoyRole::Start1: return T("1 joueur", "1 player");
        case ae::JoyRole::Start2: return T("2 joueurs", "2 players");
        case ae::JoyRole::Back: return T("Retour / Menu", "Back / Menu");
        case ae::JoyRole::Menu: return T("Pause / Menu", "Pause / Menu");
        default: return "?";
        }
    }
    std::string pad_name() const {
        const char* n = pad ? SDL_GetGamepadName(pad) : nullptr;
        return n ? n : "?";
    }
    std::string joy_name() const {
        const char* n = joy ? SDL_GetJoystickName(joy) : nullptr;
        return n ? n : "?";
    }
    // The actions the game's cabinet has, in the order of the Controls page.
    // The coin is never listed: credits are handled by the launcher.
    std::vector<int> game_actions() const {
        using A = ae::Action;
        std::vector<A> v = {A::Left, A::Right};
        if (info().four_way) v.insert(v.end(), {A::Up, A::Down});
        if (info().has_button(0)) v.push_back(A::Fire);
        if (info().has_button(1)) v.push_back(A::Thrust);
        if (info().has_button(2)) v.push_back(A::Shield);
        v.push_back(A::Start1);
        v.push_back(A::Start2);
        std::vector<int> out;
        for (A a : v) out.push_back(int(a));
        return out;
    }
    std::string action_name(ae::Action a) const {
        switch (a) {
        case ae::Action::Left: return T("Gauche", "Left");
        case ae::Action::Right: return T("Droite", "Right");
        case ae::Action::Fire: return T("Tir", "Fire");
        case ae::Action::Coin: return T("Crédit", "Coin");
        case ae::Action::Start1: return info().one_player ? T("Partie", "Game") : T("Partie 1 joueur", "1 player game");
        case ae::Action::Start2:
            return info().missions_select() ? T("Choix de la mission", "Mission select") : T("Partie 2 joueurs", "2 player game");
        case ae::Action::Up: return T("Haut", "Up");
        case ae::Action::Down: return T("Bas", "Down");
        case ae::Action::Thrust: return T("Poussée", "Thrust");
        case ae::Action::Shield: return llander() ? T("Abandon", "Abort") : T("Bouclier", "Shield");
        default: return "?";
        }
    }

    void quit_requested() {
        if (game_in_progress())
            ask(T("Quitter ? La partie en cours sera gardée pour « Reprendre ».",
                  "Quit? The current game is kept for \"Resume\"."),
                [this] { running = false; });
        else
            running = false;
    }

    // Labels are rebuilt when the language changes (see rebuild_pending).
    void build_menus() {
        auto back_item = [this] {
            return MenuItem{fixed(T("Retour", "Back")), nullptr, [this] { back(); }, nullptr, nullptr, nullptr};
        };
        // Options > About opens the About window, over the menu.
        auto about_item = [this] {
            return MenuItem{fixed(T("À propos", "About")), nullptr, [this] { open_about(); }, nullptr, nullptr, nullptr};
        };
        // Options > Game: marks a setting of Space Invaders alone (profile,
        // motion, cabinet rules), left out of the page for the other games.
        auto invaders_only = [](MenuItem m) {
            m.invaders_only = true;
            return m;
        };
        auto explosions_only = [](MenuItem m) {
            m.explosions_only = true;
            return m;
        };
        auto pacman_only = [](MenuItem m) {
            m.pacman_only = true;
            return m;
        };
        auto galaxian_only = [](MenuItem m) {
            m.galaxian_only = true;
            return m;
        };
        auto sky_only = [](MenuItem m) {
            m.sky_only = true;
            return m;
        };
        auto galaga_only = [](MenuItem m) {
            m.galaga_only = true;
            return m;
        };
        auto berzerk_only = [](MenuItem m) {
            m.berzerk_only = true;
            return m;
        };
        auto astdelux_only = [](MenuItem m) {
            m.astdelux_only = true;
            return m;
        };
        auto vector_fx_only = [](MenuItem m) {
            m.vector_fx_only = true;
            return m;
        };
        auto llander_only = [](MenuItem m) {
            m.llander_only = true;
            return m;
        };
        auto raster_only = [](MenuItem m) {
            m.raster_only = true;
            return m;
        };
        auto vector_only = [](MenuItem m) {
            m.vector_only = true;
            return m;
        };
        auto poses_only = [](MenuItem m) {
            m.poses_only = true;
            return m;
        };
        auto motion_only = [](MenuItem m) {
            m.motion_only = true;
            return m;
        };
        auto sub = [this](const char* fr, const char* en, Page p) {
            MenuItem m{fixed(T(fr, en)), nullptr, [this, p] { push_page(p); }, nullptr, nullptr, nullptr};
            m.submenu = true;
            return m;
        };
        // Interface > Language: the current language with its flag, opens the list.
        auto language_item = [this] {
            MenuItem m{fixed(T("Langue", "Language")),
                       [this] { return std::string(ae::kLanguages[settings.language].name); },
                       [this] { push_page(Page::Language); }, nullptr, nullptr, nullptr};
            m.submenu = true;
            m.value_flag = [this] { return std::string(ae::kLanguages[settings.language].id); };
            return m;
        };

        // Main menu, when no game is in progress.
        auto& m = pages[size_t(Page::Home)];
        m.title = T("Accueil", "Home");
        m.items.clear();
        if (!rom_loaded) {
            MenuItem rom_item = sub("Charger une ROM", "Load a ROM", Page::Rom);
            m.items.push_back(rom_item);
        }
        if (info().mission_select) {
            // Lunar Lander: the cabinet's four missions, from the easiest.
            const std::string names[4] = {T("Mission Entraînement", "Training mission"), T("Mission Cadet", "Cadet mission"),
                                          T("Mission Prime", "Prime mission"), T("Mission Commandant", "Command mission")};
            for (int k = 0; k < 4; ++k)
                m.items.push_back({fixed(names[k]), nullptr, [this, k] { launch_from_menu(1, k); }, nullptr,
                                   [this] { return rom_loaded; }, nullptr});
        } else if (info().one_player) {
            m.items.push_back({fixed(T("Jouer", "Play")), nullptr, [this] { launch_from_menu(1); }, nullptr,
                               [this] { return rom_loaded; }, nullptr});
        } else {
            m.items.insert(m.items.end(), {
                {fixed(T("1 joueur", "1 player")), nullptr, [this] { launch_from_menu(1); }, nullptr,
                 [this] { return rom_loaded; }, nullptr},
                {fixed(T("2 joueurs", "2 players")), nullptr, [this] { launch_from_menu(2); }, nullptr,
                 [this] { return rom_loaded; }, nullptr},
            });
        }
        m.items.insert(m.items.end(), {
            {fixed(T("Reprendre la dernière partie", "Resume last game")), nullptr,
             [this] {
                 if (load_state_from(autosave_path())) {
                     beep(UiSound::Select);
                     close_menu();
                 } else {
                     notify(T("Pas de partie à reprendre", "No game to resume"));
                     beep(UiSound::Error);
                 }
             },
             nullptr, [this] { std::error_code ec; return rom_loaded && fs::exists(autosave_path(), ec); }, nullptr},
            load_state_item(),
            slot_item(),
            sub("Meilleurs scores", "Best scores", Page::Scores),
            {fixed(T("Changer de jeu", "Change game")), nullptr, [this] { change_game_from_menu(); }, nullptr, nullptr,
             nullptr},
            sub("Options", "Options", Page::Options),
            {fixed(T("Quitter", "Quit")), nullptr, [this] { quit_requested(); }, nullptr, nullptr, nullptr},
        });
        m.note = [this] {
            if (!rom_loaded) return std::string(T("Aucune ROM chargée", "No ROM loaded"));
            return std::string();
        };

        // Pause menu, opened during a game.
        auto& pa = pages[size_t(Page::Pause)];
        pa.title = T("Pause", "Pause");
        pa.items = {
            {fixed(T("Continuer", "Continue")), nullptr,
             [this] {
                 beep(UiSound::Select);
                 close_menu();
             },
             nullptr, nullptr, nullptr},
            {fixed(T("Recommencer…", "Restart…")), nullptr,
             [this] { ask(T("Recommencer la partie depuis le début ?", "Restart the game from the beginning?"),
                          [this] { launch(last_players); }); },
             nullptr, nullptr, nullptr},
            {fixed(T("Sauver l'état", "Save state")), nullptr, [this] { save_state_now(); }, nullptr, nullptr, nullptr},
            load_state_item(),
            slot_item(),
            sub("Options", "Options", Page::Options),
            {fixed(T("Changer de jeu…", "Change game…")), nullptr, [this] { change_game_from_menu(); }, nullptr, nullptr,
             nullptr},
            {fixed(T("Abandonner la partie…", "Abandon the game…")), nullptr,
             [this] {
                 ask(T("Abandonner la partie ? Tu pourras la reprendre depuis l'accueil.",
                       "Abandon the game? You can resume it from the home menu."),
                     [this] { abandon_game(); });
             },
             nullptr, nullptr, nullptr},
            {fixed(T("Quitter…", "Quit…")), nullptr, [this] { quit_requested(); }, nullptr, nullptr, nullptr},
        };
        pa.note = nullptr;

        auto& o = pages[size_t(Page::Options)];
        o.title = T("Options", "Options");
        o.items = {
            sub("Jeu", "Game", Page::Game),
            sub("Image", "Picture", Page::Picture),
            sub("Son", "Sound", Page::Sound),
            sub("Commandes", "Controls", Page::Controls),
            sub("Interface", "Interface", Page::Interface),
            sub("Avancé", "Advanced", Page::Advanced),
            about_item(),
            back_item(),
        };

        // Game: the profile with the five settings it decides, then the cabinet's rules.
        auto& g = pages[size_t(Page::Game)];
        g.title = T("Jeu", "Game");
        g.items = {
            invaders_only(group_header(T("Version du jeu", "Game version"))),
            // Every game, each with its own profile (kept per game in settings.ini).
            {fixed(T("Profil", "Profile")), [this] { return profile_name(settings.profile); }, nullptr,
             [this](int dir) { set_profile((settings.profile + (dir < 0 ? 2 : 1)) % 3); }, nullptr, nullptr},
            // Space Invaders' sprites glide between their steps, Pac-Man's and Galaxian's between two frames.
            motion_only({fixed(T("Mouvements fluides", "Smooth motion")), [this] { return on_off(settings.smooth_motion); },
             nullptr,
             [this](int) {
                 settings.smooth_motion = !settings.smooth_motion;
                 profile_touched();
             },
             nullptr, nullptr}),
            // The invaders and their shots; Pac-Man's death.
            poses_only({fixed(T("Poses intermédiaires", "In-between poses")), [this] { return on_off(settings.invader_poses); },
             nullptr,
             [this](int) {
                 settings.invader_poses = !settings.invader_poses;
                 profile_touched();
             },
             [this] { return settings.smooth_motion; }, nullptr}),
            explosions_only({fixed(T("Explosions animées", "Animated explosions")),
             [this] { return on_off(settings.invader_explosions); }, nullptr,
             [this](int) {
                 settings.invader_explosions = !settings.invader_explosions;
                 profile_touched();
             },
             [this] { return settings.smooth_motion; }, nullptr}),
            // Asteroids Deluxe's shield: a pulsing halo (profile), its energy beside the game.
            astdelux_only({fixed(T("Halo du bouclier", "Shield halo")), [this] { return on_off(settings.ast_halo); }, nullptr,
             [this](int) {
                 settings.ast_halo = !settings.ast_halo;
                 profile_touched();
             },
             nullptr, nullptr}),
            vector_fx_only({fixed(T("Couleurs", "Colours")),
             [this] { return std::string(settings.ast_colors ? T("Enhanced", "Enhanced") : T("Blanc original", "Original white")); },
             nullptr,
             [this](int) {
                 settings.ast_colors = !settings.ast_colors;
                 profile_touched();
             },
             nullptr, nullptr}),
            vector_fx_only({fixed(T("Flamme du réacteur", "Thrust flame")),
             [this] { return std::string(settings.ast_flame ? T("Vivante", "Lively") : T("Originale", "Original")); }, nullptr,
             [this](int) {
                 settings.ast_flame = !settings.ast_flame;
                 profile_touched();
             },
             nullptr, nullptr}),
            astdelux_only({fixed(T("Jauge du bouclier", "Shield gauge")), [this] { return on_off(settings.ast_gauge); },
             nullptr, [this](int) { settings.ast_gauge = !settings.ast_gauge; }, nullptr, nullptr}),
            // Lunar Lander: a starry sky, the landing sites lit (profile), the low fuel alert.
            llander_only({fixed(T("Ciel étoilé", "Starry sky")), [this] { return on_off(settings.ll_stars); }, nullptr,
             [this](int) {
                 settings.ll_stars = !settings.ll_stars;
                 profile_touched();
             },
             nullptr, nullptr}),
            llander_only({fixed(T("Zones d'atterrissage", "Landing sites")),
             [this] { return std::string(settings.ll_pads ? T("Éclairées", "Lit") : T("Originales", "Original")); }, nullptr,
             [this](int) {
                 settings.ll_pads = !settings.ll_pads;
                 profile_touched();
             },
             nullptr, nullptr}),
            llander_only({fixed(T("Alerte carburant", "Low fuel alert")), [this] { return on_off(settings.ll_fuel_alert); },
             nullptr, [this](int) { settings.ll_fuel_alert = !settings.ll_fuel_alert; }, nullptr, nullptr}),
            raster_only({fixed(T("Lissage des pixels", "Pixel smoothing")),
             [this] {
                 static const char* const fr[] = {"Non", "Scale2x", "Scale3x", "Scale4x"};
                 static const char* const en[] = {"Off", "Scale2x", "Scale3x", "Scale4x"};
                 const int level = settings.smoothing < 0 || settings.smoothing > 3 ? 0 : settings.smoothing;
                 return std::string(T(fr[level], en[level]));
             },
             nullptr,
             [this](int dir) {
                 settings.smoothing = (settings.smoothing + (dir < 0 ? 3 : 1)) % 4;
                 profile_touched();
             },
             nullptr, nullptr}),
            // Vector games: the light around the lines, as the tube's phosphor spreads it.
            vector_only({fixed(T("Halo des lignes", "Line glow")),
             [this] { return level_text(settings.vector_glow); }, nullptr,
             [this](int dir) {
                 settings.vector_glow = std::clamp(settings.vector_glow + dir, 0, 10);
                 profile_touched();
                 if (board->vectors()) upload_frame();
             },
             nullptr, nullptr}),
            {fixed(T("Rémanence", "Afterglow")),
             [this] { return level_text(settings.persistence); }, nullptr,
             [this](int dir) {
                 settings.persistence = std::clamp(settings.persistence + dir, 0, 10);
                 profile_touched();
             },
             nullptr, nullptr},
            // Galaxian, Galaga: the board's stars, or a parallax sky in the style of Swarm Attack.
            sky_only({fixed(T("Fond étoilé", "Star field")),
             [this] { return std::string(settings.gal_stars ? T("Parallaxe", "Parallax") : T("Original", "Original")); },
             nullptr,
             [this](int) {
                 settings.gal_stars = !settings.gal_stars;
                 profile_touched();
             },
             nullptr, nullptr}),
            // Galaga: the beam's glow, the shots' trails, the rising scores, the
            // docking flash, the texts fading in and out (profile).
            galaga_only({fixed(T("Effets lumineux", "Light effects")), [this] { return on_off(settings.gal_fx); }, nullptr,
             [this](int) {
                 settings.gal_fx = !settings.gal_fx;
                 profile_touched();
             },
             nullptr, nullptr}),
            // Berzerk: the speech chip as it is, or filtered to a clearer voice.
            berzerk_only({fixed(T("Voix", "Voice")),
             [this] { return std::string(settings.bz_voice ? T("Plus claire", "Clearer") : T("Originale", "Original")); },
             nullptr, [this](int) { settings.bz_voice = !settings.bz_voice; }, nullptr, nullptr}),
            // Berzerk: the room gliding out at an even pace and the rooms
            // fading in and out (profile), the robots counted beside the game.
            berzerk_only({fixed(T("Changement de salle", "Room change")),
             [this] { return std::string(settings.bz_rooms ? T("Fluide", "Smooth") : T("Original", "Original")); },
             nullptr,
             [this](int) {
                 settings.bz_rooms = !settings.bz_rooms;
                 profile_touched();
             },
             nullptr, nullptr}),
            berzerk_only({fixed(T("Compteur de robots", "Robot counter")), [this] { return on_off(settings.bz_counter); },
             nullptr, [this](int) { settings.bz_counter = !settings.bz_counter; }, nullptr, nullptr}),
            // The texts the game prints itself (GAME OVER...), in a language of their own.
            [this] {
                MenuItem m{fixed(T("Langue du jeu", "Game language")),
                           [this] { return std::string(ae::kLanguages[settings.game_language].name); },
                           [this] { push_page(Page::GameLanguage); }, nullptr, nullptr, nullptr};
                m.submenu = true;
                m.value_flag = [this] { return std::string(ae::kLanguages[settings.game_language].id); };
                return m;
            }(),
            group_header(T("Retour arrière et avance rapide", "Rewind and fast forward")),
            {fixed(T("Retour arrière", "Rewind")),
             [this] { return settings.rewind_seconds ? std::to_string(settings.rewind_seconds) + " s" : on_off(false); },
             nullptr,
             [this](int dir) {
                 static const int steps[] = {0, 10, 20, 30, 60};
                 int i = 0;
                 while (i < 4 && steps[i] != settings.rewind_seconds) ++i;
                 settings.rewind_seconds = steps[(i + (dir < 0 ? 4 : 1)) % 5];
             },
             nullptr, nullptr},
            {fixed(T("Avance rapide", "Fast forward")),
             [this] { return "x" + std::to_string(settings.fast_forward); }, nullptr,
             [this](int dir) {
                 static const int steps[] = {2, 3, 4, 8};
                 int i = 0;
                 while (i < 3 && steps[i] != settings.fast_forward) ++i;
                 settings.fast_forward = steps[(i + (dir < 0 ? 3 : 1)) % 4];
             },
             nullptr, nullptr},
            invaders_only(group_header(T("Règles de la borne", "Cabinet rules"))),
            invaders_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.lives); }, nullptr,
             [this](int dir) { settings.lives = std::clamp(settings.lives + dir, 3, 6); }, nullptr, nullptr}),
            invaders_only({fixed(T("Vie bonus à", "Extra life at")),
             [this] { return std::string(settings.bonus_at_1000 ? "1000" : "1500"); }, nullptr,
             [this](int) { settings.bonus_at_1000 = !settings.bonus_at_1000; }, nullptr, nullptr}),
            pacman_only(group_header(T("Règles de la borne", "Cabinet rules"))),
            pacman_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.pac_lives); }, nullptr,
             [this](int dir) {
                 static const int steps[] = {1, 2, 3, 5};
                 int i = 0;
                 while (i < 3 && steps[i] != settings.pac_lives) ++i;
                 settings.pac_lives = steps[(i + (dir < 0 ? 3 : 1)) % 4];
             },
             nullptr, nullptr}),
            pacman_only({fixed(T("Vie bonus à", "Extra life at")),
             [this] {
                 return settings.pac_bonus == 0 ? std::string(T("Aucune", "None")) : std::to_string(settings.pac_bonus);
             },
             nullptr,
             [this](int dir) {
                 static const int steps[] = {10000, 15000, 20000, 0};
                 int i = 0;
                 while (i < 3 && steps[i] != settings.pac_bonus) ++i;
                 settings.pac_bonus = steps[(i + (dir < 0 ? 3 : 1)) % 4];
             },
             nullptr, nullptr}),
            pacman_only({fixed(T("Difficulté", "Difficulty")),
             [this] { return settings.pac_hard ? std::string(T("Difficile", "Hard")) : std::string(T("Normale", "Normal")); },
             nullptr, [this](int) { settings.pac_hard = !settings.pac_hard; }, nullptr, nullptr}),
            pacman_only({fixed(T("Noms des fantômes", "Ghost names")),
             [this] {
                 return settings.pac_alt_names ? std::string(T("Alternatifs", "Alternate")) : std::string(T("Normaux", "Normal"));
             },
             nullptr, [this](int) { settings.pac_alt_names = !settings.pac_alt_names; }, nullptr, nullptr}),
            llander_only(group_header(T("Règles de la borne", "Cabinet rules"))),
            // A mission landed adds fuel: 1 to 3 units per point it scored.
            llander_only({fixed(T("Bonus de carburant", "Fuel bonus")),
             [this] {
                 if (settings.ll_fuel_bonus == 0) return std::string(T("Aucun", "None"));
                 return std::to_string(settings.ll_fuel_bonus) + T(" par point", " per point");
             },
             nullptr, [this](int dir) { settings.ll_fuel_bonus = (settings.ll_fuel_bonus + (dir < 0 ? 3 : 1)) % 4; },
             nullptr, nullptr}),
            galaxian_only(group_header(T("Règles de la borne", "Cabinet rules"))),
            galaxian_only({fixed(T("Vies", "Lives")), [this] { return std::to_string(settings.gal_lives); }, nullptr,
             [this](int) { settings.gal_lives = settings.gal_lives == 2 ? 3 : 2; }, nullptr, nullptr}),
            galaxian_only({fixed(T("Vie bonus à", "Extra life at")), [this] { return std::to_string(settings.gal_bonus); },
             nullptr,
             [this](int dir) {
                 static const int steps[] = {7000, 10000, 12000, 20000};
                 int i = 0;
                 while (i < 3 && steps[i] != settings.gal_bonus) ++i;
                 settings.gal_bonus = steps[(i + (dir < 0 ? 3 : 1)) % 4];
             },
             nullptr, nullptr}),
            back_item(),
        };
        g.body = [this]() -> std::string {
            if (settings.profile == ae::ProfileOriginal)
                return T("Original : comme sur la borne, déplacements par à-coups, poses et explosions d'origine, "
                         "sans rémanence.",
                         "Original: as on the cabinet, step-by-step moves, original poses and explosions, no "
                         "afterglow.");
            if (settings.profile == ae::ProfileEnhanced)
                return T("Enhanced : toutes les améliorations sur des pixels nets. Change une ligne pour passer en "
                         "Personnalisé.",
                         "Enhanced: every improvement on crisp pixels. Change a line to switch to Custom.");
            return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                     "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
        };
        g.note = [this] {
            std::string note = T("Règles : effet à la prochaine partie", "Rules: from the next game");
            if (rules_differ_from_factory())
                note += T(" · Règles modifiées : pas de record", " · Rules changed: no best score");
            return note;
        };
        // The profile and the motion are Space Invaders' own; the cabinet rules
        // (its DIP switches) exist for Space Invaders, Pac-Man and Galaxian.
        const bool is_pacman = !invaders() && std::string_view(info().id) == "pacman";
        const bool is_galaxian = !invaders() && std::string_view(info().id) == "galaxian";
        const bool is_vector = board->vectors() != nullptr;
        std::erase_if(g.items, [&](const MenuItem& m) {
            return (m.raster_only && is_vector) || (m.vector_only && !is_vector) ||
                   (m.invaders_only && !invaders()) || (m.pacman_only && !is_pacman) ||
                   (m.galaxian_only && !is_galaxian) || (m.sky_only && !is_galaxian && !galaga()) || (m.galaga_only && !galaga() && !berzerk()) || (m.berzerk_only && !berzerk()) || (m.astdelux_only && !astdelux()) || (m.llander_only && !llander()) || (m.vector_fx_only && !astdelux() && !llander()) || (m.motion_only && !invaders() && !is_pacman && !is_galaxian && !galaga() && !astdelux() && !llander()) ||
                   (m.poses_only && !invaders() && !is_pacman && !galaga()) || (m.explosions_only && !invaders() && !astdelux() && !llander() && !galaga() && !berzerk());
        });
        if (!invaders()) {
            // Pac-Man: the same profiles, without the explosions of Space Invaders.
            if (is_pacman)
                g.body = [this]() -> std::string {
                    if (settings.profile == ae::ProfileOriginal)
                        return T("Original : comme sur la borne, pas de mouvements fluides, de poses intermédiaires, "
                                 "de lissage ni de rémanence.",
                                 "Original: as on the cabinet, no smooth motion, in-between poses, smoothing or "
                                 "afterglow.");
                    if (settings.profile == ae::ProfileEnhanced)
                        return T("Enhanced : toutes les améliorations de Pac-Man sur des pixels nets. Change une ligne "
                                 "pour passer en Personnalisé.",
                                 "Enhanced: every Pac-Man improvement on crisp pixels. Change a line to switch to "
                                 "Custom.");
                    return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                             "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
                };
            else if (is_galaxian)
                g.body = [this]() -> std::string {
                    if (settings.profile == ae::ProfileOriginal)
                        return T("Original : comme sur la borne, pas de mouvements fluides, de lissage, de "
                                 "rémanence ni de fond en parallaxe.",
                                 "Original: as on the cabinet, no smooth motion, smoothing, afterglow or parallax sky.");
                    if (settings.profile == ae::ProfileEnhanced)
                        return T("Enhanced : toutes les améliorations de Galaxian sur des pixels nets. Change une "
                                 "ligne pour passer en Personnalisé.",
                                 "Enhanced: every Galaxian improvement on crisp pixels. Change a line to switch to "
                                 "Custom.");
                    return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                             "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
                };
            else if (galaga())
                g.body = [this]() -> std::string {
                    if (settings.profile == ae::ProfileOriginal)
                        return T("Original : comme sur la borne, pas de mouvements fluides, de lissage, de "
                                 "rémanence ni de fond en parallaxe.",
                                 "Original: as on the cabinet, no smooth motion, smoothing, afterglow or parallax sky.");
                    if (settings.profile == ae::ProfileEnhanced)
                        return T("Enhanced : mouvements fluides et fond étoilé en parallaxe sur des pixels nets, sans "
                                 "rémanence. Change une ligne pour passer en Personnalisé.",
                                 "Enhanced: smooth motion and parallax star field on crisp pixels, no afterglow. Change a "
                                 "line to switch to Custom.");
                    return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                             "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
                };
            else if (is_vector)
                g.body = [this]() -> std::string {
                    if (settings.profile == ae::ProfileOriginal)
                        return T("Original : les lignes comme sur le tube, sans rémanence.",
                                 "Original: the lines as on the tube, no afterglow.");
                    if (settings.profile == ae::ProfileEnhanced && llander())
                        return T("Enhanced : lignes nettes à la résolution de l'écran, mouvements fluides, couleurs, flamme vivante et "
                                 "poussière, crash animé, ciel étoilé, zones d'atterrissage éclairées, halo, sans rémanence. Change une "
                                 "ligne pour passer en Personnalisé.",
                                 "Enhanced: sharp lines at the screen's resolution, smooth motion, colours, lively flame and dust, animated "
                                 "crash, starry sky, lit landing sites, glow, no afterglow. Change a line to switch to Custom.");
                    if (settings.profile == ae::ProfileEnhanced)
                        return T("Enhanced : lignes nettes à la résolution de l'écran, mouvements fluides, explosions animées, halo du bouclier, halo, sans "
                                 "rémanence. Change une ligne pour passer en Personnalisé.",
                                 "Enhanced: sharp lines at the screen's resolution, smooth motion, animated explosions, shield halo, glow, no "
                                 "afterglow. Change a line to switch to Custom.");
                    return T("Personnalisé : réglé à ta main. Choisis Original ou Enhanced pour revenir à un profil.",
                             "Custom: tuned by hand. Pick Original or Enhanced to go back to a profile.");
                };
            else
                g.body = nullptr;
            if (!is_pacman && !is_galaxian) g.note = nullptr; // no cabinet rules
        }

        auto& d = pages[size_t(Page::Picture)];
        d.title = T("Image", "Picture");
        d.items = {
            {fixed(T("Plein écran", "Fullscreen")), [this] { return on_off(settings.fullscreen); }, nullptr,
             [this](int) {
                 settings.fullscreen = !settings.fullscreen;
                 SDL_SetWindowFullscreen(window, settings.fullscreen);
             },
             nullptr, nullptr},
            {fixed(T("Mise à l'échelle", "Scaling")),
             [this] { return std::string(settings.integer_scale ? T("Pixels entiers", "Integer pixels")
                                                                : T("Maximale", "Fill")); },
             nullptr, [this](int) { settings.integer_scale = !settings.integer_scale; }, nullptr, nullptr},
            {fixed(T("Couleurs", "Colours")), [this] { return palette_name(settings.palette); }, nullptr,
             [this](int dir) { cycle_palette(dir); },
             nullptr, nullptr},
            {fixed(T("Effet CRT", "CRT look")), [this] { return on_off(settings.crt); },
             [this] { push_page(Page::Crt); }, nullptr, nullptr, nullptr},
            {fixed(T("Habillage", "Artwork")),
             [this] {
                 if (!artwork.loaded()) return std::string(T("Introuvable", "Not found"));
                 return artwork_active() ? pretty(settings.artwork_view) : std::string(T("Non", "Off"));
             },
             [this] { push_page(Page::Artwork); }, nullptr, nullptr, nullptr},
            back_item(),
        };
        d.items[3].submenu = d.items[4].submenu = true;
        if (!invaders()) d.items.erase(d.items.begin() + 2); // the colours are the game's own

        auto& adv = pages[size_t(Page::Advanced)];
        adv.title = T("Avancé", "Advanced");
        adv.items = {
            {fixed(T("Synchronisation", "Sync")),
             [this] { return std::string(settings.exact_sync ? T("59,54 Hz exacts", "Exact 59.54 Hz")
                                                             : T("Écran", "Display")); },
             nullptr,
             [this](int) {
                 settings.exact_sync = !settings.exact_sync;
                 configure_pacing();
             },
             nullptr, nullptr},
            {fixed(T("Délai d'image", "Frame delay")), [this] { return std::to_string(settings.frame_delay_ms) + " ms"; },
             nullptr,
             [this](int dir) { settings.frame_delay_ms = std::clamp(settings.frame_delay_ms + 2 * dir, 0, 12); },
             [this] { return pacer.locked; }, nullptr},
            {fixed(T("Moteur de rendu", "Renderer")),
             [this] {
                 const std::string& r = settings.renderer;
                 std::string name = r == "opengl" ? "OpenGL" : r == "direct3d11" ? "Direct3D 11"
                                    : r == "direct3d12" ? "Direct3D 12" : r == "vulkan" ? "Vulkan"
                                    : T("Auto", "Auto");
                 return name + " (" + renderer_name + ")";
             },
             nullptr,
             [this](int dir) {
                 static const char* const kDrivers[] = {"auto", "opengl", "direct3d11", "direct3d12", "vulkan"};
                 int i = 0;
                 for (int j = 0; j < 5; ++j)
                     if (settings.renderer == kDrivers[j]) i = j;
                 settings.renderer = kDrivers[(i + (dir < 0 ? 4 : 1)) % 5];
                 notify(T("Pris en compte au prochain lancement", "Applies at the next launch"));
             },
             nullptr, nullptr},
            {fixed(T("Infos à l'écran", "On-screen info")),
             [this] {
                 return std::string(settings.show_stats == 0   ? T("Non", "Off")
                                    : settings.show_stats == 1 ? T("Simple", "Simple")
                                                               : T("Détails", "Details"));
             },
             nullptr, [this](int dir) { settings.show_stats = (settings.show_stats + (dir < 0 ? 2 : 1)) % 3; }, nullptr,
             nullptr},
            sub("ROM", "ROM", Page::Rom),
            back_item(),
        };
        adv.note = [this] {
            char buf[96];
            SDL_snprintf(buf, sizeof buf, T("Écran %.2f Hz, %s", "Display %.2f Hz, %s"), double(pacer.refresh),
                         pacer.locked ? T("jeu calé sur l'écran", "game locked to display")
                                      : T("minuterie 59,54 Hz", "59.54 Hz timer"));
            return std::string(buf);
        };
        auto& crt_page = pages[size_t(Page::Crt)];
        crt_page.title = T("Effet CRT", "CRT look");
        auto level_item = [this](const char* fr, const char* en, int ae::Settings::*field) {
            return MenuItem{fixed(T(fr, en)),
                            [this, field] { return level_text(settings.*field); },
                            nullptr,
                            [this, field](int dir) { settings.*field = std::clamp(settings.*field + dir, 0, 10); },
                            [this] { return settings.crt; }, nullptr};
        };
        crt_page.items = {
            {fixed(T("Effet CRT", "CRT look")), [this] { return on_off(settings.crt); }, nullptr,
             [this](int) { settings.crt = !settings.crt; }, nullptr, nullptr},
            raster_only(level_item("Lignes de balayage", "Scanlines", &ae::Settings::crt_scanlines)),
            raster_only(level_item("Phosphore", "Phosphor mask", &ae::Settings::crt_mask)),
            raster_only(level_item("Halo", "Glow", &ae::Settings::crt_glow)),
            level_item("Écran bombé", "Curvature", &ae::Settings::crt_curve),
            level_item("Vignettage", "Vignette", &ae::Settings::crt_vignette),
            {fixed(T("Valeurs par défaut", "Defaults")), nullptr,
             [this] {
                 ae::Settings d;
                 settings.crt_scanlines = d.crt_scanlines;
                 settings.crt_mask = d.crt_mask;
                 settings.crt_glow = d.crt_glow;
                 settings.crt_curve = d.crt_curve;
                 settings.crt_vignette = d.crt_vignette;
                 beep(UiSound::Select);
             },
             nullptr, [this] { return settings.crt; }, nullptr},
            back_item(),
        };
        // A vector monitor has no scanlines nor phosphor stripes, and the
        // lines have their own glow: only the curve and the vignette.
        std::erase_if(crt_page.items, [&](const MenuItem& m) { return m.raster_only && is_vector; });
        crt_page.note = [this] {
            return std::string(T("Chaque effet de 0 à 10, visible en direct", "Each effect from 0 to 10, live preview"));
        };

        auto& art = pages[size_t(Page::Artwork)];
        art.title = T("Habillage", "Artwork");
        art.items = {
            {fixed(T("Habillage", "Artwork")), [this] { return on_off(settings.artwork); }, nullptr,
             [this](int) {
                 settings.artwork = !settings.artwork;
                 if (rom_loaded) upload_frame();
             },
             [this] { return artwork.loaded(); }, nullptr},
            {fixed(T("Vue", "View")), [this] { return pretty(settings.artwork_view); }, nullptr,
             [this](int dir) {
                 std::vector<std::string> v = artwork.view_names();
                 if (v.empty()) return;
                 auto it = std::find(v.begin(), v.end(), settings.artwork_view);
                 int i = it == v.end() ? 0 : int(it - v.begin());
                 i = (i + (dir < 0 ? int(v.size()) - 1 : 1)) % int(v.size());
                 select_artwork_view(v[size_t(i)]);
             },
             [this] { return artwork_active(); }, nullptr},
            {fixed(T("Cadrage", "Framing")),
             [this] {
                 return std::string(settings.artwork_zoom >= 2   ? T("Jeu", "Game")
                                    : settings.artwork_zoom == 1 ? T("Écran", "Screen")
                                                                 : T("Vue entière", "Whole view"));
             },
             nullptr, [this](int dir) { settings.artwork_zoom = (settings.artwork_zoom + (dir < 0 ? 2 : 1)) % 3; },
             [this] { return artwork_active(); }, nullptr},
            {fixed(T("Taille de l'écran", "Screen size")),
             [this] { return std::to_string(settings.artwork_screen_size) + " %"; }, nullptr,
             [this](int dir) {
                 settings.artwork_screen_size = std::clamp(settings.artwork_screen_size + 2 * dir, 60, 100);
             },
             [this] { return artwork_active(); }, nullptr},
            {fixed(T("Cadre en haut et en bas", "Frame above and below")),
             [this] { return std::to_string(settings.artwork_margin) + " %"; }, nullptr,
             [this](int dir) { settings.artwork_margin = std::clamp(settings.artwork_margin + dir, 0, 20); },
             [this] { return artwork_active() && settings.artwork_zoom > 0; }, nullptr},
            {fixed(T("Prolonger sur les côtés", "Extend at the sides")),
             [this] {
                 static const char* const fr[] = {"Non", "Flou", "Miroir"};
                 static const char* const en[] = {"No", "Blurred", "Mirrored"};
                 const int k = settings.artwork_fill_sides % 3;
                 return std::string(T(fr[k], en[k]));
             },
             nullptr, [this](int dir) { settings.artwork_fill_sides = (settings.artwork_fill_sides + (dir < 0 ? 2 : 1)) % 3; },
             [this] { return artwork_active(); }, nullptr},
        };
        if (const ae::layout::View* view = artwork.view(settings.artwork_view)) {
            for (const std::string& c : view->collections)
                art.items.push_back(
                    {fixed(pretty(c)),
                     [this, c] {
                         auto h = split_list(settings.artwork_hidden);
                         return on_off(std::find(h.begin(), h.end(), c) == h.end());
                     },
                     nullptr,
                     [this, c](int) {
                         auto h = split_list(settings.artwork_hidden);
                         auto it = std::find(h.begin(), h.end(), c);
                         if (it == h.end()) h.push_back(c);
                         else h.erase(it);
                         settings.artwork_hidden = join_list(h);
                         if (rom_loaded) upload_frame();
                     },
                     [this] { return artwork_active(); }, nullptr});
        }
        art.items.push_back({fixed(T("Ouvrir le dossier artwork", "Open the artwork folder")), nullptr,
                             [this] {
                                 std::string url = "file:///" + path_str(artwork_dir);
                                 if (!SDL_OpenURL(url.c_str()))
                                     notify(T("Impossible d'ouvrir le dossier", "Cannot open the folder"));
                             },
                             nullptr, nullptr, nullptr});
        art.items.push_back({fixed(T("Rechercher à nouveau", "Search again")), nullptr,
                             [this] {
                                 load_artwork(find_artwork());
                                 notify(artwork_status);
                             },
                             nullptr, nullptr, nullptr});
        art.items.push_back(back_item());
        art.note = [this] { return artwork_status; };
        art.body = [this] {
            if (artwork.loaded()) return std::string();
            return std::string(T("Mets un artwork MAME (le zip du jeu avec son fichier .lay, invaders.zip...) dans le "
                                 "dossier artwork, ou glisse-le sur la fenêtre.",
                                 "Put a MAME artwork (the game's zip with its .lay file, invaders.zip...) in the "
                                 "artwork folder, or drop it on the window."));
        };

        auto& s = pages[size_t(Page::Sound)];
        s.title = T("Son", "Sound");
        s.body = [this] {
            if (astdelux())
                return std::string(T("Stéréo : le tir et la poussée viennent de la place du vaisseau, la soucoupe et ses "
                                     "tirs de la sienne, chaque explosion de l'endroit où elle a lieu ; le battement reste au centre. "
                                     "Mono : comme la borne.",
                                     "Stereo: the shots and the thrust come from where the ship is, the saucer and its "
                                     "shots from where it is, each explosion from where it happens; the beat stays in the middle. "
                                     "Mono: as the cabinet."));
            if (llander())
                return std::string(T("Stéréo : la poussée et le crash viennent de la place du module ; les bips restent au centre. "
                                     "Mono : comme la borne.",
                                     "Stereo: the thrust and the crash come from where the lander is; the beeps stay in the middle. "
                                     "Mono: as the cabinet."));
            if (galaga())
                return std::string(T("Stéréo : le tir et l'explosion du chasseur viennent de sa place, un ennemi touché "
                                     "s'entend là où il explose. Les musiques restent au centre. Mono : comme la borne.",
                                     "Stereo: the fighter's shot and explosion come from where it is, a hit enemy is heard "
                                     "where it blows up. Tunes stay in the middle. Mono: as the cabinet."));
            if (galaxian())
                return std::string(T("Stéréo : le tir et l'explosion du vaisseau viennent de sa place, le bourdonnement "
                                     "de l'essaim du centre des aliens restants. Le sifflement des piqués suit les aliens qui plongent, un alien touché s'entend là où il explose, les musiques restent au centre. "
                                     "Mono : comme la borne.",
                                     "Stereo: the shot and the ship's explosion come from where it is, the swarm's hum "
                                     "from the middle of the aliens left. The dive whistle follows the diving aliens, a hit alien is heard where it blows up, tunes stay in the middle. "
                                     "Mono: as the cabinet."));
            if (!invaders())
                return std::string(T("Stéréo : les bruits de Pac-Man (pastilles, fruit, fantôme mangé, mort) viennent "
                                     "de sa place, la sirène du centre des fantômes. Les musiques restent au centre. "
                                     "Mono : comme la borne.",
                                     "Stereo: Pac-Man's sounds (dots, fruit, ghost eaten, death) come from where he is, "
                                     "the siren from the middle of the ghosts. Tunes stay in the middle. "
                                     "Mono: as the cabinet."));
            return std::string(T("Stéréo : chaque bruit vient de la place de ce qui le fait (canon, tir, envahisseur, "
                                 "soucoupe), la marche du centre du groupe d'envahisseurs. Mono : comme la borne.",
                                 "Stereo: each sound comes from where its source is (cannon, shot, invader, saucer), "
                                 "the march from the middle of the invaders. Mono: as the cabinet."));
        };
        s.items = {
            {fixed(T("Volume", "Volume")), [this] { return std::to_string(settings.volume) + " %"; }, nullptr,
             [this](int dir) { settings.volume = std::clamp(settings.volume + 5 * dir, 0, 100); }, nullptr, nullptr,
             [this] { return float(settings.volume) / 100.0f; },
             [this](float f) { settings.volume = std::clamp(int(std::lround(f * 20.0f)) * 5, 0, 100); }},
            {fixed(T("Muet", "Mute")), [this] { return on_off(settings.muted); }, nullptr,
             [this](int) { settings.muted = !settings.muted; }, nullptr, nullptr},
            {fixed(T("Stéréo", "Stereo")),
             [this] { return settings.stereo == 0 ? std::string(T("Mono", "Mono")) : std::to_string(settings.stereo) + " %"; },
             nullptr, [this](int dir) { settings.stereo = std::clamp(settings.stereo + 10 * dir, 0, 100); }, nullptr,
             nullptr, [this] { return float(settings.stereo) / 100.0f; },
             [this](float f) { settings.stereo = std::clamp(int(std::lround(f * 10.0f)) * 10, 0, 100); }},
            {fixed(T("Sons du menu", "Menu sounds")), [this] { return on_off(settings.ui_sounds); }, nullptr,
             [this](int) { settings.ui_sounds = !settings.ui_sounds; }, nullptr, nullptr},
            back_item(),
        };
        // Positional stereo: Space Invaders (synthesized sound), Pac-Man (its
        // voices) and Galaxian (its four sources). A board that does not place
        // its sounds gets no such setting.
        if (!invaders() && !pacman() && !galaxian() && !galaga() && !astdelux() && !llander() && !berzerk()) {
            s.items.erase(s.items.begin() + 2);
            s.body = nullptr;
        }

        // Controls: keyboard, gamepad (with its vibration and light bar), joystick.
        auto& c = pages[size_t(Page::Controls)];
        c.title = T("Commandes", "Controls");
        c.items.clear();
        c.items.push_back(group_header(T("Clavier", "Keyboard")));
        // No coin key: credits are handled by the launcher.
        for (int a : game_actions()) {
            c.items.push_back({[this, a] { return action_name(ae::Action(a)); },
                               [this, a] {
                                   return capture_key_for == a ? std::string(T("Appuie…", "Press…")) : std::string();
                               },
                               [this, a] {
                                   capture_key_for = a;
                                   beep(UiSound::Toggle);
                               },
                               nullptr, nullptr,
                               [this, a] {
                                   if (capture_key_for == a) return ae::Glyph{};
                                   return ae::Glyph{ae::Glyph::Key, settings.keys[size_t(a)]};
                               }});
        }
        c.items.push_back(group_header(T("Manette", "Gamepad")));
        for (int a : game_actions()) {
            c.items.push_back({[this, a] { return action_name(ae::Action(a)); },
                               [this, a] {
                                   return capture_button_for == a ? std::string(T("Appuie…", "Press…"))
                                                                  : std::string();
                               },
                               [this, a] {
                                   capture_button_for = a;
                                   beep(UiSound::Toggle);
                               },
                               nullptr, nullptr,
                               [this, a] {
                                   if (capture_button_for == a) return ae::Glyph{};
                                   ae::Glyph g{ae::Glyph::Button};
                                   g.button = settings.buttons[size_t(a)];
                                   return g;
                               }});
        }
        // Nintendo habit: A (right) selects in the menus, B (bottom) goes back.
        c.items.push_back({fixed(T("Valider (Nintendo)", "Select (Nintendo)")),
                           [this] {
                               return std::string(settings.nintendo_confirm_a ? T("Bouton A", "A button")
                                                                              : T("Bouton B", "B button"));
                           },
                           nullptr, [this](int) { settings.nintendo_confirm_a = !settings.nintendo_confirm_a; },
                           nullptr, nullptr});
        vibration_item = int(c.items.size());
        c.items.push_back(
            {fixed(T("Vibration", "Vibration")),
             [this] { return settings.rumble == 0 ? std::string(T("Non", "Off")) : std::to_string(settings.rumble) + " %"; },
             nullptr,
             [this](int dir) {
                 settings.rumble = std::clamp(settings.rumble + 5 * dir, 0, 100);
                 rumble(Rumble::Test);
             },
             nullptr, nullptr, [this] { return float(settings.rumble) / 100.0f; },
             [this](float f) { settings.rumble = std::clamp(int(std::lround(f * 20.0f)) * 5, 0, 100); }});
        c.items.push_back({fixed(T("Essayer la vibration", "Try the vibration")), nullptr,
                           [this] {
                               beep(UiSound::Select);
                               rumble(Rumble::Death);
                           },
                           nullptr, [this] { return settings.rumble > 0 && can_rumble(); }, nullptr});
        c.items.push_back({fixed(T("Barre lumineuse", "Light bar")),
                           [this] {
                               return std::string(settings.pad_light ? T("Couleur du thème", "Theme colour")
                                                                     : T("Normale", "Standard"));
                           },
                           nullptr, [this](int) { settings.pad_light = !settings.pad_light; }, nullptr, nullptr});
        // A plain joystick: its roles, shown while one is plugged in.
        if (joy) c.items.push_back(group_header("Joystick"));
        for (int r = 0; joy && r < ae::kJoyRoleCount; ++r) {
            c.items.push_back({[this, r] { return joy_role_name(ae::JoyRole(r)); },
                               [this, r] {
                                   return capture_joy_for == r ? std::string(T("Appuie…", "Press…")) : std::string();
                               },
                               [this, r] {
                                   capture_joy_for = r;
                                   beep(UiSound::Toggle);
                               },
                               nullptr, nullptr,
                               [this, r] {
                                   if (capture_joy_for == r) return ae::Glyph{};
                                   return joy_glyph(ae::JoyRole(r));
                               }});
        }
        c.items.push_back({fixed(T("Valeurs par défaut", "Defaults")), nullptr,
                           [this] {
                               settings.reset_controls();
                               notify(T("Commandes par défaut", "Default controls"));
                               beep(UiSound::Select);
                           },
                           nullptr, nullptr, nullptr});
        c.items.push_back(back_item());
        c.note = [this] {
            std::string n = pad ? std::string(T("Manette : ", "Gamepad: ")) + pad_name()
                                : std::string(T("Pas de manette", "No gamepad"));
            if (pad && !pad_kind().empty() && pad_name().find(pad_kind()) == std::string::npos) n += " (" + pad_kind() + ")";
            if (pads.size() > 1) n += T(" · ", " · ") + std::to_string(pads.size()) + T(" manettes", " gamepads");
            if (joy) n += T(" · ", " · ") + std::string(T("Joystick : ", "Joystick: ")) + joy_name();
            if ((pad || joy) && !can_rumble()) n += T(" · ne vibre pas", " · cannot vibrate");
            return n;
        };

        auto& i = pages[size_t(Page::Interface)];
        i.title = T("Interface", "Interface");
        i.items = {
            language_item(),
            {fixed(T("Thème", "Theme")), [this] { return std::string(T(ae::theme(settings.theme).name_fr, ae::theme(settings.theme).name_en)); }, nullptr,
             [this](int dir) { settings.theme = (settings.theme + dir + ae::theme_count()) % ae::theme_count(); },
             nullptr, nullptr},
            {fixed(T("Position du menu", "Menu side")),
             [this] { return std::string(settings.menu_left ? T("À gauche", "Left") : T("À droite", "Right")); },
             nullptr, [this](int) { settings.menu_left = !settings.menu_left; }, nullptr, nullptr},
            {fixed(T("Masquer le menu en partie", "Hide menu while playing")),
             [this] { return on_off(settings.menu_autohide); }, nullptr,
             [this](int) { settings.menu_autohide = !settings.menu_autohide; }, nullptr, nullptr},
            back_item(),
        };

        // Every language with its flag, in two columns as in Swarm Attack.
        auto& lp = pages[size_t(Page::Language)];
        lp.title = T("Langue", "Language");
        lp.columns = 2;
        lp.items.clear();
        for (int k = 0; k < ae::kLanguageCount; ++k) {
            MenuItem li{fixed(ae::kLanguages[k].name), nullptr,
                        [this, k] {
                            if (settings.language == k) return;
                            settings.language = k;
                            rebuild_pending = true;
                        },
                        nullptr, nullptr, nullptr};
            li.flag = ae::kLanguages[k].id;
            li.checked = [this, k] { return settings.language == k; };
            lp.items.push_back(std::move(li));
        }
        lp.items.push_back(back_item());

        // The games' own texts: the same list.
        auto& glp = pages[size_t(Page::GameLanguage)];
        glp.title = T("Langue du jeu", "Game language");
        glp.columns = 2;
        glp.items.clear();
        for (int k = 0; k < ae::kLanguageCount; ++k) {
            MenuItem li{fixed(ae::kLanguages[k].name), nullptr,
                        [this, k] {
                            settings.game_language = k;
                            apply_text_language();
                        },
                        nullptr, nullptr, nullptr};
            li.flag = ae::kLanguages[k].id;
            li.checked = [this, k] { return settings.game_language == k; };
            glp.items.push_back(std::move(li));
        }
        glp.items.push_back(back_item());

        auto& sc = pages[size_t(Page::Scores)];
        sc.title = T("Meilleurs scores", "Best scores");
        sc.items = {
            {fixed(T("Effacer les scores…", "Clear the scores…")), nullptr,
             [this] {
                 ask(T("Effacer les dix meilleurs scores ?", "Clear the ten best scores?"), [this] {
                     scoreboard.clear();
                     fresh_ranks.clear();
                     if (keeps_own_scores()) {
                         // The game's own table: its memory blank, as a new board's.
                         board->set_nvram(std::vector<uint8_t>(board->nvram().size(), 0));
                         nvram_untrusted = false;
                         check_nvram();
                     }
                     save_scores();
                     std::error_code ec;
                     fs::remove(hiscore_path(), ec);
                     if (rom_loaded) board->set_high_score(0);
                     notify(T("Meilleurs scores effacés", "Best scores cleared"));
                 });
             },
             nullptr, [this] { return !scoreboard.entries().empty(); }, nullptr},
            back_item(),
        };
        sc.note = nullptr;

        auto& in = pages[size_t(Page::Initials)];
        in.title = T("Meilleur score !", "High score!");
        in.items.clear();
        in.note = [this] { return initials_note(); };

        auto& r = pages[size_t(Page::Rom)];
        r.title = "ROM";
        r.items = {
            {fixed(T("Ouvrir un fichier", "Open a file")), nullptr, [this] { open_file_dialog(); }, nullptr, nullptr,
             nullptr},
            {fixed(T("Ouvrir le dossier roms", "Open the roms folder")), nullptr,
             [this] {
                 std::string url = "file:///" + path_str(roms_dir);
                 if (!SDL_OpenURL(url.c_str())) notify(T("Impossible d'ouvrir le dossier", "Cannot open the folder"));
             },
             nullptr, nullptr, nullptr},
            {fixed(T("Rechercher à nouveau", "Search again")), nullptr,
             [this] {
                 std::string p = find_rom();
                 if (p.empty()) {
                     notify(T("Aucune ROM trouvée", "No ROM found"));
                     beep(UiSound::Error);
                 } else {
                     open_rom_file(p);
                 }
             },
             nullptr, nullptr, nullptr},
            back_item(),
        };
        r.note = [this] {
            if (!rom_loaded) return std::string(T("Aucune ROM chargée", "No ROM loaded"));
            return std::string(rom_verified ? T("ROM vérifiée", "ROM verified")
                                            : T("ROM chargée, version non vérifiée", "ROM loaded, unknown version"));
        };
        r.body = [this] {
            return std::string(T("Place les ROM (pacman.zip, invaders.zip...) dans le dossier roms, à côté du "
                                 "programme : l'écran de choix des jeux les trouve. Tu peux aussi glisser un fichier "
                                 "sur la fenêtre.",
                                 "Put the ROMs (pacman.zip, invaders.zip...) in the roms folder next to the program: "
                                 "the game selection screen finds them. You can also drop a file on the window."));
        };
    }

    void open_file_dialog() {
        static const SDL_DialogFileFilter filters[] = {{"ROM (zip)", "zip"}, {"*", "*"}};
        std::string start = path_str(roms_dir);
        SDL_ShowOpenFileDialog(
            [](void* userdata, const char* const* files, int) {
                auto* self = static_cast<App*>(userdata);
                if (!files || !files[0]) return;
                SDL_Event ev{};
                ev.type = self->file_dialog_event;
                ev.user.data1 = SDL_strdup(files[0]);
                SDL_PushEvent(&ev);
            },
            this, window, filters, 2, start.c_str(), false);
    }

    // Keyboard, gamepad and joystick buttons while the menu is open. The
    // gamepad and joystick directions are read by poll_directions().
    // As in RetroBat: X selects and Z (W on a QWERTY keyboard, the same key
    // place) goes back, besides Enter and Escape; Page Up / Down jump.
    void menu_key(const SDL_KeyboardEvent& k) {
        if (k.scancode == SDL_SCANCODE_X) { if (!k.repeat) menu_activate(); return; }
        if (k.scancode == SDL_SCANCODE_W) { if (!k.repeat) back(); return; }
        switch (k.key) {
        case SDLK_UP: menu_move(-1); break;
        case SDLK_DOWN: menu_move(1); break;
        case SDLK_LEFT: menu_adjust(-1); break;
        case SDLK_RIGHT: menu_adjust(1); break;
        case SDLK_PAGEUP: menu_jump(-1); break;
        case SDLK_PAGEDOWN: menu_jump(1); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: menu_activate(); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: back(); break;
        default: break;
        }
    }
    void menu_button(SDL_GamepadButton b) {
        if (b == confirm_button()) menu_activate();
        else if (b == cancel_button()) back();
        else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) menu_jump(-1);
        else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) menu_jump(1);
        else if (b == SDL_GAMEPAD_BUTTON_START && !confirm && !about) close_menu();
    }
    void menu_joy_button(int b) {
        if (joy_is(b, ae::JoyRole::Fire)) menu_activate();
        else if (joy_is(b, ae::JoyRole::Back)) back();
        else if (joy_is(b, ae::JoyRole::Menu) && !confirm && !about) close_menu();
    }

    // ------------------------------------------------------------ layout

    // Glass of the simulated monitor around the picture, in picture widths / heights.
    static constexpr float kGlassSide = 0.075f, kGlassTop = 0.03f;

    void compute_layout() {
        int ow = 0, oh = 0;
        SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
        Layout l;
        l.w = float(ow);
        l.h = float(oh);
        l.side = l.w / std::max(1.0f, l.h) >= 1.2f;
        float u = l.side ? std::min(l.w / 1920.0f, l.h / 1080.0f) : std::min(l.w / 1080.0f, l.h / 1920.0f);
        ui.configure(settings.theme, u);
        const float m = ui.px(22);
        SDL_FRect region;
        if (l.side) {
            float pw = std::min(ui.px(660), l.w * 0.46f);
            SDL_FRect panel{settings.menu_left ? m : l.w - pw - m, m, pw, l.h - 2 * m};
            region = {settings.menu_left ? pw + 2 * m : m, m, l.w - pw - 3 * m, l.h - 2 * m};
            // Auto-hide: the panel slides out past its edge and the game (or its
            // artwork, then edge to edge) grows into the whole window.
            step_panel_slide(l, panel);
            const float kp = panel_ease(panel_slide), kr = panel_ease(region_slide);
            const float hidden_x = settings.menu_left ? -pw - m : l.w + m;
            panel.x = hidden_x + (panel.x - hidden_x) * kp;
            if (kr < 1.0f) {
                const float e = (game_started && artwork_active()) ? 0.0f : m;
                const SDL_FRect full{e, e, l.w - 2 * e, l.h - 2 * e};
                region = {full.x + (region.x - full.x) * kr, full.y + (region.y - full.y) * kr,
                          full.w + (region.w - full.w) * kr, full.h + (region.h - full.h) * kr};
            }
            l.panel = panel;
        } else {
            float pw = std::min(l.w - 2 * m, ui.px(720));
            l.panel = {(l.w - pw) / 2, m, pw, l.h - 2 * m};
            region = {0, 0, l.w, l.h};
        }
        l.region = region;
        const float pw = float(pic_w()), ph = float(pic_h());
        // Without artwork the game sits on a monitor's glass, a bit wider
        // and taller than the picture, with round corners.
        const bool glass = !(game_started && artwork_active());
        const float mx = glass ? kGlassSide * pw : 0.0f, my = glass ? kGlassTop * ph : 0.0f;
        float fit = std::min(region.w / (pw + 2 * mx), region.h / (ph + 2 * my));
        float scale = fit;
        if (settings.integer_scale && fit >= 1.0f) scale = std::floor(fit);
        float gw = std::floor(pw * scale), gh = std::floor(ph * scale);
        l.game = {std::floor(region.x + (region.w - gw) / 2), std::floor(region.y + (region.h - gh) / 2), gw, gh};
        const float sx = std::floor(mx * scale), sy = std::floor(my * scale);
        l.screen = {l.game.x - sx, l.game.y - sy, gw + 2 * sx, gh + 2 * sy};
        layout = l;
    }

    // Whether the side panel should be out, and whether the game makes room
    // for it. Both, unless menu_autohide is on and a game is being played with
    // nothing to show in the panel. Like a taskbar, the pointer touching the
    // window edge on the panel's side brings the panel back over the game, and
    // keeps it while it stays over the panel.
    bool panel_needed() const {
        if (!settings.menu_autohide || in_menu || paused || confirm || initials) return true;
        return !(game_running() || launcher.busy());
    }
    // Only the edge opens it: a pointer left over the panel after clicking
    // "1 player" does not keep it out.
    bool panel_peeked(const Layout& l, const SDL_FRect& panel) {
        const float edge = std::max(2.0f, ui.px(6));
        const float m = panel.y; // the margin around the panel
        if (mouse_x < 0.0f) panel_peek = false;
        else if (settings.menu_left ? mouse_x <= edge : mouse_x >= l.w - edge) panel_peek = true;
        else if (settings.menu_left ? mouse_x > panel.x + panel.w + m : mouse_x < panel.x - m) panel_peek = false;
        return panel_peek;
    }
    // Moves both slides toward their wanted state, at the real time elapsed.
    void step_panel_slide(const Layout& l, const SDL_FRect& panel) {
        const uint64_t now = SDL_GetTicksNS();
        const float dt = panel_slide_at ? std::min(0.1f, float(now - panel_slide_at) * 1e-9f) : 1.0f;
        panel_slide_at = now;
        constexpr float kSlideSeconds = 0.45f;
        const float step = dt / kSlideSeconds;
        auto move = [step](float& v, bool out) { v = out ? std::min(1.0f, v + step) : std::max(0.0f, v - step); };
        const bool needed = panel_needed();
        if (needed) panel_peek = false;
        move(panel_slide, needed || panel_peeked(l, panel));
        move(region_slide, needed);
    }
    static float panel_ease(float t) { return t * t * (3.0f - 2.0f * t); }
    bool panel_hidden() const { return layout.side && panel_slide <= 0.0f; }

    // ------------------------------------------------------------ drawing

    ae::Glyph key_glyph(SDL_Scancode sc) const { return ae::Glyph{ae::Glyph::Key, sc}; }
    ae::Glyph pad_glyph(SDL_GamepadButton b) const {
        ae::Glyph g{ae::Glyph::Button};
        g.button = b;
        return g;
    }
    ae::Glyph joy_glyph(ae::JoyRole r) const {
        ae::Glyph g{ae::Glyph::JoyButton};
        g.joy_button = settings.joy_buttons[size_t(r)];
        return g;
    }
    bool preview_pad = false; // AE_PREVIEW_PAD=xbox|ps|ps5|nintendo|joycon|gamecube|joy: controller glyphs without one (screenshots)
    bool preview_joy = false;
    bool show_joy() const { return preview_joy || (joy && last_input_pad && last_input_joy); }
    bool show_pad() const { return !show_joy() && (preview_pad || (pad && last_input_pad)); }

    void draw_game_area() {
        if (game_started && artwork_active()) {
            draw_artwork();
            return;
        }
        const ae::Theme& th = ui.th();
        const SDL_FRect& g = layout.game;
        const SDL_FRect& s = layout.screen;
        const float cut = bezel_corner();
        // The theme's frame, around the monitor.
        const float m = cut > 0.0f ? std::max(ui.px(10), cut * 0.32f + ui.px(3)) : ui.px(10);
        const SDL_FRect f{s.x - m, s.y - m, s.w + 2 * m, s.h + 2 * m};
        if (cut > 0.0f) ui.shape_fill(f, th.field_dim, th.field_dim, 0.0f, cut);
        else ui.fill(f, th.field_dim);
        if (cut > 0.0f || th.shape.box_frame == ae::Frame::Brackets) draw_bezel_frame(f, cut);
        else ui.outline(f, th.panel_border, std::max(1.0f, ui.px(th.shape.border)));
        draw_glass(s);
        ui.fill(g, ae::Color{0, 0, 0, 255});
        if (game_started) {
            draw_game_texture();
            draw_shield_gauge({f.x - ui.px(6), g.y, f.w + ui.px(12), g.h}, {0, 0, layout.w, layout.h});
            draw_robot_counter({f.x - ui.px(6), g.y, f.w + ui.px(12), g.h}, {0, 0, layout.w, layout.h});
            bool preview = in_menu && !stack.empty() && stack.back() == Page::Crt;
            if ((in_menu || paused) && !preview) ui.fill(g, ae::Color{0, 0, 0, 110});
            if (paused && !in_menu)
                ui.text_shadowed(ae::Font::Title, g.x + g.w / 2, g.y + g.h / 2 - ui.line_height(ae::Font::Title) / 2,
                                 ui.label(T("Pause", "Pause")), th.title, th.title_shadow, ui.px(3), ae::Align::Center);
            draw_time_badge(g);
        } else {
            // Nothing running yet: an original placeholder.
            float cx = g.x + g.w / 2, cy = g.y + g.h * 0.4f, size = std::min(g.w, g.h) * 0.16f;
            double t = seconds();
            SDL_FPoint d1[4] = {{cx, cy - size}, {cx + size, cy}, {cx, cy + size}, {cx - size, cy}};
            ui.polygon(d1, 4, th.accent.alpha(0.25f + 0.1f * float(std::sin(t * 2))));
            float s2 = size * 0.4f;
            SDL_FPoint d2[4] = {{cx, cy - s2}, {cx + s2, cy}, {cx, cy + s2}, {cx - s2, cy}};
            ui.polygon(d2, 4, th.accent.alpha(0.7f));
            std::string msg = rom_loaded ? T("Prêt", "Ready")
                                         : T("Glisse une ROM ici, ou mets-la dans le dossier roms.",
                                             "Drop a ROM here, or put it in the roms folder.");
            ui.paragraph(ae::Font::Small, g.x + g.w * 0.1f, cy + size * 1.6f, g.w * 0.8f, msg, th.muted);
        }
        if (settings.show_stats) draw_stats();
    }

    // The monitor without artwork: a dark rim, then the black glass with
    // round corners, darker toward its edge as a tube is.
    void draw_glass(const SDL_FRect& s) {
        const float radius = s.w * 0.07f;
        const float rim = std::max(2.0f, ui.px(7));
        ui.round_fill({s.x - rim, s.y - rim, s.w + 2 * rim, s.h + 2 * rim}, radius + rim, ae::Color{10, 10, 12, 255});
        ui.round_fill({s.x - rim * 0.45f, s.y - rim * 0.45f, s.w + rim * 0.9f, s.h + rim * 0.9f}, radius + rim * 0.45f,
                      ae::Color{46, 48, 56, 255});
        ui.round_fill(s, radius, ae::Color{14, 15, 18, 255});
        // The glass gets darker from its middle to its edge.
        constexpr int kSteps = 6;
        const float edge = std::min(s.w - layout.game.w, s.h - layout.game.h) * 0.5f;
        for (int i = 1; i <= kSteps; ++i) {
            const float in = edge * float(i) / float(kSteps);
            const uint8_t v = uint8_t(14 - 14 * i / kSteps);
            ui.round_fill({s.x + in, s.y + in, s.w - 2 * in, s.h - 2 * in}, std::max(0.0f, radius - in * 0.6f),
                          ae::Color{v, v, uint8_t(v + (i < kSteps ? 2 : 0)), 255});
        }
    }

    // The game inside the artwork view: the screen rectangle comes from the
    // layout, the rest of the region shows the backdrop, bezel and overlay.
    ae::Artwork::Options artwork_options() const {
        ae::Artwork::Options o;
        o.view = settings.artwork_view;
        o.hidden = split_list(settings.artwork_hidden);
        o.zoom = settings.artwork_zoom;
        o.screen_size = float(settings.artwork_screen_size) / 100.0f;
        o.margin = float(settings.artwork_margin) / 100.0f;
        o.fill_sides = settings.artwork_fill_sides;
        o.port = dip_port();
        o.output = [b = board](const std::string& name) { return b->output(name); };
        return o;
    }

    void draw_artwork() {
        const ae::Theme& th = ui.th();
        const SDL_FRect region = layout.region, saved = layout.game;
        ui.fill(region, ae::Color{0, 0, 0, 255});
        const ae::Artwork::Options o = artwork_options();
        SDL_FRect shown = saved;
        artwork.draw(renderer, region, o, [&](const SDL_FRect& s) {
            layout.game = s;
            shown = s;
            artwork_screen = true;
            draw_game_texture();
            artwork_screen = false;
        });
        draw_shield_gauge(shown, region);
        draw_robot_counter(shown, region);
        bool preview = in_menu && !stack.empty() && (stack.back() == Page::Crt || stack.back() == Page::Artwork);
        if ((in_menu || paused) && !preview) ui.fill(region, ae::Color{0, 0, 0, 110});
        if (paused && !in_menu)
            ui.text_shadowed(ae::Font::Title, shown.x + shown.w / 2,
                             shown.y + shown.h / 2 - ui.line_height(ae::Font::Title) / 2, ui.label(T("Pause", "Pause")), th.title,
                             th.title_shadow, ui.px(3), ae::Align::Center);
        draw_time_badge(shown);
        // The bezel takes the theme's corners (outside them, the window is black).
        const float cut = bezel_corner();
        ui.mask_corners(region, cut, ae::Color{0, 0, 0, 255});
        draw_bezel_frame(region, cut);
        if (settings.show_stats) draw_stats();
        layout.game = saved;
    }

    // Asteroids Deluxe: the shield's energy, a vertical gauge in the band at
    // the right of the game (within 16:9 of the game's height), drawn like
    // the bezel's side bands: white rails and bars, orange lights; it
    // glows with the shield's colour while the shield is up.
    float gauge_shown = 1.0f;
    void draw_shield_gauge(const SDL_FRect& g, const SDL_FRect& bounds) {
        if (!astdelux() || !settings.ast_gauge || !board->game_running()) return;
        const auto& ast = static_cast<const ae::AsteroidsDeluxe&>(*board);
        const float target = ast.shield_energy();
        gauge_shown += (target - gauge_shown) * 0.2f;
        if (std::fabs(target - gauge_shown) < 0.002f) gauge_shown = target;
        const float right = std::min(bounds.x + bounds.w, g.x + g.w / 2 + g.h * 8.0f / 9.0f);
        const float band = right - (g.x + g.w);
        if (band < ui.px(26)) return;
        const float w = std::clamp(band * 0.22f, ui.px(12), ui.px(34));
        const float cx = g.x + g.w + band / 2, h = g.h * 0.5f, top = g.y + (g.h - h) / 2 - w * 0.6f;
        const float t = std::max(1.0f, ui.px(2)), rail = w / 2 + ui.px(6);
        const ae::Color white{235, 235, 235, 255}, orange{255, 92, 28, 255}, dim{62, 22, 8, 255};
        const ae::Color cyan{143, 216, 255, 255}, red{255, 48, 40, 255};
        const double now = seconds();
        const bool up = ast.shield_on();
        const float pulse = 0.5f + 0.5f * float(std::sin(now * 1.6 * 6.2831853));
        // A dark backing, so it reads on any art.
        ui.fill({cx - rail - ui.px(10), top - w * 1.4f, 2 * (rail + ui.px(10)), h + w * 3.6f}, ae::Color{0, 0, 0, 200});
        // The rails and, above, three bars across, as on the bezel.
        ui.fill({cx - rail - t, top - w * 0.9f, t, h + w * 1.1f}, white);
        ui.fill({cx + rail, top - w * 0.9f, t, h + w * 1.1f}, white);
        for (int k = 0; k < 3; ++k)
            ui.fill({cx - rail - ui.px(8), top - w * 0.9f - float(k) * ui.px(6) - t, 2 * rail + ui.px(16), t}, white);
        // The lights, bottom up: one per twentieth of the energy.
        constexpr int kLights = 20;
        const float gap = std::max(1.0f, ui.px(3)), lh = (h - gap * (kLights - 1)) / kLights;
        const float lit = gauge_shown * kLights;
        const bool low = target < 0.2f && target > 0.0f;
        const bool blink = low && std::fmod(now * 3.0, 1.0) < 0.5;
        for (int i = 0; i < kLights; ++i) {
            const SDL_FRect r{cx - w / 2, top + h - float(i + 1) * lh - float(i) * gap, w, lh};
            ui.fill(r, dim);
            const float k = std::clamp(lit - float(i), 0.0f, 1.0f);
            if (k <= 0.0f) continue;
            ae::Color c = low ? (blink ? red : orange) : orange;
            if (up) c = ae::Color{255, uint8_t(92 + 70 * pulse), uint8_t(28 + 60 * pulse), 255};
            ui.fill(r, c.alpha(k));
        }
        if (up) {
            const float m = ui.px(4);
            ui.outline({cx - w / 2 - m, top - m, w + 2 * m, h + 2 * m}, cyan.alpha(0.35f + 0.6f * pulse), t);
        }
        // Under it, the shield's sign in an orange box, as the bezel's signs.
        const float box = w + ui.px(10), by = top + h + w * 0.7f;
        ui.outline({cx - box / 2, by, box, box}, orange, std::max(1.0f, ui.px(3)));
        auto octagon = [&](float r, ae::Color c) {
            SDL_FPoint p[8];
            for (int i = 0; i < 8; ++i) {
                const float a = 6.2831853f * (float(i) + 0.5f) / 8.0f;
                p[i] = {cx + r * std::cos(a), by + box / 2 + r * std::sin(a)};
            }
            ui.polygon(p, 8, c);
        };
        octagon(box * 0.36f, up ? cyan : orange);
        octagon(box * 0.36f - std::max(1.0f, ui.px(3)), ae::Color{0, 0, 0, 255});
        const float s = box * 0.14f, sy = by + box / 2;
        ui.triangle({cx + s * 1.3f, sy}, {cx - s, sy - s * 0.9f}, {cx - s, sy + s * 0.9f}, up ? cyan : orange);
    }

    // Berzerk: the robots left in the room and its bonus, in the band at the
    // right of the game (within 16:9 of the game's height): a robot for each
    // of the room's, lit in the robots' colour while it stands, dark once
    // destroyed; under them the bonus (10 points a robot), dim until the
    // last one falls, then lit. Fades out between rooms.
    float counter_shown = 0.0f;
    int counter_left = 0, counter_total = 0;
    uint32_t counter_colour = 0;
    double bonus_since = -1.0;
    void draw_robot_counter(const SDL_FRect& g, const SDL_FRect& bounds) {
        if (!berzerk() || !settings.bz_counter) return;
        const bool on = board->game_running() && bz_fx.room_known();
        if (on) {
            if (bz_fx.robots_left() == 0 && counter_left > 0) bonus_since = seconds();
            counter_left = bz_fx.robots_left();
            counter_total = bz_fx.room_robots();
            counter_colour = bz_fx.robot_colour();
        } else if (!board->game_running()) {
            counter_total = 0;
        }
        counter_shown += ((on ? 1.0f : 0.0f) - counter_shown) * 0.15f;
        if (std::fabs((on ? 1.0f : 0.0f) - counter_shown) < 0.01f) counter_shown = on ? 1.0f : 0.0f;
        if (counter_shown <= 0.0f || counter_total <= 0) return;
        const float right = std::min(bounds.x + bounds.w, g.x + g.w / 2 + g.h * 8.0f / 9.0f);
        const float band = right - (g.x + g.w);
        if (band < ui.px(40)) return;
        const auto& bz = static_cast<const ae::Berzerk&>(*board);
        const std::vector<uint8_t> picture = ae::BerzerkFx::robot_picture(bz);
        const float k = counter_shown;
        const float cx = g.x + g.w + band / 2;
        const float panel_w = std::min(band * 0.78f, ui.px(190));
        constexpr int kCols = 2;
        const int rows_n = (counter_total + kCols - 1) / kCols;
        const float gap = panel_w * 0.10f;
        const float cell = std::max(1.0f, std::floor((panel_w - gap * (kCols + 1)) / float(kCols * 8)));
        const float icon_w = cell * 8, icon_h = cell * 11;
        const float label_h = ui.line_height(ae::Font::Small);
        const float score_h = ui.line_height(ae::Font::Heading);
        const float grid_h = float(rows_n) * icon_h + float(rows_n - 1) * gap * 0.7f;
        const float panel_h = gap + label_h + gap * 0.6f + grid_h + gap * 1.2f + label_h + score_h + gap;
        const float top = g.y + (g.h - panel_h) / 2;
        const ae::Theme& th = ui.th();
        ui.fill({cx - panel_w / 2, top, panel_w, panel_h}, ae::Color{0, 0, 0, uint8_t(255 * k)});
        ui.outline({cx - panel_w / 2, top, panel_w, panel_h}, ae::Color{0x20, 0x30, 0xA0, 255}.alpha(k),
                   std::max(1.0f, ui.px(2)));
        float y = top + gap;
        ui.text(ae::Font::Small, cx, y, ui.label(T("Robots", "Robots")), th.text.alpha(k), ae::Align::Center);
        y += label_h + gap * 0.6f;
        // The robots, lit while they stand.
        // (at full brightness: some levels' robots are dark)
        const int cr = int((counter_colour >> 16) & 255), cg = int((counter_colour >> 8) & 255), cb = int(counter_colour & 255);
        const int cm = std::max({cr, cg, cb, 1});
        const ae::Color lit{uint8_t(cr * 235 / cm), uint8_t(cg * 235 / cm), uint8_t(cb * 235 / cm), 255};
        const ae::Color dark{48, 48, 58, 255};
        std::array<std::string, 11> rows;
        std::array<const char*, 11> ptrs{};
        for (int j = 0; j < 11; ++j) {
            const uint8_t bits = picture.size() == 11 ? picture[size_t(j)] : uint8_t(j == 0 || j == 10 ? 0x3C : 0x7E);
            for (int i = 0; i < 8; ++i) rows[size_t(j)] += (bits & (0x80 >> i)) ? 'X' : '.';
            ptrs[size_t(j)] = rows[size_t(j)].c_str();
        }
        const float grid_w = float(kCols) * icon_w + float(kCols - 1) * gap;
        for (int n = 0; n < counter_total; ++n) {
            const int col = n % kCols, row = n / kCols;
            const float x = cx - grid_w / 2 + float(col) * (icon_w + gap);
            const float iy = y + float(row) * (icon_h + gap * 0.7f);
            ui.pixels(ptrs.data(), 11, x, iy, cell, (n < counter_left ? lit : dark).alpha(k));
        }
        y += grid_h + gap * 1.2f;
        // The bonus: dim until earned, then lit (a pulse for a moment).
        const bool earned = counter_left == 0;
        const double since = earned && bonus_since >= 0.0 ? seconds() - bonus_since : 99.0;
        const float pulse = since < 2.0 ? 0.5f + 0.5f * float(std::cos(since * 2.0 * 6.2831853)) : 1.0f;
        const ae::Color gold{255, 214, 72, 255};
        const ae::Color bonus_c = earned ? gold.alpha(k * (0.55f + 0.45f * pulse)) : ae::Color{90, 90, 100, 255}.alpha(k);
        ui.text(ae::Font::Small, cx, y, ui.label(T("Bonus", "Bonus")), bonus_c, ae::Align::Center);
        y += label_h;
        ui.text(ae::Font::Heading, cx, y, std::to_string(counter_total * ae::BerzerkFx::kRobotPoints), bonus_c,
                ae::Align::Center);
    }

    // Corner size of the game frame and the bezel: the theme's panel corners,
    // a bit larger to read on the big picture.
    float bezel_corner() const { return ui.px(ui.th().shape.panel_corner * 1.5f); }

    // The theme's outline (line in its corner shape, or corner brackets).
    void draw_bezel_frame(const SDL_FRect& r, float cut) {
        const ae::Theme& th = ui.th();
        const float t = std::max(1.0f, ui.px(th.shape.border));
        const ae::Frame frame = th.shape.panel_frame;
        if (frame == ae::Frame::Brackets) ui.frame_shape(r, cut, th.accent, t, frame, ui.px(34));
        else if (cut > 0.0f) ui.frame_shape(r, cut, th.panel_border, t, ae::Frame::Line, 0.0f);
    }

    // Galaxian's and Galaga's star fields, replaced by a parallax sky in the
    // style of Swarm Attack: shown when the game shows its stars, scrolling
    // with the game's time (still in a pause, backwards in a rewind), sliding
    // sideways against the ship. Galaga's sky follows the speed the game
    // gives its own stars (still, or rushing between stages).
    void draw_sky(const SDL_FRect& g) {
        const uint64_t now = SDL_GetTicksNS();
        const double dt = sky_ticks && !paused && !in_menu ? double(now - sky_ticks) / 1e9 : 0.0;
        sky_ticks = now;
        if (galaga()) {
            const auto& gg = static_cast<const ae::Galaga&>(*board);
            if (!gg.stars_on()) return;
            // The game's stars move a whole pixel per frame at most speeds:
            // glide between the last two frames like the sprites.
            double scroll = double(gg.star_scroll());
            if (interpolating()) scroll -= double(gg.last_star_step()) * (1.0 - frame_alpha);
            sky.set_time(scroll / ae::ParallaxStars::kReferenceHz);
            if (const auto x = gg.fighter_place()) galaga_ship = *x;
            sky.steer(galaga_ship, std::min(dt, 0.1));
        } else {
            const auto& gal = static_cast<const ae::Galaxian&>(*board);
            if (!gal.stars_on()) return;
            sky.set_time(display_time() / ae::Galaxian::kRefreshHz);
            sky.steer(gal.sound_places().ship, std::min(dt, 0.1));
        }
        const int w = std::max(1, int(std::lround(g.w))), h = std::max(1, int(std::lround(g.h)));
        if (!sky_texture || w != sky_w || h != sky_h) {
            if (sky_texture) SDL_DestroyTexture(sky_texture);
            sky_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            sky_w = w;
            sky_h = h;
            if (!sky_texture) return;
            SDL_SetTextureScaleMode(sky_texture, SDL_SCALEMODE_NEAREST);
        }
        int out_w = 0, out_h = 0;
        SDL_GetCurrentRenderOutputSize(renderer, &out_w, &out_h);
        sky_pixels.resize(size_t(w) * size_t(h));
        sky.render(sky_pixels.data(), w, h, ae::ParallaxStars::texel_scale(out_h));
        SDL_UpdateTexture(sky_texture, nullptr, sky_pixels.data(), w * int(sizeof(uint32_t)));
        SDL_SetTextureBlendMode(sky_texture, SDL_BLENDMODE_NONE);
        const SDL_FRect dst{std::round(g.x), std::round(g.y), float(w), float(h)};
        SDL_RenderTexture(renderer, sky_texture, nullptr, &dst);
    }

    void draw_game_texture() {
        const SDL_FRect& g = layout.game;
        if (const ae::VectorList* lines = vector_lines()) {
            // Redrawn when the picture's size on the screen changes.
            const int w = std::max(1, int(std::lround(g.w))), h = std::max(1, int(std::lround(g.h)));
            if (w != vec_target_w || h != vec_target_h) {
                vec_target_w = w;
                vec_target_h = h;
                upload_vector_frame(*lines);
            }
            if (!texture) return;
            if (!settings.crt) {
                SDL_SetTextureBlendMode(texture, game_added() ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_NONE);
                SDL_RenderTexture(renderer, texture, nullptr, &g);
                return;
            }
            // The CRT look of a vector monitor: the texture is already at
            // the picture's size on the screen; only the curve and vignette.
            ae::CrtParams p;
            p.scanlines = p.mask = p.glow = 0;
            p.curve = settings.crt_curve;
            p.vignette = settings.crt_vignette;
            p.additive = game_added();
            p.factor = 1;
            crt.draw(renderer, texture, vec_tex_w, vec_tex_h, g, p);
            return;
        }
        if (parallax_sky()) draw_sky(g);
        if (settings.crt) {
            ae::CrtParams p;
            p.scanlines = settings.crt_scanlines;
            p.mask = settings.crt_mask;
            p.glow = settings.crt_glow;
            p.curve = settings.crt_curve;
            p.vignette = settings.crt_vignette;
            p.additive = game_added();
            crt.draw(renderer, texture, pic_w(), pic_h(), g, p);
            return;
        }
        const SDL_BlendMode over = game_added() ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_NONE;
        SDL_SetTextureBlendMode(texture, over);
        const int tw = pic_w() * texture_factor, th = pic_h() * texture_factor;
        float scale = g.w / float(tw);
        bool integer = std::fabs(scale - std::round(scale)) < 0.01f;
        if (integer || scale < 1.0f) {
            SDL_RenderTexture(renderer, texture, nullptr, &g);
            return;
        }
        // Sharp scaling: nearest to the next integer size, then smooth down.
        int k = std::clamp(int(std::ceil(scale)), 1, 8);
        if (!upscaled || upscaled_w != tw * k || upscaled_h != th * k) {
            if (upscaled) SDL_DestroyTexture(upscaled);
            upscaled = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, tw * k, th * k);
            if (upscaled) SDL_SetTextureScaleMode(upscaled, SDL_SCALEMODE_LINEAR);
            upscaled_w = tw * k;
            upscaled_h = th * k;
        }
        if (!upscaled) {
            SDL_RenderTexture(renderer, texture, nullptr, &g);
            return;
        }
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        SDL_SetRenderTarget(renderer, upscaled);
        SDL_RenderTexture(renderer, texture, nullptr, nullptr);
        SDL_SetRenderTarget(renderer, nullptr);
        SDL_SetTextureScaleMode(texture, texture_linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(upscaled, over);
        SDL_RenderTexture(renderer, upscaled, nullptr, &g);
    }

    // On-screen info, at the far left of the window (right of the panel when
    // the panel sits on the left): the frame rate alone, or every detail.
    void draw_stats() {
        const ae::Theme& th = ui.th();
        const float m = ui.px(22);
        float lh = ui.line_height(ae::Font::Small);
        float x = (layout.side && settings.menu_left ? layout.panel.x + layout.panel.w + m : 0) + ui.px(8);
        float y = ui.px(8);
        if (settings.show_stats == 1) {
            char fps[32];
            SDL_snprintf(fps, sizeof fps, "%d fps", perf.draws_per_s);
            ui.fill({x - ui.px(4), y - ui.px(2), ui.measure(ae::Font::Small, fps).x + ui.px(8), lh + ui.px(4)},
                    ae::Color{0, 0, 0, 170});
            ui.text(ae::Font::Small, x, y, fps, th.text);
            return;
        }
        char lines[5][112];
        SDL_snprintf(lines[0], sizeof lines[0], "%.2f Hz %s, %s", double(pacer.refresh),
                     pacer.locked ? T("calé écran", "locked") : T("minuterie", "timer"), renderer_name.c_str());
        SDL_snprintf(lines[1], sizeof lines[1], T("jeu %.2f/s, audio %d ms", "game %.2f/s, audio %d ms"),
                     measured_fps, audio.queued_samples() * 1000 / kAudioRate);
        SDL_snprintf(lines[2], sizeof lines[2], T("délai %d ms, volume %d", "delay %d ms, volume %d"),
                     settings.frame_delay_ms, settings.volume);
        SDL_snprintf(lines[3], sizeof lines[3],
                     T("émul %.1f, image %.1f, rendu %.1f, attente %.1f ms", "emu %.1f, picture %.1f, render %.1f, wait %.1f ms"),
                     perf.emulate_ms, perf.image_ms, perf.render_ms, perf.present_ms);
        SDL_snprintf(lines[4], sizeof lines[4], T("%d images/s, %d ratées, pire écart %.1f ms", "%d frames/s, %d missed, worst gap %.1f ms"),
                     perf.draws_per_s, perf.missed_per_s, perf.worst_ms);
        float w = 0;
        for (auto& l : lines) w = std::max(w, ui.measure(ae::Font::Small, l).x);
        ui.fill({x - ui.px(4), y - ui.px(2), w + ui.px(8), lh * 5 + ui.px(4)}, ae::Color{0, 0, 0, 170});
        for (int i = 0; i < 5; ++i) ui.text(ae::Font::Small, x, y + lh * float(i), lines[i], th.text);
    }

    // Score, high score, lives and players in four boxes.
    float draw_info(float x, float y, float w) {
        const ae::Theme& th = ui.th();
        const float gap = ui.px(12);
        const float bw = (w - gap) / 2, bh = ui.line_height(ae::Font::Small) + ui.line_height(ae::Font::Score) +
                                               ui.px(20);
        auto box = [&](float bx, float by, const char* label, const std::string& value, const ae::Color* tint = nullptr) {
            ui.field_box({bx, by, bw, bh});
            if (th.shape.box_stripe) {
                const float cut = std::min(ui.px(th.shape.panel_corner), bh / 2);
                ui.fill({bx, by + cut, ui.px(4), bh - 2 * cut}, th.accent);
            }
            ui.text(ae::Font::Small, bx + ui.px(16), by + ui.px(5), ui.label(label), th.muted);
            ui.text(ae::Font::Score, bx + ui.px(16), by + ui.px(12) + ui.line_height(ae::Font::Small), value, tint ? *tint : th.text);
        };
        bool running_game = game_running();
        box(x, y, second_player_turn() && running_game ? T("Score J2", "Score P2") : T("Score", "Score"),
            score_text(game_started ? current_score() : 0));
        box(x + bw + gap, y, T("Record", "High score"),
            score_text(std::max(best_score(), game_started ? board->high_score() : 0)));
        if (llander()) {
            // No ships and one player: the fuel left, and the mission.
            const auto& ll = static_cast<const ae::LunarLander&>(*board);
            // Low fuel: the number blinks red.
            static const ae::Color kAlarm{255, 74, 58, 255};
            const bool alarm = lander_fuel_alarm() && std::fmod(seconds(), 0.5) < 0.25;
            box(x, y + bh + gap, T("Carburant", "Fuel"), running_game ? std::to_string(ll.fuel()) : std::string("-"), alarm ? &kAlarm : nullptr);
            const std::string missions[4] = {T("Entraînement", "Training"), T("Cadet", "Cadet"), T("Prime", "Prime"),
                                             T("Commandant", "Command")};
            const int k = ll.mission();
            box(x + bw + gap, y + bh + gap, T("Mission", "Mission"), running_game && k >= 0 ? missions[k] : std::string("-"));
            return 2 * bh + gap;
        }
        std::string lives = running_game ? std::to_string(current_lives()) : std::string("-");
        box(x, y + bh + gap, T("Vies", "Lives"), lives);
        box(x + bw + gap, y + bh + gap, T("Joueurs", "Players"), running_game ? std::to_string(player_count()) : "-");
        return 2 * bh + gap;
    }

    // The hotkey drawn in the help: Select, unless a game action took it.
    SDL_GamepadButton hotkey_glyph_button() const {
        return select_is_hotkey() ? SDL_GAMEPAD_BUTTON_BACK : SDL_GAMEPAD_BUTTON_GUIDE;
    }

    struct HintItem {
        std::vector<ae::Glyph> glyphs;
        std::string text;
    };

    std::vector<HintItem> hint_items() {
        std::vector<HintItem> h;
        const bool p = show_pad(), j = show_joy();
        auto K = [this](SDL_Scancode s) { return key_glyph(s); };
        auto B = [this](SDL_GamepadButton b) { return pad_glyph(b); };
        auto J = [this](ae::JoyRole r) { return joy_glyph(r); };
        // The same command on each device: keyboard key, gamepad button, joystick role.
        auto C = [&](SDL_Scancode k, SDL_GamepadButton b, ae::JoyRole r) { return j ? J(r) : p ? B(b) : K(k); };
        const ae::Glyph dpad_v{ae::Glyph::DpadVertical}, dpad_h{ae::Glyph::DpadHorizontal};
        if (initials_active()) {
            if (p || j) {
                // Most useful first: what does not fit is left out (the page explains the rest).
                h.push_back({{dpad_v}, T("Lettre", "Letter")});
                h.push_back({{C(SDL_SCANCODE_RETURN, confirm_button(), ae::JoyRole::Fire)}, T("Suivante", "Next")});
                h.push_back({{C(SDL_SCANCODE_RETURN, SDL_GAMEPAD_BUTTON_START, ae::JoyRole::Menu)}, T("Enregistrer", "Save")});
                h.push_back({{C(SDL_SCANCODE_ESCAPE, cancel_button(), ae::JoyRole::Back)}, T("Retour", "Back")});
            } else {
                h.push_back({{K(SDL_SCANCODE_UP), K(SDL_SCANCODE_DOWN)}, T("Lettre", "Letter")});
                h.push_back({{K(SDL_SCANCODE_RETURN)}, T("Enregistrer", "Save")});
                h.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Passer", "Skip")});
            }
            return h;
        }
        const ae::Glyph select = C(SDL_SCANCODE_RETURN, confirm_button(), ae::JoyRole::Fire);
        const ae::Glyph cancel = C(SDL_SCANCODE_ESCAPE, cancel_button(), ae::JoyRole::Back);
        if (selecting && !about) {
            if (confirm) {
                h.push_back({{select}, T("Valider", "Select")});
                h.push_back({{cancel}, T("Annuler", "Cancel")});
                return h;
            }
            if (p || j) h.push_back({{dpad_h, dpad_v}, T("Choisir", "Move")});
            else h.push_back({{K(SDL_SCANCODE_LEFT), K(SDL_SCANCODE_RIGHT)}, T("Choisir", "Move")});
            h.push_back({{select}, T("Jouer", "Play")});
            h.push_back({{cancel}, rom_loaded && game_started ? T("Retour", "Back") : T("Quitter", "Quit")});
            return h;
        }
        if (about) {
            if (p || j) h.push_back({{dpad_v, dpad_h}, T("Choisir", "Move")});
            else h.push_back({{K(SDL_SCANCODE_UP), K(SDL_SCANCODE_DOWN)}, T("Choisir", "Move")});
            h.push_back({{select}, T("Valider", "Select")});
            h.push_back({{cancel}, T("Fermer", "Close")});
        } else if (confirm) {
            h.push_back({{select}, T("Valider", "Select")});
            h.push_back({{cancel}, T("Annuler", "Cancel")});
        } else if (in_menu && (capture_key_for || capture_button_for || capture_joy_for)) {
            h.push_back({{}, capture_key_for      ? T("Appuie sur une touche", "Press a key")
                             : capture_button_for ? T("Appuie sur un bouton", "Press a button")
                                                  : T("Appuie sur un bouton du joystick", "Press a joystick button")});
            h.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Annuler", "Cancel")});
        } else if (in_menu) {
            const MenuItem& it = current_page().items[size_t(current_page().cursor)];
            if (p || j) h.push_back({{dpad_v}, T("Choisir", "Move")});
            else h.push_back({{K(SDL_SCANCODE_UP), K(SDL_SCANCODE_DOWN)}, T("Choisir", "Move")});
            if (it.adjust && it.is_enabled()) {
                if (p || j) h.push_back({{dpad_h}, T("Régler", "Change")});
                else h.push_back({{K(SDL_SCANCODE_LEFT), K(SDL_SCANCODE_RIGHT)}, T("Régler", "Change")});
            }
            h.push_back({{select}, T("Valider", "Select")});
            if (stack.size() > 1 || game_started) h.push_back({{cancel}, T("Retour", "Back")});
        } else if (j) {
            h.push_back({{J(ae::JoyRole::Back)}, T("Menu", "Menu")});
            h.push_back({{J(ae::JoyRole::Menu)}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
        } else if (p) {
            const ae::Glyph hk = B(hotkey_glyph_button());
            h.push_back({{B(SDL_GAMEPAD_BUTTON_START)}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
            h.push_back({{hk, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "Menu"});
            h.push_back({{hk, B(SDL_GAMEPAD_BUTTON_START)}, T("Quitter", "Quit")});
        } else {
            h.push_back({{K(SDL_SCANCODE_F1)}, T("Menu", "Menu")});
            h.push_back({{K(SDL_SCANCODE_P)}, paused ? T("Reprendre", "Resume") : T("Pause", "Pause")});
            h.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Quitter", "Quit")});
            h.push_back({{K(SDL_SCANCODE_F)}, T("Plein écran", "Fullscreen")});
        }
        return h;
    }

    void draw_hint_bar(float x, float y, float w, float h) {
        const ae::Theme& th = ui.th();
        ui.fill({x, y, w, std::max(1.0f, ui.px(2))}, th.bar_line);
        float gh = ui.px(34);
        float cy = y + h / 2 + ui.px(2);
        float cx = x;
        float lh = ui.line_height(ae::Font::Small);
        for (const HintItem& it : hint_items()) {
            float need = ui.measure(ae::Font::Small, it.text).x;
            for (const auto& g : it.glyphs) need += ui.glyph_width(gh, g) + ui.px(6);
            if (cx + need > x + w) break;
            for (const auto& g : it.glyphs) cx += ui.glyph(cx, cy, gh, g) + ui.px(6);
            cx += ui.px(4);
            cx += ui.text(ae::Font::Small, cx, cy - lh / 2, it.text, th.text);
            cx += ui.px(28);
        }
    }

    // Rewinding or fast forwarding: two arrows and a word near the top of the game.
    void draw_time_badge(const SDL_FRect& g) {
        if (time_mode == TimeMode::Normal || !game_started) return;
        const ae::Theme& th = ui.th();
        const bool back = time_mode == TimeMode::Rewind;
        std::string word = back ? (rewind_at_start ? T("Début du retour", "Rewind limit") : T("Retour", "Rewind"))
                                : "x" + std::to_string(std::clamp(settings.fast_forward, 2, 8));
        word = ui.label(word);
        const float lh = ui.line_height(ae::Font::Heading);
        const float a = lh * 0.55f;            // arrow size
        const float tw = ui.measure(ae::Font::Heading, word).x;
        const float pad_x = ui.px(14), gap = ui.px(10);
        const float w = 2 * a + gap + tw + 2 * pad_x, h = lh + ui.px(8);
        // Under the score lines, above the invaders' starting rows.
        const float x = g.x + (g.w - w) / 2, y = g.y + g.h * 0.165f;
        ui.fill({x, y, w, h}, ae::Color{0, 0, 0, 225});
        ui.outline({x, y, w, h}, th.accent, std::max(1.0f, ui.px(2)));
        const float cy = y + h / 2;
        float ax = x + pad_x;
        const ae::Color c = th.accent;
        for (int i = 0; i < 2; ++i, ax += a) {
            if (back) ui.triangle({ax + a, cy - a / 2 * 1.2f}, {ax + a, cy + a / 2 * 1.2f}, {ax, cy}, c);
            else ui.triangle({ax, cy - a / 2 * 1.2f}, {ax, cy + a / 2 * 1.2f}, {ax + a, cy}, c);
        }
        ui.text(ae::Font::Heading, ax + gap, y + (h - lh) / 2, word, th.title);
    }

    // While playing: the controls, with the glyphs of the last device used.
    void draw_controls_help(float x, float y, float w, float bottom) {
        const ae::Theme& th = ui.th();
        ui.text(ae::Font::Heading, x, y, ui.label(T("Commandes", "Controls")), th.title);
        y += ui.line_height(ae::Font::Heading) + ui.px(10);
        bool p = show_pad();
        float gh = ui.px(36), row = std::max(gh, ui.line_height(ae::Font::Body)) + ui.px(10);
        auto act = [&](ae::Action a) {
            return p ? pad_glyph(settings.buttons[size_t(a)]) : key_glyph(settings.keys[size_t(a)]);
        };
        std::vector<std::pair<std::vector<ae::Glyph>, std::string>> rows;
        const bool four = info().four_way;
        if (p && four) rows.push_back({{ae::Glyph{ae::Glyph::DpadHorizontal}, ae::Glyph{ae::Glyph::DpadVertical}, ae::Glyph{ae::Glyph::Stick}}, T("Déplacer", "Move")});
        else if (p) rows.push_back({{ae::Glyph{ae::Glyph::DpadHorizontal}, ae::Glyph{ae::Glyph::Stick}}, T("Déplacer", "Move")});
        else if (four) rows.push_back({{act(ae::Action::Left), act(ae::Action::Right), act(ae::Action::Up), act(ae::Action::Down)}, T("Déplacer", "Move")});
        else rows.push_back({{act(ae::Action::Left), act(ae::Action::Right)}, T("Déplacer", "Move")});
        if (info().has_button(0)) rows.push_back({{act(ae::Action::Fire)}, T("Tirer", "Fire")});
        if (info().has_button(1)) rows.push_back({{act(ae::Action::Thrust)}, T("Poussée", "Thrust")});
        if (info().has_button(2)) rows.push_back({{act(ae::Action::Shield)}, action_name(ae::Action::Shield)});
        rows.push_back({{act(ae::Action::Start1)}, action_name(ae::Action::Start1)});
        rows.push_back({{act(ae::Action::Start2)}, action_name(ae::Action::Start2)});
        // The shortcuts, RetroBat's: hotkey (Select) + a button on a gamepad.
        const ae::Glyph hk = pad_glyph(hotkey_glyph_button());
        auto P = [this](SDL_GamepadButton b) { return pad_glyph(b); };
        auto K = [this](SDL_Scancode sc) { return key_glyph(sc); };
        if (settings.rewind_seconds > 0) {
            if (p) rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_DPAD_LEFT)}, T("Retour arrière", "Rewind")});
            else rows.push_back({{K(SDL_SCANCODE_BACKSPACE)}, T("Retour arrière", "Rewind")});
        }
        if (p) rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)}, T("Avance rapide", "Fast forward")});
        else rows.push_back({{K(SDL_SCANCODE_L)}, T("Avance rapide", "Fast forward")});
        if (p) {
            rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_WEST), P(SDL_GAMEPAD_BUTTON_NORTH)}, T("Sauver / charger l'état", "Save / load state")});
            rows.push_back({{hk, ae::Glyph{ae::Glyph::DpadVertical}}, T("Emplacement", "Slot")});
            rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_RIGHT_STICK)}, T("Capture d'écran", "Screenshot")});
            rows.push_back({{hk, P(SDL_GAMEPAD_BUTTON_START)}, T("Quitter", "Quit")});
        } else {
            rows.push_back({{K(SDL_SCANCODE_F2), K(SDL_SCANCODE_F4)}, T("Sauver / charger l'état", "Save / load state")});
            rows.push_back({{K(SDL_SCANCODE_F6), K(SDL_SCANCODE_F7)}, T("Emplacement", "Slot")});
            rows.push_back({{K(SDL_SCANCODE_F8)}, T("Capture d'écran", "Screenshot")});
            rows.push_back({{K(SDL_SCANCODE_ESCAPE)}, T("Quitter", "Quit")});
        }
        // Labels line up after the widest group of glyphs.
        float column = 0.0f;
        for (const auto& [glyphs, label] : rows) {
            float gw = 0.0f;
            for (const auto& g : glyphs) gw += ui.glyph_width(gh, g) + ui.px(6);
            column = std::max(column, gw);
        }
        column += ui.px(16);
        for (const auto& [glyphs, label] : rows) {
            if (y + row > bottom) break;
            float cx = x;
            for (const auto& g : glyphs) cx += ui.glyph(cx, y + row / 2, gh, g) + ui.px(6);
            ui.text(ae::Font::Body, x + column, y + (row - ui.line_height(ae::Font::Body)) / 2, label, th.text);
            y += row;
        }

        // A button for the mouse.
        float bh = ui.px(58);
        if (y + ui.px(16) + bh <= bottom) {
            SDL_FRect r{x, y + ui.px(16), w, bh};
            ae::Ui::ButtonState st;
            st.hovered = hover_item == kHitOpenMenu;
            ui.button(r, T("Menu", "Menu"), "", ae::Glyph{}, st, seconds());
            hits.push_back({r, kHitOpenMenu});
        }
    }

    int hover_item = -100;

    // The ten best scores, from y; returns the height used.
    float draw_score_table(float x, float y, float w, float avail) {
        const ae::Theme& th = ui.th();
        ae::Font f = ae::Font::Body;
        float row = ui.line_height(f) + ui.px(4);
        const float head = ui.line_height(ae::Font::Small) + ui.px(6);
        if (head + row * ae::Scoreboard::kSize > avail) {
            f = ae::Font::Small;
            row = std::max(ui.line_height(f), (avail - head) / float(ae::Scoreboard::kSize));
        }
        const float lh = ui.line_height(f);
        const float c_rank = x + ui.px(26), c_name = x + w * 0.32f, c_score = x + w - ui.px(10);
        ui.text(ae::Font::Small, c_rank, y, ui.label(T("Rang", "Rank")), th.muted);
        ui.text(ae::Font::Small, c_name, y, ui.label(T("Initiales", "Initials")), th.muted);
        ui.text(ae::Font::Small, c_score, y, ui.label(T("Score", "Score")), th.muted, ae::Align::Right);
        y += head;
        const auto& e = scoreboard.entries();
        const float pulse = 0.5f + 0.5f * float(std::sin(seconds() * 5.0));
        for (int i = 0; i < ae::Scoreboard::kSize; ++i) {
            const float ry = y + row * float(i), ty = ry + (row - lh) / 2;
            const bool has = i < int(e.size());
            const bool fresh = has && std::find(fresh_ranks.begin(), fresh_ranks.end(), i) != fresh_ranks.end();
            if (fresh) {
                ae::Color bar = th.accent;
                bar.a = uint8_t(40 + 60 * pulse);
                ui.fill({x, ry, w, row}, bar);
                const float a = row * 0.22f, cy = ry + row / 2;
                ui.triangle({x + ui.px(6), cy - a}, {x + ui.px(6), cy + a}, {x + ui.px(6) + a * 1.4f, cy}, th.accent);
            } else if (i % 2 == 0) {
                ae::Color band = th.field_dim;
                band.a = uint8_t(band.a / 2);
                ui.fill({x, ry, w, row}, band);
            }
            const ae::Color c = !has ? th.muted : (fresh || i == 0) ? th.accent : th.text;
            char rank[8];
            SDL_snprintf(rank, sizeof rank, "%02d", i + 1);
            ui.text(f, c_rank, ty, rank, c);
            ui.text(f, c_name, ty, has ? e[size_t(i)].initials : "- - -", c);
            ui.text(f, c_score, ty, has ? score_text(e[size_t(i)].score) : std::string("----"), c, ae::Align::Right);
        }
        return head + row * float(ae::Scoreboard::kSize);
    }

    // The three letters, as big tiles, with Save and Skip under them.
    void draw_initials(float x, float y, float w, float bottom) {
        if (!initials) return;
        const ae::Theme& th = ui.th();
        const double t = seconds();
        const float gap = ui.px(22);
        const float tw = std::min(ui.px(124), (w - 2 * gap) / 3), tht = tw * 1.3f;
        const float arrow = ui.px(14);
        float tx = x + (w - 3 * tw - 2 * gap) / 2;
        y += arrow + ui.px(10);
        const float glow = 0.5f + 0.5f * float(std::sin(t * 6.0));
        for (int i = 0; i < 3; ++i) {
            SDL_FRect r{tx + float(i) * (tw + gap), y, tw, tht};
            const bool on = i == initials->cursor();
            if (on) {
                ui.shape_fill(r, th.focus_top, th.focus_bottom, 0.0f, ui.px(th.shape.panel_corner));
                ae::Color b = th.focus_border;
                b.a = uint8_t(150 + 105 * glow);
                ui.shape_outline(r, b, std::max(2.0f, ui.px(3)), 0.0f, ui.px(th.shape.panel_corner));
                const float mx = r.x + r.w / 2;
                ui.triangle({mx - arrow, r.y - ui.px(8)}, {mx + arrow, r.y - ui.px(8)}, {mx, r.y - ui.px(8) - arrow},
                            th.accent);
                const float by = r.y + r.h + ui.px(8);
                ui.triangle({mx - arrow, by}, {mx + arrow, by}, {mx, by + arrow}, th.accent);
            } else {
                ui.field_box(r);
            }
            const std::string letter(1, initials->text()[size_t(i)]);
            const float lh = ui.line_height(ae::Font::Title);
            ui.text(ae::Font::Title, r.x + r.w / 2, r.y + (r.h - lh) / 2, letter, on ? th.focus_text : th.text,
                    ae::Align::Center);
            hits.push_back({r, kHitInitialsLetter - i});
        }
        y += tht + arrow + ui.px(26);
        const std::string help = show_joy()
            ? T("Le joystick change la lettre (haut, bas) et la place (gauche, droite). Le bouton de tir passe à "
                "la lettre suivante et enregistre sur la dernière, le bouton Retour revient en arrière.",
                "The stick changes the letter (up, down) and the place (left, right). The fire button moves on "
                "and saves on the last letter, the Back button goes back.")
            : show_pad()
            ? T("Haut et bas changent la lettre, gauche et droite la place. A passe à la lettre suivante et "
                "enregistre sur la dernière, B revient en arrière.",
                "Up and down change the letter, left and right the place. A moves on and saves on the last "
                "letter, B goes back.")
            : T("Tape tes initiales, ou choisis chaque lettre avec haut et bas, la place avec gauche et droite. "
                "Entrée enregistre.",
                "Type your initials, or pick each letter with up and down, the place with left and right. "
                "Enter saves.");
        y += ui.paragraph(ae::Font::Small, x, y, w, help, th.muted) + ui.px(20);
        const float bh = ui.px(56);
        if (y + bh > bottom) return;
        const float bw = (w - ui.px(16)) / 2;
        for (int i = 0; i < 2; ++i) {
            SDL_FRect r{x + float(i) * (bw + ui.px(16)), y, bw, bh};
            const int code = i == 0 ? kHitInitialsSave : kHitInitialsSkip;
            ae::Ui::ButtonState st;
            st.hovered = hover_item == code;
            ui.button(r, i == 0 ? T("Enregistrer", "Save") : T("Passer", "Skip"), "", ae::Glyph{}, st, t);
            hits.push_back({r, code});
        }
    }

    // In the attract mode, the panel shows the controls and the best scores in turn.
    bool attract_scores_turn() const {
        return !scoreboard.entries().empty() && game_started && !game_running() && !launcher.busy() &&
               std::fmod(seconds(), 20.0) >= 10.0;
    }

    void draw_menu_page(float x, float y, float w, float bottom) {
        const ae::Theme& th = ui.th();
        MenuPage& p = current_page();
        ui.text_shadowed(ae::Font::Heading, x, y, ui.label(p.title), th.title, th.title_shadow,
                         ui.px(th.shape.shadow_offset * 0.5f));
        y += ui.line_height(ae::Font::Heading) + ui.px(6);
        if (p.note) {
            std::string n = p.note();
            if (!n.empty()) {
                ui.text(ae::Font::Small, x, y, n, th.muted);
                y += ui.line_height(ae::Font::Small);
            }
        }
        y += ui.px(10);
        if (p.body && (stack.back() != Page::Rom || !rom_loaded)) {
            const std::string b = p.body();
            if (!b.empty()) y += ui.paragraph(ae::Font::Small, x, y, w, b, th.text) + ui.px(16);
        }
        if (stack.back() == Page::Initials) {
            draw_initials(x, y, w, bottom);
            return;
        }
        if (stack.back() == Page::Scores) {
            const float button = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
            y += draw_score_table(x, y, w, bottom - y - button - ui.px(20)) + ui.px(20);
        }

        const float bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
        const float gap = ui.px(10);
        if (p.columns > 1) {
            draw_menu_grid(p, x, y, w, bh, gap);
            return;
        }
        const float hh = ui.line_height(ae::Font::Small) + ui.px(8); // group title row
        int n = int(p.items.size());
        auto row_h = [&](int i) { return p.items[size_t(i)].header ? hh : bh; };
        // How many rows from first fit above bottom.
        auto fit_from = [&](int first) {
            float used = 0;
            int k = first;
            while (k < n && used + row_h(k) <= bottom - y + ui.px(1)) used += row_h(k++) + gap;
            return std::max(1, k - first);
        };
        if (p.cursor < p.scroll) p.scroll = p.cursor;
        // Keep the group title above the focused line in view.
        if (p.scroll == p.cursor && p.scroll > 0 && p.items[size_t(p.scroll - 1)].header) --p.scroll;
        while (p.scroll < n - 1 && p.cursor >= p.scroll + fit_from(p.scroll)) ++p.scroll;
        // Fill the panel when scrolled too far down.
        while (p.scroll > 0 && fit_from(p.scroll - 1) >= n - (p.scroll - 1) && p.cursor >= p.scroll - 1) --p.scroll;
        int visible = fit_from(p.scroll);
        // A group title is never the last line shown, away from its lines.
        while (visible > 1 && p.items[size_t(p.scroll + visible - 1)].header) --visible;
        const double t = seconds();
        for (int i = p.scroll; i < std::min(n, p.scroll + visible); ++i) {
            const MenuItem& it = p.items[size_t(i)];
            if (it.header) {
                const float ty = y + hh - ui.line_height(ae::Font::Small) - ui.px(4);
                ui.text(ae::Font::Small, x + ui.px(4), ty, ui.label(it.label()), th.muted);
                ui.fill({x, y + hh - ui.px(2), w, std::max(1.0f, ui.px(1.5f))}, th.panel_border);
                y += hh + gap;
                continue;
            }
            SDL_FRect r{x, y, w, bh};
            ae::Ui::ButtonState st;
            st.focused = i == p.cursor && !confirm && !about;
            st.hovered = i == hover_item;
            st.enabled = it.is_enabled();
            st.adjustable = bool(it.adjust);
            if (it.slider) st.slider = it.slider();
            st.submenu = it.submenu;
            st.flag = it.flag;
            if (it.value_flag) st.value_flag = it.value_flag();
            st.checked = it.checked && it.checked();
            ae::Glyph g = it.glyph ? it.glyph() : ae::Glyph{};
            std::string value = it.value ? it.value() : std::string();
            ui.button(r, it.label(), value, g, st, t);
            Hit hit{r, i};
            if (it.slide) {
                const SDL_FRect tr = ui.slider_track(r);
                hit.slide_x0 = tr.x;
                hit.slide_x1 = tr.x + tr.w;
            } else if (it.adjust) { // left third of the value area decreases
                hit.minus_x0 = r.x + r.w * 0.55f;
                hit.minus_x1 = r.x + r.w * 0.72f;
            }
            hits.push_back(hit);
            y += bh + gap;
        }
        // More items above or below.
        float a = ui.px(9);
        float mx = x + w / 2;
        if (p.scroll + visible < n) {
            float yy = y - gap + ui.px(4);
            ui.triangle({mx - a, yy}, {mx + a, yy}, {mx, yy + a}, th.accent);
        }
    }

    // A grid of buttons (the languages), the last one (Back) across the width.
    void draw_menu_grid(MenuPage& p, float x, float y, float w, float bh, float gap) {
        const int count = int(p.items.size()) - 1, cols = p.columns;
        const float cw = (w - gap * float(cols - 1)) / float(cols);
        const double t = seconds();
        for (int i = 0; i <= count; ++i) {
            const MenuItem& it = p.items[size_t(i)];
            const int row = i < count ? i / cols : (count + cols - 1) / cols;
            const SDL_FRect r = i < count ? SDL_FRect{x + float(i % cols) * (cw + gap), y + float(row) * (bh + gap), cw, bh}
                                          : SDL_FRect{x, y + float(row) * (bh + gap), w, bh};
            ae::Ui::ButtonState st;
            st.focused = i == p.cursor && !confirm && !about;
            st.hovered = i == hover_item;
            st.enabled = it.is_enabled();
            st.flag = it.flag;
            st.checked = it.checked && it.checked();
            ui.button(r, it.label(), std::string(), ae::Glyph{}, st, t);
            hits.push_back(Hit{r, i});
        }
        p.scroll = 0;
    }

    void draw_confirm(float x, float y, float w) {
        const ae::Theme& th = ui.th();
        float inset = ui.px(24);
        float qh = ui.paragraph(ae::Font::Body, -10000, -10000, w - 2 * inset, confirm->question, th.text);
        float bh = ui.px(56);
        float h = inset + qh + ui.px(20) + bh + inset;
        SDL_FRect box{x, y, w, h};
        ui.dialog_box(box);
        ui.paragraph(ae::Font::Body, x + inset, y + inset, w - 2 * inset, confirm->question, th.text);
        float bw = (w - 2 * inset - ui.px(16)) / 2, by = y + inset + qh + ui.px(20);
        const double t = seconds();
        for (int i = 0; i < 2; ++i) {
            SDL_FRect r{x + inset + float(i) * (bw + ui.px(16)), by, bw, bh};
            ae::Ui::ButtonState st;
            st.focused = confirm->choice == i;
            st.hovered = hover_item == (i == 0 ? kHitConfirmYes : kHitConfirmNo);
            ui.button(r, i == 0 ? T("Oui", "Yes") : T("Non", "No"), "", ae::Glyph{}, st, t);
            hits.push_back({r, i == 0 ? kHitConfirmYes : kHitConfirmNo});
        }
    }

    // The About window, modelled on Swarm Attack's: the author's photo (a
    // link to his GitHub profile), the logo, a few facts, the project link,
    // then GitHub profile / GitHub project / Close. Drawn in the theme's
    // colours, fonts, corners, frame and focus mark, over a veil.
    void draw_about() {
        const ae::Theme& th = ui.th();
        const double t = seconds();
        const ae::Color solid = th.panel.with_alpha(255);
        const float lw = layout.w, lh = layout.h;
        hits.push_back({{0, 0, lw, lh}, kHitAboutVeil});
        ui.fill({0, 0, lw, lh}, th.backdrop_edge.with_alpha(200));

        const float margin = ui.px(40), gap = ui.px(36);
        const float ww = std::min(ui.px(1240), lw - ui.px(40));
        const float photo_w = std::round(std::min(ui.px(250), ww * 0.27f)), photo_h = std::round(photo_w * 1.425f);
        const float info_w = ww - 2 * margin - photo_w - gap;
        const float small = ui.line_height(ae::Font::Small);
        auto measure_par = [&](const std::string& s, float width) {
            return ui.paragraph(ae::Font::Small, -10000, -10000, width, s, th.text);
        };
        const std::string desc = T("Versions PC natives des plus grands jeux d'arcade : émulateurs, sons, synchro "
                                   "écran et menus écrits pour le projet.",
                                   "Native PC versions of the greatest arcade games: emulators, sound, display sync "
                                   "and menus written for the project.");
        const std::string note = T("Créé pour retrouver le plaisir de l’arcade.",
                                   "Created to bring back the joy of arcade games.");
        const std::string legal =
            std::string(T("Les ROM, noms et graphismes des jeux d'origine appartiennent à leurs ayants droit ; "
                          "les ROM et graphismes ne sont pas fournis.",
                          "The ROMs, names and artwork of the original games belong to their owners; the ROMs and "
                          "artwork are not included.")) +
            " " + T("Polices : ", "Fonts: ") +
            "Orbitron, Rajdhani, Bebas Neue, Teko, Press Start 2P, VT323, Russo One, Exo 2, Oswald "
            "(SIL Open Font License 1.1).";
        const int sdl = SDL_GetVersion();
        const std::string engine = "C++20 · SDL " + std::to_string(SDL_VERSIONNUM_MAJOR(sdl)) + "." +
                                   std::to_string(SDL_VERSIONNUM_MINOR(sdl)) + "." +
                                   std::to_string(SDL_VERSIONNUM_MICRO(sdl));
        const std::string link = "github.com/Kraran/arcade-enhanced";
        struct Row { std::string label, value; };
        const Row rows[] = {{T("Version", "Version"), AE_VERSION},
                            {T("Création", "Created by"), kAuthorName},
                            {T("Moteur", "Engine"), engine},
                            {T("Projet", "Project"), link}};

        // Heights first, to centre the window.
        const float logo_h = ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(6);
        const float desc_h = measure_par(desc, info_w);
        const float row_h = small + ui.px(6);
        const float note_in = ui.px(14);
        const float note_h = measure_par(note, info_w - 2 * note_in - ui.px(6)) + 2 * note_in;
        const float info_h = logo_h + ui.px(14) + desc_h + ui.px(14) + 4 * row_h + ui.px(14) + note_h;
        const float caption_h = small + ui.px(10);
        const float body_h = std::max(photo_h + caption_h, info_h);
        const float legal_h = measure_par(legal, ww - 2 * margin);
        const float title_h = ui.line_height(ae::Font::Title);
        const float bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
        const float wh = margin + title_h + ui.px(24) + body_h + ui.px(22) + legal_h + ui.px(22) + bh + margin;
        const SDL_FRect win{std::round((lw - ww) / 2), std::round(std::max(ui.px(20), (lh - wh) / 2)), ww, wh};
        hits.push_back({win, kHitAboutWindow});

        // The window: drop shadow, an opaque base, then the theme's panel.
        if (th.shape.shadow_offset > 0.0f) {
            const float o = ui.px(th.shape.shadow_offset) * 2;
            ui.box({win.x + o, win.y + o, win.w, win.h}, ae::Color{0, 0, 0, 150}, ae::Color{0, 0, 0, 0}, 0);
        }
        ui.box(win, solid, ae::Color{0, 0, 0, 0}, 0);
        ui.panel_box(win);
        const float x = win.x + margin;
        float y = win.y + margin;

        // Title, underlined in the accent colour.
        ui.text_shadowed(ae::Font::Title, x, y, ui.label(T("À propos", "About")), th.title, th.title_shadow,
                         ui.px(th.shape.shadow_offset));
        ui.fill({x, y + title_h + ui.px(4), ui.px(96), std::max(2.0f, ui.px(4))}, th.accent);
        y += title_h + ui.px(24);

        // The photo, fading into the window on its right, in the theme's corners.
        const SDL_FRect ph{x, y, photo_w, photo_h};
        const bool photo_focus = *about == 0, photo_hover = hover_item == kHitAboutPhoto;
        if (!ui.picture("about_author", ph)) ui.fill(ph, th.field_dim);
        ui.hgradient({ph.x + ph.w * 0.6f, ph.y, ph.w * 0.4f + 1, ph.h}, solid.with_alpha(0), solid);
        const float cut = std::min(ui.px(th.shape.panel_corner) * 0.7f, photo_w * 0.2f);
        ui.mask_corners(ph, cut, solid);
        const ae::Frame frame = th.shape.panel_frame == ae::Frame::Brackets ? ae::Frame::Brackets : ae::Frame::Line;
        if (photo_focus) {
            if (th.decor.focus == ae::FocusMark::Glow && th.shape.glow > 0.0f) {
                const float glow = ui.px(th.shape.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
                ui.shape_outline({ph.x - glow, ph.y - glow, ph.w + 2 * glow, ph.h + 2 * glow}, th.focus_glow, glow,
                                 0.0f, cut > 0.0f ? cut + glow * 0.41f : 0.0f);
            }
            ui.frame_shape(ph, cut, th.focus_border, std::max(2.0f, ui.px(3)), frame, ui.px(22));
        } else {
            ui.frame_shape(ph, cut, photo_hover ? th.hover_border : th.panel_border,
                           std::max(1.0f, ui.px(th.shape.border)), frame, ui.px(22));
        }
        // Under the photo, where it leads (Swarm shows it as a tooltip).
        const bool lit = photo_focus || photo_hover;
        std::string caption = "github.com/Kraran";
        if (th.decor.focus == ae::FocusMark::Cursor && photo_focus) caption = "> " + caption;
        ui.text(ae::Font::Small, ph.x + ph.w / 2, ph.y + ph.h + ui.px(8), caption, lit ? th.accent : th.muted,
                ae::Align::Center);
        hits.push_back({{ph.x, ph.y, ph.w, ph.h + caption_h}, kHitAboutPhoto});

        // Beside it: logo, description, facts, note.
        const float ix = x + photo_w + gap;
        float iy = y;
        ui.logo(ix, iy, info_w, t);
        iy += logo_h + ui.px(14);
        iy += ui.paragraph(ae::Font::Small, ix, iy, info_w, desc, th.text) + ui.px(14);
        float label_w = 0;
        for (const Row& r : rows) label_w = std::max(label_w, ui.measure(ae::Font::Small, ui.label(r.label)).x);
        label_w += ui.px(24);
        for (const Row& r : rows) {
            ui.text(ae::Font::Small, ix, iy, ui.label(r.label), th.muted);
            if (&r == &rows[3]) {
                const bool hl = hover_item == kHitAboutLink;
                const float tw = ui.text(ae::Font::Small, ix + label_w, iy, r.value, hl ? th.title : th.accent);
                ui.fill({ix + label_w, iy + small - ui.px(3), tw, std::max(1.0f, ui.px(hl ? 2.0f : 1.0f))},
                        hl ? th.title : th.accent.alpha(0.6f));
                hits.push_back({{ix + label_w, iy, tw, small}, kHitAboutLink});
            } else {
                ui.text(ae::Font::Small, ix + label_w, iy, r.value, th.text);
            }
            iy += row_h;
        }
        iy += ui.px(14);
        const SDL_FRect nb{ix, iy, info_w, note_h};
        ui.field_box(nb);
        float nx = ix + note_in;
        if (th.shape.box_stripe) {
            const float c2 = std::min(ui.px(th.shape.panel_corner), note_h / 2);
            ui.fill({ix, iy + c2, ui.px(4), note_h - 2 * c2}, th.accent);
            nx += ui.px(6);
        }
        ui.paragraph(ae::Font::Small, nx, iy + note_in, info_w - (nx - ix) - note_in, note, th.muted);
        y += body_h + ui.px(22);

        // The legal line, a separator, the three buttons.
        ui.paragraph(ae::Font::Small, x, y, ww - 2 * margin, legal, th.muted.alpha(0.85f));
        y += legal_h + ui.px(11);
        ui.fill({x, y, ww - 2 * margin, std::max(1.0f, ui.px(1.5f))}, th.panel_border);
        y += ui.px(11);
        const float bgap = ui.px(16), bw = (ww - 2 * margin - 2 * bgap) / 3;
        const char* labels[3] = {T("Profil GitHub", "GitHub profile"), T("Projet GitHub", "GitHub project"),
                                 T("Fermer", "Close")};
        const int codes[3] = {kHitAboutProfile, kHitAboutProject, kHitAboutClose};
        for (int i = 0; i < 3; ++i) {
            const SDL_FRect r{x + float(i) * (bw + bgap), y, bw, bh};
            ae::Ui::ButtonState st;
            st.focused = *about == i + 1;
            st.hovered = hover_item == codes[i];
            ui.button(r, labels[i], "", ae::Glyph{}, st, t);
            hits.push_back({r, codes[i]});
        }
    }

    void draw_toast(float x, float y_bottom, float w) {
        if (SDL_GetTicksNS() >= osd_until) return;
        const ae::Theme& th = ui.th();
        float inset = ui.px(14);
        float th_ = ui.paragraph(ae::Font::Small, -10000, -10000, w - 2 * inset, osd, th.text);
        SDL_FRect r{x, y_bottom - th_ - 2 * inset, w, th_ + 2 * inset};
        ui.dialog_box(r);
        ui.paragraph(ae::Font::Small, x + inset, r.y + inset, w - 2 * inset, osd, th.text);
    }

    ae::Color th_title() const { return ui.th().title; }

    void draw_panel() {
        const SDL_FRect& P = layout.panel;
        const bool overlay = !layout.side;
        if (overlay && !in_menu) {
            draw_toast(P.x, layout.h - ui.px(30), P.w);
            return;
        }
        if (panel_hidden()) {
            draw_toast((layout.w - P.w) / 2, layout.h - ui.px(30), P.w);
            return;
        }
        if (overlay) ui.fill({0, 0, layout.w, layout.h}, ae::Color{0, 0, 0, 120});
        ui.panel_box(P);
        const float inset = ui.px(34);
        const float x = P.x + inset, w = P.w - 2 * inset;
        float y = P.y + inset;
        const double t = seconds();
        // Sub-pages take the whole panel height: no logo, no score boxes.
        const bool full_page = in_menu && !stack.empty() && (stack.size() > 1 || stack.back() == Page::Scores);
        if (!full_page) {
            ui.logo(x, y, w, t);
            // Clicking the logo opens About, as in Swarm Attack.
            hits.push_back({{x, y, w * 0.8f, ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading)},
                            kHitLogo});
            y += ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(14);
            // The game played, as on the selection screen.
            ui.text(ae::Font::Small, x, y, ui.label(std::string(info().title) + " · " + info().maker + " " +
                                                    std::to_string(info().year)),
                    ui.th().muted);
            y += ui.line_height(ae::Font::Small) + ui.px(12);
            y += draw_info(x, y, w) + ui.px(26);
        }

        const float hint_h = ui.px(58);
        const float hint_y = P.y + P.h - inset - hint_h + ui.px(14);
        const float bottom = hint_y - ui.px(14);
        if (in_menu) {
            draw_menu_page(x, y, w, bottom);
        } else if (attract_scores_turn()) {
            ui.text(ae::Font::Heading, x, y, ui.label(T("Meilleurs scores", "Best scores")), th_title());
            const float top = y + ui.line_height(ae::Font::Heading) + ui.px(10);
            draw_score_table(x, top, w, bottom - top);
        } else {
            draw_controls_help(x, y, w, bottom);
        }
        if (confirm) {
            ui.fill({P.x + ui.px(2), y - ui.px(8), P.w - ui.px(4), bottom - y + ui.px(8)},
                    ui.th().panel.with_alpha(215));
            draw_confirm(x, y + ui.px(60), w);
        }
        draw_toast(x, bottom, w);
        draw_hint_bar(x, hint_y, w, hint_h);
    }

    void draw() {
        if (rom_loaded && game_started && interpolating() && !selecting) upload_frame();
        const uint64_t t_render = SDL_GetTicksNS();
        if (capture_pending) osd_until = 0; // no old message in the capture
        compute_layout();
        ui.language = settings.language;
        hits.clear();
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        flash = std::max(0.0f, flash - 0.025f);
        if (selecting) {
            ui.backdrop(layout.w, layout.h, seconds(), 0.0f);
            draw_selector();
        } else {
            // With an artwork, the bezel is the backdrop: the rest stays black.
            if (!(game_started && artwork_active())) ui.backdrop(layout.w, layout.h, seconds(), flash);
            draw_game_area();
            draw_panel();
        }
        if (about) draw_about();
        if (!cmd.shot.empty() && seconds() >= cmd.shot_after) {
            save_shot(cmd.shot);
            running = false;
        }
        if (!test_shot.empty()) {
            save_shot(test_shot);
            test_shot.clear();
        }
        if (capture_pending) {
            capture_pending = false;
            take_capture();
        }
        if (capture_failed.exchange(false)) notify(T("Échec de la capture d'écran", "Screenshot failed"));
        const uint64_t t_present = SDL_GetTicksNS();
        perf.render += t_present - t_render;
        SDL_RenderPresent(renderer);
        uint64_t now = SDL_GetTicksNS();
        perf.present += now - t_present;
        if (perf.last_present) {
            const uint64_t gap = now - perf.last_present;
            perf.worst = std::max(perf.worst, gap);
            if (vsync && pacer.refresh > 0.0f && double(gap) > 1.5e9 / double(pacer.refresh)) ++perf.missed;
        }
        perf.last_present = now;
        ++perf.draws;
        update_hover();

        bool want_cursor = in_menu || selecting || !game_started || paused || now - mouse_moved_at < 2'000'000'000ull;
        if (want_cursor != cursor_visible) {
            cursor_visible = want_cursor;
            if (want_cursor) SDL_ShowCursor();
            else SDL_HideCursor();
        }
        if (stat_t0 == 0) stat_t0 = now;
        if (now - stat_t0 >= 1'000'000'000ull) {
            measured_fps = stat_frames * 1e9 / double(now - stat_t0);
            stat_frames = 0;
            stat_t0 = now;
            perf.roll();
            if (cmd.perf_log)
                SDL_Log("perf: game %.2f/s, %d draws/s, %d missed, per draw: emulate %.2f ms, picture %.2f ms, "
                        "render %.2f ms, present %.2f ms, worst gap %.1f ms",
                        measured_fps, perf.draws_per_s, perf.missed_per_s, perf.emulate_ms, perf.image_ms,
                        perf.render_ms, perf.present_ms, perf.worst_ms);
            if (cmd.perf_log)
                SDL_Log("perf: picture = compose %.2f + colour and afterglow %.2f + upload %.2f ms",
                        perf.compose_ms, perf.colour_ms, perf.upload_ms);
        }
    }

    // ------------------------------------------------------------ events

    const Hit* hit_at(float x, float y) const {
        // Last drawn first: a dialog lies over the menu lines under it.
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            const Hit& h = *it;
            if (x >= h.rect.x && x < h.rect.x + h.rect.w && y >= h.rect.y && y < h.rect.y + h.rect.h) return &h;
        }
        return nullptr;
    }

    // Hover follows the pointer, using the areas of the frame just drawn.
    void update_hover() {
        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        float d = SDL_GetWindowPixelDensity(window);
        const Hit* h = SDL_GetMouseFocus() == window && !last_input_pad ? hit_at(mx * d, my * d) : nullptr;
        hover_item = h ? h->item : -100;
        // A hand over what opens a web page or the About window.
        const bool link = hover_item == kHitAboutPhoto || hover_item == kHitAboutLink ||
                          (hover_item == kHitLogo && !about && !confirm && !initials_active());
        if (link != hand_cursor_on) {
            hand_cursor_on = link;
            if (!hand_cursor) hand_cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
            SDL_SetCursor(link && hand_cursor ? hand_cursor : SDL_GetDefaultCursor());
        }
    }
    SDL_Cursor* hand_cursor = nullptr;
    bool hand_cursor_on = false;

    void mouse_motion(float x, float y) {
        mouse_x = x;
        mouse_y = y;
        mouse_moved_at = SDL_GetTicksNS();
        last_input_pad = false;
        if (slider_drag) {
            slider_drag_to(x);
            return;
        }
        const Hit* h = hit_at(x, y);
        if (!h) return;
        int item = h->item;
        if (about) {
            const int c = item == kHitAboutPhoto ? 0 : item == kHitAboutProfile ? 1 : item == kHitAboutProject ? 2
                        : item == kHitAboutClose ? 3 : -1;
            if (c >= 0 && c != *about) {
                about = c;
                if (c > 0) about_button = c;
                beep(UiSound::Move);
            }
            return;
        }
        if (confirm && (item == kHitConfirmYes || item == kHitConfirmNo)) {
            confirm->choice = item == kHitConfirmYes ? 0 : 1;
            beep(UiSound::Move);
        } else if (selecting && !confirm) {
            int c = -1;
            if (item <= kHitCard && item > kHitCard - sel_card_count()) c = kHitCard - item;
            else if (item <= kHitSelButton && item > kHitSelButton - 3) c = sel_card_count() + (kHitSelButton - item);
            if (c >= 0 && c != sel_cursor) {
                sel_cursor = c;
                if (c < sel_card_count()) last_card = c;
                beep(UiSound::Move);
            }
        } else if (!confirm && in_menu && item >= 0) {
            auto& p = current_page();
            if (item < int(p.items.size()) && p.items[size_t(item)].is_enabled() && p.cursor != item) {
                p.cursor = item;
                beep(UiSound::Move);
            }
        }
    }

    void mouse_click(float x, float y, int button) {
        last_input_pad = false;
        if (button == SDL_BUTTON_RIGHT || button == SDL_BUTTON_X1) { // X1: the mouse's back button
            if (initials_active()) skip_initials();
            else if (in_menu) back();
            return;
        }
        if (button != SDL_BUTTON_LEFT) return;
        const Hit* h = hit_at(x, y);
        if (!h) return;
        Hit hit = *h; // the list is rebuilt by what the click does
        if (hit.item == kHitOpenMenu) {
            open_menu();
            beep(UiSound::Select);
            return;
        }
        if (about) {
            switch (hit.item) {
            case kHitAboutPhoto: about = 0; about_activate(); break;
            case kHitAboutProfile: about = about_button = 1; about_activate(); break;
            case kHitAboutProject: about = about_button = 2; about_activate(); break;
            case kHitAboutLink: open_link(kProjectUrl); break;
            case kHitAboutClose: case kHitAboutVeil: close_about(); break; // a click outside closes too
            default: break;
            }
            return;
        }
        if (hit.item == kHitLogo) {
            if (!confirm && !selecting) open_about();
            return;
        }
        if (selecting) {
            if (confirm) {
                if (hit.item == kHitConfirmYes || hit.item == kHitConfirmNo) {
                    confirm->choice = hit.item == kHitConfirmYes ? 0 : 1;
                    menu_activate();
                }
                return;
            }
            if (hit.item <= kHitCard && hit.item > kHitCard - sel_card_count()) sel_cursor = kHitCard - hit.item;
            else if (hit.item <= kHitSelButton && hit.item > kHitSelButton - 3)
                sel_cursor = sel_card_count() + (kHitSelButton - hit.item);
            else return;
            selector_activate();
            return;
        }
        if (initials_active()) {
            if (hit.item == kHitInitialsSave) submit_initials();
            else if (hit.item == kHitInitialsSkip) skip_initials();
            else if (hit.item <= kHitInitialsLetter && hit.item > kHitInitialsLetter - 3) {
                initials->set_cursor(kHitInitialsLetter - hit.item);
                beep(UiSound::Move);
            }
            return;
        }
        if (confirm) {
            if (hit.item == kHitConfirmYes || hit.item == kHitConfirmNo) {
                confirm->choice = hit.item == kHitConfirmYes ? 0 : 1;
                menu_activate();
            }
            return;
        }
        if (!in_menu || hit.item < 0) return;
        auto& p = current_page();
        if (hit.item >= int(p.items.size())) return;
        p.cursor = hit.item;
        const MenuItem& it = p.items[size_t(hit.item)];
        if (it.slide) {
            // Press anywhere from the bar (a knob's width before it) to the
            // value: the knob jumps there and follows the pointer until release.
            const float grab = ui.px(24);
            if (it.is_enabled() && x >= hit.slide_x0 - grab) {
                slider_drag = hit.item;
                slider_drag_x0 = hit.slide_x0;
                slider_drag_x1 = hit.slide_x1;
                slider_drag_to(x);
            }
            return;
        }
        if (it.adjust && x >= hit.minus_x0 && x < hit.minus_x1) menu_adjust(-1);
        else menu_activate();
    }
    void slider_drag_to(float x) {
        auto& p = current_page();
        if (!in_menu || confirm || !slider_drag || *slider_drag >= int(p.items.size())) {
            slider_drag.reset();
            return;
        }
        const MenuItem& it = p.items[size_t(*slider_drag)];
        if (!it.slide || !it.slider) return;
        const float w = std::max(1.0f, slider_drag_x1 - slider_drag_x0);
        const float before = it.slider();
        it.slide(std::clamp((x - slider_drag_x0) / w, 0.0f, 1.0f));
        if (it.slider() != before) beep(UiSound::Move);
    }
    void mouse_release(int button) {
        if (button != SDL_BUTTON_LEFT || !slider_drag) return;
        const bool vibration = in_menu && !stack.empty() && stack.back() == Page::Controls &&
                               *slider_drag == vibration_item;
        slider_drag.reset();
        beep(UiSound::Toggle);
        if (vibration) rumble(Rumble::Test); // feel the strength just chosen
    }

    void handle_event(SDL_Event ev) {
        if (ev.type == file_dialog_event) {
            char* path = static_cast<char*>(ev.user.data1);
            if (path) {
                open_rom_file(path);
                SDL_free(path);
            }
            return;
        }
        switch (ev.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_DROP_FILE:
            if (ev.drop.data) {
                ae::ArtworkFiles probe;
                if (probe.open(ev.drop.data)) install_artwork(ev.drop.data);
                else open_rom_file(ev.drop.data);
            }
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            configure_pacing();
            break;
        case SDL_EVENT_GAMEPAD_ADDED: {
            bool open = false;
            for (SDL_Gamepad* p : pads) open = open || SDL_GetGamepadID(p) == ev.gdevice.which;
            if (open) break;
            if (SDL_Gamepad* p = SDL_OpenGamepad(ev.gdevice.which)) {
                pads.push_back(p);
                use_pad(ev.gdevice.which);
                const std::string kind = pad_kind();
                SDL_Log("gamepad: %s, type %d, rumble %d, light %d", pad_name().c_str(), int(SDL_GetGamepadType(p)),
                        int(can_rumble()), int(has_light()));
                notify(std::string(T("Manette : ", "Gamepad: ")) + (kind.empty() ? pad_name() : kind));
                rebuild_pending = true;
            }
            break;
        }
        // Every controller is a joystick too: only one that SDL does not map
        // as a gamepad is opened here (arcade stick, flight stick, old pad).
        case SDL_EVENT_JOYSTICK_ADDED:
            if (!joy && !SDL_IsGamepad(ev.jdevice.which)) {
                joy = SDL_OpenJoystick(ev.jdevice.which);
                if (joy) {
                    SDL_Log("joystick: %s, %d axes, %d hats, %d buttons", joy_name().c_str(),
                            SDL_GetNumJoystickAxes(joy), SDL_GetNumJoystickHats(joy), SDL_GetNumJoystickButtons(joy));
                    last_input_pad = last_input_joy = true;
                    notify(std::string(T("Joystick : ", "Joystick: ")) + joy_name());
                    rebuild_pending = true; // its lines in Controls
                }
            }
            break;
        case SDL_EVENT_JOYSTICK_REMOVED:
            if (joy && SDL_GetJoystickID(joy) == ev.jdevice.which) {
                SDL_CloseJoystick(joy);
                joy = nullptr;
                last_input_joy = false;
                capture_joy_for.reset();
                controller_lost(T("Joystick déconnecté", "Joystick disconnected"));
                rebuild_pending = true;
            }
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
            if (joy && SDL_GetJoystickID(joy) == ev.jbutton.which) joy_button_down(ev.jbutton.button);
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_UP:
            if (joy && SDL_GetJoystickID(joy) == ev.jbutton.which && joy_is(ev.jbutton.button, ae::JoyRole::Menu))
                start_released();
            break;
        case SDL_EVENT_JOYSTICK_AXIS_MOTION:
            if (joy && SDL_GetJoystickID(joy) == ev.jaxis.which && ev.jaxis.axis < 2 && std::abs(ev.jaxis.value) > 16000)
                last_input_pad = last_input_joy = true;
            break;
        case SDL_EVENT_JOYSTICK_HAT_MOTION:
            if (joy && SDL_GetJoystickID(joy) == ev.jhat.which && ev.jhat.value != SDL_HAT_CENTERED)
                last_input_pad = last_input_joy = true;
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            for (size_t i = 0; i < pads.size(); ++i) {
                if (SDL_GetGamepadID(pads[i]) != ev.gdevice.which) continue;
                const bool active = pads[i] == pad;
                SDL_CloseGamepad(pads[i]);
                pads.erase(pads.begin() + std::ptrdiff_t(i));
                if (active) {
                    // Another pad still plugged in takes over.
                    pad = pads.empty() ? nullptr : pads.back();
                    light_pad = nullptr;
                    if (pad) update_pad_family();
                    else last_input_pad = false;
                    controller_lost(T("Manette déconnectée", "Gamepad disconnected"));
                } else {
                    notify(T("Manette déconnectée", "Gamepad disconnected"));
                }
                rebuild_pending = true;
                break;
            }
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            mouse_x = mouse_y = -1.0f;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            SDL_ConvertEventToRenderCoordinates(renderer, &ev);
            mouse_motion(ev.motion.x, ev.motion.y);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            SDL_ConvertEventToRenderCoordinates(renderer, &ev);
            mouse_click(ev.button.x, ev.button.y, ev.button.button);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            mouse_release(ev.button.button);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (selecting && !about && ev.wheel.y != 0.0f) selector_move(0, ev.wheel.y > 0 ? -1 : 1);
            else if (initials_active() && ev.wheel.y != 0.0f) initials_step(ev.wheel.y > 0 ? 1 : 2);
            else if (in_menu && ev.wheel.y != 0.0f) menu_move(ev.wheel.y > 0 ? -1 : 1);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
            if (!use_pad(ev.gbutton.which)) break;
            auto b = SDL_GamepadButton(ev.gbutton.button);
            if (in_menu && capture_joy_for) break; // waiting for the joystick
            if (in_menu && capture_button_for) {
                settings.buttons[size_t(*capture_button_for)] = b;
                capture_button_for.reset();
                beep(UiSound::Select);
                break;
            }
            // Hotkey + Start: quit from anywhere.
            if (b == SDL_GAMEPAD_BUTTON_START && hotkey_held()) {
                guide_combo = true;
                if (!in_menu) open_menu();
                quit_requested();
                break;
            }
            if (selecting && about) { menu_button(b); break; }
            if (selecting) { selector_button(b); break; }
            if (initials_active()) { initials_button(b); break; }
            if (in_menu) { menu_button(b); break; }
            // Select and Guide are the hotkey; Guide alone, when released,
            // opens the menu.
            if (is_hotkey_button(b)) {
                guide_armed = b == SDL_GAMEPAD_BUTTON_GUIDE;
                guide_combo = false;
                break;
            }
            if (hotkey_held()) {
                guide_combo = true; // hotkey + another button: a shortcut, not the menu
                hotkey_button(b);
                break;
            }
            if (b == SDL_GAMEPAD_BUTTON_START) start_pressed();
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (pad && SDL_GetGamepadID(pad) == ev.gbutton.which && ev.gbutton.button == SDL_GAMEPAD_BUTTON_START)
                start_released();
            if (pad && SDL_GetGamepadID(pad) == ev.gbutton.which && ev.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) {
                const bool open = guide_armed && !guide_combo && !in_menu && !selecting && !initials_active();
                guide_armed = false;
                guide_combo = false;
                if (open) open_menu();
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (std::abs(ev.gaxis.value) > 16000) {
                use_pad(ev.gaxis.which);
                // A trigger pulled while a pad binding waits: it becomes the binding.
                const bool trigger = ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ||
                                     ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
                if (trigger && in_menu && capture_button_for) {
                    settings.buttons[size_t(*capture_button_for)] =
                        ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? ae::kPadLeftTrigger : ae::kPadRightTrigger;
                    capture_button_for.reset();
                    beep(UiSound::Select);
                }
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            last_input_pad = false;
            if (in_menu && capture_key_for) {
                if (ev.key.repeat) break;
                if (ev.key.key == SDLK_ESCAPE) {
                    capture_key_for.reset();
                } else {
                    settings.keys[size_t(*capture_key_for)] = ev.key.scancode;
                    capture_key_for.reset();
                    beep(UiSound::Select);
                }
                break;
            }
            if (in_menu && (capture_button_for || capture_joy_for) && ev.key.key == SDLK_ESCAPE) {
                capture_button_for.reset();
                capture_joy_for.reset();
                break;
            }
            if (ev.key.key == SDLK_F12 || ev.key.key == SDLK_F8) {
                if (!ev.key.repeat) capture_pending = true;
                break;
            }
            if (ev.key.key == SDLK_F11 || (ev.key.key == SDLK_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
                if (!ev.key.repeat) toggle_fullscreen();
                break;
            }
            if (selecting && about) { menu_key(ev.key); break; }
            if (selecting) { selector_key(ev.key); break; }
            if (initials_active()) { initials_key(ev.key); break; }
            if (in_menu) { menu_key(ev.key); break; }
            if (ev.key.repeat && ev.key.key != SDLK_K) break;
            game_key(ev.key);
            break;
        default: break;
        }
    }

    // A joystick button, by its role (Controls page).
    void joy_button_down(int b) {
        last_input_pad = last_input_joy = true;
        if (in_menu && capture_joy_for) {
            settings.joy_buttons[size_t(*capture_joy_for)] = b;
            capture_joy_for.reset();
            beep(UiSound::Select);
            return;
        }
        if (in_menu && capture_button_for) return; // waiting for the gamepad
        if (selecting) {
            if (about) menu_joy_button(b);
            else selector_joy_button(b);
            return;
        }
        if (initials_active()) {
            initials_joy_button(b);
            return;
        }
        if (in_menu) {
            menu_joy_button(b);
            return;
        }
        if (joy_is(b, ae::JoyRole::Menu)) {
            start_pressed();
        } else if (joy_is(b, ae::JoyRole::Back)) {
            open_menu();
            beep(UiSound::Select);
        }
    }

    // Start (gamepad) or Menu (joystick): a short press pauses or resumes a
    // running game, a long one opens the menu (poll_long_press). In the attract
    // mode the same button starts a game instead (read_inputs).
    void start_pressed() {
        start_pressed_at = SDL_GetTicksNS();
        start_long_fired = false;
        start_press_pauses = game_running() && !launcher.busy();
    }
    void start_released() {
        if (start_pressed_at && !start_long_fired && start_press_pauses && !in_menu) toggle_pause();
        start_pressed_at = 0;
    }
    // The gamepad or joystick playing a game was unplugged, ran out of battery
    // or went out of range: the game stops on the Pause menu. Plugging it back
    // in does not resume it, the player picks Continue.
    void controller_lost(const std::string& what) {
        if (!game_in_progress() || in_menu) {
            notify(what);
            return;
        }
        SDL_Log("controller lost during a game: pause");
        open_menu();
        beep(UiSound::Select);
        notify(what + T(" : partie en pause", ": game paused"));
    }
    void toggle_pause() {
        paused = !paused;
        audio.pause(paused);
        beep(paused ? UiSound::Select : UiSound::Back);
    }

    void update_pad_family() {
        if (!pad) return;
        ui.set_pad_type(SDL_GetGamepadType(pad));
        // Player 1 lights: DualSense player LEDs, Switch player lights.
        SDL_SetGamepadPlayerIndex(pad, 0);
    }
    // Makes the gamepad that just sent something the active one.
    SDL_Gamepad* use_pad(SDL_JoystickID id) {
        for (SDL_Gamepad* p : pads) {
            if (SDL_GetGamepadID(p) != id) continue;
            if (p != pad) {
                if (pad) SDL_RumbleGamepad(pad, 0, 0, 0);
                pad = p;
                update_pad_family();
                light_sent = 0xFFFFFFFF;
            }
            last_input_pad = true;
            last_input_joy = false;
            return p;
        }
        return nullptr;
    }
    std::string pad_kind() const {
        if (!pad) return "";
        switch (SDL_GetGamepadType(pad)) {
        case SDL_GAMEPAD_TYPE_PS3: return "PlayStation 3";
        case SDL_GAMEPAD_TYPE_PS4: return "DualShock 4";
        case SDL_GAMEPAD_TYPE_PS5: return "DualSense";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: return "Switch Pro";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: return T("Joy-Con gauche", "Left Joy-Con");
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: return T("Joy-Con droit", "Right Joy-Con");
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return T("Paire de Joy-Con", "Joy-Con pair");
        case SDL_GAMEPAD_TYPE_GAMECUBE: return "GameCube";
        case SDL_GAMEPAD_TYPE_XBOX360: return "Xbox 360";
        case SDL_GAMEPAD_TYPE_XBOXONE: return "Xbox";
        default: return "";
        }
    }

    // A key bound to a game action (Controls page) is never also a shortcut.
    bool key_bound(SDL_Scancode sc) const {
        for (int i = 0; i < ae::kActionCount; ++i)
            if (ae::Action(i) != ae::Action::Coin && settings.keys[size_t(i)] == sc) return true;
        return false;
    }
    // Shortcuts during play, laid out as RetroBat's keyboard hotkeys.
    void game_key(const SDL_KeyboardEvent& k) {
        if (key_bound(k.scancode)) return;
        const bool shift = (k.mod & SDL_KMOD_SHIFT) != 0;
        switch (k.key) {
        case SDLK_ESCAPE:
            // Quit, as in RetroBat; a game in progress asks first.
            if (game_in_progress()) {
                open_menu();
                beep(UiSound::Select);
            }
            quit_requested();
            break;
        case SDLK_F1:
            open_menu();
            beep(UiSound::Select);
            break;
        case SDLK_P: toggle_pause(); break;
        case SDLK_K: frame_advance(); break;
        case SDLK_F3: settings.show_stats = (settings.show_stats + 1) % 3; break;
        case SDLK_H: start_game(); break;
        case SDLK_M:
            if (shift) {
                settings.crt = !settings.crt;
                notify(std::string(T("Effet CRT : ", "CRT look: ")) + (settings.crt ? T("actif", "on") : T("inactif", "off")));
                break;
            }
            [[fallthrough]];
        case SDLK_N:
            cycle_palette(k.key == SDLK_M ? 1 : -1);
            notify(std::string(T("Couleurs : ", "Colours: ")) + palette_name(settings.palette));
            break;
        case SDLK_F: toggle_fullscreen(); break;
        case SDLK_F5:
            settings.frame_delay_ms = (settings.frame_delay_ms + 2) % 10;
            notify(T("Délai d'image ", "Frame delay ") + std::to_string(settings.frame_delay_ms) + " ms");
            break;
        case SDLK_F2: save_state_now(); break;
        case SDLK_F4: load_state_now(); break;
        case SDLK_F6: change_slot(-1); break;
        case SDLK_F7: change_slot(1); break;
        case SDLK_O:
            settings.muted = !settings.muted;
            notify(settings.muted ? T("Son coupé", "Sound off") : T("Son actif", "Sound on"));
            break;
        case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS:
            settings.volume = std::min(100, settings.volume + 10);
            notify(T("Volume ", "Volume ") + std::to_string(settings.volume));
            break;
        case SDLK_MINUS: case SDLK_KP_MINUS:
            settings.volume = std::max(0, settings.volume - 10);
            notify(T("Volume ", "Volume ") + std::to_string(settings.volume));
            break;
        default: break;
        }
    }
    // K: pauses, then each press plays one more frame.
    void frame_advance() {
        if (!game_started) return;
        if (!paused) {
            toggle_pause();
            return;
        }
        emulate_frame();
    }
    void toggle_fullscreen() {
        settings.fullscreen = !settings.fullscreen;
        SDL_SetWindowFullscreen(window, settings.fullscreen);
    }

    // Start held on the gamepad opens the menu.
    void poll_long_press() {
        if (in_menu || selecting || !start_pressed_at || start_long_fired) return;
        if (SDL_GetTicksNS() - start_pressed_at >= kLongPressNs) {
            start_long_fired = true;
            open_menu();
            beep(UiSound::Select);
        }
    }

    // Menus are rebuilt outside of their own callbacks.
    void after_events() {
        if (!rebuild_pending) return;
        rebuild_pending = false;
        std::array<int, size_t(Page::Count)> cursors{};
        for (size_t i = 0; i < pages.size(); ++i) cursors[i] = pages[i].cursor;
        build_menus();
        for (size_t i = 0; i < pages.size(); ++i) {
            MenuPage& pg = pages[i];
            pg.cursor = std::clamp(cursors[i], 0, std::max(0, int(pg.items.size()) - 1));
            if (!pg.items.empty() && pg.items[size_t(pg.cursor)].header) pg.cursor = first_enabled(pg, pg.cursor, 1);
        }
    }

    void save_shot(const std::string& file) {
        if (SDL_Surface* px = SDL_RenderReadPixels(renderer, nullptr)) {
            if (!SDL_SavePNG(px, file.c_str())) SDL_Log("shot: %s", SDL_GetError());
            SDL_DestroySurface(px);
        }
    }

    // ------------------------------------------------------------ F12 capture
    //
    // F12 saves the picture on screen, as shown (menu, bezel, CRT look
    // included), in "captures" next to the program, named after the local
    // date and time. The pixels are read here; the PNG is written by a
    // worker thread so that the game does not stutter.
    bool capture_pending = false;
    std::atomic<bool> capture_failed{false};
    std::vector<std::thread> capture_workers;

    fs::path next_capture_path() const {
        const auto now = std::chrono::system_clock::now();
        const std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char stamp[64];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &tm);
        const std::string base = std::string("ArcadeEnhanced_") + stamp;
        std::error_code ec;
        fs::path p = captures_dir / (base + ".png");
        for (int n = 2; fs::exists(p, ec) && n < 1000; ++n)
            p = captures_dir / (base + "_" + std::to_string(n) + ".png");
        return p;
    }

    void take_capture() {
        std::error_code ec;
        fs::create_directories(captures_dir, ec);
        if (!fs::is_directory(captures_dir, ec)) {
            SDL_Log("capture: cannot create %s", path_str(captures_dir).c_str());
            notify(T("Échec de la capture d'écran", "Screenshot failed"));
            return;
        }
        SDL_Surface* px = SDL_RenderReadPixels(renderer, nullptr);
        if (!px) {
            SDL_Log("capture: %s", SDL_GetError());
            notify(T("Échec de la capture d'écran", "Screenshot failed"));
            return;
        }
        const fs::path file = next_capture_path();
        // A placeholder, so that two quick presses never pick the same name.
        { std::ofstream reserve(file, std::ios::binary); }
        capture_workers.emplace_back([this, px, name = path_str(file)] {
            if (!SDL_SavePNG(px, name.c_str())) {
                SDL_Log("capture: %s", SDL_GetError());
                capture_failed = true;
            }
            SDL_DestroySurface(px);
        });
        SDL_Log("capture: %s", path_str(file).c_str());
        notify(std::string(T("Capture enregistrée : ", "Screenshot saved: ")) + "captures/" + path_str(file.filename()));
    }

    void finish_captures() {
        for (std::thread& w : capture_workers)
            if (w.joinable()) w.join();
        capture_workers.clear();
    }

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
    SDL_Joystick* test_pad = nullptr;
    SDL_Joystick* test_joy = nullptr;

    void load_test_input() {
        const char* f = SDL_getenv("AE_TEST_INPUT");
        if (!f) return;
        std::ifstream in(path_of(f));
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            TestLine t;
            if (!(ls >> t.at)) continue;
            for (std::string w; ls >> w;) t.words.push_back(w);
            if (!t.words.empty()) test_lines.push_back(t);
        }
        SDL_Log("test input: %zu lines", test_lines.size());
    }
    SDL_Joystick* plug_virtual(bool gamepad, const std::string& model = "") {
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        // A model gives the USB ids of a real pad, so SDL reports its type.
        struct Model { const char* name; Uint16 vid, pid; const char* label; };
        static const Model kModels[] = {
            {"ps4", 0x054C, 0x09CC, "Virtual DualShock 4"},  {"ps5", 0x054C, 0x0CE6, "Virtual DualSense"},
            {"switch", 0x057E, 0x2009, "Virtual Switch Pro"}, {"joycon-left", 0x057E, 0x2006, "Virtual Joy-Con L"},
            {"joycon-right", 0x057E, 0x2007, "Virtual Joy-Con R"}, {"xbox", 0x045E, 0x0B12, "Virtual Xbox"},
        };
        if (gamepad) {
            d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            d.naxes = SDL_GAMEPAD_AXIS_COUNT;
            d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
            d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
            d.name = "Virtual gamepad";
            for (const Model& m : kModels) {
                if (model != m.name) continue;
                d.vendor_id = m.vid;
                d.product_id = m.pid;
                d.name = m.label;
            }
            d.SetLED = [](void*, Uint8 r, Uint8 g, Uint8 b) {
                SDL_Log("VIRTUAL LED %u %u %u", unsigned(r), unsigned(g), unsigned(b));
                return true;
            };
        } else {
            d.type = SDL_JOYSTICK_TYPE_ARCADE_STICK;
            d.naxes = 2;
            d.nhats = 1;
            d.nbuttons = 12;
            d.name = "Virtual arcade stick";
        }
        d.Rumble = [](void*, Uint16 low, Uint16 high) {
            SDL_Log("VIRTUAL RUMBLE low=%u high=%u", unsigned(low), unsigned(high));
            return true;
        };
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
        SDL_Log("test input: %s %u, gamepad=%d", d.name, unsigned(id), int(SDL_IsGamepad(id)));
        return id ? SDL_OpenJoystick(id) : nullptr;
    }
    void push_key(const std::string& name) {
        const SDL_Keycode key = SDL_GetKeyFromName(name.c_str());
        for (int down = 1; down >= 0; --down) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.windowID = SDL_GetWindowID(window);
            e.key.key = key;
            e.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
            e.key.down = down;
            SDL_PushEvent(&e);
        }
    }
    // One command per frame at most: a key pushed now is handled by the next
    // frame's events before the next command runs, so that "key Return" then
    // "items" log the new page even on a slow machine (UI tests).
    void run_test_input() {
        if (test_next < test_lines.size() && seconds() >= test_lines[test_next].at) {
            const auto& w = test_lines[test_next++].words;
            auto arg = [&](size_t i) { return i < w.size() ? w[i] : std::string(); };
            auto num = [&](size_t i) { return std::atoi(arg(i).c_str()); };
            const std::string& c = w[0];
            if (c == "pad") test_pad = plug_virtual(true, arg(1));
            else if ((c == "pad-unplug" && test_pad) || (c == "joy-unplug" && test_joy)) {
                SDL_Joystick*& j = c == "pad-unplug" ? test_pad : test_joy;
                const SDL_JoystickID id = SDL_GetJoystickID(j);
                SDL_CloseJoystick(j);
                j = nullptr;
                SDL_DetachVirtualJoystick(id);
            }
            else if (c == "joy") test_joy = plug_virtual(false);
            else if (c == "pad-button" && test_pad)
                SDL_SetJoystickVirtualButton(test_pad, SDL_GetGamepadButtonFromString(arg(1).c_str()), num(2) != 0);
            else if (c == "pad-axis" && test_pad)
                SDL_SetJoystickVirtualAxis(test_pad, SDL_GetGamepadAxisFromString(arg(1).c_str()), int16_t(num(2)));
            else if (c == "joy-button" && test_joy) SDL_SetJoystickVirtualButton(test_joy, num(1), num(2) != 0);
            else if (c == "joy-axis" && test_joy) SDL_SetJoystickVirtualAxis(test_joy, num(1), int16_t(num(2)));
            else if (c == "joy-hat" && test_joy) {
                const std::string h = arg(1);
                const uint8_t v = h == "up" ? SDL_HAT_UP : h == "down" ? SDL_HAT_DOWN : h == "left" ? SDL_HAT_LEFT
                                  : h == "right" ? SDL_HAT_RIGHT : SDL_HAT_CENTERED;
                SDL_SetJoystickVirtualHat(test_joy, 0, v);
            } else if (c == "key") push_key(arg(1));
            else if (c == "wheel") {
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_WHEEL;
                e.wheel.y = arg(1) == "up" ? 1.0f : -1.0f;
                SDL_PushEvent(&e);
            } else if (c == "rclick") mouse_click(0, 0, SDL_BUTTON_RIGHT);
            else if (c == "mouse-down") mouse_click(float(num(1)), float(num(2)), SDL_BUTTON_LEFT);
            else if (c == "mouse-move") mouse_motion(float(num(1)), float(num(2)));
            else if (c == "mouse-up") mouse_release(SDL_BUTTON_LEFT);
            else if (c == "click") { // click the middle of the last drawn area of this item or code
                const int code = int(num(1));
                for (auto h = hits.rbegin(); h != hits.rend(); ++h)
                    if (h->item == code) {
                        const float cx = h->rect.x + h->rect.w * 0.3f, cy = h->rect.y + h->rect.h / 2;
                        SDL_Log("CLICK %d at %.0f %.0f", code, cx, cy);
                        mouse_click(cx, cy, SDL_BUTTON_LEFT);
                        break;
                    }
            }
            else if (c == "game") {
                const ae::GameEntry* g = ae::find_game(arg(1));
                if (g && g->available()) {
                    select_board(*g);
                    build_menus();
                    SDL_Log("GAME %s", g->info->id);
                } else SDL_Log("test input: no game %s", arg(1).c_str());
            } else if (c == "menu") {
                static const std::pair<const char*, Page> kPages[] = {
                    {"home", Page::Home}, {"options", Page::Options}, {"game", Page::Game}, {"picture", Page::Picture},
                    {"crt", Page::Crt}, {"artwork", Page::Artwork}, {"sound", Page::Sound},
                    {"controls", Page::Controls}, {"interface", Page::Interface}, {"language", Page::Language}, {"game-language", Page::GameLanguage},
                    {"advanced", Page::Advanced}};
                bool found = false;
                for (const auto& [name, page] : kPages)
                    if (arg(1) == name) {
                        selecting = false;
                        open_menu(page);
                        found = true;
                    }
                if (!found) SDL_Log("test input: no page %s", arg(1).c_str());
            } else if (c == "items") {
                if (stack.empty()) SDL_Log("ITEMS none");
                else {
                    const MenuPage& pg = pages[size_t(stack.back())];
                    std::string line;
                    for (const MenuItem& it : pg.items) line += (line.empty() ? "" : " | ") + (it.label ? it.label() : std::string());
                    SDL_Log("ITEMS page=%d title=%s n=%zu: %s", int(stack.back()), pg.title.c_str(), pg.items.size(), line.c_str());
                }
            }
            else if (c == "shot") test_shot = arg(1);
            else if (c == "quit") running = false;
            else if (c == "state") {
                const int page = stack.empty() ? -1 : int(stack.back());
                SDL_Log("STATE t=%.1f about=%d menu=%d page=%d cursor=%d confirm=%d paused=%d running=%d initials=%s "
                        "volume=%d rumble=%d joy.fire=%d capture_joy=%d pad=%d joy=%d last_joy=%d in=%d%d%d",
                        seconds(), about ? *about : -1, int(in_menu), page, page >= 0 ? pages[size_t(page)].cursor : -1, int(bool(confirm)),
                        int(paused), int(game_running()), initials ? initials->text().c_str() : "-", settings.volume, settings.rumble,
                        settings.joy_buttons[0], capture_joy_for ? *capture_joy_for : -1, int(pad != nullptr),
                        int(joy != nullptr), int(last_input_joy), int(board->inputs.p1_left),
                        int(board->inputs.p1_right), int(board->inputs.p1_fire));
                SDL_Log("SCREEN selecting=%d sel=%d game=%s rom=%d lang=%s", int(selecting), sel_cursor, info().id,
                        int(rom_loaded), ae::kLanguages[settings.language].id);
                SDL_Log("PADS count=%zu active=%s type=%d family=%d confirm_btn=%d fire_btn=%s", pads.size(),
                        pad ? pad_name().c_str() : "-", int(ui.pad_type), int(ui.pad_family), int(confirm_button()),
                        ae::pad_button_string(settings.buttons[size_t(ae::Action::Fire)]));
                for (const Hit& h : hits)
                    if (h.slide_x1 > h.slide_x0)
                        SDL_Log("SLIDER item=%d x0=%.0f x1=%.0f y=%.0f", h.item, h.slide_x0, h.slide_x1,
                                h.rect.y + h.rect.h / 2);
            } else SDL_Log("test input: unknown command %s", c.c_str());
        }
    }

    void shutdown() {
        // Only a game being played: an abandoned game stays the one to resume.
        autosave();
        save_settings();
    }
};

} // namespace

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

    // A 16:9 window sized from the screen, like the game's side-panel layout expects.
    int win_w = 1280, win_h = 720;
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) {
        win_h = std::max(540, int(float(usable.h) * 0.82f));
        win_w = win_h * 16 / 9;
        if (win_w > int(float(usable.w) * 0.95f)) {
            win_w = int(float(usable.w) * 0.95f);
            win_h = win_w * 9 / 16;
        }
    }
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
    const SDL_WindowFlags win_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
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

    if (app.settings.fullscreen) SDL_SetWindowFullscreen(app.window, true);
    if (!app.ui.init(app.renderer)) {
        std::fprintf(stderr, "fonts: %s\n", SDL_GetError());
        return 1;
    }

    app.vsync = app.cmd.vsync && SDL_SetRenderVSync(app.renderer, 1);
    if (!app.cmd.vsync) SDL_SetRenderVSync(app.renderer, 0);
    app.configure_pacing();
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

    while (app.running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) app.handle_event(ev);
        app.after_events();
        app.poll_long_press();
        app.poll_directions();
        app.update_light();
        app.run_test_input();
        app.update_time_mode();

        const bool active = app.game_started && !app.paused && !app.in_menu && !app.selecting;
        if (app.pacer.locked) {
            // One game frame per refresh (or per 2 / 4). When the driver
            // skips a refresh, the frames it would have shown are emulated
            // anyway, so that the game keeps its speed.
            const uint64_t rpf = uint64_t(app.pacer.refreshes_per_frame);
            const uint64_t due = refresh_index / rpf + 1;
            if (!active) {
                emulated = due;
            } else if (emulated < due) {
                if (app.settings.frame_delay_ms > 0)
                    SDL_DelayPrecise(uint64_t(app.settings.frame_delay_ms) * 1'000'000ull);
                for (int n = 0; emulated < due && n < 4; ++n, ++emulated) app.emulate_frame();
                emulated = due;
            }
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
            uint64_t now = SDL_GetTicksNS();
            // A slow refresh is caught up, up to 8 frames; beyond, time is dropped.
            if (now > next_deadline + 8 * frame_ns) next_deadline = now - 7 * frame_ns;
            while (now >= next_deadline) {
                if (active) app.emulate_frame();
                next_deadline += frame_ns;
            }
            app.frame_alpha = active ? std::clamp(1.0 - double(next_deadline - now) / double(frame_ns), 0.0, 1.0) : 1.0;
            app.draw();
            // A driver that ignores vsync would spin: leave the CPU some rest.
            if (SDL_GetTicksNS() - now < 1'000'000ull) SDL_DelayPrecise(1'000'000ull);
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
    SDL_DestroyTexture(app.texture);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
