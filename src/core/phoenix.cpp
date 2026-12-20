#include "core/phoenix.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using P = Phoenix;
    static const std::vector<RomSet> sets = {
        {"phoenix",
         {
             {"ic45", P::kProgram + 0x0000, 0x800, "fc3cef299bf03bf0586c4047c6b96ca666846220"},
             {"ic46", P::kProgram + 0x0800, 0x800, "6f3019a074e73ff50ceb92f655fcf15659f34919"},
             {"ic47", P::kProgram + 0x1000, 0x800, "6e69f8f0d537fe89140cd95d2398531d7e93d102"},
             {"ic48", P::kProgram + 0x1800, 0x800, "49bcf55a5721cfcc02c3b811a4b601e35ea576db"},
             {"h5-ic49.5a", P::kProgram + 0x2000, 0x800, "b35142a91b6b7fdf7535202671793393c9f4685f"},
             {"h6-ic50.6a", P::kProgram + 0x2800, 0x800, "0402e5241d99759d804291998efd43f37ce99917"},
             {"h7-ic51.7a", P::kProgram + 0x3000, 0x800, "849bf8273317cc869bdd67e50c68399ee8ece81d"},
             {"h8-ic52.8a", P::kProgram + 0x3800, 0x800, "e4164f85ec12d4d9bcbffba27ab1f51b3599f6d0"},
             {"ic23.3d", P::kBgTiles + 0x000, 0x800, "e7ff5fc371664af44785c079e92eeb2d8530187b"},
             {"ic24.4d", P::kBgTiles + 0x800, 0x800, "71aec70a8e096ed1f0c2297b3ae7dca1b8ecc38d"},
             {"b1-ic39.3b", P::kFgTiles + 0x000, 0x800, "d772358505b973b10da840d204afb210c0c746ec"},
             {"b2-ic40.4b", P::kFgTiles + 0x800, 0x800, "af9243ee23377b632b9b7d0b84d341d06bf22480"},
             {"mmi6301.ic40", P::kProms + 0x000, 0x100, "57411be4c1d89677f7919ae295446da90612c8a8"},
             {"mmi6301.ic41", P::kProms + 0x100, 0x100, "e2184dd495ed579f10b6da0b78379e02d7a6229f"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x31584850; // "PHX1"

class Writer {
public:
    explicit Writer(std::vector<uint8_t>& out) : out_(out) {}
    void u8(uint8_t v) { out_.push_back(v); }
    void u16(uint16_t v) {
        u8(uint8_t(v));
        u8(uint8_t(v >> 8));
    }
    void u32(uint32_t v) {
        u16(uint16_t(v));
        u16(uint16_t(v >> 16));
    }
    void u64(uint64_t v) {
        u32(uint32_t(v));
        u32(uint32_t(v >> 32));
    }
    void bytes(const uint8_t* p, size_t n) { out_.insert(out_.end(), p, p + n); }

private:
    std::vector<uint8_t>& out_;
};

class Reader {
public:
    Reader(const uint8_t* p, const uint8_t* end) : p_(p), end_(end) {}
    bool u8(uint8_t& v) {
        if (p_ == end_) return false;
        v = *p_++;
        return true;
    }
    bool u16(uint16_t& v) {
        uint8_t a = 0, b = 0;
        if (!u8(a) || !u8(b)) return false;
        v = uint16_t(a | b << 8);
        return true;
    }
    bool u32(uint32_t& v) {
        uint16_t a = 0, b = 0;
        if (!u16(a) || !u16(b)) return false;
        v = uint32_t(a) | uint32_t(b) << 16;
        return true;
    }
    bool u64(uint64_t& v) {
        uint32_t a = 0, b = 0;
        if (!u32(a) || !u32(b)) return false;
        v = uint64_t(a) | uint64_t(b) << 32;
        return true;
    }
    bool bytes(uint8_t* dst, size_t n) {
        if (size_t(end_ - p_) < n) return false;
        std::memcpy(dst, p_, n);
        p_ += n;
        return true;
    }
    const uint8_t*& pos() { return p_; }
    const uint8_t* end() const { return end_; }
    bool at_end() const { return p_ == end_; }

private:
    const uint8_t* p_;
    const uint8_t* end_;
};

} // namespace

const GameInfo Phoenix::kInfo = [] {
    GameInfo g{"phoenix", "Phoenix", "Amstar", 1980, kScreenWidth, kScreenHeight, kRefreshHz, false, 3, 999999};
    g.skip_thrust = true; // fire and shield
    return g;
}();

Phoenix::Phoenix()
    : cpu_(I8080::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [](uint8_t) { return uint8_t(0xFF); },
          [](uint8_t, uint8_t) {},
      }),
      rom_(kImageSize, 0) {
    cpu_.i8085 = true;
    picture_.assign(size_t(kNativeWidth) * kNativeHeight, 0xFF000000u);
    build_palette();
}

RomLoadResult Phoenix::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Phoenix::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    build_palette();
    reset();
}

void Phoenix::reset() {
    cpu_.reset();
    for (auto& p : vram_) p.fill(0);
    page_ = palette_bank_ = 0;
    scroll_ = 0;
    latch_a_ = latch_b_ = 0;
    // Power on: the beam at the top of the picture, 48 lines after the
    // vertical blank began (the first frame is short).
    t_ = int64_t(kLines - kVisibleLines) * kCyclesPerLine;
    frames_ = 0;
    booted_ = false;
    std::fill(picture_.begin(), picture_.end(), 0xFF000000u);
    sound_writes_.clear();
    snd_a_ = snd_b_ = 0;
    snd_.reset();
    effect_step_ = noise_step_ = melody_step_ = 0.0;
    last_[0] = last_[1] = last_[2] = 0.0;
    dc_ = 0.0;
}

// The palette PROMs give two bits per gun (the low PROM through 270 ohms,
// the high one straight), with 100 ohm pull-ups and 270 ohm pull-downs to an
// open collector output; MAME then normalises the brightness to 0-255.
void Phoenix::build_palette() {
    const uint8_t* prom = rom_.data() + kProms;
    auto level = [](int bits) {
        // MAME compute_res_net: R0 270 ohms (bit 0), R1 1 ohm (bit 1), open
        // collector (a low input pulls to 0.05 V), 100 ohms to 5 V, 270 to ground.
        const double r[2] = {270.0, 1.0};
        double total = 1.0 / 100.0 + 1.0 / 270.0, v = 5.0 / 100.0;
        for (int i = 0; i < 2; ++i)
            if (!(bits >> i & 1)) {
                total += 1.0 / r[i];
                v += 0.05 / r[i];
            }
        return int(v / total * 255.0 / 5.0 + 0.4);
    };
    int rgb[256][3];
    for (int i = 0; i < 256; ++i) {
        const int lo = prom[i] & 0x0F, hi = prom[0x100 + i] & 0x0F;
        const int r = (lo & 1) | ((hi << 1) & 2);
        const int g = ((lo >> 2) & 1) | ((hi >> 1) & 2);
        const int b = ((lo >> 1) & 1) | (hi & 2);
        rgb[i][0] = level(r);
        rgb[i][1] = level(g);
        rgb[i][2] = level(b);
    }
    // Pens in the board's order: bitswap<7>(i, 6, 5, 1, 0, 4, 3, 2) picks the PROM entry.
    int pens[256][3];
    for (int i = 0; i < 256; ++i) {
        const int col = (i & 0x60) | ((i & 0x03) << 3) | ((i >> 2) & 0x07);
        for (int k = 0; k < 3; ++k) pens[i][k] = rgb[col][k];
    }
    // MAME's palette normalize_range(0, 255): brightness spread from 0 to 255.
    int32_t ymin = 1000 * 255, ymax = 0;
    for (const auto& p : pens) {
        const int32_t y = 299 * p[0] + 587 * p[1] + 114 * p[2];
        ymin = std::min(ymin, y);
        ymax = std::max(ymax, y);
    }
    auto clamp = [](int32_t v) { return uint32_t(std::clamp(v, 0, 255)); };
    for (int i = 0; i < 256; ++i) {
        const int32_t y = 299 * pens[i][0] + 587 * pens[i][1] + 114 * pens[i][2];
        if (ymax == ymin) {
            palette_[size_t(i)] = 0xFF000000u;
            continue;
        }
        const int32_t u = (pens[i][2] - y / 1000) * 492 / 1000;
        const int32_t v = (pens[i][0] - y / 1000) * 877 / 1000;
        const int32_t target = 0 + ((y - ymin) * (255 - 0 + 1)) / (ymax - ymin);
        const uint32_t r = clamp(target + 1140 * v / 1000);
        const uint32_t g = clamp(target - 395 * u / 1000 - 581 * v / 1000);
        const uint32_t b = clamp(target + 2032 * u / 1000);
        palette_[size_t(i)] = 0xFF000000u | r << 16 | g << 8 | b;
    }
}

// ---------------------------------------------------------------- memory

uint8_t Phoenix::peek(uint16_t addr) const {
    if (addr < 0x4000) return rom_[addr];
    if (addr < 0x5000) return vram_[size_t(page_)][addr & 0xFFF];
    return 0xFF;
}

void Phoenix::poke(uint16_t addr, uint8_t v) {
    if (addr >= 0x4000 && addr < 0x5000) vram_[size_t(page_)][addr & 0xFFF] = v;
}

int Phoenix::vpos() const {
    const int line = int(std::clamp<int64_t>(t_, 0, kCyclesPerFrame - 1) / kCyclesPerLine);
    return (kVisibleLines + line) % kLines; // the frame starts as the vertical blank does
}

uint8_t Phoenix::in0() const {
    uint8_t v = 0xFF;
    if (inputs.coin) v &= uint8_t(~0x01);
    if (inputs.start1) v &= uint8_t(~0x02);
    if (inputs.start2) v &= uint8_t(~0x04);
    // The player's controls (upright: the same for both players).
    if (inputs.p1_fire || inputs.p2_fire) v &= uint8_t(~0x10);
    if (inputs.p1_right || inputs.p2_right) v &= uint8_t(~0x20);
    if (inputs.p1_left || inputs.p2_left) v &= uint8_t(~0x40);
    if (inputs.p1_button3 || inputs.p2_button3) v &= uint8_t(~0x80);
    return v;
}

uint8_t Phoenix::read(uint16_t addr) {
    if (addr < 0x5000) return peek(addr);
    if (addr >= 0x7000 && addr < 0x7400) return in0();
    if (addr >= 0x7800 && addr < 0x7C00) return uint8_t((dsw & 0x7F) | (vpos() >= kVisibleLines ? 0x80 : 0));
    return 0xFF;
}

void Phoenix::write(uint16_t addr, uint8_t v) {
    if (addr < 0x4000) return;
    if (addr < 0x5000) {
        vram_[size_t(page_)][addr & 0xFFF] = v;
    } else if (addr < 0x5400) {
        page_ = v & 1;
        palette_bank_ = (v >> 1) & 1;
    } else if (addr >= 0x5800 && addr < 0x5C00) {
        scroll_ = v;
    } else if (addr >= 0x6000 && addr < 0x6400) {
        latch_a_ = v;
        sound_writes_.push_back({int(std::clamp<int64_t>(t_, 0, kCyclesPerFrame)), 0, v});
    } else if (addr >= 0x6800 && addr < 0x6C00) {
        latch_b_ = v;
        sound_writes_.push_back({int(std::clamp<int64_t>(t_, 0, kCyclesPerFrame)), 1, v});
    }
}

// ------------------------------------------------------------------ frame

void Phoenix::run_frame() {
    snd_a_ = latch_a_;
    snd_b_ = latch_b_;
    sound_writes_.clear();
    // No interrupt: the program waits for the blank on DSW bit 7.
    while (t_ < kCyclesPerFrame) t_ += cpu_.step();
    t_ -= kCyclesPerFrame;
    ++frames_;
    // The boot is short: the attract mode's set up (0x38C) is done by the
    // sixth frame.
    if (!booted_ && (vram_[0][kBooted] != 0 || frames_ >= 60)) booted_ = true;
}

void Phoenix::render_native(uint32_t* out) const {
    const auto& ram = vram_[size_t(page_)];
    const uint8_t* bg_gfx = rom_.data() + kBgTiles;
    const uint8_t* fg_gfx = rom_.data() + kFgTiles;
    const int bank = palette_bank_ << 6;
    // "COIN 00" (second line, centre): the launcher inserts the coins.
    const bool hide_coins = hide_credit_text && ram[size_t(kCoinRow * 32 + 2)] == 0x03 &&
                            ram[size_t((kCoinRow - 1) * 32 + 2)] == 0x0F && ram[size_t((kCoinRow - 2) * 32 + 2)] == 0x09 &&
                            ram[size_t((kCoinRow - 3) * 32 + 2)] == 0x0E;
    for (int y = 0; y < kNativeHeight; ++y) {
        const int row = y >> 3, line = y & 7;
        for (int x = 0; x < kNativeWidth; ++x) {
            // Foreground first: pen 0 lets the background through.
            uint8_t fcode = ram[size_t(row * 32 + (x >> 3))];
            if (hide_coins && (x >> 3) == 2 && row <= kCoinRow && row > kCoinRow - 6) fcode = 0;
            const int fbit = x & 7;
            const int fp = ((fg_gfx[0x800 + fcode * 8 + line] >> fbit) & 1) << 1 | ((fg_gfx[fcode * 8 + line] >> fbit) & 1);
            int pen;
            if (fp) {
                pen = bank | 0x20 | (fcode >> 5) << 2 | fp;
            } else {
                const int bx = (x + scroll_) & 0xFF;
                const uint8_t bcode = ram[size_t(0x800 + row * 32 + (bx >> 3))];
                const int bbit = bx & 7;
                const int bp =
                    ((bg_gfx[0x800 + bcode * 8 + line] >> bbit) & 1) << 1 | ((bg_gfx[bcode * 8 + line] >> bbit) & 1);
                pen = bank | (bcode >> 5) << 2 | bp;
            }
            out[size_t(y) * kNativeWidth + size_t(x)] = palette_[size_t(pen)];
        }
    }
}

void Phoenix::render_rgb(uint32_t* out) const {
    // The video RAM as the frame ended (the CPU has not run since).
    render_native(picture_.data());
    // Upright: the monitor is turned a quarter (MAME ROT90: the board's left
    // edge at the top).
    for (int uy = 0; uy < kScreenHeight; ++uy)
        for (int ux = 0; ux < kScreenWidth; ++ux)
            out[size_t(uy) * kScreenWidth + size_t(ux)] =
                picture_[size_t(kNativeHeight - 1 - ux) * kNativeWidth + size_t(uy)];
}

// ------------------------------------------------------------------ sound

// Each part of the board runs at its own rate, replaying the frame's writes
// at their cycle; an output sample averages the samples it covers.
void Phoenix::mix_sound(float* out, int frames, int rate) {
    if (frames <= 0 || rate <= 0) return;
    snd_.effects_write(0, snd_a_);
    snd_.effects_write(1, snd_b_);
    snd_.noise_write(snd_a_);
    snd_.melody_write(snd_b_);
    struct Part {
        double rate;
        double* step;
        size_t next = 0;
        int done = 0;
        int total = 0;
    };
    Part parts[3] = {{double(PhoenixSound::kEffectRate), &effect_step_},
                     {double(PhoenixSound::kNoiseRate), &noise_step_},
                     {double(PhoenixSound::kMelodyRate), &melody_step_}};
    for (Part& p : parts) p.total = std::max(1, int(std::lround(p.rate / kRefreshHz)));
    auto apply = [&](int part, const SoundWrite& w) {
        if (part == 0) snd_.effects_write(w.latch, w.value);
        else if (part == 1) {
            if (w.latch == 0) snd_.noise_write(w.value);
        } else if (w.latch == 1) {
            snd_.melody_write(w.value);
        }
    };
    const double dc_k = 1.0 - std::exp(-2.0 * 3.14159265358979 * 5.0 / rate);
    for (int j = 0; j < frames; ++j) {
        double mix = 0.0;
        for (int k = 0; k < 3; ++k) {
            Part& p = parts[k];
            *p.step += p.rate / rate;
            const int n = int(*p.step);
            *p.step -= n;
            if (n == 0) {
                // Upsampled (the melody): hold the last sample.
                continue;
            }
            double sum = 0.0;
            for (int i = 0; i < n; ++i, ++p.done) {
                const int cyc = int(int64_t(p.done) * kCyclesPerFrame / p.total);
                while (p.next < sound_writes_.size() && sound_writes_[p.next].cycle <= cyc) apply(k, sound_writes_[p.next++]);
                sum += k == 0 ? snd_.effects_step() : k == 1 ? snd_.noise_step() : snd_.melody_step();
            }
            const double v = sum / n * (k == 0 ? PhoenixSound::kEffectMix : k == 1 ? PhoenixSound::kNoiseMix
                                                                                  : PhoenixSound::kMelodyMix);
            last_[k] = v;
        }
        for (double v : last_) mix += v;
        // The amplifier's coupling capacitor (MAME has none: the noise and
        // the melody, one sided, would else shift the speaker's centre).
        dc_ += (mix - dc_) * dc_k;
        const float s = float((mix - dc_) * kSoundGain);
        out[2 * j] += s;
        out[2 * j + 1] += s;
    }
    // Keep the latches for a later call within the same frame.
    for (int k = 0; k < 3; ++k)
        while (parts[k].next < sound_writes_.size()) apply(k, sound_writes_[parts[k].next++]);
}

// ------------------------------------------------------------- RAM facts

namespace {

int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

int bcd3(const std::array<uint8_t, 0x1000>& ram, int at) {
    return bcd(ram[size_t(at)]) * 10000 + bcd(ram[size_t(at + 1)]) * 100 + bcd(ram[size_t(at + 2)]);
}

} // namespace

// Each page holds the work RAM too (0x380 on): page 0 is player 1's and
// keeps the shared values (credits, players, record), page 1 player 2's. The
// program shows the page of the player up (and page 1 for a few frames as
// a game starts, to set it up). Each player's score is live in their own
// page, where the other's copy waits for the turn to end.
bool Phoenix::game_running() const { return booted_ && vram_[0][kPlayers] != 0; }
int Phoenix::credits() const { return bcd(vram_[0][kCredits]); }
int Phoenix::players() const { return std::clamp<int>(vram_[0][kPlayers], 1, 2); }
int Phoenix::current_player() const { return players() == 2 ? page_ : 0; }
int Phoenix::score(int player) const {
    if (player == 0) return bcd3(vram_[0], kScore1);
    return players() == 2 ? bcd3(vram_[1], kScore2) : 0;
}
int Phoenix::lives() const { return vram_[size_t(current_player())][kLives]; }
int Phoenix::high_score() const { return bcd3(vram_[0], kHiScore); }

void Phoenix::set_high_score(int score) {
    score = std::clamp(score, 0, 999999);
    const uint8_t b[3] = {uint8_t((score / 100000) << 4 | (score / 10000) % 10),
                          uint8_t(((score / 1000) % 10) << 4 | (score / 100) % 10),
                          uint8_t(((score / 10) % 10) << 4 | score % 10)};
    for (auto& ram : vram_) {
        for (int k = 0; k < 3; ++k) ram[size_t(kHiScore + k)] = b[k];
        // The game prints the record only when a game starts: print it now
        // where its six digits are (top line, after "HI-SCORE").
        for (int d = 0; d < 6; ++d) {
            uint8_t& tile = ram[size_t((kHiScoreRow - d) * 32 + 1)];
            const int digit = (b[d / 2] >> ((d & 1) ? 0 : 4)) & 0x0F;
            if (tile >= kDigit0 && tile <= kDigit0 + 9) tile = uint8_t(kDigit0 + digit);
        }
    }
}

// ------------------------------------------------------------------ state

std::vector<uint8_t> Phoenix::save_state() const {
    std::vector<uint8_t> out;
    Writer w(out);
    w.u32(kStateMagic);
    w.u8(cpu_.a); w.u8(cpu_.b); w.u8(cpu_.c); w.u8(cpu_.d); w.u8(cpu_.e); w.u8(cpu_.h); w.u8(cpu_.l);
    w.u16(cpu_.sp); w.u16(cpu_.pc); w.u8(cpu_.flags());
    w.u8(uint8_t((cpu_.inte ? 1 : 0) | (cpu_.halted ? 2 : 0) | (cpu_.ei_pending() ? 4 : 0)));
    w.u8(cpu_.im);
    w.u64(cpu_.cycles);
    for (const auto& p : vram_) w.bytes(p.data(), p.size());
    w.u8(uint8_t(page_)); w.u8(uint8_t(palette_bank_)); w.u8(scroll_); w.u8(latch_a_); w.u8(latch_b_);
    w.u32(uint32_t(int32_t(t_)));
    w.u64(frames_);
    w.u8(booted_ ? 1 : 0);
    snd_.save(out);
    return out;
}

bool Phoenix::load_state(const std::vector<uint8_t>& data) {
    Reader r(data.data(), data.data() + data.size());
    uint32_t magic = 0;
    if (!r.u32(magic) || magic != kStateMagic) return false;
    I8080 cpu = cpu_;
    uint8_t f = 0, misc = 0;
    bool ok = r.u8(cpu.a) && r.u8(cpu.b) && r.u8(cpu.c) && r.u8(cpu.d) && r.u8(cpu.e) && r.u8(cpu.h) && r.u8(cpu.l) &&
              r.u16(cpu.sp) && r.u16(cpu.pc) && r.u8(f) && r.u8(misc) && r.u8(cpu.im) && r.u64(cpu.cycles);
    std::array<std::array<uint8_t, 0x1000>, 2> vram{};
    for (auto& p : vram) ok = ok && r.bytes(p.data(), p.size());
    uint8_t page = 0, bank = 0, scroll = 0, la = 0, lb = 0, booted = 0;
    uint32_t t = 0;
    uint64_t frames = 0;
    ok = ok && r.u8(page) && r.u8(bank) && r.u8(scroll) && r.u8(la) && r.u8(lb) && r.u32(t) && r.u64(frames) &&
         r.u8(booted);
    if (!ok || page > 1 || bank > 1 || int32_t(t) < 0 || int32_t(t) > kCyclesPerFrame) return false;
    PhoenixSound snd = snd_;
    if (!snd.load(r.pos(), r.end()) || !r.at_end()) return false;
    cpu.set_flags(f);
    cpu.inte = misc & 1;
    cpu.halted = misc & 2;
    cpu.set_ei_pending(misc & 4);
    cpu_ = cpu;
    vram_ = vram;
    page_ = page;
    palette_bank_ = bank;
    scroll_ = scroll;
    latch_a_ = la;
    latch_b_ = lb;
    t_ = int32_t(t);
    frames_ = frames;
    booted_ = booted != 0;
    snd_ = snd;
    sound_writes_.clear();
    snd_a_ = latch_a_;
    snd_b_ = latch_b_;
    return true;
}

} // namespace ae
