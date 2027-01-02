#include "core/pacman.h"

#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using P = PacMan;
    static const std::vector<RomSet> sets = {
        {"pacman",
         {
             {"pacman.6e", P::kProgram + 0x0000, 0x1000, "e87e059c5be45753f7e9f33dff851f16d6751181"},
             {"pacman.6f", P::kProgram + 0x1000, 0x1000, "674d3a7f00d8be5e38b1fdc208ebef5a92d38329"},
             {"pacman.6h", P::kProgram + 0x2000, 0x1000, "8e47e8c2c4d6117d174cdac150392042d3e0a881"},
             {"pacman.6j", P::kProgram + 0x3000, 0x1000, "d4a70d56bb01d27d094d73db8667ffb00ca69cb9"},
             {"pacman.5e", P::kGfx + 0x0000, 0x1000, "06ef227747a440831c9a3a613b76693d52a2f0a9"},
             {"pacman.5f", P::kGfx + 0x1000, 0x1000, "4a937ac02216ea8c96477d4a15522070507fb599"},
             {"82s123.7f", P::kColours, 0x20, "8d0268dee78e47c712202b0ec4f1f51109b1f2a5"},
             {"82s126.4a", P::kLookup, 0x100, "19097b5f60d1030f8b82d9f1d3a241f93e5c75d6"},
             {"82s126.1m", P::kWaves, 0x100, "bbcec0570aeceb582ff8238a4bc8546a23430081"},
         }},
        {"puckman",
         {
             {"pm1_prg1.6e", P::kProgram + 0x0000, 0x800, "813cecf44bf5464b1aed64b36f5047e4c79ba176"},
             {"pm1_prg2.6k", P::kProgram + 0x0800, 0x800, "b9ca52b63a49ddece768378d331deebbe34fe177"},
             {"pm1_prg3.6f", P::kProgram + 0x1000, 0x800, "9b5ddaaa8b564654f97af193dbcc29f81f230a25"},
             {"pm1_prg4.6m", P::kProgram + 0x1800, 0x800, "c2f00e1773c6864435f29c8b7f44f2ef85d227d3"},
             {"pm1_prg5.6h", P::kProgram + 0x2000, 0x800, "afe72fdfec66c145b53ed865f98734686b26e921"},
             {"pm1_prg6.6n", P::kProgram + 0x2800, 0x800, "08759833f7e0690b2ccae573c929e2a48e5bde7f"},
             {"pm1_prg7.6j", P::kProgram + 0x3000, 0x800, "d249fa9cdde774d5fee7258147cd25fa3f4dc2b3"},
             {"pm1_prg8.6p", P::kProgram + 0x3800, 0x800, "eb462de79f49b7aa8adb0cc6d31535b10550c0ce"},
             {"pm1_chg1.5e", P::kGfx + 0x0000, 0x800, "6d4ccc27d6be185589e08aa9f18702b679e49a4a"},
             {"pm1_chg2.5h", P::kGfx + 0x0800, 0x800, "79bb456be6c39c1ccd7d077fbe181523131fb300"},
             {"pm1_chg3.5f", P::kGfx + 0x1000, 0x800, "be933e691df4dbe7d12123913c3b7b7b585b7a35"},
             {"pm1_chg4.5j", P::kGfx + 0x1800, 0x800, "53771c573051db43e7185b1d188533056290a620"},
             {"pm1-1.7f", P::kColours, 0x20, "8d0268dee78e47c712202b0ec4f1f51109b1f2a5"},
             {"pm1-4.4a", P::kLookup, 0x100, "19097b5f60d1030f8b82d9f1d3a241f93e5c75d6"},
             {"pm1-3.1m", P::kWaves, 0x100, "bbcec0570aeceb582ff8238a4bc8546a23430081"},
         }},
    };
    return sets;
}

int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
uint8_t to_bcd(int v) { return uint8_t((v / 10 % 10) << 4 | (v % 10)); }

constexpr uint32_t kStateMagic = 0x31504541; // "AEP1"

