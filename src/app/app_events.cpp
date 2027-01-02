#include "app.h"

// Events: keyboard, mouse, gamepad and joystick event handling for the
// selector, menus and gameplay, plus window and capture events.

namespace ae::app {

void App::selector_key(const SDL_KeyboardEvent& k) {
    // A key held down repeats faster than the row can glide.
    if (k.repeat && std::abs(float(sel_target) - sel_pos) > 0.9f) return;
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

void App::selector_button(SDL_GamepadButton b) {
    if (b == confirm_button() || b == SDL_GAMEPAD_BUTTON_START) selector_activate();
    else if (b == cancel_button()) selector_back();
}

void App::selector_joy_button(int b) {
    if (joy_is(b, ae::JoyRole::Fire) || joy_is(b, ae::JoyRole::Menu)) selector_activate();
    else if (joy_is(b, ae::JoyRole::Back)) selector_back();
}

void App::menu_key(const SDL_KeyboardEvent& k) {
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
    case SDLK_ESCAPE: case SDLK_BACKSPACE: if (!k.repeat) back(); break;
    default: break;
    }
}

void App::menu_button(SDL_GamepadButton b) {
    if (b == confirm_button()) menu_activate();
    else if (b == cancel_button()) back();
    else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) menu_jump(-1);
    else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) menu_jump(1);
    else if (b == SDL_GAMEPAD_BUTTON_START) menu_start();
}

void App::menu_joy_button(int b) {
    if (joy_is(b, ae::JoyRole::Fire)) menu_activate();
    else if (joy_is(b, ae::JoyRole::Back)) back();
    else if (joy_is(b, ae::JoyRole::Menu)) menu_start();
}

void App::menu_start() {
    if (confirm || about) return;
    if (!rom_loaded || game_in_progress()) {
        close_menu(); // back to the game
        return;
    }
    // On one of the home menu's own start lines (players, Lunar Lander's
    // missions), that one; anywhere else, a one-player game.
    const int start_lines = info().mission_select ? 4 : info().one_player ? 1 : 2;
    if (stack.back() == Page::Home && current_page().cursor < start_lines) menu_activate();
    else launch_from_menu(1, last_mission);
}

const Hit* App::hit_at(float x, float y) const {
    // Last drawn first: a dialog lies over the menu lines under it.
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        const Hit& h = *it;
        if (x >= h.rect.x && x < h.rect.x + h.rect.w && y >= h.rect.y && y < h.rect.y + h.rect.h) return &h;
    }
    return nullptr;
}

void App::update_hover() {
    float mx = 0, my = 0;
    SDL_GetMouseState(&mx, &my);
    float d = SDL_GetWindowPixelDensity(window);
    const SDL_FPoint p = to_canvas(mx * d, my * d);
    const Hit* h = SDL_GetMouseFocus() == window && !last_input_pad ? hit_at(p.x, p.y) : nullptr;
    hover_item = h ? h->item : -100;
    hover_position = h ? h->position : -1;
    // A hand over what opens a web page or the About window.
    const bool link = hover_item == kHitAboutPhoto || hover_item == kHitAboutLink ||
                      (hover_item == kHitLogo && !about && !confirm && !initials_active());
    if (link != hand_cursor_on) {
        hand_cursor_on = link;
        if (!hand_cursor) hand_cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
        SDL_SetCursor(link && hand_cursor ? hand_cursor : SDL_GetDefaultCursor());
    }
}

