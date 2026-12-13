// Galaga's light effects (setting "light effects"), drawn over the game's
// own picture, which they never change:
// - the playfield's texts (stage numbers, READY, GAME OVER, results...)
//   fade in and out instead of popping, and the boss's tractor beam, made
//   of tiles 0x4E-0x7F that the game adds and removes a row at a time,
//   grows and shrinks smoothly and glows;
// - the shots (sprite pictures 0x30-0x33) leave a short glowing trail;
// - the scores of the enemies shot (pictures 0x34-0x3A) rise slowly, and
//   once the game takes them away, rise on and fade;
// - when a rescued fighter docks beside the player's (two fighters on the
//   bottom line), a ring of light bursts and the pair glows, pulsing.
// Everything is shown one frame late, as the smooth motion.
#include "core/galaga_motion.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTextFade = 8.0;  // frames a text takes to appear or go
constexpr double kBeamFade = 12.0; // a beam row: the game adds one every 10 to 12 frames
constexpr double kTrailLength = 16.0; // native pixels at most
constexpr double kScoreRise = 5.0;    // pixels while the game shows it
constexpr double kScoreGhostFrames = 24.0;
constexpr double kDockFrames = 90.0;
constexpr int kFighterLine = 257; // the fighters' native x (bottom line)

bool beam_tile(int code) { return code >= 0x4E && code < 0x80; } // 0x80 on: translated letters
bool shot_code(int code) { return code >= 0x30 && code <= 0x33; }
bool score_code(int code) { return code >= 0x34 && code <= 0x3A; }

uint32_t scale_rgb(uint32_t c, double a) {
    auto ch = [&](int s) { return uint32_t(std::lround(std::clamp(double((c >> s) & 255) * a, 0.0, 255.0))) << s; };
    return ch(16) | ch(8) | ch(0);
}

} // namespace

void GalagaMotion::reset_fx() {
    tiles_ = {};
    tile_ghosts_.clear();
    tiles_known_ = false;
    for (auto& tr : shot_trail_) tr.clear();
    score_since_ = {};
    score_ghosts_.clear();
    docked_ = false;
    dock_frame_ = 0;
}

