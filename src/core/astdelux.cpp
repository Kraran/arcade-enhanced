#include "core/astdelux.h"

#include "core/game_text.h"
#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

// Whether two pictures (x0 y0 x1 y1 per line) join their lines the same way:
// a rock's outline, closed, is not another rock's or a cut one.
bool same_links(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size()) return false;
    const size_t n = a.size();
    for (size_t j = 0; j + 4 < n; j += 4) {
        const size_t k = j + 4;
        const bool ja = std::hypot(a[j + 2] - a[k], a[j + 3] - a[k + 1]) < 0.5f;
        const bool jb = std::hypot(b[j + 2] - b[k], b[j + 3] - b[k + 1]) < 0.5f;
        if (ja != jb) return false;
    }
    return true;
}

// Whether a picture is the same outline once turned by half a turn: each of
// its points has another one (nearly) across the middle.
bool half_turn_alike(const std::vector<float>& a) {
    for (size_t j = 0; j + 1 < a.size(); j += 2) {
        bool across = false;
        for (size_t k = 0; k + 1 < a.size() && !across; k += 2) across = std::hypot(a[j] + a[k], a[j + 1] + a[k + 1]) <= 2.0f;
        if (!across) return false;
    }
    return true;
}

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
    "astdelux", "Asteroids Deluxe", "Atari", 1981, 4, kScreenWidth, kScreenHeight, kRefreshHz, false, 3, 999990,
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
    correct_texts();
    reset();
    // The letters' drawings: blank, 0-9, A-Z (vector ROM 56F8).
    static constexpr VectorText::Letters kLetters = {0xB0A, 0xB06, 0xB51, 0xB53, 0xB5B, 0xB63, 0xB2B, 0xB68, 0xB6F, 0xB75, 0xB77, 0xAB7, 0xABF,
        0xACB, 0xACF, 0xAD6, 0xAD8, 0xADF, 0xAE6, 0xAEB, 0xAF2, 0xAF6, 0xAFC, 0xAFF, 0xB03, 0xB06,
        0xB0C, 0xB11, 0xB19, 0xB2B, 0xB31, 0xB33, 0xB39, 0xB3D, 0xB42, 0xB46, 0xB4D};
    texts_.set_font(
        kLetters,
        [](const void* ctx, uint16_t off) {
            return static_cast<const AsteroidsDeluxe*>(ctx)->peek(uint16_t(0x4000 + (off & 0x1FFF)));
        },
        this);
}

void AsteroidsDeluxe::reset() {
    prev_ok_ = false;
    spins_.fill(Spin{});
    looks_.fill(RockLook{});
    groups_.clear();
    clear_bursts();
    moved_ = Moved{};
    ram_.fill(0);
    vram_.fill(0);
    latch_ = 0;
    cycles_ = 0;
    next_nmi_ = kCyclesPerNmi;
    dvg_done_ = 0;
    frames_ = 0;
    booted_ = false;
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
    case 1: on = (cycles_ & 0x100) != 0; break; // the 3 kHz clock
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
        // The game ends (players' count with bit 7 set) and then looks
        // whether its players enter the table: see hold_table().
        if (addr == kPlayers && booted_) hold_table();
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
    // The program draws once its RAM test (which writes each byte's own
    // address in it) is over: from then on, the work RAM means something.
    booted_ = true;
    drawing_.clear();
    calls_.clear();
    const int clocks = dvg_.run(
        [](const void* ctx, uint16_t off) {
            const auto* self = static_cast<const AsteroidsDeluxe*>(ctx);
            return self->peek(uint16_t(0x4000 + (off & 0x1FFF)));
        },
        this, drawing_, &calls_);
    // The languages the program lacks (in the others, its table is empty).
    if (text_language_ != GlFr && text_language_ != GlEs && text_language_ != GlDe)
        texts_.translate(drawing_, calls_, astdelux_phrases(), text_language_, kTextLeft, kTextRight);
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
    dvg_done_ = cycles_ + uint64_t(clocks / 8);
}

void AsteroidsDeluxe::step_sound(int n) {
    for (int i = 0; i < n; ++i) {
        pokey_sum_ += pokey_.step();
        if (++sound_phase_ < kSoundDivider) continue;
        Sample s;
        s.pokey = pokey_sum_ / float(kSoundDivider);
        const std::array<float, 4>& solo = pokey_.channel_levels();
        for (int c = 0; c < 4; ++c) s.ch[c] = solo[size_t(c)];
        analog_.step(s.thrust, s.explosion);
        samples_.push_back(s);
        sound_phase_ = 0;
        pokey_sum_ = 0.0f;
    }
}

void AsteroidsDeluxe::run_frame() {
    if (samples_.size() >= 2) {
        prev_[0] = samples_[samples_.size() - 2];
        prev_[1] = samples_.back();
        prev_ok_ = true;
    }
    samples_.clear();
    mix_pos_ = 0.0;
    const bool hurry = quick && game_running();
    const uint64_t end = cycles_ + kCyclesPerFrame;
    while (cycles_ < end) {
        if (cycles_ >= next_nmi_) {
            next_nmi_ += kCyclesPerNmi;
            if (booted_) hold_table(); // before the game can look at it
            cpu_.nmi(); // the self-test switch, which stops it, is off
        }
        const int used = cpu_.step(), n = hurry ? (used + 1) / 2 : used;
        cycles_ += uint64_t(n);
        step_sound(n);
    }
    ++frames_;
    if (booted_) hold_table();
    update_places();
    keep_positions();
    match_groups();
    learn_hull();
    update_spins();
    update_looks();
    update_bursts();
    update_flame();
}

