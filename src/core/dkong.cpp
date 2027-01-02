#include "core/dkong.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using K = DonkeyKong;
    static const std::vector<RomSet> sets = {
        {"dkong",
         {
             {"c_5et_g.bin", K::kProgram + 0x0000, 0x1000, "d76ebecfea1af098d843ee7e578e480cd658ac1a"},
             {"c_5ct_g.bin", K::kProgram + 0x1000, 0x1000, "acb11a8fbdbb3ab46068385fe465f681e3c824bd"},
             {"c_5bt_g.bin", K::kProgram + 0x2000, 0x1000, "c7966261f3a1d3296927e0b6ee1c58039fc53c1f"},
             {"c_5at_g.bin", K::kProgram + 0x3000, 0x1000, "3fe3599f6fa7c496f782053ddf7bacb453d197c4"},
             {"s_3i_b.bin", K::kSoundProgram, 0x800, "144d24464c1f9f01894eb12f846952290e6e32ef"},
             {"s_3j_b.bin", K::kTunes, 0x800, "6c82b57637c0212a580591397e6a5a1718f19fd2"},
             {"v_5h_b.bin", K::kTiles + 0x000, 0x800, "a57ff5a231c45252a63b354137c920a1379b70a3"},
             {"v_3pt.bin", K::kTiles + 0x800, 0x800, "976eb1e18c74018193a35aa86cff482ebfc5cc4e"},
             {"l_4m_b.bin", K::kSprites + 0x0000, 0x800, "793dba9bf5a5fe76328acdfb90815c243d2a65f1"},
             {"l_4n_b.bin", K::kSprites + 0x0800, 0x800, "92e5d379f4838ac1fa44d448ce7d142dae42102f"},
             {"l_4r_b.bin", K::kSprites + 0x1000, 0x800, "ecf95db5a20098804fc8bd59232c66e2e0ed3db4"},
             {"l_4s_b.bin", K::kSprites + 0x1800, 0x800, "3bc482a38bf579033f50082748ee95205b0f673d"},
             {"c-2k.bpr", K::kProms + 0x000, 0x100, "b50ec9e1837c00c20fb2a4369ec7dd0358321127"},
             {"c-2j.bpr", K::kProms + 0x100, 0x100, "f9c872da2fe8e800574ae3bf483fb3ccacc92eb3"},
             {"v-5e.bpr", K::kProms + 0x200, 0x100, "c2bdccbf2654b64ea55cd589fd21323a9178a660"},
         }},
    };
    return sets;
}

constexpr int kDeathLine = 8; // the sound processor's interrupt line, after the latch's 8

constexpr uint32_t kStateMagic = 0x31474B44; // "DKG1"

int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
uint8_t to_bcd(int v) { return uint8_t((v / 10 % 10) << 4 | (v % 10)); }

// A colour gun's level (MAME compute_res_net): the PROM's outputs through
// their resistors, a pull-up to 5 V, a transistor (minimum 0.7 V for red and
// green, 0.7 V lost for blue), then the monitor's inverting amplifier.
int gun_level(int bits, std::initializer_list<double> resistors, double pull_up, bool darlington) {
    constexpr double kLow = 0.05, kHigh = 4.0, kOutput = 50.0;
    double total = 1.0 / pull_up, v = 5.0 / pull_up;
    int i = 0;
    for (double r : resistors)
        if (!(bits >> i++ & 1)) {
            total += 1.0 / r;
            v += kLow / r;
        }
    const bool open = v / total > kHigh; // the high outputs then draw nothing
    i = 0;
    for (double r : resistors)
        if ((bits >> i++ & 1) && !open) {
            total += 1.0 / (r + kOutput);
            v += kHigh / (r + kOutput);
        }
    v = darlington ? std::max(0.7, v / total) : std::max(0.0, v / total - 0.7);
    v = std::min(std::max(0.0, 5.0 - v - 0.7), 5.0 - 1.4) / (5.0 - 1.4) * 5.0;
    return int(v * 255.0 / 5.0 + 0.4);
}

} // namespace

const GameInfo DonkeyKong::kInfo = {
    "dkong", "Donkey Kong", "Nintendo", 1981, 7, kScreenWidth, kScreenHeight, kRefreshHz, true, 1, 999999,
};

DonkeyKong::DonkeyKong()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [](uint16_t) { return uint8_t(0xFF); },
          [](uint16_t, uint8_t) {},
      }),
      sound_cpu_(MCS48::Bus{
          [this](uint16_t a) { return rom_[kSoundProgram + (a & 0x7FF)]; },
          [this](uint8_t a) { return tune_byte(a); },
          [](uint8_t, uint8_t) {},
          [this](int port) { return port == 2 ? sound_p2() : uint8_t(0xFF); },
          [this](int port, uint8_t v) {
              if (port == 1) {
                  snd_.set_dac(v);
              } else {
                  p2_ = v;
                  snd_.set_sustain(v & 0x80);
              }
          },
          [this](int pin) { return !(sound_latch_ & (pin == 0 ? 0x20 : 0x10)); },
      }),
      rom_(kImageSize, 0) {
    load_image(rom_);
}

