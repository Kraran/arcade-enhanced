#include "core/astdelux.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

const std::vector<RomSet>& rom_sets() {
    static const std::vector<RomSet> sets = {
        {"astdelux",
         {
             {"036430-02.d1", 0x6000, 0x800, "abe262193ec8e1981be36928e9a89a8ac95cd0ad"},
             {"036431-02.ef1", 0x6800, 0x800, "aa2099b8fc62a79879efeea70ea1e9ed77e3e6f0"},
             {"036432-02.fh1", 0x7000, 0x800, "198218cd2f43f8b83e4463b1f3a8aa49da5015e4"},
             {"036433-03.j1", 0x7800, 0x800, "bf10ffb0c4870e777d6b509cbede35db8bb6b0b8"},
             {"036800-02.r2", 0x4800, 0x800, "cebaa1b91b96e8b80f2b2c17c6fd31fa9f156386"},
             {"036799-01.np2", 0x5000, 0x800, "1956a12bccb5d3a84ce0c1cc10c6ad7f64e30b40"},
             {"034602-01.c8", 0x0000, 0x100, "8cbded64d1dd35b18c4d5cece00f77e7b2cab2ad"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x31414541; // "AEA1"

// The output stage of the POKEY on this board (MAME: 10 kOhm, 15 nF, 5 V).
constexpr double kPokeyR = 10000.0, kPokeyC = 0.015e-6, kPokeyV = 5.0;

// Mixing: the POKEY swings about 0.25 from silence at full volume on one
// channel; the analog sounds are in MAME's units already.
constexpr float kPokeyGain = 1.0f;
constexpr float kAnalogGain = 1.0f;
constexpr float kMasterGain = 0.8f; // the loudest explosion over the POKEY stays under full scale

} // namespace

const GameInfo AsteroidsDeluxe::kInfo = {
    "astdelux", "Asteroids Deluxe", "Atari", 1980, kScreenWidth, kScreenHeight, kRefreshHz, false, 3, 999990,
};

AsteroidsDeluxe::AsteroidsDeluxe()
    : cpu_(M6502::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
      }),
      rom_(kImageSize, 0), pokey_(kCpuClockHz, kPokeyR, kPokeyC, kPokeyV), analog_(kSoundRate) {}

RomLoadResult AsteroidsDeluxe::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void AsteroidsDeluxe::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    reset();
}

void AsteroidsDeluxe::reset() {
    ram_.fill(0);
    vram_.fill(0);
    latch_ = 0;
    cycles_ = 0;
    next_nmi_ = kCyclesPerNmi;
    dvg_done_ = 0;
    frames_ = 0;
    earom_addr_ = earom_in_ = earom_out_ = 0;
    earom_ctrl_ = 0;
    drawing_.clear();
    shown_.clear();
    pokey_.reset();
    analog_.reset();
    sound_phase_ = 0;
    pokey_sum_ = 0.0f;
    samples_.clear();
    mix_pos_ = 0.0;
    cpu_.reset();
}

uint8_t AsteroidsDeluxe::peek(uint16_t addr) const {
    addr &= 0x7FFF;
    if (addr < 0x0400) {
        // RAMSEL swaps the two pages of the players' data.
        if (addr >= 0x0200 && (latch_ & 0x10)) addr ^= 0x0100;
        return ram_[addr];
    }
    if (addr >= 0x4000 && addr < 0x4800) return vram_[addr - 0x4000];
    if (addr >= 0x4800 && addr < 0x5800) return rom_[addr];
    if (addr >= 0x6000) return rom_[addr];
    return 0xFF;
}

void AsteroidsDeluxe::poke(uint16_t addr, uint8_t v) {
    addr &= 0x7FFF;
    if (addr < 0x0400) {
        if (addr >= 0x0200 && (latch_ & 0x10)) addr ^= 0x0100;
        ram_[addr] = v;
    } else if (addr >= 0x4000 && addr < 0x4800) {
        vram_[addr - 0x4000] = v;
    }
}

bool AsteroidsDeluxe::dvg_busy() const { return cycles_ < dvg_done_; }

// IN0, one bit per address, seen in bit 7.
uint8_t AsteroidsDeluxe::in0_bit(int bit) const {
    bool on = false;
    switch (bit) {
    case 1: on = (cpu_.cycles & 0x100) != 0; break; // the 3 kHz clock
    case 2: on = dvg_busy(); break;                 // VG HALT, active low
    case 3: on = inputs.p1_button3 || inputs.p2_button3; break; // shields
    case 4: on = inputs.p1_fire || inputs.p2_fire; break;
    case 6: on = inputs.tilt; break;
    default: break; // 0 unused, 5 diagnostic step, 7 self test: off
    }
    return on ? 0x80 : 0x7F;
}

uint8_t AsteroidsDeluxe::in1_bit(int bit) const {
    bool on = false;
    switch (bit) {
    case 0: on = inputs.coin; break;
    case 3: on = inputs.start1; break;
    case 4: on = inputs.start2; break;
    case 5: on = inputs.p1_button2 || inputs.p2_button2; break; // thrust
    case 6: on = inputs.p1_right || inputs.p2_right; break;
    case 7: on = inputs.p1_left || inputs.p2_left; break;
    default: break; // 1, 2: the centre and right coin slots
    }
    return on ? 0x80 : 0x7F;
}

uint8_t AsteroidsDeluxe::read(uint16_t addr) {
    addr &= 0x7FFF;
    if (addr < 0x2000 || addr >= 0x4000) return peek(addr);
    switch (addr & 0xFF00) {
    case 0x2000:
        if (addr < 0x2008) return in0_bit(addr & 7);
        break;
    case 0x2400:
        if (addr < 0x2408) return in1_bit(addr & 7);
        break;
    case 0x2800:
        if (addr < 0x2804) {
            // A 74153 picks two switches of R5 for each address.
            const int s = 3 - (addr & 3);
            const uint8_t za = dsw1 >> (2 * s) & 1, zb = dsw1 >> (2 * s + 1) & 1;
            return uint8_t(0xFC | zb << 1 | za);
        }
        break;
    case 0x2C00:
        if (addr < 0x2C10) {
            pokey_.allpot_inputs = dsw2;
            return pokey_.read(addr & 15);
        }
        if (addr >= 0x2C40 && addr < 0x2C80) return earom_out_;
        break;
    default: break;
    }
    return 0xFF;
}

void AsteroidsDeluxe::write(uint16_t addr, uint8_t v) {
    addr &= 0x7FFF;
    if (addr < 0x0400 || (addr >= 0x4000 && addr < 0x4800)) {
        poke(addr, v);
        return;
    }
    if (addr >= 0x2C00 && addr < 0x2C10) {
        pokey_.write(addr & 15, v);
    } else if (addr == 0x3000) {
        dvg_go();
    } else if (addr >= 0x3200 && addr < 0x3240) {
        earom_addr_ = addr & 0x3F;
        earom_in_ = v;
    } else if (addr == 0x3600) {
        analog_.set_explosion(v);
    } else if (addr == 0x3A00) {
        earom_control(v);
    } else if (addr >= 0x3C00 && addr < 0x3C08) {
        const uint8_t bit = uint8_t(1 << (addr & 7));
        latch_ = (v & 0x80) ? uint8_t(latch_ | bit) : uint8_t(latch_ & ~bit);
        analog_.set_thrust(latch_ & 0x08);
    } else if (addr == 0x3E00) {
        analog_.noise_reset();
    }
    // 0x3400: watchdog, not emulated.
}

// ER2055: CK = bit 0, C2 = bit 1, C1 = !bit 2, CS1 = bit 3 (CS2 tied).
void AsteroidsDeluxe::earom_control(uint8_t v) {
    constexpr uint8_t CK = 1, C1 = 2, C2 = 4, CS = 8;
    const uint8_t old = earom_ctrl_;
    uint8_t s = uint8_t(old & CK);
    if (!(v & 4)) s |= C1;
    if (v & 2) s |= C2;
    if (v & 8) s |= CS;
    auto update = [&](uint8_t st) {
        if ((st & (C1 | C2)) == 0) earom_[earom_addr_] &= earom_in_; // write (needs an erase first)
        else if ((st & (C1 | C2)) == C2) earom_[earom_addr_] = 0xFF; // erase
    };
    // A change of the control lines while selected.
    if ((s & CS) && s != old) update(s);
    // The clock: a falling edge while selected reads (C1) or repeats the operation.
    const uint8_t before = s;
    if (v & 1) s |= CK;
    else s &= uint8_t(~CK);
    if ((s & CS) && s != before && !(v & 1)) {
        if (s & C1) earom_out_ = earom_[earom_addr_];
        update(s);
    }
    earom_ctrl_ = s;
}

void AsteroidsDeluxe::dvg_go() {
    drawing_.clear();
    const int clocks = dvg_.run(
        [](const void* ctx, uint16_t off) {
            const auto* self = static_cast<const AsteroidsDeluxe*>(ctx);
            return self->peek(uint16_t(0x4000 + (off & 0x1FFF)));
        },
        this, drawing_);
    // The application has no credits: the coinage and credit lines of the
    // attract mode go (English texts, placed by their own absolute moves).
    if (hide_credit_text && !game_running())
        std::erase_if(drawing_, [](const VectorLine& l) { return l.origin == kCreditsText || l.origin == kCoinageText; });
    // DVG units (y up, the monitor showing y 128-895) to picture units.
    for (VectorLine& l : drawing_) {
        l.x0 -= float(kLeftX);
        l.x1 -= float(kLeftX);
        l.y0 = float(kTopY) - l.y0;
        l.y1 = float(kTopY) - l.y1;
    }
    shown_.swap(drawing_);
    dvg_done_ = cpu_.cycles + uint64_t(clocks / 8);
}

void AsteroidsDeluxe::step_sound(int n) {
    for (int i = 0; i < n; ++i) {
        pokey_sum_ += pokey_.step();
        if (++sound_phase_ < kSoundDivider) continue;
        Sample s;
        s.pokey = pokey_sum_ / float(kSoundDivider);
        analog_.step(s.thrust, s.explosion);
        samples_.push_back(s);
        sound_phase_ = 0;
        pokey_sum_ = 0.0f;
    }
}

void AsteroidsDeluxe::run_frame() {
    samples_.clear();
    mix_pos_ = 0.0;
    const uint64_t end = cycles_ + kCyclesPerFrame;
    while (cycles_ < end) {
        if (cycles_ >= next_nmi_) {
            next_nmi_ += kCyclesPerNmi;
            cpu_.nmi(); // the self-test switch, which stops it, is off
        }
        const int n = cpu_.step();
        cycles_ += uint64_t(n);
        step_sound(n);
    }
    ++frames_;
}

void AsteroidsDeluxe::render_rgb(uint32_t* out) const {
    std::fill(out, out + size_t(kScreenWidth) * kScreenHeight, 0u);
    for (const VectorLine& l : shown_) {
        const int v = int(255 * l.intensity);
        const uint32_t c = uint32_t(v << 16 | v << 8 | v);
        const int steps = std::max(1, int(std::max(std::fabs(l.x1 - l.x0), std::fabs(l.y1 - l.y0))));
        for (int i = 0; i <= steps; ++i) {
            const float t = float(i) / float(steps);
            const int x = int(l.x0 + (l.x1 - l.x0) * t), y = int(l.y0 + (l.y1 - l.y0) * t);
            if (x >= 0 && x < kScreenWidth && y >= 0 && y < kScreenHeight) {
                uint32_t& p = out[size_t(y) * kScreenWidth + size_t(x)];
                p = std::max(p, c);
            }
        }
    }
}

void AsteroidsDeluxe::mix_sound(float* out, int frames, int rate) {
    (void)rate;
    if (frames <= 0 || samples_.empty()) return;
    // The frame's samples stretched over the frames asked for.
    const double step = double(samples_.size()) / frames;
    const size_t last = samples_.size() - 1;
    for (int j = 0; j < frames; ++j) {
        const double pos = (j + 0.5) * step - 0.5;
        const size_t i0 = size_t(std::clamp(pos, 0.0, double(last)));
        const size_t i1 = std::min(i0 + 1, last);
        const float f = float(std::clamp(pos - double(i0), 0.0, 1.0));
        const Sample& a = samples_[i0];
        const Sample& b = samples_[i1];
        const float pk = a.pokey + (b.pokey - a.pokey) * f;
        dc_ += (pk - dc_) * 0.0005f; // the resting level drifts out (a coupling capacitor)
        const float analog = (a.thrust + (b.thrust - a.thrust) * f) + (a.explosion + (b.explosion - a.explosion) * f);
        const float v = ((dc_ - pk) * kPokeyGain + analog * kAnalogGain) * kMasterGain;
        out[2 * j] += v;
        out[2 * j + 1] += v;
    }
}

// ---------------------------------------------------------------- RAM facts

namespace {
int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
} // namespace

bool AsteroidsDeluxe::game_running() const { return frames_ >= 2 && peek(kPlayers) != 0; }
int AsteroidsDeluxe::credits() const { return frames_ >= 2 ? std::min<int>(peek(kCredits), 99) : 0; }
int AsteroidsDeluxe::players() const { return peek(kPlayers) == 2 ? 2 : 1; }
int AsteroidsDeluxe::current_player() const { return (latch_ & 0x10) ? 1 : 0; }

int AsteroidsDeluxe::score(int player) const {
    if (frames_ < 2) return 0;
    const uint16_t a = player ? kScore2 : kScore1;
    return bcd(peek(uint16_t(a + 2))) * 10000 + bcd(peek(uint16_t(a + 1))) * 100 + bcd(peek(a));
}

int AsteroidsDeluxe::lives() const { return frames_ >= 2 ? peek(current_player() ? kLives2 : kLives1) : 0; }

std::vector<ScoreEntry> AsteroidsDeluxe::score_table() const {
    std::vector<ScoreEntry> out;
    for (int i = 0; i + kEaromEntry <= int(earom_.size()); i += kEaromEntry) {
        const uint8_t* e = &earom_[size_t(i)];
        const int score = bcd(e[2]) * 10000 + bcd(e[1]) * 100 + bcd(e[0]);
        if (score == 0) continue;
        std::string initials;
        for (int k = 3; k < 6; ++k) {
            // The game's letters: 0x0B is A ... 0x24 is Z, 0 a space.
            const uint8_t c = e[k];
            initials += (c >= 0x0B && c <= 0x24) ? char('A' + c - 0x0B) : (c >= 1 && c <= 10) ? char('0' + c - 1) : ' ';
        }
        out.push_back({initials, score});
    }
    return out;
}

int AsteroidsDeluxe::high_score() const {
    int best = 0;
    for (const ScoreEntry& e : score_table()) best = std::max(best, e.score);
    return best;
}

// The game keeps its own table in the EAROM: nothing to restore.
void AsteroidsDeluxe::set_high_score(int) {}

bool AsteroidsDeluxe::set_nvram(const std::vector<uint8_t>& d) {
    if (d.size() != earom_.size()) return false;
    std::copy(d.begin(), d.end(), earom_.begin());
    return true;
}

// ---------------------------------------------------------------- save states

std::vector<uint8_t> AsteroidsDeluxe::save_state() const {
    std::vector<uint8_t> out;
    auto put64 = [&](uint64_t v) {
        for (int k = 0; k < 8; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    put64(kStateMagic);
    cpu_.save(out);
    out.insert(out.end(), ram_.begin(), ram_.end());
    out.insert(out.end(), vram_.begin(), vram_.end());
    out.insert(out.end(), earom_.begin(), earom_.end());
    out.push_back(latch_);
    out.push_back(earom_addr_);
    out.push_back(earom_in_);
    out.push_back(earom_out_);
    out.push_back(earom_ctrl_);
    put64(cycles_);
    put64(next_nmi_);
    put64(dvg_done_);
    put64(frames_);
    pokey_.save(out);
    analog_.save(out);
    return out;
}

bool AsteroidsDeluxe::load_state(const std::vector<uint8_t>& data) {
    const size_t size = 8 + M6502::kStateSize + ram_.size() + vram_.size() + earom_.size() + 5 + 4 * 8 +
                        Pokey::kStateSize + AsteroidsSound::kStateSize;
    if (data.size() != size) return false;
    const uint8_t* p = data.data();
    auto get64 = [&]() {
        uint64_t v = 0;
        for (int k = 0; k < 8; ++k) v |= uint64_t(*p++) << (8 * k);
        return v;
    };
    if (get64() != kStateMagic) return false;
    if (!cpu_.load(p, M6502::kStateSize)) return false;
    p += M6502::kStateSize;
    std::memcpy(ram_.data(), p, ram_.size()); p += ram_.size();
    std::memcpy(vram_.data(), p, vram_.size()); p += vram_.size();
    std::memcpy(earom_.data(), p, earom_.size()); p += earom_.size();
    latch_ = *p++;
    earom_addr_ = *p++ & 0x3F;
    earom_in_ = *p++;
    earom_out_ = *p++;
    earom_ctrl_ = *p++;
    cycles_ = get64();
    next_nmi_ = get64();
    dvg_done_ = get64();
    frames_ = get64();
    if (!pokey_.load(p, Pokey::kStateSize)) return false;
    p += Pokey::kStateSize;
    if (!analog_.load(p, AsteroidsSound::kStateSize)) return false;
    analog_.set_thrust(latch_ & 0x08);
    samples_.clear();
    // The picture: the display list as the memory holds it.
    dvg_go();
    dvg_done_ = 0;
    return true;
}

} // namespace ae