void AsteroidsDeluxe::keep_positions() {
    for (size_t k = history_.size() - 1; k > 0; --k) history_[k] = history_[k - 1];
    Places& p = history_[0];
    p.player = booted_ ? current_player() : -1;
    p.heading = peek(kHeading);
    for (int i = 0; i < kObjects; ++i) {
        p.status[size_t(i)] = booted_ ? peek(uint16_t(kStatus + i)) : 0;
        p.on[size_t(i)] = p.status[size_t(i)] != 0;
        p.x[size_t(i)] = peek(uint16_t(kXHigh + i)) * 256 + peek(uint16_t(kXLow + i));
        p.y[size_t(i)] = peek(uint16_t(kYHigh + i)) * 256 + peek(uint16_t(kYLow + i));
    }
}

// Each group of lines that starts at an absolute move (VectorLine::origin)
// where an object stood at the end of a recent frame, rounded down, is that
// object. Found once per frame, after the frame's display list.
void AsteroidsDeluxe::match_groups() {
    groups_.clear();
    if (!booted_) return;
    size_t i = 0;
    while (i < shown_.size()) {
        const uint32_t origin = shown_[i].origin;
        size_t end = i;
        while (end < shown_.size() && shown_[end].origin == origin) ++end;
        const int ox = int(origin & 0xFFFF), oy = int(origin >> 16);
        // The display list shows the places of the frame before (history 1);
        // when the game is late, those of an older or newer frame.
        for (int k : {1, 0, 2, 3, 4}) {
            const Places& p = history_[size_t(k)];
            if (p.player < 0) continue;
            int found = -1;
            for (int obj = 0; obj < kObjects && found < 0; ++obj)
                if (p.on[size_t(obj)] && (p.x[size_t(obj)] >> 3) == ox && (p.y[size_t(obj)] >> 3) + 128 == oy) found = obj;
            if (found >= 0) {
                groups_.push_back({i, end, found, k});
                break;
            }
        }
        if (groups_.empty() || groups_.back().begin != i) {
            // The game, late, drew a rock between two of its places: the
            // nearest rock with the same picture size, a few units away.
            // Its lines must lie around the origin, as a rock's do (not text).
            const float cx = float(ox - kLeftX), cy = float(kTopY - oy);
            float reach = 0.0f;
            for (size_t j = i; j < end; ++j)
                reach = std::max({reach, std::hypot(shown_[j].x0 - cx, shown_[j].y0 - cy),
                                  std::hypot(shown_[j].x1 - cx, shown_[j].y1 - cy)});
            // A closed outline, or open where the screen's edge cuts it: a
            // rock's, even if another part of its picture was cut so far.
            const auto cut = [](float x) { return x < 1.0f - float(kLeftX) || x > 1022.0f - float(kLeftX); };
            bool closed = end - i >= 6;
            for (size_t j = i; j < end && closed; ++j) {
                const VectorLine& a = shown_[j];
                const VectorLine& b = shown_[j + 1 < end ? j + 1 : i];
                closed = std::hypot(a.x1 - b.x0, a.y1 - b.y0) < 1.5f || (cut(a.x1) && cut(b.x0));
            }
            int best = -1, best_d = 9;
            for (int k : {1, 0}) {
                const Places& p = history_[size_t(k)];
                if (p.player < 0) continue;
                for (int obj = 0; obj < kRocks; ++obj) {
                    const std::vector<float>& ref = spins_[size_t(obj)].ref;
                    const bool same = ref.size() == (end - i) * 4;
                    if (!p.on[size_t(obj)] || (!same && !(closed && plain_rock(obj, p.status[size_t(obj)])))) continue;
                    float size = same ? 0.0f : 11.0f * float(p.status[size_t(obj)] & 7); // 12, 22, 43
                    for (size_t j = 0; j + 1 < ref.size(); j += 2) size = std::max(size, std::hypot(ref[j], ref[j + 1]));
                    if (reach > size * 1.2f + 2.0f) continue;
                    const int d = std::max(std::abs((p.x[size_t(obj)] >> 3) - ox), std::abs((p.y[size_t(obj)] >> 3) + 128 - oy));
                    if (d < best_d) best_d = d, best = obj;
                }
                if (best >= 0) {
                    groups_.push_back({i, end, best, k, false});
                    break;
                }
            }
        }
        i = end;
    }
}

