// Arcade Enhanced - milestone 2: smooth and with sound.
//
// usage: arcade_enhanced [options] [path/to/invaders.zip]
//   --sync=auto|exact   auto: lock to the display (default); exact: 59.54 Hz timer (VRR screens)
//   --frame-delay=MS    wait MS ms after vsync before emulating (lower input latency)
//   --volume=0..100     sound volume (default 70)
//   --mono              black and white instead of colour bands
//   --fullscreen        start in fullscreen
//   --no-vsync          disable vsync (timer pacing)
//
// The ROM is never bundled: the player supplies it (command line, drag and
// drop onto the window, or invaders.zip next to the executable).

#include "../core/machine.h"
#include "../core/rom.h"
#include "../core/sound.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr int W = ae::Machine::kScreenWidth;
constexpr int H = ae::Machine::kScreenHeight;
constexpr int kDefaultScale = 3;
constexpr int kAudioRate = 48000;
constexpr double kAudioTargetSec = 0.045; // queued audio we aim for (latency)

enum class Palette { Mono, Bands };
enum class SyncMode { Auto, Exact };

struct Options {
    std::string rom;
    SyncMode sync = SyncMode::Auto;
    int frame_delay_ms = 0;
    int volume = 70;
    bool mono = false;
    bool fullscreen = false;
    bool vsync = true;
};

Options parse_options(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&](const char* key) -> const char* {
            size_t n = std::strlen(key);
            return a.compare(0, n, key) == 0 ? a.c_str() + n : nullptr;
        };
        if (const char* v = value("--sync=")) o.sync = std::string(v) == "exact" ? SyncMode::Exact : SyncMode::Auto;
        else if (const char* v = value("--frame-delay=")) o.frame_delay_ms = std::clamp(std::atoi(v), 0, 12);
        else if (const char* v = value("--volume=")) o.volume = std::clamp(std::atoi(v), 0, 100);
        else if (a == "--mono") o.mono = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (a.rfind("--", 0) != 0) o.rom = a;
    }
    return o;
}

// Colour bands that imitate the coloured film stuck on the original monitor.
uint32_t band_color(int x, int y) {
    const uint32_t white = 0xFFFFFF, red = 0xFF3030, green = 0x30FF50;
    if (y >= 32 && y < 64) return red;
    if (y >= 184 && y < 240) return green;
    if (y >= 240 && x >= 16 && x < 134) return green;
    return white;
}

// Decides when to run an emulated frame.
//  - Locked: one emulated frame every N display refreshes (vsync drives the
//    loop). On a 60 Hz screen the game runs 0.77 % faster than the board's
//    59.54 Hz: imperceptible, and every frame is shown exactly once.
//  - Timed: a precise timer at 59.54 Hz. Used for "exact" mode (ideal on
//    G-Sync/FreeSync screens), without vsync, and when the refresh rate is
//    not close to a multiple of 59.54 Hz (144 or 165 Hz without VRR).
struct Pacer {
    bool locked = false;
    int refreshes_per_frame = 1;
    double emu_rate = ae::Machine::kRefreshHz;
    float refresh = 0.0f;

    void configure(float display_hz, bool vsync, SyncMode mode) {
        refresh = display_hz;
        locked = false;
        refreshes_per_frame = 1;
        emu_rate = ae::Machine::kRefreshHz;
        if (mode == SyncMode::Auto && vsync && display_hz > 0.0f) {
            int n = std::max(1, int(std::lround(display_hz / ae::Machine::kRefreshHz)));
            double r = double(display_hz) / n;
            if (std::fabs(r / ae::Machine::kRefreshHz - 1.0) < 0.02) {
                locked = true;
                refreshes_per_frame = n;
                emu_rate = r;
            }
        }
    }
    uint64_t frame_ns() const { return uint64_t(1e9 / emu_rate); }
};

struct Audio {
    SDL_AudioStream* stream = nullptr;
    ae::SoundSynth synth{kAudioRate};
    std::vector<float> buf;
    double acc = 0.0;

