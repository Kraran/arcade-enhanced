// The conveyor belts of Donkey Kong's second screen, for its smooth motion.
// The game carries Mario, Kong and the pies along but draws the belts still;
// here their surface moves with what lies on it, and their wheels turn with
// it, without slipping. The middle belt is two, both going to the oil drum or
// both away from it.
#pragma once

#include "dkong.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class DonkeyKongBelts {
public:
    static constexpr uint32_t kClear = 0x01000000u;

    // After every emulated frame.
    void update(const DonkeyKong& dk);
    bool shown() const { return shown_; } // the belts are on the picture
    // How far belt b (0 top, 1 middle, its right half, 2 bottom) has gone to
    // the right at display time t, in pixels.
    double travel(int b, double t) const;

    // Moves the belts on the picture k times larger that holds the tiles.
    void draw(const DonkeyKong& dk, double t, int k, std::vector<uint32_t>& out) const;
    // The wheel in slot i, 16k x 16k. False: not a wheel.
    bool draw_wheel(const DonkeyKong& dk, int i, const uint8_t* s, double t, int k, std::vector<uint32_t>& out) const;

private:
    struct Belt {
        std::array<int, 4> at{}; // pixels to the right, newest first
        uint8_t timer = 0;
    };
    std::array<Belt, 3> belts_{};
    uint64_t frame_ = 0;
    bool shown_ = false;
};

} // namespace ae
