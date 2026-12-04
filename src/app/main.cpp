// Arcade Enhanced - milestone 3: launcher menu.
//
// usage: arcade_enhanced [options] [path/to/invaders.zip]
//   --sync=auto|exact, --frame-delay=MS, --volume=0..100, --mono, --fullscreen, --no-vsync
// Command line options override the saved settings for this session only.
//
// The ROM is never bundled. The player puts it in the "roms" folder next to
// the executable (created on first launch): the game then starts by itself.
// It can also be given on the command line, dropped on the window or picked
// from the menu; it is then copied into "roms" for the next launches.

#include "../core/machine.h"
#include "../core/rom.h"
#include "../core/sound.h"
#include "settings.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int W = ae::Machine::kScreenWidth;
constexpr int H = ae::Machine::kScreenHeight;
constexpr int kDefaultScale = 3;
constexpr int kAudioRate = 48000;
constexpr double kAudioTargetSec = 0.045;
constexpr uint64_t kLongPressNs = 600'000'000ull;

// ---------------------------------------------------------------- options

struct CmdLine {
    std::string rom;
    std::optional<bool> exact_sync, mono, fullscreen;
    std::optional<int> frame_delay_ms, volume;
    bool vsync = true;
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
        else if (const char* v = value("--frame-delay=")) o.frame_delay_ms = std::clamp(std::atoi(v), 0, 12);
        else if (const char* v = value("--volume=")) o.volume = std::clamp(std::atoi(v), 0, 100);
        else if (a == "--mono") o.mono = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (a.rfind("--", 0) != 0) o.rom = a;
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

struct Pacer {
    bool locked = false;
    int refreshes_per_frame = 1;
    double emu_rate = ae::Machine::kRefreshHz;
    float refresh = 0.0f;

    void configure(float display_hz, bool vsync, bool exact) {
        refresh = display_hz;
        locked = false;
        refreshes_per_frame = 1;
        emu_rate = ae::Machine::kRefreshHz;
        if (!exact && vsync && display_hz > 0.0f) {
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

// ---------------------------------------------------------------- audio

struct Audio {
    SDL_AudioStream* stream = nullptr;
    ae::SoundSynth synth{kAudioRate};
    std::vector<float> buf;
    double acc = 0.0;
    bool paused = false;

    void open() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kAudioRate};
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!stream) SDL_Log("audio unavailable: %s", SDL_GetError());
        else SDL_ResumeAudioStreamDevice(stream);
    }
    int queued_samples() const { return stream ? SDL_GetAudioStreamQueued(stream) / int(sizeof(float)) : 0; }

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
        if (queued < target / 3) n += int(target / 2);
        buf.resize(size_t(n));
        synth.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), n);
        SDL_PutAudioStreamData(stream, buf.data(), n * int(sizeof(float)));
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

std::string path_str(const fs::path& p) { return p.string(); }

std::optional<std::vector<uint8_t>> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::nullopt;
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool write_file(const fs::path& p, const std::vector<uint8_t>& data) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    return bool(f);
}

// ---------------------------------------------------------------- menu model

struct MenuItem {
    std::string label;
    std::function<std::string()> value;  // optional: shown on the right
    std::function<void()> activate;      // Enter / A
    std::function<void(int)> adjust;     // Left / Right
    std::function<bool()> enabled;       // optional: greyed out when false
    bool is_enabled() const { return !enabled || enabled(); }
};

struct MenuPage {
    std::string title;
    std::vector<MenuItem> items;
    int cursor = 0;
    std::function<std::string()> note; // optional line under the title
};

enum class Page { Main, Display, Sound, Controls, Cabinet, Rom, Count };

// ---------------------------------------------------------------- app

struct App {
    ae::Settings settings;
    CmdLine cmd;
    fs::path base_dir, roms_dir, save_dir;

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Gamepad* pad = nullptr;
    ae::Machine machine;
    Audio audio;
    Pacer pacer;
    bool vsync = false;
    bool running = true;

    // State
    bool rom_loaded = false;
    bool rom_verified = false;
    std::string rom_source;
    bool game_started = false;
    bool in_menu = false;
    bool paused = false;
    int saved_high_score = 0;
    uint8_t last_port3 = 0;

