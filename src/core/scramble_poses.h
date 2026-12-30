// The in-between pictures of Scramble, for the smooth motion. The game holds
// each of its drawings for 5 to 17 frames, then shows the next one at once:
//  - the ship: its body turns, so its windows glide along it, one way above and
//    the other way below; its two jets lengthen and shorten;
//  - flames (the ship's, the bombs', the rockets', the meteors') flow: each dot
//    goes on its way and dies while those of the next drawing come;
//  - a bomb tips over progressively;
//  - explosions grow outwards.
// Nothing is made up but the ways: the dots and their colours are the game's.
#pragma once

#include "scramble.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class ScramblePoses {
public:
    static constexpr int kMargin = 4; // pixels around a drawing, for what goes out of it
    static constexpr int kWide = Scramble::kSpriteSize + 2 * kMargin;

    // Frames the game holds a drawing for; 0: not one of an animation.
    static int hold(const Scramble::Sprite& p);

    // From the drawing `from` to p's, u from 0 to 1, k times larger, kWide * k
    // on a side, 0 where it is clear. False: these two do not follow each other.
    static bool between(const Scramble& s, uint8_t from, const Scramble::Sprite& p, double u, int k, std::vector<uint32_t>& out);

    // An explosion on the ground is made of tiles: the same drawings, a colour set for each half.
    static void blast(const Scramble& s, uint8_t from, uint8_t to, int upper, int lower, double u, int k, std::vector<uint32_t>& out);

private:
    static constexpr int kSide = Scramble::kSpriteSize;
    using Dots = std::array<uint8_t, size_t(kSide * kSide)>;
    static Dots dots(const Scramble& s, uint8_t code, uint8_t flips);
    struct Way {
        float x = 0.0f, y = 0.0f; // pixels, in the time a drawing is held
    };
    // `there`: how far a dot goes; `still`: one that does not move when it is the same in both.
    template <class There, class Still, class Seen, class Colour>
    static void flow(const Dots& a, const Dots& b, double u, int k, There there, Still still, Seen seen, Colour colour, std::vector<uint32_t>& out);
    static void nose(const Dots& now, double turn, uint32_t white, uint32_t red, uint32_t blue, int k, std::vector<uint32_t>& out);
    static void fall(const Dots& level, double u, uint8_t from, uint8_t to, uint32_t white, uint32_t blue, uint32_t red, int k, std::vector<uint32_t>& out);
};

} // namespace ae