// Colour of a palette PROM byte: three resistor weighted bits for red and
// green (1 k, 470, 220 ohms), two for blue (470, 220), into a 1 k load,
// scaled so that all bits give full brightness.
uint32_t prom_colour(uint8_t v) {
    auto level = [](int bits, std::initializer_list<double> g) {
        double sum = 0, total = 0;
        int k = 0;
        for (double w : g) {
            total += w;
            if (bits >> k & 1) sum += w;
            ++k;
        }
        return int(std::lround(255.0 * sum / total));
    };
    // Conductances of the resistors, relative.
    const int r = level(v & 7, {1.0 / 1000, 1.0 / 470, 1.0 / 220});
    const int g = level(v >> 3 & 7, {1.0 / 1000, 1.0 / 470, 1.0 / 220});
    const int b = level(v >> 6 & 3, {1.0 / 470, 1.0 / 220});
    return uint32_t(r << 16 | g << 8 | b);
}

} // namespace

const GameInfo PacMan::kInfo = {
    "pacman", "Pac-Man", "Namco", 1980, 5, kScreenWidth, kScreenHeight, kRefreshHz, true, 0, 999990,
};

uint8_t PacManDips::value() const {
    uint8_t v = 0x01; // one coin, one credit
    switch (lives) {
    case 1: break;
    case 2: v |= 0x04; break;
    case 5: v |= 0x0C; break;
    default: v |= 0x08; break;
    }
    switch (bonus) {
    case 15000: v |= 0x10; break;
    case 20000: v |= 0x20; break;
    case 0: v |= 0x30; break;
    default: break;
    }
    if (!hard) v |= 0x40;
    if (!alt_names) v |= 0x80;
    return v;
}

PacMan::PacMan()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [](uint16_t) { return uint8_t(0xFF); },
          [this](uint16_t port, uint8_t v) {
              if ((port & 0xFF) == 0) irq_vector_ = v;
          },
      }),
      rom_(kImageSize, 0) {}

RomLoadResult PacMan::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void PacMan::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);

    // Tiles: 8 x 8, 16 bytes each. A byte holds 4 pixels, the high plane in
    // bits 7-4 and the low plane in bits 3-0; the right half of the tile
    // comes first.
    tiles_.assign(256 * 64, 0);
    for (int t = 0; t < 256; ++t)
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                const uint8_t b = rom_[kGfx + size_t(t) * 16 + (x < 4 ? 8 : 0) + size_t(y)];
                const int k = x & 3;
                tiles_[size_t(t) * 64 + size_t(y) * 8 + size_t(x)] =
                    uint8_t(((b >> (7 - k)) & 1) << 1 | ((b >> (3 - k)) & 1));
            }
    // Sprites: 16 x 16, 64 bytes each, after the tiles. Columns of 4 pixels
    // are at byte offsets 8, 16, 24, 0; rows 8-15 start at byte 32.
    static constexpr int kColumnByte[4] = {8, 16, 24, 0};
    sprites_.assign(64 * 256, 0);
    for (int s = 0; s < 64; ++s)
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                const size_t at = kGfx + 0x1000 + size_t(s) * 64 + size_t(kColumnByte[x / 4]) +
                                  size_t(y < 8 ? y : 32 + y - 8);
                const uint8_t b = rom_[at];
                const int k = x & 3;
                sprites_[size_t(s) * 256 + size_t(y) * 16 + size_t(x)] =
                    uint8_t(((b >> (7 - k)) & 1) << 1 | ((b >> (3 - k)) & 1));
            }
    for (int i = 0; i < 32; ++i) palette_[size_t(i)] = prom_colour(rom_[kColours + size_t(i)]);

    // The texts: 36 rows of 28 cells upright, letters in ASCII, digits as
    // tiles 0-9 or ASCII, 0x40 blank; the three tiles "PTS" as p t s.
    text_ = {};
    text_.rows = 36;
    text_.cols = 28;
    for (int urow = 0; urow < 36; ++urow)
        for (int ucol = 0; ucol < 28; ++ucol) {
            const int r2 = 27 - ucol + 2, c2 = urow - 2;
            text_.cell.push_back((c2 & 0x20) ? r2 + ((c2 & 0x1F) << 5) : c2 + (r2 << 5));
        }
    for (int c = 'A'; c <= 'Z'; ++c) text_.decode[size_t(c)] = char32_t(c);
    for (int c = 0; c < 10; ++c) text_.decode[size_t('0' + c)] = text_.decode[size_t(c)] = U'0' + char32_t(c);
    text_.decode[0x40] = U' ';
    text_.decode[0x5B] = U'!';
    text_.decode[0x3B] = U'-';
    text_.decode[0x26] = U'"';
    text_.decode[0x25] = U'.';
    text_.decode[0x3A] = U'/';
    text_.decode[0x5D] = U'p';
    text_.decode[0x5E] = U't';
    text_.decode[0x5F] = U's';
    text_.blank = 0x40;
    text_.extra = missing_letters(pacman_phrases(), text_.decode);
    // Native tile pixel x, y is upright x 7 - y, y x (the monitor turned).
    append_glyph_tiles(tiles_, text_.extra, tile_ink(&tiles_[size_t('A') * 64]), [](int x, int y, int& ux, int& uy) {
        ux = 7 - y;
        uy = x;
    });
    reset();
}

