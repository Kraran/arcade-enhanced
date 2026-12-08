// Where each sound comes from, read from the game's work RAM.
//
// The board is mono. For a stereo picture, each effect is placed at the
// horizontal position of what makes it: the cannon for its shot and its
// death, the invader blowing up, the saucer, and for the march the centre
// of gravity of the invaders still alive. Positions are those the game keeps
// in RAM; nothing comes from the program itself.
#pragma once

#include "machine.h"

namespace ae {

// Horizontal positions from -1 (left) to 1 (right), 0 being the middle.
// -1 and 1 are the leftmost and rightmost places any sprite reaches: the
// edges of the invaders' sweep.
struct SoundPositions {
    float cannon = 0.0f;    // the player's cannon (its shot leaves from there)
    float shot = 0.0f;      // the player's shot in flight, else the cannon
    float invader = 0.0f;   // the invader blowing up
    float saucer = 0.0f;    // the saucer
    float fleet = 0.0f;     // centre of gravity of the invaders alive
    int fleet_count = 0;    // how many were counted (0: no rack in RAM)
};

// Centre x of a sprite, in the game's Xr units, to a position.
float stereo_position(float centre_xr);

SoundPositions read_sound_positions(const Machine& m);

// Constant-power panning, scaled so that a sound in the middle is as loud as
// in mono: pan -1 is all left, 1 all right. Gains for the left and right channel.
// Shared by every board that places its sounds in the stereo field.
void pan_gains(float pan, float gains[2]);

// Time a change of place glides over, in seconds: no click when a source moves.
constexpr float kPanGlideSeconds = 0.005f;

} // namespace ae
