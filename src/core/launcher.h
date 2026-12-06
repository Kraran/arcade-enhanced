// Starts a 1 or 2 player game straight away, without coins.
//
// The player never deals with credits: the launcher presses the coin switch
// and then the start button on the machine's input ports, as a person at the
// cabinet would, until the game reports that a game is running. The ROM is
// neither patched nor written to; only the inputs are driven.
#pragma once

#include "core/machine.h"

namespace ae {

class Launcher {
public:
    enum class Result { Idle, Busy, Started, Failed };

    // Work RAM of the game read by the launcher.
    static constexpr uint16_t kGameMode = 0x20EF; // 0: attract mode, 1: game running
    static constexpr uint16_t kCredits = 0x20EB;  // BCD

    void request(int players);
    void cancel() { players_ = 0; }
    bool busy() const { return players_ != 0; }
    int players() const { return players_; }

    // Call once per frame, before Machine::run_frame(). Sets the coin and
    // start inputs while a launch is under way and leaves them released
    // otherwise. Started and Failed are returned once, then Idle again.
    Result drive(const Machine& m, Inputs& in);

    static bool game_running(const Machine& m) { return m.peek(kGameMode) != 0; }
    static int credits(const Machine& m);

    // Blanks the "CREDIT 00" counter that the game prints at the bottom
    // right, in a picture from Machine::render_mono(). Nothing else is ever
    // drawn there: the reserve ships are at the left, under the ground line.
    static void hide_credit_counter(uint8_t* picture);

    // Blanks "INSERT COIN" (and its "INSERT CCOIN" variant) in the attract
    // mode. Each letter cell is compared with the game's own font, read from
    // the loaded ROM, so the demo's invaders passing there are never touched
    // and the letters vanish as the game types them.
    static void hide_insert_coin(const Machine& m, uint8_t* picture);

    // A switch is held for kHold frames, then released for kHold frames:
    // the game counts a coin on release and reads the start button once per
    // frame, so this is well within what it sees.
    static constexpr int kHold = 4;
    static constexpr int kTimeout = 15 * 60; // frames: about 15 seconds

private:
    int players_ = 0;
    int tick_ = 0;
};

} // namespace ae
