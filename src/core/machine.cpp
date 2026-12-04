#include "machine.h"

#include <stdexcept>

namespace ae {

Machine::Machine()
    : cpu_(I8080::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [this](uint8_t p) { return port_in(p); },
          [this](uint8_t p, uint8_t v) { port_out(p, v); },
      }) {}

void Machine::load_rom(const std::vector<uint8_t>& rom) {
    if (rom.size() != kRomSize) throw std::runtime_error("ROM must be exactly 8 KiB");
    std::copy(rom.begin(), rom.end(), mem_.begin());
    reset();
}

void Machine::reset() {
    std::fill(mem_.begin() + kRomSize, mem_.end(), uint8_t(0));
    cpu_.reset();
    shift_reg_ = 0;
    shift_amount_ = 0;
    sound3_ = sound5_ = 0;
    frames_ = 0;
    cycle_debt_ = 0;
    pending_irq_ = 0;
}

uint8_t Machine::read(uint16_t addr) const {
    return mem_[addr & 0x3FFF]; // 16 KiB space, mirrored above 0x4000
}

void Machine::write(uint16_t addr, uint8_t v) {
    addr &= 0x3FFF;
    if (addr < kRomSize) return; // ROM is read only
    mem_[addr] = v;
}

uint8_t Machine::port_in(uint8_t port) const {
    const Inputs& in = inputs;
    switch (port) {
    case 0:
        return uint8_t(0x0E | (in.p1_fire ? 0x10 : 0) | (in.p1_left ? 0x20 : 0) |
                       (in.p1_right ? 0x40 : 0));
    case 1:
        return uint8_t((in.coin ? 0x01 : 0) | (in.start2 ? 0x02 : 0) | (in.start1 ? 0x04 : 0) |
                       0x08 | (in.p1_fire ? 0x10 : 0) | (in.p1_left ? 0x20 : 0) |
                       (in.p1_right ? 0x40 : 0));
    case 2: {
        int lives = dips.lives < 3 ? 3 : (dips.lives > 6 ? 6 : dips.lives);
        return uint8_t(((lives - 3) & 0x03) | (in.tilt ? 0x04 : 0) |
                       (dips.bonus_at_1000 ? 0x08 : 0) | (in.p2_fire ? 0x10 : 0) |
                       (in.p2_left ? 0x20 : 0) | (in.p2_right ? 0x40 : 0) |
                       (dips.coin_info ? 0 : 0x80));
    }
    case 3:
        return uint8_t(shift_reg_ >> (8 - shift_amount_));
    default:
        return 0;
    }
}

void Machine::port_out(uint8_t port, uint8_t v) {
    switch (port) {
    case 2: shift_amount_ = v & 0x07; break;
    case 3: sound3_ = v; break;
    case 4: shift_reg_ = uint16_t(v << 8 | shift_reg_ >> 8); break;
    case 5: sound5_ = v; break;
    case 6: break; // watchdog reset
    default: break;
    }
}

void Machine::run_until(int64_t target, int64_t& frame_cycle) {
    while (frame_cycle < target) {
        if (pending_irq_ && cpu_.interrupt(pending_irq_)) {
            pending_irq_ = 0;
            frame_cycle += 11;
            continue;
        }
        frame_cycle += cpu_.step();
    }
}

void Machine::run_frame() {
    // Cycles spent past the end of the previous frame are counted here.
    int64_t frame_cycle = cycle_debt_;
    run_until(int64_t(kMidScreenLine) * kCyclesPerLine, frame_cycle);
    pending_irq_ = 0xCF; // RST 1: beam at mid screen
    run_until(int64_t(kVblankLine) * kCyclesPerLine, frame_cycle);
    pending_irq_ = 0xD7; // RST 2: start of vertical blank
    run_until(int64_t(kCyclesPerFrame), frame_cycle);
    cycle_debt_ = frame_cycle - kCyclesPerFrame;
    ++frames_;
}

void Machine::render_mono(std::array<uint8_t, kScreenWidth * kScreenHeight>& out) const {
    // VRAM holds 224 columns of 256 pixels (32 bytes), bit 0 at the bottom of
    // the upright screen. The monitor is rotated 90 degrees counter-clockwise.
    const uint8_t* v = vram();
    for (int x = 0; x < kScreenWidth; ++x) {
        const uint8_t* col = v + x * 32;
        for (int byte = 0; byte < 32; ++byte) {
            uint8_t bits = col[byte];
            for (int bit = 0; bit < 8; ++bit) {
                int y = kScreenHeight - 1 - (byte * 8 + bit);
                out[size_t(y) * kScreenWidth + size_t(x)] = (bits >> bit) & 1;
            }
        }
    }
}

} // namespace ae