void GalagaMotion::update_fx(const Galaga& g, uint64_t f) {
    // Playfield tiles: note when each appears, keep those that go.
    for (int offs = kTileFirst; offs < kTileEnd; ++offs) {
        const uint8_t code = g.shown_code(offs), colour = g.shown_colour(offs) & 0x3F; // the texts translated
        TileState& ts = tiles_[size_t(offs)];
        if (code == ts.code && colour == ts.colour) continue;
        const bool was_blank = ts.code == kBlankTile, blank = code == kBlankTile;
        if (tiles_known_ && !was_blank && blank) tile_ghosts_.push_back({offs, ts.code, ts.colour, f});
        if (!blank)
            tile_ghosts_.erase(std::remove_if(tile_ghosts_.begin(), tile_ghosts_.end(),
                                              [&](const TileGhost& gh) { return gh.offs == offs; }),
                               tile_ghosts_.end());
        ts.since = tiles_known_ && was_blank && !blank ? f : 0;
        ts.code = code;
        ts.colour = colour;
    }
    tiles_known_ = true;
    tile_ghosts_.erase(std::remove_if(tile_ghosts_.begin(), tile_ghosts_.end(),
                                      [&](const TileGhost& gh) { return double(f - gh.gone) > kBeamFade + 1.0; }),
                       tile_ghosts_.end());

    const Galaga::Placement& pl = cur_.places;
    int docked = 0;
    for (size_t i = 0; i < 64; ++i) {
        const int code = cur_.code[i];
        const bool single = !(cur_.flips[i] & 0x0C);
        // Shots: their last centres.
        auto& trail = shot_trail_[i];
        if (shot_code(code) && single) {
            const double cx = pl.x[i] + 8.0, cy = pl.y[i] + 8.0;
            if (!trail.empty() && (std::fabs(trail.back().x - cx) > 24.0 || std::fabs(trail.back().y - cy) > 24.0 ||
                                   trail.back().frame + 1 != f))
                trail.clear();
            trail.push_back({f, cx, cy});
            // The trail's colour: the shot's brightest pen.
            const int key = code * 64 + cur_.colour[i];
            if (!shot_colour_.count(key)) {
                uint32_t best = 0xFFFFFF;
                int best_sum = -1;
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x) {
                        uint32_t rgb = 0;
                        const int pen = g.drawn_pen(code, cur_.flips[i], x, y);
                        if (!pen || !g.pen_rgb(cur_.colour[i], pen, rgb)) continue;
                        const int sum = int((rgb >> 16) & 255) + int((rgb >> 8) & 255) + int(rgb & 255);
                        if (sum > best_sum) {
                            best_sum = sum;
                            best = rgb;
                        }
                    }
                shot_colour_[key] = best;
            }
            if (trail.size() > 6) trail.erase(trail.begin());
        } else {
            trail.clear();
        }
        // Scores: when each appeared; when one goes, it rises on and fades.
        const bool score = score_code(code) && pl.y[i] > -16.0;
        const bool was_score = frames_ >= 2 && score_code(prev_.code[i]) && prev_.places.y[i] > -16.0;
        const bool same = score && was_score && code == prev_.code[i] && std::fabs(pl.x[i] - prev_.places.x[i]) < 2.0 &&
                          std::fabs(pl.y[i] - prev_.places.y[i]) < 2.0;
        if (was_score && !same && score_since_[i]) {
            const double age = double(f - 1) - (double(score_since_[i]) - 1.0);
            ScoreGhost gh{prev_.places.x[i] - kScoreRise * std::clamp(age / 45.0, 0.0, 1.0), prev_.places.y[i], f, {}};
            const int n = (prev_.flips[i] & 0x0C) ? 32 : 16;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    uint32_t rgb = 0;
                    const int pen = g.drawn_pen(prev_.code[i], prev_.flips[i], x, y);
                    if (pen && g.pen_rgb(prev_.colour[i], pen, rgb)) gh.dots.push_back({double(x), double(y), rgb});
                }
            if (!gh.dots.empty()) score_ghosts_.push_back(std::move(gh));
        }
        if (score && !same) score_since_[i] = f;
        if (!score) score_since_[i] = 0;
        // The player's fighters on the bottom line.
        if (code < 8 && cur_.colour[i] == 9 && single && int(pl.x[i]) == kFighterLine && pl.y[i] > -8.0 && pl.y[i] < 216.0)
            ++docked;
    }
    score_ghosts_.erase(std::remove_if(score_ghosts_.begin(), score_ghosts_.end(),
                                       [&](const ScoreGhost& gh) { return double(f - gh.gone) > kScoreGhostFrames + 1.0; }),
                        score_ghosts_.end());
    // A second fighter joins the first: docked.
    const bool dual = docked >= 2;
    if (dual && !docked_ && frames_ >= 2) {
        dock_frame_ = f;
        ++dockings_seen_;
    }
    docked_ = dual;
}

