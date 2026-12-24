#include "core/astrocade.h"

#include <algorithm>

namespace ae {

namespace {
uint8_t reversed(uint8_t v) {
    uint8_t r = 0;
    for (int k = 0; k < 8; ++k) r = uint8_t(r << 1 | (v >> k & 1));
    return r;
}
void count(uint8_t& counter, bool& on, uint8_t reload) {
    if (++counter) return;
    on = !on;
    counter = uint8_t(~reload);
}
} // namespace

int AstrocadeSound::run(int clocks) {
    const auto& r = s_.reg;
    int sum = 0;
    while (clocks > 0) {
        // Nothing changes until the master oscillator or the noise ticks.
        const int n = std::min({clocks, 256 - s_.master, 64 - s_.noise_clock});
        int level = 0;
        if (s_.a_on) level += r[6] & 15;
        if (s_.b_on) level += r[6] >> 4;
        if (s_.c_on) level += r[5] & 15;
        if ((r[5] & 0x20) && (s_.noise & 0x4000)) level += r[7] >> 4;
        sum += level * n;
        clocks -= n;
        s_.noise_clock = uint8_t(s_.noise_clock + n);
        if (s_.noise_clock == 64) {
            s_.noise_clock = 0;
            s_.noise = uint16_t(s_.noise << 1 | (~(s_.noise >> 14 ^ s_.noise >> 13) & 1));
            ++s_.vibrato;
        }
        s_.master = uint8_t(s_.master + n);
        if (s_.master) continue;
        int load = uint8_t(~r[0]);
        if (r[5] & 0x10) load += reversed(uint8_t(s_.noise >> 7)) & r[7];
        else if (!(s_.vibrato >> (r[4] >> 6) & 0x200)) load += r[4] & 0x3F;
        s_.master = uint8_t(load);
        count(s_.a, s_.a_on, r[1]);
        count(s_.b, s_.b_on, r[2]);
        count(s_.c, s_.c_on, r[3]);
    }
    return sum;
}

} // namespace ae
