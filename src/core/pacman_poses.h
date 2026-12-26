// Pac-Man's in-between pictures, on a grid k times finer than the game's:
// Pac-Man's mouth opening and closing and turning with him, the ghosts'
// skirts waving, their eyes going from a way to another, the energizers
// fading in and out, and Pac-Man's death. The game shows two or three
// pictures of each, held for 2 to 15 frames; what is drawn here goes from one
// to the next over the time a picture is held, and is the game's own picture
// at each end. Shown one frame late, as the smooth motion.
//
// The shapes (a disc with a mouth, a ghost with its eyes) are checked against
// the pictures of the ROM set: where they differ (another set, a changed
// one), the game's pictures are shown as they are.
#pragma once

#include "pacman.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class PacManPoses {
public:
    static constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte
    using Picture = std::vector<uint32_t>;          // 16 k x 16 k, upright

    void reset();
    // After every emulated frame, the first one after a reset too: the sprites
    // of the frame, the character each slot shows (1-4 the ghosts, 5 Pac-Man),
    // and whether each slot goes on from the frame before (not a jump).
    void update(const PacMan& p, const PacMan::Sprites& s, const std::array<int, 8>& who, const std::array<bool, 8>& goes_on);

    // The in-between picture of a slot at display time t, null: the game's own.
    const Picture* picture(const PacMan& p, int slot, double t, int k);
    // The energizers, on the upright picture k times larger, before the sprites.
    void draw_energizers(const PacMan& p, double t, int k, std::vector<uint32_t>& out) const;

    // What was seen since reset(), for the tests.
    int bites_seen() const { return bites_; }
    int turns_seen() const { return turns_; }
    int skirts_seen() const { return skirts_; }
    int looks_seen() const { return looks_; }
    int fades_seen() const { return fades_; }
    int deaths_seen() const { return deaths_; }
    // Whether the ROM set's pictures are the shapes known here.
    bool pacman_known() const { return pac_known_; }
    bool ghosts_known() const { return ghosts_known_; }

private:
    // How far the mouth is open, for each of the disc's 13 slices from its back
    // to its front along the way it faces: half the gap, in pixels.
    static constexpr int kSlices = 13;
    using Mouth = std::array<double, kSlices>;
    struct Look { // one of Pac-Man's pictures
        double axis = 0, cx = 0, cy = 0;
        int mouth = -1; // in mouths_, -1: closed
    };
    static bool look_of(int code, int flips, Look& l);
    void learn(const PacMan& p);
    Mouth mouth_at(double t, bool turning = true) const;
    double axis_at(double t) const;
    void centre_at(double t, double& x, double& y) const;
    void draw_pacman(double t, int k, Picture& out) const;
    void draw_ghost(int g, double t, int k, Picture& out) const;
    void draw_death(double t, int k, Picture& out);

    bool learnt_ = false, pac_known_ = false, ghosts_known_ = false;
    std::array<uint8_t, 256> disc_{};             // the closed picture, 1 lit
    std::vector<Mouth> mouths_;                   // of each picture with a mouth
    std::array<uint8_t, 256> body_{};             // a ghost without its eyes, 1 lit
    std::array<std::array<uint8_t, 16>, 2> hem_{}; // its skirt: lit lines under line 13, by column

    struct Pac {
        bool valid = false;
        int code = -1, flips = 0;
        uint64_t changed = 0;
        uint32_t colour = 0;
        Mouth from{}, to{};
        double m0 = 0, mdur = 1; // the mouth and the centre
        double cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
        double a0 = 0, a1 = 0, t0 = 0, tdur = 1; // the way it faces
        bool about = false; // a half turn: the mouth shuts, then opens the other way
    } pac_;
    struct Ghost {
        bool valid = false;
        int code = -1, colour = 0;
        uint64_t changed = 0;
        std::array<double, 16> from{}, to{};
        double s0 = 0, sdur = 8;
        std::array<double, 4> eyes0{}, eyes1{}; // place of the left white, then of its pupil
        double e0 = 0;
        std::array<uint32_t, 256> pic{};
    };
    std::array<Ghost, 4> ghosts_{};
    static std::array<double, 4> eyes_of(int way);
    std::array<double, 16> hem_at(const Ghost& g, double t) const;
    std::array<double, 4> eyes_at(const Ghost& g, double t) const;

    struct Death {
        bool active = false;
        bool out = false; // the last dots, going out
        int from_code = 0, to_code = 0;
        uint32_t colour = 0;
        double t0 = 0, dur = 1;
        std::array<uint8_t, 256> from{}, to{};
        struct Dot {
            double fx, fy, tx, ty;
        };
        std::vector<Dot> dots;             // the burst: each dot's trip
        std::vector<float> dfrom, dto;     // the others: how deep inside each point is
        int k = 0;
    } death_;
    uint64_t death_step_ = 0; // when the last picture of the death came

    struct Energizer {
        int cell = 0;
        uint32_t colour = 0;
        double from = 0, to = 0, t0 = 0;
        bool seen = false;
    };
    std::vector<Energizer> energizers_;

    std::array<Picture, 8> out_;
    int bites_ = 0, turns_ = 0, skirts_ = 0, looks_ = 0, fades_ = 0, deaths_ = 0;
};

} // namespace ae