RomLoadResult DonkeyKong::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void DonkeyKong::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    // Tiles: 8 x 8, one bit plane per chip, the second one the high bit.
    tiles_.assign(256 * 64, 0);
    for (size_t t = 0; t < 256; ++t)
        for (size_t y = 0; y < 8; ++y) {
            const uint8_t lo = rom_[kTiles + t * 8 + y], hi = rom_[kTiles + 0x800 + t * 8 + y];
            for (size_t x = 0; x < 8; ++x)
                tiles_[t * 64 + y * 8 + x] = uint8_t(((hi >> (7 - x)) & 1) << 1 | ((lo >> (7 - x)) & 1));
        }
    // Sprites: 16 x 16, each plane in two chips (left half, right half), the
    // second pair the high bit.
    sprites_.assign(128 * 256, 0);
    for (size_t s = 0; s < 128; ++s)
        for (size_t y = 0; y < 16; ++y)
            for (size_t half = 0; half < 2; ++half) {
                const size_t at = kSprites + half * 0x800 + s * 16 + y;
                const uint8_t lo = rom_[at], hi = rom_[at + 0x1000];
                for (size_t x = 0; x < 8; ++x)
                    sprites_[s * 256 + y * 16 + half * 8 + x] =
                        uint8_t(((hi >> (7 - x)) & 1) << 1 | ((lo >> (7 - x)) & 1));
            }
    build_palette();

    // The texts: each tile column is an upright row, the tile rows 29 to 2
    // its 28 visible cells left to right.
    text_ = {};
    text_.rows = 32;
    text_.cols = 28;
    for (int cy = 0; cy < 32; ++cy)
        for (int cx = 0; cx < 28; ++cx) text_.cell.push_back(int(cell(cx, cy)));
    for (int c = 0; c < 10; ++c) text_.decode[size_t(c)] = U'0' + char32_t(c);
    for (int c = 0; c < 26; ++c) text_.decode[size_t(0x11 + c)] = U'A' + char32_t(c);
    text_.decode[0x10] = U' ';
    text_.decode[0x2B] = U'.';
    text_.decode[0x2C] = U'-';
    text_.decode[0x30] = U'<';
    text_.decode[0x31] = U'>';
    text_.decode[0x32] = U'p'; // the roman numerals I and II, one tile each
    text_.decode[0x33] = U'q';
    text_.decode[0xFB] = U'?';
    text_.blank = 0x10;
    text_.extra = missing_letters(dkong_phrases(), text_.decode);
    append_glyph_tiles(tiles_, text_.extra, tile_ink(&tiles_[0x11 * 64]), [](int x, int y, int& ux, int& uy) {
        ux = 7 - y;
        uy = x;
    });

    // The game's own table of best scores and its name entry: the application
    // has its own. The routine that enters a score at the end of a player's
    // game returns at once (so no name is asked for).
    static constexpr uint8_t kEnterScore[] = {0x11, 0xC6, 0x61, 0x12, 0xCF};
    if (std::equal(std::begin(kEnterScore), std::end(kEnterScore), rom_.begin() + 0x13CA)) rom_[0x13CA] = 0xC9;
    reset();
}

void DonkeyKong::build_palette() {
    const uint8_t* prom = rom_.data() + kProms;
    int pens[256][3];
    for (int i = 0; i < 256; ++i) {
        const int lo = prom[i], hi = prom[0x100 + i];
        if ((i & 3) == 0) { // the PROMs are off: the pull-ups alone, black
            pens[i][0] = gun_level(0, {}, 470.0, true);
            pens[i][1] = pens[i][0];
            pens[i][2] = gun_level(0, {}, 680.0, false);
            continue;
        }
        pens[i][0] = gun_level((hi >> 1) & 7, {1000.0, 470.0, 220.0}, 470.0, true);
        pens[i][1] = gun_level(((hi << 2) & 4) | ((lo >> 2) & 3), {1000.0, 470.0, 220.0}, 470.0, true);
        pens[i][2] = gun_level(lo & 3, {470.0, 220.0}, 680.0, false);
    }
    // MAME's palette normalize_range(0, 255): the brightness spread from 0 to 255.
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
        const int32_t target = ((y - ymin) * 256) / (ymax - ymin);
        palette_[size_t(i)] = 0xFF000000u | clamp(target + 1140 * v / 1000) << 16 |
                              clamp(target - 395 * u / 1000 - 581 * v / 1000) << 8 | clamp(target + 2032 * u / 1000);
    }
}

void DonkeyKong::reset() {
    cpu_.reset();
    ram_.fill(0);
    sprite_ram_.fill(0);
    vram_.fill(0);
    nmi_on_ = false;
    sprite_bank_ = palette_bank_ = 0;
    t_ = 0; // power on as a vertical blank begins
    frames_ = 0;
    booted_ = false;
    joy_ = joy_held_ = 0;
    dma_addr_.fill(0);
    dma_count_.fill(0);
    dma_mode_ = 0;
    dma_high_ = dma_request_ = false;
    tune_ = sound_latch_ = 0;
    p2_ = 0xFF;
    sound_t_ = 0;
    sample_at_ = 0;
    snd_.reset();
    picture_.assign(size_t(kNativeWidth) * kNativeHeight, 0xFF000000u);
    lines_done_ = 0;
    codes_old_ = true;
    samples_.assign(size_t(kSamplesPerFrame), 0.0f);
    last_sample_ = 0.0f;
    forget_watch();
    sound_cpu_.set_irq(false);
    sound_cpu_.reset();
}

// ---------------------------------------------------------------- memory

uint8_t DonkeyKong::peek(uint16_t addr) const {
    if (addr < 0x4000) return rom_[addr];
    if (addr >= 0x6000 && addr < 0x6C00) return ram_[size_t(addr - 0x6000)];
    if (addr >= 0x7000 && addr < 0x7400) return sprite_ram_[size_t(addr - 0x7000)];
    if (addr >= 0x7400 && addr < 0x7800) return vram_[size_t(addr - 0x7400)];
    return 0;
}

