// Atari POKEY sound chip. See pokey.h.
#include "core/pokey.h"

#include <cmath>
#include <cstring>

namespace ae {

namespace {

// Registers (write).
enum { AUDF1 = 0, AUDC1, AUDF2, AUDC2, AUDF3, AUDC3, AUDF4, AUDC4, AUDCTL, STIMER, SKREST, POTGO, SEROUT = 0x0D, IRQEN, SKCTL };
// Registers (read).
enum { ALLPOT_R = 0x08, KBCODE_R = 0x09, RANDOM_R = 0x0A, SERIN_R = 0x0D, IRQST_R = 0x0E, SKSTAT_R = 0x0F };

// AUDC bits.
constexpr uint8_t NOTPOLY5 = 0x80, POLY4 = 0x40, PURE = 0x20, VOLUME_ONLY = 0x10, VOLUME_MASK = 0x0F;
// AUDCTL bits.
constexpr uint8_t POLY9 = 0x80, CH1_HICLK = 0x40, CH3_HICLK = 0x20, CH12_JOINED = 0x10, CH34_JOINED = 0x08,
                  CH1_FILTER = 0x04, CH2_FILTER = 0x02, CLK_15KHZ = 0x01;
constexpr uint8_t SK_RESET = 0x03;
constexpr int DIV_64 = 28, DIV_15 = 114;

struct Polys {
    std::vector<uint8_t> p4, p5, p9;
    std::vector<uint32_t> p17;
    Polys() {
        auto init_4_5 = [](std::vector<uint8_t>& poly, int size) {
            const int mask = (1 << size) - 1;
            uint32_t lfsr = 0;
            const int xorbit = size - 1;
            for (int i = 0; i < mask; ++i) {
                lfsr = (lfsr << 1) | (~((lfsr >> 2) ^ (lfsr >> xorbit)) & 1);
                poly.push_back(uint8_t(lfsr & uint32_t(mask)));
            }
        };
        init_4_5(p4, 4);
        init_4_5(p5, 5);
        uint32_t lfsr = 0x1FF;
        for (uint32_t i = 0; i < 0x1FF; ++i) {
            const uint32_t in = (lfsr & 1) ^ (lfsr >> 5 & 1);
            lfsr = (lfsr >> 1) | (in << 8);
            p9.push_back(uint8_t(lfsr));
        }
        lfsr = 0x1FFFF;
        p17.reserve(0x1FFFF);
        for (uint32_t i = 0; i < 0x1FFFF; ++i) {
            const uint32_t in8 = (lfsr >> 8 & 1) ^ (lfsr >> 13 & 1);
            const uint32_t in = lfsr & 1;
            lfsr >>= 1;
            lfsr = (lfsr & 0xFF7F) | (in8 << 7);
            lfsr = (in << 16) | lfsr;
            p17.push_back(lfsr);
        }
    }
};

const Polys& polys() {
    static const Polys p;
    return p;
}

} // namespace

Pokey::Pokey(double clock_hz, double r_pullup, double cap, double v_ref)
    : r_pullup_(r_pullup), cap_(cap), v_ref_(v_ref), clock_period_(1.0 / clock_hz) {
    // Each output sinks current through its 4-bit resistor ladder.
    const double resistors[4] = {90000, 26500, 8050, 3400};
    const double r_off = 8e6;
    double r_chan[16];
    for (int j = 0; j < 16; ++j) {
        double g = 1.0 / 1e12;
        for (int i = 0; i < 4; ++i) g += (j & (1 << i)) ? 1.0 / resistors[i] : 1.0 / r_off;
        r_chan[j] = 1.0 / g;
    }
    v0_.resize(0x10000);
    mult_.resize(0x10000);
    for (int j = 0; j < 0x10000; ++j) {
        double g = 0;
        for (int i = 0; i < 4; ++i) g += 1.0 / r_chan[(j >> (i * 4)) & 0x0F];
        const double r_tot = 1.0 / g;
        v0_[size_t(j)] = float(r_tot / (r_tot + r_pullup_) * v_ref_ / 5.0);
        mult_[size_t(j)] = cap_ == 0.0 ? 1.0f
                                       : float(1.0 - std::exp(-(r_tot + r_pullup_) / (cap_ * r_pullup_ * r_tot) * clock_period_));
    }
    polys();
    reset();
}

void Pokey::reset() {
    for (Channel& c : ch_) c = Channel{};
    audctl_ = skctl_ = 0;
    p4_ = p5_ = p9_ = p17_ = 0;
    clock_cnt_[0] = clock_cnt_[1] = 0;
    out_raw_ = 0;
    raw_dirty_ = true;
    filter_ = v0_[0];
    solo_filter_.fill(v0_[0]);
    solo_.fill(0.0f);
}

void Pokey::write(int reg, uint8_t v) {
    switch (reg & 15) {
    case AUDF1: ch_[0].audf = v; break;
    case AUDC1: ch_[0].audc = v; raw_dirty_ = true; break;
    case AUDF2: ch_[1].audf = v; break;
    case AUDC2: ch_[1].audc = v; raw_dirty_ = true; break;
    case AUDF3: ch_[2].audf = v; break;
    case AUDC3: ch_[2].audc = v; raw_dirty_ = true; break;
    case AUDF4: ch_[3].audf = v; break;
    case AUDC4: ch_[3].audc = v; raw_dirty_ = true; break;
    case AUDCTL:
        if (v == audctl_) return;
        audctl_ = v;
        raw_dirty_ = true;
        break;
    case STIMER:
        for (int i = 0; i < 4; ++i) {
            ch_[size_t(i)].reset_channel();
            ch_[size_t(i)].output = 0;
            ch_[size_t(i)].filter_sample = i < 2 ? 1 : 0;
        }
        raw_dirty_ = true;
        break;
    case SKCTL:
        if (v == skctl_) return;
        skctl_ = v;
        if (!(v & SK_RESET)) {
            // The polynomials are held at their start while the chip is in reset.
            p4_ = p5_ = p9_ = p17_ = 0;
            clock_cnt_[0] = clock_cnt_[1] = 0;
        }
        raw_dirty_ = true;
        break;
    default: break; // serial port, IRQ, pots: not wired on the arcade boards
    }
}

uint8_t Pokey::read(int reg) const {
    switch (reg & 15) {
    case ALLPOT_R: return (skctl_ & SK_RESET) == 0 ? 0 : allpot_inputs;
    case KBCODE_R: return 0x09;
    case RANDOM_R:
        if (audctl_ & POLY9) return polys().p9[p9_];
        return uint8_t(polys().p17[p17_] >> 8);
    case IRQST_R: return 0xFF;
    case SKSTAT_R: return 0xFF;
    default: return 0xFF;
    }
}

void Pokey::process_channel(int i) {
    Channel& c = ch_[size_t(i)];
    const Polys& p = polys();
    if ((c.audc & NOTPOLY5) || (p.p5[p5_] & 1)) {
        if (c.audc & PURE) c.output ^= 1;
        else if (c.audc & POLY4) c.output = p.p4[p4_] & 1;
        else if (audctl_ & POLY9) c.output = p.p9[p9_] & 1;
        else c.output = uint8_t(p.p17[p17_] & 1);
        raw_dirty_ = true;
    }
}

void Pokey::update_raw() {
    uint32_t sum = 0;
    for (int i = 0; i < 4; ++i) {
        const Channel& c = ch_[size_t(i)];
        if ((c.output ^ c.filter_sample) || (c.audc & VOLUME_ONLY)) sum |= uint32_t(c.audc & VOLUME_MASK) << (i * 4);
    }
    out_raw_ = uint16_t(sum);
    raw_dirty_ = false;
}

float Pokey::step() {
    if (skctl_ & SK_RESET) {
        if (++p4_ == 0x0F) p4_ = 0;
        if (++p5_ == 0x1F) p5_ = 0;
        if (++p9_ == 0x1FF) p9_ = 0;
        if (++p17_ == 0x1FFFF) p17_ = 0;

        bool tick28 = false, tick114 = false;
        if (++clock_cnt_[0] >= DIV_64) {
            clock_cnt_[0] = 0;
            tick28 = true;
        }
        if (++clock_cnt_[1] >= DIV_15) {
            clock_cnt_[1] = 0;
            tick114 = true;
        }
        const bool base = (audctl_ & CLK_15KHZ) ? tick114 : tick28;

        if (audctl_ & CH1_HICLK) ch_[0].inc((audctl_ & CH12_JOINED) ? 7 : 4);
        else if (base) ch_[0].inc(1);
        if (audctl_ & CH3_HICLK) ch_[2].inc((audctl_ & CH34_JOINED) ? 7 : 4);
        else if (base) ch_[2].inc(1);
        if (base) {
            if (!(audctl_ & CH12_JOINED)) ch_[1].inc(1);
            if (!(audctl_ & CH34_JOINED)) ch_[3].inc(1);
        }
    }

    if (ch_[2].check_borrow()) {
        if (audctl_ & CH34_JOINED) ch_[3].inc(1);
        else ch_[2].reset_channel();
        process_channel(2);
        if (audctl_ & CH1_FILTER) ch_[0].sample();
        else ch_[0].filter_sample = 1;
        raw_dirty_ = true;
    }
    if (ch_[3].check_borrow()) {
        if (audctl_ & CH34_JOINED) ch_[2].reset_channel();
        ch_[3].reset_channel();
        process_channel(3);
        if (audctl_ & CH2_FILTER) ch_[1].sample();
        else ch_[1].filter_sample = 1;
        raw_dirty_ = true;
    }
    if (ch_[0].check_borrow()) {
        if (audctl_ & CH12_JOINED) ch_[1].inc(1);
        else ch_[0].reset_channel();
        process_channel(0);
    }
    if (ch_[1].check_borrow()) {
        if (audctl_ & CH12_JOINED) ch_[0].reset_channel();
        ch_[1].reset_channel();
        process_channel(1);
    }
    if (raw_dirty_) update_raw();

    filter_ += (double(v0_[out_raw_]) - filter_) * double(mult_[out_raw_]);
    for (int c = 0; c < 4; ++c) {
        const unsigned solo = out_raw_ & (0xFu << (4 * c));
        double& f = solo_filter_[size_t(c)];
        f += (double(v0_[solo]) - f) * double(mult_[solo]);
        solo_[size_t(c)] = float(double(v0_[0]) - f);
    }
    return float(filter_);
}

void Pokey::save(std::vector<uint8_t>& out) const {
    uint8_t s[kStateSize] = {};
    size_t k = 0;
    for (const Channel& c : ch_) {
        s[k++] = c.audf;
        s[k++] = c.audc;
        s[k++] = uint8_t(c.borrow);
        s[k++] = uint8_t(c.counter);
        s[k++] = uint8_t(c.output | c.filter_sample << 1);
    }
    s[k++] = audctl_;
    s[k++] = skctl_;
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) s[k++] = uint8_t(v >> (8 * i));
    };
    put32(p4_);
    put32(p5_);
    put32(p9_);
    put32(p17_);
    s[k++] = uint8_t(clock_cnt_[0]);
    s[k++] = uint8_t(clock_cnt_[1]);
    float f = float(filter_);
    std::memcpy(&s[k], &f, 4);
    k += 4;
    out.insert(out.end(), s, s + kStateSize);
}

bool Pokey::load(const uint8_t* s, size_t n) {
    if (n < kStateSize) return false;
    size_t k = 0;
    for (Channel& c : ch_) {
        c.audf = s[k++];
        c.audc = s[k++];
        c.borrow = s[k++];
        c.counter = s[k++];
        c.output = s[k] & 1;
        c.filter_sample = s[k++] >> 1 & 1;
    }
    audctl_ = s[k++];
    skctl_ = s[k++];
    auto get32 = [&]() {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= uint32_t(s[k++]) << (8 * i);
        return v;
    };
    p4_ = get32() % 0x0F;
    p5_ = get32() % 0x1F;
    p9_ = get32() % 0x1FF;
    p17_ = get32() % 0x1FFFF;
    clock_cnt_[0] = s[k++] % DIV_64;
    clock_cnt_[1] = s[k++] % DIV_15;
    float f;
    std::memcpy(&f, &s[k], 4);
    filter_ = std::isfinite(f) ? f : v0_[0];
    solo_filter_.fill(v0_[0]);
    solo_.fill(0.0f);
    raw_dirty_ = true;
    return true;
}

} // namespace ae
