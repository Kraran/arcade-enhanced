// The echo of a cave: a sound sent in comes back from the walls, one side
// then the other, softer and duller each time, blurred by the rock. Light, and
// computed at the output's rate. Not part of any cabinet.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace ae {

class CaveEcho {
public:
    static constexpr float kSeconds = 0.17f, kFar = 1.27f; // to the first wall, and the other one's
    static constexpr float kBack = 0.36f;  // what a wall sends back of what it hears
    static constexpr float kWet = 0.42f;   // of the echo, beside the sound itself

    void clear();
    // How much of the sounds enters the cave, 0 to 1: it gets there in a fraction of a second.
    void open(float much) { wanted_ = much; }
    // One sample of what is sent, both sides; what comes back is added to `out`.
    void run(const float* in, float* out, int rate);
    // Nothing to compute: closed, and the last echo has died.
    bool silent() const { return wanted_ == 0.0f && quiet_ > rate_; }

private:
    struct Line {
        std::vector<float> held;
        size_t at = 0;
        float oldest() const { return held[at]; }
        void put(float v) {
            held[at] = v;
            if (++at == held.size()) at = 0;
        }
    };
    void build(int rate);

    int rate_ = 0;
    int quiet_ = 1 << 30; // samples since the last one that was heard
    float wanted_ = 0.0f, sent_ = 0.0f, pace_ = 0.0f, low_pace_ = 0.0f, high_pace_ = 0.0f;
    std::array<Line, 2> walls_;
    std::array<std::array<Line, 2>, 2> rock_; // two all-pass filters a side
    std::array<float, 2> dull_{}, deep_{};
};

} // namespace ae
