#include "app.h"

#include <utility>

namespace ae::app {

void App::load_test_input() {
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

SDL_Joystick* App::plug_virtual(bool gamepad, const std::string& model) {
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

void App::push_key(const std::string& name) {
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

void App::run_test_input() {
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
                {"advanced", Page::Advanced}, {"scores", Page::Scores},
                {"stats", Page::Stats}, {"achievements", Page::Achievements}, {"all-stats", Page::AllStats}, {"replays", Page::Replays}, {"replay", Page::Replay}};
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
        else if (c == "view-shot") test_view_shot = arg(1);
        else if (c == "quit") running = false;
        else if (c == "state") {
            const int page = stack.empty() ? -1 : int(stack.back());
            SDL_Log("STATE t=%.1f about=%d menu=%d page=%d cursor=%d confirm=%d paused=%d running=%d initials=%s "
                    "folded=%d volume=%d rumble=%d joy.fire=%d capture_joy=%d pad=%d joy=%d last_joy=%d in=%d%d%d",
                    seconds(), about ? *about : -1, int(in_menu), page, page >= 0 ? pages[size_t(page)].cursor : -1, int(bool(confirm)),
                    int(paused), int(game_running()), initials ? initials->text().c_str() : "-", int(menu_folded), settings.volume, settings.rumble,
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

} // namespace ae::app
