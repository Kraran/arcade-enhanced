#include "core/galaxian_poses.h"

#include "core/motion.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr uint32_t kNoPen = 0;
constexpr double kOtherColour = 10.0;

// An alien of the swarm: one column of tiles (the three lower kinds) or two
// (the flagships), two lines each, as wide as they are tall in tiles. The
// wings go up, level, down, level.
struct Wings {
    int up, level, down, columns;
};
constexpr Wings kWings[] = {{0x31, 0x41, 0x35, 1}, {0x3C, 0x44, 0x38, 2}};
const Wings* wings_of(int first) {
    for (const Wings& w : kWings)
        if (first == w.up || first == w.level || first == w.down) return &w;
    return nullptr;
}
// The alien's tile at column c, line r of its own.
int wing_tile(const Wings& w, int first, int c, int r) { return w.columns == 1 ? first + 2 * r : first + 2 * r + c; }

constexpr int kShipBoom = 0xC0, kShipBoomTiles = 4; // the four pictures, 16 tiles each
constexpr int kSpriteKey = 0x100;

// The ship's explosion: its tiles go by squares of 2 x 2.
int ship_boom_tile(int first, int c, int r) { return first + (r / 2) * 8 + (c / 2) * 4 + (r % 2) * 2 + c % 2; }

} // namespace

void GalaxianPoses::reset() {
    seen_ = false;
    wings_.fill({});
    booms_.fill({});
    ship_ = {};
}

PosePicture GalaxianPoses::tiles(const Galaxian& g, int first, int w, int h) {
    PosePicture p{w * 8, h * 8, std::vector<uint32_t>(size_t(w * h) * 64, kNoPen), {}};
    const Wings* wings = wings_of(first);
    for (int y = 0; y < p.h; ++y)
        for (int x = 0; x < p.w; ++x) {
            const int code = wings ? wing_tile(*wings, first, x / 8, y / 8) : ship_boom_tile(first, x / 8, y / 8);
            p.at(x, y) = g.tile_pens(code)[(y % 8) * 8 + x % 8];
        }
    return p;
}

GalaxianPoses::Made GalaxianPoses::make(std::vector<std::pair<Key, std::pair<PosePicture, PosePicture>>> bent,
                                       std::vector<std::pair<Key, std::pair<PosePicture, PosePicture>>> flown) {
    Made made;
    for (const auto& [key, pair] : bent) {
        PoseWays ways = match_poses(pair.first, pair.second, kNoPen, 1, kOtherColour);
        made.bends[{key.second, key.first}] = {ways.back, ways.there};
        made.bends[key] = std::move(ways);
    }
    // Every dot of the fuller picture has one in the other: the shortest ways
    // for as many as it has, the nearest for the rest (dots that part or meet).
    for (const auto& [key, pair] : flown) {
        struct Dot {
            int x, y;
            uint8_t pen;
        };
        auto dots = [](const PosePicture& p) {
            std::vector<Dot> d;
            for (int y = 0; y < p.h; ++y)
                for (int x = 0; x < p.w; ++x)
                    if (p.at(x, y) != kNoPen) d.push_back({x, y, uint8_t(p.at(x, y))});
            return d;
        };
        const std::vector<Dot> a = dots(pair.first), b = dots(pair.second);
        std::vector<Trip>& trips = made.trips[key];
        if (a.empty() || b.empty()) continue;
        const bool swapped = a.size() > b.size();
        const std::vector<Dot>&few = swapped ? b : a, &many = swapped ? a : b;
        auto cost_of = [](const Dot& p, const Dot& q) {
            return double((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y)) + (p.pen == q.pen ? 0.0 : kOtherColour);
        };
        std::vector<std::vector<double>> cost(few.size(), std::vector<double>(many.size()));
        for (size_t i = 0; i < few.size(); ++i)
            for (size_t j = 0; j < many.size(); ++j) cost[i][j] = cost_of(few[i], many[j]);
        std::vector<size_t> mate(many.size(), few.size());
        const std::vector<int> way = min_cost_assignment(cost);
        for (size_t i = 0; i < few.size(); ++i) mate[size_t(way[i])] = i;
        for (size_t j = 0; j < many.size(); ++j) {
            if (mate[j] == few.size()) {
                mate[j] = 0;
                for (size_t i = 1; i < few.size(); ++i)
                    if (cost[i][j] < cost[mate[j]][j]) mate[j] = i;
            }
            const Dot& p = swapped ? many[j] : few[mate[j]];
            const Dot& q = swapped ? few[mate[j]] : many[j];
            trips.push_back({int8_t(p.x), int8_t(p.y), int8_t(q.x), int8_t(q.y), p.pen, q.pen});
        }
    }
    return made;
}