// A rock is drawn from one of the game's pre-turned pictures, the next one
// every few frames (4 or 8 mostly): it turns in steps. Each rock's picture
// is followed: when it changes for a turned copy of itself (same lines, a
// rotation of under 35 degrees around the rock's place, within 2 units plus
// 15 % of its size), the next frames turn it from the picture shown to the
// new one over the time the last step took. The game's pictures are shown
// exactly at the end of each step, one step late; any other change is shown
// at once.
void AsteroidsDeluxe::update_spins() {
    std::array<bool, kSpins> seen{};
    const int player = history_[0].player;
    for (const Group& g : groups_) {
        if (g.object >= kSpins || g.object == kShip || seen[size_t(g.object)]) continue;
        seen[size_t(g.object)] = true;
        Spin& s = spins_[size_t(g.object)];
        const uint32_t origin = shown_[g.begin].origin;
        const float cx = float(int(origin & 0xFFFF) - kLeftX), cy = float(kTopY - int(origin >> 16));
        std::vector<float> now;
        now.reserve((g.end - g.begin) * 4);
        for (size_t j = g.begin; j < g.end; ++j) {
            const VectorLine& l = shown_[j];
            now.insert(now.end(), {l.x0 - cx, l.y0 - cy, l.x1 - cx, l.y1 - cy});
        }
        ++s.age;
        if (s.player == player && now == s.to) continue;
        const bool same_rock = s.player == player && !s.to.empty() && now.size() == s.to.size();
        // An explosion: the game's dots, farther apart every few frames,
        // glide there (no turn).
        bool dots = true;
        for (size_t j = 0; j + 3 < now.size() && dots; j += 4) dots = now[j] == now[j + 2] && now[j + 1] == now[j + 3];
        if (same_rock && dots) {
            const float t = s.period > 0 ? std::min(1.0f, float(s.age) / float(s.period)) : 1.0f;
            std::vector<float> from(now.size());
            spin_points(s, t, from.data());
            s.period = std::clamp(s.changed >= 0 ? s.age : 2, 1, 8);
            s.from = std::move(from);
            s.to = std::move(now);
            s.ref.clear(); // exploded: no outline to turn any more
            s.angle = 0.0f;
            s.age = 0;
            s.changed = 1;
            continue;
        }
        if (same_rock && g.object < kRocks && !s.ref.empty() && same_links(now, s.ref)) {
            // The new picture as a turn of the rock's first one.
            double dot = 0.0, cross = 0.0;
            for (size_t j = 0; j + 1 < now.size(); j += 2) {
                dot += double(s.ref[j]) * now[j] + double(s.ref[j + 1]) * now[j + 1];
                cross += double(s.ref[j]) * now[j + 1] - double(s.ref[j + 1]) * now[j];
            }
            const float fit = float(std::atan2(cross, dot));
            float worst = 0.0f, radius = 0.0f;
            const float c = std::cos(fit), sn = std::sin(fit);
            for (size_t j = 0; j + 1 < now.size(); j += 2) {
                const float rx = s.ref[j] * c - s.ref[j + 1] * sn, ry = s.ref[j] * sn + s.ref[j + 1] * c;
                worst = std::max(worst, std::hypot(rx - now[j], ry - now[j + 1]));
                radius = std::max(radius, std::hypot(now[j], now[j + 1]));
            }
            // The turn since the last picture, near the angle it had.
            float delta = std::remainder(fit - s.target, 2.0f * kSpinPi);
            // The game turns its rocks in 32 steps: a fit within 3 degrees of
            // a whole number of steps is that number (the pictures are
            // rounded to whole units, their fitted angles a little off).
            const float steps = std::round(delta / kSpinStep);
            if (steps != 0.0f && std::fabs(delta - steps * kSpinStep) < 0.052f) delta = steps * kSpinStep;
            // The game's pictures are turned copies rounded to whole units:
            // up to 3 units off on the big rocks.
            const bool fits = worst <= 3.0f + 0.25f * radius;
            if (steps == 0.0f && fits) {
                // Not turned: cut by the screen's edge. Its turn goes on.
                s.to = std::move(now);
                continue;
            }
            ++spin_stats_.steps;
            // A mine's piece drawn from its other end: the same outline, the
            // game's picture half a turn away. Its turn goes on.
            if (fits && kSpinPi - std::fabs(delta) < 0.61f && half_turn_alike(now)) {
                delta -= delta > 0.0f ? kSpinPi : -kSpinPi;
                for (float& v : s.ref) v = -v;
            }
            if (std::fabs(delta) < 0.61f && fits) {
                // Its pace: steps of one size, every few frames (8 or 4, the
                // game sometimes late then early: the average is kept).
                if (s.changed >= 0) {
                    const float took = std::clamp(float(s.age), 2.0f, 16.0f);
                    s.frames = s.frames <= 0.0f ? took : s.frames * 0.75f + took * 0.25f;
                }
                s.step = delta;
                s.target += delta;
                s.to = std::move(now);
                s.age = 0;
                s.changed = 1;
                ++spin_stats_.turned;
                continue;
            }
        }
        // A new picture that is not a turn: the rock starts again from it,
        // keeping its pace if it is the same rock (same lines).
        const float pace = s.player == player ? s.frames : 0.0f;
        s = Spin{};
        s.frames = pace;
        if (g.object < kRocks && !dots) s.ref = now; // the picture the rock turns from
        s.to = std::move(now);
        s.player = player;
        s.angle = 0.0f;
        s.age = 0;
        s.changed = -1; // the first picture: no step measured yet
    }
    // Each rock's shown angle runs at its steady pace, a step behind the game
    // (never more than two behind nor one ahead): no stop when the game
    // draws a picture late, then the next one early.
    for (int r = 0; r < kRocks; ++r) {
        Spin& s = spins_[size_t(r)];
        s.shown_before = s.shown;
        if (s.ref.empty() || s.changed < 0) {
            s.shown = s.shown_before = s.target;
            continue;
        }
        const float pace = s.step / std::max(2.0f, s.frames > 0.0f ? s.frames : 6.0f);
        const float lo = s.target - 2.0f * s.step, hi = s.target + s.step;
        s.shown += pace;
        if (s.step > 0.0f) s.shown = std::clamp(s.shown, lo, hi);
        else s.shown = std::clamp(s.shown, hi, lo);
    }
    // A rock missing from one or two display lists (the game late, two
    // objects at one place) keeps its turn.
    for (int r = 0; r < kSpins; ++r) {
        Spin& s = spins_[size_t(r)];
        if (seen[size_t(r)]) s.missing = 0;
        else if (++s.missing > 2 || player != s.player || !history_[0].on[size_t(r)]) s = Spin{};
    }
}

