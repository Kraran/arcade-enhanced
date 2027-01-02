// The picture ahead of the board, to take back the time a game's own program
// lets by before it answers the player.
//
// Most of these programs read the stick during one frame and draw what it
// does during the next: whatever the computer, the picture that answers comes
// one frame late. So a second board, a copy of the one that plays, is run a
// frame further with the same inputs, and that is the picture shown. The game
// itself (its sound, its scores, its saved states, its replays) is not
// touched: only the picture comes sooner.
//
// As the program does not answer sooner, the picture shown ahead is the one the
// game comes to a frame later, whatever the player does meanwhile. Measured on
// the ROMs: 0 to 1.7 % of the pictures differ from it, when the program reads
// the stick at the very end of its frame, and by a pixel or a shot come a
// frame sooner, for one frame.
#pragma once

#include "core/board.h"

#include <string_view>

namespace ae {

// Frames a game can be shown ahead: those its program lets by between a stick
// or a button changing and the first picture that shows it, less one, measured
// on each ROM. 0: the game answers in the same frame, always (Moon Cresta) or
// too often (Gorf, Satan's Hollow, Lunar Lander's turns): its picture would have to be taken back.
int frames_ahead(std::string_view id);

// Makes `ahead` what `board` becomes `frames` frames later, its inputs held.
// False when it could not (then show the board itself).
template <class Run>
bool look_ahead(const Board& board, Board& ahead, int frames, Run&& run) {
    if (frames <= 0 || !ahead.copy_from(board)) return false;
    for (int i = 0; i < frames; ++i) run(ahead);
    return true;
}

} // namespace ae