void PacMan::reset() {
    cpu_.reset();
    ram_.fill(0);
    sprite_xy_.fill(0);
    latch_.fill(0);
    sound_regs_.fill(0);
    voice_acc_.fill(0);
    for (auto& v : voice_sound_) v.clear();
    pan_.fill(0.0f);
    pan_to_.fill(0.0f);
    irq_vector_ = 0;
    irq_line_ = false;
    booted_ = false;
    joy_ = joy_held_ = 0;
    sound_cycles_ = 0;
    cycle_debt_ = 0;
    frames_ = 0;
    sound_.clear();
}

uint8_t PacMan::peek(uint16_t addr) const {
    if ((addr & 0x7FFF) < 0x4000) return rom_[addr & 0x3FFF];
    const uint16_t a = addr & 0x5FFF;
    if (a < 0x5000) return ram_[a & 0x0FFF];
    return 0xFF;
}

uint8_t PacMan::read(uint16_t addr) {
    if ((addr & 0x7FFF) < 0x4000) return rom_[addr & 0x3FFF];
    const uint16_t a = addr & 0x5FFF;
    if (a < 0x5000) {
        if (a >= 0x4800 && a < 0x4C00) return 0xBF; // nothing answers there
        return ram_[a & 0x0FFF];
    }
    switch (addr & 0xC0) {
    case 0x00: return in0();
    case 0x40: return in1();
    case 0x80: return dips.value();
    default: return 0xFF; // DSW2: no switches on Pac-Man
    }
}

void PacMan::write(uint16_t addr, uint8_t v) {
    if ((addr & 0x7FFF) < 0x4000) return;
    const uint16_t a = addr & 0x5FFF;
    if (a < 0x5000) {
        if (a >= 0x4800 && a < 0x4C00) return;
        ram_[a & 0x0FFF] = v;
        return;
    }
    const int io = addr & 0xFF;
    if (io < 0x40) {
        const int bit = io & 7;
        latch_[size_t(bit)] = v & 1;
        if (bit == 1 && (v & 1)) booted_ = true;
        if (bit == 0 && !(v & 1)) irq_line_ = false; // interrupts off clears a pending one
    } else if (io < 0x60) {
        sound_write(io - 0x40, v);
    } else if (io < 0x70) {
        sprite_xy_[size_t(io - 0x60)] = v;
    }
    // 0x70-0xBF: nothing; 0xC0-0xFF: watchdog, not emulated.
}

uint8_t PacMan::in0() const {
    uint8_t v = 0xFF;
    v &= uint8_t(~joy_);
    if (inputs.coin) v &= uint8_t(~0x20);
    return v;
}

uint8_t PacMan::in1() const {
    uint8_t v = 0xFF; // player 2 stick (cocktail only), service off, upright cabinet
    if (inputs.start1) v &= uint8_t(~0x20);
    if (inputs.start2) v &= uint8_t(~0x40);
    return v;
}

// A 4-way stick sends one direction at a time: of the directions held, the
// one pressed last wins, as the restrictor plate of the cabinet does.
// Both players share the stick on an upright cabinet.
void PacMan::update_joystick() {
    uint8_t held = 0;
    if (inputs.p1_up || inputs.p2_up) held |= 0x01;
    if (inputs.p1_left || inputs.p2_left) held |= 0x02;
    if (inputs.p1_right || inputs.p2_right) held |= 0x04;
    if (inputs.p1_down || inputs.p2_down) held |= 0x08;
    const uint8_t fresh = uint8_t(held & ~joy_held_);
    auto lowest = [](uint8_t v) { return uint8_t(v & (~v + 1)); };
    if (fresh) joy_ = lowest(fresh);                // a new direction
    else if (!(held & joy_)) joy_ = lowest(held);   // the sent one was released
    joy_held_ = held;
    if (!held) joy_ = 0;
}

