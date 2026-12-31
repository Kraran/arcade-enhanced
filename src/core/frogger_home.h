// The frogs that got home in Frogger, sitting in their bays: the board draws
// them from the front, 16 pixels wide. In the realistic scene
// (frogger_scene.h) they sit there in the same pose, but lifelike: the
// species of the one that lives on the bezel (bezel_frog.h). They breathe and
// blink, which depends on the time alone; when the five are counted, at the
// end of a board, each one hops and croaks from its turn on.
#pragma once

#include "bezel_frog.h"
#include "frogger.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace ae {

class FroggerHome {
public:
    static constexpr int kRow = 4, kRows = 2, kColumns = 2; // of tiles
    static constexpr int column(int bay) { return 3 + 6 * bay; } // its first tile
    static constexpr int kSide = 18, kTop = 30; // pixels: a little larger than the board's
    static constexpr float left(int bay) { return 7.0f + 48.0f * float(bay); }

    // Which bays have the board's own drawing of a frog, a bit each.
    uint8_t filled(const Frogger& s) const;
    // Among them, those the board has counted: it draws them a little differently.
    uint8_t counted(const Frogger& s) const { return drawn(s, counted_drawing); }
    // The outline of what is in a bay, summed up (FNV-1a of its lines, a bit a dot).
    static uint32_t outline(const Frogger& s, int bay);
    uint32_t drawing = 0xA5C9E115, counted_drawing = 0x53B27F8D; // those of the board's frog; the tests have their own
    static bool covers(uint8_t bays, int row, int col) {
        if (row < kRow || row >= kRow + kRows || col < column(0)) return false;
        const int bay = (col - column(0)) / 6;
        return (col - column(0)) % 6 < kColumns && bay < Frogger::kBays && (bays >> bay & 1);
    }

    void prepare(FrogKind kind, int k); // a tenth of a second, the first time
    // Over the river and the hedge at display time t (in frames), the picture k times larger; `mark`: the top byte of their dots.
    void paint(uint8_t bays, double t, int k, std::vector<uint32_t>& out, uint8_t counted = 0,
               uint32_t mark = 0) const;

private:
    uint8_t drawn(const Frogger& s, uint32_t what) const;
    static constexpr int kBreaths = 3, kCroak = kBreaths + 2, kPictures = kCroak + 1; // then half and quite shut, and the throat full
    static int picture(int bay, double t);

    std::unique_ptr<FrogBody> body_;
    std::array<std::vector<uint32_t>, size_t(kPictures)> pictures_; // premultiplied
    FrogKind kind_ = FrogKind::Green;
    int k_ = 0;
};

} // namespace ae
