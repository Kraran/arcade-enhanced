#include "stereo.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

// Work RAM (computerarcheology.com names). Xr is the x on the upright
// picture plus 32, the left edge of the sprite.
constexpr uint16_t kRefAlienXr = 0x200A;
constexpr uint16_t kPlayerXr = 0x201B;
constexpr uint16_t kPlayerShotStatus = 0x2025, kPlayerShotXr = 0x202A;
constexpr uint16_t kExpAlienXr = 0x2065;
constexpr uint16_t kPlayerDataMsb = 0x2067; // page of the rack of the player up: 0x21 or 0x22
constexpr uint16_t kSaucerXr = 0x208A, kSaucerSize = 0x208B;

// Sprite centres, in Xr, at the edges of the furthest sweep: the invaders'
// outer columns (measured on the game: their left edges run from 36 to 232,
// 16 pixels wide). The cannon (56 to 225) and the saucer (55 to 236) stay inside.
constexpr int kLeftXr = 44, kRightXr = 240;

} // namespace

float stereo_position(float centre_xr) {
    const float mid = 0.5f * float(kLeftXr + kRightXr), half = 0.5f * float(kRightXr - kLeftXr);
    return std::clamp((centre_xr - mid) / half, -1.0f, 1.0f);
}

void pan_gains(float pan, float g[2]) {
    constexpr double kTwoPi = 6.283185307179586;
    const double a = (double(pan) + 1.0) * kTwoPi / 8.0; // 0 .. pi/2
    g[0] = float(std::cos(a) * 1.4142135623730951);
    g[1] = float(std::sin(a) * 1.4142135623730951);
}

SoundPositions read_sound_positions(const Machine& m) {
    SoundPositions p;
    p.cannon = stereo_position(float(m.peek(kPlayerXr) + 8));
    // The shot flies straight up from the cannon's middle.
    const uint8_t shot = m.peek(kPlayerShotStatus);
    p.shot = shot != 0 ? stereo_position(float(m.peek(kPlayerShotXr))) : p.cannon;
    p.invader = stereo_position(float(m.peek(kExpAlienXr) + 8));
    const int saucer_w = std::clamp(int(m.peek(kSaucerSize)), 0, 32);
    p.saucer = stereo_position(float(m.peek(kSaucerXr)) + 0.5f * float(saucer_w));

    // The rack: 55 bytes, 1 for an invader alive, 11 per row; columns are 16
    // pixels apart from the reference invader, wrapping round like the game's
    // byte coordinates (the bottom-left invader's place, dead or alive, can go
    // off the screen once the left columns are shot down).
    const uint8_t page = m.peek(kPlayerDataMsb);
    if (page == 0x21 || page == 0x22) {
        const int ref = m.peek(kRefAlienXr);
        long sum = 0;
        int n = 0;
        for (int i = 0; i < 55; ++i)
            if (m.peek(uint16_t(page << 8 | i)) != 0) {
                sum += ((ref + (i % 11) * 16) & 0xFF) + 8;
                ++n;
            }
        if (n > 0) {
            p.fleet = stereo_position(float(sum) / float(n));
            p.fleet_count = n;
        }
    }
    return p;
}

} // namespace ae