void PacMan::sound_write(int reg, uint8_t v) {
    sound_regs_[size_t(reg)] = v & 0x0F;
}

void PacMan::sound_tick() {
    float s = 0.0f;
    float each[3] = {0.0f, 0.0f, 0.0f};
    if (latch_[1]) {
        for (int ch = 0; ch < 3; ++ch) {
            const uint8_t* r = sound_regs_.data();
            const int vol = r[0x15 + ch * 5];
            if (!vol) continue; // a silent voice does not advance
            uint32_t freq = ch == 0 ? r[0x10] : 0;
            freq |= uint32_t(r[0x11 + ch * 5]) << 4 | uint32_t(r[0x12 + ch * 5]) << 8 |
                    uint32_t(r[0x13 + ch * 5]) << 12 | uint32_t(r[0x14 + ch * 5]) << 16;
            const int wave = r[0x05 + ch * 5] & 7;
            uint32_t& acc = voice_acc_[size_t(ch)];
            const int sample = (rom_[kWaves + size_t(wave) * 32 + ((acc >> 15) & 31)] & 0x0F) - 8;
            each[ch] = float(sample * vol);
            s += each[ch];
            acc += freq;
        }
    }
    sound_.push_back(s / (8.0f * 15.0f * 3.0f));
    for (size_t ch = 0; ch < 3; ++ch) voice_sound_[ch].push_back(each[ch]);
}

void PacMan::run_frame() {
    update_joystick();
    sound_.clear();
    for (auto& v : voice_sound_) v.clear();
    // The vertical blank starts the frame: the program handles its interrupt,
    // and the picture is taken at the end, as the next blank begins.
    if (latch_[0]) irq_line_ = true;
    int64_t t = cycle_debt_;
    while (t < kCyclesPerFrame) {
        int used = 0;
        if (irq_line_) used = cpu_.interrupt(irq_vector_);
        if (!used) used = cpu_.step();
        t += used;
        sound_cycles_ += used;
        while (sound_cycles_ >= kSoundDivider) {
            sound_cycles_ -= kSoundDivider;
            sound_tick();
        }
    }
    cycle_debt_ = t - kCyclesPerFrame;
    ++frames_;
    pan_to_ = sound_places().voice;
    if (show_high_score && booted_) print_high_score();
}

void PacMan::print_high_score() {
    // Second row from the top, stored at 0x3E0-0x3FF right to left: the
    // six digits end under "SCORE", units at 0x3ED.
    constexpr size_t kUnits = 0x3ED;
    for (int k = 0; k < 6; ++k)
        if (ram_[kUnits + size_t(k)] != 0x40) return; // the game prints it itself
    int v = high_score();
    if (v <= 0) return;
    for (int k = 0; k < 6; ++k) {
        ram_[kUnits + size_t(k)] = v > 0 || k < 2 ? uint8_t(v % 10) : uint8_t(0x40);
        v /= 10;
    }
}

void PacMan::render_tiles(uint32_t* native) const {
    const uint8_t* lut = rom_.data() + kLookup;

    // "CREDIT" and its number, on one of the two bottom rows (upright),
    // whose cells are stored at offsets 0x02-0x1D and 0x22-0x3D, right to
    // left. Letters are in ASCII, the credit digits too (the scores use
    // tiles 0 to 9), and 0x40 is blank.
    std::array<bool, 0x40> hidden{};
    if (hide_credit_text)
        for (int base : {0x00, 0x20}) {
            static constexpr uint8_t kWord[] = {'C', 'R', 'E', 'D', 'I', 'T'};
            for (int start = 27; start >= 5; --start) {
                bool match = true;
                for (int k = 0; k < 6 && match; ++k) match = ram_[size_t(base + 2 + start - k)] == kWord[k];
                if (!match) continue;
                int k = 0;
                for (; k < 6; ++k) hidden[size_t(base + 2 + start - k)] = true;
                for (int n = 0; n < 4 && start - k >= 0; ++n, ++k) {
                    const uint8_t c = ram_[size_t(base + 2 + start - k)];
                    if (c != 0x40 && c > 9 && (c < '0' || c > '9')) break; // digits: tiles 0-9 or ASCII
                    hidden[size_t(base + 2 + start - k)] = true;
                }
                break;
            }
        }

    // The texts in the game language.
    static thread_local std::vector<uint16_t> codes, colour_of;
    translate_tiles(ram_.data(), 0x400, text_, pacman_phrases(), text_language_, codes, colour_of);

    // Playfield: 36 columns x 28 rows of tiles. The two left and two right
    // columns (the score and the lives, upright) are stored apart.
    for (int col = 0; col < 36; ++col)
        for (int row = 0; row < 28; ++row) {
            const int r2 = row + 2, c2 = col - 2;
            const int offs = (c2 & 0x20) ? r2 + ((c2 & 0x1F) << 5) : c2 + (r2 << 5);
            const uint16_t code = codes[size_t(offs)];
            const int colour = ram_[0x400 + size_t(colour_of[size_t(offs)])] & 0x1F;
            if (offs < 0x40 && hidden[size_t(offs)]) continue; // stays black
            const uint8_t* px = &tiles_[size_t(code) * 64];
            for (int y = 0; y < 8; ++y) {
                uint32_t* dst = &native[size_t(row * 8 + y) * kNativeWidth + size_t(col) * 8];
                for (int x = 0; x < 8; ++x) dst[x] = palette_[lut[colour * 4 + px[y * 8 + x]] & 0x0F];
            }
        }
}