// The turning rock's line ends at `t` (0 the picture it left, 1 the new one):
// each picture turned towards the other, blended, so both ends are exact.
void AsteroidsDeluxe::spin_points(const Spin& s, float t, float* out) const {
    if (s.from.empty() || t >= 1.0f) {
        std::copy(s.to.begin(), s.to.end(), out);
        return;
    }
    const float a0 = s.angle * t, a1 = -s.angle * (1.0f - t);
    const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
    for (size_t j = 0; j + 1 < s.to.size(); j += 2) {
        const float fx = s.from[j] * c0 - s.from[j + 1] * s0, fy = s.from[j] * s0 + s.from[j + 1] * c0;
        const float tx = s.to[j] * c1 - s.to[j + 1] * s1, ty = s.to[j] * s1 + s.to[j + 1] * c1;
        out[j] = fx + (tx - fx) * t;
        out[j + 1] = fy + (ty - fy) * t;
    }
}

// Each object moved by the part of a unit the rounding lost, and with
// alpha < 1 back towards where it was one frame earlier; rocks turned
// smoothly (update_spins). Text and other groups are left as they are. A
// jump (wrapping around the screen, a new object, the other player's turn)
// is not glided.
void AsteroidsDeluxe::learn_hull() {
    if (!hull_.empty()) return;
    for (const Group& g : groups_) {
        const Places& p = history_[size_t(g.k)];
        const int quarter = p.heading / 64;
        if (g.object != kShip || (p.status[kShip] & 0x80) || g.end - g.begin < kHullLines || p.heading % 64 >= 4) continue;
        const uint32_t origin = shown_[g.begin].origin;
        const float cx = float(int(origin & 0xFFFF) - kLeftX), cy = float(kTopY - int(origin >> 16));
        for (size_t j = g.begin; j < g.begin + kHullLines; ++j)
            for (int e = 0; e < 2; ++e) {
                float x = (e ? shown_[j].x1 : shown_[j].x0) - cx, y = (e ? shown_[j].y1 : shown_[j].y0) - cy;
                for (int q = 0; q < quarter; ++q) { // clockwise, to the right (y down)
                    const float t = x;
                    x = -y;
                    y = t;
                }
                hull_.push_back(x);
                hull_.push_back(y);
            }
        return;
    }
}

// The game mirrors its pictures from one quarter turn to the next, and the
// lines go round the other way: 1 as hull_ has them, -1 mirrored, 0 neither
// (no hull seen yet, another outline).
float AsteroidsDeluxe::hull_side(const Group& g, float angle, float cx, float cy) const {
    if (hull_.empty()) return 0.0f;
    const float c = std::cos(angle), s = -std::sin(angle);
    for (const float side : {1.0f, -1.0f}) {
        bool same = true;
        for (size_t n = 0; n + 1 < hull_.size() && same; n += 2) {
            const VectorLine& l = shown_[g.begin + n / 4];
            const float x = (n & 2 ? l.x1 : l.x0) - cx, y = (n & 2 ? l.y1 : l.y0) - cy;
            const float hx = hull_[n], hy = side * hull_[n + 1];
            same = std::hypot(hx * c - hy * s - x, hx * s + hy * c - y) <= 3.0f;
        }
        if (same) return side;
    }
    return 0.0f;
}

// The heading the ship is drawn at: the one of the frame its picture was made
// from, and between that frame and the one before.
float AsteroidsDeluxe::ship_heading(const Group& g, float alpha) const {
    const Places& p = history_[size_t(g.k)];
    if (alpha >= 1.0f || g.k + 1 >= int(history_.size())) return float(p.heading);
    const Places& q = history_[size_t(g.k + 1)];
    const int step = ((p.heading - q.heading + 384) & 255) - 128;
    if (q.player != p.player || !q.on[kShip] || std::abs(step) > 8) return float(p.heading); // another ship
    return float(p.heading) - float(step) * (1.0f - alpha);
}

void AsteroidsDeluxe::group_place(const Group& g, float alpha, float& x, float& y) const {
    if (!g.exact) return; // drawn where the game drew it
    constexpr int32_t kMaxStep = 8 * 24; // farther in a frame: a jump (1/8 units)
    const Places& p = history_[size_t(g.k)];
    const size_t obj = size_t(g.object);
    x = float(p.x[obj]) / 8.0f;
    y = float(p.y[obj]) / 8.0f + 128.0f;
    if (alpha >= 1.0f || g.k + 1 >= int(history_.size())) return;
    const Places& q = history_[size_t(g.k + 1)];
    const int32_t sx = p.x[obj] - q.x[obj], sy = p.y[obj] - q.y[obj];
    if (q.player != p.player || !q.on[obj] || std::abs(sx) > kMaxStep || std::abs(sy) > kMaxStep) return;
    x = (float(q.x[obj]) + float(sx) * alpha) / 8.0f;
    y = (float(q.y[obj]) + float(sy) * alpha) / 8.0f + 128.0f;
}