void DonkeyKong::poke(uint16_t addr, uint8_t v) {
    if (addr >= 0x6000 && addr < 0x6C00) ram_[size_t(addr - 0x6000)] = v;
    else if (addr >= 0x7000 && addr < 0x7400) sprite_ram_[size_t(addr - 0x7000)] = v;
    else if (addr >= 0x7400 && addr < 0x7800 && vram_[size_t(addr - 0x7400)] != v) {
        vram_[size_t(addr - 0x7400)] = v;
        codes_old_ = true;
    }
}

uint8_t DonkeyKong::in0() const {
    return uint8_t(joy_ | (inputs.p1_fire || inputs.p2_fire ? 0x10 : 0));
}

uint8_t DonkeyKong::in2() const {
    uint8_t v = 0;
    if (inputs.start1) v |= 0x04;
    if (inputs.start2) v |= 0x08;
    if (!(p2_ & 0x10)) v |= 0x40; // the sound processor's status
    if (inputs.coin) v |= 0x80;
    return v;
}

// A 4-way stick sends one direction at a time: of the directions held, the
// one pressed last wins, as the restrictor plate of the cabinet does.
// Both players share the stick on an upright cabinet.
void DonkeyKong::update_joystick() {
    uint8_t held = 0;
    if (inputs.p1_right || inputs.p2_right) held |= 0x01;
    if (inputs.p1_left || inputs.p2_left) held |= 0x02;
    if (inputs.p1_up || inputs.p2_up) held |= 0x04;
    if (inputs.p1_down || inputs.p2_down) held |= 0x08;
    const uint8_t fresh = uint8_t(held & ~joy_held_);
    auto lowest = [](uint8_t v) { return uint8_t(v & (~v + 1)); };
    if (fresh) joy_ = lowest(fresh);              // a new direction
    else if (!(held & joy_)) joy_ = lowest(held); // the sent one was released
    joy_held_ = held;
}

uint8_t DonkeyKong::read(uint16_t addr) {
    if (addr < 0x7800) return peek(addr);
    switch (addr) {
    case 0x7C00: return in0();
    case 0x7C80: return 0; // player 2's controls: a cocktail table only
    case 0x7D00: return in2();
    case 0x7D80: return dsw;
    default: return 0;
    }
}

void DonkeyKong::write(uint16_t addr, uint8_t v) {
    if (addr < 0x7800) {
        if (addr >= 0x7000) draw_lines(t_);
        poke(addr, v);
        return;
    }
    if (addr < 0x7809) { // the 8257: addresses and counts, low byte first, then the mode
        const int reg = addr & 0x0F;
        if (reg == 8) {
            dma_mode_ = v;
            dma_high_ = false;
            return;
        }
        uint16_t& r = reg & 1 ? dma_count_[size_t(reg >> 1)] : dma_addr_[size_t(reg >> 1)];
        r = dma_high_ ? uint16_t((r & 0x00FF) | v << 8) : uint16_t((r & 0xFF00) | v);
        dma_high_ = !dma_high_;
        return;
    }
    // The sound board hears of it now.
    if (addr == 0x7C00 || (addr >= 0x7D00 && addr < 0x7D08) || addr == 0x7D80) run_sound(t_);
    if (addr == 0x7C00) {
        tune_ = v;
    } else if (addr >= 0x7D00 && addr < 0x7D08) {
        const int bit = addr & 7;
        if ((v & 1) && !(sound_latch_ >> bit & 1)) place_sound(bit);
        sound_latch_ = uint8_t((sound_latch_ & ~(1 << bit)) | (v & 1) << bit);
        if (bit < 3) snd_.set_effect(bit, v & 1);
    } else {
        draw_lines(t_);
        switch (addr) {
        case 0x7D80:
            if (v && !death_line_) place_sound(kDeathLine);
            death_line_ = v != 0;
            sound_cpu_.set_irq(v != 0);
            break;
        case 0x7D83: sprite_bank_ = v & 1; break;
        case 0x7D84: nmi_on_ = v & 1; break;
        case 0x7D85:
            if ((v & 1) && !dma_request_) dma();
            dma_request_ = v & 1;
            break;
        case 0x7D86: palette_bank_ = (palette_bank_ & 2) | (v & 1); break;
        case 0x7D87: palette_bank_ = (palette_bank_ & 1) | (v & 1) << 1; break;
        default: break; // 0x7D82: the picture upside down, for a cocktail table only
        }
    }
}

// The request line of both channels: the bytes channel 0 reads are latched
// and written by channel 1 (the sprites, from the work RAM to the video
// board's). The Z80 waits, 4 cycles for each access.
void DonkeyKong::dma() {
    if ((dma_mode_ & 3) != 3) return;
    draw_lines(t_);
    const int n = (dma_count_[0] & 0x3FFF) + 1;
    for (int k = 0; k < n; ++k) poke(uint16_t(dma_addr_[1] + k), peek(uint16_t(dma_addr_[0] + k)));
    t_ += int64_t(n) * 2 * 4;
}

// ------------------------------------------------------------ sound board

uint8_t DonkeyKong::sound_p2() const {
    return uint8_t(((p2_ & ~0x20) | (sound_latch_ & 0x08) << 2) ^ 0x20);
}