// The ways worked out once, on another thread, while the game shows its title.
void GalaxianPoses::prepare(const Galaxian& g) {
    if (prepared_ || g.booting()) return;
    prepared_ = true;
    std::vector<std::pair<Key, std::pair<PosePicture, PosePicture>>> bent, flown;
    for (const Wings& w : kWings)
        for (const auto& [a, b] : {Key{w.up, w.level}, Key{w.level, w.down}})
            bent.push_back({{a, b}, {tiles(g, a, w.columns, 2), tiles(g, b, w.columns, 2)}});
    for (int first = kShipBoom; first < kShipBoom + 0x30; first += 0x10)
        flown.push_back({{first, first + 0x10}, {tiles(g, first, kShipBoomTiles, kShipBoomTiles),
                                                 tiles(g, first + 0x10, kShipBoomTiles, kShipBoomTiles)}});
    auto sprite = [&](int code) {
        const uint8_t* pens = g.sprite_pens(code);
        return PosePicture{16, 16, std::vector<uint32_t>(pens, pens + 256), {}};
    };
    for (int code = kBoom; code < kLastBoom; ++code)
        flown.push_back({{kSpriteKey + code, kSpriteKey + code + 1}, {sprite(code), sprite(code + 1)}});
    making_ = std::async(std::launch::async, make, std::move(bent), std::move(flown));
}

const GalaxianPoses::Made* GalaxianPoses::made() {
    if (!made_ && making_.valid()) made_ = std::make_unique<const Made>(making_.get());
    return made_.get();
}