const VectorList* AsteroidsDeluxe::smooth_vectors(float alpha) {
    smooth_ = shown_;
    moved_ = Moved{};
    if (!booted_) return &smooth_;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    std::vector<float> pts;
    for (const Group& g : groups_) {
        const uint32_t origin = smooth_[g.begin].origin;
        const int ox = int(origin & 0xFFFF), oy = int(origin >> 16);
        const Places& p = history_[size_t(g.k)];
        const size_t obj = size_t(g.object);
        float ex = float(ox), ey = float(oy);
        group_place(g, alpha, ex, ey);
        const float dx = ex - float(ox), dy = ey - float(oy);
        if (g.object < kRocks && !spins_[obj].ref.empty() && spins_[obj].changed >= 0 &&
            spins_[obj].ref.size() == (g.end - g.begin) * 4) {
            // The rock's first picture, turned to its shown angle.
            const Spin& s = spins_[obj];
            const float ang = s.shown_before + (s.shown - s.shown_before) * alpha;
            const float c = std::cos(ang), sn = std::sin(ang);
            const float cx = float(ox - kLeftX), cy = float(kTopY - oy);
            for (size_t j = g.begin, n = 0; j < g.end; ++j, n += 4) {
                smooth_[j].x0 = cx + s.ref[n] * c - s.ref[n + 1] * sn;
                smooth_[j].y0 = cy + s.ref[n] * sn + s.ref[n + 1] * c;
                smooth_[j].x1 = cx + s.ref[n + 2] * c - s.ref[n + 3] * sn;
                smooth_[j].y1 = cy + s.ref[n + 2] * sn + s.ref[n + 3] * c;
            }
        } else if (g.object == kShip && !(p.status[kShip] & 0x80) && g.end - g.begin >= kHullLines) {
            constexpr float kUnit = 2.0f * kSpinPi / 256.0f;
            const float heading = ship_heading(g, alpha);
            const float cx = float(ox - kLeftX), cy = float(kTopY - oy);
            moved_ = {dx, -dy, -(heading - float(p.heading / 4 * 4)) * kUnit};
            const float hc = std::cos(heading * kUnit), hs = -std::sin(heading * kUnit);
            const float c = std::cos(moved_.turn), sn = std::sin(moved_.turn);
            const float side = hull_side(g, float(p.heading / 4 * 4) * kUnit, cx, cy);
            for (size_t j = g.begin, n = 0; j < g.end; ++j, n += 4) {
                VectorLine& l = smooth_[j];
                const bool hull = side != 0.0f && n + 4 <= hull_.size();
                const float x0 = hull ? hull_[n] : l.x0 - cx, y0 = hull ? side * hull_[n + 1] : l.y0 - cy;
                const float x1 = hull ? hull_[n + 2] : l.x1 - cx, y1 = hull ? side * hull_[n + 3] : l.y1 - cy;
                const float u = hull ? hc : c, v = hull ? hs : sn;
                l.x0 = cx + x0 * u - y0 * v;
                l.y0 = cy + x0 * v + y0 * u;
                l.x1 = cx + x1 * u - y1 * v;
                l.y1 = cy + x1 * v + y1 * u;
            }
            if (moved_.turn != 0.0f) ++ships_turned_;
        } else if (g.object < kSpins && !spins_[obj].from.empty()) {
            const Spin& s = spins_[obj];
            if (s.to.size() == (g.end - g.begin) * 4) {
                const float t = std::min(1.0f, (float(s.age) + alpha) / float(s.period));
                pts.resize(s.to.size());
                spin_points(s, t, pts.data());
                const float cx = float(ox - kLeftX), cy = float(kTopY - oy);
                for (size_t j = g.begin, n = 0; j < g.end; ++j, n += 4) {
                    smooth_[j].x0 = cx + pts[n];
                    smooth_[j].y0 = cy + pts[n + 1];
                    smooth_[j].x1 = cx + pts[n + 2];
                    smooth_[j].y1 = cy + pts[n + 3];
                }
            }
        }
        if (dx != 0.0f || dy != 0.0f) {
            // DVG units (y up) to picture units (y down).
            for (size_t j = g.begin; j < g.end; ++j) {
                smooth_[j].x0 += dx;
                smooth_[j].x1 += dx;
                smooth_[j].y0 -= dy;
                smooth_[j].y1 -= dy;
            }
        }
    }
    if (explosions) draw_bursts(alpha);
    return &smooth_;
}

float AsteroidsDeluxe::object_x(int i) const {
    return float(peek(uint16_t(kXHigh + i)) * 256 + peek(uint16_t(kXLow + i))) / 8.0f;
}

// Each sound's place: the player's shots and the thrust where the ship is,
// the saucer's hum and shots where the saucer is, the explosion where the
// last object blew up (the game starts its sound as the object's status gets
// bit 7), the beat in the middle. A place is kept when its object goes.
void AsteroidsDeluxe::update_places() {
    if (!game_running()) {
        place_.fill(0.0f);
        last_status_.fill(0);
        return;
    }
    const uint8_t ship = peek(kStatus + kShip);
    if (ship != 0 && !(ship & 0x80)) place_[kFire] = place_[kThrust] = stereo_position(object_x(kShip));
    const uint8_t saucer = peek(kStatus + kSaucer);
    if (saucer != 0 && !(saucer & 0x80)) place_[kSaucerFire] = place_[kSaucerHum] = stereo_position(object_x(kSaucer));
    float sum = 0.0f;
    int n = 0;
    for (int i = 0; i <= kSaucer; ++i) {
        const uint8_t st = peek(uint16_t(kStatus + i));
        if ((st & 0x80) && !(last_status_[size_t(i)] & 0x80)) {
            sum += stereo_position(object_x(i));
            ++n;
        }
    }
    for (int i = 0; i < kObjects; ++i) last_status_[size_t(i)] = peek(uint16_t(kStatus + i));
    if (n) place_[kExplosion] = sum / float(n);
    place_[kBeat] = 0.0f;
}

