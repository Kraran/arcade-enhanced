#include "core/s14001a.h"

namespace ae {

namespace {

uint8_t mux8to2(bool voiced, uint8_t ppq, uint8_t delta_adr, uint8_t data) {
    if (voiced && (ppq & 1)) delta_adr ^= 0x03; // mirroring: count backwards
    return uint8_t(data >> ((~delta_adr << 1) & 0x06) & 0x03);
}

void increment(bool voiced, uint8_t ppq, bool ppq_start, uint8_t delta, uint8_t delta_old_p2, uint8_t& delta_old_p1,
               uint8_t& inc, bool& add) {
    if (ppq == 0 && ppq_start) delta_old_p2 = 0x02;
    static constexpr uint8_t kInc[4][4] = {{3, 3, 1, 1}, {1, 1, 0, 0}, {0, 0, 1, 1}, {1, 1, 3, 3}};
    const bool mirror = ppq & 1;
    if (!voiced || !mirror) {
        inc = kInc[delta][delta_old_p2];
        add = delta >= 2;
    } else {
        inc = kInc[delta_old_p2][delta];
        add = delta_old_p2 < 2;
    }
    delta_old_p1 = delta;
    if (voiced && ppq_start && mirror) inc = 0;
}

uint8_t output(bool voiced, bool xsilence, uint8_t ppq, bool ppq_start, uint8_t last, uint8_t inc, bool add) {
    if (xsilence || (voiced && (ppq & 2))) return 7;
    if (ppq == 0 && ppq_start) last = 7;
    unsigned v = last;
    if (!add) v ^= 0x0F;
    v += inc;
    if (v > 15) v = 15;
    if (!add) v ^= 0x0F;
    return uint8_t(v);
}

} // namespace

int S14001A::clock() {
    step();
    return int(s_.output_p2) - 7;
}

void S14001A::step() {
    State& s = s_;
    if (s.phase1) {
        s.phase1 = false;
        s.state_p2 = s.state_p1;
        s.dar_hi_p2 = s.dar_hi_p1;
        s.dar_lo_p2 = s.dar_lo_p1;
        s.cwar_p2 = s.cwar_p1;
        s.stop_p2 = s.stop_p1;
        s.voiced_p2 = s.voiced_p1;
        s.silence_p2 = s.silence_p1;
        s.length_p2 = s.length_p1;
        s.xrepeat_p2 = s.xrepeat_p1;
        s.delta_old_p2 = s.delta_old_p1;
        s.output_p2 = s.output_p1;
        s.rom_addr_p2 = s.rom_addr_p1;
        s.dar_carry_p2 = s.dar_lo_p2 == 0x1F;
        s.ppq_carry_p2 = s.dar_carry_p2 && (s.length_p2 & 0x03) == 0x03;
        s.repeat_carry_p2 = s.ppq_carry_p2 && (s.length_p2 & 0x0C) == 0x0C;
        s.length_carry_p2 = s.repeat_carry_p2 && s.length_p2 == 0x7F;
        return;
    }
    s.phase1 = true;

    switch (s.state_p1) {
    case kIdle:
        s.output_p1 = 7;
        if (s.start) s.state_p1 = kWordWait;
        s.busy_p1 = false;
        break;
    case kWordWait:
        s.dar_hi_p1 = uint16_t((s.word & 0x3C) >> 2);
        s.dar_lo_p1 = uint16_t((s.word & 0x03) << 3);
        s.rom_addr_p1 = uint16_t(s.dar_hi_p1 << 3 | s.dar_lo_p1 >> 2);
        s.output_p1 = 7;
        s.state_p1 = s.start ? kWordWait : kCwarMsb;
        s.busy_p1 = true;
        break;
    case kCwarMsb:
        s.cwar_p1 = uint16_t(mem(s.rom_addr_p2) << 4);
        s.dar_lo_p1 = uint16_t(s.dar_lo_p1 + 4);
        if (s.dar_lo_p1 >= 32) s.dar_lo_p1 = 0;
        s.rom_addr_p1 = uint16_t(s.dar_hi_p1 << 3 | s.dar_lo_p1 >> 2);
        s.output_p1 = 7;
        s.state_p1 = s.start ? kWordWait : kCwarLsb;
        break;
    case kCwarLsb:
        s.cwar_p1 = uint16_t(s.cwar_p2 | mem(s.rom_addr_p2) >> 4);
        s.rom_addr_p1 = s.cwar_p1;
        s.output_p1 = 7;
        s.state_p1 = s.start ? kWordWait : kDarMsb;
        break;
    case kDarMsb:
        s.dar_hi_p1 = uint16_t(mem(s.rom_addr_p2) << 1);
        s.dar_lo_p1 = 0;
        s.cwar_p1 = uint16_t(s.cwar_p1 + 1);
        s.rom_addr_p1 = s.cwar_p1;
        s.output_p1 = 7;
        s.state_p1 = s.start ? kWordWait : kCtrlBits;
        break;
    case kCtrlBits: {
        const uint8_t d = mem(s.rom_addr_p2);
        s.stop_p1 = d & 0x80;
        s.voiced_p1 = d & 0x40;
        s.silence_p1 = d & 0x20;
        s.xrepeat_p1 = uint8_t(d & 0x03);
        s.length_p1 = uint8_t((d & 0x1F) << 2);
        s.dar_lo_p1 = 0;
        s.cwar_p1 = uint16_t(s.cwar_p1 + 1);
        s.rom_addr_p1 = uint16_t(s.dar_hi_p1 << 3 | s.dar_lo_p1 >> 2);
        s.output_p1 = 7;
        s.state_p1 = s.start ? kWordWait : kPlay;
        break;
    }
    case kPlay: {
        const uint8_t ppq = uint8_t(s.length_p2 & 0x03);
        const uint8_t delta = mux8to2(s.voiced_p2, ppq, uint8_t(s.dar_lo_p2 & 0x03), mem(s.rom_addr_p2));
        uint8_t inc = 0;
        bool add = false;
        increment(s.voiced_p2, ppq, s.dar_lo_p2 == 0, delta, s.delta_old_p2, s.delta_old_p1, inc, add);
        s.output_p1 = output(s.voiced_p2, s.silence_p2, ppq, s.dar_lo_p2 == 0, s.output_p2, inc, add);

        s.dar_lo_p1 = uint16_t(s.dar_lo_p1 + 1);
        if (s.dar_carry_p2) {
            s.dar_lo_p1 = 0;
            s.length_p1 = uint8_t(s.length_p1 + 1);
            if (s.length_p1 >= 0x80) s.length_p1 = 0;
        }
        if (s.voiced_p2 && s.repeat_carry_p2) {
            s.length_p1 = uint8_t(s.length_p1 & 0x70);
            s.length_p1 = uint8_t(s.length_p1 | s.xrepeat_p1 << 2);
            s.dar_hi_p1 = uint16_t(s.dar_hi_p1 + 1);
            if (s.dar_hi_p1 >= 0x200) s.dar_hi_p1 = 0;
        }
        if (!s.voiced_p2 && s.dar_carry_p2) {
            s.dar_hi_p1 = uint16_t(s.dar_hi_p1 + 1);
            if (s.dar_hi_p1 >= 0x200) s.dar_hi_p1 = 0;
        }
        uint16_t a = s.dar_lo_p1;
        if (s.voiced_p2 && (s.length_p1 & 1)) a ^= 0x1F;
        s.rom_addr_p1 = uint16_t(s.dar_hi_p1 << 3 | a >> 2);

        if (s.start) s.state_p1 = kWordWait;
        else if (s.stop_p2 && s.length_carry_p2) s.state_p1 = kDelay;
        else if (s.length_carry_p2) {
            s.state_p1 = kDarMsb;
            s.rom_addr_p1 = s.cwar_p1;
        } else s.state_p1 = kPlay;
        break;
    }
    case kDelay:
        s.output_p1 = 7;
        s.state_p1 = s.start ? kWordWait : kIdle;
        break;
    default:
        s.state_p1 = kIdle;
        break;
    }
}

} // namespace ae
