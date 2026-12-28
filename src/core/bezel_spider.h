// A lifelike spider that walks on Spiders' 21:9 bezel, beside the game: purely
// for show, the game knows nothing of it.
//
// SpiderBody is what it looks like: a small 3D model (body, eight legs with
// their joints, hairs), drawn by this program with its shadow on the bezel.
// BezelSpider is what it does: it plants its legs one after the other, stops,
// grooms, goes down a thread and up again, and now and then leaves by the left
// or right edge to come back by the other. What the game throws on the bezel
// reaches it: a flash makes it start or bolt, the web's alarm makes it restless.
// Neither needs SDL.
#pragma once

#include "core/bezel_spider_math.h"

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace ae {

enum class SpiderKind { House, Cross, Widow }; // Tegenaria, Araneus diadematus, Latrodectus tredecimguttatus
constexpr int kSpiderKinds = 3;

// How it stands, in millimetres: x to the right, y down, z towards the viewer
// (0 on the bezel).
struct SpiderPose {
    SpiderKind kind = SpiderKind::House;
    spider::Vec at;                      // the front of the body (cephalothorax)
    spider::Frame frame;                 // x forward, z its back
    std::array<spider::Vec, 8> foot{};   // left legs front to back, then right ones
    std::array<float, 8> bend{};         // 0; 1: the leg folded sideways, to be groomed
    std::array<spider::Vec, 2> palp{};   // the feelers' tips, off their rest
    float belly_up = 0, belly_side = 0;  // the abdomen's angles
    bool thread = false;
    spider::Vec thread_from, thread_to;
    float thread_light = 1;              // fades once let go
};

// Its measures (also what the behaviour walks with).
struct SpiderBuild {
    float head_l, head_w, head_h;    // cephalothorax: length, half width, height
    float belly_l, belly_w, belly_h; // abdomen
    std::array<float, 4> leg;        // front to back
    float leg_r;                     // radius
    float reach;                     // foot distance at rest, in leg lengths
    float stands;                    // height over the bezel
    float units;                     // the bezel's units in a millimetre: the size it is shown at
    float walk;                      // mm/s
    spider::Vec hip(int leg) const;
    spider::Vec rest(int leg) const; // where a foot stands, from the body
    float span() const { return leg[0] * reach + 5.0f; } // it never reaches farther
};
const SpiderBuild& spider_build(SpiderKind k);

class SpiderBody {
public:
    SpiderBody();
    ~SpiderBody();
    SpiderBody(const SpiderBody&) = delete;
    SpiderBody& operator=(const SpiderBody&) = delete;

    struct Light {
        std::array<float, 3> bezel{0.1f, 0.1f, 0.1f}; // the bezel's colour around it (linear): it reflects it
        float level = 1;                              // darker in the corridor
    };
    // Premultiplied ARGB, to be laid over the bezel with its top left corner at x, y.
    struct Image {
        int x = 0, y = 0, w = 0, h = 0;
        std::vector<uint32_t> pixels;
    };
    // `scale`: pixels in a millimetre; `ox`, `oy`: the pixel where the pose's 0, 0 is.
    void draw(const SpiderPose& pose, float scale, float ox, float oy, const Light& light, Image& out);

private:
    struct Work;
    std::unique_ptr<Work> w_;
};

class BezelSpider {
public:
    // What it may walk on, in the bezel's units: the part shown, less the
    // screen and its recess (hole_left to hole_right, from top to bottom).
    struct Area {
        float left = 0, top = 0, right = 0, bottom = 0, hole_left = 0, hole_right = 0;
    };

    explicit BezelSpider(uint32_t seed = 1);
    // Asks for this kind: the one there leaves first, by the nearest edge.
    void want(SpiderKind k) { wanted_ = k; }
    SpiderKind kind() const { return pose_.kind; }
    // What reaches it from the game, before each step(): the light of the
    // explosions where it is (0 to about 1) and the place they come from, in
    // the bezel's units; the web's alarm, 0 to 1.
    void feel(float flash, float from_x, float from_y, float alarm);
    void step(float seconds, const Area& area);
    bool visible() const { return room_ && !away_; }
    // The place its pose's 0, 0 has on the bezel is the bezel's own 0, 0.
    const SpiderPose& pose() const { return pose_; }
    bool on_thread() const { return !attached_; }
    int starts() const { return starts_; } // for the tests: it froze, or dropped on its thread
    int bolts() const { return bolts_; }   // it ran away

private:
    enum class Act { Walk, Turn, Wait, Groom, Fasten, Down, Hang, Flip, Up, Land };
    struct Step {
        Act act;
        float a = 0, b = 0, c = 0, d = 0;
    };
    struct Side { // where the body may be, in mm
        float x0, x1, y0, y1;
    };

    const SpiderBuild& build() const { return spider_build(pose_.kind); }
    Side side(bool right) const;
    void enter(bool right, float y);
    void come_in(bool right);
    std::array<float, 4> reach() const;
    bool in_sight() const;
    void plan();
    void leave();
    void begin_next();
    void watch(float dt);
    void startle(float surprise);
    void follow(float dt, float& speed, float& turn);
    void walk(float dt);
    void hang(float dt);
    spider::Vec planted(int leg, float ahead) const;

    spider::Random random_;
    SpiderKind wanted_ = SpiderKind::House;
    Area area_{};      // in mm
    bool room_ = false; // enough of the bezel is shown
    bool away_ = true;  // off the bezel
    float back_in_ = 1.0f; // seconds, when away
    bool back_right_ = false;
    bool leaving_ = false;
    bool coming_ = false; // from beyond an edge, not in sight yet
    int calm_ = 0;      // plans since the last thread or edge

    SpiderPose pose_;
    std::deque<Step> steps_;
    float since_ = 0, time_ = 0; // since the step began; since it was born
    // On the bezel.
    spider::Vec at_;
    float heading_ = 0, speed_ = 0, turning_ = 0, gait_ = 0;
    float burst_ = 1, burst_left_ = 0; // it walks by fits and starts
    std::array<spider::Vec, 8> foot_{}, from_{};
    std::array<float, 8> swing_{}; // of the leg in the air, 0 to 1
    std::array<bool, 8> lifted_{};
    // Of the game: the light, what it is used to, the most of a flash that has just begun.
    float flash_ = 0, used_to_ = 0, peak_ = 0, seen_for_ = 0, calm_in_ = 0;
    spider::Vec flash_from_, kick_; // where from (mm); thrown back (mm/s)
    float alarm_ = 0, restless_ = 0, tuck_ = 0, hop_ = 0; // restless_ follows alarm_; legs drawn in; all in the air
    std::array<float, 2> feels_{}; // a front leg held up, left and right
    int starts_ = 0, bolts_ = 0;
    float groom_ = 0, dip_ = 0; // cleaning a leg; the abdomen lowered to fasten the thread
    // On its thread.
    bool attached_ = true;
    float free_ = 0; // 0 on the bezel to 1 hanging
    spider::Vec anchor_;
    float out_ = 0, pay_ = 0;              // thread let out (mm), and its speed
    float sway_ = 0, spin_ = 0, spin_v_ = 0; // pendulum's phase; angle round the thread
    float flip_ = 0, haul_ = 0;            // 0 head down to 1 head up; the climbing legs' phase
};

} // namespace ae