    // Menu
    std::array<MenuPage, size_t(Page::Count)> pages;
    std::vector<Page> stack;
    std::optional<int> capture_key_for;    // action waiting for a key
    std::optional<int> capture_button_for; // action waiting for a pad button
    uint64_t start_pressed_at = 0;
    bool start_long_fired = false;
    float stick_y_prev = 0.0f;
    uint32_t file_dialog_event = 0;

    // Display
    std::array<uint8_t, W * H> mono{};
    std::vector<uint32_t> pixels = std::vector<uint32_t>(W * H, 0);
    std::string osd;
    uint64_t osd_until = 0;
    uint64_t stat_t0 = 0;
    int stat_frames = 0;
    double measured_fps = 0.0;
    float stars_t = 0.0f;

    // ------------------------------------------------------------ paths

    void setup_paths() {
        const char* base = SDL_GetBasePath();
        base_dir = base ? fs::path(base) : fs::current_path();
        roms_dir = base_dir / "roms";
        save_dir = base_dir / "save";
        std::error_code ec;
        fs::create_directories(roms_dir, ec);
        fs::create_directories(save_dir, ec);
        if (ec || !fs::is_directory(save_dir)) {
            if (char* pref = SDL_GetPrefPath("ArcadeEnhanced", "ArcadeEnhanced")) {
                save_dir = fs::path(pref);
                SDL_free(pref);
            }
        }
        SDL_Log("roms: %s", path_str(roms_dir).c_str());
        SDL_Log("save: %s", path_str(save_dir).c_str());
    }
    fs::path settings_path() const { return save_dir / "settings.ini"; }
    fs::path hiscore_path() const { return save_dir / "hiscore.txt"; }
    fs::path autosave_path() const { return save_dir / "autosave.state"; }
    fs::path slot_path() const { return save_dir / "slot1.state"; }

    void save_settings() { settings.save(path_str(settings_path())); }

    // ------------------------------------------------------------ messages

    void notify(const std::string& text) {
        osd = text;
        osd_until = SDL_GetTicksNS() + 2'000'000'000ull;
    }

    // ------------------------------------------------------------ ROM

    // Looks for the ROM in the roms folder (any zip or the loose chips), then
    // next to the executable and in the current folder.
    std::string find_rom() {
        std::vector<fs::path> candidates = {roms_dir / "invaders.zip"};
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(roms_dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".zip" && e.path().filename() != "invaders.zip")
                candidates.push_back(e.path());
        candidates.push_back(roms_dir / "invaders");
        candidates.push_back(roms_dir);
        candidates.push_back(base_dir / "invaders.zip");
        candidates.push_back(fs::current_path(ec) / "invaders.zip");
        for (const auto& c : candidates) {
            if (!fs::exists(c, ec)) continue;
            ae::RomLoadResult r = ae::load_invaders_rom(path_str(c));
            if (r.ok) return path_str(c);
        }
        return {};
    }

    bool load_rom(const std::string& path, bool start) {
        ae::RomLoadResult r = ae::load_invaders_rom(path);
        for (const auto& m : r.messages) SDL_Log("rom: %s", m.c_str());
        if (!r.ok) {
            notify(r.messages.empty() ? std::string("ROM invalide") : "ROM invalide : " + r.messages.back());
            return false;
        }
        machine.load_rom(r.program);
        audio.synth.reset();
        rom_loaded = true;
        rom_verified = r.verified;
        rom_source = path;
        copy_into_roms(path);
        if (start) start_game();
        if (!r.verified) notify("ROM chargee, version non verifiee");
        return true;
    }

    // A ROM picked elsewhere is copied into the roms folder so that the
    // game starts by itself next time.
    void copy_into_roms(const std::string& path) {
        std::error_code ec;
        fs::path src(path);
        if (!fs::is_regular_file(src, ec)) return;
        fs::path dst = roms_dir / "invaders.zip";
        if (fs::exists(dst, ec)) return;
        if (fs::equivalent(src.parent_path(), roms_dir, ec)) return;
        if (fs::copy_file(src, dst, ec)) {
            notify("ROM copiee dans le dossier roms");
            rom_source = path_str(dst);
        }
    }

    // ------------------------------------------------------------ game

    void start_game() {
        machine.reset();
        audio.synth.reset();
        last_port3 = 0;
        game_started = true;
        close_menu();
    }

