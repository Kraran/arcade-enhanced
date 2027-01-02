#include "core/galaxian.h"

#include "core/game_text.h"
#include "core/scale.h"
#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using G = Galaxian;
    static const std::vector<RomSet> sets = {
        {"galaxian",
         {
             {"galmidw.u", G::kProgram + 0x0000, 0x800, "e65f74e35b1bfaccd407e168ea55678ae9b68edf"},
             {"galmidw.v", G::kProgram + 0x0800, 0x800, "02fdcd95d8511e64c0d2b007b874112d53e41045"},
             {"galmidw.w", G::kProgram + 0x1000, 0x800, "0046b9ed697a34d088de1aead8bd7cbe526a2396"},
             {"galmidw.y", G::kProgram + 0x1800, 0x800, "18d8714e5ef52f63ba8888ecc5a25b17b3bf17d1"},
             {"7l", G::kProgram + 0x2000, 0x800, "8b44b0f74420871454e27894d0f004859f9e59a9"},
             {"1h.bin", G::kGfx + 0x0000, 0x800, "4755609bd974976f04855d51e08ec0d62ab4bc07"},
             {"1k.bin", G::kGfx + 0x0800, 0x800, "a9795d8b7388f404f3b0e2c6ce15d713a4c5bafa"},
             {"6l.bpr", G::kColours, 0x20, "f382ad5a34d282056c78a5ec00c30ec43772bae2"},
         }},
        {"galaxianm",
         {
             {"galmidw.u", G::kProgram + 0x0000, 0x800, "e65f74e35b1bfaccd407e168ea55678ae9b68edf"},
             {"galmidw.v", G::kProgram + 0x0800, 0x800, "02fdcd95d8511e64c0d2b007b874112d53e41045"},
             {"galmidw.w", G::kProgram + 0x1000, 0x800, "0046b9ed697a34d088de1aead8bd7cbe526a2396"},
             {"galmidw.y", G::kProgram + 0x1800, 0x800, "18d8714e5ef52f63ba8888ecc5a25b17b3bf17d1"},
             {"galmidw.z", G::kProgram + 0x2000, 0x800, "e6bb977ded0654c2c7388aad188059e1e0647908"},
             {"galaxian.j1", G::kGfx + 0x0000, 0x800, "2e565cb6057b1816a6b4541e6dfadd3c3762fa36"},
             {"galaxian.l1", G::kGfx + 0x0800, 0x800, "237ebb48549b34ca59a13cc2706512d957413ec4"},
             {"6l.bpr", G::kColours, 0x20, "f382ad5a34d282056c78a5ec00c30ec43772bae2"},
         }},
    };
    return sets;
}

// Moon Cresta. mouncrst (the French bootleg by Jeutel, "Moune Creste"): four
// 4 KiB program chips, each two halves 8 KiB apart, and graphics chips whose
// second 2 KiB has its 512-byte quarters in another order; they are loaded
// as they come, then put in place (moon_cresta_layout). mooncrst
// (Nichibutsu): eight 2 KiB chips, the program encrypted.
const std::vector<RomSet>& moon_cresta_sets() {
    using G = Galaxian;
    static const std::vector<RomSet> sets = {
        {"mouncrst",
         {
             {"w.7f", G::kProgram + 0x0000, 0x1000, "60fb7aa6c82741c75739adc2b9a56506f077fb8a"},
             {"x.7h", G::kProgram + 0x1000, 0x1000, "cfdf3e46b9b970bb781c628daefbe7e2609df45d"},
             {"y.7j", G::kProgram + 0x2000, 0x1000, "5b1a44ddee138775b6e85401e70d31ca26910379"},
             {"z.7k", G::kProgram + 0x3000, 0x1000, "2c6e608369cf5c307e7faf2d197a80e234ad8130"},
             {"k.1h", G::kGfx + 0x0000, 0x800, "d726ee18b79774c982f88afb2a508eb5d5783193"},
             {"m.1h", G::kGfx + 0x0800, 0x800, "8a879dc34fdecc8a121c4a87abb981212fb05945"},
             {"l.1k", G::kGfx + 0x1000, 0x800, "f72386a3766a7fcc7b4b8cedfa58b8d57f911f6f"},
             {"n.1k", G::kGfx + 0x1800, 0x800, "0839a4c9b6e863d12253ae8e1732e80e08702228"},
             {"prom.6l", G::kColours, 0x20, "140335d85c67c75b65689d4e76d29863c209cf32"},
         }},
        {"mooncrst",
         {
             {"mc1", G::kProgram + 0x0000, 0x800, "a93ee403cfd7887538ad12d33f6dd6c71bea2a32"},
             {"mc2", G::kProgram + 0x0800, 0x800, "349c2e23a9fce73f95bb8168d369082fa129fe3d"},
             {"mc3", G::kProgram + 0x1000, 0x800, "1b40054ebb1ace965a8522119bb23f09797bc5f6"},
             {"mc4", G::kProgram + 0x1800, 0x800, "435f603c0c3e788a509dd144a7916a34e791ae44"},
             {"mc5.7r", G::kProgram + 0x2000, 0x800, "3b48050411f65f9d3fb41ff22901e22d82bf1cf6"},
             {"mc6.8d", G::kProgram + 0x2800, 0x800, "939c8c6ed1cd4660a3d99b8f17ed99cbd7e1352a"},
             {"mc7.8e", G::kProgram + 0x3000, 0x800, "4fa084fd1ba5f78e7703e684c57af15ca7a844e4"},
             {"mc8", G::kProgram + 0x3800, 0x800, "39219059003b949e38305553fea2d33071062c64"},
             {"mcs_b", G::kGfx + 0x0000, 0x800, "38a6679a8b69bc1870a0e67e692131c42f9535c8"},
             {"mcs_d", G::kGfx + 0x0800, 0x800, "b8885c555c6ad7021be55c6925a0a0872c1b6abd"},
             {"mcs_a", G::kGfx + 0x1000, 0x800, "5bc9493afa76c55858b8c8849524cbc77dc838fc"},
             {"mcs_c", G::kGfx + 0x1800, 0x800, "08c6599db170dd6ee364c44f70a0f5c0f881b6ef"},
             {"mmi6331.6l", G::kColours, 0x20, "140335d85c67c75b65689d4e76d29863c209cf32"},
         }},
    };
    return sets;
}

// The chips of a Moon Cresta set as loaded to the board's layout.
void moon_cresta_layout(const std::string& set, std::vector<uint8_t>& img) {
    using G = Galaxian;
    if (set == "mouncrst") {
        const std::vector<uint8_t> raw(img.begin(), img.begin() + 0x4000);
        for (size_t chip = 0; chip < 4; ++chip)
            for (size_t j = 0; j < 0x800; ++j) {
                img[G::kProgram + chip * 0x800 + j] = raw[chip * 0x1000 + j];
                img[G::kProgram + 0x2000 + chip * 0x800 + j] = raw[chip * 0x1000 + 0x800 + j];
            }
        static constexpr size_t kQuarter[4] = {0x000, 0x400, 0x200, 0x600};
        for (size_t base : {size_t(0x800), size_t(0x1800)}) {
            const std::vector<uint8_t> q(img.begin() + G::kGfx + base, img.begin() + G::kGfx + base + 0x800);
            for (size_t k = 0; k < 4; ++k)
                std::copy(q.begin() + k * 0x200, q.begin() + (k + 1) * 0x200, img.begin() + G::kGfx + base + kQuarter[k]);
        }
    } else if (set == "mooncrst") {
        // Nichibutsu's encryption (MAME decode_mooncrst).
        for (size_t a = 0; a < 0x4000; ++a) {
            const uint8_t d = img[G::kProgram + a];
            uint8_t r = d;
            if (d & 0x02) r ^= 0x40;
            if (d & 0x20) r ^= 0x04;
            if (!(a & 1)) // bits 7,2,5,4,3,6,1,0
                r = uint8_t((r & 0xBB) | (r & 0x04) << 4 | (r & 0x40) >> 4);
            img[G::kProgram + a] = r;
        }
    }
}

int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
uint8_t to_bcd(int v) { return uint8_t((v / 10 % 10) << 4 | (v % 10)); }

constexpr uint32_t kStateMagic = 0x31474541;      // "AEG1"
constexpr uint32_t kMoonStateMagic = 0x314D4541;  // "AEM1": one more byte, the graphics banks

// Colour of a palette PROM byte: three resistor weighted bits for red and
// green (1 k, 470, 220 ohms), two for blue (470, 220), scaled so that all
// bits give full brightness.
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
    const int r = level(v & 7, {1.0 / 1000, 1.0 / 470, 1.0 / 220});
    const int g = level(v >> 3 & 7, {1.0 / 1000, 1.0 / 470, 1.0 / 220});
    const int b = level(v >> 6 & 3, {1.0 / 470, 1.0 / 220});
    return uint32_t(r << 16 | g << 8 | b);
}

// The star generator: a 17-bit shift register clocked twice per pixel.
// A star shows where its top 8 bits are set and its lowest bit clear; the
// 6 bits under the top 8 give its colour (2 bits each of red, green, blue).
constexpr uint32_t kStarPeriod = (1u << 17) - 1;

const std::vector<uint8_t>& star_table() {
    static const std::vector<uint8_t> t = [] {
        std::vector<uint8_t> v(kStarPeriod);
        uint32_t s = 0;
        for (uint32_t i = 0; i < kStarPeriod; ++i) {
            const bool on = (s & 0x1FE01) == 0x1FE00;
            v[i] = uint8_t(((~s & 0x1F8) >> 3) | (on ? 0x80 : 0));
            s = (s >> 1) | ((((s >> 12) ^ ~s) & 1) << 16);
        }
        return v;
    }();
    return t;
}

