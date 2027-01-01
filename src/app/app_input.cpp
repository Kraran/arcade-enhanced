#include "app.h"

// Input: reading the keyboard, the gamepad and the joystick into the board's inputs.

namespace ae::app {

SDL_Scancode App::key_of(ae::Action a) const {
    const SDL_Scancode k = settings.keys[size_t(a)];
    if (info().four_way && (a == ae::Action::Thrust || a == ae::Action::Shield) &&
        (k == settings.keys[size_t(ae::Action::Up)] || k == settings.keys[size_t(ae::Action::Down)]))
        return a == ae::Action::Thrust ? SDL_SCANCODE_X : SDL_SCANCODE_C;
    return k;
}

bool App::key_down(ae::Action a, const bool* k) const { return k[key_of(a)]; }

bool App::pad_pressed(SDL_GamepadButton b) const {
    if (!pad) return false;
    if (b == ae::kPadLeftTrigger) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000;
    if (b == ae::kPadRightTrigger) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
    return SDL_GetGamepadButton(pad, b);
}

bool App::button_down(ae::Action a) const { return pad_pressed(settings.buttons[size_t(a)]); }

bool App::nintendo_swap() const { return ui.pad_family == ae::PadFamily::Nintendo && settings.nintendo_confirm_a; }

SDL_GamepadButton App::confirm_button() const { return nintendo_swap() ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH; }

SDL_GamepadButton App::cancel_button() const { return nintendo_swap() ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST; }

void App::read_inputs() {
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
    const bool skip = s1 && !start1_was_held && !in_menu && spiders_intro();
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
    fire = fire || skip;
    if (pad && !hotkey) {
        const int ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        const int ay = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (info().eight_way) {
            // Up or down, and left or right, each on its own; a stick pushed
            // hard one way may lean a little to the side.
            const int far = std::max(std::abs(ax), std::abs(ay));
            const bool sideways = std::abs(ax) * 5 > far * 2, upright = std::abs(ay) * 5 > far * 2; // past ~22 degrees
            left = left || (sideways && ax < -12000 * 2 / 5 && far > 12000);
            right = right || (sideways && ax > 12000 * 2 / 5 && far > 12000);
            up = up || (upright && ay < -12000 * 2 / 5 && far > 12000);
            down = down || (upright && ay > 12000 * 2 / 5 && far > 12000);
        } else if (four_way && std::abs(ay) > std::abs(ax)) {
            // On a 4-way game the analogue stick at an angle gives its main direction only.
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
    // No thrust (Phoenix): its button (B on a gamepad) raises the shield too.
    if (b3 && !b2) shield = shield || held(ae::Action::Thrust);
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
    in.p1_button4 = info().has_button(3) && held(ae::Action::Hyperspace);
    in.p1_button5 = info().has_button(4) && held(ae::Action::Reverse);
    in.p1_up = in.p2_up = up;
    in.p1_down = in.p2_down = down;
    in.p1_left = in.p2_left = left;
    in.p1_right = in.p2_right = right;
    in.p1_fire = in.p2_fire = fire;
    board->inputs = in;
}

int App::lander_pedal(bool thrust_held, bool hotkey) {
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

} // namespace ae::app
