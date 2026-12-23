#include "app.h"

// Paths: the folders next to the program, and each game's save files and slots.

namespace ae::app {

void App::setup_paths() {
    const char* base = SDL_GetBasePath();
    base_dir = base ? path_of(base) : fs::current_path();
    roms_dir = base_dir / "roms";
    save_dir = base_dir / "save";
    artwork_dir = base_dir / "artwork";
    captures_dir = base_dir / "captures"; // made on the first F12
    videos_dir = base_dir / "videos";     // made with the first video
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

fs::path App::settings_path() const { return save_dir / "settings.ini"; }

fs::path App::game_dir() const { return save_dir / info().id; }

fs::path App::hiscore_path() const { return game_dir() / "hiscore.txt"; } // before the table: read once

fs::path App::scores_path() const { return game_dir() / "scores.txt"; }

fs::path App::nvram_path() const { return game_dir() / "nvram.bin"; } // games that keep their own table (EAROM)

fs::path App::autosave_path() const { return game_dir() / "autosave.state"; }

fs::path App::slot_path() const {
    return game_dir() / ("slot" + std::to_string(std::clamp(settings.state_slot, 1, 9)) + ".state");
}

void App::migrate_save_files() {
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

bool App::slot_used() const { std::error_code ec; return fs::exists(slot_path(), ec); }

std::string App::slot_suffix() const {
    return std::string(T(" (emplacement ", " (slot ")) + std::to_string(settings.state_slot) + ")";
}

bool App::save_state_now() {
    const bool ok = rom_loaded && save_state_to(slot_path());
    notify(ok ? T("État sauvé", "State saved") + slot_suffix() : std::string(T("Échec de la sauvegarde", "Save failed")));
    beep(ok ? UiSound::Select : UiSound::Error);
    return ok;
}

bool App::load_state_now() {
    const bool ok = rom_loaded && load_state_from(slot_path(), game_in_progress());
    notify(ok ? T("État chargé", "State loaded") + slot_suffix()
              : T("Pas d'état sauvé", "No saved state") + slot_suffix());
    beep(ok ? UiSound::Select : UiSound::Error);
    return ok;
}

void App::change_slot(int dir) {
    settings.state_slot = (settings.state_slot - 1 + dir + 9) % 9 + 1;
    notify(std::string(T("Emplacement ", "Slot ")) + std::to_string(settings.state_slot) +
           (slot_used() ? "" : T(" (vide)", " (empty)")));
    beep(UiSound::Move);
}

void App::save_settings() {
    if (settings.save(settings_path())) {
        settings_save_failed = false;
        return;
    }
    SDL_Log("settings: cannot write %s", path_str(settings_path()).c_str());
    // Once per failure, not at every menu page closed.
    if (!settings_save_failed) notify(T("Impossible d'enregistrer les réglages", "Cannot save the settings"));
    settings_save_failed = true;
}

} // namespace ae::app