    bool open() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kAudioRate};
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!stream) {
            SDL_Log("audio unavailable: %s", SDL_GetError());
            return false;
        }
        SDL_ResumeAudioStreamDevice(stream);
        return true;
    }

    int queued_samples() const {
        return stream ? SDL_GetAudioStreamQueued(stream) / int(sizeof(float)) : 0;
    }

    // Renders one emulated frame of sound. The number of samples follows the
    // real frame rate, nudged by at most 1 % to keep the queue near its target,
    // so audio never drifts from the picture.
    void push(const ae::Machine& m, double emu_rate) {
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
        if (queued < target / 3) n += int(target / 2); // refill after a stall
        buf.resize(size_t(n));
        synth.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), n);
        SDL_PutAudioStreamData(stream, buf.data(), n * int(sizeof(float)));
    }

    void pause(bool p) {
        if (!stream) return;
        if (p) {
            SDL_PauseAudioStreamDevice(stream);
        } else {
            SDL_ClearAudioStream(stream);
            SDL_ResumeAudioStreamDevice(stream);
        }
    }
};

struct App {
    Options opt;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Gamepad* pad = nullptr;
    ae::Machine machine;
    Audio audio;
    Pacer pacer;
    bool vsync = false;
    bool rom_loaded = false;
    bool paused = false;
    bool fullscreen = false;
    bool show_stats = false;
    Palette palette = Palette::Bands;
    uint8_t last_port3 = 0;
    std::string status; // persistent message (ROM problems)
    std::string osd;    // short-lived message
    uint64_t osd_until = 0;
    std::array<uint8_t, W * H> mono{};
    std::vector<uint32_t> pixels = std::vector<uint32_t>(W * H, 0);
    // Stats
    uint64_t stat_t0 = 0;
    int stat_frames = 0;
    double measured_fps = 0.0;

    void notify(const std::string& text) {
        osd = text;
        osd_until = SDL_GetTicksNS() + 2'000'000'000ull;
    }

    bool load(const std::string& path) {
        ae::RomLoadResult r = ae::load_invaders_rom(path);
        for (const auto& m : r.messages) SDL_Log("rom: %s", m.c_str());
        if (!r.ok) {
            status = "ROM invalide";
            notify(r.messages.empty() ? std::string("?") : r.messages.back());
            return false;
        }
        machine.load_rom(r.program);
        audio.synth.reset();
        rom_loaded = true;
        status = r.verified ? "" : "ROM non verifiee";
        return true;
    }