// The 8035's external memory: the command latch (inverted), or the tunes'
// ROM, 256 bytes at a time.
uint8_t DonkeyKong::tune_byte(uint8_t addr) const {
    if (p2_ & 0x40) return uint8_t(~tune_ & 0x0F);
    return rom_[kTunes + size_t(p2_ & 7) * 256 + addr];
}

// The sound processor and the analog circuit up to a cycle of the frame.
void DonkeyKong::run_sound(int64_t until) {
    while (true) {
        const int64_t next = int64_t(sample_at_ + 1) * kCyclesPerSample; // the end of this sample
        const int64_t stop = std::min(next, until) * kSoundCycles;
        while (sound_t_ < stop) sound_t_ += int64_t(sound_cpu_.step()) * kSoundPer;
        if (next > until) return;
        const float s = snd_.step();
        if (sample_at_ < kSamplesPerFrame) {
            samples_[size_t(sample_at_)] = s;
            float* side = &sides_[size_t(sample_at_) * 2];
            split_.step(s, snd_.voices(), places_, side[0], side[1]);
        }
        ++sample_at_;
    }
}

void DonkeyKong::mix_sound(float* out, int frames, int rate) {
    (void)rate;
    if (frames <= 0) return;
    // The frame's samples stretched to the output's, in straight lines.
    const double step = double(kSamplesPerFrame) / frames;
    for (int j = 0; j < frames; ++j) {
        const double at = (j + 1) * step - 1.0;
        const int k = int(std::floor(at));
        const float a = k < 0 ? last_sample_ : samples_[size_t(std::min(k, kSamplesPerFrame - 1))];
        const float b = samples_[size_t(std::clamp(k + 1, 0, kSamplesPerFrame - 1))];
        const float v = a + (b - a) * float(at - k);
        for (int ear = 0; ear < 2; ++ear) {
            const float c = k < 0 ? last_sides_[size_t(ear)] : sides_[size_t(std::min(k, kSamplesPerFrame - 1) * 2 + ear)];
            const float d = sides_[size_t(std::clamp(k + 1, 0, kSamplesPerFrame - 1) * 2 + ear)];
            // From the cabinet's single speaker (0) to the full width (1).
            out[2 * j + ear] += v + (c + (d - c) * float(at - k) - v) * stereo_;
        }
    }
}

// ------------------------------------------------- the places, the events

namespace {

// The game's facts, all checked on the running program.
constexpr uint16_t kStep = 0x600A;       // of a game: 07 Kong climbs then jumps, 0C playing, 0D Mario dies, 16 the stage is won
constexpr uint16_t kAlive = 0x6200, kMarioX = 0x6203;
constexpr uint16_t kLives = 0x6228, kScreen = 0x6227;
constexpr uint16_t kHammer = 0x6217;     // in his hands
constexpr uint16_t kHammerCount = 0x6394; // frames since he took it, 2 bytes
constexpr uint16_t kBonus = 0x62B1;      // the time left, in hundreds
constexpr std::array<int, 4> kAlarmBeat = {120, 120, 60, 30}; // frames, by time_alarm()
constexpr uint16_t kSmash = 0x6350;      // the hammer hits something: all stops a while
constexpr uint16_t kStompCount = 0x6082; // frames left of the stomp's line
constexpr uint16_t kChest = 0x6390;      // Kong beats his chest: a count, a beat every 32
constexpr uint16_t kChestOn = 0x6391;
constexpr uint16_t kPoints = 0x6A30;     // the sprite of the points won
constexpr uint16_t kSprings = 0x6500;    // 10 of 16 bytes: +3 the place, +0D 4 falling, +0E a bounce's table
constexpr uint16_t kSpringBounce = 0x39AA;
constexpr uint16_t kKong = 0x6908;       // his 10 sprites
constexpr int kDrumX = 0x25;             // the burning drum of the barrels

float side_of(double x) { return float(std::clamp((x - 127.5) / 112.0, -1.0, 1.0)); }

} // namespace

// A line of the sound board goes up: where is what makes the noise?
void DonkeyKong::place_sound(int line) {
    if (!game_running()) {
        places_.fill(0.0f);
        tune_place_frames_ = 0;
        return;
    }
    const float mario = side_of(peek(kMarioX));
    auto kong = [&] {
        int sum = 0, n = 0;
        for (int k = 0; k < 10; ++k)
            if (const int x = peek(uint16_t(kKong + k * 4)); x && peek(uint16_t(kKong + k * 4 + 1)) != 0x70) sum += x, ++n;
        return n ? side_of(double(sum) / n) : 0.0f;
    };
    float tune = 0.0f;
    int frames = 0; // how long the sound processor's noise lasts, as measured
    switch (line) {
    case 0:
    case 1: places_[size_t(line)] = mario; return;
    case 2: {
        // Kong's chest or his jumps; on the barrels' screen, also a barrel
        // reaching the burning drum.
        const bool chest = peek(kChestOn) && peek(kChest) && (peek(kChest) & 0x1F) == 0;
        places_[2] = peek(kStep) == 0x0C && peek(kScreen) == 1 && !chest ? side_of(kDrumX) : kong();
        return;
    }
    case 3: // a spring bounces
        for (int k = 0; k < 10; ++k) {
            const uint16_t s = uint16_t(kSprings + k * 16);
            if (peek(s) && (peek(uint16_t(s + 14)) | peek(uint16_t(s + 15)) << 8) == kSpringBounce) tune = side_of(peek(uint16_t(s + 3)));
        }
        frames = 14;
        break;
    case 4: // a fall: Kong, a spring or Mario
        tune = mario;
        if (peek(kStep) == 0x16) tune = kong();
        else if (peek(kScreen) == 3)
            for (int k = 0; k < 10; ++k) {
                const uint16_t s = uint16_t(kSprings + k * 16);
                if (peek(s) && peek(uint16_t(s + 13)) == 4 && peek(uint16_t(s + 5)) < 0x60) tune = side_of(peek(uint16_t(s + 3)));
            }
        frames = 92;
        break;
    case 5: // points won: a jump over a barrel, a smash, a thing picked up
        tune = peek(kPoints) ? side_of(peek(kPoints)) : mario;
        frames = 50;
        break;
    case kDeathLine:
        tune = mario;
        frames = 240;
        break;
    default: return;
    }
    places_[3] = tune;
    tune_place_frames_ = frames;
}