// The stars mix their own resistors into the outputs: 0, 150 ohms, 100
// ohms, both, brighter than the PROM colours.
uint32_t star_colour(int c) {
    static constexpr int level[4] = {0, 194, 214, 255};
    const int r = level[(c >> 5 & 1) | (c >> 3 & 2)];
    const int g = level[(c >> 3 & 1) | (c >> 1 & 2)];
    const int b = level[(c >> 1 & 1) | (c << 1 & 2)];
    return uint32_t(r << 16 | g << 8 | b);
}

// Board volts to full scale: matches MAME's level, the loudest explosions just
// reaching full scale; in play about as loud as Pac-Man.
constexpr double kSoundGain = 0.8;
// The docking clunk's level (its peak about the shot's).
constexpr float kClunkGain = 0.32f;

} // namespace

const GameInfo Galaxian::kInfo = {
    "galaxian", "Galaxian", "Namco", 1979, 9, kScreenWidth, kScreenHeight, kRefreshHz, false, 1, 999990,
};

const GameInfo Galaxian::kMoonCrestaInfo = {
    "mouncrst", "Moon Cresta", "Nichibutsu", 1980, 6, kScreenWidth, kScreenHeight, kRefreshHz, false, 1, 999990,
};

const Galaxian::Facts Galaxian::kMoonCrestaFacts = {
    0x8032, // credits
    0x8034, // 1 while a game or the demo plays
    0x8040, // player up, 0 or 1
    0x803F, // 1: two players
    0x8098, // the player up's score
    0,
    0x8042, // high score
    0x8097, // the player up's ships, the one in play included
    0x809F, // player 1's ships, while player 2 plays
    0x80BE, // player 2's, while player 1 plays
    0x80A0, // player 1's score, while player 2 plays
    0x80BF, // player 2's, while player 1 plays
    0x8036, // 1 once the start-up is over
    0x8035, // 1 once a coin is in: with `state`, a game (not the demo)
    true,
    true,
};

uint8_t GalaxianDips::value() const {
    uint8_t v = 0;
    switch (bonus) {
    case 10000: v |= 0x01; break;
    case 12000: v |= 0x02; break;
    case 20000: v |= 0x03; break;
    default: break; // 7000
    }
    if (lives != 2) v |= 0x04;
    return v;
}

Galaxian::Galaxian(Variant v)
    : variant_(v), cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [](uint16_t) { return uint8_t(0xFF); },
          [](uint16_t, uint8_t) {},
      }),
      rom_(kImageSize, 0) {
    snd_.moon_cresta = moon_cresta();
}

RomLoadResult Galaxian::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, moon_cresta() ? moon_cresta_sets() : rom_sets(), kImageSize);
    if (r.ok && moon_cresta()) moon_cresta_layout(r.set, r.program);
    if (r.ok) load_image(r.program);
    if (r.ok && moon_cresta()) skip_name_entry();
    if (r.ok) correct_texts();
    return r;
}

// Moon Cresta (mouncrst, Jeutel): at a player's game end (CALL 2A00 at 0BEC)
// the game compares the score (8098) with its table's five (8042, 3 bytes
// each, best first) and, for a place, asks for a name (10 letters, a 60 s
// timer) at 2A40. The application keeps the table and asks for the initials
// itself: the check returns at once (RET at 2A01), only where the set has
// that code (verified on mouncrst).
void Galaxian::skip_name_entry() {
    static constexpr uint8_t kCheck[] = {0xDD, 0x21, 0x98, 0x80, 0xFD, 0x21, 0x42, 0x80};
    if (rom_.size() < 0x2A01 + sizeof kCheck || !std::equal(std::begin(kCheck), std::end(kCheck), rom_.begin() + 0x2A01)) return;
    rom_[0x2A01] = 0xC9;
}

// Jeutel left one line of its French Moon Cresta in English, "SORRY NO
// BONUS". Its place, then its letters (A 0x0A, blank 0x24).
void Galaxian::correct_texts() {
    static constexpr size_t kAt = 0x25D0;
    static constexpr std::array<uint8_t, 14> kSorry = {0x1C, 0x18, 0x1B, 0x1B, 0x22, 0x24, 0x17,
                                                       0x18, 0x24, 0x0B, 0x18, 0x17, 0x1E, 0x1C};
    static constexpr std::array<uint8_t, 14> kPas = {0x24, 0x19, 0x0A, 0x1C, 0x24, 0x0D, 0x0E, // " PAS DE BONUS "
                                                     0x24, 0x0B, 0x18, 0x17, 0x1E, 0x1C, 0x24};
    if (!moon_cresta() || rom_.size() < kAt + kSorry.size()) return;
    const bool fr = text_language_ == GlFr;
    const auto& was = fr ? kSorry : kPas;
    if (std::equal(was.begin(), was.end(), rom_.begin() + kAt))
        std::copy_n((fr ? kPas : kSorry).begin(), was.size(), rom_.begin() + kAt);
}

void Galaxian::set_text_language(int lang) {
    Board::set_text_language(lang);
    correct_texts();
}

void Galaxian::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    // Two bit planes, the high one in the first chip. Tiles: 8 bytes each,
    // a byte a row, the leftmost pixel in bit 7. Sprites: the same data, 32
    // bytes each: the left half (rows 0-7, then 8-15 at byte 16), the right
    // half 8 bytes further.
    const size_t plane = moon_cresta() ? 0x1000 : 0x800;
    const int n_tiles = int(plane / 8), n_sprites = int(plane / 32);
    auto pixel = [&](size_t byte, int bit) {
        return uint8_t((rom_[kGfx + byte] >> bit & 1) << 1 | (rom_[kGfx + plane + byte] >> bit & 1));
    };
    tiles_.assign(size_t(n_tiles) * 64, 0);
    for (int t = 0; t < n_tiles; ++t)
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                tiles_[size_t(t) * 64 + size_t(y) * 8 + size_t(x)] = pixel(size_t(t) * 8 + size_t(y), 7 - x);
    sprites_.assign(size_t(n_sprites) * 256, 0);
    for (int s = 0; s < n_sprites; ++s)
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                const size_t byte = size_t(s) * 32 + size_t(y < 8 ? y : 16 + y - 8) + (x < 8 ? 0 : 8);
                sprites_[size_t(s) * 256 + size_t(y) * 16 + size_t(x)] = pixel(byte, 7 - (x & 7));
            }
    for (int i = 0; i < 32; ++i) palette_[size_t(i)] = prom_colour(rom_[kColours + size_t(i)]);

    // The texts: each tile column is an upright row (31 at the bottom), the
    // tile rows 29 to 2 its 28 visible cells left to right. Digits 0-9,
    // 0x10 blank, letters from 0x11, the tiles "PTS" A0-A2 as p t s.
    // Moon Cresta: letters from 0x0A, 0x24 blank.
    text_ = {};
    text_.rows = 32;
    text_.cols = 28;
    for (int urow = 0; urow < 32; ++urow)
        for (int ucol = 0; ucol < 28; ++ucol) text_.cell.push_back((29 - ucol) * 32 + urow);
    for (int c = 0; c < 10; ++c) text_.decode[size_t(c)] = U'0' + char32_t(c);
    const int first = moon_cresta() ? 0x0A : 0x11;
    for (int c = 0; c < 26; ++c) text_.decode[size_t(first + c)] = U'A' + char32_t(c);
    text_.blank = moon_cresta() ? 0x24 : 0x10;
    text_.decode[text_.blank] = U' ';
    text_.decode[0x2B] = U'-';
    if (moon_cresta()) {
        text_.decode[0x28] = U'!';
        text_.decode[0x29] = U'\'';
        text_.decode[0x2D] = U':';
    } else {
        text_.decode[0xA3] = U':';
        text_.decode[0xA0] = U'p';
        text_.decode[0xA1] = U't';
        text_.decode[0xA2] = U's';
    }
    text_.extra_base = n_tiles;
    text_.extra = missing_letters(moon_cresta() ? mooncresta_phrases() : galaxian_phrases(), text_.decode);
    append_glyph_tiles(tiles_, text_.extra, tile_ink(&tiles_[size_t(first) * 64]), [](int x, int y, int& ux, int& uy) {
        ux = 7 - y;
        uy = x;
    });
    reset();
}

const std::vector<uint16_t>& Galaxian::shown_codes() const {
    static thread_local std::vector<uint16_t> codes, colour_of;
    if (moon_cresta()) {
        translate_tiles(vram_.data(), vram_.size(), text_, mooncresta_phrases(),
                        own_texts_ ? kGameEnglish : language_from_french(text_language_), codes, colour_of);
        for (uint16_t& c : codes)
            if (c < 0x100) c = tile_code(c); // not our letters
        return codes;
    }
    translate_tiles(vram_.data(), vram_.size(), text_, galaxian_phrases(), text_language_, codes, colour_of);
    return codes;
}

