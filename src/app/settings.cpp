#include "settings.h"

#include "lang.h"
#include "theme.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>

namespace ae {

namespace {

const char* kActionKey[kActionCount] = {"left", "right", "fire", "coin", "start1", "start2"};
const char* kJoyRoleKey[kJoyRoleCount] = {"fire", "start1", "start2", "back", "menu"};

bool to_bool(const std::string& v) { return v == "1" || v == "true" || v == "yes"; }

} // namespace

const char* pad_button_string(SDL_GamepadButton b) {
    if (b == kPadLeftTrigger) return "lefttrigger";
    if (b == kPadRightTrigger) return "righttrigger";
    const char* n = SDL_GetGamepadStringForButton(b);
    return n ? n : "";
}

SDL_GamepadButton pad_button_from_string(const std::string& s) {
    if (s == "lefttrigger") return kPadLeftTrigger;
    if (s == "righttrigger") return kPadRightTrigger;
    return SDL_GetGamepadButtonFromString(s.c_str());
}

void Settings::reset_controls() {
    keys = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_SPACE,
            SDL_SCANCODE_5,    SDL_SCANCODE_1,     SDL_SCANCODE_2};
    buttons = {SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_SOUTH,
               SDL_GAMEPAD_BUTTON_BACK,      SDL_GAMEPAD_BUTTON_START,      SDL_GAMEPAD_BUTTON_NORTH};
    // Trigger and thumb button of most sticks, then the usual Select / Start
    // places of generic USB pads (buttons 9 and 10, counted from 1).
    joy_buttons = {0, 9, 8, 1, 9};
}

void Settings::apply_profile() {
    if (profile == ProfileOriginal) {
        // What the cabinet showed: square pixels, the game's own steps and drawings, no afterglow.
        smoothing = 0;
        smooth_motion = false;
        invader_poses = false;
        invader_explosions = false;
        persistence = 0;
    } else if (profile == ProfileEnhanced) {
        // Every improvement on, on square pixels (Franck prefers them unsmoothed).
        smoothing = 0;
        smooth_motion = true;
        invader_poses = true;
        invader_explosions = true;
        persistence = 2;
    }
}

bool Settings::load(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::map<std::string, std::string> kv;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    auto get = [&](const char* k) -> const std::string* {
        auto it = kv.find(k);
        return it == kv.end() ? nullptr : &it->second;
    };
    // Files written before profiles keep their own tuning: they load as Manual.
    profile = ProfileManual;
    if (auto v = get("profile")) {
        if (*v == "original") profile = ProfileOriginal;
        else if (*v == "enhanced") profile = ProfileEnhanced;
    }
    if (auto v = get("fullscreen")) fullscreen = to_bool(*v);
    if (auto v = get("mono")) palette = to_bool(*v) ? 1 : 0; // before 1.1
    if (auto v = get("palette")) palette = std::clamp(std::atoi(v->c_str()), 0, 5);
    if (auto v = get("exact_sync")) exact_sync = to_bool(*v);
    if (auto v = get("frame_delay_ms")) frame_delay_ms = std::clamp(std::atoi(v->c_str()), 0, 12);
    if (auto v = get("show_stats")) show_stats = to_bool(*v) ? 2 : 0; // before 1.2: on/off
    if (auto v = get("stats")) show_stats = std::clamp(std::atoi(v->c_str()), 0, 2);
    if (auto v = get("volume")) volume = std::clamp(std::atoi(v->c_str()), 0, 100);
    if (auto v = get("muted")) muted = to_bool(*v);
    if (auto v = get("stereo")) stereo = std::clamp(std::atoi(v->c_str()), 0, 100);
    if (auto v = get("rumble")) rumble = std::clamp(std::atoi(v->c_str()), 0, 100);
    if (auto v = get("nintendo_confirm_a")) nintendo_confirm_a = to_bool(*v);
    if (auto v = get("pad_light")) pad_light = to_bool(*v);
    if (auto v = get("lives")) lives = std::clamp(std::atoi(v->c_str()), 3, 6);
    if (auto v = get("bonus_at_1000")) bonus_at_1000 = to_bool(*v);
    if (auto v = get("rewind_seconds")) {
        const int n = std::atoi(v->c_str());
        rewind_seconds = n == 0 || n == 10 || n == 20 || n == 30 || n == 60 ? n : 30;
    }
    if (auto v = get("fast_forward")) {
        const int n = std::atoi(v->c_str());
        fast_forward = n == 2 || n == 3 || n == 4 || n == 8 ? n : 3;
    }
    if (auto v = get("state_slot")) state_slot = std::clamp(std::atoi(v->c_str()), 1, 9);
    if (auto v = get("theme")) theme = theme_index(*v);
    if (auto v = get("menu_left")) menu_left = to_bool(*v);
    if (auto v = get("menu_autohide")) menu_autohide = to_bool(*v);
    if (auto v = get("language")) language = language_index(*v);
    if (auto v = get("ui_sounds")) ui_sounds = to_bool(*v);
    if (auto v = get("integer_scale")) integer_scale = to_bool(*v);
    if (auto v = get("smoothing")) smoothing = std::clamp(std::atoi(v->c_str()), 0, 3);
    if (auto v = get("renderer")) renderer = *v;
    if (auto v = get("smooth_motion")) smooth_motion = to_bool(*v);
    if (auto v = get("invader_poses")) invader_poses = to_bool(*v);
    if (auto v = get("invader_explosions")) invader_explosions = to_bool(*v);
    if (auto v = get("persistence")) persistence = std::clamp(std::atoi(v->c_str()), 0, 10);
    if (auto v = get("artwork")) artwork = to_bool(*v);
    if (auto v = get("artwork_view")) artwork_view = *v;
    if (auto v = get("artwork_zoom")) artwork_zoom = to_bool(*v);
    if (auto v = get("artwork_hidden")) artwork_hidden = *v;
    if (auto v = get("artwork_screen_size")) artwork_screen_size = std::clamp(std::atoi(v->c_str()), 60, 100);
    if (auto v = get("artwork_frame")) artwork_margin = std::clamp(std::atoi(v->c_str()), 0, 20);
    if (auto v = get("artwork_sides")) {
        const int n = std::atoi(v->c_str());
        artwork_fill_sides = n >= 0 && n <= 2 ? n : 1;
    }
    if (auto v = get("crt")) crt = std::atoi(v->c_str()) > 0 || *v == "true";
    auto level = [&](const char* k, int& out) {
        if (auto v = get(k)) out = std::clamp(std::atoi(v->c_str()), 0, 10);
    };
    level("crt_scanlines", crt_scanlines);
    level("crt_mask", crt_mask);
    level("crt_glow", crt_glow);
    level("crt_curve", crt_curve);
    level("crt_vignette", crt_vignette);
    if (auto v = get("last_initials")) {
        if (v->size() == 3 && std::all_of(v->begin(), v->end(), [](char c) { return c >= 'A' && c <= 'Z'; }))
            last_initials = *v;
    }
    for (int i = 0; i < kActionCount; ++i) {
        if (auto v = get((std::string("key.") + kActionKey[i]).c_str())) {
            SDL_Scancode sc = SDL_GetScancodeFromName(v->c_str());
            if (sc != SDL_SCANCODE_UNKNOWN) keys[size_t(i)] = sc;
        }
        if (auto v = get((std::string("pad.") + kActionKey[i]).c_str())) {
            SDL_GamepadButton b = pad_button_from_string(*v);
            if (b != SDL_GAMEPAD_BUTTON_INVALID) buttons[size_t(i)] = b;
        }
    }
    for (int i = 0; i < kJoyRoleCount; ++i) {
        if (auto v = get((std::string("joy.") + kJoyRoleKey[i]).c_str()); v && !v->empty())
            joy_buttons[size_t(i)] = std::clamp(std::atoi(v->c_str()), 0, 127);
    }
    return true;
}

