#include "core/launcher.h"

namespace ae {

void Launcher::request(int players) {
    players_ = players == 2 ? 2 : 1;
    tick_ = 0;
}

int Launcher::credits(const Machine& m) {
    uint8_t v = m.peek(kCredits);
    return (v >> 4) * 10 + (v & 0x0F);
}

void Launcher::hide_credit_counter(uint8_t* picture) {
    // Text row 241..247, "CREDIT" starts at x 137 and the two digits end at 205.
    constexpr int kX0 = 136, kX1 = 208, kY0 = 240, kY1 = 249;
    for (int y = kY0; y < kY1; ++y)
        for (int x = kX0; x < kX1; ++x) picture[y * Machine::kScreenWidth + x] = 0;
}

Launcher::Result Launcher::drive(const Machine& m, Inputs& in) {
    in.coin = in.start1 = in.start2 = false;
    if (!players_) return Result::Idle;
    if (game_running(m)) {
        players_ = 0;
        return Result::Started;
    }
    if (++tick_ > kTimeout) {
        players_ = 0;
        return Result::Failed;
    }
    const bool pressed = (tick_ % (2 * kHold)) < kHold;
    if (credits(m) < players_) in.coin = pressed;
    else if (players_ == 2) in.start2 = pressed;
    else in.start1 = pressed;
    return Result::Busy;
}

} // namespace ae
