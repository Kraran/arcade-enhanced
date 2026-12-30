#include "core/ay8910.h"

#include <algorithm>

namespace ae {

void Ay8910::reset() { *this = {}; }

// As measured by Matthew Westcott.
const std::array<double, 16> Ay8910::kOhms = {15950, 15350, 15090, 14760, 14275, 13620, 12890, 11370,
                                              10600, 8590,  7190,  5985,  4820,  3945,  3017,  2345};

float Ay8910::level(int volume) {
    // The chip's outputs seen as resistances behind a load of 1 kohm.
    static const std::array<float, 16> table = [] {
        constexpr double up = 800000.0, down = 8000000.0, load = 1000.0;
        std::array<double, 16> v{};
        for (size_t k = 0; k < v.size(); ++k) {
            const double pull = 1.0 / kOhms[k] + (k ? 1.0 / up : 0.0); // off, nothing pulls up
            v[k] = pull / (pull + 1.0 / down + 1.0 / load);
        }
        std::array<float, 16> t{};
        for (size_t k = 0; k < t.size(); ++k) t[k] = float((v[k] - v[0]) / (v[15] - v[0]));
        return t;
    }();
    return table[size_t(volume & 15)];
}

void Ay8910::write(uint8_t v) {
    if (chosen_ >= 16) return;
    regs_[chosen_] = v;
    if (chosen_ != 13) return;
    // A new shape starts the envelope again.
    envelope_flip_ = v & 0x04 ? 0x0F : 0x00;
    if (v & 0x08) {
        envelope_hold_ = v & 0x01;
        envelope_alternate_ = v & 0x02;
    } else { // once, then silence
        envelope_hold_ = 1;
        envelope_alternate_ = envelope_flip_;
    }
    envelope_step_ = 0x0F;
    envelope_held_ = 0;
}

uint8_t Ay8910::read() const {
    static constexpr std::array<uint8_t, 16> kKept = {0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0x1F, 0xFF,
                                                      0x1F, 0x1F, 0x1F, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF};
    return chosen_ < 16 ? uint8_t(regs_[chosen_] & kKept[chosen_]) : uint8_t(0xFF);
}

Ay8910::Levels Ay8910::sample() {
    const Volumes v = sample_volumes();
    return {level(v[0]), level(v[1]), level(v[2])};
}

Ay8910::Volumes Ay8910::sample_volumes() {
    for (int k = 0; k < 3; ++k) {
        const int period = std::max(1, tone_period(k));
        int count = tone_count_[size_t(k)] + 1;
        while (count >= period) {
            tone_out_[size_t(k)] ^= 1;
            count -= period;
        }
        tone_count_[size_t(k)] = uint16_t(count);
    }
    if (++noise_count_ >= (regs_[6] & 0x1F)) {
        noise_count_ = 0;
        noise_half_ ^= 1;
        if (!noise_half_) noise_ = noise_ >> 1 | ((noise_ ^ noise_ >> 3) & 1) << 16;
    }
    if (!envelope_held_ && ++envelope_count_ >= uint32_t(regs_[11] | regs_[12] << 8) * 2) {
        envelope_count_ = 0;
        if (--envelope_step_ < 0) {
            if (envelope_alternate_) envelope_flip_ ^= 0x0F;
            if (envelope_hold_) {
                envelope_held_ = 1;
                envelope_step_ = 0;
            } else {
                envelope_step_ = 0x0F;
            }
        }
    }
    Volumes out{};
    for (int k = 0; k < 3; ++k) {
        const bool tone = tone_out_[size_t(k)] || (regs_[7] >> k & 1);
        const bool noise = (noise_ & 1) || (regs_[7] >> (3 + k) & 1);
        const uint8_t volume = regs_[size_t(8 + k)];
        if (tone && noise) out[size_t(k)] = uint8_t(volume & 0x10 ? envelope_step_ ^ envelope_flip_ : volume & 15);
    }
    return out;
}

void Ay8910::save(std::vector<uint8_t>& out) const {
    const size_t start = out.size();
    out.insert(out.end(), regs_.begin(), regs_.end());
    out.push_back(chosen_);
    for (uint16_t v : tone_count_) {
        out.push_back(uint8_t(v));
        out.push_back(uint8_t(v >> 8));
    }
    out.insert(out.end(), tone_out_.begin(), tone_out_.end());
    out.push_back(noise_count_);
    out.push_back(noise_half_);
    for (uint32_t v : {noise_, envelope_count_})
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k)));
    for (uint8_t v : {uint8_t(envelope_step_), envelope_flip_, envelope_hold_, envelope_alternate_, envelope_held_}) out.push_back(v);
    out.resize(start + kStateSize, 0);
}

bool Ay8910::load(const uint8_t* p, size_t n) {
    if (n < kStateSize) return false;
    std::copy(p, p + 16, regs_.begin());
    p += 16;
    chosen_ = *p++;
    for (uint16_t& v : tone_count_) {
        v = uint16_t(p[0] | p[1] << 8);
        p += 2;
    }
    for (uint8_t& v : tone_out_) v = *p++ & 1;
    noise_count_ = *p++;
    noise_half_ = *p++ & 1;
    for (uint32_t* v : {&noise_, &envelope_count_}) {
        *v = uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
        p += 4;
    }
    envelope_step_ = int8_t(p[0]);
    envelope_flip_ = p[1];
    envelope_hold_ = p[2];
    envelope_alternate_ = p[3];
    envelope_held_ = p[4];
    // Noise left at 0 would stay there.
    return noise_ != 0 && noise_ < (1u << 17) && envelope_step_ >= 0 && envelope_step_ <= 15 && envelope_flip_ <= 15;
}

} // namespace ae