void PacMan::render_rgb(uint32_t* out) const {
    // Native raster, palette lookups as XRGB.
    static thread_local std::vector<uint32_t> native;
    native.assign(size_t(kNativeWidth) * kNativeHeight, 0);
    const uint8_t* lut = rom_.data() + kLookup;
    render_tiles(native.data());

    // Sprites 7 to 0, the first on top. The first three show one line lower
    // on this board. Each is drawn again 256 pixels to the left, and the two
    // leftmost and rightmost tile columns hide them.
    for (int i = 7; i >= 0; --i) {
        const uint8_t attr = ram_[0xFF0 + size_t(i) * 2];
        const int colour = ram_[0xFF0 + size_t(i) * 2 + 1] & 0x1F;
        const int code = attr >> 2;
        const bool fx = attr & 1, fy = attr & 2;
        const int sx = 272 - sprite_xy_[size_t(i) * 2 + 1];
        const int sy = sprite_xy_[size_t(i) * 2] - 31 + (i <= 2 ? 1 : 0);
        const uint8_t* px = &sprites_[size_t(code) * 256];
        for (int pass = 0; pass < 2; ++pass) {
            const int x0 = pass ? sx - 256 : sx;
            for (int y = 0; y < 16; ++y) {
                const int ny = sy + y;
                if (ny < 0 || ny >= kNativeHeight) continue;
                const int srcy = fy ? 15 - y : y;
                for (int x = 0; x < 16; ++x) {
                    const int nx = x0 + x;
                    if (nx < 16 || nx >= 272) continue;
                    const int pen = lut[colour * 4 + px[srcy * 16 + (fx ? 15 - x : x)]] & 0x0F;
                    if (pen) native[size_t(ny) * kNativeWidth + size_t(nx)] = palette_[size_t(pen)];
                }
            }
        }
    }

    // Upright: the monitor is turned a quarter clockwise.
    for (int uy = 0; uy < kScreenHeight; ++uy)
        for (int ux = 0; ux < kScreenWidth; ++ux)
            out[size_t(uy) * kScreenWidth + size_t(ux)] = native[size_t(kNativeHeight - 1 - ux) * kNativeWidth + size_t(uy)];
}

PacMan::Sprites PacMan::sprites() const {
    Sprites s;
    std::copy(ram_.begin() + 0xFF0, ram_.begin() + 0x1000, s.attr.begin());
    s.xy = sprite_xy_;
    s.swapped = booted_ && peek(kEnergizer) != 0;
    return s;
}

void PacMan::render_tiles_scaled(uint32_t* out, int k) const {
    // The native raster turned upright, each pixel a k x k block.
    static thread_local std::vector<uint32_t> native;
    native.assign(size_t(kNativeWidth) * kNativeHeight, 0);
    render_tiles(native.data());
    const size_t ow = size_t(kScreenWidth) * size_t(k);
    for (int uy = 0; uy < kScreenHeight; ++uy) {
        uint32_t* row = out + size_t(uy) * size_t(k) * ow;
        for (int ux = 0; ux < kScreenWidth; ++ux) {
            const uint32_t c = native[size_t(kNativeHeight - 1 - ux) * kNativeWidth + size_t(uy)];
            std::fill(row + size_t(ux) * size_t(k), row + size_t(ux + 1) * size_t(k), c);
        }
        for (int j = 1; j < k; ++j) std::copy(row, row + ow, row + size_t(j) * ow);
    }
}

