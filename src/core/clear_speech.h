// A clearer voice for the games that speak by phonemes (Votrax SC-01): the
// same phonemes, said by a speaker of our own instead of the chip. A formant
// synthesizer: a glottal pulse and breath through the five resonances of a
// man's mouth, which glide from one sound to the next, with the closures,
// bursts and hisses of the consonants, a little slower than the chip.
// Original implementation, from the general phonetics of English.
#pragma once

#include <array>
#include <cstdint>
#include <deque>

namespace ae {

class ClearSpeech {
public:
    // The chip starts a phoneme (0-63) that lasts `ms`.
    void say(uint8_t phoneme, double ms);
    // The next sample, around -1 to 1.
    float sample(int rate);
    bool speaking() const { return playing_ || !queue_.empty(); }
    void reset();

    struct Resonator {
        double a = 1, b = 0, c = 0, y1 = 0, y2 = 0;
        void set(double hz, double width, double rate);
        double run(double x);
    };

private:
    struct Segment {
        uint8_t phoneme;
        double ms;
    };
    struct Shape { // what the mouth does, at one time
        std::array<double, 3> f{};
        double voice = 0, breath = 0, hiss = 0, nose = 0;
        uint8_t hisser = 0; // whose hiss
    };
    void next_segment();
    void control(double rate); // every kStep ms
    Shape shape(double t) const;

    static constexpr double kStep = 1.0;
    std::deque<Segment> queue_;
    uint8_t earlier_ = 0x3F, first_ = 0x3F; // the phonemes before the one before
    Segment before_{0x3F, 100}, now_{0x3F, 0}, after_{0x3F, 100};
    bool playing_ = false;
    double waited_ = 0, t_ = 0, phrase_ = 0; // milliseconds
    double to_control_ = 0;
    int rate_ = 0;

    Shape target_;
    double voice_ = 0, breath_ = 0, hiss_ = 0; // smoothed
    double phase_ = 0, period_ = 0, pitch_ = 110, tilt_ = 0, last_ = 0;
    uint32_t noise_ = 0x1234567;
    std::array<Resonator, 5> mouth_;
    std::array<Resonator, 3> hiss_filters_;
    std::array<double, 3> hiss_gains_{};
    double hiss_flat_ = 0;
};

} // namespace ae