    void apply_settings_to_machine() {
        machine.dips.lives = settings.lives;
        machine.dips.bonus_at_1000 = settings.bonus_at_1000;
        audio.synth.volume = float(settings.volume) / 100.0f;
        audio.synth.muted = settings.muted;
    }

    void load_high_score() {
        std::ifstream f(hiscore_path());
        int v = 0;
        if (f >> v) saved_high_score = std::clamp(v, 0, 9999);
    }
    void store_high_score(int v) {
        saved_high_score = v;
        std::ofstream f(hiscore_path(), std::ios::trunc);
        f << v << "\n";
    }

    bool save_state_to(const fs::path& p) {
        if (!game_started) return false;
        return write_file(p, machine.save_state());
    }
    bool load_state_from(const fs::path& p) {
        if (!rom_loaded) return false;
        auto data = read_file(p);
        if (!data || !machine.load_state(*data)) return false;
        audio.synth.reset();
        last_port3 = machine.sound_port3();
        game_started = true;
        if (machine.high_score() < saved_high_score) machine.set_high_score(saved_high_score);
        return true;
    }

    // ------------------------------------------------------------ pacing

    void configure_pacing() {
        float hz = 0.0f;
        if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)))
            hz = mode->refresh_rate;
        pacer.configure(hz, vsync, settings.exact_sync);
        SDL_Log("display %.2f Hz, vsync %s, %s", hz, vsync ? "on" : "off",
                pacer.locked ? "locked to display" : "timer at 59.54 Hz");
    }

    // ------------------------------------------------------------ input

    bool key_down(ae::Action a, const bool* k) const { return k[settings.keys[size_t(a)]]; }
    bool button_down(ae::Action a) const { return pad && SDL_GetGamepadButton(pad, settings.buttons[size_t(a)]); }

    void read_inputs() {
        const bool* k = SDL_GetKeyboardState(nullptr);
        auto held = [&](ae::Action a) { return key_down(a, k) || button_down(a); };
        ae::Inputs in;
        in.coin = held(ae::Action::Coin);
        in.start1 = held(ae::Action::Start1);
        in.start2 = held(ae::Action::Start2);
        bool left = held(ae::Action::Left);
        bool right = held(ae::Action::Right);
        bool fire = held(ae::Action::Fire);
        if (pad) {
            int16_t ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            left = left || ax < -12000;
            right = right || ax > 12000;
        }
        in.p1_left = in.p2_left = left;
        in.p1_right = in.p2_right = right;
        in.p1_fire = in.p2_fire = fire;
        machine.inputs = in;
    }

    void emulate_frame() {
        apply_settings_to_machine();
        read_inputs();
        // The game clears its high score while booting: restore ours just after.
        bool restore_hs = machine.frame_count() == 2;
        if (restore_hs && saved_high_score > 0) machine.set_high_score(saved_high_score);
        machine.run_frame();
        audio.push(machine, pacer.emu_rate);
        for (const auto& e : machine.sound_events()) {
            if (e.port != 3) continue;
            uint8_t rise = uint8_t(e.value & ~last_port3);
            if ((rise & 0x04) && pad) SDL_RumbleGamepad(pad, 0xC000, 0x9000, 450);
            last_port3 = e.value;
        }
        if (machine.frame_count() > 2) {
            int hs = machine.high_score();
            if (hs > saved_high_score) store_high_score(hs);
        }
        upload_frame();
        ++stat_frames;
    }

    void upload_frame() {
        machine.render_mono(mono);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                size_t i = size_t(y) * W + size_t(x);
                uint32_t on = settings.mono ? 0xFFFFFF : band_color(x, y);
                pixels[i] = mono[i] ? on : 0x000000;
            }
        SDL_UpdateTexture(texture, nullptr, pixels.data(), W * int(sizeof(uint32_t)));
    }

    // ------------------------------------------------------------ menu

    void open_menu(Page p = Page::Main) {
        in_menu = true;
        stack = {Page::Main};
        if (p != Page::Main) stack.push_back(p);
        auto& page = pages[size_t(stack.back())];
        page.cursor = first_enabled(page, 0, 1);
        audio.pause(true);
    }
    void close_menu() {
        if (!game_started) return; // nothing to go back to
        in_menu = false;
        stack.clear();
        capture_key_for.reset();
        capture_button_for.reset();
        audio.pause(paused);
        save_settings();
    }
    void push_page(Page p) {
        stack.push_back(p);
        auto& page = pages[size_t(p)];
        page.cursor = first_enabled(page, 0, 1);
    }
    void back() {
        if (capture_key_for || capture_button_for) {
            capture_key_for.reset();
            capture_button_for.reset();
            return;
        }
        save_settings();
        if (stack.size() > 1) stack.pop_back();
        else close_menu();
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
        auto& p = current_page();
        p.cursor = first_enabled(p, p.cursor + dir, dir);
    }
    void menu_adjust(int dir) {
        auto& item = current_page().items[size_t(current_page().cursor)];
        if (item.is_enabled() && item.adjust) item.adjust(dir);
    }
    void menu_activate() {
        auto& item = current_page().items[size_t(current_page().cursor)];
        if (!item.is_enabled()) return;
        if (item.activate) item.activate();
        else if (item.adjust) item.adjust(1);
    }

    static std::string on_off(bool v) { return v ? "Oui" : "Non"; }

    void build_menus() {
        MenuItem back_item{"Retour", nullptr, [this] { back(); }, nullptr, nullptr};

        auto& m = pages[size_t(Page::Main)];
        m.title = "MENU";
        m.items = {
            {"Jouer", nullptr,
             [this] { if (game_started) close_menu(); else start_game(); },
             nullptr, [this] { return rom_loaded; }},
            {"Reprendre", nullptr,
             [this] {
                 if (load_state_from(autosave_path())) close_menu();
                 else notify("Pas de partie a reprendre");
             },
             nullptr, [this] { std::error_code ec; return rom_loaded && fs::exists(autosave_path(), ec); }},
            {"Recommencer", nullptr, [this] { start_game(); }, nullptr, [this] { return game_started; }},
            {"Sauver l'etat", nullptr,
             [this] { notify(save_state_to(slot_path()) ? "Etat sauve" : "Echec de la sauvegarde"); },
             nullptr, [this] { return game_started; }},
            {"Charger l'etat", nullptr,
             [this] {
                 if (load_state_from(slot_path())) { notify("Etat charge"); close_menu(); }
                 else notify("Pas d'etat sauve");
             },
             nullptr, [this] { std::error_code ec; return rom_loaded && fs::exists(slot_path(), ec); }},
            {"Affichage", nullptr, [this] { push_page(Page::Display); }, nullptr, nullptr},
            {"Son", nullptr, [this] { push_page(Page::Sound); }, nullptr, nullptr},
            {"Controles", nullptr, [this] { push_page(Page::Controls); }, nullptr, nullptr},
            {"Borne", nullptr, [this] { push_page(Page::Cabinet); }, nullptr, nullptr},
            {"ROM", nullptr, [this] { push_page(Page::Rom); }, nullptr, nullptr},
            {"Quitter", nullptr, [this] { running = false; }, nullptr, nullptr},
        };
        m.note = [this] {
            if (!rom_loaded) return std::string("Aucune ROM : voir menu ROM");
            return std::string("Meilleur score ") + std::to_string(saved_high_score);
        };

        auto& d = pages[size_t(Page::Display)];
        d.title = "AFFICHAGE";
        d.items = {
            {"Plein ecran", [this] { return on_off(settings.fullscreen); },
             nullptr, [this](int) { settings.fullscreen = !settings.fullscreen; SDL_SetWindowFullscreen(window, settings.fullscreen); }, nullptr},
            {"Couleurs", [this] { return std::string(settings.mono ? "N et B" : "Bandes"); },
             nullptr, [this](int) { settings.mono = !settings.mono; if (rom_loaded) upload_frame(); }, nullptr},
            {"Synchro", [this] { return std::string(settings.exact_sync ? "59.54Hz" : "Ecran"); },
             nullptr, [this](int) { settings.exact_sync = !settings.exact_sync; configure_pacing(); }, nullptr},
            {"Frame delay", [this] { return std::to_string(settings.frame_delay_ms) + " ms"; },
             nullptr, [this](int dir) { settings.frame_delay_ms = std::clamp(settings.frame_delay_ms + 2 * dir, 0, 12); },
             [this] { return pacer.locked; }},
            {"Infos", [this] { return on_off(settings.show_stats); },
             nullptr, [this](int) { settings.show_stats = !settings.show_stats; }, nullptr},
            back_item,
        };
        d.note = [this] {
            char buf[40];
            SDL_snprintf(buf, sizeof buf, "Ecran %.2f Hz %s", double(pacer.refresh), pacer.locked ? "verrou" : "minuteur");
            return std::string(buf);
        };

        auto& s = pages[size_t(Page::Sound)];
        s.title = "SON";
        s.items = {
            {"Volume", [this] { return std::to_string(settings.volume); },
             nullptr, [this](int dir) { settings.volume = std::clamp(settings.volume + 10 * dir, 0, 100); }, nullptr},
            {"Son", [this] { return std::string(settings.muted ? "Coupe" : "Actif"); },
             nullptr, [this](int) { settings.muted = !settings.muted; }, nullptr},
            back_item,
        };

        auto& c = pages[size_t(Page::Controls)];
        c.title = "CONTROLES";
        c.items.clear();
        for (int i = 0; i < ae::kActionCount; ++i) {
            c.items.push_back({std::string(ae::action_label(ae::Action(i))),
                               [this, i] {
                                   if (capture_key_for == i) return std::string("touche ?");
                                   return std::string(SDL_GetScancodeName(settings.keys[size_t(i)]));
                               },
                               [this, i] { capture_key_for = i; }, nullptr, nullptr});
        }
        for (int i = 0; i < ae::kActionCount; ++i) {
            c.items.push_back({std::string("Pad ") + ae::action_label(ae::Action(i)),
                               [this, i] {
                                   if (capture_button_for == i) return std::string("bouton ?");
                                   const char* b = SDL_GetGamepadStringForButton(settings.buttons[size_t(i)]);
                                   return std::string(b ? b : "-");
                               },
                               [this, i] { capture_button_for = i; }, nullptr, nullptr});
        }
        c.items.push_back({"Par defaut", nullptr, [this] { settings.reset_controls(); notify("Controles par defaut"); }, nullptr, nullptr});
        c.items.push_back(back_item);
        c.note = [this] {
            return std::string(pad ? "Manette connectee" : "Pas de manette");
        };

        auto& k = pages[size_t(Page::Cabinet)];
        k.title = "BORNE";
        k.items = {
            {"Vies", [this] { return std::to_string(settings.lives); },
             nullptr, [this](int dir) { settings.lives = std::clamp(settings.lives + dir, 3, 6); }, nullptr},
            {"Vie bonus", [this] { return std::string(settings.bonus_at_1000 ? "1000" : "1500"); },
             nullptr, [this](int) { settings.bonus_at_1000 = !settings.bonus_at_1000; }, nullptr},
            {"Effacer record", nullptr,
             [this] { store_high_score(0); if (rom_loaded) machine.set_high_score(0); notify("Record efface"); },
             nullptr, nullptr},
            back_item,
        };
        k.note = [] { return std::string("Effet a la prochaine partie"); };

        auto& r = pages[size_t(Page::Rom)];
        r.title = "ROM";
        r.items = {
            {"Ouvrir un fichier", nullptr, [this] { open_file_dialog(); }, nullptr, nullptr},
            {"Dossier roms", nullptr,
             [this] {
                 std::string url = "file:///" + path_str(roms_dir);
                 if (!SDL_OpenURL(url.c_str())) notify("Impossible d'ouvrir le dossier");
             },
             nullptr, nullptr},
            {"Rechercher", nullptr,
             [this] {
                 std::string p = find_rom();
                 if (p.empty()) notify("Aucune ROM trouvee");
                 else load_rom(p, true);
             },
             nullptr, nullptr},
            back_item,
        };
        r.note = [this] {
            if (!rom_loaded) return std::string("Mets la ROM dans roms");
            return std::string(rom_verified ? "ROM verifiee" : "ROM non verifiee");
        };
    }

    void open_file_dialog() {
        static const SDL_DialogFileFilter filters[] = {{"ROM (zip)", "zip"}, {"Tous les fichiers", "*"}};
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

    // Keyboard and gamepad while the menu is open.
    void menu_key(SDL_Keycode key) {
        switch (key) {
        case SDLK_UP: menu_move(-1); break;
        case SDLK_DOWN: menu_move(1); break;
        case SDLK_LEFT: menu_adjust(-1); break;
        case SDLK_RIGHT: menu_adjust(1); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: menu_activate(); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: back(); break;
        default: break;
        }
    }
    void menu_button(SDL_GamepadButton b) {
        switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: menu_move(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: menu_move(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: menu_adjust(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: menu_adjust(1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: menu_activate(); break;
        case SDL_GAMEPAD_BUTTON_EAST: back(); break;
        case SDL_GAMEPAD_BUTTON_START: close_menu(); break;
        default: break;
        }
    }

    // ------------------------------------------------------------ drawing

    void text(float x, float y, const std::string& s, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        SDL_RenderDebugText(renderer, x, y, s.c_str());
    }
    void text_centered(float y, const std::string& s, uint8_t r, uint8_t g, uint8_t b) {
        text(float(W - int(s.size()) * 8) / 2.0f, y, s, r, g, b);
    }

    // Original animated background shown when no game is running.
    void draw_stars() {
        stars_t += 1.0f;
        for (int i = 0; i < 70; ++i) {
            uint32_t h = uint32_t(i) * 2654435761u;
            float speed = 0.2f + float(h % 7) * 0.15f;
            float x = float(h % W);
            float y = std::fmod(float((h >> 8) % H) + stars_t * speed, float(H));
            uint8_t c = uint8_t(90 + (h % 120));
            SDL_SetRenderDrawColor(renderer, c, c, uint8_t(std::min(255, c + 40)), 255);
            SDL_RenderPoint(renderer, x, y);
        }
    }

    void draw_menu() {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, game_started ? 190 : 0);
        SDL_FRect full{0, 0, float(W), float(H)};
        SDL_RenderFillRect(renderer, &full);
        if (!game_started) draw_stars();

        // Title, drawn at double size.
        SDL_SetRenderScale(renderer, 2.0f, 2.0f);
        text((float(W) / 2.0f - 6 * 8) / 2.0f, 6, "ARCADE", 80, 220, 255);
        SDL_SetRenderScale(renderer, 1.0f, 1.0f);
        text_centered(32, "E N H A N C E D", 255, 200, 60);

        const MenuPage& p = current_page();
        SDL_SetRenderDrawColor(renderer, 80, 220, 255, 255);
        SDL_FRect rule{16, 46, float(W - 32), 1};
        SDL_RenderFillRect(renderer, &rule);
        text(16, 52, p.title, 80, 220, 255);
        if (p.note) {
            std::string n = p.note();
            if (n.size() > 25) n.resize(25);
            text(16, 64, n, 150, 150, 170);
        }

        // Items, scrolled if the page is long.
        const float top = 80, step = 12;
        const int visible = 12;
        int first = std::clamp(p.cursor - visible / 2, 0, std::max(0, int(p.items.size()) - visible));
        for (int i = first; i < std::min(int(p.items.size()), first + visible); ++i) {
            const MenuItem& it = p.items[size_t(i)];
            float y = top + float(i - first) * step;
            bool sel = i == p.cursor;
            if (sel) {
                SDL_SetRenderDrawColor(renderer, 30, 90, 130, 255);
                SDL_FRect bar{8, y - 2, float(W - 16), 12};
                SDL_RenderFillRect(renderer, &bar);
                SDL_SetRenderDrawColor(renderer, 80, 220, 255, 255);
                SDL_FRect mark{8, y - 2, 2, 12};
                SDL_RenderFillRect(renderer, &mark);
            }
            bool en = it.is_enabled();
            uint8_t c = en ? (sel ? 255 : 210) : 90;
            text(16, y, it.label, c, c, c);
            if (it.value) {
                std::string v = it.value();
                if (it.adjust && sel && en) v = "<" + v + ">";
                if (v.size() > 12) v.resize(12);
                text(float(W - 12 - int(v.size()) * 8), y, v, en ? 255 : 90, en ? 200 : 90, en ? 60 : 90);
            }
        }

        const char* hint = (capture_key_for || capture_button_for) ? "Appuie... Echap annule"
                                                                    : "Entree OK  Echap retour";
        text_centered(H - 12, hint, 150, 150, 170);
    }

    void draw() {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (game_started) SDL_RenderTexture(renderer, texture, nullptr, nullptr);
        if (in_menu) draw_menu();
        uint64_t now = SDL_GetTicksNS();
        if (now < osd_until) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 200);
            SDL_FRect bg{0, float(H / 2 + 52), float(W), 14};
            SDL_RenderFillRect(renderer, &bg);
            std::string o = osd.size() > 27 ? osd.substr(0, 27) : osd;
            text_centered(float(H / 2 + 55), o, 255, 255, 255);
        }
        if (paused && !in_menu) text_centered(124, "PAUSE", 255, 255, 255);
        if (settings.show_stats && !in_menu) {
            char line[64];
            SDL_snprintf(line, sizeof line, "%.2fHz %s", double(pacer.refresh), pacer.locked ? "verrou" : "minuteur");
            text(4, 224, line, 255, 255, 255);
            SDL_snprintf(line, sizeof line, "jeu %.2f/s audio %dms", measured_fps, audio.queued_samples() * 1000 / kAudioRate);
            text(4, 234, line, 255, 255, 255);
            SDL_snprintf(line, sizeof line, "delai %dms vol %d", settings.frame_delay_ms, settings.volume);
            text(4, 244, line, 255, 255, 255);
        }
        SDL_RenderPresent(renderer);

        if (stat_t0 == 0) stat_t0 = now;
        if (now - stat_t0 >= 1'000'000'000ull) {
            measured_fps = stat_frames * 1e9 / double(now - stat_t0);
            stat_frames = 0;
            stat_t0 = now;
        }
    }

    // ------------------------------------------------------------ events

    void handle_event(const SDL_Event& ev) {
        if (ev.type == file_dialog_event) {
            char* path = static_cast<char*>(ev.user.data1);
            if (path) {
                load_rom(path, true);
                SDL_free(path);
            }
            return;
        }
        switch (ev.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_DROP_FILE:
            if (ev.drop.data) load_rom(ev.drop.data, true);
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            configure_pacing();
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!pad) {
                pad = SDL_OpenGamepad(ev.gdevice.which);
                if (pad) notify(std::string("Manette : ") + SDL_GetGamepadName(pad));
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (pad && SDL_GetGamepadID(pad) == ev.gdevice.which) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
                notify("Manette deconnectee");
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
            auto b = SDL_GamepadButton(ev.gbutton.button);
            if (in_menu && capture_button_for) {
                settings.buttons[size_t(*capture_button_for)] = b;
                capture_button_for.reset();
                break;
            }
            if (in_menu) { menu_button(b); break; }
            if (b == SDL_GAMEPAD_BUTTON_GUIDE) open_menu();
            if (b == SDL_GAMEPAD_BUTTON_START) {
                start_pressed_at = SDL_GetTicksNS();
                start_long_fired = false;
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) start_pressed_at = 0;
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (in_menu && ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                float y = float(ev.gaxis.value) / 32767.0f;
                if (y < -0.6f && stick_y_prev >= -0.6f) menu_move(-1);
                if (y > 0.6f && stick_y_prev <= 0.6f) menu_move(1);
                stick_y_prev = y;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (in_menu && capture_key_for) {
                if (ev.key.repeat) break;
                if (ev.key.key == SDLK_ESCAPE) capture_key_for.reset();
                else {
                    settings.keys[size_t(*capture_key_for)] = ev.key.scancode;
                    capture_key_for.reset();
                }
                break;
            }
            if (ev.key.key == SDLK_F11 || (ev.key.key == SDLK_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
                if (!ev.key.repeat) {
                    settings.fullscreen = !settings.fullscreen;
                    SDL_SetWindowFullscreen(window, settings.fullscreen);
                }
                break;
            }
            if (in_menu) { menu_key(ev.key.key); break; }
            if (ev.key.repeat) break;
            game_key(ev.key.key);
            break;
        default: break;
        }
    }

    void game_key(SDL_Keycode key) {
        switch (key) {
        case SDLK_ESCAPE: open_menu(); break;
        case SDLK_P:
            paused = !paused;
            audio.pause(paused);
            break;
        case SDLK_F1: settings.show_stats = !settings.show_stats; break;
        case SDLK_F2:
            settings.mono = !settings.mono;
            upload_frame();
            break;
        case SDLK_F3: start_game(); break;
        case SDLK_F4:
            settings.exact_sync = !settings.exact_sync;
            configure_pacing();
            notify(settings.exact_sync ? "Synchro exacte 59.54Hz" : "Synchro ecran");
            break;
        case SDLK_F5:
            settings.frame_delay_ms = (settings.frame_delay_ms + 2) % 10;
            notify("Frame delay " + std::to_string(settings.frame_delay_ms) + " ms");
            break;
        case SDLK_F6: notify(save_state_to(slot_path()) ? "Etat sauve" : "Echec de la sauvegarde"); break;
        case SDLK_F7: notify(load_state_from(slot_path()) ? "Etat charge" : "Pas d'etat sauve"); break;
        case SDLK_M:
            settings.muted = !settings.muted;
            notify(settings.muted ? "Son coupe" : "Son actif");
            break;
        case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS:
            settings.volume = std::min(100, settings.volume + 10);
            notify("Volume " + std::to_string(settings.volume));
            break;
        case SDLK_MINUS: case SDLK_KP_MINUS:
            settings.volume = std::max(0, settings.volume - 10);
            notify("Volume " + std::to_string(settings.volume));
            break;
        default: break;
        }
    }

    // Start held on the gamepad opens the menu.
    void poll_long_press() {
        if (in_menu || !start_pressed_at || start_long_fired) return;
        if (SDL_GetTicksNS() - start_pressed_at >= kLongPressNs) {
            start_long_fired = true;
            open_menu();
        }
    }

    void shutdown() {
        if (game_started) save_state_to(autosave_path());
        save_settings();
    }
};

} // namespace

int main(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    App app;
    app.cmd = parse_cmdline(argc, argv);
    app.setup_paths();
    app.settings.load(path_str(app.settings_path()));
    if (app.cmd.exact_sync) app.settings.exact_sync = *app.cmd.exact_sync;
    if (app.cmd.mono) app.settings.mono = *app.cmd.mono;
    if (app.cmd.fullscreen) app.settings.fullscreen = *app.cmd.fullscreen;
    if (app.cmd.frame_delay_ms) app.settings.frame_delay_ms = *app.cmd.frame_delay_ms;
    if (app.cmd.volume) app.settings.volume = *app.cmd.volume;
    app.load_high_score();
    app.file_dialog_event = SDL_RegisterEvents(1);

    if (!SDL_CreateWindowAndRenderer("Arcade Enhanced", W * kDefaultScale, H * kDefaultScale,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &app.window, &app.renderer)) {
        std::fprintf(stderr, "window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(app.window, W, H);
    SDL_SetRenderLogicalPresentation(app.renderer, W, H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    app.texture = SDL_CreateTexture(app.renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    SDL_SetTextureScaleMode(app.texture, SDL_SCALEMODE_NEAREST);
    if (app.settings.fullscreen) SDL_SetWindowFullscreen(app.window, true);

    app.vsync = app.cmd.vsync && SDL_SetRenderVSync(app.renderer, 1);
    if (!app.cmd.vsync) SDL_SetRenderVSync(app.renderer, 0);
    app.configure_pacing();
    app.audio.open();
    app.build_menus();

    // ROM given on the command line, or found in the roms folder: start at once.
    std::string rom = app.cmd.rom.empty() ? app.find_rom() : app.cmd.rom;
    if (rom.empty() || !app.load_rom(rom, true)) app.open_menu(Page::Rom);

    uint64_t next_deadline = SDL_GetTicksNS();
    uint64_t refresh_index = 0;

    while (app.running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) app.handle_event(ev);
        app.poll_long_press();

        const bool active = app.game_started && !app.paused && !app.in_menu;
        if (app.pacer.locked) {
            if (active && refresh_index % uint64_t(app.pacer.refreshes_per_frame) == 0) {
                if (app.settings.frame_delay_ms > 0)
                    SDL_DelayPrecise(uint64_t(app.settings.frame_delay_ms) * 1'000'000ull);
                app.emulate_frame();
            }
            app.draw();
            ++refresh_index;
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

    app.shutdown();
    if (app.pad) SDL_CloseGamepad(app.pad);
    if (app.audio.stream) SDL_DestroyAudioStream(app.audio.stream);
    SDL_DestroyTexture(app.texture);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
