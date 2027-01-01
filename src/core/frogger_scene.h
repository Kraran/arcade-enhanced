// A realistic river and road for Frogger, in place of the board's blue and
// black: running water that catches the light, worn asphalt with its lines,
// and between them the banks and the hedge of frogger_garden.h.
// All of it is computed. The water depends on the time alone: a pause stops
// it, a rewind brings it back.
#pragma once

#include "frogger.h"
#include "frogger_garden.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class FroggerScene {
public:
    static constexpr int kRiverTop = 24;                 // pixels: under the scores
    static constexpr int kRoadTop = 144, kRoadEnd = 224; // between the two banks

    // Whether the river, the road and the bays are there; else it is a page of text.
    static bool shows(const Frogger& s);
    void prepare(int k) { // a tenth of a second, the first time
        if (k_ != k) make(k);
    }
    // What is behind the tiles (but those of FroggerGarden::covers()) at display time t (in frames), the picture k times larger.
    // A page of text (not `board`) has the river above and asphalt without lines under it.
    void paint(double t, int k, std::vector<uint32_t>& out, bool board = true);
    FroggerGarden& garden() { return garden_; }

private:
    static constexpr int kTile = 128; // game pixels: each layer of waves begins again
    struct Waves {                    // the water's slopes, and how fast they drift
        std::vector<int16_t> x, y;
        double vx = 0.0, vy = 0.0;
    };
    void make(int k);
    void make_waves(Waves& w, int k, float shortest, float longest, int count, float steep, uint32_t seed);
    void make_light();
    static void make_road(int k, int high, bool lanes, std::vector<uint32_t>& road);

    int k_ = 0;
    std::array<Waves, 3> waves_;
    static constexpr int kLight = 128;       // steps of slope
    std::vector<uint32_t> light_;            // the colour of a slope, kLight x kLight
    std::vector<uint32_t> road_, page_; // page_: under a page of text
    FroggerGarden garden_;
    std::vector<int16_t> slope_x_, slope_y_; // of a line
};

} // namespace ae
