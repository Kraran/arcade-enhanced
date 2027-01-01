// The messages of Frogger's middle bank ("START", "TIME 37", "TIME OVER",
// "GAME OVER") on a wooden sign, in the realistic scene (frogger_scene.h): it
// rises from the lavender when the board writes one, and goes back down when it
// rubs it out. The sign's words are its own, with the accents the board's
// letters lack. The board's tiles and memory stay as they are.
#pragma once

#include "frogger.h"
#include "frogger_garden.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class FroggerSign {
public:
    enum class Message : uint8_t { None, Start, Time, TimeOver, GameOver };
    static constexpr int kTop = 127, kHigh = 16;            // pixels, once it is up
    static constexpr int kGround = 142;                     // its foot is hidden below
    static constexpr float kRise = 16.0f, kSink = 12.0f;    // frames
    static constexpr int kFirstRow = 16, kRows = 2;         // of tiles

    // What the board has written there, in its own words; `number`: the two digits of the time.
    static Message written(const Frogger& s, int& number);
    // Whether a row of tiles of the bank has nothing but its plants and a message that the sign has.
    bool takes(int row) const { return row >= kFirstRow && row < kFirstRow + kRows && taken_[size_t(row - kFirstRow)]; }

    void reset() { *this = {}; }
    // After every emulated frame. `follows`: the frame after the last one seen, else the sign is where it should be at once.
    void update(const Frogger& s, bool follows);
    bool shown(double t) const { return up(t) > 0.0f; }
    // Over the bank at display time t, the picture k times larger, the plants of `garden` in front of its foot; `mark`, `text`: the top byte of its dots, of its letters.
    void paint(double t, int k, FroggerGarden& garden, std::vector<uint32_t>& out, uint32_t mark = 0, uint32_t text = 0);

    // The words, in a language, and how wide the sign is for them (game pixels).
    static std::u32string words(Message m, int number, int lang);
    static float width(const std::u32string& text);
    static std::vector<std::string> problems(); // letters missing, signs too wide (for the tests)

private:
    float up(double t) const; // 0 hidden, 1 in its place, a little more on its way
    void make(int k);

    std::array<bool, size_t(kRows)> taken_{};
    Message message_ = Message::None; // the last one shown
    int number_ = 0, lang_ = 0;
    bool there_ = false;    // it stays; else it goes down
    double since_ = -1e9;   // the frame it began to

    // Its picture, premultiplied, alpha on top.
    Message made_ = Message::None;
    int made_number_ = 0, made_lang_ = 0, k_ = 0, wide_ = 0, high_ = 0;
    std::vector<uint32_t> dots_;
    std::vector<uint8_t> letter_; // whether a dot is one of its letters
};

} // namespace ae