void Galaxian::reset() {
    cpu_.reset();
    awaiting_start_ = false;
    coins_seen_ = coin_in_seen_ = -1;
    dock_flag_ = -1;
    dock_top_.fill(-1);
    dock_moved_ = -1;
    docked_at_ = -1;
    clunk_samples_ = -1;
    ram_.fill(0);
    vram_.fill(0);
    obj_.fill(0);
    sound_.fill(0);
    lfo_ = 0;
    pitch_ = 0xFF;
    nmi_on_ = stars_on_ = flip_x_ = flip_y_ = false;
    gfx_bank_.fill(0);
    last_up_ = 0;
    booted_ = false;
    boot_frames_ = 0;
    star_origin_ = 0;
    frame_cycles_ = 0;
    cycle_debt_ = 0;
    frames_ = 0;
    ++picture_epoch_;
    sound_writes_.clear();
    snd_.reset();
    snd_latch_.fill(0);
    snd_lfo_ = 0;
    snd_pitch_ = 0xFF;
    snd_step_ = 0.0;
    pan_.fill(0.0f);
    pan_to_.fill(0.0f);
    ship_x_ = 111.5f;
    divers_ = 0.0f;
    boom_ = 0.0f;
    boom_on_ = false;
}

uint16_t Galaxian::galaxian_address(uint16_t addr) const {
    if (!moon_cresta() || addr < 0x4000) return addr;
    return addr < 0x8000 ? 0xFFFF : uint16_t(addr - 0x4000);
}

// Moon Cresta's banks: with bank 2 set, tiles 0x80-0xBF and sprites
// 0x20-0x2F come from the second half of the graphics, the part picked by
// banks 0 and 1 (MAME mooncrst_extend_tile_info / _sprite_info).
uint16_t Galaxian::tile_code(uint16_t code) const {
    if (moon_cresta() && gfx_bank_[2] && (code & 0xC0) == 0x80)
        return uint16_t((code & 0x3F) | gfx_bank_[0] << 6 | gfx_bank_[1] << 7 | 0x100);
    return code;
}

int Galaxian::sprite_code(int code) const {
    if (moon_cresta() && gfx_bank_[2] && (code & 0x30) == 0x20) return (code & 0x0F) | gfx_bank_[0] << 4 | gfx_bank_[1] << 5 | 0x40;
    return code;
}

uint8_t Galaxian::peek(uint16_t addr) const {
    if (addr < 0x4000) return rom_[addr];
    addr = galaxian_address(addr);
    if ((addr & 0xF800) == 0x4000) return ram_[addr & 0x3FF];
    if ((addr & 0xF800) == 0x5000) return vram_[addr & 0x3FF];
    if ((addr & 0xF800) == 0x5800) return obj_[addr & 0xFF];
    return 0xFF;
}

void Galaxian::poke(uint16_t addr, uint8_t v) {
    if (addr < 0x4000) return;
    addr = galaxian_address(addr);
    if ((addr & 0xF800) == 0x4000) ram_[addr & 0x3FF] = v;
    else if ((addr & 0xF800) == 0x5000) vram_[addr & 0x3FF] = v;
    else if ((addr & 0xF800) == 0x5800) obj_[addr & 0xFF] = v;
}

uint8_t Galaxian::read(uint16_t addr) {
    if (addr < 0x4000) return rom_[addr];
    addr = galaxian_address(addr);
    switch (addr & 0xF800) {
    case 0x6000: return in0();
    case 0x6800: return in1();
    case 0x7000: return moon_cresta() ? 0x00 : dips.value(); // Moon Cresta: coinage, one coin one credit
    case 0x7800: return 0xFF; // watchdog, not emulated
    case 0x4000: return ram_[addr & 0x3FF];
    case 0x5000: return vram_[addr & 0x3FF];
    case 0x5800: return obj_[addr & 0xFF];
    default: return 0xFF;
    }
}

void Galaxian::sound_event(int reg, uint8_t v) {
    sound_writes_.push_back({frame_cycles_, uint8_t(reg), v});
}

void Galaxian::write(uint16_t addr, uint8_t v) {
    if (addr < 0x4000) return;
    addr = galaxian_address(addr);
    const int bit = addr & 7;
    switch (addr & 0xF800) {
    case 0x4000:
    case 0x5000:
    case 0x5800:
        if ((addr & 0xF800) == 0x4000) ram_[addr & 0x3FF] = v;
        else if ((addr & 0xF800) == 0x5000) vram_[addr & 0x3FF] = v;
        else obj_[addr & 0xFF] = v;
        return;
    case 0x6000:
        // 0-1 start lamps, 2 coin lock, 3 coin counter (Moon Cresta: 0-2
        // graphics banks, 3 coin counter); 4-7 swarm hum speed.
        if (moon_cresta() && bit < 3) {
            gfx_bank_[size_t(bit)] = v & 1;
        } else if (bit >= 4) {
            const uint8_t m = uint8_t(1 << (bit - 4));
            const uint8_t n = uint8_t((v & 1) ? (lfo_ | m) : (lfo_ & ~m));
            if (n != lfo_) {
                lfo_ = n;
                sound_event(8, n);
            }
        }
        return;
    case 0x6800:
        if (sound_[size_t(bit)] != (v & 1)) {
            sound_[size_t(bit)] = v & 1;
            sound_event(bit, v & 1);
        }
        return;
    case 0x7000:
        if (bit == (moon_cresta() ? 0 : 1)) {
            nmi_on_ = v & 1;
        } else if (bit == 4) {
            const bool on = v & 1;
            if (on && !stars_on_) {
                // The generator restarts: its origin is the beam's place now.
                const int vpos = (240 + frame_cycles_ / kCyclesPerLine) % 264;
                const int hpos = (frame_cycles_ % kCyclesPerLine) * 2;
                star_origin_ = (kStarPeriod - uint32_t(vpos * 512 + hpos) % kStarPeriod) % kStarPeriod;
            }
            stars_on_ = on;
        } else if (bit == 6) {
            flip_x_ = v & 1;
        } else if (bit == 7) {
            flip_y_ = v & 1;
        }
        return;
    case 0x7800:
        if (pitch_ != v) {
            pitch_ = v;
            sound_event(9, v);
        }
        return;
    default: return;
    }
}

uint8_t Galaxian::in0() const {
    uint8_t v = 0; // active high; upright cabinet, test switch off
    if (inputs.coin) v |= 0x01;
    // Both players share the controls of an upright cabinet.
    if (inputs.p1_left || inputs.p2_left) v |= 0x04;
    if (inputs.p1_right || inputs.p2_right) v |= 0x08;
    if (inputs.p1_fire || inputs.p2_fire) v |= 0x10;
    return v;
}

uint8_t Galaxian::in1() const {
    uint8_t v = 0; // coinage bits 6-7 at 0: one coin, one credit
    if (inputs.start1) v |= 0x01;
    if (inputs.start2) v |= 0x02;
    // Moon Cresta's switches: bit 6 the bonus ship at 50000 (else 30000),
    // bit 7 English (else Japanese).
    if (moon_cresta()) {
        v |= uint8_t((dips.bonus == 50000 ? 0x40 : 0) | 0x80);
        // Moon Cresta reads player 2's controls here (the cocktail ones),
        // upright too: the shared controls go to both.
        if (inputs.p1_left || inputs.p2_left) v |= 0x04;
        if (inputs.p1_right || inputs.p2_right) v |= 0x08;
        if (inputs.p1_fire || inputs.p2_fire) v |= 0x10;
    }
    return v;
}

void Galaxian::run_frame() {
    // Sound writes are kept for mix_sound() with the latches as the frame began.
    snd_latch_ = sound_;
    snd_lfo_ = lfo_;
    snd_pitch_ = pitch_;
    sound_writes_.clear();

    // The vertical blank starts the frame: its NMI runs the game, and the
    // picture is taken at the end, as the next blank begins.
    frame_cycles_ = 0;
    bool waiting = quick && !nmi_on_ && game_running();
    if (nmi_on_) frame_cycles_ += cpu_.nmi();
    int64_t t = cycle_debt_ + frame_cycles_;
    while (t < kCyclesPerFrame) {
        int used = 0;
        if (waiting && (nmi_on_ || frame_cycles_ >= kNmiWait)) {
            if (nmi_on_) used = cpu_.nmi();
            waiting = false;
        }
        if (!used) used = cpu_.step();
        t += used;
        frame_cycles_ += used;
    }
    cycle_debt_ = t - kCyclesPerFrame;
    ++frames_;
    // The stars drift: the generator runs one clock short of its period each frame.
    star_origin_ = (star_origin_ + kStarPeriod - 1) % kStarPeriod;
    // The boot ends when the game leaves its start-up (kState: 0 while it
    // initialises, 1 once the attract mode runs), not as soon as the NMI is
    // enabled: the application then runs it unseen. A bound in case a set
    // never writes kState: the boot ends anyway kMaxBootFrames after the NMI.
    if (!booted_ && nmi_on_) {
        boot_frames_ = std::min(boot_frames_ + 1, kMaxBootFrames);
        if ((boot_frames_ > 2 && peek(facts().boot) != 0) || boot_frames_ >= kMaxBootFrames) booted_ = true;
    }
    if (moon_cresta()) {
        // A coin inserted during the demo: `playing` is 1 at once and `state`
        // still is, but the game waits for start ("PUSH START") until it
        // takes its credits (verified on mouncrst).
        const int coins = credits(), coin_in = peek(facts().playing);
        if (coin_in != 1 || (coins_seen_ >= 0 && coins < coins_seen_)) awaiting_start_ = false;
        else if (coin_in_seen_ == 0 && coins > 0) awaiting_start_ = true;
        coins_seen_ = coins;
        coin_in_seen_ = coin_in;
    }
    if (moon_cresta()) {
        if (game_running()) last_up_ = current_player();
        // Docking: the stage coming down touches the rocket. The game sets
        // kDockFlag then and snaps the stage onto the rocket (verified on
        // mouncrst: "BRAVO !!" the same frame; the stages turn into tiles
        // ~300 frames later). The flag is also set when a ship is lost (no
        // docking sprites then) and when the stage misses the rocket: it
        // falls to the bottom beside it (not in one column) or under it, and
        // lies there still before the flag comes.
        for (int k = 0; k < 8; ++k) {
            const uint8_t* o = &obj_[0x40 + k * 4];
            const int code = o[1] & 0x3F, top = code >= 0x10 && code <= 0x17 ? o[3] : -1;
            if (top >= 0 && dock_top_[size_t(k)] >= 0 && top != dock_top_[size_t(k)]) dock_moved_ = int64_t(frames_);
            dock_top_[size_t(k)] = top;
        }
        const int flag = peek(kDockFlag) != 0 ? 1 : 0;
        if (dock_flag_ == 0 && flag == 1 && game_running() && docking_aligned() && dock_moved_ >= 0 &&
            int64_t(frames_) - dock_moved_ <= 16) {
            docked_at_ = int64_t(frame_count());
            if (dock_clunk) clunk_samples_ = 0;
        }
        dock_flag_ = game_running() ? flag : -1;
    }
    ship_x_ = ship_centre_x();
    const SoundPlaces places = sound_places();
    divers_ = places.divers;
    boom_ = places.boom;
    boom_on_ = places.booming;
    pan_to_ = places.voice;
}

