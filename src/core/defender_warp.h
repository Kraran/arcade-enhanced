// The smart bomb and the hyperspace of Defender, on the smooth motion's finer
// grid. The bomb sends a shock wave from the ship through the whole picture:
// it bends what it passes like a lens, splits its colours and lights it, in
// place of the board's white flashes. A jump through hyperspace drains the
// picture into the ship, crosses a void full of streaking stars while the
// board shows nothing, and the new place opens around the ship, still bent
// there until it is whole again. The scanner and the scores are never touched,
// nor anything of the game.
#pragma once

#include "defender.h"
#include "parallel.h"
#include "spill.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace ae {

class DefenderMotion;

class DefenderWarp {
public:
    bool on = true;

    // The bomb's wave, `age` frames after it goes: how far from the ship, and when it is there.
    static constexpr float kWaveStart = 6.0f, kWaveSpeed = 10.0f, kWaveFrames = 36.0f;
    static float reach(float age) { return kWaveStart + kWaveSpeed * age; }
    static float arrival(float away) { return away > kWaveStart ? (away - kWaveStart) / kWaveSpeed : 0.0f; }
    static constexpr int kPanel = 36; // the lines above the battle

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const Defender& d);
    // Just before a picture is made in `out`, which still has the last one: it
    // may be the one to drain. Takes it, and leaves another to be written over.
    void keep(std::vector<uint32_t>& out);
    // Bends the picture, k times larger, at display time t (in emulated frames).
    void draw(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out);
    // The wave's light where it leaves the picture.
    void draw_past_edge(SpillCanvas& c, const DefenderMotion& motion, double t, int k) const;

    bool waving() const { return on && !waves_.empty(); }
    bool calm(double t) const; // the wave stands for the board's flashes
    bool jumping() const { return on && jump_ != Jump::None; }
    bool away(double t) const; // the picture is not, or not yet, that of the new place

private:
    enum class Jump : uint8_t { None, Leaving, Landing };
    struct Wave {
        float x, y; // in the world, across
        double born;
    };
    struct Point {
        float x = 0.0f, y = 0.0f;
    };
    void draw_wave(const Wave& w, const DefenderMotion& motion, double t, std::vector<uint32_t>& out);
    void draw_void(Point c, float age, float strength);
    void draw_leaving(float age, std::vector<uint32_t>& out);
    void draw_landing(float age, std::vector<uint32_t>& out);
    void in_bands(const std::function<void(int, int)>& fn); // lines under the panel

    std::vector<Wave> waves_;
    Jump jump_ = Jump::None;
    double left_ = 0.0, landed_ = 0.0;
    Point from_, to_; // the ship, in the picture
    Defender::Picture ship_;
    std::vector<uint32_t> shades_;
    uint64_t frame_ = 0;
    bool valid_ = false;

    int k_ = 1, w_ = 0, h_ = 0;
    std::vector<uint32_t> kept_, under_, void_;
    mutable ParallelFor workers_;
};

} // namespace ae
