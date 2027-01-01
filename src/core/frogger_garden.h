// The banks and the bushes of Frogger's realistic scene (frogger_scene.h):
// lavender along the road, in the violet of the board's own banks, and a
// hedge with orange flowers around the five bays. All of it is computed; a
// light wind moves it, which depends on the time alone.
#pragma once

#include "frogger.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class FroggerGarden {
public:
    static constexpr std::array<int, 2> kBanks = {128, 224}; // pixels: their tops
    static constexpr int kBank = 16;
    static constexpr int kHedgeRow = 3, kHedgeRows = 3; // of tiles
    static constexpr int kHedgeFrom = 20; // pixels: the top of its picture, with its shadow

    static bool is_bank_row(int row) { return row == 16 || row == 17 || row == 28 || row == 29; }
    // The tiles of the board that it is drawn instead of.
    static bool covers(int row, uint16_t tile) {
        return is_bank_row(row) ? tile >= 0x48 && tile <= 0x4B : row >= kHedgeRow && row < kHedgeRow + kHedgeRows && tile >= 0x40 && tile <= 0x47;
    }
    // Whether the hedge grows there (game pixels): the bays are open below its top.
    static bool in_hedge(float x, float y);

    void make(int k);
    // Over the river and the road, the picture k times larger.
    void paint(double t, int k, std::vector<uint32_t>& out);
    // The nearest lavender of the middle bank once more, from one fine pixel to another: in front of what stands there.
    void paint_front(double t, int k, int from, int end, std::vector<uint32_t>& out);

private:
    static constexpr int kPad = 3; // clear pixels on each side, for what the wind brings
    struct Strip {                 // plants side by side
        int top = 0, high = 0;     // game pixels
        std::vector<uint32_t> dots; // premultiplied, alpha on top
    };
    void make_bank(int k, int top, uint32_t seed);
    void make_hedge(int k);
    static constexpr int kRun = 8; // fine pixels moved together
    void feel_wind(double t, int k, size_t bank, size_t row); // into wind_
    void bend(const Strip& strip, int k, int y);              // ... and move_, for a line of it
    // A line of a strip, each run moved by move_ (in 1/16 of a fine pixel).
    void blow(const uint32_t* from, int k, uint32_t* to) const;

    std::array<std::vector<uint32_t>, 2> ground_;
    std::array<std::vector<Strip>, 2> plants_;
    Strip hedge_;
    std::vector<uint8_t> hedge_shade_; // what it leaves of the light around it, out of 255
    std::vector<int> move_;
    std::vector<int> wind_;
    std::array<std::vector<int>, 4> waves_;
};

} // namespace ae
