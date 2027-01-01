// An alert for Defender: the game tells with a noise that a lander has taken
// a human, never where. While it carries one up, an arrow at the edge of the
// picture shows the way to it when it is out of sight, at its height, and a
// ring beats around its dot on the scanner; both faster as it nears the top,
// where the human is lost. Nothing of the game changes.
#pragma once

#include "defender.h"
#include "defender_motion.h"

#include <cstdint>
#include <vector>

namespace ae {

class DefenderAlert {
public:
    void reset();
    // After every emulated frame.
    void update(const Defender& d);
    // Over the picture, k times larger, at display time t (in emulated frames).
    void draw(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out) const;

    bool climb = false; // over the glass panel (defender_panel.h): a dotted line to the top, where the human is lost

    struct Alarm {
        uint16_t lander = 0;
        uint16_t across = 0, across_before = 0; // in the world, 1/32 of a pixel
        float y = 0.0f, y_before = 0.0f;        // in the picture, of the lander's top
        int side = 0;                           // of the arrow: -1 left, 1 right, 0 none yet
        float arrow = 0.0f, arrow_before = 0.0f; // how much it shows, 0 to 1
        float ring = 0.0f, ring_before = 0.0f;
        float beat = 0.0f, pace = 0.0f; // beats so far, and in a frame
        bool on = true;                 // else it goes out
        float haste() const;            // 0 at the ground, 1 at the top
    };
    const std::vector<Alarm>& alarms() const { return alarms_; }
    static constexpr float kArrowHeight = 12.0f;
    // The middle of each alarm's arrow, down the picture, at time t: kept apart from the others of its side.
    std::vector<float> arrow_places(double t) const;

private:
    std::vector<Alarm> alarms_;
    std::vector<uint8_t> human_; // the game's own picture of one, kHumanW wide
    int human_w_ = 0, human_h_ = 0;
    std::vector<uint32_t> shades_;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