void GalagaMotion::place_fx(double t, Galaga::Placement& p) const {
    // Texts and the beam: tiles fading in, tiles gone fading out.
    for (int offs = kTileFirst; offs < kTileEnd; ++offs) {
        const TileState& ts = tiles_[size_t(offs)];
        if (!ts.since || ts.code == kBlankTile) continue;
        const double q = (t - (double(ts.since) - 1.0)) / (beam_tile(ts.code) ? kBeamFade : kTextFade);
        if (q >= 1.0) continue;
        p.tile_fades.push_back({offs, ts.code, ts.colour, float(std::clamp(q, 0.0, 1.0))});
    }
    for (const TileGhost& gh : tile_ghosts_) {
        const double q = (t - (double(gh.gone) - 1.0)) / (beam_tile(gh.code) ? kBeamFade : kTextFade);
        if (q >= 1.0) continue;
        p.tile_fades.push_back({gh.offs, gh.code, gh.colour, float(1.0 - std::clamp(q, 0.0, 1.0))});
    }
    p.beam_glow = 1.4f;

    // Scores rising while shown (up the screen: native x down).
    for (size_t i = 0; i < 64; ++i)
        if (score_since_[i]) {
            const double age = t - (double(score_since_[i]) - 1.0);
            p.x[i] -= kScoreRise * std::clamp(age / 45.0, 0.0, 1.0);
        }
    for (const ScoreGhost& gh : score_ghosts_) {
        const double q = (t - (double(gh.gone) - 1.0)) / kScoreGhostFrames;
        if (q < 0.0 || q >= 1.0) continue;
        const double rise = 7.0 * (1.0 - (1.0 - q) * (1.0 - q)), a = (1.0 - q) * (1.0 - q);
        for (const auto& d : gh.dots) p.sparks.push_back({gh.x - rise + d.x, gh.y + d.y, scale_rgb(d.rgb, a)});
    }

    // Shot trails: back from where the shot is drawn, along its last places.
    for (size_t i = 0; i < 64; ++i) {
        const auto& trail = shot_trail_[i];
        if (trail.size() < 2 || trail.back().frame != frame_) continue;
        std::vector<std::pair<double, double>> pts{{p.x[i] + 8.0, p.y[i] + 8.0}};
        for (auto it = trail.rbegin(); it != trail.rend(); ++it)
            if (double(it->frame) < t) pts.push_back({it->x, it->y});
        if (pts.size() < 2) continue;
        uint32_t rgb = 0xFFFFFF;
        const int key = cur_.code[i] * 64 + cur_.colour[i];
        if (auto c = shot_colour_.find(key); c != shot_colour_.end()) rgb = c->second;
        double done = 0.0;
        for (size_t k = 1; k < pts.size() && done < kTrailLength; ++k) {
            const double dx = pts[k].first - pts[k - 1].first, dy = pts[k].second - pts[k - 1].second;
            const double len = std::sqrt(dx * dx + dy * dy);
            if (len < 1e-6) continue;
            for (double s = 0.0; s < len && done + s < kTrailLength; s += 0.75) {
                const double u = (done + s) / kTrailLength;
                const double x = pts[k - 1].first + dx * s / len, y = pts[k - 1].second + dy * s / len;
                p.sparks.push_back({x, y, rgb, float(1.1 - 0.5 * u), float(0.45 * std::pow(1.0 - u, 1.5))});
            }
            done += len;
        }
    }

    // A rescued fighter docking: a ring of light, then the pair glows, pulsing.
    if (dock_frame_) {
        const double age = t - (double(dock_frame_) - 1.0);
        if (age >= 0.0 && age < kDockFrames) {
            std::vector<std::pair<double, double>> ships;
            for (size_t i = 0; i < 64; ++i)
                if (cur_.code[i] < 8 && cur_.colour[i] == 9 && !(cur_.flips[i] & 0x0C) && int(cur_.places.x[i]) == kFighterLine &&
                    cur_.places.y[i] > -8.0 && cur_.places.y[i] < 216.0)
                    ships.push_back({p.x[i] + 8.0, p.y[i] + 8.0});
            if (!ships.empty()) {
                double mx = 0.0, my = 0.0;
                for (const auto& s : ships) {
                    mx += s.first / double(ships.size());
                    my += s.second / double(ships.size());
                }
                if (age < 30.0) {
                    const double q = age / 30.0, radius = 6.0 + 26.0 * (1.0 - (1.0 - q) * (1.0 - q));
                    for (int k = 0; k < 48; ++k) {
                        const double an = 2.0 * kPi * k / 48.0;
                        p.sparks.push_back({mx + radius * std::cos(an), my + radius * std::sin(an), 0xE6F8FFu, 1.4f,
                                            float(0.7 * (1.0 - q))});
                    }
                    p.sparks.push_back({mx, my, 0xFFFFFFu, float(10.0 + 14.0 * q), float(0.5 * (1.0 - q) * (1.0 - q))});
                }
                const double env = 1.0 - age / kDockFrames;
                const double pulse = 0.5 + 0.5 * std::cos(2.0 * kPi * age / 18.0);
                for (const auto& s : ships)
                    p.sparks.push_back({s.first, s.second, 0x8CDCFFu, float(9.0 + 2.0 * pulse), float(env * (0.18 + 0.3 * pulse))});
            }
        }
    }
}

} // namespace ae