// "CREDIT" and its number, at the bottom left (upright): in the last tile
// column, rows going down to the right of the word. Letters are 0x11 for
// 'A' onwards, 0x10 is blank and the digits are 0x00-0x09 (Moon Cresta
// below).
uint32_t Galaxian::credit_rows() const {
    static constexpr uint8_t kWord[6] = {0x13, 0x22, 0x15, 0x14, 0x19, 0x24}; // C R E D I T
    // Moon Cresta's letters: 0x0A for 'A' onwards, 0x24 blank.
    static constexpr uint8_t kMoonWord[6] = {0x0C, 0x1B, 0x0E, 0x0D, 0x12, 0x1D};
    const uint8_t* word = moon_cresta() ? kMoonWord : kWord;
    const uint8_t blank = moon_cresta() ? 0x24 : 0x10;
    for (int start = 31; start >= 5; --start) {
        bool match = true;
        for (int k = 0; k < 6 && match; ++k) match = vram_[size_t(start - k) * 32 + 31] == word[k];
        if (!match) continue;
        uint32_t rows = 0;
        int r = start;
        for (; r > start - 6; --r) rows |= 1u << r;
        for (int n = 0; n < 2 && r >= 0 && vram_[size_t(r) * 32 + 31] == blank; ++n) --r; // the spaces
        for (int n = 0; n < 3 && r >= 0 && vram_[size_t(r) * 32 + 31] <= 9; ++n, --r) rows |= 1u << r;
        return rows;
    }
    return 0;
}

// "JEUTEL", at the bottom right, on the same line as "CREDIT" (mouncrst):
// left out during a game, shown the rest of the time.
uint32_t Galaxian::maker_rows() const {
    if (!moon_cresta() || !game_running()) return 0;
    static constexpr uint8_t kWord[6] = {0x13, 0x0E, 0x1E, 0x1D, 0x0E, 0x15}; // J E U T E L
    for (int start = 31; start >= 5; --start) {
        bool match = true;
        for (int k = 0; k < 6 && match; ++k) match = vram_[size_t(start - k) * 32 + 31] == kWord[k];
        if (match) return 0x3Fu << (start - 5);
    }
    return 0;
}

void Galaxian::render_native(uint32_t* native) const {
    std::fill(native, native + size_t(kNativeWidth) * kNativeHeight, 0u);

    // Stars, behind everything, on every other 8-pixel group (alternating
    // each line).
    if (stars_on_ && draw_stars) {
        const std::vector<uint8_t>& stars = star_table();
        for (int row = 0; row < kNativeHeight; ++row) {
            const int y = row + kFirstLine;
            uint32_t at = (star_origin_ + uint32_t(y) * 512) % kStarPeriod;
            uint32_t* dst = native + size_t(row) * kNativeWidth;
            for (int x = 0; x < kNativeWidth; ++x) {
                const uint8_t a = stars[at];
                at = at + 1 == kStarPeriod ? 0 : at + 1;
                const uint8_t b = stars[at];
                at = at + 1 == kStarPeriod ? 0 : at + 1;
                if (!((y ^ (x >> 3)) & 1)) continue;
                if (b & 0x80) dst[x] = star_colour(b & 0x3F);
                else if (a & 0x80) dst[x] = star_colour(a & 0x3F);
            }
        }
    }

    // Tiles: 32 x 32, each column scrolled vertically on its own, pen 0
    // transparent.
    const uint32_t hidden = hidden_rows();
    const std::vector<uint16_t>& codes = shown_codes();
    for (int col = 0; col < 32; ++col) {
        const int scroll = obj_[size_t(col) * 2];
        const int colour = obj_[size_t(col) * 2 + 1] & 7;
        for (int row = 0; row < kNativeHeight; ++row) {
            const int ty = (row + kFirstLine + scroll) & 0xFF;
            const uint16_t code = codes[size_t(ty >> 3) * 32 + size_t(col)];
            if (col == 31 && (hidden >> (ty >> 3) & 1)) continue;
            const uint8_t* px = &tiles_[size_t(code) * 64 + size_t(ty & 7) * 8];
            uint32_t* dst = native + size_t(row) * kNativeWidth + size_t(col) * 8;
            for (int x = 0; x < 8; ++x)
                if (px[x]) dst[x] = palette_[size_t(colour * 4 + px[x])];
        }
    }

    // Sprites 7 to 0, the first on top. The first three show one line
    // lower. The line buffer drops the first 16 pixels.
    for (int i = 7; i >= 0; --i) {
        const uint8_t* s = &obj_[0x40 + size_t(i) * 4];
        const int sy = uint8_t(240 - (s[0] - (i < 3 ? 1 : 0)));
        const int code = sprite_code(s[1] & 0x3F);
        const bool fx = s[1] & 0x40, fy = s[1] & 0x80;
        const int colour = s[2] & 7;
        const int sx = s[3];
        const uint8_t* px = &sprites_[size_t(code) * 256];
        for (int y = 0; y < 16; ++y) {
            const int row = sy + y - kFirstLine;
            if (row < 0 || row >= kNativeHeight) continue;
            const int srcy = fy ? 15 - y : y;
            for (int x = 0; x < 16; ++x) {
                const int nx = sx + x;
                if (nx < 16 || nx >= kNativeWidth) continue;
                const int pen = px[srcy * 16 + (fx ? 15 - x : x)];
                if (pen) native[size_t(row) * kNativeWidth + size_t(nx)] = palette_[size_t(colour * 4 + pen)];
            }
        }
    }

    // Shots: on each line, at most one shell (entries 0-6, white) and the
    // missile (entry 7, the player's, yellow), 4 pixels long. The first
    // three entries match one line earlier.
    const uint8_t* b = &obj_[0x60];
    for (int row = 0; row < kNativeHeight; ++row) {
        const int y = row + kFirstLine;
        int shell = -1, missile = -1;
        for (int w = 0; w < 8; ++w) {
            const int ey = w < 3 ? y - 1 : y;
            if (uint8_t(b[w * 4 + 1] + ey) != 0xFF) continue;
            if (w == 7) missile = w;
            else shell = w;
        }
        for (int w : {shell, missile}) {
            if (w < 0) continue;
            const uint32_t c = w == 7 ? 0xFFFF00u : 0xFFFFFFu;
            const int x0 = 255 - b[w * 4 + 3] - 4;
            for (int x = x0; x < x0 + 4; ++x)
                if (x >= 0 && x < kNativeWidth) native[size_t(row) * kNativeWidth + size_t(x)] = c;
        }
    }
}

Galaxian::Placement Galaxian::placement_of(const std::array<uint8_t, 0x100>& obj) {
    Placement p;
    for (size_t col = 0; col < 32; ++col) p.scroll[col] = obj[col * 2];
    for (size_t i = 0; i < 8; ++i) {
        p.sprite_y[i] = obj[0x40 + i * 4];
        p.sprite_x[i] = obj[0x40 + i * 4 + 3];
        p.shot_y[i] = obj[0x60 + i * 4 + 1];
        p.shot_x[i] = obj[0x60 + i * 4 + 3];
    }
    return p;
}

namespace {

// Pixel `v` of a k-times layer: nearest, or smoothed when `level` > 0.
void enlarge(const std::vector<uint32_t>& src, int w, int h, int k, int level, std::vector<uint32_t>& dst) {
    if (level > 0) {
        smooth(src.data(), w, h, level, dst);
        return;
    }
    dst.resize(size_t(w) * size_t(h) * size_t(k) * size_t(k));
    for (int y = 0; y < h * k; ++y)
        for (int x = 0; x < w * k; ++x) dst[size_t(y) * size_t(w * k) + size_t(x)] = src[size_t(y / k) * size_t(w) + size_t(x / k)];
}

int mod(int a, int m) {
    const int r = a % m;
    return r < 0 ? r + m : r;
}

} // namespace