void App::mouse_motion(float x, float y) {
    if (x != mouse_x || y != mouse_y) menu_action();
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
        // The other cards wait for a click: picking them here would make the
        // row run away under the mouse.
        int c = -1;
        if (item == kHitCard - last_card) c = last_card;
        else if (item <= kHitSelButton && item > kHitSelButton - 3) c = sel_card_count() + (kHitSelButton - item);
        if (c >= 0 && c != sel_cursor) {
            sel_cursor = c;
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

void App::mouse_click(float x, float y, int button) {
    last_input_pad = false;
    if (menu_action()) return;
    if (button == SDL_BUTTON_RIGHT || button == SDL_BUTTON_X1) { // X1: the mouse's back button
        if (initials_active()) skip_initials();
        else if (in_menu) back();
        else if (replaying()) leave_replay();
        return;
    }
    if (button != SDL_BUTTON_LEFT) return;
    const Hit* h = hit_at(x, y);
    if (!h) return;
    Hit hit = *h; // the list is rebuilt by what the click does
    if (hit.item == kHitReplayBar) {
        seek_replay_to(uint32_t(std::clamp((x - hit.rect.x) / std::max(1.0f, hit.rect.w), 0.0f, 1.0f) * float(replayer.length())));
        return;
    }
    if (hit.item == kHitReplayPause) {
        toggle_pause();
        return;
    }
    if (hit.item == kHitReplayLeave) {
        leave_replay();
        return;
    }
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
        if (hit.item <= kHitCard && hit.item > kHitCard - sel_card_count()) {
            const int card = kHitCard - hit.item;
            if (card != last_card) { // a side card comes to the middle first
                selector_aim(card, 0);
                return;
            }
            sel_cursor = card;
        } else if (hit.item <= kHitSelButton && hit.item > kHitSelButton - 3)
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
    if (it.pick) {
        it.pick(hit.position);
        return;
    }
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

void App::slider_drag_to(float x) {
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

void App::mouse_release(int button) {
    if (button != SDL_BUTTON_LEFT || !slider_drag) return;
    const bool vibration = in_menu && !stack.empty() && stack.back() == Page::Controls &&
                           *slider_drag == vibration_item;
    slider_drag.reset();
    beep(UiSound::Toggle);
    if (vibration) rumble(Rumble::Test); // feel the strength just chosen
}

void App::handle_event(SDL_Event ev) {
    if (filming()) {
        film_event(ev);
        switch (ev.type) { // the player's hands are off; the screen and the devices are not
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        case SDL_EVENT_GAMEPAD_ADDED:
        case SDL_EVENT_GAMEPAD_REMOVED:
        case SDL_EVENT_JOYSTICK_ADDED:
        case SDL_EVENT_JOYSTICK_REMOVED: break;
        default: return;
        }
    }
    if (ev.type == file_dialog_event) {
        char* path = static_cast<char*>(ev.user.data1);
        if (path) {
            open_rom_file(path);
            SDL_free(path);
        }
        return;
    }
    SDL_FPoint ev_point{};
    switch (ev.type) {
    case SDL_EVENT_QUIT: running = false; break;
    case SDL_EVENT_RENDER_TARGETS_RESET:
    case SDL_EVENT_RENDER_DEVICE_RESET:
        release_emblems(); // their content is lost: drawn again
        release_demo();
        break;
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
    case SDL_EVENT_DISPLAY_ORIENTATION:
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED:
        displays_changed();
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
        ev_point = to_canvas(ev.motion.x, ev.motion.y);
        mouse_motion(ev_point.x, ev_point.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        SDL_ConvertEventToRenderCoordinates(renderer, &ev);
        ev_point = to_canvas(ev.button.x, ev.button.y);
        mouse_click(ev_point.x, ev_point.y, ev.button.button);
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        mouse_release(ev.button.button);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (menu_action()) break;
        if (selecting && !about) selector_wheel(ev.wheel.y);
        else if (initials_active() && ev.wheel.y != 0.0f) initials_step(ev.wheel.y > 0 ? 1 : 2);
        else if (in_menu && ev.wheel.y != 0.0f) menu_move(ev.wheel.y > 0 ? -1 : 1);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        if (!use_pad(ev.gbutton.which)) break;
        if (menu_action()) break;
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
            if (!in_menu && !selecting) open_menu();
            ask_to_quit();
            break;
        }
        if (selecting && about) { menu_button(b); break; }
        if (selecting) { selector_button(b); break; }
        if (initials_active()) { initials_button(b); break; }
        if (in_menu) { menu_button(b); break; }
        if (replaying() && !(hotkey_held() && !is_hotkey_button(b))) {
            guide_combo = false;
            guide_armed = b == SDL_GAMEPAD_BUTTON_GUIDE; // leaves once released, unless used as a hotkey
            if (!is_hotkey_button(b)) replay_button(b);
            break;
        }
        if (replaying()) { // hotkey + right stick: a screenshot, as in a game
            if (b == SDL_GAMEPAD_BUTTON_RIGHT_STICK) capture_pending = true;
            break;
        }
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
        if (pad && SDL_GetGamepadID(pad) == ev.gbutton.which && ev.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) {
            const bool open = guide_armed && !guide_combo && !in_menu && !selecting && !initials_active();
            guide_armed = false;
            guide_combo = false;
            if (open && replaying()) leave_replay();
            else if (open) open_menu();
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (std::abs(ev.gaxis.value) > 16000) {
            use_pad(ev.gaxis.which);
            if (menu_action()) break;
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
        if (menu_action()) break;
        if (selecting && about) { menu_key(ev.key); break; }
        if (selecting) { selector_key(ev.key); break; }
        if (initials_active()) { initials_key(ev.key); break; }
        if (in_menu) { menu_key(ev.key); break; }
        if (replaying()) { replay_key(ev.key); break; }
        if (ev.key.repeat && ev.key.key != SDLK_K) break;
        game_key(ev.key);
        break;
    default: break;
    }
}

void App::joy_button_down(int b) {
    last_input_pad = last_input_joy = true;
    if (menu_action()) return;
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
    if (replaying()) {
        replay_joy_button(b);
        return;
    }
    if (joy_is(b, ae::JoyRole::Menu)) {
        start_pressed();
    } else if (joy_is(b, ae::JoyRole::Back)) {
        open_menu();
        beep(UiSound::Select);
    }
}

void App::start_pressed() {
    if (!paused && spiders_intro()) return; // it skips it: read_inputs()
    if (game_running() && !launcher.busy()) toggle_pause();
}

void App::controller_lost(const std::string& what) {
    if (!game_in_progress() || in_menu) {
        notify(what);
        return;
    }
    SDL_Log("controller lost during a game: pause");
    open_menu();
    beep(UiSound::Select);
    notify(what + T(" : partie en pause", ": game paused"));
}

bool App::spiders_intro() const { return spiders() && !replaying() && static_cast<const ae::Spiders&>(*board).intro(); }

void App::toggle_pause() {
    paused = !paused;
    audio.pause(paused);
    beep(paused ? UiSound::Select : UiSound::Back);
}

void App::update_pad_family() {
    if (!pad) return;
    ui.set_pad_type(SDL_GetGamepadType(pad));
    // Player 1 lights: DualSense player LEDs, Switch player lights.
    SDL_SetGamepadPlayerIndex(pad, 0);
}

SDL_Gamepad* App::use_pad(SDL_JoystickID id) {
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

std::string App::pad_kind() const {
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

bool App::key_bound(SDL_Scancode sc) const {
    for (int i = 0; i < ae::kActionCount; ++i)
        if (ae::Action(i) != ae::Action::Coin && key_of(ae::Action(i)) == sc) return true;
    return false;
}

void App::game_key(const SDL_KeyboardEvent& k) {
    if (key_bound(k.scancode)) return;
    const bool shift = (k.mod & SDL_KMOD_SHIFT) != 0;
    switch (k.key) {
    case SDLK_ESCAPE:
        // Quit, as in RetroBat, after a question.
        open_menu();
        ask_to_quit();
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
        notify(std::string(T("Couleurs : ", "Colours: ")) + palette_name(settings.shown_palette()));
        break;
    case SDLK_F: toggle_fullscreen(); break;
    case SDLK_F5:
        if (settings.low_lag) { // set by itself
            notify(T("Délai d'image ", "Frame delay ") + std::string(T("Auto", "Auto")));
            break;
        }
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

void App::frame_advance() {
    if (!game_started) return;
    if (!paused) {
        toggle_pause();
        return;
    }
    emulate_frame();
}

void App::toggle_fullscreen() {
    set_fullscreen(!settings.fullscreen);
}

void App::after_events() {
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

void App::save_shot(const std::string& file) {
    if (SDL_Surface* px = SDL_RenderReadPixels(renderer, nullptr)) {
        if (!SDL_SavePNG(px, file.c_str())) SDL_Log("shot: %s", SDL_GetError());
        SDL_DestroySurface(px);
    }
}

} // namespace ae::app