AsteroidsEvents AsteroidsWatcher::update(const AsteroidsDeluxe& a) {
    AsteroidsEvents ev;
    const uint8_t ship = a.peek(AsteroidsDeluxe::kStatus + AsteroidsDeluxe::kShip);
    const uint8_t lives = uint8_t(a.lives());
    const uint8_t player = uint8_t(a.current_player());
    uint8_t shots[4];
    for (int i = 0; i < 4; ++i) shots[i] = a.peek(uint16_t(AsteroidsDeluxe::kStatus + AsteroidsDeluxe::kShipShot + i));
    if (!a.game_running()) {
        valid_ = false;
        return ev;
    }
    if (valid_ && player == player_) {
        for (int i = 0; i < 4; ++i) ev.shot = ev.shot || (shots[i] != 0 && shots_[i] == 0);
        // The ship's status gets bit 7 as it blows up, the ship count drops then.
        if ((ship & 0x80) && !(ship_ & 0x80) && ship_ != 0) {
            ev.death = true;
            const int other = a.players() == 2 ? a.peek(player ? AsteroidsDeluxe::kLives1 : AsteroidsDeluxe::kLives2) : 0;
            ev.last_life = lives == 0 && other == 0;
        }
        // A bonus ship comes while the ship flies (the count is set as a
        // game or a turn starts, with no ship yet).
        ev.extra_life = lives > lives_ && ship_ != 0 && !(ship_ & 0x80);
    }
    valid_ = true;
    ship_ = ship;
    lives_ = lives;
    player_ = player;
    std::copy(shots, shots + 4, shots_);
    return ev;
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
    if (frames <= 0 || rate <= 0 || samples_.empty()) return;
    // The frame's samples stretched over the frames asked for.
    const double step = double(samples_.size()) / frames;
    const size_t last = samples_.size() - 1;
    const bool mono = stereo_ <= 0.0f;
    const float glide = std::min(1.0f, 1.0f / (kPanGlideSeconds * float(rate)));
    for (int j = 0; j < frames; ++j) {
        const double pos = (j + 0.5) * step - 0.5;
        const long i1 = std::clamp(long(std::floor(pos)), -1L, long(last));
        const float f = float(std::clamp(pos - double(i1), 0.0, 1.0));
        // Before the frame's first sample: the last ones of the frame before.
        auto sample = [&](long k) -> const Sample& {
            if (k < 0) return prev_ok_ ? prev_[size_t(std::max(0L, 2 + k))] : samples_[0];
            return samples_[size_t(std::min(k, long(last)))];
        };
        const Sample& s0 = sample(i1 - 1);
        const Sample& a = sample(i1);
        const Sample& b = sample(i1 + 1);
        const Sample& s3 = sample(i1 + 2);
        // Catmull-Rom between the board's samples: a straight line between
        // them dulled the top octave by 1 to 1.5 dB (measured against MAME).
        auto at = [&](auto field) {
            const float y0 = field(s0), y1 = field(a), y2 = field(b), y3 = field(s3);
            return y1 + 0.5f * f *
                            (y2 - y0 + f * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + f * (3.0f * (y1 - y2) + y3 - y0)));
        };
        const float pk = at([](const Sample& x) { return x.pokey; });
        dc_ += (pk - dc_) * 0.0005f; // the resting level drifts out (a coupling capacitor)
        const float thrust = at([](const Sample& x) { return x.thrust; }) * kAnalogGain * kMasterGain;
        const float boom = at([](const Sample& x) { return x.explosion; }) * kAnalogGain * kMasterGain;
        float ch[4];
        for (int c = 0; c < 4; ++c) {
            const float v = at([c](const Sample& x) { return x.ch[c]; });
            ch_dc_[size_t(c)] += (v - ch_dc_[size_t(c)]) * 0.0005f;
            ch[c] = (v - ch_dc_[size_t(c)]) * kPokeyGain * kMasterGain;
        }
        if (mono) { // as the board
            const float v = (dc_ - pk) * kPokeyGain * kMasterGain + thrust + boom;
            out[2 * j] += v;
            out[2 * j + 1] += v;
            continue;
        }
        // The channels alone add up a little louder than the chip's real
        // output stage (its resistors do not add linearly): scaled to the
        // real level, followed over 20 ms.
        const float real = dc_ - pk, alone = ch[0] + ch[1] + ch[2] + ch[3];
        const float follow = std::min(1.0f, 1.0f / (0.02f * float(rate)));
        env_real_ += (std::fabs(real * kPokeyGain * kMasterGain) - env_real_) * follow;
        env_alone_ += (std::fabs(alone) - env_alone_) * follow;
        const float level = env_alone_ > 1e-6f ? std::clamp(env_real_ / env_alone_, 0.5f, 1.5f) : 1.0f;
        // Each source at its place, with constant power; a move glides.
        const float src[kSources] = {ch[0] * level, ch[1] * level, ch[2] * level, ch[3] * level, thrust, boom};
        float left = 0.0f, right = 0.0f;
        for (int k = 0; k < kSources; ++k) {
            pan_[size_t(k)] += (place_[size_t(k)] - pan_[size_t(k)]) * glide;
            float g[2];
            pan_gains(pan_[size_t(k)] * stereo_, g);
            left += src[k] * g[0];
            right += src[k] * g[1];
        }
        out[2 * j] += left;
        out[2 * j + 1] += right;
    }
}