void DonkeyKong::watch() {
    if (tune_place_frames_ > 0 && --tune_place_frames_ == 0) places_[3] = 0.0f;
    events_ = {};
    if (!game_running()) {
        seen_.valid = false;
        blink_bonus(0);
        return;
    }
    const Seen now{true, peek(kAlive), peek(kStep), peek(kSmash), peek(kLives), peek(kStompCount), peek(kBonus)};
    if (seen_.valid) {
        events_.death = now.step == 0x0D && seen_.step == 0x0C;
        // The count includes the Mario playing; it goes down once he is dead.
        const uint8_t other = players() == 2 ? peek(current_player() ? 0x6040 : 0x6048) : 0;
        events_.last_life = events_.death && now.lives <= 1 && other == 0;
        events_.smash = now.smash && !seen_.smash;
        events_.stage_won = now.step == 0x16 && seen_.step == 0x0C;
        events_.kong_falls = now.step == 0x16 && peek(kScreen) == 4 && now.stomp > seen_.stomp;
        events_.kong_lands = now.step == 0x07 && now.stomp > seen_.stomp;
        events_.extra_life = now.step == 0x0C && seen_.step == 0x0C && now.lives == seen_.lives + 1;
    }
    // The alarm beats with each hundred lost, then every second, then twice.
    const int alarm = time_alarm();
    ++beat_;
    if (alarm && seen_.valid && (now.bonus < seen_.bonus || (alarm >= 2 && beat_ >= kAlarmBeat[size_t(alarm)]))) {
        events_.hurry = true;
        beat_ = 0;
    }
    blink_bonus(alarm);
    seen_ = now;
}

int DonkeyKong::time_alarm() const {
    if (!game_running() || peek(kStep) != 0x0C || !peek(kAlive)) return 0;
    const int left = peek(kBonus);
    return left >= 10 ? 0 : left >= 4 ? 1 : left ? 2 : 3;
}

// Seen two thirds of the time, from each beat on.
void DonkeyKong::blink_bonus(int alarm) {
    const int period = kAlarmBeat[size_t(alarm)] / 2;
    const bool out = time_alert && alarm && beat_ % period >= period * 2 / 3;
    if (out != bonus_out_) codes_old_ = true;
    bonus_out_ = out;
}

void DonkeyKong::forget_watch() {
    seen_ = {};
    beat_ = 0;
    bonus_out_ = false;
    codes_old_ = true;
    events_ = {};
    places_.fill(0.0f);
    tune_place_frames_ = 0;
    death_line_ = false;
    split_.reset();
    sides_.assign(size_t(kSamplesPerFrame) * 2, 0.0f);
    last_sides_.fill(0.0f);
}

// ------------------------------------------------------------------ frame

void DonkeyKong::run_frame() {
    update_joystick();
    last_sample_ = samples_.back();
    last_sides_ = {sides_[sides_.size() - 2], sides_.back()};
    // The vertical blank starts the frame, with the program's interrupt; the
    // picture is drawn after it.
    lines_done_ = 0;
    if (nmi_on_) t_ += cpu_.nmi();
    while (t_ < kCyclesPerFrame) {
        t_ += cpu_.step();
        if (t_ >= int64_t(sample_at_ + 1) * kCyclesPerSample) run_sound(t_);
    }
    run_sound(t_);
    draw_lines(kCyclesPerFrame);
    t_ -= kCyclesPerFrame;
    sound_t_ -= int64_t(kCyclesPerFrame) * kSoundCycles;
    sample_at_ -= kSamplesPerFrame;
    ++frames_;
    if (!booted_ && peek(0x6005) != 0) booted_ = true;
    watch();
}

// Whether the letters, digits and spaces of `text` are on row cy from column cx.
bool DonkeyKong::reads(int cx, int cy, const char* text) const {
    for (; *text; ++text, ++cx)
        if (text_.decode[tile(cx, cy)] != char32_t(uint8_t(*text))) return false;
    return true;
}

bool DonkeyKong::start_prompt() const {
    return hide_credit_text && booted_ && peek(0x6005) == 1 && reads(8, 7, "INSERT COIN");
}

void DonkeyKong::set_start_keys(const std::string& p1, const std::string& p2) {
    auto capitals = [](std::string s) {
        for (char& c : s)
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        return s;
    };
    const std::array<std::string, 2> keys{capitals(p1), capitals(p2)};
    if (keys == start_keys_) return;
    start_keys_ = keys;
    refresh_texts();
}

void DonkeyKong::set_text_language(int lang) {
    if (lang == text_language_) return;
    text_language_ = lang;
    refresh_texts();
}