void Galaxian::render_scaled(uint32_t* out, int k, const Placement& pl, int level) const {
    const int NW = kNativeWidth * k, NH = kNativeHeight * k, L = 256 * k;
    static thread_local std::vector<uint32_t> native, layer, big, turned;
    native.assign(size_t(NW) * size_t(NH), 0u);


    // The stars and the tile strips change only with the frame: made once.
    struct Strip {
        int c0, c1;
        double scroll;
        std::vector<uint32_t> big;
    };
    static thread_local struct Cache {
        const Galaxian* board = nullptr;
        uint64_t frame = ~uint64_t(0);
        uint64_t epoch = 0;
        int k = 0, level = -1, lang = 0;
        bool stars_drawn = false, credits_hidden = true, flame_hidden = false, ship_boom_hidden = false;
        const std::vector<uint8_t>* hidden_cells = nullptr;
        std::vector<uint32_t> stars; // native k-times, kClear where none
        std::vector<Strip> strips;
    } cache;
    // Galaxian: the ship blowing up, tiles C0-FF in its four columns.
    const bool hide_ship_boom = pl.hide_rocket_boom && !moon_cresta() && booted_;
    std::vector<int> bounds; // first column of each group scrolling together
    for (int col = 0; col < 32; ++col)
        if (col == 0 || pl.scroll[size_t(col)] != pl.scroll[size_t(col - 1)]) bounds.push_back(col);
    bool same = cache.board == this && cache.frame == frames_ && cache.epoch == picture_epoch_ && cache.k == k &&
                cache.level == level && cache.lang == (own_texts_ ? -1 : text_language_) && cache.credits_hidden == hide_credit_text &&
                cache.stars_drawn == (stars_on_ && draw_stars) && cache.flame_hidden == pl.hide_flame &&
                cache.ship_boom_hidden == hide_ship_boom &&
                cache.hidden_cells == pl.hidden_cells &&
                cache.strips.size() == bounds.size();
    for (size_t i = 0; same && i < bounds.size(); ++i) same = cache.strips[i].c0 == bounds[i];
    if (!same) {
        cache.board = this;
        cache.frame = frames_;
        cache.epoch = picture_epoch_;
        cache.k = k;
        cache.level = level;
        cache.lang = own_texts_ ? -1 : text_language_;
        cache.stars_drawn = stars_on_ && draw_stars;
        cache.credits_hidden = hide_credit_text;
        cache.flame_hidden = pl.hide_flame;
        cache.ship_boom_hidden = hide_ship_boom;
        cache.hidden_cells = pl.hidden_cells;
        cache.stars.clear();
        if (stars_on_ && draw_stars) {
            layer.assign(size_t(kNativeWidth) * kNativeHeight, kClear);
            const std::vector<uint8_t>& stars = star_table();
            for (int row = 0; row < kNativeHeight; ++row) {
                const int y = row + kFirstLine;
                uint32_t at = (star_origin_ + uint32_t(y) * 512) % kStarPeriod;
                for (int x = 0; x < kNativeWidth; ++x) {
                    const uint8_t a = stars[at];
                    at = at + 1 == kStarPeriod ? 0 : at + 1;
                    const uint8_t b = stars[at];
                    at = at + 1 == kStarPeriod ? 0 : at + 1;
                    if (!((y ^ (x >> 3)) & 1)) continue;
                    if (b & 0x80) layer[size_t(row) * kNativeWidth + size_t(x)] = star_colour(b & 0x3F);
                    else if (a & 0x80) layer[size_t(row) * kNativeWidth + size_t(x)] = star_colour(a & 0x3F);
                }
            }
            // Each star a k x k block (smoothed, a single pixel stays one).
            enlarge(layer, kNativeWidth, kNativeHeight, k, 0, cache.stars);
        }
        // Tiles: the columns that scroll together (the swarm, the ship) as
        // one strip of all 256 lines.
        const uint32_t hidden = hidden_rows();
        const std::vector<uint16_t>& codes = shown_codes();
        cache.strips.clear();
        for (size_t g = 0; g < bounds.size(); ++g) {
            const int c0 = bounds[g], c1 = g + 1 < bounds.size() ? bounds[g + 1] - 1 : 31;
            const int w = (c1 - c0 + 1) * 8;
            layer.assign(size_t(w) * 256, kClear);
            bool any = false;
            for (int col = c0; col <= c1; ++col) {
                const int colour = obj_[size_t(col) * 2 + 1] & 7;
                for (int ty = 0; ty < 256; ++ty) {
                    if (col == 31 && (hidden >> (ty >> 3) & 1)) continue;
                    if (pl.hidden_cells && (*pl.hidden_cells)[size_t(ty >> 3) * 32 + size_t(col)]) continue; // drawn below
                    if (pl.hide_flame && moon_cresta() && col >= 20) {
                        const uint8_t v = vram_[size_t(ty >> 3) * 32 + size_t(col)];
                        if (v >= 0x54 && v <= 0x5F) continue;
                    }
                    if (hide_ship_boom && col >= kShipColumn && col < kShipColumn + 4 && vram_[size_t(ty >> 3) * 32 + size_t(col)] >= 0xC0) continue;
                    const uint16_t code = codes[size_t(ty >> 3) * 32 + size_t(col)];
                    const uint8_t* px = &tiles_[size_t(code) * 64 + size_t(ty & 7) * 8];
                    for (int x = 0; x < 8; ++x)
                        if (px[x]) {
                            layer[size_t(ty) * size_t(w) + size_t((col - c0) * 8 + x)] = palette_[size_t(colour * 4 + px[x])];
                            any = true;
                        }
                }
            }
            Strip s{c0, c1, 0.0, {}};
            if (any) enlarge(layer, w, 256, k, level, s.big);
            cache.strips.push_back(std::move(s));
        }
    }
    if (!cache.stars.empty())
        for (size_t i = 0; i < native.size(); ++i)
            if (cache.stars[i] != kClear) native[i] = cache.stars[i];
    for (const Strip& s : cache.strips) {
        if (s.big.empty()) continue; // nothing drawn in these columns
        const int shift = int(std::lround(pl.scroll[size_t(s.c0)] * k)) + kFirstLine * k;
        const int wk = (s.c1 - s.c0 + 1) * 8 * k;
        for (int r = 0; r < NH; ++r) {
            const uint32_t* src = s.big.data() + size_t(mod(r + shift, L)) * size_t(wk);
            uint32_t* dst = native.data() + size_t(r) * size_t(NW) + size_t(s.c0 * 8 * k);
            for (int x = 0; x < wk; ++x)
                if (src[x] != kClear) dst[x] = src[x];
        }
    }

    for (const Placement::TilePicture& tp : pl.tile_pictures) {
        if (hide_ship_boom && tp.col == kShipColumn) continue;
        const int shift = int(std::lround(pl.scroll[size_t(tp.col)] * k)) + kFirstLine * k;
        const int wk = tp.w * 8 * k;
        for (int r = 0; r < tp.h * 8 * k; ++r) {
            const int y = mod(tp.row * 8 * k + r - shift, L);
            if (y >= NH) continue;
            const uint32_t* src = tp.picture->data() + size_t(r) * size_t(wk);
            uint32_t* dst = native.data() + size_t(y) * size_t(NW) + size_t(tp.col * 8 * k);
            for (int x = 0; x < wk; ++x)
                if (src[x] != kClear) dst[x] = src[x];
        }
    }

    // Sprites 7 to 0 (the first on top), at their places; the first three
    // one line lower, the first 16 pixels of each line dropped.
    for (int i = 7; i >= 0; --i) {
        const uint8_t* s = &obj_[0x40 + size_t(i) * 4];
        // Moon Cresta: the rockets' flames as sprites (arriving, docking).
        if (pl.hide_flame && moon_cresta() && game_running() && (s[1] & 0x3F) >= 0x15 && (s[1] & 0x3F) <= 0x17) continue;
        // Moon Cresta: the rocket blowing up (an effect draws a whole explosion instead).
        if (pl.hide_rocket_boom && moon_cresta() && game_running() && (s[1] & 0x3F) >= 0x30) continue;
        // and the aliens blowing up (1C-1F; a comet's quarters, shown 60-67).
        if (pl.hide_enemy_boom && moon_cresta() && game_running() &&
            (((s[1] & 0x3F) >= 0x1C && (s[1] & 0x3F) <= 0x1F) || (shown_sprite(s[1] & 0x3F) & 0x78) == 0x60))
            continue;
        // Galaxian's.
        if (pl.hide_enemy_boom && !moon_cresta() && booted_ && (s[1] & 0x3F) >= 0x1C && (s[1] & 0x3F) <= 0x1F) continue;
        const int code = sprite_code(s[1] & 0x3F);
        const bool fx = s[1] & 0x40, fy = s[1] & 0x80;
        const int colour = s[2] & 7;
        const uint8_t* px = &sprites_[size_t(code) * 256];
        layer.assign(256, kClear);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                const int pen = px[(fy ? 15 - y : y) * 16 + (fx ? 15 - x : x)];
                if (pen) layer[size_t(y) * 16 + size_t(x)] = palette_[size_t(colour * 4 + pen)];
            }
        enlarge(layer, 16, 16, k, level, big);
        const int top0 = mod(int(std::lround((240.0 - pl.sprite_y[size_t(i)] + (i < 3 ? 1 : 0)) * k)), L) - kFirstLine * k;
        const int left0 = int(std::lround(pl.sprite_x[size_t(i)] * k));
        const int sk = 16 * k;
        // An in-between pose: the picture turned and scaled, in a frame
        // 4 pixels wider each side (the turned corners).
        const double turn = pl.sprite_turn[size_t(i)], scale = pl.sprite_scale[size_t(i)];
        int fw = sk, top = top0, left = left0;
        const std::vector<uint32_t>* pic = pl.sprite_picture[size_t(i)] ? pl.sprite_picture[size_t(i)] : &big;
        if (turn != 0.0 || scale != 1.0) {
            const int m = 4 * k;
            fw = sk + 2 * m;
            top = top0 - m;
            left = left0 - m;
            turned.assign(size_t(fw) * size_t(fw), kClear);
            const double c = std::cos(turn), sn = std::sin(turn), inv = 1.0 / std::max(scale, 0.05);
            const double ox = pl.sprite_ox[size_t(i)] * k + m, oy = pl.sprite_oy[size_t(i)] * k + m;
            const double cx = pl.sprite_cx[size_t(i)] * k, cy = pl.sprite_cy[size_t(i)] * k;
            for (int y = 0; y < fw; ++y)
                for (int x = 0; x < fw; ++x) {
                    const double qx = x + 0.5 - ox, qy = y + 0.5 - oy;
                    const int sx = int(std::floor((c * qx + sn * qy) * inv + cx));
                    const int sy = int(std::floor((-sn * qx + c * qy) * inv + cy));
                    if (sx < 0 || sy < 0 || sx >= sk || sy >= sk) continue;
                    turned[size_t(y) * size_t(fw) + size_t(x)] = big[size_t(sy) * size_t(sk) + size_t(sx)];
                }
            pic = &turned;
        }
        for (int pass = 0; pass < 2; ++pass) { // a sprite can wrap past line 255
            const int r0 = top - (pass ? L : 0);
            for (int y = 0; y < fw; ++y) {
                const int r = r0 + y;
                if (r < 0 || r >= NH) continue;
                for (int x = 0; x < fw; ++x) {
                    const int nx = left + x;
                    if (nx < 16 * k || nx >= NW) continue;
                    const uint32_t v = (*pic)[size_t(y) * size_t(fw) + size_t(x)];
                    if (v != kClear) native[size_t(r) * size_t(NW) + size_t(nx)] = v;
                }
            }
        }
    }

    // Shots: a line of 4 pixels each, the missile (entry 7) yellow; the first
    // three entries match one line earlier. As on the board, of two shells
    // on the same line only the later entry shows.
    int lines[8];
    for (int w = 0; w < 8; ++w)
        lines[w] = mod(int(std::lround((255.0 - pl.shot_y[size_t(w)] + (w < 3 ? 1 : 0)) * k)), L);
    for (int w = 0; w < 8; ++w) {
        bool covered = false;
        for (int w2 = w + 1; w2 < 7 && w < 7; ++w2) covered = covered || lines[w2] == lines[w];
        if (covered) continue;
        const int r0 = lines[w] - kFirstLine * k;
        const int x0 = int(std::lround((255.0 - pl.shot_x[size_t(w)] - 4.0) * k));
        const uint32_t col = w == 7 ? 0xFFFF00u : 0xFFFFFFu;
        for (int r = r0; r < r0 + k; ++r) {
            if (r < 0 || r >= NH) continue;
            for (int x = std::max(x0, 0); x < std::min(x0 + 4 * k, NW); ++x) native[size_t(r) * size_t(NW) + size_t(x)] = col;
        }
    }

    // Upright.
    const int UW = kScreenWidth * k, UH = kScreenHeight * k;
    constexpr int B = 32; // in blocks: both pictures stay in the cache
    for (int by = 0; by < UH; by += B)
        for (int bx = 0; bx < UW; bx += B)
            for (int ux = bx; ux < std::min(bx + B, UW); ++ux) {
                const uint32_t* src = native.data() + size_t(NH - 1 - ux) * size_t(NW);
                for (int uy = by; uy < std::min(by + B, UH); ++uy) out[size_t(uy) * size_t(UW) + size_t(ux)] = src[uy];
            }
}