// ---------------------------------------------------------------- RAM facts

namespace {
int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
} // namespace

bool AsteroidsDeluxe::game_running() const { return booted_ && peek(kPlayers) != 0; }
bool AsteroidsDeluxe::shield_on() const {
    const uint8_t ship = peek(kStatus + kShip);
    return game_running() && ship != 0 && !(ship & 0x80) && (peek(kShieldState) & 0x80);
}

float AsteroidsDeluxe::shield_energy() const {
    return game_running() ? float(peek(kShieldEnergy)) / 255.0f : 0.0f;
}

void AsteroidsDeluxe::add_shield_halo(VectorList& lines, double seconds) const {
    if (!shield_on()) return;
    // The shield: the ship's first 8 lines, an octagon, all its corners at
    // one distance (about 15 units) from its centre.
    size_t i = 0;
    while (i < lines.size()) {
        size_t end = i;
        while (end < lines.size() && lines[end].origin == lines[i].origin) ++end;
        if (end - i >= 8) {
            float cx = 0.0f, cy = 0.0f;
            for (size_t j = i; j < i + 8; ++j) cx += lines[j].x0, cy += lines[j].y0;
            cx /= 8.0f;
            cy /= 8.0f;
            float lo = 1e9f, hi = 0.0f;
            bool joined = true;
            for (size_t j = i; j < i + 8; ++j) {
                const float d = std::hypot(lines[j].x0 - cx, lines[j].y0 - cy);
                lo = std::min(lo, d);
                hi = std::max(hi, d);
                const VectorLine& n = lines[j + 1 < i + 8 ? j + 1 : i];
                joined = joined && std::fabs(lines[j].x1 - n.x0) < 0.5f && std::fabs(lines[j].y1 - n.y0) < 0.5f;
            }
            if (joined && lo > 11.0f && hi < 20.0f && hi - lo < 1.5f) {
                const float r = (lo + hi) / 2.0f;
                constexpr float kTau = 6.2831853f;
                const float pulse = 0.5f + 0.5f * std::sin(float(std::fmod(seconds * 1.6, 1.0)) * kTau);
                const uint32_t origin = lines[i].origin;
                auto ring = [&](float radius, float intensity) {
                    // Arcs a little short of each other: the beam's overlap
                    // at their joins would light beads along the ring.
                    constexpr int kSides = 32;
                    const float trim = 0.45f / radius;
                    for (int k = 0; k < kSides; ++k) {
                        const float a0 = kTau * float(k) / kSides + trim, a1 = kTau * float(k + 1) / kSides - trim;
                        lines.push_back({cx + radius * std::cos(a0), cy + radius * std::sin(a0), cx + radius * std::cos(a1),
                                         cy + radius * std::sin(a1), intensity, 0xFFFFFF, origin});
                        paint(lines.back(), 0x8FD8FFu);
                    }
                };
                ring(r + 2.5f, 0.30f + 0.25f * pulse);
                ring(r + 5.0f + 2.0f * pulse, 0.08f + 0.20f * pulse);
                return;
            }
        }
        i = end;
    }
}

int AsteroidsDeluxe::credits() const { return booted_ ? std::min<int>(peek(kCredits), 99) : 0; }
int AsteroidsDeluxe::players() const { return peek(kPlayers) == 2 ? 2 : 1; }
int AsteroidsDeluxe::current_player() const { return (latch_ & 0x10) ? 1 : 0; }

int AsteroidsDeluxe::score(int player) const {
    if (!booted_) return 0;
    const uint16_t a = player ? kScore2 : kScore1;
    return bcd(peek(uint16_t(a + 2))) * 10000 + bcd(peek(uint16_t(a + 1))) * 100 + bcd(peek(a));
}

int AsteroidsDeluxe::lives() const { return booted_ ? peek(current_player() ? kLives2 : kLives1) : 0; }

