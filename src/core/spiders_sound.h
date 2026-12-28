// The analog sound of the Spiders board, simulated part by part: the note
// (a counter loaded by the sound processor, its four outputs mixed through
// resistors), the noise of a 17-bit shift register and the four effects it
// or a 555 makes, switched by the main processor. The circuit and the
// component models follow MAME's spiders_a.cpp by Derrick Renaud and Hans
// Andersson, and its discrete sound core (disc_*.hxx by K.Wilkins, D.Renaud
// and Couriersud: BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

class SpidersSound {
public:
    // The circuit is stepped every 3 cycles of the board's 700 kHz clock, and
    // 5 steps make a sample.
    static constexpr double kStepHz = 700000.0 / 3.0;
    static constexpr int kStepsPerSample = 5;
    static constexpr double kRate = kStepHz / kStepsPerSample; // 46667 Hz

    void reset();

    // The sound processor's outputs: the note's pitch, and which of the
    // counter's outputs are heard besides the first one (three lines).
    void set_note(uint8_t v) { note_ = v; }
    void set_tone(uint8_t v) { tone_ = v & 7; }
    // The main processor's: bit 4 the shot, 3 the explosion, 2 the web's
    // explosion, 1 the web, 0 the last one, unnamed.
    void set_effects(uint8_t v) { effects_ = v & 0x1F; }
    uint8_t effects() const { return effects_; }

    // Which counter outputs the three lines switch. MAME's reading is the
    // default: the second and the fourth, the last line without effect. True:
    // the second, the third and the fourth, one line each.
    bool straight_lines = false;

    // The parts of the sound, in volts.
    enum Voice { Note, Shot, Blast, WebBlast, Web, Other, kVoices };
    using Voices = std::array<float, kVoices>;

    // One sample.
    Voices sample();

    // A state's size never changes. `load` takes any bytes, and tells whether
    // they were a state of this circuit.
    static constexpr size_t kStateSize = 120;
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* data);

private:
    struct Timer { // a 555 as an oscillator, its control voltage moving
        double cap = 0.0;
        bool high = true;
    };

    uint8_t note_ = 0xFF, tone_ = 0, effects_ = 0;
    double note_left_ = 0.0;
    int count_ = 0;       // from the loaded value to 255
    int phase_ = 0;       // the four outputs
    double noise_left_ = 0.0, held_left_ = 0.0;
    uint32_t shift_ = 0;
    bool held_ = false, held_clock_ = false; // the noise, sampled at 3.75 kHz
    double shot_noise_ = 0.0, shot_level_ = 0.0, web_noise_ = 0.0;
    double blast_level_ = 0.0, web_blast_level_ = 0.0;
    Timer shot_, web_blast_, sweep_, web_, other_;

    void step(std::array<double, kVoices>& sum);
    // Every field: f(a double), g(a small whole number, its bytes).
    template <class S, class F, class G> static void visit(S& s, F&& f, G&& g);
};

} // namespace ae