void GalaxianPoses::update(const Galaxian& g, const std::array<uint8_t, 0x100>& before, const std::array<uint8_t, 0x100>& now,
                          bool next) {
    prepare(g);
    if (!next) reset();
    std::array<uint8_t, 0x400> cells;
    for (size_t i = 0; i < cells.size(); ++i) cells[i] = g.cell_code(int(i));
    const double start = double(g.frame_count()) - 1.0;
    hidden_.assign(cells.size(), 0);
    // An alien's or an explosion's tiles, whole, with its first one at `at`.
    auto whole = [&](const std::array<uint8_t, 0x400>& in, size_t at, int w, int h, auto tile) {
        const int col = int(at % 32);
        if (col + w > 32) return false;
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c)
                if (in[(at + size_t(r * 32 + c)) % 0x400] != tile(c, r)) return false;
        return true;
    };
    auto hide = [&](size_t at, int w, int h) {
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) hidden_[(at + size_t(r * 32 + c)) % 0x400] = 1;
    };
    for (int row = 0; row < 32; ++row)
        for (int col = Galaxian::kSwarmFirstColumn; col <= Galaxian::kSwarmLastColumn; ++col) {
            const size_t at = size_t(row * 32 + col);
            Change& change = wings_[at];
            const Wings* w = wings_of(cells[at]);
            const int first = cells[at];
            if (!w || !whole(cells, at, w->columns, 2, [&](int c, int r) { return wing_tile(*w, first, c, r); })) {
                change = {};
                continue;
            }
            const int old = cells_[at];
            if (seen_ && old != first) {
                const bool beat = wings_of(old) == w && (old == w->level || first == w->level) &&
                                  whole(cells_, at, w->columns, 2, [&](int c, int r) { return wing_tile(*w, old, c, r); });
                change = beat ? Change{old, first, start} : Change{};
                beats_seen_ += beat;
            }
            if (change.to && start - change.start < kWingFrames) hide(at, w->columns, 2);
            else change = {};
        }
    // The ship blowing up: one at a time, its columns fixed.
    const int old_boom = ship_.to;
    int boom = 0, boom_row = 0;
    for (int row = 0; row < 32 && !boom; ++row) {
        const size_t at = size_t(row * 32 + Galaxian::kShipColumn);
        const int first = cells[at];
        if (first < kShipBoom || (first & 0x0F) != 0) continue;
        if (!whole(cells, at, kShipBoomTiles, kShipBoomTiles, [&](int c, int r) { return ship_boom_tile(first, c, r); })) continue;
        boom = first;
        boom_row = row;
    }
    if (!boom) ship_ = {};
    else if (!old_boom || boom_row != ship_row_) ship_ = {0, boom, start};
    else if (boom != old_boom) {
        ship_ = {boom == old_boom + 0x10 ? old_boom : 0, boom, start};
        ship_booms_seen_ += ship_.from != 0;
    }
    ship_row_ = boom_row;
    if (ship_.from && start - ship_.start < kShipBoomFrames)
        hide(size_t(boom_row * 32 + Galaxian::kShipColumn), kShipBoomTiles, kShipBoomTiles);
    // The aliens blowing up.
    for (size_t i = 0; i < booms_.size(); ++i) {
        const size_t s = 0x40 + i * 4;
        const int code = now[s + 1] & 0x3F, was = before[s + 1] & 0x3F;
        if (code == was && seen_) continue;
        const bool step = seen_ && was >= kBoom && code == was + 1 && code <= kLastBoom && now[s] == before[s] &&
                          now[s + 3] == before[s + 3] && (now[s + 1] >> 6) == (before[s + 1] >> 6);
        booms_[i] = step ? Change{was, code, start} : Change{};
        booms_seen_ += step;
    }
    cells_ = cells;
    seen_ = true;
}

// The dots at the part u of their way, each as large as a game pixel.
void GalaxianPoses::fly(const std::vector<Trip>& trips, int w, int h, double u, int k, const std::array<uint32_t, 4>& colours,
                       std::vector<uint32_t>& out) const {
    out.assign(size_t(w * k) * size_t(h * k), Galaxian::kClear);
    for (const Trip& d : trips) {
        const int x = int(std::lround((d.fx + (d.tx - d.fx) * u) * k)), y = int(std::lround((d.fy + (d.ty - d.fy) * u) * k));
        const uint32_t rgb = colours[u < 0.5 ? d.pen_from : d.pen_to];
        for (int j = y; j < y + k; ++j) std::fill_n(out.begin() + j * w * k + x, k, rgb);
    }
}

