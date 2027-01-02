#include "machine.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace ae {

const GameInfo Machine::kInfo = {
    "invaders", "Space Invaders", "Taito", 1978, 4, kScreenWidth, kScreenHeight, kRefreshHz, false, 1, 9999,
};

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

RomLoadResult Machine::load_roms(const std::string& path) {
    RomLoadResult r = load_invaders_rom(path);
    if (r.ok) load_rom(r.program);
    return r;
}

int Machine::credits() const {
    const uint8_t v = peek(kCredits);
    return (v >> 4) * 10 + (v & 0x0F);
}

int Machine::score(int player) const {
    const uint16_t a = player ? kScore2 : kScore1;
    auto bcd = [](uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); };
    return bcd(peek(uint16_t(a + 1))) * 100 + bcd(peek(a));
}

void Machine::render_rgb(uint32_t* out) const {
    std::array<uint8_t, kScreenWidth * kScreenHeight> mono;
    render_mono(mono);
    for (size_t i = 0; i < mono.size(); ++i) out[i] = mono[i] ? 0xFFFFFFu : 0u;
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

namespace ae {

namespace {

int bcd_to_int(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t int_to_bcd(int v) { return uint8_t((v / 10) << 4 | (v % 10)); }

constexpr uint32_t kStateMagic = 0x31534541; // "AES1"

struct Writer {
    std::vector<uint8_t>& out;
    template <typename T> void put(const T& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        out.insert(out.end(), p, p + sizeof(T));
    }
    void bytes(const uint8_t* p, size_t n) { out.insert(out.end(), p, p + n); }
};

struct Reader {
    const std::vector<uint8_t>& in;
    size_t pos = 0;
    bool ok = true;
    template <typename T> void get(T& v) {
        if (pos + sizeof(T) > in.size()) { ok = false; return; }
        std::memcpy(&v, in.data() + pos, sizeof(T));
        pos += sizeof(T);
    }
    void bytes(uint8_t* p, size_t n) {
        if (pos + n > in.size()) { ok = false; return; }
        std::memcpy(p, in.data() + pos, n);
        pos += n;
    }
};

} // namespace

int Machine::high_score() const {
    return bcd_to_int(peek(kHiScoreHi)) * 100 + bcd_to_int(peek(kHiScoreLo));
}

void Machine::set_high_score(int score) {
    score = std::clamp(score, 0, 9999);
    poke(kHiScoreHi, int_to_bcd(score / 100));
    poke(kHiScoreLo, int_to_bcd(score % 100));
}

std::vector<uint8_t> Machine::save_state() const {
    std::vector<uint8_t> out;
    Writer w{out};
    w.put(kStateMagic);
    w.bytes(&mem_[kRomSize], mem_.size() - kRomSize);
    w.bytes(display_.data(), display_.size());
    w.put(cpu_.a); w.put(cpu_.b); w.put(cpu_.c); w.put(cpu_.d); w.put(cpu_.e); w.put(cpu_.h); w.put(cpu_.l);
    w.put(cpu_.sp); w.put(cpu_.pc); w.put(cpu_.flags());
    uint8_t misc = uint8_t((cpu_.inte ? 1 : 0) | (cpu_.halted ? 2 : 0) | (cpu_.ei_pending() ? 4 : 0));
    w.put(misc);
    w.put(cpu_.cycles);
    w.put(shift_reg_); w.put(shift_amount_); w.put(sound3_); w.put(sound5_);
    w.put(frames_); w.put(cycle_debt_); w.put(pending_irq_);
    return out;
}

bool Machine::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Machine*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Machine::load_state(const std::vector<uint8_t>& data) {
    Reader r{data};
    uint32_t magic = 0;
    r.get(magic);
    if (!r.ok || magic != kStateMagic) return false;
    std::array<uint8_t, 0x4000 - kRomSize> ram{};
    std::array<uint8_t, 0x1C00> disp{};
    r.bytes(ram.data(), ram.size());
    r.bytes(disp.data(), disp.size());
    I8080 c = cpu_;
    uint8_t f = 0, misc = 0;
    r.get(c.a); r.get(c.b); r.get(c.c); r.get(c.d); r.get(c.e); r.get(c.h); r.get(c.l);
    r.get(c.sp); r.get(c.pc); r.get(f); r.get(misc); r.get(c.cycles);
    uint16_t shift = 0; uint8_t amount = 0, s3 = 0, s5 = 0, irq = 0; uint64_t frames = 0; int64_t debt = 0;
    r.get(shift); r.get(amount); r.get(s3); r.get(s5); r.get(frames); r.get(debt); r.get(irq);
    if (!r.ok || r.pos != data.size()) return false;

    std::copy(ram.begin(), ram.end(), mem_.begin() + kRomSize);
    display_ = disp;
    cpu_.a = c.a; cpu_.b = c.b; cpu_.c = c.c; cpu_.d = c.d; cpu_.e = c.e; cpu_.h = c.h; cpu_.l = c.l;
    cpu_.sp = c.sp; cpu_.pc = c.pc; cpu_.set_flags(f); cpu_.cycles = c.cycles;
    cpu_.inte = misc & 1; cpu_.halted = misc & 2; cpu_.set_ei_pending(misc & 4);
    shift_reg_ = shift; shift_amount_ = amount; sound3_ = s3; sound5_ = s5;
    frames_ = frames; cycle_debt_ = debt; pending_irq_ = irq;
    sound_events_.clear();
    return true;
}

} // namespace ae