    void configure_pacing() {
        float hz = 0.0f;
        if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)))
            hz = mode->refresh_rate;
        pacer.configure(hz, vsync, opt.sync);
        SDL_Log("display %.2f Hz, vsync %s, %s", hz, vsync ? "on" : "off",
                pacer.locked ? "locked to display" : "timer at 59.54 Hz");
        if (pacer.locked) SDL_Log("%d refresh(es) per emulated frame, game at %.3f Hz", pacer.refreshes_per_frame, pacer.emu_rate);
    }

    void read_inputs() {
        const bool* k = SDL_GetKeyboardState(nullptr);
        ae::Inputs in;
        in.coin = k[SDL_SCANCODE_5] || k[SDL_SCANCODE_C];
        in.start1 = k[SDL_SCANCODE_1] || k[SDL_SCANCODE_RETURN];
        in.start2 = k[SDL_SCANCODE_2];
        bool left = k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A];
        bool right = k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D];
        bool fire = k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_UP];
        if (pad) {
            int16_t ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            left = left || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || ax < -12000;
            right = right || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || ax > 12000;
            fire = fire || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) ||
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST) ||
                   SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
            in.start1 = in.start1 || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START);
            in.start2 = in.start2 || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH);
            in.coin = in.coin || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK);
        }
        // On the upright cabinet both players share the same controls.
        in.p1_left = in.p2_left = left;
        in.p1_right = in.p2_right = right;
        in.p1_fire = in.p2_fire = fire;
        machine.inputs = in;
    }

    void emulate_frame() {
        read_inputs(); // as late as possible, just before emulating
        machine.run_frame();
        audio.push(machine, pacer.emu_rate);
        for (const auto& e : machine.sound_events()) {
            if (e.port != 3) continue;
            uint8_t rise = uint8_t(e.value & ~last_port3);
            if ((rise & 0x04) && pad) SDL_RumbleGamepad(pad, 0xC000, 0x9000, 450); // player hit
            last_port3 = e.value;
        }
        upload_frame();
        ++stat_frames;
    }

    void upload_frame() {
        machine.render_mono(mono);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                size_t i = size_t(y) * W + size_t(x);
                uint32_t on = palette == Palette::Bands ? band_color(x, y) : 0xFFFFFF;
                pixels[i] = mono[i] ? on : 0x000000;
            }
        SDL_UpdateTexture(texture, nullptr, pixels.data(), W * int(sizeof(uint32_t)));
    }

    void draw() {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (rom_loaded) SDL_RenderTexture(renderer, texture, nullptr, nullptr);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        if (!rom_loaded) {
            SDL_RenderDebugText(renderer, 8, 100, "Glisse ta ROM");
            SDL_RenderDebugText(renderer, 8, 112, "invaders.zip ici");
        }
        uint64_t now = SDL_GetTicksNS();
        if (!status.empty()) SDL_RenderDebugText(renderer, 4, 4, status.c_str());
        if (now < osd_until) SDL_RenderDebugText(renderer, 4, 14, osd.c_str());
        if (paused) SDL_RenderDebugText(renderer, 92, 124, "PAUSE");
        if (show_stats) {
            char line[64];
            SDL_snprintf(line, sizeof line, "%.2fHz %s", double(pacer.refresh), pacer.locked ? "verrou" : "minuteur");
            SDL_RenderDebugText(renderer, 4, 224, line);
            SDL_snprintf(line, sizeof line, "jeu %.2f/s audio %dms", measured_fps,
                         audio.queued_samples() * 1000 / kAudioRate);
            SDL_RenderDebugText(renderer, 4, 234, line);
            SDL_snprintf(line, sizeof line, "delai %dms vol %d", opt.frame_delay_ms, opt.volume);
            SDL_RenderDebugText(renderer, 4, 244, line);
        }
        SDL_RenderPresent(renderer);

        if (stat_t0 == 0) stat_t0 = now;
        if (now - stat_t0 >= 1'000'000'000ull) {
            measured_fps = stat_frames * 1e9 / double(now - stat_t0);
            stat_frames = 0;
            stat_t0 = now;
        }
    }

    void set_volume(int v) {
        opt.volume = std::clamp(v, 0, 100);
        audio.synth.volume = float(opt.volume) / 100.0f;
        notify("Volume " + std::to_string(opt.volume));
    }

    void toggle_fullscreen() {
        fullscreen = !fullscreen;
        SDL_SetWindowFullscreen(window, fullscreen);
    }
};

std::string default_rom_path(const std::string& given) {
    if (!given.empty()) return given;
    const char* base = SDL_GetBasePath();
    std::vector<std::string> candidates;
    if (base) candidates.push_back(std::string(base) + "invaders.zip");
    candidates.push_back("invaders.zip");
    for (const auto& c : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(c, ec)) return c;
    }
    return {};
}

} // namespace

