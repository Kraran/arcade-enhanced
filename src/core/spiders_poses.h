// The in-between pictures of Spiders, for the smooth motion. The game changes
// its drawings at once: a spider's legs, an egg that opens, the falling webs,
// the cocoons, which beat between three pictures. Each bends or grows into the
// next. The ship's long explosion has nine pictures, held longer and longer:
// its pieces fly from one to the next.
#pragma once

#include "pose_morph.h"
#include "spiders.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

namespace ae {

struct SpidersPicture { // colours 0-7, upright, cut to what is lit
    int left = 0, top = 0, w = 0, h = 0;
    std::vector<uint8_t> v;
    bool operator==(const SpidersPicture&) const = default;
    bool looks_like(const SpidersPicture& o) const { return w == o.w && h == o.h && v == o.v; }
};

class SpidersPoses {
public:
    static constexpr int kFine = 4; // sub-steps per pixel
    struct Cel {                    // on the finer grid
        int x = 0, y = 0;           // of its left top corner, from the new drawing's
        int w = 0, h = 0;
        std::vector<uint8_t> v;
    };
    // From a to b, u from 0 to 1; dx, dy: how far a's corner is from b's.
    const Cel& between(const SpidersPicture& a, int dx, int dy, const SpidersPicture& b, double u);

    // A cocoon: a seed, then its three pictures. x and y are from its middle.
    enum Cocoon { None, Seed, Round, Star, Eye, kCocoons };
    static constexpr int kCocoonWide = 13, kCocoonHigh = 9; // pixels, room to spare
    static uint8_t cocoon(Cocoon c, int x, int y);          // from its middle, 0 outside
    const Cel& cocoon(Cocoon from, Cocoon to, double u);

private:
    static constexpr int kSteps = 16; // between two drawings
    using Key = std::tuple<int, int, int, int, std::vector<uint8_t>, std::vector<uint8_t>>;
    struct Pair {
        PosePicture a, b;
        PoseWays ways;
        int x = 0, y = 0;
        std::array<Cel, size_t(kSteps + 1)> cels;
    };
    std::map<Key, Pair> pairs_;
    std::map<std::tuple<int, int, int>, Cel> cocoons_;
};

// The ship's explosion: the game shows it over a picture that has stopped.
class SpidersWreck {
public:
    void reset() { *this = {}; }
    // After every emulated frame.
    void update(const Spiders& s);
    bool burning() const { return stage_ > 0; }
    int stage() const { return stage_; } // the pictures shown so far
    // The picture that has stopped, without the ship.
    const std::vector<uint8_t>& behind() const { return behind_; }
    // f(x, y, colour) for each fine pixel, k to a pixel, at display time t; some fall outside.
    template <class F> void draw(double t, int k, F&& f) const;

private:
    struct Dot {
        int x, y;
        uint8_t colour;
    };
    struct Piece {
        std::vector<Dot> dots;
        double x = 0.0, y = 0.0;           // its middle
        double from_x = 0.0, from_y = 0.0; // where it comes from
        double size = 1.0;                 // and how large it was there
    };
    static double way(double u) { return 0.6 * u + 0.4 * u * (2.0 - u); } // slowing down a little
    double progress(double t) const;
    static std::vector<Piece> pieces(const std::vector<uint8_t>& lit);
    void next_stage(std::vector<Piece> now, double t);

    bool armed_ = false; // the ship is lost, nothing shown yet
    bool over_ = false;  // its last picture shown
    int stage_ = 0, waited_ = 0;
    uint64_t since_ = 0;
    double middle_x_ = 0.0, middle_y_ = 0.0;
    std::vector<uint8_t> stopped_, last_, lit_, behind_;
    std::vector<Piece> pieces_;
};

template <class F> void SpidersWreck::draw(double t, int k, F&& f) const {
    const double u = way(progress(t));
    for (const Piece& p : pieces_) {
        const double size = p.size + (1.0 - p.size) * u;
        const double x = p.from_x + (p.x - p.from_x) * u, y = p.from_y + (p.y - p.from_y) * u;
        for (const Dot& d : p.dots) {
            // The fine pixels whose middles the dot covers.
            const int x0 = int(std::ceil((x + (d.x - p.x) * size) * k - 0.5)), x1 = int(std::ceil((x + (d.x + 1 - p.x) * size) * k - 0.5));
            const int y0 = int(std::ceil((y + (d.y - p.y) * size) * k - 0.5)), y1 = int(std::ceil((y + (d.y + 1 - p.y) * size) * k - 0.5));
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i) f(i, j, d.colour);
        }
    }
}

} // namespace ae