bool Settings::save(const std::string& path) const {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    f << "# Arcade Enhanced settings\n";
    static const char* kProfiles[] = {"original", "enhanced", "manual"};
    f << "profile=" << kProfiles[std::clamp(profile, 0, 2)] << "\n";
    f << "fullscreen=" << fullscreen << "\n";
    f << "palette=" << palette << "\n";
    f << "exact_sync=" << exact_sync << "\n";
    f << "frame_delay_ms=" << frame_delay_ms << "\n";
    f << "stats=" << show_stats << "\n";
    f << "volume=" << volume << "\n";
    f << "muted=" << muted << "\n";
    f << "stereo=" << stereo << "\n";
    f << "rumble=" << rumble << "\n";
    f << "nintendo_confirm_a=" << nintendo_confirm_a << "\n";
    f << "pad_light=" << pad_light << "\n";
    f << "lives=" << lives << "\n";
    f << "bonus_at_1000=" << bonus_at_1000 << "\n";
    f << "rewind_seconds=" << rewind_seconds << "\n";
    f << "fast_forward=" << fast_forward << "\n";
    f << "state_slot=" << state_slot << "\n";
    f << "theme=" << ae::theme(theme).id << "\n";
    f << "menu_left=" << menu_left << "\n";
    f << "menu_autohide=" << menu_autohide << "\n";
    f << "language=" << kLanguages[std::clamp(language, 0, kLanguageCount - 1)].id << "\n";
    f << "ui_sounds=" << ui_sounds << "\n";
    f << "integer_scale=" << integer_scale << "\n";
    f << "smoothing=" << smoothing << "\n";
    f << "renderer=" << renderer << "\n";
    f << "smooth_motion=" << smooth_motion << "\n";
    f << "invader_poses=" << invader_poses << "\n";
    f << "invader_explosions=" << invader_explosions << "\n";
    f << "persistence=" << persistence << "\n";
    f << "artwork=" << artwork << "\n";
    f << "artwork_view=" << artwork_view << "\n";
    f << "artwork_zoom=" << artwork_zoom << "\n";
    f << "artwork_hidden=" << artwork_hidden << "\n";
    f << "artwork_screen_size=" << artwork_screen_size << "\n";
    f << "artwork_frame=" << artwork_margin << "\n";
    f << "artwork_sides=" << artwork_fill_sides << "\n";
    f << "crt=" << crt << "\n";
    f << "crt_scanlines=" << crt_scanlines << "\n";
    f << "crt_mask=" << crt_mask << "\n";
    f << "crt_glow=" << crt_glow << "\n";
    f << "crt_curve=" << crt_curve << "\n";
    f << "crt_vignette=" << crt_vignette << "\n";
    f << "last_initials=" << last_initials << "\n";
    for (int i = 0; i < kActionCount; ++i) {
        f << "key." << kActionKey[i] << "=" << SDL_GetScancodeName(keys[size_t(i)]) << "\n";
        f << "pad." << kActionKey[i] << "=" << pad_button_string(buttons[size_t(i)]) << "\n";
    }
    for (int i = 0; i < kJoyRoleCount; ++i) f << "joy." << kJoyRoleKey[i] << "=" << joy_buttons[size_t(i)] << "\n";
    return bool(f);
}

} // namespace ae
