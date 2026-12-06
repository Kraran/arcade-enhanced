#include "core/launcher.h"

#include <bit>
#include <string>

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

void Launcher::hide_insert_coin(const Machine& m, uint8_t* picture) {
    if (game_running(m)) return;
    constexpr uint16_t kFont = 0x1E00;     // 8 bytes per character, 'A' first
    constexpr int kX0 = 64, kByte = 17;    // first cell, and its VRAM byte row
    const char* const texts[] = {"INSERT COIN", "INSERT CCOIN"};
    constexpr int kCells = 12;
    auto pixel = [&](int x, int bit) -> uint8_t& {
        int y = Machine::kScreenHeight - 1 - (kByte * 8 + bit);
        return picture[y * Machine::kScreenWidth + x];
    };
    for (int k = 0; k < kCells; ++k) {
        const int x0 = kX0 + 8 * k;
        uint8_t cell[8];
        bool empty = true;
        for (int i = 0; i < 8; ++i) {
            cell[i] = 0;
            for (int bit = 0; bit < 8; ++bit) cell[i] |= uint8_t((pixel(x0 + i, bit) ? 1 : 0) << bit);
            empty = empty && cell[i] == 0;
        }
        if (empty) continue;
        // A letter matches when all its pixels are lit and at most a few
        // others are: a shot of the attract animation may cross it. Only the
        // letter's own pixels are blanked, so the shot stays whole.
        for (const char* t : texts) {
            char c = k < int(std::char_traits<char>::length(t)) ? t[k] : ' ';
            if (c < 'A' || c > 'Z') continue;
            uint8_t glyph[8];
            bool inside = true;
            int extra = 0;
            for (int i = 0; i < 8; ++i) {
                glyph[i] = m.peek(uint16_t(kFont + (c - 'A') * 8 + i));
                inside = inside && (cell[i] & glyph[i]) == glyph[i];
                extra += std::popcount(unsigned(cell[i] & ~glyph[i]));
            }
            if (!inside || extra > 3) continue;
            for (int i = 0; i < 8; ++i)
                for (int bit = 0; bit < 8; ++bit)
                    if (glyph[i] >> bit & 1) pixel(x0 + i, bit) = 0;
            break;
        }
    }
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
