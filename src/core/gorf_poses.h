// The in-between pictures of Gorf's enemies, for the smooth motion. The game
// has two to five drawings of each: an invader's legs, a diver in five
// directions, a Space Warp ship in four or five sizes, a bomb's coils. Each
// bends into the next (pose_morph.h), or turns to it, going through those
// between the two when the game skips some. The flagship has one, which the
// game turns round as in a mirror: here it turns about, as a solid thing, its
// nose towards the player.
#pragma once

#include "gorf.h"
#include "pose_morph.h"

#include <compare>
#include <cstdint>
#include <future>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace ae {

class GorfPoses {
public:
    struct Cel { // values 0-3, on the finer grid
        int w = 0, h = 0;
        double x = 0.0, y = 0.0; // the middle of what it shows, in fine pixels from its corner
        std::vector<uint8_t> v;
    };
    struct Node { // a drawing of the ROM, by its address; 0: none
        uint16_t source = 0;
        bool mirror = false; // never for a symmetrical one
        auto operator<=>(const Node&) const = default;
    };
    // What a thing is doing: from drawing to drawing, and when it gets to each.
    struct Track {
        std::vector<Node> way;
        std::vector<double> at;
        double changed = 0.0; // the game's last change
    };

    // Once the game runs: the drawings, then the ways between them on
    // another thread (the enemies come long after).
    void prepare(const Gorf& g);

    // The game shows `source` now, as the w x h values v: which drawing it is.
    Node find(uint16_t source, int w, int h, const std::vector<uint8_t>& v) const;
    // From where the track is at `now` to the game's new drawing.
    void follow(Track& track, Node to, double now);
    // The picture between two drawings at time t, k times larger. Null: the
    // game's own drawing will do.
    const Cel* draw(const Track& track, double t, int k) const;
    const Cel* draw(Node from, Node to, double u, int k) const;

    // An alien of a formation: its drawing with its left top corner at x, y of
    // the picture given by at(x, y); and the other drawing of its walk.
    template <class F> Node walker(F&& at, int& x, int& y, int x0, int y0, int x1, int y1) const;
    static uint16_t other_step(uint16_t source);
    const PosePicture* picture(uint16_t source) const;

    // The flagship: does it face right, and how it looks turned by an angle,
    // 0 as drawn facing right to pi facing left.
    static constexpr int kFlagshipWide = 64, kFlagshipHigh = 21;
    static constexpr double kTurnFrames = 36.0;
    static bool faces_right(int w, int h, const std::vector<uint8_t>& v);
    static void turn(int w, int h, const std::vector<uint8_t>& v, double angle, int k, Cel& out);

private:
    static constexpr int kSteps = 32; // pictures from one drawing to the next
    bool make(Node from, Node to, double u, int k, Cel& out) const;
    using Pair = std::pair<Node, Node>;
    using Ways = std::map<Pair, PoseWays>;
    std::vector<Node> route(Node from, Node to) const; // without `from`; empty: no way
    PosePicture framed(Node n, int w, int h, double& x, double& y) const;
    const Ways& ways() const;

    std::map<uint16_t, PosePicture> pictures_; // values, 0 clear
    std::map<uint16_t, bool> symmetrical_;
    std::map<Node, std::vector<Node>> next_;
    mutable Ways ways_;
    mutable std::future<Ways> making_;
    mutable std::map<std::tuple<Node, Node, int, int>, Cel> cels_; // those made: from, to, step, size
    bool prepared_ = false;
};

template <class F> GorfPoses::Node GorfPoses::walker(F&& at, int& x, int& y, int x0, int y0, int x1, int y1) const {
    static constexpr uint16_t kWalkers[] = {0x8007, 0x8019, 0x802B, 0x8043, 0x805B, 0x8075, 0x9201, 0x9219, 0x9231, 0x9249, 0x9261, 0x9279, 0x9291};
    for (const uint16_t source : kWalkers) {
        const PosePicture* p = picture(source);
        if (!p) continue;
        for (y = y0; y + p->h <= y1 + 1; ++y)
            for (x = x0; x + p->w <= x1 + 1; ++x) {
                bool same = true;
                for (int j = 0; same && j < p->h; ++j)
                    for (int i = 0; same && i < p->w; ++i) same = !p->at(i, j) || at(x + i, y + j) == p->at(i, j);
                if (same) return {source, false};
            }
    }
    return {};
}

} // namespace ae
