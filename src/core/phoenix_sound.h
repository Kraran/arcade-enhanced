// The sound of the Phoenix board, simulated part by part as MAME does
// (phoenix_a.cpp by Juergen Buchmueller and Derrick Renaud, tms36xx.cpp by
// Juergen Buchmueller, the discrete sound core disc_*.hxx by K.Wilkins and
// D.Renaud: BSD-3-Clause, see THIRD-PARTY.txt):
//  - two effect generators (555 oscillators, 4-bit preset counters), the
//    shots, shield, birds and explosions, at 120 kHz as MAME steps them;
//  - the noise generator (18-bit shift register clocked by a 555 whose rate
//    follows two capacitors), at 48 kHz;
//  - the MM6221AA melody chip (the theme, "Jeux interdits", and "Für Elise"),
//    at 372 Hz x 64.
// Each part's output is in MAME's units (-1 to 1), before the speaker's mix
// (0.6 effects, 0.4 noise, 0.5 melody).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class PhoenixSound {
public:
    static constexpr int kEffectRate = 120000;
    static constexpr int kNoiseRate = 48000;
    static constexpr int kMelodyRate = 372 * 64;
    static constexpr double kEffectMix = 0.6, kNoiseMix = 0.4, kMelodyMix = 0.5;

    void reset();

    // The two sound latches (0x6000 and 0x6800 on the board).
    // Latch A: bits 0-3 effect 2's count, 4-5 its capacitors, 6-7 the noise.
    // Latch B: bits 0-3 effect 1's count, 4 its rate, 5 its filter, 6-7 the tune.
    void effects_write(int latch, uint8_t v);
    void noise_write(uint8_t a) { latch_a_ = a; }
    void melody_write(uint8_t b);

    // One sample of each part, MAME's stream value.
    double effects_step();          // the two effects through the board's mixer
    // Effect 1's and effect 2's shares of effects_step()'s last sample (their sum).
    double effect_out(int k) const { return k == 0 ? out1_ : out2_; }
    double effect_voice(int k) const { return k == 0 ? snd1_ : snd2_; } // before the mixer (volts)
    double noise_step();
    double melody_step();

    int tune() const { return tune_num_; }

    // The whole state, for the save states (each value little endian).
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t*& p, const uint8_t* end);

private:
    // A 555 astable, as MAME's dsd_555_astbl.
    struct Astable {
        double v_cap = 0.0;
        int flip_flop = 1;
        double last_c = -1.0, exp_charge = 0.0, exp_discharge = 0.0, t_charge = 0.0, t_discharge = 0.0;
    };
    // out_energy: DISC_555_OUT_ENERGY (else COUNT_F_X); cv < 0: none.
    static double astable(Astable& s, double r1, double r2, double c, double cv, bool out_energy, double high,
                          double prev_out);
    // A 4-bit preset counter and a flip-flop (dss_note, clocked by count, energy out).
    struct Note {
        int count1 = 0, count2 = 0;
    };
    static double note(Note& s, double clock, int data);

    // Effects.
    uint8_t e1_data_ = 0, e2_data_ = 0, e2_freq_ = 0;
    bool e1_freq_ = false, e1_filt_ = false;
    double rc4_v_ = 0.0;      // NODE_20 (C7)
    Astable a21_, a33_, a34_, a39_;
    double n21_ = 0.0, n33_ = 0.0, n34_ = 0.0, n39_ = 0.0;
    Note note22_, note40_;
    double rc25_ = 0.0;       // C5
    double rc37_ = 0.0;       // C22
    double mix_cap_[2] = {0.0, 0.0}, mix_amp_[2] = {0.0, 0.0};
    double out1_ = 0.0, out2_ = 0.0; // each effect's share of the last output
    double snd1_ = 0.0, snd2_ = 0.0;

    // Noise.
    uint8_t latch_a_ = 0;
    int32_t c24_counter_ = 0, c24_level_ = 0;
    int32_t c25_counter_ = 0, c25_level_ = 0;
    int32_t noise_counter_ = 0, polyoffs_ = 0, polybit_ = 0, lowpass_counter_ = 0, lowpass_polybit_ = 0;
    int update_c24();
    int update_c25();

    // Melody (MM6221AA).
    int tune_num_ = 0, tune_ofs_ = 0, tune_max_ = 0;
    int tune_counter_ = 0, note_counter_ = 0, shift_ = 0, output_ = 0;
    std::array<int, 12> vol_{}, vol_counter_{}, counter_{}, frequency_{};

    // Calls f(value&) for every value of the state, in a fixed order.
    template <class S, class F> static void visit(S& s, F&& f);
};

} // namespace ae