void Galaxian::render_rgb(uint32_t* out) const {
    static thread_local std::vector<uint32_t> native;
    native.resize(size_t(kNativeWidth) * kNativeHeight);
    render_native(native.data());
    // Upright: the monitor is turned a quarter clockwise.
    for (int uy = 0; uy < kScreenHeight; ++uy)
        for (int ux = 0; ux < kScreenWidth; ++ux)
            out[size_t(uy) * kScreenWidth + size_t(ux)] = native[size_t(kNativeHeight - 1 - ux) * kNativeWidth + size_t(uy)];
}

// The sound board (GalaxianSound) runs at its own rate, replaying the frame's
// writes at their cycle; each output sample averages the board samples it covers.
void Galaxian::mix_sound(float* out, int frames, int rate) {
    if (frames <= 0 || rate <= 0) return;
    for (int k = 0; k < 8; ++k) snd_.write(k, snd_latch_[size_t(k)]);
    snd_.write(GalaxianSound::kLfo, snd_lfo_);
    snd_.write(GalaxianSound::kPitch, snd_pitch_);
    const double per = double(GalaxianSound::kRate) / rate;
    const int total = int(std::lround(GalaxianSound::kRate / kRefreshHz));
    const bool mono = stereo_ <= 0.0f;
    const float glide = 1.0f / (kPanGlideSeconds * float(rate));
    int done = 0;
    size_t next = 0;
    for (int j = 0; j < frames; ++j) {
        snd_step_ += per;
        int n = int(snd_step_);
        snd_step_ -= n;
        double sum[GalaxianSound::kVoices] = {};
        for (int i = 0; i < n; ++i, ++done) {
            const int cyc = int(int64_t(done) * kCyclesPerFrame / total);
            while (next < sound_writes_.size() && sound_writes_[next].cycle <= cyc) {
                const SoundWrite& w = sound_writes_[next++];
                snd_.write(w.reg, w.value);
            }
            float v[GalaxianSound::kVoices];
            snd_.step(v);
            for (int k = 0; k < GalaxianSound::kVoices; ++k) sum[k] += v[k];
        }
        if (n == 0) continue;
        // The docking clunk (Moon Cresta), where the rocket is.
        float clunk = 0.0f;
        if (clunk_samples_ >= 0) {
            const double tc = double(clunk_samples_++) / double(rate);
            clunk = kClunkGain * clunk_sample(tc, clunk_noise_);
            if (tc >= kClunkSeconds) clunk_samples_ = -1;
        }
        if (mono) { // as the board
            const float v = float((sum[0] + sum[1] + sum[2] + sum[3]) / n * kSoundGain) + clunk;
            out[2 * j] += v;
            out[2 * j + 1] += v;
            continue;
        }
        if (clunk != 0.0f) {
            float g[2];
            pan_gains(pan_[GalaxianSound::kShot] * stereo_, g);
            out[2 * j] += clunk * g[0];
            out[2 * j + 1] += clunk * g[1];
        }
        // Each source goes to its place, with constant power; a move glides.
        float left = 0.0f, right = 0.0f;
        for (size_t k = 0; k < GalaxianSound::kVoices; ++k) {
            pan_[k] += (pan_to_[k] - pan_[k]) * std::min(glide, 1.0f);
            const float v = float(sum[k] / n * kSoundGain);
            float g[2];
            pan_gains(pan_[k] * stereo_, g);
            left += v * g[0];
            right += v * g[1];
        }
        out[2 * j] += left;
        out[2 * j + 1] += right;
    }
    // Keep the latches for a later call within the same frame.
    while (next < sound_writes_.size()) {
        const SoundWrite& w = sound_writes_[next++];
        snd_.write(w.reg, w.value);
    }
}

float Galaxian::stereo_position(float centre_x) {
    // The ship, which goes the farthest, has its centre from 5 to 216 (of 224).
    return std::clamp((centre_x - 110.5f) / 105.5f, -1.0f, 1.0f);
}

float Galaxian::ship_centre_x() const {
    if (moon_cresta()) {
        // Moon Cresta's rocket is tiles too, one stage or more docked, its
        // flame (tiles 54-5F) under the lowest stage, in two columns that
        // scroll with it: its centre at scroll - 8 (measured on the picture).
        // None (being docked, blowing up, between two ships): the last place.
        for (int col = 20; col < 31; ++col)
            for (int ty = 0; ty < 32; ++ty) {
                const uint8_t code = vram_[size_t(ty) * 32 + size_t(col)];
                // Scroll 0: the columns parked, the ship not placed yet.
                if (code >= 0x54 && code <= 0x5F && obj_[size_t(col) * 2] != 0) return float(obj_[size_t(col) * 2]) - 8.0f;
            }
        return ship_x_;
    }
    // Its tiles' columns scroll together; the missile waiting on the ship
    // (drawn at x = its coordinate - 16) shows its centre at 111.5 + scroll.
    // Scroll 127 parks the columns off the screen (no ship): the last place.
    const int scroll = int8_t(obj_[size_t(kShipColumn) * 2]);
    return scroll == 127 ? ship_x_ : 111.5f + float(scroll);
}