std::vector<ScoreEntry> AsteroidsDeluxe::import_nvram(const std::vector<uint8_t>& d) const {
    std::vector<ScoreEntry> out;
    if (d.size() != earom_.size()) return out;
    for (int i = 0; i + kEaromEntry <= int(d.size()); i += kEaromEntry) {
        const uint8_t* e = &d[size_t(i)];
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

void AsteroidsDeluxe::set_score_list(const std::vector<ScoreEntry>& list) {
    table_.fill(0);
    const auto to_bcd = [](int v) { return uint8_t((v / 10) << 4 | (v % 10)); };
    for (size_t e = 0; e < list.size() && e < 10; ++e) {
        const int v = std::clamp(list[e].score, 0, 999999);
        table_[e * 3] = to_bcd(v % 100);
        table_[e * 3 + 1] = to_bcd(v / 100 % 100);
        table_[e * 3 + 2] = to_bcd(v / 10000);
        for (size_t k = 0; k < 3 && k < list[e].initials.size(); ++k) {
            // "---" (a record from before the table) and the rest: spaces.
            const char c = list[e].initials[k];
            table_[30 + e * 3 + k] = (c >= 'A' && c <= 'Z') ? uint8_t(0x0B + c - 'A') : (c >= '0' && c <= '9') ? uint8_t(1 + c - '0') : 0;
        }
    }
    if (booted_) hold_table();
}

void AsteroidsDeluxe::hold_table() {
    // While the game looks whether its players enter the table (from the
    // moment it sets bit 7 of the players' count to the moment it clears
    // it, within one pass of its main loop), every entry is 999999: no
    // score beats one, the game asks for no initials (verified on rev 3).
    // The rest of the time, the application's list, which the attract mode
    // and the top of the screen show.
    const bool checking = (peek(kPlayers) & 0x80) != 0;
    for (int i = 0; i < 30; ++i) {
        poke(uint16_t(kTableScores + i), checking ? 0x99 : table_[size_t(i)]);
        poke(uint16_t(kTableInitials + i), table_[size_t(30 + i)]);
    }
    // No player in the table: the game goes on without asking for initials
    // (the application asks).
    poke(kTableRank, 0xFF);
    poke(kTableRank + 1, 0xFF);
}

int AsteroidsDeluxe::high_score() const {
    return bcd(table_[2]) * 10000 + bcd(table_[1]) * 100 + bcd(table_[0]);
}

// The application gives its whole list (set_score_list).
void AsteroidsDeluxe::set_high_score(int) {}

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

bool AsteroidsDeluxe::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const AsteroidsDeluxe*>(&other);
    if (o) *this = *o;
    return o != nullptr;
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
    prev_ok_ = false;
    // The picture: the display list as the memory holds it. Drawing it again
    // must not change when the DVG halts: the game reads that (VG HALT), so
    // the saved time is kept, as Lunar Lander does.
    const uint64_t done = dvg_done_;
    dvg_go();
    dvg_done_ = done;
    booted_ = frames_ >= 3; // a state saved during the RAM test
    spins_.fill(Spin{});
    looks_.fill(RockLook{});
    clear_bursts();
    // Which lines are which object: the picture shows the places of the frame
    // before, a step of each object's speed back.
    history_.fill(Places{});
    keep_positions();
    Places& before = history_[1] = history_[0];
    for (int i = 0; i < kObjects; ++i) {
        before.x[size_t(i)] = (before.x[size_t(i)] - int8_t(peek(uint16_t(kXSpeed + i)))) & 0x1FFF;
        const int y = before.y[size_t(i)] - int8_t(peek(uint16_t(kYSpeed + i)));
        before.y[size_t(i)] = y < 0 ? y + 0x1800 : y >= 0x1800 ? y - 0x1800 : y;
    }
    match_groups();
    update_looks();
    return true;
}

void AsteroidsDeluxe::set_text_language(int lang) {
    Board::set_text_language(lang);
    const uint8_t v = lang == GlDe ? 1 : lang == GlFr ? 2 : lang == GlEs ? 3 : 0;
    dsw1 = uint8_t((dsw1 & ~0x03) | v);
    correct_texts();
}

void AsteroidsDeluxe::set_corrected(bool on) {
    corrected_ = on;
    correct_texts();
}

// The program's texts: words of three 5-bit letters (blank 1, A 5), the last
// one with bit 0 set or ended by a 0 letter. Each language's messages start
// with their offsets. Done only where the ROM has the texts known here.
void AsteroidsDeluxe::correct_texts() {
    struct Fix {
        int lang;
        uint16_t at;
        std::array<uint8_t, 6> was, now;
        int size;
    };
    static constexpr Fix kFixes[] = {
        // "BONUS AT", the same for every language: its last word.
        {GlFr, 0x72AC, {0x2E, 0x03}, {0x28, 0x43}, 2}, // "A  "
        {GlEs, 0x72AC, {0x2E, 0x03}, {0x28, 0x43}, 2},
        {GlDe, 0x72AC, {0x2E, 0x03}, {0x32, 0x5B}, 2}, // "BEI"
        // "JOUER " (to play) for the player's name: "JOUEUR " needs a word
        // more, found in "2 JEUX MINIMUM", a coin setting never used here.
        {GlFr, 0x742E, {0x20, 0x5C, 0x4E, 0x78, 0x0C, 0x5A}, {0x74, 0xF2, 0x4E, 0x6C, 0x08, 0x00}, 6},
        {GlFr, 0x737E, {0x17}, {0xB1}, 1}, // its offset, from 737D
    };
    static constexpr uint8_t kJouer[] = {0x74, 0xF2, 0x4D, 0x83}; // at 7394
    static constexpr uint8_t kBonus[] = {0x34, 0xE4, 0xCD, 0xC2}; // at 72A8
    if (!std::equal(std::begin(kJouer), std::end(kJouer), rom_.begin() + 0x7394) ||
        !std::equal(std::begin(kBonus), std::end(kBonus), rom_.begin() + 0x72A8))
        return;
    // Back to the ROM's own first, then this language's.
    for (const Fix& f : kFixes)
        if (std::equal(f.now.begin(), f.now.begin() + f.size, rom_.begin() + f.at))
            std::copy_n(f.was.begin(), f.size, rom_.begin() + f.at);
    for (const Fix& f : kFixes)
        if (corrected_ && f.lang == text_language_ && std::equal(f.was.begin(), f.was.begin() + f.size, rom_.begin() + f.at))
            std::copy_n(f.now.begin(), f.size, rom_.begin() + f.at);
}

} // namespace ae