// The picture follows at once, even in a paused game.
void DonkeyKong::refresh_texts() {
    codes_old_ = true;
    draw_all();
}

const std::vector<uint16_t>& DonkeyKong::shown_codes() {
    if (!codes_old_ && codes_hidden_ == hide_credit_text) return codes_;
    codes_old_ = false;
    codes_hidden_ = hide_credit_text;
    std::array<uint8_t, 0x400> shown = vram_;
    auto put = [&](int cx, int cy, std::string_view text) {
        for (char c : text) {
            if (cx >= 28) break;
            const int code = text_.encode(char32_t(uint8_t(c)));
            shown[cell(cx++, cy)] = code >= 0 && code < 256 ? uint8_t(code) : text_.blank;
        }
    };
    if (bonus_out_)
        for (int cx = 22; cx < 26; ++cx) shown[cell(cx, 6)] = text_.blank;
    if (hide_credit_text && reads(17, 31, "CREDIT")) put(17, 31, "         ");
    if (start_prompt()) {
        put(7, 7, "PRESS TO PLAY");
        for (int cy : {10, 12, 14}) put(0, cy, std::string(28, ' '));
        put(4, 12, "1 PLAYER");
        put(4, 14, "2 PLAYERS");
        put(17, 12, start_keys_[0]);
        put(17, 14, start_keys_[1]);
    }
    translate_tiles(shown.data(), shown.size(), text_, dkong_phrases(), text_language_, codes_, colour_of_);
    return codes_;
}

// The beam draws line after line while the program runs: the lines it has
// passed keep what they showed, whatever is written afterwards. The game
// turns its picture upside down (7D82), so the first line is the last row here.
void DonkeyKong::draw_lines(int64_t until) {
    constexpr int kBlank = kLines - kNativeHeight; // lines before the picture
    const int end = int(std::min<int64_t>(until / kCyclesPerLine, kLines));
    for (; lines_done_ < end; ++lines_done_) {
        const int y = kLines - 1 - lines_done_;
        if (lines_done_ >= kBlank) draw_row(y, &picture_[size_t(y) * kNativeWidth]);
    }
}

void DonkeyKong::draw_all() {
    for (int y = 0; y < kNativeHeight; ++y) draw_row(y, &picture_[size_t(y) * kNativeWidth]);
}

void DonkeyKong::draw_tiles(int y, uint32_t* dst) {
    const std::vector<uint16_t>& codes = shown_codes();
    const uint8_t* colours = rom_.data() + kProms + 0x200;
    const int bank = palette_bank_ << 6;
    const int line = y + kFirstLine, row = line >> 3;
    // Tiles: a colour for each group of 4 rows in each column.
    for (int col = 0; col < 32; ++col) {
        const size_t at = size_t(row * 32 + col), from = colour_of_[at];
        const uint8_t* px = &tiles_[size_t(codes[at]) * 64 + size_t(line & 7) * 8];
        const int colour = bank | (colours[(from >> 7) * 32 + (from & 31)] & 0x0F) << 2;
        for (int x = 0; x < 8; ++x) dst[col * 8 + x] = palette_[size_t(colour | px[x])];
    }
}

void DonkeyKong::draw_row(int y, uint32_t* dst) {
    draw_tiles(y, dst);
    const int bank = palette_bank_ << 6, line = y + kFirstLine;
    // Sprites: the first 16 on this line, the last ones over the others,
    // going round from the right edge to the left.
    int count = 0;
    for (size_t at = size_t(sprite_bank_) * 0x200, end = at + 0x200; at < end && count < 16; at += 4) {
        const uint8_t* s = &sprite_ram_[at];
        const int down = (s[0] + 0xF9 + line) & 0xFF;
        if (down < 0xF0) continue;
        ++count;
        const int code = s[1] & 0x7F; // (this board has a single bank of 128)
        const int colour = bank | (s[2] & 0x0F) << 2;
        const int sy = s[1] & 0x80 ? 15 - (down & 15) : down & 15;
        const uint8_t* px = &sprites_[size_t(code) * 256 + size_t(sy) * 16];
        for (int x = 0; x < 16; ++x) {
            const uint8_t p = px[s[2] & 0x80 ? 15 - x : x];
            if (p) dst[(s[3] + 0xF8 + x) & 0xFF] = palette_[size_t(colour | p)];
        }
    }
}

void DonkeyKong::render_rgb(uint32_t* out) const {
    // Upright: the monitor is turned a quarter (the board's left edge at the top).
    for (int uy = 0; uy < kScreenHeight; ++uy)
        for (int ux = 0; ux < kScreenWidth; ++ux)
            out[size_t(uy) * kScreenWidth + size_t(ux)] =
                picture_[size_t(kNativeHeight - 1 - ux) * kNativeWidth + size_t(uy)];
}

DonkeyKong::SpriteList DonkeyKong::sprite_list() const {
    SpriteList list;
    std::copy_n(sprite_ram_.begin() + sprite_bank_ * 0x200, list.size(), list.begin());
    return list;
}

void DonkeyKong::render_tiles(uint32_t* out) {
    std::array<uint32_t, size_t(kNativeWidth)> row;
    for (int y = 0; y < kNativeHeight; ++y) {
        draw_tiles(y, row.data());
        for (int x = 0; x < kNativeWidth; ++x)
            out[size_t(x) * kScreenWidth + size_t(kNativeHeight - 1 - y)] = row[size_t(x)];
    }
}