void GalaxianPoses::place(const Galaxian& g, double t, int k, Galaxian::Placement& p) {
    if (!seen_) return;
    const Made* made = this->made();
    if (!made) return;
    pictures_.clear();
    ship_between_ = false;
    p.hidden_cells = &hidden_;
    for (int row = 0; row < 32; ++row)
        for (int col = Galaxian::kSwarmFirstColumn; col <= Galaxian::kSwarmLastColumn; ++col) {
            const Change& change = wings_[size_t(row * 32 + col)];
            if (!change.to || !hidden_[size_t(row * 32 + col)]) continue;
            const int w = wings_of(change.to)->columns;
            const double u = std::clamp((t - change.start) / kWingFrames, 0.0, 1.0);
            // (The same for all the aliens of a kind that beat together.)
            const int colour = g.column_colour(col), colour2 = w > 1 ? g.column_colour(col + 1) : colour;
            std::vector<uint32_t>& picture = pictures_[{change.from, change.to, colour * 8 + colour2, int(std::lround(u * 4096))}];
            if (picture.empty()) {
                auto coloured = [&](int first) {
                    PosePicture q = tiles(g, first, w, 2);
                    for (int y = 0; y < q.h; ++y)
                        for (int x = 0; x < q.w; ++x) {
                            const uint32_t pen = q.at(x, y);
                            q.at(x, y) = pen ? g.colour(x < 8 ? colour : colour2, int(pen)) : Galaxian::kClear;
                        }
                    return q;
                };
                blend_poses(coloured(change.from), coloured(change.to), made->bends.at({change.from, change.to}), u,
                            Galaxian::kClear, k, picture);
            }
            p.tile_pictures.push_back({col, row, w, 2, &picture});
        }
    auto colours = [&](int set) { return std::array<uint32_t, 4>{Galaxian::kClear, g.colour(set, 1), g.colour(set, 2), g.colour(set, 3)}; };
    if (ship_.from && hidden_[size_t(ship_row_ * 32 + Galaxian::kShipColumn)]) {
        const double u = std::clamp((t - ship_.start) / kShipBoomFrames, 0.0, 1.0);
        fly(made->trips.at({ship_.from, ship_.to}), kShipBoomTiles * 8, kShipBoomTiles * 8, u, k,
            colours(g.column_colour(Galaxian::kShipColumn)), ship_picture_);
        p.tile_pictures.push_back({Galaxian::kShipColumn, ship_row_, kShipBoomTiles, kShipBoomTiles, &ship_picture_});
        ship_between_ = true;
    }
    for (size_t i = 0; i < booms_.size(); ++i) {
        const Change& change = booms_[i];
        const double u = (t - change.start) / kBoomFrames;
        if (!change.to || u >= 1.0) continue;
        const uint8_t* s = &g.object_ram()[0x40 + i * 4];
        std::vector<uint32_t>& picture = boom_pictures_[i];
        fly(made->trips.at({kSpriteKey + change.from, kSpriteKey + change.to}), 16, 16, std::max(u, 0.0), k, colours(s[2] & 7), picture);
        const size_t size = size_t(16 * k);
        if (s[1] & 0x40)
            for (size_t y = 0; y < size; ++y) std::reverse(picture.begin() + std::ptrdiff_t(y * size), picture.begin() + std::ptrdiff_t((y + 1) * size));
        if (s[1] & 0x80)
            for (size_t y = 0; y < size / 2; ++y)
                std::swap_ranges(picture.begin() + std::ptrdiff_t(y * size), picture.begin() + std::ptrdiff_t((y + 1) * size),
                                 picture.begin() + std::ptrdiff_t((size - 1 - y) * size));
        p.sprite_picture[i] = &picture;
    }
}

const Galaxian::Placement::TilePicture* GalaxianPoses::ship_boom(const Galaxian& g, int k) {
    if (!seen_ || !ship_.to) return nullptr;
    if (!ship_between_) {
        const PosePicture p = tiles(g, ship_.to, kShipBoomTiles, kShipBoomTiles);
        const int colour = g.column_colour(Galaxian::kShipColumn), w = p.w * k;
        ship_picture_.assign(size_t(w) * size_t(p.h * k), Galaxian::kClear);
        for (int y = 0; y < p.h * k; ++y)
            for (int x = 0; x < w; ++x)
                if (const uint32_t pen = p.at(x / k, y / k)) ship_picture_[size_t(y) * size_t(w) + size_t(x)] = g.colour(colour, int(pen));
    }
    ship_shown_ = {Galaxian::kShipColumn, ship_row_, kShipBoomTiles, kShipBoomTiles, &ship_picture_};
    return &ship_shown_;
}

} // namespace ae