Galaxian::SoundPlaces Galaxian::sound_places() const {
    SoundPlaces p;
    if (!booted_) return p;
    if (moon_cresta()) {
        // Its rocket's centre goes from 14 to 200 (measured).
        p.ship = std::clamp((ship_centre_x() - 107.0f) / 93.0f, -1.0f, 1.0f);
        return moon_cresta_places(p);
    }
    p.ship = stereo_position(ship_centre_x());
    // The swarm: its alien tiles (blank slots are codes 10 and 2C-2F), each
    // column scrolled. A tile row ty is drawn, upright, at x = 223 - (8 ty + 4
    // - 16 - scroll).
    float sum = 0.0f;
    for (int col = kSwarmFirstColumn; col <= kSwarmLastColumn; ++col) {
        const int scroll = obj_[size_t(col) * 2];
        for (int ty = 0; ty < 32; ++ty) {
            const uint8_t code = vram_[size_t(ty) * 32 + size_t(col)];
            if (code == 0x10 || (code >= 0x2C && code <= 0x2F)) continue;
            const int row = (ty * 8 + 4 - kFirstLine - scroll) & 0xFF;
            if (row >= kNativeHeight) continue;
            sum += float(kNativeHeight - 1 - row);
            ++p.aliens;
        }
    }
    if (p.aliens > 0) p.swarm = stereo_position(sum / float(p.aliens));
    // The aliens out of the swarm are sprites; codes 1C-1F are an alien
    // blowing up (in the swarm or diving).
    // A sprite's top row as drawn (the first three one line lower), its
    // centre upright at x = 223 - (row + 7.5). Half out at the top or the
    // bottom (x byte under 8 or over 248), it is going round: not counted.
    sum = 0.0f;
    float boom_sum = 0.0f;
    int booms = 0;
    for (int i = 0; i < 8; ++i) {
        const uint8_t* s = &obj_[0x40 + size_t(i) * 4];
        const int row = int(uint8_t(240 - (s[0] - (i < 3 ? 1 : 0)))) - kFirstLine;
        if (row <= -16 || row >= kNativeHeight || s[3] < 8 || s[3] > 248) continue;
        const float x = float(kNativeHeight - 1) - (float(row) + 7.5f);
        const int code = s[1] & 0x3F;
        if (code >= 0x1C && code <= 0x1F) {
            boom_sum += x;
            ++booms;
        } else {
            sum += x;
            ++p.diving;
        }
    }
    p.divers = p.diving > 0 ? stereo_position(sum / float(p.diving)) : divers_;
    // The dive whistle: the tone on, both volume latches (6, 7) off; the
    // tunes and the aliens hit set one of them.
    p.whistle = pitch_ != 0xFF && !sound_[6] && !sound_[7];
    // An alien hit: its tune starts with the explosion and lasts a little
    // longer, until the tone stops or whistles.
    if (booms > 0) {
        p.boom = stereo_position(boom_sum / float(booms));
        p.booming = true;
    } else {
        p.boom = boom_;
        p.booming = boom_on_ && pitch_ != 0xFF && !p.whistle;
    }
    p.voice[GalaxianSound::kTone] = p.whistle ? p.divers : p.booming ? p.boom : 0.0f;
    p.voice[GalaxianSound::kHum] = p.swarm;
    p.voice[GalaxianSound::kHit] = p.ship;
    p.voice[GalaxianSound::kShot] = p.ship;
    return p;
}

// Moon Cresta docking: the stage coming down and the rocket are sprites
// 10-17 (at least two), all in one column once the stage is snapped on.
bool Galaxian::docking_aligned() const {
    int n = 0, lo = 256, hi = -1;
    for (int k = 0; k < 8; ++k) {
        const uint8_t* s = &obj_[0x40 + k * 4];
        const int code = s[1] & 0x3F;
        if (code < 0x10 || code > 0x17) continue;
        ++n;
        lo = std::min(lo, int(s[0]));
        hi = std::max(hi, int(s[0]));
    }
    return n >= 2 && hi - lo <= 20;
}

int Galaxian::rocket_stages() const {
    const int m = rocket_stage_mask();
    return (m & 1) + (m >> 1 & 1) + (m >> 2 & 1);
}

std::array<uint32_t, 256> Galaxian::sprite_picture(int code, int colour) const {
    std::array<uint32_t, 256> out;
    out.fill(kClear);
    const size_t at = size_t(sprite_code(code & 0x3F)) * 256;
    if (at + 256 > sprites_.size()) return out;
    // Upright (a quarter turn): column u of the picture is the sprite's line 15 - u.
    for (int v = 0; v < 16; ++v)
        for (int u = 0; u < 16; ++u) {
            const int pen = sprites_[at + size_t(15 - u) * 16 + size_t(v)];
            if (pen) out[size_t(v) * 16 + size_t(u)] = palette_[size_t((colour & 7) * 4 + pen)];
        }
    return out;
}

int Galaxian::rocket_stage_mask() const {
    int m = 0;
    for (int col = 20; col < 31; ++col)
        for (int ty = 0; ty < 32; ++ty) {
            const uint8_t v = vram_[size_t(ty) * 32 + size_t(col)];
            if (v >= 0x40 && v <= 0x43) m |= 1;
            else if (v >= 0x44 && v <= 0x4B) m |= 2;
            else if (v >= 0x4C && v <= 0x53) m |= 4;
        }
    return m;
}

std::array<Galaxian::RocketStage, 3> Galaxian::rocket_stage_states() const {
    std::array<RocketStage, 3> out;
    for (size_t k = 0; k < out.size(); ++k) out[k] = RocketStage(std::min<uint8_t>(peek(kStageStates[k]), 3));
    return out;
}

// The docking clunk: a short click, a low thud and the ringing of a metal
// plate (inharmonic partials, the higher ones dying first, two beating).
float Galaxian::clunk_sample(double t, uint32_t& noise) {
    if (t < 0.0 || t >= kClunkSeconds) return 0.0f;
    constexpr double kTwoPi = 6.283185307179586;
    noise = noise * 1664525u + 1013904223u;
    const double white = double(int32_t(noise)) / 2147483648.0;
    double v = 0.55 * white * std::exp(-t / 0.004);
    v += 0.6 * std::sin(kTwoPi * (70.0 * t + 40.0 * 0.03 * (1.0 - std::exp(-t / 0.03)))) * std::exp(-t / 0.08);
    static constexpr double kFreq[] = {523.0, 526.5, 1187.0, 1843.0, 2652.0, 3317.0};
    static constexpr double kAmp[] = {0.22, 0.18, 0.26, 0.18, 0.12, 0.08};
    static constexpr double kDecay[] = {0.30, 0.26, 0.20, 0.13, 0.09, 0.06};
    for (size_t i = 0; i < 6; ++i) v += kAmp[i] * std::sin(kTwoPi * kFreq[i] * t) * std::exp(-t / kDecay[i]);
    // Fade out the last 50 ms.
    if (t > kClunkSeconds - 0.05) v *= (kClunkSeconds - t) / 0.05;
    return float(v);
}

// Moon Cresta (verified on mouncrst): no swarm, the hum unused; the aliens
// are sprites 20-2F, an alien blowing up 1C-1F, the rocket arriving or
// docking 10-17, the rocket blowing up 30-3F, 09 an empty one. The tone
// generator warbles with the aliens' flight with VOL2 alone; with both, it
// plays the tunes and an alien's explosion.
Galaxian::SoundPlaces Galaxian::moon_cresta_places(SoundPlaces p) const {
    float sum = 0.0f, boom_sum = 0.0f;
    int booms = 0;
    for (int i = 0; i < 8; ++i) {
        const uint8_t* s = &obj_[0x40 + size_t(i) * 4];
        const int row = int(uint8_t(240 - (s[0] - (i < 3 ? 1 : 0)))) - kFirstLine;
        if (row <= -16 || row >= kNativeHeight || s[3] < 8 || s[3] > 248) continue;
        const float x = float(kNativeHeight - 1) - (float(row) + 7.5f);
        const int code = s[1] & 0x3F;
        if (code >= 0x1C && code <= 0x1F) {
            boom_sum += x;
            ++booms;
        } else if (code >= 0x20 && code <= 0x2F) {
            sum += x;
            ++p.diving;
        }
    }
    p.divers = p.diving > 0 ? stereo_position(sum / float(p.diving)) : divers_;
    p.whistle = pitch_ != 0xFF && sound_[7] && !sound_[6];
    if (booms > 0) {
        p.boom = stereo_position(boom_sum / float(booms));
        p.booming = true;
    } else {
        p.boom = boom_;
        p.booming = boom_on_ && pitch_ != 0xFF && sound_[6] && sound_[7];
    }
    p.voice[GalaxianSound::kTone] = p.whistle ? p.divers : p.booming ? p.boom : 0.0f;
    p.voice[GalaxianSound::kHum] = 0.0f;
    p.voice[GalaxianSound::kHit] = p.ship;
    p.voice[GalaxianSound::kShot] = p.ship;
    return p;
}

GalaxianEvents GalaxianWatcher::update(const Galaxian& g) {
    GalaxianEvents ev;
    if (!g.game_running()) {
        valid_ = false;
        reloading_ = false;
        return ev;
    }
    const uint8_t latch = g.sound_latch(), lives = g.peek(g.facts().lives), player = g.peek(g.facts().player_up) & 1;
    if (valid_ && player == player_) {
        const uint8_t rise = uint8_t(latch & ~latch_);
        if (rise & 0x20) ev.shot = true;
        // HIT sounds only the ship blowing up; the game takes the ship off
        // the count at once: the last one leaves none, for the other player
        // too when two play (their ships are kept apart meanwhile).
        if (rise & 0x08) {
            ev.death = true;
            const uint8_t other = g.peek(player ? g.facts().saved_lives1 : g.facts().saved_lives2);
            // Moon Cresta counts the ship blowing up until the next one comes.
            const int left = g.moon_cresta() ? lives - 1 : lives;
            ev.last_life = left <= 0 && (g.players() == 1 || other == 0);
        }
        // One more: the bonus ship. A game starts from none to all at once;
        // when the player up changes, the game clears the count then, about
        // half a second later, loads the new player's: not a bonus either.
        if (lives == 0 && lives_ != 0 && !ev.death) reloading_ = true;
        if (lives > lives_) {
            if (lives == lives_ + 1 && !reloading_) ev.extra_life = true;
            reloading_ = false;
        }
    } else if (valid_) {
        reloading_ = true; // the other player's turn: their ships are on their way
    }
    valid_ = true;
    latch_ = latch;
    lives_ = lives;
    player_ = player;
    return ev;
}