void DonkeyKong::sprite_upright(const uint8_t* s, uint32_t* out, uint32_t clear) const {
    const int colour = palette_bank_ << 6 | (s[2] & 0x0F) << 2;
    const uint8_t* px = &sprites_[size_t(s[1] & 0x7F) * 256];
    for (int uy = 0; uy < 16; ++uy)
        for (int ux = 0; ux < 16; ++ux) {
            const int row = s[1] & 0x80 ? ux : 15 - ux, col = s[2] & 0x80 ? 15 - uy : uy;
            const uint8_t p = px[row * 16 + col];
            out[uy * 16 + ux] = p ? palette_[size_t(colour | p)] : clear;
        }
}

// ------------------------------------------------------------- RAM facts

void DonkeyKong::set_rules(int lives, int bonus) {
    const int step = bonus >= 20000 ? 3 : bonus >= 15000 ? 2 : bonus >= 10000 ? 1 : 0;
    dsw = uint8_t((dsw & 0xF0) | step << 2 | (std::clamp(lives, 3, 6) - 3));
}

void DonkeyKong::repair_level_22(bool on) {
    // After the level is read (0F7A): x 10, + 40, no more than 80.
    static constexpr std::array<uint8_t, 17> kGame = {0x47, 0xA7, 0x17, 0xA7, 0x17, 0xA7, 0x17, 0x80, 0x80, // LD B,A; 3 x (AND A; RLA); 2 x ADD A,B
                                                      0xC6, 0x28, 0xFE, 0x51, 0x38, 0x02, 0x3E, 0x50}; // ADD A,40; CP 81; JR C,+2; LD A,80
    // The limit put on the level, before: as long, and as many cycles.
    static constexpr std::array<uint8_t, 17> kRepaired = {0xFE, 0x05, 0x38, 0x02, 0x3E, 0x04, // CP 5; JR C,+2; LD A,4
                                                          0x47, 0x87, 0x87, 0x87, 0x80, 0x80, // LD B,A; 3 x ADD A,A; 2 x ADD A,B
                                                          0xC6, 0x28, 0x00, 0x00, 0x00};      // ADD A,40; 3 x NOP
    const auto at = rom_.begin() + 0x0F7D;
    const auto& from = on ? kGame : kRepaired;
    const auto& to = on ? kRepaired : kGame;
    if (std::equal(from.begin(), from.end(), at)) std::copy(to.begin(), to.end(), at);
}

bool DonkeyKong::game_running() const { return booted_ && peek(0x6005) == 3; }
int DonkeyKong::credits() const { return booted_ ? bcd(peek(0x6001)) : 0; }
int DonkeyKong::players() const { return booted_ && peek(0x600F) ? 2 : 1; }
int DonkeyKong::current_player() const { return players() == 2 ? peek(0x600E) & 1 : 0; }
int DonkeyKong::score(int player) const {
    const uint16_t a = player ? 0x60B5 : 0x60B2;
    return booted_ ? bcd(peek(uint16_t(a + 2))) * 10000 + bcd(peek(uint16_t(a + 1))) * 100 + bcd(peek(a)) : 0;
}
double DonkeyKong::hammer_left() const {
    // (6217 stays up while he dies)
    if (!booted_ || peek(kStep) != 0x0C || !peek(kHammer)) return 0.0;
    const int gone = peek(kHammerCount) | peek(kHammerCount + 1) << 8;
    return std::clamp(double(kHammerFrames - gone) / kHammerFrames, 0.0, 1.0);
}

int DonkeyKong::lives() const { return booted_ ? peek(0x6228) : 0; }
int DonkeyKong::high_score() const {
    return booted_ ? bcd(peek(0x60BA)) * 10000 + bcd(peek(0x60B9)) * 100 + bcd(peek(0x60B8)) : 0;
}
void DonkeyKong::set_high_score(int score) {
    score = std::clamp(score, 0, 999999);
    poke(0x60B8, to_bcd(score % 100));
    poke(0x60B9, to_bcd(score / 100 % 100));
    poke(0x60BA, to_bcd(score / 10000));
    // The game prints it only when it changes it.
    for (int cx = 11; cx < 17; ++cx)
        if (tile(cx, 1) > 9) return;
    for (int cx = 16; cx >= 11; --cx, score /= 10) poke(uint16_t(0x7400 + cell(cx, 1)), uint8_t(score % 10));
}

// The table: 5 entries of 34 bytes at 6100. The line as printed (its place,
// the rank, 6 digits, the name), a mark (whose name is asked for: none), the
// score (BCD, low byte first), its place in the list.
void DonkeyKong::set_score_list(const std::vector<ScoreEntry>& list) {
    constexpr uint32_t kFactory = 0x3565; // the scores of a new cabinet, in the program
    constexpr int kSize = 0x22, kDigits = 7, kName = 15, kScore = 0x1D;
    if (!booted_ || !rom_[kFactory]) return; // (no such table in another program)
    std::vector<ScoreEntry> rows;
    for (const ScoreEntry& e : list)
        if (e.score > 0) rows.push_back(e);
    for (int i = 0; i < 5; ++i) {
        const uint8_t* s = &rom_[kFactory + size_t(i * kSize + kScore)];
        rows.push_back({"", bcd(s[2]) * 10000 + bcd(s[1]) * 100 + bcd(s[0])});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const ScoreEntry& a, const ScoreEntry& b) { return a.score > b.score; });
    for (int i = 0; i < 5; ++i) {
        const uint16_t at = uint16_t(0x6100 + i * kSize);
        const ScoreEntry& e = rows[size_t(i)];
        int v = std::clamp(e.score, 0, 999999);
        poke(uint16_t(at + kScore), to_bcd(v % 100));
        poke(uint16_t(at + kScore + 1), to_bcd(v / 100 % 100));
        poke(uint16_t(at + kScore + 2), to_bcd(v / 10000));
        for (int k = 5; k >= 0; --k, v /= 10) poke(uint16_t(at + kDigits + k), uint8_t(v % 10));
        for (int k = 0; k < 3; ++k) {
            const char c = size_t(k) < e.initials.size() ? e.initials[size_t(k)] : ' ';
            const int code = c == '-' ? -1 : text_.encode(char32_t(uint8_t(c)));
            poke(uint16_t(at + kName + k), code >= 0 && code < 256 ? uint8_t(code) : text_.blank);
        }
    }
}

