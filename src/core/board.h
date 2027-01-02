// One emulated arcade board, seen from the application: every game driver
// (core/games.h lists them) implements this interface, so the menu, the
// scores, the save states, the rewind and the launcher work the same way
// for each game. What only one game has (the smooth motion of the invaders,
// their colour overlays...) stays in that game's own class.
#pragma once

#include "core/rom.h"
#include "core/vector.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ae {

struct PacManDips;   // Pac-Man's cabinet rules (pacman.h)

// One line of a high score table.
struct ScoreEntry {
    std::string initials; // three capital letters, or "---" (record kept from before the table)
    int score = 0;
};
struct GalaxianDips; // Galaxian's (galaxian.h)

// Logical inputs, independent from keyboard or gamepad. A game reads the
// ones its cabinet has (no up and down on a left / right only cabinet).
struct Inputs {
    bool coin = false;
    bool start1 = false;
    bool start2 = false;
    bool p1_left = false, p1_right = false, p1_fire = false;
    bool p2_left = false, p2_right = false, p2_fire = false;
    bool p1_up = false, p1_down = false;
    bool p2_up = false, p2_down = false;
    // More buttons, for the cabinets that have them (Asteroids Deluxe:
    // thrust and shields).
    bool p1_button2 = false, p1_button3 = false;
    bool p2_button2 = false, p2_button3 = false;
    // Defender, whose two players share its controls: hyperspace, reverse.
    bool p1_button4 = false, p1_button5 = false;
    bool tilt = false;
    // An analog control (Lunar Lander's thrust lever), 0 to 255; -1 when the
    // application leaves it to the buttons.
    int pedal = -1;
};

// Fixed facts about a game, the same for every copy of its board.
struct GameInfo {
    const char* id;      // MAME set name: roms/<id>.zip, save/<id>/, artwork/<id>.zip
    const char* title;   // shown on the game selection screen
    const char* maker;   // the company that made the original
    // When the original first came out in arcades, wherever that was, and not
    // the copyright year of its ROMs (Asteroids Deluxe: 1980, out in 1981).
    int year, month;     // month: 1 to 12
    int width, height;   // the picture, upright, in game pixels
    double refresh_hz;   // frames per second of the original board
    bool four_way;       // joystick in four directions (up and down used), else left / right only
    int buttons;         // action buttons on the cabinet (fire...): 0 when the stick is all
    int max_score;       // the scores the game can show, for the side panel and the table
    // The first of the buttons Fire, Thrust, Shield the cabinet has (Lunar
    // Lander: thrust and abort, no fire): `buttons` counts from Fire.
    int first_button = 0;
    // A one player cabinet (no 2 player game).
    bool one_player = false;
    // The player picks a mission with the second start button (Lunar Lander).
    bool mission_select = false;
    // No Thrust button among them (Phoenix: Fire and Shield).
    bool skip_thrust = false;
    // The stick also goes at an angle, up or down with left or right (with four_way).
    bool eight_way = false;
    bool has_button(int i) const { return i >= first_button && i < buttons && !(skip_thrust && i == 1); }
    bool missions_select() const { return mission_select; }
};

class Board {
public:
    virtual ~Board() = default;

    Inputs inputs; // read at each frame

    virtual const GameInfo& info() const = 0;

    // Loads the player's ROM set (a .zip, or a folder of loose chips).
    virtual RomLoadResult load_roms(const std::string& path) = 0;
    virtual void reset() = 0;
    virtual void run_frame() = 0;
    virtual uint64_t frame_count() const = 0;

    // Full machine state (RAM, CPU, video, sound). ROM is not included.
    virtual std::vector<uint8_t> save_state() const = 0;
    virtual bool load_state(const std::vector<uint8_t>& data) = 0;
    // Becomes the same as `other`, a board of the same game with the same
    // ROM: everything, what the pictures and the sounds remember included
    // (save_state() leaves it out). Quick enough for every frame.
    virtual bool copy_from(const Board& other) {
        (void)other;
        return false;
    }