void PacMan::render_sprites_scaled(uint32_t* out, int k, const Places& place, int pose_slot, const uint32_t* pose,
                                   uint32_t clear, const Pictures* pictures) const {
    // As render_rgb(), on the finer grid: sprites 7 to 0, each again 256
    // pixels to the left, hidden by the two leftmost and rightmost tile
    // columns. A native pixel (nx, ny) is the upright one (223 - ny, nx).
    const uint8_t* lut = rom_.data() + kLookup;
    const int ow = kScreenWidth * k, oh = kScreenHeight * k;
    const int clip0 = 16 * k, clip1 = 272 * k;
    for (int i = 7; i >= 0; --i) {
        const uint8_t attr = ram_[0xFF0 + size_t(i) * 2];
        const int colour = ram_[0xFF0 + size_t(i) * 2 + 1] & 0x1F;
        const int code = attr >> 2;
        const bool fx = attr & 1, fy = attr & 2;
        const uint8_t* px = &sprites_[size_t(code) * 256];
        const std::vector<uint32_t>* fine = pictures ? (*pictures)[size_t(i)] : nullptr;
        for (int pass = 0; pass < 2; ++pass) {
            const int x0 = place[size_t(i)][0] - (pass ? 256 * k : 0), y0 = place[size_t(i)][1];
            if (fine) {
                // Upright: line r is native x0 + r, column c is ux0 + c.
                const int side = 16 * k, ux0 = kNativeHeight * k - y0 - side;
                for (int r = 0; r < side; ++r) {
                    const int uy = x0 + r;
                    if (uy < clip0 || uy >= clip1 || uy >= oh) continue;
                    uint32_t* row = out + size_t(uy) * size_t(ow);
                    for (int c = std::max(0, -ux0); c < std::min(side, ow - ux0); ++c) {
                        const uint32_t v = (*fine)[size_t(r) * size_t(side) + size_t(c)];
                        if (v != clear) row[ux0 + c] = v;
                    }
                }
                continue;
            }
            for (int y = 0; y < 16; ++y) {
                const int srcy = fy ? 15 - y : y;
                // Native rows y0 + y*k .. +k: upright columns.
                const int ny0 = y0 + y * k;
                const int ux_hi = kNativeHeight * k - 1 - ny0, ux_lo = ux_hi - k + 1;
                const int ux_a = std::max(ux_lo, 0), ux_b = std::min(ux_hi, ow - 1);
                if (ux_a > ux_b) continue;
                for (int x = 0; x < 16; ++x) {
                    uint32_t c;
                    if (pose && i == pose_slot) {
                        c = pose[size_t(x) * 16 + size_t(15 - y)]; // upright: row x, column 15 - y
                        if (c == clear) continue;
                    } else {
                        const int pen = lut[colour * 4 + px[srcy * 16 + (fx ? 15 - x : x)]] & 0x0F;
                        if (!pen) continue;
                        c = palette_[size_t(pen)];
                    }
                    const int nx_a = std::max(x0 + x * k, clip0), nx_b = std::min(x0 + x * k + k, clip1);
                    for (int uy = std::max(nx_a, 0); uy < nx_b && uy < oh; ++uy) {
                        uint32_t* row = out + size_t(uy) * size_t(ow);
                        for (int ux = ux_a; ux <= ux_b; ++ux) row[ux] = c;
                    }
                }
            }
        }
    }
}

void PacMan::sprite_upright(int slot, uint32_t* out, uint32_t clear) const {
    const uint8_t attr = ram_[0xFF0 + size_t(slot) * 2];
    picture_upright(attr >> 2, attr & 3, ram_[0xFF0 + size_t(slot) * 2 + 1] & 0x1F, out, clear);
}

void PacMan::picture_upright(int code, int flips, int colour, uint32_t* out, uint32_t clear) const {
    const uint8_t* lut = rom_.data() + kLookup;
    const bool fx = flips & 1, fy = flips & 2;
    const uint8_t* px = &sprites_[size_t(code) * 256];
    // The native pixel (x, y) of the sprite is the upright row x, column 15 - y.
    for (int y = 0; y < 16; ++y) {
        const int srcy = fy ? 15 - y : y;
        for (int x = 0; x < 16; ++x) {
            const int pen = lut[colour * 4 + px[srcy * 16 + (fx ? 15 - x : x)]] & 0x0F;
            out[size_t(x) * 16 + size_t(15 - y)] = pen ? palette_[size_t(pen)] : clear;
        }
    }
}