bool Galaxian::game_running() const {
    const Facts& k = facts();
    const uint8_t s = peek(k.state);
    if (moon_cresta()) return booted_ && s == 1 && peek(k.playing) == 1 && !awaiting_start_;
    return booted_ && (s == 3 || s == 4);
}
int Galaxian::credits() const {
    if (!booted_) return 0;
    const uint8_t c = peek(facts().credits);
    return moon_cresta() ? bcd(c) : std::min<int>(c, 99);
}
int Galaxian::players() const { return booted_ && peek(facts().two_players) ? 2 : 1; }
int Galaxian::current_player() const { return peek(facts().player_up) & 1; }

namespace {
// Three BCD bytes at `a`: the low byte first, or the high one.
int bcd_score(const Galaxian& g, uint16_t a, bool high_first) {
    const int b0 = bcd(g.peek(a)), b1 = bcd(g.peek(uint16_t(a + 1))), b2 = bcd(g.peek(uint16_t(a + 2)));
    return high_first ? b0 * 10000 + b1 * 100 + b2 : b2 * 10000 + b1 * 100 + b0;
}
} // namespace

int Galaxian::score(int player) const {
    if (!booted_) return 0;
    const Facts& k = facts();
    if (k.swapped_blocks) {
        const int up = game_running() ? current_player() : last_up_;
        if (player == up) return bcd_score(*this, k.score1, true);
        return bcd_score(*this, player ? k.saved_score2 : k.saved_score1, true);
    }
    return bcd_score(*this, player ? k.score2 : k.score1, k.high_first);
}

int Galaxian::lives() const { return booted_ ? peek(facts().lives) : 0; }

int Galaxian::high_score() const {
    if (!booted_) return 0;
    return bcd_score(*this, facts().hi_score, facts().high_first);
}

void Galaxian::set_high_score(int score) {
    score = std::clamp(score, 0, 999990);
    const Facts& k = facts();
    const uint8_t lo = to_bcd(score % 100), mid = to_bcd(score / 100 % 100), hi = to_bcd(score / 10000);
    poke(k.hi_score, k.high_first ? hi : lo);
    poke(uint16_t(k.hi_score + 1), mid);
    poke(uint16_t(k.hi_score + 2), k.high_first ? lo : hi);
}

// Moon Cresta's table (8042: five scores, 3 BCD bytes each, best first;
// 8054: their names, 10 letters each, 14 bytes apart) shows the
// application's records, with the game's own 5000s (no name) after them.
void Galaxian::set_score_list(const std::vector<ScoreEntry>& list) {
    if (!moon_cresta() || !booted_ || list.empty()) return;
    static constexpr uint8_t kNoName[10] = {0x3E, 0x3C, 0x3A, 0x38, 0x36, 0x34, 0x32, 0x30, 0x24, 0x24};
    std::vector<ScoreEntry> rows;
    for (const ScoreEntry& e : list)
        if (e.score > 0) rows.push_back(e);
    std::stable_sort(rows.begin(), rows.end(), [](const ScoreEntry& a, const ScoreEntry& b) { return a.score > b.score; });
    for (int i = 0; i < 5; ++i) {
        const bool mine = size_t(i) < rows.size() && rows[size_t(i)].score >= 5000;
        const int v = mine ? std::clamp(rows[size_t(i)].score, 0, 999990) : 5000;
        const uint16_t at = uint16_t(0x8042 + i * 3), name = uint16_t(0x8054 + i * 14);
        poke(at, to_bcd(v / 10000));
        poke(uint16_t(at + 1), to_bcd(v / 100 % 100));
        poke(uint16_t(at + 2), to_bcd(v % 100));
        for (int k = 0; k < 10; ++k) {
            uint8_t c = kNoName[k];
            if (mine) {
                const std::string& n = rows[size_t(i)].initials;
                const char ch = size_t(k) < n.size() ? n[size_t(k)] : ' ';
                c = ch >= 'A' && ch <= 'Z' ? uint8_t(0x0A + (ch - 'A')) : ch >= '0' && ch <= '9' ? uint8_t(ch - '0') : 0x24;
            }
            poke(uint16_t(name + k), c);
        }
    }
}

uint8_t Galaxian::sound_latch() const {
    uint8_t v = 0;
    for (int k = 0; k < 8; ++k) v |= uint8_t(sound_[size_t(k)] << k);
    return v;
}

std::vector<uint8_t> Galaxian::save_state() const {
    std::vector<uint8_t> out;
    auto put32 = [&](uint32_t v) {
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    auto put64 = [&](uint64_t v) {
        for (int k = 0; k < 8; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    put32(moon_cresta() ? kMoonStateMagic : kStateMagic);
    cpu_.save(out);
    out.insert(out.end(), ram_.begin(), ram_.end());
    out.insert(out.end(), vram_.begin(), vram_.end());
    out.insert(out.end(), obj_.begin(), obj_.end());
    out.insert(out.end(), sound_.begin(), sound_.end());
    out.push_back(lfo_);
    out.push_back(pitch_);
    out.push_back(uint8_t((nmi_on_ ? 1 : 0) | (stars_on_ ? 2 : 0) | (flip_x_ ? 4 : 0) | (flip_y_ ? 8 : 0) |
                          (booted_ ? 16 : 0)));
    out.push_back(uint8_t(std::min(boot_frames_, 255)));
    put32(star_origin_);
    put64(uint64_t(cycle_debt_));
    put64(frames_);
    if (moon_cresta()) {
        auto put16 = [&](uint16_t v) {
            out.push_back(uint8_t(v & 0xFF));
            out.push_back(uint8_t(v >> 8 & 0xFF));
        };
        out.push_back(uint8_t(gfx_bank_[0] | gfx_bank_[1] << 1 | gfx_bank_[2] << 2));
        out.push_back(uint8_t(last_up_ & 1));
        out.push_back(uint8_t(int8_t(dock_flag_)));
        for (int top : dock_top_) put16(uint16_t(int16_t(top)));
        put64(uint64_t(dock_moved_));
        put64(uint64_t(docked_at_));
        put32(uint32_t(int32_t(clunk_samples_)));
    }
    return out;
}

bool Galaxian::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Galaxian*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Galaxian::load_state(const std::vector<uint8_t>& data) {
    constexpr size_t kMoonExtra = 1 + 1 + 8 * 2 + 8 + 8 + 4;
    const size_t base = 4 + Z80::kStateSize + ram_.size() + vram_.size() + obj_.size() + sound_.size() + 4 + 4 + 8 + 8;
    const bool has_moon_extra = moon_cresta() && data.size() == base + 1 + kMoonExtra;
    if (moon_cresta()) {
        if (data.size() != base + 1 && !has_moon_extra) return false;
    } else if (data.size() != base) {
        return false;
    }
    awaiting_start_ = false;
    coins_seen_ = coin_in_seen_ = -1;
    dock_flag_ = -1;
    dock_top_.fill(-1);
    dock_moved_ = -1;
    docked_at_ = -1;
    clunk_samples_ = -1;
    const uint8_t* p = data.data();
    auto get16 = [&]() {
        uint16_t v = uint16_t(p[0]) | uint16_t(p[1]) << 8;
        p += 2;
        return v;
    };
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
    if (get32() != (moon_cresta() ? kMoonStateMagic : kStateMagic)) return false;
    if (!cpu_.load(p, Z80::kStateSize)) return false;
    p += Z80::kStateSize;
    std::memcpy(ram_.data(), p, ram_.size()); p += ram_.size();
    std::memcpy(vram_.data(), p, vram_.size()); p += vram_.size();
    std::memcpy(obj_.data(), p, obj_.size()); p += obj_.size();
    std::memcpy(sound_.data(), p, sound_.size()); p += sound_.size();
    lfo_ = *p++;
    pitch_ = *p++;
    const uint8_t f = *p++;
    nmi_on_ = f & 1;
    stars_on_ = f & 2;
    flip_x_ = f & 4;
    flip_y_ = f & 8;
    booted_ = f & 16;
    boot_frames_ = *p++;
    star_origin_ = get32() % kStarPeriod;
    cycle_debt_ = int64_t(get64());
    frames_ = get64();
    if (moon_cresta()) {
        const uint8_t b = *p++;
        for (int k = 0; k < 3; ++k) gfx_bank_[size_t(k)] = b >> k & 1;
        if (has_moon_extra) {
            last_up_ = *p++ & 1;
            dock_flag_ = int(int8_t(*p++));
            for (int& top : dock_top_) top = int(int16_t(get16()));
            dock_moved_ = int64_t(get64());
            docked_at_ = int64_t(get64());
            clunk_samples_ = int(int32_t(get32()));
        } else {
            last_up_ = current_player();
        }
    }
    ++picture_epoch_;
    sound_writes_.clear();
    return true;
}

} // namespace ae