    // The last frame, upright, info().width x info().height XRGB8888 pixels.
    virtual void render_rgb(uint32_t* out) const = 0;
    // Vector games: the lines of the last frame, in picture units, for the
    // application to draw at the window's size (render_rgb() then gives a
    // plain picture only). nullptr for raster games.
    virtual const VectorList* vectors() const { return nullptr; }
    // The lines with the moving objects where they really are, finer than
    // the vector generator's whole units, and, with `alpha` below 1, placed
    // between the last frame (alpha 1) and the one before (0): the smooth
    // motion of the vector games. Default: the lines as drawn.
    virtual const VectorList* smooth_vectors(float alpha) { (void)alpha; return vectors(); }
    // The sound of the last frame: `frames` stereo samples at `rate` Hz,
    // interleaved, added to `out`. Boards whose sound the application
    // synthesizes itself (see Machine) leave it silent.
    virtual void mix_sound(float* out, int frames, int rate) {
        (void)out;
        (void)frames;
        (void)rate;
    }

    // The machine is saying something (the games with a voice).
    virtual bool speaking() const { return false; }

    // Width of the stereo picture for boards that place their sounds
    // themselves in mix_sound(): 0 mono (as the cabinet), 1 full left to right.
    // The others ignore it.
    virtual void set_stereo(float width) { (void)width; }

    // Cabinet rules (DIP switches) of Pac-Man, from the settings. Other
    // boards ignore it.
    virtual void set_pacman_dips(const PacManDips& dips) { (void)dips; }
    // The same for Galaxian.
    virtual void set_galaxian_dips(const GalaxianDips& dips) { (void)dips; }

    // The language of the game's own texts (core/game_text.h), 0 for the
    // original English. Raster games translate what they print; Atari's
    // vector games set their language switches.
    virtual void set_text_language(int lang) { text_language_ = lang; }
    int text_language() const { return text_language_; }
    bool own_texts() const { return own_texts_; }
    // The program's own texts, whatever the language: some speak French
    // (Scramble, Moon Cresta, Berzerk), where English is a translation too.
    virtual void set_own_texts(bool own) { own_texts_ = own; }

    // What the game keeps in its work RAM, for the side panel, the scores
    // and the launcher.
    virtual bool game_running() const = 0;     // a game is played (not the attract mode)
    virtual int credits() const = 0;
    virtual int players() const = 0;           // 1 or 2, in the current game
    virtual int current_player() const = 0;    // 0 or 1
    virtual int score(int player) const = 0;
    virtual int lives() const = 0;             // of the player up, the one in play included
    virtual int high_score() const = 0;
    virtual void set_high_score(int score) = 0;
    // The program still tests or clears its RAM after power on: nothing may
    // be written into it yet (the restored high score waits).
    virtual bool booting() const { return false; }
    // Frames the program may take to count an inserted coin: the launcher
    // inserts it again past that (Space Invaders ignores the coins of its
    // boot, so a short wait keeps its start quick; Lunar Lander takes 22).
    virtual int coin_count_frames() const { return 12; }
    // Games where the player picks a mission (Lunar Lander) before the start:
    // their count, and the one the cabinet's lamps show now (-1 when none).
    virtual int missions() const { return 0; }
    virtual int mission() const { return -1; }
    // The cabinet's outputs (lamps), by their MAME names ("lamp0"...), for
    // the artwork: 0 off, 1 on, -1 when the board has no such output.
    virtual int output(const std::string& name) const {
        (void)name;
        return -1;
    }

    // Games that keep their own high score table, initials included, in a
    // memory that survives power off (EAROM, NVRAM): its contents for the
    // save folder, and the table read from it. Empty for the others (the
    // application then keeps the table and asks for the initials).
    virtual std::vector<ScoreEntry> score_table() const { return {}; }
    // A game whose own table this application kept in earlier versions
    // (nvram.bin), now kept by the application: the entries to carry over.
    virtual std::vector<ScoreEntry> import_nvram(const std::vector<uint8_t>& data) const {
        (void)data;
        return {};
    }
    // The application's table of best scores, best first (given at every
    // frame), for games that show a whole table of their own.
    virtual void set_score_list(const std::vector<ScoreEntry>& list) { (void)list; }
    virtual std::vector<uint8_t> nvram() const { return {}; }
    virtual bool set_nvram(const std::vector<uint8_t>& data) {
        (void)data;
        return false;
    }

protected:
    int text_language_ = 0;
    bool own_texts_ = false;
};

} // namespace ae