void PacMan::mix_sound(float* out, int frames, int rate) {
    if (sound_.empty() || frames <= 0) return;
    const double step = double(sound_.size()) / frames;
    if (stereo_ <= 0.0f) { // mono, as the board
        for (int j = 0; j < frames; ++j) {
            const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
            float sum = 0.0f;
            for (size_t k = a; k < b && k < sound_.size(); ++k) sum += sound_[k];
            const float v = sum / float(b - a);
            out[2 * j] += v;
            out[2 * j + 1] += v;
        }
        return;
    }
    // Each voice goes to its place, with constant power; a move glides.
    const float glide = rate > 0 ? 1.0f / (kPanGlideSeconds * float(rate)) : 1.0f;
    for (int j = 0; j < frames; ++j) {
        const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
        float left = 0.0f, right = 0.0f;
        for (size_t ch = 0; ch < 3; ++ch) {
            pan_[ch] += (pan_to_[ch] - pan_[ch]) * glide;
            float sum = 0.0f;
            for (size_t k = a; k < b && k < voice_sound_[ch].size(); ++k) sum += voice_sound_[ch][k];
            const float v = sum / float(b - a) / (8.0f * 15.0f * 3.0f);
            float g[2];
            pan_gains(pan_[ch] * stereo_, g);
            left += v * g[0];
            right += v * g[1];
        }
        out[2 * j] += left;
        out[2 * j + 1] += right;
    }
}

float PacMan::stereo_position(float centre_x) {
    // The maze is 224 pixels wide; its tunnel mouths are the far left and right.
    // Characters stay between 8 and 216, so those are the extremes.
    return std::clamp((centre_x - 112.0f) / 104.0f, -1.0f, 1.0f);
}

float PacMan::sprite_centre_x(int slot) const {
    // As render_rgb() draws it: the first coordinate byte is the sprite's row on
    // the native picture (the first three one line lower), and the upright
    // picture is that picture turned a quarter clockwise.
    const int row = sprite_xy_[size_t(slot) * 2] - 31 + (slot <= 2 ? 1 : 0);
    return float(kNativeHeight - 1 - row) - 7.5f;
}

PacMan::SoundPlaces PacMan::sound_places() const {
    SoundPlaces p;
    if (!booted_) return p;
    // Hardware sprites 1 to 4 are the ghosts (red, pink, blue, orange), 5 is
    // Pac-Man, 6 the fruit. While an energizer lasts the game swaps the red
    // ghost's and Pac-Man's places (Pac-Man is then drawn over the ghosts).
    const bool swapped = peek(kEnergizer) != 0;
    const int pac = swapped ? 1 : 5;
    const int ghost[4] = {swapped ? 5 : 1, 2, 3, 4};
    p.pacman = stereo_position(sprite_centre_x(pac));
    float sum = 0.0f;
    for (int g : ghost) {
        const float x = sprite_centre_x(g);
        if (x < 0.0f || x >= float(kScreenWidth)) continue; // off the screen (house door, tunnel)
        sum += x;
        ++p.ghosts_seen;
    }
    if (p.ghosts_seen > 0) p.ghosts = stereo_position(sum / float(p.ghosts_seen));
    // Songs are played on voices 1 and 2 together, and played from work RAM
    // flags that are cleared when the tune ends.
    p.music = peek(kWaveVoice1) != 0 || peek(kWaveVoice2) != 0;
    p.voice[0] = 0.0f;
    p.voice[1] = p.music ? 0.0f : p.ghosts;
    p.voice[2] = p.pacman;
    return p;
}

PacManEvents PacManWatcher::update(const PacMan& pac) {
    PacManEvents ev;
    if (!pac.game_running()) {
        valid_ = false;
        return ev;
    }
    const uint8_t death = pac.peek(PacMan::kDeath), lives = pac.peek(PacMan::kLives),
                  eaten = pac.peek(PacMan::kGhostsEaten), player = pac.peek(PacMan::kPlayerUp) & 1;
    if (valid_ && player == player_) {
        // The state of the dying animation is 0 while alive. The game decrements the lives
        // at the end of the animation and ends when none are left: the last life is the one
        // with a single left, for the other player too when two play.
        if (death != 0 && death_ == 0) {
            ev.death = true;
            ev.last_life = lives == 1 && (pac.players() == 1 || pac.peek(PacMan::kOtherLives) == 0);
        }
        if (eaten > eaten_) ev.ghost_eaten = true; // back to 0 at each energizer
        if (lives > lives_) ev.extra_life = true;  // lives only go up by the bonus life
    }
    valid_ = true;
    death_ = death;
    lives_ = lives;
    eaten_ = eaten;
    player_ = player;
    return ev;
}