int main(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    App app;
    app.opt = parse_options(argc, argv);
    app.palette = app.opt.mono ? Palette::Mono : Palette::Bands;

    if (!SDL_CreateWindowAndRenderer("Arcade Enhanced", W * kDefaultScale, H * kDefaultScale,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &app.window, &app.renderer)) {
        std::fprintf(stderr, "window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderLogicalPresentation(app.renderer, W, H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    app.texture = SDL_CreateTexture(app.renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(app.texture, SDL_SCALEMODE_NEAREST);
    if (app.opt.fullscreen) app.toggle_fullscreen();

    app.vsync = app.opt.vsync && SDL_SetRenderVSync(app.renderer, 1);
    if (!app.opt.vsync) SDL_SetRenderVSync(app.renderer, 0);
    app.configure_pacing();

    app.audio.open();
    app.audio.synth.volume = float(app.opt.volume) / 100.0f;

    std::string rom = default_rom_path(app.opt.rom);
    if (!rom.empty()) app.load(rom);

    uint64_t next_deadline = SDL_GetTicksNS();
    uint64_t refresh_index = 0;
    bool running = true;

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_DROP_FILE:
                if (ev.drop.data) app.load(ev.drop.data);
                break;
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
                app.configure_pacing();
                break;
            case SDL_EVENT_GAMEPAD_ADDED:
                if (!app.pad) {
                    app.pad = SDL_OpenGamepad(ev.gdevice.which);
                    if (app.pad) app.notify(std::string("Manette : ") + SDL_GetGamepadName(app.pad));
                }
                break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                if (app.pad && SDL_GetGamepadID(app.pad) == ev.gdevice.which) {
                    SDL_CloseGamepad(app.pad);
                    app.pad = nullptr;
                    app.notify("Manette deconnectee");
                }
                break;
            case SDL_EVENT_KEY_DOWN:
                if (ev.key.repeat) break;
                switch (ev.key.key) {
                case SDLK_ESCAPE: running = false; break;
                case SDLK_P:
                    app.paused = !app.paused;
                    app.audio.pause(app.paused);
                    break;
                case SDLK_F1: app.show_stats = !app.show_stats; break;
                case SDLK_F2:
                    app.palette = app.palette == Palette::Mono ? Palette::Bands : Palette::Mono;
                    break;
                case SDLK_F3:
                    if (app.rom_loaded) {
                        app.machine.reset();
                        app.audio.synth.reset();
                    }
                    break;
                case SDLK_F4:
                    app.opt.sync = app.opt.sync == SyncMode::Auto ? SyncMode::Exact : SyncMode::Auto;
                    app.configure_pacing();
                    app.notify(app.opt.sync == SyncMode::Auto ? "Synchro : ecran" : "Synchro : exacte 59.54Hz");
                    next_deadline = SDL_GetTicksNS();
                    break;
                case SDLK_F5:
                    app.opt.frame_delay_ms = (app.opt.frame_delay_ms + 2) % 10;
                    app.notify("Frame delay " + std::to_string(app.opt.frame_delay_ms) + " ms");
                    break;
                case SDLK_F11: app.toggle_fullscreen(); break;
                case SDLK_RETURN:
                    if (ev.key.mod & SDL_KMOD_ALT) app.toggle_fullscreen();
                    break;
                case SDLK_M:
                    app.audio.synth.muted = !app.audio.synth.muted;
                    app.notify(app.audio.synth.muted ? "Son coupe" : "Son actif");
                    break;
                case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: app.set_volume(app.opt.volume + 10); break;
                case SDLK_MINUS: case SDLK_KP_MINUS: app.set_volume(app.opt.volume - 10); break;
                default: break;
                }
                break;
            default: break;
            }
        }

        const bool active = app.rom_loaded && !app.paused;
        if (app.pacer.locked) {
            // Vsync drives the loop: present blocks until the next refresh.
            if (active && refresh_index % uint64_t(app.pacer.refreshes_per_frame) == 0) {
                if (app.opt.frame_delay_ms > 0) SDL_DelayPrecise(uint64_t(app.opt.frame_delay_ms) * 1'000'000ull);
                app.emulate_frame();
            }
            app.draw();
            ++refresh_index;
        } else {
            // Timer at 59.54 Hz: present only when a new frame exists, so a
            // variable refresh rate screen follows the game exactly.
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

    if (app.pad) SDL_CloseGamepad(app.pad);
    if (app.audio.stream) SDL_DestroyAudioStream(app.audio.stream);
    SDL_DestroyTexture(app.texture);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