// ------------------------------------------------------------------ state

std::vector<uint8_t> DonkeyKong::save_state() const {
    std::vector<uint8_t> out;
    auto put = [&](uint64_t v, int bytes) {
        for (int k = 0; k < bytes; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    put(kStateMagic, 4);
    cpu_.save(out);
    sound_cpu_.save(out);
    out.insert(out.end(), ram_.begin(), ram_.end());
    out.insert(out.end(), sprite_ram_.begin(), sprite_ram_.end());
    out.insert(out.end(), vram_.begin(), vram_.end());
    put(uint64_t((nmi_on_ ? 1 : 0) | (booted_ ? 2 : 0) | (dma_high_ ? 4 : 0) | (dma_request_ ? 8 : 0) | sprite_bank_ << 4 |
                 palette_bank_ << 5),
        1);
    put(joy_, 1);
    put(joy_held_, 1);
    for (int k = 0; k < 4; ++k) {
        put(dma_addr_[size_t(k)], 2);
        put(dma_count_[size_t(k)], 2);
    }
    put(dma_mode_, 1);
    put(tune_, 1);
    put(sound_latch_, 1);
    put(p2_, 1);
    put(uint64_t(t_), 4);
    put(uint64_t(sound_t_), 4);
    put(uint64_t(sample_at_), 4);
    put(frames_, 8);
    snd_.save(out);
    return out;
}

bool DonkeyKong::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const DonkeyKong*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool DonkeyKong::load_state(const std::vector<uint8_t>& data) {
    const uint8_t* p = data.data();
    const uint8_t* const end = p + data.size();
    constexpr size_t kFixed = 4 + Z80::kStateSize + MCS48::kStateSize + 0xC00 + 0x400 + 0x400 + 3 + 16 + 4 + 12 + 8;
    if (data.size() < kFixed) return false;
    auto get = [&](int bytes) {
        uint64_t v = 0;
        for (int k = 0; k < bytes; ++k) v |= uint64_t(*p++) << (8 * k);
        return v;
    };
    if (get(4) != kStateMagic) return false;
    // Everything checked before anything changes.
    const uint8_t* const cpu = p;
    const uint8_t* const sound_cpu = cpu + Z80::kStateSize;
    const uint8_t* const memory = sound_cpu + MCS48::kStateSize;
    p = memory + 0xC00 + 0x400 + 0x400;
    const int flags = int(get(1));
    const uint8_t joy = uint8_t(get(1)), joy_held = uint8_t(get(1));
    std::array<uint16_t, 4> addr{}, count{};
    for (size_t k = 0; k < 4; ++k) {
        addr[k] = uint16_t(get(2));
        count[k] = uint16_t(get(2));
    }
    const uint8_t mode = uint8_t(get(1)), tune = uint8_t(get(1)), latch = uint8_t(get(1)), p2 = uint8_t(get(1));
    const int32_t t = int32_t(uint32_t(get(4))), sound_t = int32_t(uint32_t(get(4))), sample_at = int32_t(uint32_t(get(4)));
    const uint64_t frames = get(8);
    DonkeyKongSound snd;
    if (!snd.load(p, end) || p != end) return false;
    if (t < 0 || t > kCyclesPerFrame || sample_at < 0 || std::abs(sound_t - int64_t(t) * kSoundCycles) > 64 * kSoundPer ||
        std::abs(sample_at - t / kCyclesPerSample) > 1)
        return false;
    if (!sound_cpu_.load(sound_cpu, MCS48::kStateSize) || !cpu_.load(cpu, Z80::kStateSize)) return false;
    std::memcpy(ram_.data(), memory, 0xC00);
    std::memcpy(sprite_ram_.data(), memory + 0xC00, 0x400);
    std::memcpy(vram_.data(), memory + 0x1000, 0x400);
    codes_old_ = true;
    nmi_on_ = flags & 1;
    booted_ = flags & 2;
    dma_high_ = flags & 4;
    dma_request_ = flags & 8;
    sprite_bank_ = flags >> 4 & 1;
    palette_bank_ = flags >> 5 & 3;
    joy_ = joy;
    joy_held_ = joy_held;
    dma_addr_ = addr;
    dma_count_ = count;
    dma_mode_ = mode;
    tune_ = tune;
    sound_latch_ = latch;
    p2_ = p2;
    t_ = t;
    sound_t_ = sound_t;
    sample_at_ = sample_at;
    frames_ = frames;
    snd_ = snd;
    std::fill(samples_.begin(), samples_.end(), 0.0f);
    forget_watch();
    draw_all();
    return true;
}

} // namespace ae