bool PacMan::game_running() const { return booted_ && peek(kState) == 3; }

int PacMan::credits() const {
    if (!booted_) return 0;
    const uint8_t v = peek(kCredits);
    return v == 0xFF ? 99 : bcd(v);
}

int PacMan::players() const { return booted_ && peek(kTwoPlayers) ? 2 : 1; }
int PacMan::current_player() const { return peek(kPlayerUp) & 1; }

int PacMan::score(int player) const {
    if (!booted_) return 0;
    const uint16_t a = player ? kScore2 : kScore1;
    return bcd(peek(uint16_t(a + 2))) * 10000 + bcd(peek(uint16_t(a + 1))) * 100 + bcd(peek(a));
}

int PacMan::lives() const { return booted_ ? peek(kLives) : 0; }

int PacMan::high_score() const {
    if (!booted_) return 0;
    return bcd(peek(uint16_t(kHiScore + 2))) * 10000 + bcd(peek(uint16_t(kHiScore + 1))) * 100 + bcd(peek(kHiScore));
}

void PacMan::set_high_score(int score) {
    score = std::clamp(score, 0, 999990);
    poke(kHiScore, to_bcd(score % 100));
    poke(uint16_t(kHiScore + 1), to_bcd(score / 100 % 100));
    poke(uint16_t(kHiScore + 2), to_bcd(score / 10000));
}

std::vector<uint8_t> PacMan::save_state() const {
    std::vector<uint8_t> out;
    auto put32 = [&](uint32_t v) {
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    auto put64 = [&](uint64_t v) {
        for (int k = 0; k < 8; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    put32(kStateMagic);
    cpu_.save(out);
    out.insert(out.end(), ram_.begin(), ram_.end());
    out.insert(out.end(), sprite_xy_.begin(), sprite_xy_.end());
    out.insert(out.end(), latch_.begin(), latch_.end());
    out.insert(out.end(), sound_regs_.begin(), sound_regs_.end());
    for (uint32_t a : voice_acc_) put32(a);
    out.push_back(irq_vector_);
    out.push_back(uint8_t((irq_line_ ? 1 : 0) | (booted_ ? 2 : 0)));
    out.push_back(joy_);
    out.push_back(joy_held_);
    put32(uint32_t(sound_cycles_));
    put64(uint64_t(cycle_debt_));
    put64(frames_);
    return out;
}

bool PacMan::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const PacMan*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool PacMan::load_state(const std::vector<uint8_t>& data) {
    const size_t size = 4 + Z80::kStateSize + ram_.size() + sprite_xy_.size() + latch_.size() + sound_regs_.size() +
                        12 + 4 + 4 + 8 + 8;
    if (data.size() != size) return false;
    const uint8_t* p = data.data();
    auto get32 = [&]() {
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) v |= uint32_t(*p++) << (8 * k);
        return v;
    };
    auto get64 = [&]() {
        uint64_t v = 0;
        for (int k = 0; k < 8; ++k) v |= uint64_t(*p++) << (8 * k);
        return v;
    };
    if (get32() != kStateMagic) return false;
    if (!cpu_.load(p, Z80::kStateSize)) return false;
    p += Z80::kStateSize;
    std::memcpy(ram_.data(), p, ram_.size()); p += ram_.size();
    std::memcpy(sprite_xy_.data(), p, sprite_xy_.size()); p += sprite_xy_.size();
    std::memcpy(latch_.data(), p, latch_.size()); p += latch_.size();
    std::memcpy(sound_regs_.data(), p, sound_regs_.size()); p += sound_regs_.size();
    for (uint32_t& a : voice_acc_) a = get32();
    irq_vector_ = *p++;
    irq_line_ = (*p & 1) != 0;
    booted_ = (*p++ & 2) != 0;
    joy_ = *p++;
    joy_held_ = *p++;
    sound_cycles_ = int(get32());
    cycle_debt_ = int64_t(get64());
    frames_ = get64();
    sound_.clear();
    return true;
}

} // namespace ae
