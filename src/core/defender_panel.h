// The top of Defender's picture, in blue glass over the sky, in place of the
// board's blue frame and blocks: a scanner with its relief, each enemy and each
// human drawn as what it is and the part of the world in sight lit; the score,
// the ships and the smart bombs in reserve; and, on the side the board leaves
// empty with one player, the wave, the humans still alive and how far the next
// ship is. With two players that side is the second one's.
//
// It covers the lines above the battle only, and reads the game without
// changing it. Everything stays where the board has it: the scanner's places
// are the same.
#pragma once

#include "defender.h"
#include "defender_motion.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ae {

class DefenderScene;

class DefenderPanel {
public:
    static constexpr int kLines = DefenderMotion::kTopLines;
    static constexpr int kHumans = 10;
    static constexpr float kLeft = float(Defender::kScannerLeft - Defender::kLeft), kRight = kLeft + 2.0f * Defender::kScannerColumns;
    static constexpr float kTop = 1.0f, kBottom = 33.0f; // the scanner's inside, in pixels of the picture

    // A line of text in white: how much of each of its pixels is covered,
    // cut to its ink. The application has the fonts.
    struct Ink {
        int w = 0, h = 0;
        std::vector<uint8_t> v;
    };
    enum class Face : uint8_t { Number, Word };
    using Writer = std::function<Ink(Face face, int pixels, const std::string& text)>;
    void set_writer(Writer writer);
    void set_language(int lang); // of game_text.h

    // Over the picture, k times larger, at display time t (in emulated
    // frames). Scene: the scenery just painted behind it, if any.
    void draw(const Defender& d, const DefenderMotion& motion, double t, int k, const DefenderScene* scene, std::vector<uint32_t>& out);

    enum class Kind : uint8_t { Lander, Mutant, Baiter, Bomber, Pod, Swarmer, Human, Other };
    static Kind kind(uint16_t colours); // from its dot on the scanner
    // The humans alive, those a lander carries included.
    static int humans(const Defender& d);
    // How far the player is between the last extra ship's score and the next one's, 0 to 1.
    static float to_next_ship(const Defender& d, int player);
    static int next_ship(const Defender& d, int player); // its score
    static const char* wave_word(int lang);
    static const char* record_word(int lang);

private:
    struct Point {
        float x, y;
    };
    struct Shape { // filled, from a colour at its top to another at its bottom
        std::vector<Point> points;
        uint32_t top, bottom;
        float strength = 1.0f;
    };
    struct Sprite { // colours multiplied by their strength, then the strength
        int w = 0, h = 0;
        float x = 0.0f, y = 0.0f; // of its origin, from its corner
        std::vector<std::array<float, 4>> px;
    };
    enum Drawn { Ship, SmallShip, Bomb, Man, Taken, Lost, SmallMan, Lander, Mutant, Baiter, Bomber, Pod, Swarmer, kDrawn };
    struct Text {
        Ink ink;
        std::vector<uint8_t> halo; // around it, kHalo pixels wider on each side
        int halo_reach = 0;
    };

    static std::vector<Shape> shapes(Drawn what, float& scale);
    void prepare(int k);
    void glass(const DefenderScene* scene, uint32_t flash, std::array<float, 3> edge, std::vector<uint32_t>& out) const;
    void relief(const DefenderMotion::Scan& scan, std::array<float, 3> light, std::vector<uint32_t>& out) const;
    // In pixels of the picture; `across`: 1 as it is, -1 looking the other way, between as it turns.
    void put(SpillCanvas& c, Drawn what, float x, float y, float strength, float across, bool scanner) const;
    // From its left, or its right end, on a line of writing; its width (pixels of the picture).
    float write(SpillCanvas& c, Face face, float size, float x, float y, bool from_right, const std::string& text, std::array<float, 3> colour, float halo, float strength);
    void player(SpillCanvas& c, const Defender& d, int who, float x, std::array<float, 3> colour, float strength);

    Writer writer_;
    int lang_ = 0, k_ = 0;
    std::array<Sprite, size_t(kDrawn)> sprites_;
    std::map<std::pair<int, std::string>, Text> texts_;
};

} // namespace ae
