// A lifelike little frog that lives on Frogger's 21:9 bezel, beside the game:
// for show, as the spider of Spiders' bezel (bezel_spider.h). Three species,
// each with its ways: the green frog leaps and croaks, the red-eyed tree frog
// walks and wipes its eye, the blue dart frog hops and catches flies.
//
// FrogBody is what it looks like: a 3D body made of smoothly joined shapes,
// seen from above, drawn by this program with its shadow on the bezel.
// BezelFrog is what it does: each gesture is worked out ahead, picture by
// picture, feet that hold the ground included. What happens in the game reaches
// it: a frog that dies makes it jump away, one that gets home makes it croak.
// Neither needs SDL.
#pragma once

#include "core/bezel_spider_math.h"

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace ae {

enum class FrogKind { Green, Tree, Dart }; // Pelophylax, Agalychnis callidryas, Dendrobates tinctorius "azureus"
constexpr int kFrogKinds = 3;

// How it stands, in millimetres: x to the right, y down, z towards the viewer
// (0 on the bezel). Feet: 0 left hand, 1 right hand, 2 left foot, 3 right foot.
struct FrogPose {
    struct Foot {
        spider::Vec at; // where the toes begin
        float way = 0, tip = 0, spread = 1; // heading, up or down, toes open (1)
        spider::Vec bend; // the side its elbow or knee is on
    };
    FrogKind kind = FrogKind::Green;
    spider::Vec at;
    float yaw = 0, pitch = 0, roll = 0, head = 0; // head: turned sideways
    std::array<Foot, 4> foot{};
    std::array<float, 2> heel{};      // 1: the heel off the ground
    std::array<spider::Vec, 2> ankle{};
    float breath = 0, throat = 0, blink = 0, sac = 0; // sac: its two vocal sacs, 0 to 1
    bool tongue = false;
    spider::Vec tongue_tip;
    bool fly = false; // the insect it hunts
    spider::Vec fly_at;
    float fly_way = 0, fly_wings = 0;
};

// Its measures (also what the behaviour moves with).
struct FrogBuild {
    float wide, high, head;                // against the green frog's
    float thigh, shank, ankle, toes;       // back leg; toes against the green frog's
    float arm, forearm, fingers, thick;    // front leg
    float eye, eye_out;                    // the eye's radius, how far out it is
    float pad, web;                        // the toes' round tips, the webbing (0 to 1)
    float stands, tilt;                    // sitting: height, body's angle
    float gloss, bumps;
    float units;                           // the bezel's units in a millimetre: the size it is shown at
};
const FrogBuild& frog_build(FrogKind k);

class FrogBody {
public:
    FrogBody();
    ~FrogBody();
    FrogBody(const FrogBody&) = delete;
    FrogBody& operator=(const FrogBody&) = delete;

    // Premultiplied ARGB, to be laid over the bezel with its top left corner at x, y.
    struct Image {
        int x = 0, y = 0, w = 0, h = 0;
        std::vector<uint32_t> pixels;
    };
    // `scale`: pixels in a millimetre; `ox`, `oy`: the pixel where the pose's
    // 0, 0 is; `bezel`: the bezel's colour around it (linear), it reflects it.
    void draw(const FrogPose& pose, float scale, float ox, float oy, const std::array<float, 3>& bezel, Image& out);
    // The insect alone, when there is one (else w is 0).
    void draw_fly(const FrogPose& pose, float scale, float ox, float oy, Image& out);
    // It sits and looks at you: `size` pixels each way, premultiplied, no shadow.
    // `breath`: -1 to 1; `blink`: 0 to 1.
    void draw_portrait(FrogKind kind, float breath, float blink, int size, std::vector<uint32_t>& out);
    // The wet print of a foot that points to the right, `size` pixels wide,
    // its base in the middle: black, as dark as it is wet.
    static constexpr float kPrintMm = 46; // the width of the picture
    static void draw_print(FrogKind k, int foot, int size, std::vector<uint32_t>& out);

private:
    struct Work;
    std::unique_ptr<Work> w_;
};

class BezelFrog {
public:
    struct Spot {
        float x = 0, y = 0;
    };
    // Where it may be, in the bezel's units: the part shown, less the screen's
    // frame (hole_left to hole_right, from top to bottom); the water drawn on
    // the bezel, which wets its feet.
    struct Area {
        float left = 0, top = 0, right = 0, bottom = 0, hole_left = 0, hole_right = 0;
        std::array<Spot, 3> water{};
    };
    struct Print {
        spider::Vec at;
        float way = 0, wet = 0, age = 0; // age: 0 to 1, dry
        int foot = 0;
    };

    explicit BezelFrog(uint32_t seed = 1);
    // Asks for this kind: the one there leaves first, by the nearest edge.
    void want(FrogKind k) { wanted_ = k; }
    FrogKind kind() const { return shown_.kind; }
    // The game: a frog died there (in the bezel's units); `times` got home.
    void scare(float x, float y);
    void cheer(int times) { cheer_ = std::max(cheer_, times); }
    void step(float seconds, const Area& area);
    bool visible() const { return room_ && !ahead_.empty(); }
    // The place its pose's 0, 0 has on the bezel is the bezel's own 0, 0.
    const FrogPose& pose() const { return shown_; }
    const std::vector<Print>& prints() const { return prints_; }
    // For the tests, since it was born.
    struct Deeds {
        int leaps = 0, croaks = 0, wipes = 0, catches = 0, scares = 0, crossings = 0;
    };
    const Deeds& deeds() const { return deeds_; }

private:
    struct Moment { // one picture of what comes
        FrogPose pose;
        float time = 0;
        bool free = false;                // may be cut short here
        bool cut = false;                 // not the continuation of the one before
        std::array<float, 4> wet{};       // the feet just set down
        int deed = 0;                     // one of kLeap...
    };
    struct Side {
        float x0, x1, y0, y1;
    };
    enum { kNothing, kLeap, kCroak, kWipe, kCatch, kScare, kCross };

    const FrogBuild& build() const { return frog_build(p_.kind); }
    void measure(const Area& area, FrogKind k);
    Side side(bool right) const;
    bool on_right() const { return p_.at.x > (area_.hole_left + area_.hole_right) / 2; }
    void take(const Moment& m);
    void interrupt();
    void plan();
    void plan_green(const Side& s);
    void plan_tree(const Side& s);
    void plan_dart(const Side& s);
    bool spot(const Side& s, float least, float most, spider::Vec& to);
    void leave();
    void come_in(bool right, float y);
    void flee();
    void hunt(const Side& s);

    // The gestures: each adds its pictures to ahead_.
    void emit(bool free, int deed = kNothing);
    void legs();
    spider::Vec rest(int foot) const;
    float rest_way(int foot) const;
    spider::Vec placed(spider::Vec local, spider::Vec at, float yaw) const;
    float towards(spider::Vec to) const;
    void set_down(int foot, float share);
    void sit(float seconds, float head = 0);
    void walk(float seconds, float speed, float yaw, float period, float higher = 0);
    void plant();
    void turn(float yaw, float seconds) { walk(seconds, 4, yaw, 0.42f); }
    void leap(float distance, float height, float flight, float yaw, float crouch, bool scared = false);
    void leap_to(spider::Vec to, float height, float flight, float crouch, bool scared = false);
    void walk_to(spider::Vec to, float speed, float period, float higher = 0);
    void croak(int times);
    void wipe(int hand, int times);
    void tongue();
    void step_fly();

    spider::Random random_;
    FrogKind wanted_ = FrogKind::Green;
    Area area_{}; // in mm
    bool room_ = false, born_ = false;
    std::deque<Moment> ahead_;
    FrogPose shown_, last_;
    float clock_ = 0;
    std::vector<Print> prints_;
    Deeds deeds_;
    int calm_ = 0; // plans since the last special one
    // Of the game.
    float scared_ = 0; // seconds it may still react to it
    spider::Vec from_;
    int cheer_ = 0;

    // The last picture worked out, from which the next gesture starts.
    FrogPose p_;
    float time_ = 0, next_blink_ = 1.2f, blinked_ = 9, wet_ = 0, shut_ = 0, puff_ = 0;
    std::array<float, 4> just_wet_{};
    bool out_ = false, cut_ = false;
    float gait_ = 0;
    std::array<spider::Vec, 4> lift_{};
    std::array<float, 4> lift_way_{};
    std::array<bool, 4> in_air_{};
    enum class Fly { None, Comes, Caught, Leaves } fly_ = Fly::None;
    spider::Vec fly_to_;
    float fly_lands_ = 0, fly_left_ = 0;
};

} // namespace ae
