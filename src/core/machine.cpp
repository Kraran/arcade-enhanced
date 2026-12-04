#include "machine.h"

#include <algorithm>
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
    display_.fill(0);
    sound_events_.clear();
    frame_cycle_ = 0;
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
    case 3:
        sound3_ = v;
        sound_events_.push_back({uint32_t(std::max<int64_t>(frame_cycle_, 0)), 3, v});
        break;
    case 4: shift_reg_ = uint16_t(v << 8 | shift_reg_ >> 8); break;
    case 5:
        sound5_ = v;
        sound_events_.push_back({uint32_t(std::max<int64_t>(frame_cycle_, 0)), 5, v});
        break;
    case 6: break; // watchdog reset
    default: break;
    }
}

void Machine::run_until(int64_t target) {
    while (frame_cycle_ < target) {
        if (pending_irq_ && cpu_.interrupt(pending_irq_)) {
            pending_irq_ = 0;
            frame_cycle_ += 11;
            continue;
        }
        frame_cycle_ += cpu_.step();
    }
}

void Machine::run_frame() {
    // The video hardware reads VRAM while the beam scans: raster line L shows
    // the 32 bytes of row L as they are at that moment. The game relies on
    // this (it redraws the top half after RST 1 and the bottom half after
    // RST 2), so we latch each row when the beam reaches it instead of taking
    // a snapshot at the end of the frame, which would catch half-drawn sprites.
    frame_cycle_ = cycle_debt_; // cycles spent past the end of the previous frame
    sound_events_.clear();
    for (int line = 0; line < kTotalLines; ++line) {
        if (line == kMidScreenLine) pending_irq_ = 0xCF; // RST 1: beam at mid screen
        if (line == kVblankLine) pending_irq_ = 0xD7;    // RST 2: start of vertical blank
        if (line < kScreenWidth) {
            const uint8_t* row = &mem_[0x2400 + line * 32];
            std::copy(row, row + 32, display_.begin() + line * 32);
        }
        run_until(int64_t(line + 1) * kCyclesPerLine);
    }
    cycle_debt_ = frame_cycle_ - kCyclesPerFrame;
    ++frames_;
}

void Machine::render_mono(std::array<uint8_t, kScreenWidth * kScreenHeight>& out) const {
    // VRAM holds 224 columns of 256 pixels (32 bytes), bit 0 at the bottom of
    // the upright screen. The monitor is rotated 90 degrees counter-clockwise.
    const uint8_t* v = display_.data();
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
