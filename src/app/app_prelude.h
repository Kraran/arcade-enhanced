// The application's prelude, shared by main.cpp: command line, display
// helpers (palettes, pacing, performance counters), audio, file helpers, menu
// sounds and the menu model. Moved out of main.cpp unchanged; in the internal
// namespace ae::app, since main.cpp's anonymous namespace is not visible from
// another file.
#pragma once

#include "../core/attract_demo.h"
#include "../core/machine.h"
#include "../core/rain_sound.h"
#include "../core/sound.h"
#include "ui.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ae::app {

namespace fs = std::filesystem;

// The Space Invaders picture, kept as one byte per pixel for its own
// colouring, smoothing and motion (other games are drawn in colour by their board).
constexpr int W = ae::Machine::kScreenWidth;
constexpr int H = ae::Machine::kScreenHeight;

constexpr int kAudioRate = 48000;
constexpr double kAudioTargetSec = 0.045;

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

CmdLine parse_cmdline(int argc, char** argv);

// ---------------------------------------------------------------- display

uint32_t band_color(int x, int y);

constexpr int kPaletteCount = 6;
// Not in the menu: white with a green ground line, used under an artwork's
// colour overlay (the overlays leave most of that line white).
constexpr int kPaletteUnderOverlay = 100;
constexpr int kGroundLine = 239; // row of the line under the player's base

uint32_t rgb(float r, float g, float b);

// Hue 0..1 to a bright colour.
uint32_t hue_color(float h);

// Colour of a lit pixel at (x, y) of the 224x256 picture.
uint32_t palette_color(int palette, int x, int y);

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
    uint64_t hands = 0; // from the hands read to the picture handed to the screen
    double hands_ms = 0;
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
        hands_ms = double(hands) / n / 1e6;
        hands = 0;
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
    ae::RainSound rain;    // Frogger's, under the game's sounds
    float raining = 0.0f;  // how strong, in this frame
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
        rain.mix(buf.data(), n, kAudioRate, raining, synth.stereo);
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
std::string path_str(const fs::path& p);
fs::path path_of(const std::string& utf8);

std::optional<std::vector<uint8_t>> read_file(const fs::path& p);

// Atomic (core/atomic_file.h): a crash in the middle keeps the previous file.
bool write_file(const fs::path& p, const std::vector<uint8_t>& data);

// ---------------------------------------------------------------- menu sounds

// Short synthesized beeps for the menu, on their own stream so that they
// play while the game sound is paused.
struct UiSound {
    SDL_AudioStream* stream = nullptr;
    enum Kind { Move, Select, Back, Toggle, Error, Trophy };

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
        case Trophy: notes = {{784, 784, 0.09f}, {988, 988, 0.09f}, {1175, 1175, 0.09f}, {1568, 1568, 0.32f}}; break;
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
    // A switch: its positions side by side, drawn at the bottom of the page,
    // apart from the lines (the page's last item).
    std::vector<std::string> positions = {};
    std::function<int()> position = {};        // the current one
    std::function<void(int)> pick = {};        // a click on one of them
    bool invaders_only = false;                // Options > Game: a Space Invaders setting, hidden for the other games
    bool explosions_only = false;              // Options > Game: animated explosions (Space Invaders, Asteroids Deluxe, Lunar Lander)
    bool pacman_only = false;                  // Options > Game: a Pac-Man setting, hidden for the other games
    bool galaxian_only = false;                // Options > Game: a Galaxian setting, hidden for the other games
    bool sky_only = false;                     // Options > Game: the parallax sky (Galaxian, Galaga), Phoenix's painted sky
    bool living_only = false;                  // Options > Game: the bezel that comes alive (Gorf, Satan's Hollow, Donkey Kong, Berzerk, Lunar Lander, Phoenix, Galaga, Galaxian, Moon Cresta, Asteroids Deluxe, Pac-Man, Scramble, Spiders)
    bool scenery_only = false;                 // Options > Game: the scenery of Satan's Hollow, of Frogger, of Defender
    bool flame_only = false;                   // Options > Game: Moon Cresta's or Scramble's engine flame
    bool mooncrst_only = false;                // Options > Game: a Moon Cresta setting
    bool dkong_only = false;                   // Options > Game: a Donkey Kong setting
    bool spiders_only = false;                 // Options > Game: a Spiders setting
    bool defender_only = false;                // Options > Game: a Defender setting
    bool frogger_only = false;                 // Options > Game: a Frogger setting
    bool gorf_only = false;                    // Options > Game: a Gorf setting
    bool quick_only = false;                   // Options > Game: the pace of Asteroids Deluxe, Moon Cresta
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
                  Rom, About, Scores, Initials, GameLanguage, Stats, Achievements, AllStats,
                  Replays, Replay, Count };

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
    int position = -1;                // a switch: the position under the pointer
};
constexpr int kHitConfirmYes = -10, kHitConfirmNo = -11, kHitOpenMenu = -12;
constexpr int kHitInitialsSave = -20, kHitInitialsSkip = -21, kHitInitialsLetter = -30; // -30, -31, -32: the letters
// The About window (as in Swarm Attack) and the panel logo that opens it.
constexpr int kHitAboutPhoto = -40, kHitAboutProfile = -41, kHitAboutProject = -42, kHitAboutClose = -43;
constexpr int kHitAboutLink = -44, kHitAboutWindow = -45, kHitAboutVeil = -46, kHitLogo = -47;
constexpr int kHitReplayBar = -50, kHitReplayPause = -51, kHitReplayLeave = -52, kHitFilmCancel = -53;
constexpr const char* kAuthorName = "Franck Fornasari (Kraran)";
constexpr const char* kAuthorUrl = "https://github.com/Kraran";
constexpr const char* kProjectUrl = "https://github.com/Kraran/arcade-enhanced";

} // namespace ae::app
