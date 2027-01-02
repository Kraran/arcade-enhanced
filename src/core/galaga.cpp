#include "core/galaga.h"
#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using G = Galaga;
    static const std::vector<RomSet> sets = {
        {"galaga",
         {
             {"gg1_1b.3p", G::kMain + 0x0000, 0x1000, "ca7f5da42d4e76fd89bb0b35198a23c01462fbfe"},
             {"gg1_2b.3m", G::kMain + 0x1000, 0x1000, "ab202aa259c3d332ef13dfb8fc8580ce2a5a253d"},
             {"gg1_3.2m", G::kMain + 0x2000, 0x1000, "481f443aea3ed3504ec2f3a6bfcf3cd47e2f8f81"},
             {"gg1_4b.2l", G::kMain + 0x3000, 0x1000, "ddb8b121903646c320939c7d13f4aa4ebb130378"},
             {"gg1_5b.3f", G::kSub, 0x1000, "e957a581463caac27bc37ca2e2a90f27e4f62b6f"},
             {"gg1_7b.2c", G::kSub2, 0x1000, "44c1a04fba3c7c826ff484185cb881b4b22e6657"},
             {"gg1_9.4l", G::kTiles, 0x1000, "62f1279a784ab2f8218c4137c7accda00e6a3490"},
             {"gg1_11.4d", G::kSprites, 0x1000, "e697c180178cabd1d32483c5d8889a40633f7857"},
             {"gg1_10.4f", G::kSprites + 0x1000, 0x1000, "c340ed8c25e0979629a9a1730edc762bd72d0cff"},
             {"prom-5.5n", G::kColours, 0x20, "1a6dea13b4af155d9cb5b999a75d4f1eb9c71346"},
             {"prom-4.2n", G::kTileLut, 0x100, "0281de86c236c88739297ff712e0a4f5c8bf8ab9"},
             {"prom-3.1c", G::kSpriteLut, 0x100, "cdd4bc1013f5c11984fdc4fd10e2d2e27120c1e5"},
             {"prom-1.1d", G::kWaves, 0x100, "085ada18c498fdb18ecedef0ea8fe9217edb7b46"},
             {"prom-2.5c", G::kTiming, 0x100, "0c4d0bee858b97632411c440bea6948a74759746"},
             {"51xx.bin", G::kMcu51, 0x400, "50de79e0d6a76bda95ffb02fcce369a79e6abfec"},
             {"54xx.bin", G::kMcu54, 0x400, "01bdf984a49e8d0cc8761b2cc162fd6434d5afbe"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x32474147; // "GAG2"

// Event times inside a frame, in CPU cycles from the start of the vertical
// blank (line 224): the blank ends at line 0, the third CPU gets its NMI at
// lines 64 and 192.
constexpr int kSlice = 16;
constexpr int64_t kVblankEnd = 40 * Galaga::kCyclesPerLine;
constexpr int64_t kNmi3a = (40 + 64) * Galaga::kCyclesPerLine;
constexpr int64_t kNmi3b = (40 + 192) * Galaga::kCyclesPerLine;

// The weights of resistor networks driving a colour level from 0 to 255,
// with an optional pull-down; all networks scaled by the loudest one.
void resistor_weights(const std::vector<std::vector<double>>& nets, const std::vector<double>& pulldown,
                      std::vector<std::vector<double>>& out) {
    out.assign(nets.size(), {});
    double max = 0.0;
    for (size_t i = 0; i < nets.size(); ++i) {
        double sum = 0.0;
        for (size_t n = 0; n < nets[i].size(); ++n) {
            double g0 = pulldown[i] > 0 ? 1.0 / pulldown[i] : 1e-12;
            double g1 = 1e-12;
            for (size_t j = 0; j < nets[i].size(); ++j) (j == n ? g1 : g0) += 1.0 / nets[i][j];
            const double r0 = 1.0 / g0, r1 = 1.0 / g1;
            const double v = std::clamp(255.0 * r0 / (r1 + r0), 0.0, 255.0);
            out[i].push_back(v);
            sum += v;
        }
        max = std::max(max, sum);
    }
    const double scale = 255.0 / max;
    for (auto& net : out)
        for (double& w : net) w *= scale;
}

int combine(const std::vector<double>& w, int bits) {
    double v = 0.0;
    for (size_t k = 0; k < w.size(); ++k)
        if (bits >> k & 1) v += w[k];
    return int(v + 0.5);
}

uint16_t lfsr_next(uint16_t s) {
    const uint16_t bit = uint16_t((s ^ (s >> 3) ^ (s >> 5) ^ (s >> 10)) & 1);
    return uint16_t((s >> 1) | (bit << 15));
}

constexpr uint16_t kLfsrSeed = 0x7FFF;
constexpr int kPreVisible = 22 * 256, kPostVisible = 10 * 256; // vertical scroll tied to ground
constexpr int kSpeedOffset[8] = {0, 1, 2, 3, -4, -3, -2, -1};

// MAME's mix: the waveform generator at 0.9 * 10 / 16, the 54xx's circuit at
// 0.9. Scaled so that the generator plays as loud as Pac-Man's.
constexpr double kWsgRoute = 0.9 * 10.0 / 16.0;
constexpr double kNoiseRoute = 0.9;
constexpr float kOutputGain = float(1.0 / kWsgRoute);

} // namespace

// The 54xx's three 4-bit outputs, each through a resistor DAC and an op-amp
// band-pass filter, summed by an op-amp mixer with an output capacitor.
// Component values and models from MAME's galaga_discrete (Derrick
// Renaud, BSD-3-Clause), stepped at 48 kHz as MAME does.
struct Galaga::Filters {
    struct BandPass {
        double r1 = 0, r_total = 0, a1 = 0, a2 = 0, b0 = 0, b1 = 0, b2 = 0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
    static constexpr double kVref = 5.0 * (2.2e3 / (3.3e3 + 2.2e3));
    static constexpr double kVp = 5.0 - 1.5; // op-amp output swing
    std::array<double, 16> dac{};
    std::array<BandPass, 3> bp{};
    double cap_amp = 0.0, exp_amp = 0.0;

    Filters() {
        const double r[4] = {47e3, 22e3, 10e3, 4.7e3};
        double g = 0.0;
        for (double x : r) g += 1.0 / x;
        const double dac_r = 1.0 / g;
        for (int i = 0; i < 16; ++i) {
            double cur = 0.0;
            for (int b = 0; b < 4; ++b)
                if (i >> b & 1) cur += 4.0 / r[b];
            dac[size_t(i)] = cur * dac_r;
        }
        // CHANL1 (54xx output 2), CHANL2 (output 1), CHANL3 (output 0).
        setup(bp[0], dac_r + 100e3, 22e3, 220e3, 0.001e-6, 0.001e-6);
        setup(bp[1], dac_r + 47e3, 10e3, 150e3, 0.01e-6, 0.01e-6);
        setup(bp[2], dac_r + 150e3, 22e3, 470e3, 0.01e-6, 0.01e-6);
        exp_amp = 1.0 - std::exp(-1.0 / kSoundRate / (100e3 * 0.1e-6));
    }

    static void setup(BandPass& f, double r1, double r3, double rf, double c1, double c2) {
        f.r1 = r1;
        f.r_total = 1.0 / (1.0 / r1 + 1.0 / r3);
        const double fc = 1.0 / (2 * std::numbers::pi * std::sqrt(f.r_total * rf * c1 * c2));
        const double d = (c1 + c2) / std::sqrt(rf / f.r_total * c1 * c2);
        const double gain = -rf / f.r_total * c2 / (c1 + c2);
        const double rate = kSoundRate;
        const double two_t = 2.0 * rate;
        const double wc = rate * 2.0 * std::tan(std::numbers::pi * fc / rate);
        const double den = two_t * two_t + d * wc * two_t + wc * wc;
        f.a1 = 2.0 * (-two_t * two_t + wc * wc) / den;
        f.a2 = (two_t * two_t - d * wc * two_t + wc * wc) / den;
        f.b0 = d * wc * two_t / den * gain;
        f.b1 = 0.0;
        f.b2 = -d * wc * two_t / den * gain;
    }

    static double step(BandPass& f, double in) {
        const double v = (in - kVref) / f.r1 * f.r_total;
        double out = -f.a1 * f.y1 - f.a2 * f.y2 + f.b0 * v + f.b1 * f.x1 + f.b2 * f.x2 + kVref;
        f.x2 = f.x1;
        f.x1 = v;
        f.y2 = f.y1;
        out = std::clamp(out, 0.0, kVp);
        f.y1 = out - kVref;
        return out;
    }

    // One sample, in MAME's stream units (before the route gain).
    double step(const std::array<uint8_t, 3>& o) {
        const double c1 = step(bp[0], dac[o[2] & 15]);
        const double c2 = step(bp[1], dac[o[1] & 15]);
        const double c3 = step(bp[2], dac[o[0] & 15]);
        const double i = (kVref - c1) / 33e3 + (kVref - c2) / 33e3 + (kVref - c3) / 10e3;
        double v = i * 3.3e3;
        cap_amp += (v - cap_amp) * exp_amp;
        v -= cap_amp;
        return v * 40800.0 / 32768.0;
    }

    void reset() {
        for (auto& f : bp) f.x1 = f.x2 = f.y1 = f.y2 = 0.0;
        cap_amp = 0.0;
    }

    // The capacitors' charges, for save states.
    static constexpr size_t kValues = 13;
    std::array<double*, kValues> values() {
        return {&bp[0].x1, &bp[0].x2, &bp[0].y1, &bp[0].y2, &bp[1].x1, &bp[1].x2, &bp[1].y1,
                &bp[1].y2, &bp[2].x1, &bp[2].x2, &bp[2].y1, &bp[2].y2, &cap_amp};
    }
};

const GameInfo Galaga::kInfo = {
    "galaga", "Galaga", "Namco", 1981, 9, kScreenWidth, kScreenHeight, kRefreshHz, false, 1, 9999990,
};

uint8_t GalagaDips::dswa() const {
    static constexpr uint8_t kDifficulty[4] = {0x03, 0x00, 0x01, 0x02};
    uint8_t v = uint8_t(0x04 | 0x10 | 0x20 | 0x40 | 0x80); // unused, freeze off, rack test off, upright
    v |= kDifficulty[std::clamp(difficulty, 0, 3)];
    if (!demo_sounds) v |= 0x08;
    return v;
}

uint8_t GalagaDips::dswb() const {
    uint8_t v = 0x07; // one coin, one credit
    v |= uint8_t((std::clamp(bonus, 0, 7)) << 3);
    switch (lives) {
    case 2: break;
    case 4: v |= 0x40; break;
    case 5: v |= 0xC0; break;
    default: v |= 0x80; break;
    }
    return v;
}

Galaga::Galaga() : rom_(kImageSize, 0), filters_(std::make_unique<Filters>()) {
    for (int i = 0; i < 3; ++i)
        cpu_[size_t(i)] = std::make_unique<Z80>(Z80::Bus{
            [this, i](uint16_t a) { return read(i, a); },
            [this, i](uint16_t a, uint8_t v) { write(i, a, v); },
            [](uint16_t) { return uint8_t(0xFF); },
            [](uint16_t, uint8_t) {},
        });
    mcu51_ = std::make_unique<MB88>(
        MB88::Ports{
            [this] { return uint8_t(n51_rw_ << 3 | (n51_port_o_ & 7)); },
            [this](uint8_t v, uint8_t) { n51_port_o_ = v; },
            [](uint8_t) {}, // coin counters, start lamps
            [this](int port) {
                switch (port) {
                case 0: return uint8_t(in0() & 0x0F);
                case 1: return uint8_t(in0() >> 4);
                case 2: return uint8_t(in1() & 0x0F);
                default: return uint8_t(in1() >> 4);
                }
            },
            [](int, uint8_t) {},
        },
        rom_.data() + kMcu51, 0x400);
    mcu54_ = std::make_unique<MB88>(
        MB88::Ports{
            [this] { return uint8_t(n54_cmd_ >> 4); },
            [this](uint8_t v, uint8_t mask) {
                if (mask == 0x0F)
                    n54_out_[0] = v & 0x0F;
                else
                    n54_out_[1] = v >> 4;
            },
            [](uint8_t) {},
            [this](int port) { return port == 0 ? uint8_t(n54_cmd_ & 0x0F) : uint8_t(0); },
            [this](int port, uint8_t v) {
                if (port == 1) n54_out_[2] = v & 0x0F;
            },
        },
        rom_.data() + kMcu54, 0x400);
}

Galaga::~Galaga() = default;

RomLoadResult Galaga::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Galaga::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    mcu51_->set_program(rom_.data() + kMcu51, 0x400);
    mcu54_->set_program(rom_.data() + kMcu54, 0x400);

    // Tiles: 8 x 8, 16 bytes; a byte holds 4 pixels, the high plane in bits
    // 7-4 and the low plane in bits 3-0; the right half of the tile first.
    tiles_.assign(256 * 64, 0);
    for (int t = 0; t < 256; ++t)
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                const uint8_t b = rom_[kTiles + size_t(t) * 16 + (x < 4 ? 8 : 0) + size_t(y)];
                const int k = x & 3;
                tiles_[size_t(t) * 64 + size_t(y) * 8 + size_t(x)] =
                    uint8_t(((b >> (7 - k)) & 1) << 1 | ((b >> (3 - k)) & 1));
            }
    // Sprites: 16 x 16, 64 bytes; columns of 4 pixels at byte offsets 0, 8,
    // 16, 24; rows 8-15 start at byte 32.
    sprites_.assign(128 * 256, 0);
    for (int s = 0; s < 128; ++s)
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                const uint8_t b = rom_[kSprites + size_t(s) * 64 + size_t(x / 4) * 8 + size_t(y < 8 ? y : 32 + y - 8)];
                const int k = x & 3;
                sprites_[size_t(s) * 256 + size_t(y) * 16 + size_t(x)] =
                    uint8_t(((b >> (7 - k)) & 1) << 1 | ((b >> (3 - k)) & 1));
            }

    // The texts: 36 rows of 28 cells upright (as Pac-Man), digits 0-9, A from
    // 0x0A, 0x24 blank. The letters the font lacks take codes 0x80 on (the
    // board draws codes 0-0x7F only).
    text_ = {};
    text_.rows = 36;
    text_.cols = 28;
    for (int urow = 0; urow < 36; ++urow)
        for (int ucol = 0; ucol < 28; ++ucol) {
            const int r2 = 27 - ucol + 2, c2 = urow - 2;
            text_.cell.push_back((c2 & 0x20) ? r2 + ((c2 & 0x1F) << 5) : c2 + (r2 << 5));
        }
    for (int c = 0; c < 10; ++c) text_.decode[size_t(c)] = U'0' + char32_t(c);
    for (int c = 0; c < 26; ++c) text_.decode[size_t(0x0A + c)] = U'A' + char32_t(c);
    text_.decode[0x24] = U' ';
    text_.decode[0x26] = U'-';
    text_.decode[0x2A] = U'.';
    text_.decode[0x2C] = U'!';
    text_.decode[0x29] = U'%';
    text_.blank = 0x24;
    text_.extra_base = 0x80;
    text_.extra = missing_letters(galaga_phrases(), text_.decode);
    std::vector<uint8_t> extra;
    append_glyph_tiles(extra, text_.extra, tile_ink(&tiles_[0x0A * 64]), [](int x, int y, int& ux, int& uy) {
        ux = 7 - y;
        uy = x;
    });
    std::copy(extra.begin(), extra.begin() + std::min<std::ptrdiff_t>(std::ptrdiff_t(extra.size()), 128 * 64),
              tiles_.begin() + 0x80 * 64);
    text_frame_ = ~uint64_t(0);

    // Colours: 1 k, 470, 220 ohms for red and green, 470, 220 for blue.
    std::vector<std::vector<double>> w;
    resistor_weights({{1000, 470, 220}, {1000, 470, 220}, {470, 220}}, {0, 0, 0}, w);
    for (int i = 0; i < 32; ++i) {
        const uint8_t v = rom_[kColours + size_t(i)];
        palette_[size_t(i)] = uint32_t(combine(w[0], v & 7) << 16 | combine(w[1], v >> 3 & 7) << 8 | combine(w[2], v >> 6 & 3));
    }
    // The stars: two bits each, the 1 k resistor of red and green unused
    // (it pulls down).
    resistor_weights({{470, 220}, {470, 220}, {470, 220}}, {1000, 1000, 0}, w);
    for (int i = 0; i < 64; ++i)
        star_palette_[size_t(i)] =
            uint32_t(combine(w[0], i & 3) << 16 | combine(w[1], i >> 2 & 3) << 8 | combine(w[2], i >> 4 & 3));
    reset();
}

void Galaga::reset() {
    for (auto& c : cpu_) c->reset();
    mcu51_->reset();
    mcu54_->reset();
    vram_.fill(0);
    text_frame_ = ~uint64_t(0);
    for (auto& r : ram_) r.fill(0);
    misc_.fill(0);
    video_.fill(0);
    sound_regs_.fill(0);
    voice_acc_.fill(0);
    voice_acc_f_.fill(0.0f);
    pan_.fill(0.0f);
    noise_pan_ = 0.0f;
    sound_req_.fill(false);
    places_ = {};
    shot_place_ = hit_place_ = death_place_ = 0.0f;
    shot_frame_ = hit_frame_ = death_frame_ = 0;
    shot_age_.fill(0);
    shot_x_.fill(0);
    sprite_code_.fill(0);
    cpu_time_.fill(0);
    irq_.fill(false);
    vblank_ = false;
    n06_control_ = 0;
    n06_state_ = false;
    n06_stretch_ = false;
    n06_next_ = -1;
    n06_period_ = 0;
    n51_port_o_ = n51_rw_ = n54_cmd_ = 0;
    n54_out_.fill(0);
    lfsr_ = kLfsrSeed;
    star_enable_ = star_set_a_ = star_set_b_ = 0;
    star_pre_ = star_post_ = 0;
    star_frame_.assign(size_t(kNativeWidth) * kNativeHeight, 0xFF);
    now_ = 0;
    star_scroll_ = 0;
    last_star_step_ = 0;
    frames_ = 0;
    booted_ = false;
    filters_->reset();
    wsg_acc_ = 0.0f;
    wsg_count_ = 0;
    wsg_out_.clear();
    noise_out_.clear();
}

uint8_t Galaga::in0() const {
    // Active low: right in bit 1, left in bit 3 (the cocktail side in 5 and 7).
    uint8_t v = 0xFF;
    if (inputs.p1_right && !inputs.p1_left) v &= uint8_t(~0x02);
    if (inputs.p1_left && !inputs.p1_right) v &= uint8_t(~0x08);
    return v;
}

uint8_t Galaga::in1() const {
    // Fire, (cocktail fire), start 1, start 2, coin 1, coin 2, service, test.
    uint8_t v = 0xFF;
    if (inputs.p1_fire) v &= uint8_t(~0x01);
    if (inputs.start1) v &= uint8_t(~0x04);
    if (inputs.start2) v &= uint8_t(~0x08);
    if (inputs.coin) v &= uint8_t(~0x10);
    return v;
}

uint8_t Galaga::peek(uint16_t addr) const {
    if (addr >= 0x8000 && addr < 0x8800) return vram_[addr & 0x7FF];
    if (addr >= 0x8800 && addr < 0x9C00 && (addr & 0x400) == 0) return ram_[size_t((addr - 0x8800) >> 11)][addr & 0x3FF];
    return 0;
}

void Galaga::poke(uint16_t addr, uint8_t v) {
    if (addr >= 0x8000 && addr < 0x8800) vram_[addr & 0x7FF] = v;
    else if (addr >= 0x8800 && addr < 0x9C00 && (addr & 0x400) == 0) ram_[size_t((addr - 0x8800) >> 11)][addr & 0x3FF] = v;
}

uint8_t Galaga::read(int cpu, uint16_t addr) {
    if (addr < 0x4000) {
        static constexpr uint32_t kBase[3] = {kMain, kSub, kSub2};
        const uint32_t size = cpu == 0 ? 0x4000 : 0x1000;
        return addr < size ? rom_[kBase[cpu] + addr] : 0;
    }
    if (addr >= 0x8000 && addr < 0x9C00) return peek(addr);
    if (addr >= 0x6800 && addr < 0x6808) {
        const int bit = addr & 7;
        return uint8_t((dips.dswb() >> bit & 1) | (dips.dswa() >> bit & 1) << 1);
    }
    if (addr >= 0x7000 && addr < 0x7100) return n06_data_read();
    if (addr == 0x7100) return n06_control_;
    return 0;
}

void Galaga::write(int cpu, uint16_t addr, uint8_t v) {
    if (addr >= 0x8000 && addr < 0x9C00) {
        poke(addr, v);
        // A sound effect asked of the sound CPU (which clears the flag).
        if (cpu != 2 && v && booted_ && addr >= kSoundFlags && addr < kSoundFlags + 32) sound_req_[addr - kSoundFlags] = true;
    } else if (addr >= 0x6800 && addr < 0x6820) {
        sound_regs_[addr & 0x1F] = v & 0x0F;
    } else if (addr >= 0x6820 && addr < 0x6828) {
        misc_latch(addr & 7, v & 1);
    } else if (addr >= 0x7000 && addr < 0x7100) {
        n06_data_write(v);
    } else if (addr == 0x7100) {
        n06_control(v);
    } else if (addr >= 0xA000 && addr < 0xA008) {
        video_[addr & 7] = v & 1;
    }
}

void Galaga::misc_latch(int bit, bool v) {
    const bool was = misc_[size_t(bit)] != 0;
    misc_[size_t(bit)] = v ? 1 : 0;
    switch (bit) {
    case 0: if (!v) irq_[0] = false; break;
    case 1: if (!v) irq_[1] = false; break;
    case 3:
        // Reset of the two other CPUs and the custom chips (active low):
        // they start from the beginning when it is released.
        if (v && !was) {
            cpu_[1]->reset();
            cpu_[2]->reset();
            mcu51_->reset();
            mcu54_->reset();
            for (size_t k = 1; k < cpu_time_.size(); ++k) cpu_time_[k] = std::max(cpu_time_[k], cpu_time_[0]);
        }
        break;
    default: break;
    }
}

void Galaga::n06_control(uint8_t v) {
    n06_control_ = v;
    if ((v & 0xE0) == 0) {
        n06_next_ = -1;
        n06_state_ = false;
        mcu51_->set_irq(false);
        mcu54_->set_irq(false);
        return;
    }
    n06_stretch_ = (v & 0x10) != 0;
    // The chip's clock is 48 kHz (64 CPU cycles), divided by 2^n; the timer
    // toggles twice a period, from the next clock edge.
    const int divisor = 1 << ((v >> 5) & 7);
    n06_period_ = 32 * divisor;
    const int64_t now = now_ + cpu_time_[0];
    n06_next_ = (now / 64 + 1) * 64;
}

void Galaga::n06_tick() {
    n06_state_ = !n06_state_;
    if (n06_state_) n51_rw_ = (n06_control_ >> 4) & 1;
    if (n06_state_ && !n06_stretch_) cpu_time_[0] += cpu_[0]->nmi();
    n06_stretch_ = false;
    if (misc_[3]) {
        mcu51_->set_irq((n06_control_ & 1) && n06_state_);
        mcu54_->set_irq((n06_control_ & 8) && n06_state_);
    }
    n06_next_ += n06_period_;
}

uint8_t Galaga::n06_data_read() const {
    if (!(n06_control_ & 0x10)) return 0;
    uint8_t v = 0xFF;
    if (n06_control_ & 1) v &= n51_port_o_;
    return v;
}

void Galaga::n06_data_write(uint8_t v) {
    if (n06_control_ & 0x10) return;
    if (n06_control_ & 1) n51_port_o_ = v;
    if (n06_control_ & 8) n54_cmd_ = v;
}

void Galaga::vblank(bool on) {
    vblank_ = on;
    if (on) {
        if (misc_[0]) irq_[0] = true;
        if (misc_[1]) irq_[1] = true;
    } else {
        // The 05xx takes its speed and star sets at the end of the blank.
        const int speed = video_[2] << 2 | video_[1] << 1 | video_[0];
        star_pre_ = uint16_t(kPreVisible + kSpeedOffset[speed]);
        star_post_ = uint16_t(kPostVisible);
        star_set_a_ = video_[3];
        star_set_b_ = uint8_t(video_[4] | 2);
        if (!video_[5]) lfsr_ = kLfsrSeed;
        star_enable_ = video_[5];
    }
    // The 51xx's timer counts the start of each blank (TC falls).
    if (misc_[3]) mcu51_->set_tc(!on);
}

void Galaga::sound_tick_wsg() {
    // The waveform generator at 96 kHz, as Pac-Man's.
    float s = 0.0f;
    const uint8_t* r = sound_regs_.data();
    for (int ch = 0; ch < 3; ++ch) {
        const int vol = r[0x15 + ch * 5];
        if (!vol) continue;
        uint32_t freq = ch == 0 ? r[0x10] : 0;
        freq |= uint32_t(r[0x11 + ch * 5]) << 4 | uint32_t(r[0x12 + ch * 5]) << 8 | uint32_t(r[0x13 + ch * 5]) << 12 |
                uint32_t(r[0x14 + ch * 5]) << 16;
        const int wave = r[0x05 + ch * 5] & 7;
        uint32_t& acc = voice_acc_[size_t(ch)];
        const int sample = (rom_[kWaves + size_t(wave) * 32 + ((acc >> 15) & 31)] & 0x0F) - 8;
        s += float(sample * vol) / 384.0f;
        voice_acc_f_[size_t(ch)] += float(sample * vol) / 384.0f;
        acc += freq;
    }
    wsg_acc_ += s;
    ++wsg_count_;
}

void Galaga::sound_tick_out() {
    wsg_out_.push_back(wsg_count_ ? wsg_acc_ / float(wsg_count_) * float(kWsgRoute) : 0.0f);
    for (size_t ch = 0; ch < 3; ++ch) {
        voice_out_[ch].push_back(wsg_count_ ? voice_acc_f_[ch] / float(wsg_count_) * float(kWsgRoute) : 0.0f);
        voice_acc_f_[ch] = 0.0f;
    }
    wsg_acc_ = 0.0f;
    wsg_count_ = 0;
    noise_out_.push_back(float(filters_->step(n54_out_) * kNoiseRoute));
}

void Galaga::advance_stars() {
    std::fill(star_frame_.begin(), star_frame_.end(), uint16_t(0xFF));
    last_star_step_ = star_enable_ ? -1 - (int(star_pre_) - kPreVisible) : 0;
    star_scroll_ += last_star_step_;
    if (!star_enable_) return;
    for (int k = 0; k < std::max<int>(star_pre_, 1); ++k) lfsr_ = lfsr_next(lfsr_);
    for (int y = 0; y < kNativeHeight; ++y)
        for (int x = 16; x < 16 + 256; ++x) {
            if ((lfsr_ & 0xFA14) == 0x7800) {
                const uint8_t set = uint8_t((lfsr_ >> 10 & 1) << 1 | (lfsr_ >> 8 & 1));
                if ((set == star_set_a_ || set == star_set_b_) && x < 272) {
                    uint8_t c = uint8_t((lfsr_ >> 5) & 0x7);
                    c |= uint8_t((lfsr_ << 3) & 0x18);
                    c |= uint8_t((lfsr_ << 2) & 0x20);
                    star_frame_[size_t(y) * kNativeWidth + size_t(x)] = uint16_t(~c & 0x3F);
                }
            }
            lfsr_ = lfsr_next(lfsr_);
        }
    for (int k = 0; k < std::max<int>(star_post_, 1); ++k) lfsr_ = lfsr_next(lfsr_);
}

void Galaga::run_frame() {
    wsg_out_.clear();
    noise_out_.clear();
    for (auto& v : voice_out_) v.clear();
    sound_req_.fill(false);
    vblank(true);
    for (int64_t t = 0; t < kCyclesPerFrame; t += kSlice) {
        if (t == kVblankEnd) vblank(false);
        if ((t == kNmi3a || t == kNmi3b) && misc_[3] && !misc_[2]) cpu_time_[2] += cpu_[2]->nmi();
        while (n06_next_ >= 0 && n06_next_ <= now_ + t) n06_tick();

        const int64_t end = t + kSlice;
        for (int i = 0; i < 3; ++i) {
            int64_t& ct = cpu_time_[size_t(i)];
            if (i > 0 && !misc_[3]) {
                ct = std::max(ct, end);
                continue;
            }
            Z80& cpu = *cpu_[size_t(i)];
            while (ct < end) {
                int used = 0;
                if (i < 2 && irq_[size_t(i)]) used = cpu.interrupt(0xFF);
                if (!used) used = cpu.step();
                ct += used;
            }
        }
        for (int m = 0; m < 2; ++m) {
            int64_t& ct = cpu_time_[size_t(3 + m)];
            if (!misc_[3]) {
                ct = std::max(ct, end);
                continue;
            }
            MB88& mcu = m == 0 ? *mcu51_ : *mcu54_;
            while (ct < end) ct += int64_t(mcu.step()) * 12; // 1.536 MHz / 6: 12 CPU cycles a cycle
        }
        if ((end & 31) == 0) sound_tick_wsg();
        if ((end & 63) == 0) sound_tick_out();
    }
    for (auto& ct : cpu_time_) ct -= kCyclesPerFrame;
    now_ += kCyclesPerFrame;
    advance_stars();
    ++frames_;
    // Power on: the ROM and RAM tests, the cross hatch, then the RAM is
    // cleared and the attract mode turns the stars on.
    if (!booted_ && misc_[3] && video_[5]) {
        booted_ = true;
        show_high_score(); // ours, not the game's 20000
    }
    if (booted_) hold_table();
    update_sound_places();
}

GalagaEvents GalagaWatcher::update(const Galaga& g) {
    GalagaEvents ev;
    if (!g.game_running()) {
        valid_ = false;
        return ev;
    }
    const auto& req = g.sound_requests();
    const uint8_t reserve = g.peek(Galaga::kReserve), player = g.peek(Galaga::kPlayerUp);
    ev.shot = req[Galaga::kShotFlag];
    if (req[Galaga::kDeathFlag]) {
        ev.death = true;
        // The reserve still counts the fighters left after this one.
        const bool two = g.peek(Galaga::kTwoPlayers) != 0;
        ev.last_life = (reserve == 0 || reserve == 0xFF) && (!two || g.peek(Galaga::kOtherReserve) == 0xFF);
    }
    // A bonus fighter: one more in reserve for the same player.
    if (valid_ && player == player_ && reserve != 0xFF && reserve_ != 0xFF && reserve == reserve_ + 1) ev.extra_life = true;
    reserve_ = reserve;
    player_ = player;
    valid_ = true;
    return ev;
}

float Galaga::stereo_position(int x_byte) {
    // As the fighter: 0x11 at the left edge, 0xE1 at the right one.
    return std::clamp(float(x_byte - 0x79) / float(0xE1 - 0x79), -1.0f, 1.0f);
}

void Galaga::update_sound_places() {
    // Sprites: code at 8B80 + 2 x slot, first coordinate byte at 9380 + 2 x slot.
    auto code = [&](int slot) { return peek(uint16_t(0x8B80 + 2 * slot)) & 0x7F; };
    auto xbyte = [&](int slot) { return peek(uint16_t(0x9380 + 2 * slot)); };
    if (const auto f = fighter_place()) places_.fighter = *f;
    if (sound_req_[kShotFlag]) {
        shot_place_ = places_.fighter;
        shot_frame_ = frames_;
    }
    bool hit = false;
    for (int i = kFirstHitFlag; i <= kLastHitFlag; ++i) hit |= sound_req_[size_t(i)];
    if (hit) {
        // Where the player's shot that hit was last seen; refined below
        // when the explosion shows (a few frames later).
        // The shot that hit is taken off the screen two frames later: until
        // then, the shot in flight the longest (the higher one).
        hit_frame_ = frames_;
        int best = -1;
        for (int k = 0; k < 2; ++k)
            if (shot_x_[size_t(k)] && (best < 0 || shot_age_[size_t(k)] > shot_age_[size_t(best)])) best = k;
        if (best >= 0) hit_place_ = stereo_position(shot_x_[size_t(best)]);
    }
    for (int slot = 0; slot < 64; ++slot) {
        const int c = code(slot);
        // An enemy's explosion starts with sprite 0x41.
        if (c == 0x41 && sprite_code_[size_t(slot)] != 0x41 && hit_frame_ && frames_ - hit_frame_ <= 8)
            hit_place_ = stereo_position(xbyte(slot));
        sprite_code_[size_t(slot)] = uint8_t(c);
    }
    for (int k = 0; k < 2; ++k) {
        const uint8_t x = xbyte(50 + k);
        if (shot_x_[size_t(k)] && !x && hit_frame_ && frames_ - hit_frame_ <= 3)
            hit_place_ = stereo_position(shot_x_[size_t(k)]);
        shot_age_[size_t(k)] = x ? shot_age_[size_t(k)] + 1 : 0;
        shot_x_[size_t(k)] = x;
    }
    if (sound_req_[kDeathFlag]) {
        death_place_ = places_.fighter;
        death_frame_ = frames_;
    }
    auto recent = [&](uint64_t at, uint64_t frames) { return at && frames_ - at < frames; };
    places_.voice[0] = 0.0f;
    places_.voice[1] = recent(hit_frame_, 30) ? hit_place_ : 0.0f;
    places_.voice[2] = recent(shot_frame_, 40) ? shot_place_ : 0.0f;
    places_.noise = recent(death_frame_, 150) ? death_place_ : 0.0f;
}

int Galaga::star_step(int speed) {
    // The LFSR runs 65536 + offset clocks a frame over a period of 65535:
    // each frame the field starts 1 + offset pixels further, on a line that
    // runs down the screen.
    return -1 - kSpeedOffset[speed & 7];
}

std::optional<float> Galaga::fighter_place() const {
    const int x = peek(kFighterX);
    if (!x) return std::nullopt;
    return std::clamp(float(x - 0x79) / float(0xE1 - 0x79), -1.0f, 1.0f);
}

int Galaga::turned_pen(int code, bool fx, bool fy, double c, double sn, double u, double v) const {
    const double du = u - 8.0, dv = v - 8.0;
    const double su = c * du + sn * dv + 8.0, sv = -sn * du + c * dv + 8.0;
    if (su < 0.0 || sv < 0.0 || su >= 16.0 || sv >= 16.0) return -1;
    const int x = int(su), y = int(sv);
    return sprites_[size_t(code & 0x7F) * 256 + size_t(fy ? 15 - y : y) * 16 + size_t(fx ? 15 - x : x)];
}

namespace {
// One box blur pass (radius r) over a w x h picture of 3 floats a pixel,
// along its rows (horiz) or columns, the edges repeated.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
void box_blur(const float* in, float* out, int w, int h, int r, bool horiz) {
    const int n = horiz ? w : h, m = horiz ? h : w;
    const long step = horiz ? 3 : long(w) * 3, lane = horiz ? long(w) * 3 : 3;
    const float inv = 1.0f / float(2 * r + 1);
    // Prefix sums over the line padded by r repeated edge values each side.
    std::vector<float> sums(static_cast<size_t>(n + 2 * r + 1), 0.0f);
    for (int j = 0; j < m; ++j)
        for (int ch = 0; ch < 3; ++ch) {
            const long base = long(j) * lane + ch;
            for (int p = 0; p < n + 2 * r; ++p) {
                const int src = std::clamp(p - r, 0, n - 1);
                sums[size_t(p) + 1] = sums[size_t(p)] + in[base + long(src) * step];
            }
            for (int i = 0; i < n; ++i) out[base + long(i) * step] = (sums[size_t(i + 2 * r + 1)] - sums[size_t(i)]) * inv;
        }
}
} // namespace

int Galaga::drawn_pen(int code, int flips, int x, int y) const {
    const bool fx = flips & 1, fy = flips & 2;
    const int sizex = (flips >> 2) & 1, sizey = (flips >> 3) & 1;
    static constexpr int kPart[2][2] = {{0, 1}, {2, 3}};
    const int px = x >> 4, py = y >> 4;
    if (px > sizex || py > sizey || x < 0 || y < 0) return 0;
    const int c = code + kPart[py ^ (sizey * fy)][px ^ (sizex * fx)];
    const int u = x & 15, v = y & 15;
    return sprites_[size_t(c & 0x7F) * 256 + size_t(fy ? 15 - v : v) * 16 + size_t(fx ? 15 - u : u)];
}

bool Galaga::pen_rgb(int colour, int pen, uint32_t& rgb) const {
    const int c = rom_[kSpriteLut + size_t((colour & 0x3F) * 4 + (pen & 3))] & 0x0F;
    if (c == 0x0F) return false;
    rgb = palette_[size_t(c)];
    return true;
}

Galaga::Placement Galaga::placement() const {
    // As the video hardware places them: 64 entries, two bytes in each of
    // the three RAMs at 0x380.
    Placement p;
    const auto& s2 = ram_[1];
    const auto& s3 = ram_[2];
    for (int i = 0; i < 64; ++i) {
        const size_t offs = 0x380 + size_t(i) * 2;
        const int sizey = (s3[offs] >> 3) & 1;
        p.x[size_t(i)] = s2[offs + 1] - 40 + 0x100 * (s3[offs + 1] & 3);
        p.y[size_t(i)] = ((256 - s2[offs] + 1 - 16 * sizey) & 0xFF) - 32;
    }
    return p;
}

void Galaga::render_rgb(uint32_t* out) const { render_scaled(out, 1, placement(), 0.0); }

void Galaga::render_scaled(uint32_t* out, int k, const Placement& pl, double star_shift) const {
    const int NW = kNativeWidth * k, NH = kNativeHeight * k;
    static thread_local std::vector<uint32_t> native;
    native.assign(size_t(NW) * size_t(NH), 0);
    if (draw_stars) {
        // Each star a k x k block, moved back along its line by star_shift.
        const int shift = int(std::lround(star_shift * k));
        for (int y = 0; y < kNativeHeight; ++y)
            for (int x = 0; x < kNativeWidth; ++x) {
                const uint16_t st = star_frame_[size_t(y) * kNativeWidth + size_t(x)];
                if (st == 0xFF) continue;
                const uint32_t c = star_palette_[st & 63];
                const int x0 = x * k - shift;
                for (int dy = 0; dy < k; ++dy)
                    for (int dx = 0; dx < k; ++dx) {
                        const int nx = x0 + dx;
                        if (nx >= 16 * k && nx < 272 * k) native[size_t(y * k + dy) * size_t(NW) + size_t(nx)] = c;
                    }
            }
    }

    // Sprites: 64 entries, two bytes in each of the three RAMs at 0x380.
    const uint8_t* lut = rom_.data() + kSpriteLut;
    const auto& s1 = ram_[0];
    const auto& s3 = ram_[2];
    for (int i = 0; i < 64; ++i) {
        const size_t offs = 0x380 + size_t(i) * 2;
        const int code = s1[offs] & 0x7F;
        const int colour = s1[offs + 1] & 0x3F;
        const bool fx = s3[offs] & 1, fy = s3[offs] & 2;
        const int sizex = (s3[offs] >> 2) & 1, sizey = (s3[offs] >> 3) & 1;
        const int sx = int(std::lround(pl.x[size_t(i)] * k)), sy = int(std::lround(pl.y[size_t(i)] * k));
        if (pl.morph[size_t(i)]) {
            // Between two pictures: each pixel on its way, a k x k block on the fine grid.
            const double a = pl.morph_t[size_t(i)];
            const int colour_from = pl.morph_colour[size_t(i)] & 0x3F;
            for (const MorphPixel& m : *pl.morph[size_t(i)]) {
                const int pen = a < 0.5 ? lut[colour_from * 4 + m.pen_from] & 0x0F : lut[colour * 4 + m.pen_to] & 0x0F;
                if (pen == 0x0F) continue;
                const int x0 = sx + int(std::lround((m.fx + (m.tx - m.fx) * a) * k));
                const int y0 = sy + int(std::lround((m.fy + (m.ty - m.fy) * a) * k));
                for (int ny = std::max(y0, 0); ny < std::min(y0 + k, NH); ++ny)
                    for (int nx = std::max(x0, 0); nx < std::min(x0 + k, NW); ++nx)
                        native[size_t(ny) * size_t(NW) + size_t(nx)] = palette_[size_t(pen)];
            }
            continue;
        }
        if (pl.angle[size_t(i)] != 0.0 && !sizex && !sizey) {
            // Turned between two of the game's poses: each pixel of a box
            // that holds the turned picture, sampled back in the picture.
            const double ca = std::cos(pl.angle[size_t(i)]), sa = std::sin(pl.angle[size_t(i)]);
            const int pad = 4 * k;
            for (int py = -pad; py < 16 * k + pad; ++py) {
                const int ny = sy + py;
                if (ny < 0 || ny >= NH) continue;
                for (int qx = -pad; qx < 16 * k + pad; ++qx) {
                    const int nx = sx + qx;
                    if (nx < 0 || nx >= NW) continue;
                    const int pen = turned_pen(code, fx, fy, ca, sa, (qx + 0.5) / k, (py + 0.5) / k);
                    if (pen < 0) continue;
                    const int c = lut[colour * 4 + pen] & 0x0F;
                    if (c != 0x0F) native[size_t(ny) * size_t(NW) + size_t(nx)] = palette_[size_t(c)];
                }
            }
            continue;
        }
        static constexpr int kPart[2][2] = {{0, 1}, {2, 3}};
        for (int y = 0; y <= sizey; ++y)
            for (int x = 0; x <= sizex; ++x) {
                const int c = code + kPart[y ^ (sizey * fy)][x ^ (sizex * fx)];
                const uint8_t* px = &sprites_[size_t(c & 0x7F) * 256];
                const int x0 = sx + 16 * k * x, y0 = sy + 16 * k * y;
                for (int py = 0; py < 16 * k; ++py) {
                    const int ny = y0 + py;
                    if (ny < 0 || ny >= NH) continue;
                    const int srcy = fy ? 15 - py / k : py / k;
                    for (int qx = 0; qx < 16 * k; ++qx) {
                        const int nx = x0 + qx;
                        if (nx < 0 || nx >= NW) continue;
                        const int sxp = qx / k;
                        const int pen = lut[colour * 4 + px[srcy * 16 + (fx ? 15 - sxp : sxp)]] & 0x0F;
                        if (pen != 0x0F) native[size_t(ny) * size_t(NW) + size_t(nx)] = palette_[size_t(pen)];
                    }
                }
            }
    }

    for (const Placement::Spark& sp : pl.sparks) {
        if (sp.radius > 0.0f) {
            // A soft glow: light added, falling off smoothly to the rim.
            const double r = double(sp.radius) * k, cxk = sp.x * k, cyk = sp.y * k;
            const int ya = std::max(int(std::floor(cyk - r)), 0), yb = std::min(int(std::ceil(cyk + r)), NH - 1);
            const int xa = std::max(int(std::floor(cxk - r)), 0), xb = std::min(int(std::ceil(cxk + r)), NW - 1);
            const double sr = double((sp.rgb >> 16) & 255) * sp.alpha, sg = double((sp.rgb >> 8) & 255) * sp.alpha,
                         sb = double(sp.rgb & 255) * sp.alpha;
            for (int ny = ya; ny <= yb; ++ny)
                for (int nx = xa; nx <= xb; ++nx) {
                    const double dx = (nx + 0.5 - cxk) / r, dy = (ny + 0.5 - cyk) / r, d2 = dx * dx + dy * dy;
                    if (d2 >= 1.0) continue;
                    const double w = (1.0 - d2) * (1.0 - d2);
                    uint32_t& dst = native[size_t(ny) * size_t(NW) + size_t(nx)];
                    auto add = [&](int sh, double v) {
                        return uint32_t(std::min(255.0, double((dst >> sh) & 255) + v * w)) << sh;
                    };
                    dst = add(16, sr) | add(8, sg) | add(0, sb);
                }
            continue;
        }
        const int x0 = int(std::lround(sp.x * k)), y0 = int(std::lround(sp.y * k));
        for (int ny = std::max(y0, 0); ny < std::min(y0 + k, NH); ++ny)
            for (int nx = std::max(x0, 0); nx < std::min(x0 + k, NW); ++nx) native[size_t(ny) * size_t(NW) + size_t(nx)] = sp.rgb;
    }

    // "CREDIT" and its number, on one of the two bottom rows (upright),
    // whose cells are stored at 0x02-0x1D and 0x22-0x3D right to left
    // (letters: 0x0A is A).
    std::array<bool, 0x40> hidden{};
    if (hide_credit_text)
        for (int base : {0x00, 0x20}) {
            static constexpr uint8_t kWord[] = {0x0C, 0x1B, 0x0E, 0x0D, 0x12, 0x1D};
            for (int start = 27; start >= 5; --start) {
                bool match = true;
                for (int j = 0; j < 6 && match; ++j) match = vram_[size_t(base + 2 + start - j)] == kWord[j];
                if (!match) continue;
                int j = 0;
                for (; j < 6; ++j) hidden[size_t(base + 2 + start - j)] = true;
                for (int n = 0; n < 4 && start - j >= 0; ++n, ++j) hidden[size_t(base + 2 + start - j)] = true;
                break;
            }
        }

    // Playfield on top: 36 columns x 28 rows, the pen 15 transparent.
    const uint8_t* tlut = rom_.data() + kTileLut;
    std::array<int16_t, 0x400> fade{};
    fade.fill(-1);
    for (size_t j = 0; j < pl.tile_fades.size(); ++j)
        if (pl.tile_fades[j].offs >= 0 && pl.tile_fades[j].offs < 0x400) fade[size_t(pl.tile_fades[j].offs)] = int16_t(j);
    // The beam's light, gathered apart and spread (blurred) over the picture.
    static thread_local std::vector<float> glow;
    int gx0 = NW, gy0 = NH, gx1 = -1, gy1 = -1;
    if (pl.beam_glow > 0.0f) glow.assign(size_t(NW) * size_t(NH) * 3, 0.0f);
    for (int col = 0; col < 36; ++col)
        for (int row = 0; row < 28; ++row) {
            const int r2 = row + 2, c2 = col - 2;
            const int offs = (c2 & 0x20) ? r2 + ((c2 & 0x1F) << 5) : c2 + (r2 << 5);
            if (offs < 0x40 && hidden[size_t(offs)]) continue;
            int code = shown_code(offs);
            int colour = shown_colour(offs) & 0x3F;
            float alpha = 1.0f;
            if (fade[size_t(offs)] >= 0) {
                const Placement::TileFade& tf = pl.tile_fades[size_t(fade[size_t(offs)])];
                code = tf.code;
                colour = tf.colour & 0x3F;
                alpha = std::clamp(tf.alpha, 0.0f, 1.0f);
                if (alpha <= 0.0f) continue;
            }
            const bool beam = pl.beam_glow > 0.0f && code >= 0x4E && code < 0x80; // 0x80 on: translated letters
            const uint8_t* px = &tiles_[size_t(code) * 64];
            for (int y = 0; y < 8 * k; ++y) {
                const size_t line = size_t(row * 8 * k + y) * size_t(NW) + size_t(col * 8 * k);
                uint32_t* dst = &native[line];
                for (int x = 0; x < 8 * k; ++x) {
                    const int pen = tlut[colour * 4 + px[(y / k) * 8 + x / k]] & 0x0F;
                    if (pen == 0x0F) continue;
                    const uint32_t c = palette_[size_t(16 + pen)];
                    if (alpha >= 1.0f) {
                        dst[x] = c;
                    } else {
                        auto mix = [&](int sh) {
                            const float v = float((dst[x] >> sh) & 255) * (1.0f - alpha) + float((c >> sh) & 255) * alpha;
                            return uint32_t(std::lround(v)) << sh;
                        };
                        dst[x] = mix(16) | mix(8) | mix(0);
                    }
                    if (beam) {
                        float* gp = &glow[(line + size_t(x)) * 3];
                        gp[0] += float((c >> 16) & 255) * alpha;
                        gp[1] += float((c >> 8) & 255) * alpha;
                        gp[2] += float(c & 255) * alpha;
                        gx0 = std::min(gx0, col * 8 * k + x);
                        gx1 = std::max(gx1, col * 8 * k + x);
                        gy0 = std::min(gy0, row * 8 * k + y);
                        gy1 = std::max(gy1, row * 8 * k + y);
                    }
                }
            }
        }
    if (gx1 >= 0) {
        // Two box blurs of 3 game pixels each way (close to a Gaussian),
        // added over the picture.
        const int r = 3 * k / 2 + 1;
        gx0 = std::max(gx0 - 2 * r, 0);
        gy0 = std::max(gy0 - 2 * r, 0);
        gx1 = std::min(gx1 + 2 * r, NW - 1);
        gy1 = std::min(gy1 + 2 * r, NH - 1);
        const int w = gx1 - gx0 + 1, h = gy1 - gy0 + 1;
        std::vector<float> a(size_t(w) * size_t(h) * 3), b(a.size());
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (int ch = 0; ch < 3; ++ch)
                    a[(size_t(y) * size_t(w) + size_t(x)) * 3 + size_t(ch)] =
                        glow[((size_t(gy0 + y) * size_t(NW)) + size_t(gx0 + x)) * 3 + size_t(ch)];
        auto pass = [&](const std::vector<float>& in, std::vector<float>& out, bool horiz) {
            box_blur(in.data(), out.data(), w, h, r, horiz);
        };
        pass(a, b, true);
        pass(b, a, false);
        pass(a, b, true);
        pass(b, a, false);
        const float s = pl.beam_glow;
        for (int y = 0; y < h; ++y) {
            uint32_t* row = &native[size_t(gy0 + y) * size_t(NW) + size_t(gx0)];
            for (int x = 0; x < w; ++x) {
                const float* g = &a[(size_t(y) * size_t(w) + size_t(x)) * 3];
                auto add = [&](int sh, float v) {
                    return uint32_t(std::min(255.0f, float((row[x] >> sh) & 255) + v * s)) << sh;
                };
                row[x] = add(16, g[0]) | add(8, g[1]) | add(0, g[2]);
            }
        }
    }

    // Upright: the monitor is turned a quarter clockwise.
    const int UW = kScreenWidth * k, UH = kScreenHeight * k;
    for (int uy = 0; uy < UH; ++uy)
        for (int ux = 0; ux < UW; ++ux)
            out[size_t(uy) * size_t(UW) + size_t(ux)] = native[size_t(NH - 1 - ux) * size_t(NW) + size_t(uy)];
}

void Galaga::mix_sound(float* out, int frames, int rate) {
    const size_t n = wsg_out_.size();
    if (!n || frames <= 0) return;
    const double step = double(n) / frames;
    if (stereo_ > 0.0f) {
        // Each voice, and the 54xx, at its place, with constant power; a
        // move glides.
        const float glide = rate > 0 ? 1.0f / (kPanGlideSeconds * float(rate)) : 1.0f;
        for (int j = 0; j < frames; ++j) {
            const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
            float left = 0.0f, right = 0.0f, g[2];
            auto place = [&](const std::vector<float>& src, float& pan, float to) {
                pan += (to - pan) * std::min(glide, 1.0f);
                float sum = 0.0f;
                for (size_t k = a; k < b && k < src.size(); ++k) sum += src[k];
                const float v = sum / float(b - a) * kOutputGain;
                pan_gains(pan * stereo_, g);
                left += v * g[0];
                right += v * g[1];
            };
            for (size_t ch = 0; ch < 3; ++ch) place(voice_out_[ch], pan_[ch], places_.voice[ch]);
            place(noise_out_, noise_pan_, places_.noise);
            out[2 * j] += left;
            out[2 * j + 1] += right;
        }
        return;
    }
    for (int j = 0; j < frames; ++j) {
        const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
        float sum = 0.0f;
        for (size_t k = a; k < b && k < n; ++k) sum += wsg_out_[k] + noise_out_[k];
        const float v = sum / float(b - a) * kOutputGain;
        out[2 * j] += v;
        out[2 * j + 1] += v;
    }
}

// ---------------------------------------------------------------- RAM facts
// Found on the real ROM (MAME galaga): see galaga.h.

bool Galaga::game_running() const {
    if (!booted_ || peek(kState) != 3) return false;
    // Over once the player up has no ship left (FF), and in a two player
    // game the other one too.
    const bool out = peek(kReserve) == 0xFF;
    const bool other_out = !peek(kTwoPlayers) || peek(kOtherReserve) == 0xFF;
    return !(out && other_out);
}

int Galaga::credits() const { return booted_ ? peek(kCredits) : 0; }
int Galaga::players() const { return booted_ && peek(kTwoPlayers) ? 2 : 1; }
int Galaga::current_player() const { return game_running() ? (peek(kPlayerUp) & 1) : 0; }

int Galaga::score(int player) const {
    if (!booted_) return 0;
    // Seven digit cells, units first; blanks (0x24) count as nothing.
    const uint16_t units = player == 1 ? kScore2Units : kScore1Units;
    int v = 0;
    for (int k = 6; k >= 0; --k) {
        const uint8_t c = vram_[size_t(units + k)];
        v = v * 10 + (c < 10 ? c : 0);
    }
    return v;
}

int Galaga::lives() const {
    if (!game_running()) return 0;
    return std::max(0, int(int8_t(peek(kReserve))) + 1);
}

void Galaga::hold_table() {
    // Every entry 999999: no score beats the fifth, the game goes from its
    // results straight back to the attract mode (verified on the ROM).
    for (int i = 0; i < 30; ++i) poke(uint16_t(kTable + i), 9);
}

void Galaga::show_high_score() {
    // Six cells, units first, leading zeros blank, at least "00" as the scores.
    int v = std::clamp(hi_score_, 0, 999999);
    for (int k = 0; k < 6; ++k) {
        vram_[size_t(kHiScoreUnits + k)] = (v > 0 || k < 2) ? uint8_t(v % 10) : 0x24;
        v /= 10;
    }
}

std::vector<ScoreEntry> Galaga::import_nvram(const std::vector<uint8_t>& t) const {
    std::vector<ScoreEntry> out;
    if (t.size() != size_t(kTableSize)) return out;
    for (int e = 0; e < 5; ++e) {
        int v = 0;
        for (int k = 5; k >= 0; --k) {
            const uint8_t c = t[size_t(e * 6 + k)];
            v = v * 10 + (c < 10 ? c : 0);
        }
        std::string initials;
        for (int k = 0; k < 3; ++k) {
            // The game's letters: 0-9 digits, 0x0A A ... 0x23 Z, 0x2A a dot.
            const uint8_t c = t[size_t(30 + e * 3 + k)];
            initials += c < 10 ? char('0' + c) : (c >= 0x0A && c <= 0x23) ? char('A' + c - 0x0A) : c == 0x2A ? '.' : ' ';
        }
        // The game's own entries (20000 N.N, A.A, M.M, C.C, O.O) are not players'.
        const bool factory = v == 20000 && initials.size() == 3 && initials[1] == '.' && initials[0] == initials[2] &&
                             std::string("NAMCO").find(initials[0]) != std::string::npos;
        if (v > 0 && !factory) out.push_back({initials, v});
    }
    return out;
}

int Galaga::high_score() const {
    if (!booted_) return hi_score_;
    int v = 0;
    for (int k = 5; k >= 0; --k) {
        const uint8_t c = vram_[size_t(kHiScoreUnits + k)];
        v = v * 10 + (c < 10 ? c : 0);
    }
    return v;
}

void Galaga::set_high_score(int score) {
    hi_score_ = score;
    if (booted_) show_high_score();
}

std::vector<uint8_t> Galaga::save_state() const {
    std::vector<uint8_t> out;
    auto put64 = [&](uint64_t v) {
        for (int k = 0; k < 8; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    put64(kStateMagic);
    for (const auto& c : cpu_) c->save(out);
    mcu51_->save(out);
    mcu54_->save(out);
    out.insert(out.end(), vram_.begin(), vram_.end());
    for (const auto& r : ram_) out.insert(out.end(), r.begin(), r.end());
    out.insert(out.end(), misc_.begin(), misc_.end());
    out.insert(out.end(), video_.begin(), video_.end());
    out.insert(out.end(), sound_regs_.begin(), sound_regs_.end());
    for (uint32_t v : voice_acc_) put64(v);
    for (int64_t v : cpu_time_) put64(uint64_t(v));
    out.push_back(uint8_t(int(irq_[0]) | int(irq_[1]) << 1 | int(vblank_) << 2 | int(n06_state_) << 3 | int(n06_stretch_) << 4 |
                          int(booted_) << 5));
    out.push_back(n06_control_);
    put64(uint64_t(n06_next_));
    put64(uint64_t(n06_period_));
    out.push_back(n51_port_o_);
    out.push_back(n51_rw_);
    out.push_back(n54_cmd_);
    out.insert(out.end(), n54_out_.begin(), n54_out_.end());
    put64(lfsr_);
    out.push_back(star_enable_);
    out.push_back(star_set_a_);
    out.push_back(star_set_b_);
    put64(star_pre_);
    put64(star_post_);
    put64(uint64_t(now_));
    put64(frames_);
    put64(uint64_t(star_scroll_));
    put64(uint64_t(int64_t(last_star_step_)));
    for (double* v : filters_->values()) {
        uint64_t bits;
        std::memcpy(&bits, v, 8);
        put64(bits);
    }
    return out;
}

bool Galaga::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Galaga*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Galaga::load_state(const std::vector<uint8_t>& data) {
    const size_t size = 8 + 3 * Z80::kStateSize + 2 * MB88::kStateSize + vram_.size() + 3 * 0x400 + 8 + 8 + 32 +
                        3 * 8 + 5 * 8 + 1 + 1 + 8 + 8 + 3 + 3 + 8 + 3 + 8 + 8 + 8 + 8 + 8 + 8 + 8 * Filters::kValues;
    if (data.size() != size) return false;
    text_frame_ = ~uint64_t(0);
    const uint8_t* p = data.data();
    auto get64 = [&]() {
        uint64_t v = 0;
        for (int k = 0; k < 8; ++k) v |= uint64_t(*p++) << (8 * k);
        return v;
    };
    if (get64() != kStateMagic) return false;
    // The filters' charges, at the end: a NaN or an infinity from a damaged
    // file would stay in the filters and spoil the sound until a reset.
    // Checked before anything is changed, so a refused state leaves the board as it was.
    for (size_t i = 0; i < Filters::kValues; ++i) {
        const uint8_t* q = data.data() + data.size() - 8 * (Filters::kValues - i);
        uint64_t bits = 0;
        for (int k = 0; k < 8; ++k) bits |= uint64_t(q[k]) << (8 * k);
        double v = 0.0;
        std::memcpy(&v, &bits, 8);
        if (!std::isfinite(v)) return false;
    }
    for (auto& c : cpu_) {
        if (!c->load(p, Z80::kStateSize)) return false;
        p += Z80::kStateSize;
    }
    if (!mcu51_->load(p, MB88::kStateSize)) return false;
    p += MB88::kStateSize;
    if (!mcu54_->load(p, MB88::kStateSize)) return false;
    p += MB88::kStateSize;
    std::memcpy(vram_.data(), p, vram_.size()); p += vram_.size();
    for (auto& r : ram_) { std::memcpy(r.data(), p, r.size()); p += r.size(); }
    std::memcpy(misc_.data(), p, 8); p += 8;
    std::memcpy(video_.data(), p, 8); p += 8;
    std::memcpy(sound_regs_.data(), p, 32); p += 32;
    for (uint32_t& v : voice_acc_) v = uint32_t(get64());
    for (int64_t& v : cpu_time_) v = int64_t(get64());
    const uint8_t f = *p++;
    irq_[0] = f & 1; irq_[1] = f & 2; vblank_ = f & 4; n06_state_ = f & 8; n06_stretch_ = f & 16; booted_ = f & 32;
    n06_control_ = *p++;
    n06_next_ = int64_t(get64());
    n06_period_ = int64_t(get64());
    n51_port_o_ = *p++;
    n51_rw_ = *p++;
    n54_cmd_ = *p++;
    std::memcpy(n54_out_.data(), p, 3); p += 3;
    lfsr_ = uint16_t(get64());
    star_enable_ = *p++;
    star_set_a_ = *p++;
    star_set_b_ = *p++;
    star_pre_ = uint16_t(get64());
    star_post_ = uint16_t(get64());
    now_ = int64_t(get64());
    frames_ = get64();
    star_scroll_ = int64_t(get64());
    last_star_step_ = int(int64_t(get64()));
    for (double* v : filters_->values()) {
        const uint64_t bits = get64();
        std::memcpy(v, &bits, 8);
    }
    wsg_acc_ = 0.0f;
    wsg_count_ = 0;
    return true;
}

std::pair<const std::vector<uint16_t>&, const std::vector<uint16_t>&> Galaga::shown_text() const {
    if (text_frame_ != frames_ || text_lang_ != text_language_) {
        std::array<uint8_t, 0x400> codes;
        for (size_t i = 0; i < codes.size(); ++i) codes[i] = vram_[i] & 0x7F;
        translate_tiles(codes.data(), codes.size(), text_, galaga_phrases(), text_language_, text_codes_, text_colours_);
        text_frame_ = frames_;
        text_lang_ = text_language_;
    }
    return {text_codes_, text_colours_};
}

} // namespace ae
