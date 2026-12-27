// Kong beating his chest, for Donkey Kong's smooth motion. The game has two
// drawings for it, one fist up then the other, 32 frames each, and thumps as it
// goes from one to the other: no fist is ever seen to strike. Here his arms are
// jointed: a fist comes down and lands on his chest with each thump, while the
// other goes up, and his feet stamp in time. The game's own count of the beat
// (6390) leads, so that a blow can start before the thump it has to meet.
#pragma once

#include "dkong.h"
#include "pose_morph.h"

#include <cstdint>
#include <vector>

namespace ae {

class DonkeyKongBeat {
public:
    static constexpr uint32_t kClear = 0x01000000u;
    static constexpr int kWide = 64, kHigh = 56;   // the picture of him whole
    static constexpr int kBodyX = 24, kBodyY = 20; // his body sprite in it

    // An arm or a leg at one time of the beat.
    struct Arm {
        double up = 0.0;   // 0 the fist on his chest, 1 up in the air
        double fist = 0.0; // 0 folded as in the game's drawing, 1 the fist clenched, whole
    };
    struct Stance {
        Arm arms[2];             // left, right (on the screen)
        double feet[2] = {0, 0}; // 0 on the ground, 1 lifted
        double teeth = 0.0;      // shown from a half on
        double nod = 0.0;        // how far his head goes down, in the game's pixels
    };
    // The beat at a count from 0 to kEnd. The thumps are at 32, 64 and 96.
    static constexpr double kEnd = 128.0;
    static Stance stance(double count);

    void restart() {
        before_ = now_ = 0.0;
        ended_ = false;
    }
    // The drawings of his limbs, made once, when the ROM is there.
    void prepare(const DonkeyKong& dk);
    // After every emulated frame. front: he is drawn from the front, whole.
    void update(const DonkeyKong& dk, bool front);
    // Whether the last frame, or the one it comes from, is a part of the beat.
    bool active() const { return ready_ && now_ > 0.0; }
    // The beat gone to its end just before the last frame: he stands again.
    bool ended() const { return ready_ && ended_; }
    // The count at display time t: it stops as the game does (the hammer's blows).
    double count(double t) const;
    // The picture of him, k times larger.
    void draw(double count, int k, std::vector<uint32_t>& out) const;

private:
    // A limb on the right of the screen (the other is its mirror), in two drawings.
    struct Limb {
        PosePicture low, high;
        PoseWays ways;
    };
    void put(const Limb& limb, double u, bool mirror, int k, std::vector<uint32_t>& out) const;
    void put_fist(const Arm& arm, bool mirror, int k, std::vector<uint32_t>& out) const;

    bool ready_ = false, ended_ = false;
    double before_ = 0.0, now_ = 0.0, frame_ = 0.0;
    PosePicture body_, head_, teeth_; // where they are in his picture
    PosePicture fist_;                // the forearm and its fist, as raised
    PosePicture folded_;              // the arm on his chest, with its hand
    Limb arm_, leg_;
    uint32_t outline_ = 0;
};

} // namespace ae
