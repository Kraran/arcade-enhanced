#include "core/launcher.h"

#include <bit>
#include <string>

namespace ae {

void Launcher::request(int players, int mission) {
    players_ = players == 2 ? 2 : 1;
    mission_ = mission;
    selecting_ = false;
    tick_ = 0;
    coin_tick_ = 0;
    coin_wait_ = 0;
    accepted_ = false;
    credits_at_start_ = -1;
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

Launcher::Result Launcher::drive(const Board& m, Inputs& in) {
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
    const int credits_now = credits(m);
    // The game took its credits for the start: it may show its own intro
    // before playing (Pac-Man, about 2 s). Nothing more to press.
    if (credits_at_start_ >= 0 && credits_now < credits_at_start_) accepted_ = true;
    if (accepted_) return Result::Busy;
    if (credits_now < players_) {
        // One coin, then wait for the game to count it before the next:
        // some games (Pac-Man) take a few frames, and would get one too many.
        if (coin_tick_ < 2 * kHold) {
            if (coin_tick_ == 0) credits_before_ = credits_now;
            in.coin = coin_tick_ < kHold;
            ++coin_tick_;
        } else if (credits_now != credits_before_ || ++coin_wait_ > m.coin_count_frames()) {
            coin_tick_ = 0;
            coin_wait_ = 0;
        }
    } else {
        // The mission first: the select button steps through them, one
        // press at a time, until the cabinet's lamps show the one wanted.
        if (tick_ % (2 * kHold) == 0) selecting_ = mission_ >= 0 && m.missions() > 0 && m.mission() != mission_;
        if (selecting_) {
            in.start2 = pressed;
            return Result::Busy;
        }
        if (credits_at_start_ < 0) credits_at_start_ = credits_now;
        if (players_ == 2) in.start2 = pressed;
        else in.start1 = pressed;
    }
    return Result::Busy;
}

} // namespace ae
