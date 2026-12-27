// Kong's in-between pictures, for Donkey Kong's smooth motion. The game makes
// him of six or eight sprites and has a dozen poses, held from 8 to 32 frames.
// From one to the next, the whole of him is bent (pose_morph.h): he turns to
// his barrels and back, climbs hand over hand; beating his chest, his arms are
// jointed (dkong_beat.h). The barrel in his hands goes with them. Falling from the rivets,
// he tumbles over instead of being upside down at once.
#pragma once

#include "dkong.h"
#include "dkong_beat.h"
#include "pose_morph.h"

#include <array>
#include <cstdint>
#include <future>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ae {

class DonkeyKongKong {
public:
    static constexpr int kFirst = 2, kLast = 10; // his sprites in the game's list
    static constexpr int kBody = 4;              // the one that holds the others
    static constexpr uint32_t kClear = 0x01000000u;

    void restart() {
        kind_ = Kind::None;
        beat_.restart();
    }
    // After every emulated frame, with the frame's sprites and those of the one before.
    void update(const DonkeyKong& dk, const DonkeyKong::SpriteList& list, const DonkeyKong::SpriteList& before);

    // Whether slot i is a part of him, drawn with the first of them.
    bool part(int i) const { return kind_ != Kind::None && i >= kFirst && i <= kLast && parts_[size_t(i)]; }
    // Draws him, his body sprite at x, y (pixels), at display time t, into the picture k times larger.
    void draw(double x, double y, double t, int k, std::vector<uint32_t>& out) const;
    // The barrel he holds, on its way with his hands: its place changed, and
    // the sprite to draw (the old one on the first half). False: not held.
    bool carry(int i, double t, double& x, double& y, const uint8_t*& sprite) const;

    // Between two poses at time t (for the tests).
    bool between(double t) const { return kind_ != Kind::None && (way(t) < 1.0 || beating()); }
    bool beating() const { return kind_ == Kind::Front && beat_.active(); }
    const DonkeyKongBeat& beat() const { return beat_; }

private:
    enum class Kind { None, Front, Side, Climb, Fall };
    struct Barrel {
        int slot = -1;
        double x = 0.0, y = 0.0; // from its new place to the old one
        std::array<uint8_t, 4> old{};
    };
    struct Pose {
        std::string key; // its parts: code, colours, place in the picture
        PosePicture picture;
    };
    using Ways = std::map<std::pair<std::string, std::string>, PoseWays>;
    static Kind kind_of(const uint8_t* body);
    static void corner(Kind kind, int& x, int& y); // his picture's, from the body sprite's
    static PosePicture picture(const DonkeyKong& dk, const std::string& key);
    double way(double t) const;   // 0 the old pose, 1 the new one, steady
    double eased(double t) const; // the same, starting and ending slowly
    const PoseWays& ways(const Pose& a, const Pose& b);
    void prepare(const DonkeyKong& dk);

    Kind kind_ = Kind::None, kind_from_ = Kind::None;
    std::array<bool, size_t(kLast) + 1> parts_{};
    Pose from_, to_;
    const PoseWays* ways_ = nullptr; // null: a tumble, or nothing
    double start_ = -1000.0, length_ = 1.0;
    double slide_x_ = 0.0, slide_y_ = 0.0; // from the new place to the old one
    int at_x_ = 0, at_y_ = 0;              // his picture's corner, in the game
    Barrel barrel_;
    DonkeyKongBeat beat_;
    Ways known_;
    bool prepared_ = false;
    std::future<Ways> making_;
};

} // namespace ae
