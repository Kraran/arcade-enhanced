// Arcade Enhanced - milestone 1: playable in a window.
//
// usage: arcade_enhanced [path/to/invaders.zip]
// The ROM is never bundled: the player supplies it (command line, drag and
// drop onto the window, or invaders.zip next to the executable).

#include "../core/machine.h"
#include "../core/rom.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr int W = ae::Machine::kScreenWidth;
constexpr int H = ae::Machine::kScreenHeight;
constexpr int kDefaultScale = 3;

enum class Palette { Mono, Bands };

// Colour bands that imitate the coloured film stuck on the original monitor.
uint32_t band_color(int x, int y) {
    const uint32_t white = 0xFFFFFF, red = 0xFF3030, green = 0x30FF50;
    if (y >= 32 && y < 64) return red;
    if (y >= 184 && y < 240) return green;
    if (y >= 240 && x >= 16 && x < 134) return green;
    return white;
}

struct App {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Gamepad* pad = nullptr;
    ae::Machine machine;
    bool rom_loaded = false;
    std::string status;
    bool paused = false;
    bool fullscreen = false;
    Palette palette = Palette::Bands;
    std::array<uint8_t, W * H> mono{};
    std::vector<uint32_t> pixels = std::vector<uint32_t>(W * H, 0);

    bool load(const std::string& path) {
        ae::RomLoadResult r = ae::load_invaders_rom(path);
        for (const auto& m : r.messages) SDL_Log("rom: %s", m.c_str());
        if (!r.ok) {
            status = "ROM invalide : " + (r.messages.empty() ? std::string("?") : r.messages.back());
            return false;
        }
        machine.load_rom(r.program);
        rom_loaded = true;
        status = r.verified ? "" : "ROM non verifiee";
        return true;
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
            fire = fire || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
            in.start1 = in.start1 || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START);
            in.coin = in.coin || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK);
        }
        // On the upright cabinet both players share the same controls.
        in.p1_left = in.p2_left = left;
        in.p1_right = in.p2_right = right;
        in.p1_fire = in.p2_fire = fire;
        machine.inputs = in;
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
        if (!status.empty()) SDL_RenderDebugText(renderer, 4, 4, status.c_str());
        if (paused) SDL_RenderDebugText(renderer, 88, 124, "PAUSE");
        SDL_RenderPresent(renderer);
    }
};

std::string default_rom_path(int argc, char** argv) {
    if (argc > 1) return argv[1];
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
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    App app;
    if (!SDL_CreateWindowAndRenderer("Arcade Enhanced", W * kDefaultScale, H * kDefaultScale,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &app.window, &app.renderer)) {
        std::fprintf(stderr, "window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderLogicalPresentation(app.renderer, W, H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    app.texture = SDL_CreateTexture(app.renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(app.texture, SDL_SCALEMODE_NEAREST);

    // Frame pacing: one emulated frame per refresh (or per N refreshes on
    // 120/240 Hz displays). The game then runs at the display rate, 0.77 %
    // faster than the original 59.54 Hz on a 60 Hz screen. Without vsync we
    // fall back to a timer at the original rate.
    bool vsync = SDL_SetRenderVSync(app.renderer, 1);
    float refresh = 0.0f;
    if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(app.window)))
        refresh = mode->refresh_rate;
    if (refresh <= 0.0f) vsync = false;
    int presents_per_frame = vsync ? std::max(1, int(std::lround(refresh / ae::Machine::kRefreshHz))) : 1;
    SDL_Log("display %.2f Hz, vsync %s, %d refresh(es) per emulated frame", refresh, vsync ? "on" : "off",
            presents_per_frame);

    std::string rom = default_rom_path(argc, argv);
    if (!rom.empty()) app.load(rom);

    const uint64_t frame_ns = uint64_t(1e9 / ae::Machine::kRefreshHz);
    uint64_t next_deadline = SDL_GetTicksNS();
    uint64_t present_index = 0;
    bool running = true;

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_DROP_FILE:
                if (ev.drop.data) app.load(ev.drop.data);
                break;
            case SDL_EVENT_GAMEPAD_ADDED:
                if (!app.pad) app.pad = SDL_OpenGamepad(ev.gdevice.which);
                break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                if (app.pad && SDL_GetGamepadID(app.pad) == ev.gdevice.which) {
                    SDL_CloseGamepad(app.pad);
                    app.pad = nullptr;
                }
                break;
            case SDL_EVENT_KEY_DOWN:
                if (ev.key.repeat) break;
                switch (ev.key.key) {
                case SDLK_ESCAPE: running = false; break;
                case SDLK_P: app.paused = !app.paused; break;
                case SDLK_F2:
                    app.palette = app.palette == Palette::Mono ? Palette::Bands : Palette::Mono;
                    break;
                case SDLK_F3:
                    if (app.rom_loaded) app.machine.reset();
                    break;
                case SDLK_F11:
                    app.fullscreen = !app.fullscreen;
                    SDL_SetWindowFullscreen(app.window, app.fullscreen);
                    break;
                case SDLK_RETURN:
                    if (ev.key.mod & SDL_KMOD_ALT) {
                        app.fullscreen = !app.fullscreen;
                        SDL_SetWindowFullscreen(app.window, app.fullscreen);
                    }
                    break;
                default: break;
                }
                break;
            default: break;
            }
        }

        if (app.rom_loaded && !app.paused && present_index % uint64_t(presents_per_frame) == 0) {
            app.read_inputs(); // read as late as possible, just before emulating
            app.machine.run_frame();
            app.upload_frame();
        }
        app.draw();
        ++present_index;

        if (!vsync) {
            next_deadline += frame_ns;
            uint64_t now = SDL_GetTicksNS();
            if (next_deadline > now) SDL_DelayPrecise(next_deadline - now);
            else next_deadline = now; // too late: resync instead of spiralling
        }
    }

    if (app.pad) SDL_CloseGamepad(app.pad);
    SDL_DestroyTexture(app.texture);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
