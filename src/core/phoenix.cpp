#include "core/phoenix.h"
#include "core/stereo.h"
#include "core/game_text.h"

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

constexpr uint32_t kStateMagic = 0x32584850; // "PHX2"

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
    GameInfo g{"phoenix", "Phoenix", "Amstar", 1980, 12, kScreenWidth, kScreenHeight, kRefreshHz, false, 3, 999999};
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
    // The letters the font lacks, in its pen.
    std::array<char32_t, 256> decode{};
    decode[0] = U' ';
    decode[0x2b] = U'-';
    for (int c = 0; c < 10; ++c) decode[size_t(kDigit0 + c)] = U'0' + char32_t(c);
    for (int c = 0; c < 26; ++c) decode[size_t(1 + c)] = U'A' + char32_t(c);
    extra_ = missing_letters(phoenix_phrases(), decode);
    for (char32_t c : missing_letters(phoenix_prompt_phrases(), decode))
        if (extra_.find(c) == std::u32string::npos) extra_.push_back(c);
    uint8_t a[64];
    for (int i = 0; i < 64; ++i) a[i] = uint8_t(tile_pixel(1, i >> 3, i & 7));
    letter_pen_ = tile_ink(a);
    reset();
}

void Phoenix::reset() {
    cpu_.reset();
    for (auto& p : vram_) p.fill(0);
    page_ = palette_bank_ = 0;
    shown_fg_.fill(0);
    scroll_ = 0;
    latch_a_ = latch_b_ = 0;
    // Power on: the beam at the top of the picture, 48 lines after the
    // vertical blank began (the first frame is short).
    t_ = int64_t(kLines - kVisibleLines) * kCyclesPerLine;
    frames_ = 0;
    booted_ = false;
    sky_rows_ = 0;
    sky_scroll_ = 0;
    std::fill(picture_.begin(), picture_.end(), 0xFF000000u);
    sound_writes_.clear();
    snd_a_ = snd_b_ = 0;
    snd_.reset();
    effect_step_ = noise_step_ = melody_step_ = 0.0;
    for (double& v : last_) v = 0.0;
    dc_[0] = dc_[1] = 0.0;
    events_ = {};
    blasts_.clear();
    sites_.clear();
    watch_valid_ = false;
    mothership_wait_ = 0;
    shield_ = false;
    ship_x_ = kScreenWidth / 2.0f;
    for (int k = 0; k < 3; ++k) place_[k] = pan_[k] = 0.0f;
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
    if (addr >= 0x4000 && addr < 0x5000) {
        vram_[size_t(page_)][addr & 0xFFF] = v;
        translate_foreground();
    }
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
    // The sky's place: one line further at each step of the scroll down
    // (the register going down), back to 0 when the background is set up
    // again (the scroll jumps).
    const int step = int(int8_t(uint8_t(sky_scroll_ - scroll_)));
    if (std::abs(step) > 4) {
        sky_rows_ = 0;
    } else {
        sky_rows_ = std::max(0, sky_rows_ + step);
    }
    sky_scroll_ = scroll_;
    translate_foreground();
    watch();
}

int Phoenix::wave() const {
    const uint8_t v = vram_[size_t(page_)][0x3B8]; // the wave's step: even setting up, odd playing; high nibble the round
    if (v == 0xFF) return -1;
    return (v & 0x0F) >> 1;
}

// Digits, letters and "-" of the font, then the letters drawn here.
uint16_t Phoenix::letter_tile(char32_t c) const {
    c = latin_twin(c);
    if (c >= U'0' && c <= U'9') return uint16_t(kDigit0 + c - U'0');
    if (c >= U'A' && c <= U'Z') return uint16_t(1 + c - U'A');
    if (c >= U'a' && c <= U'z') return uint16_t(1 + c - U'a');
    if (c == U'-') return 0x2b;
    const size_t at = extra_.find(c);
    return at == std::u32string::npos ? uint16_t(0) : uint16_t(kExtra + at);
}

int Phoenix::tile_pixel(uint16_t code, int line, int bit) const {
    if (code >= kExtra) {
        // Upright: the board's lines go right to left, its bits down.
        const uint8_t* g = fallback_glyph_bold(extra_[size_t(code - kExtra)]);
        return g && (g[bit] & (0x80 >> (7 - line))) ? letter_pen_ : 0;
    }
    const uint8_t* gfx = rom_.data() + kFgTiles + code * 8 + line;
    return ((gfx[0x800] >> bit) & 1) << 1 | ((gfx[0] >> bit) & 1);
}

void Phoenix::set_text_language(int lang) {
    Board::set_text_language(lang);
    translate_foreground();
}

uint16_t Phoenix::shown_tile(size_t cell) const {
    return text_language_ == GlEn ? vram_[size_t(page_)][cell] : shown_fg_[cell];
}

void Phoenix::translate_foreground() {
    if (text_language_ == GlEn) return;
    std::copy_n(vram_[size_t(page_)].data(), shown_fg_.size(), shown_fg_.data());
    // Match the ROM's actual cells, including the space needed by longer
    // messages. Never erase a sprite just because it crosses a text row.
    struct Place {
        int row, x;
    };
    static constexpr Place kPlaces[] = {{0, 9}, {0, 0}, {0, 18}, {8, 7}, {8, 6}, {12, 4}, {12, 1}, {14, 3}};
    const auto phrases = phoenix_phrases();
    for (size_t k = 0; k < phrases.size() && k < std::size(kPlaces); ++k) {
        const GamePhrase& p = phrases[k];
        const auto [row, x] = kPlaces[k];
        const std::string_view source = p.pattern;
        int visible = int(source.size());
        if (p.typed)
            while (visible && !fg_tile(x + visible - 1, row)) --visible;
        bool there = visible > 0;
        for (int i = 0; i < visible && there; ++i)
            there = fg_tile(x + i, row) == (source[size_t(i)] == ' ' ? 0 : letter_tile(char32_t(source[size_t(i)])));
        if (!there) continue;
        const std::u32string target = phrase_text(p, text_language_);
        const int spare = int(source.size()) - int(target.size());
        const int offset = p.align > 0 ? spare : spare / 2;
        for (int i = 0; i < int(source.size()); ++i) {
            const int j = i - offset;
            shown_fg_[size_t((25 - x - i) * 32 + row)] =
                j >= 0 && j < int(target.size()) && (!p.typed || j < visible) ? letter_tile(target[size_t(j)]) : uint16_t(0);
        }
    }
}

void Phoenix::render_native(uint32_t* out) const {
    const auto& ram = vram_[size_t(page_)];
    const uint8_t* bg_gfx = rom_.data() + kBgTiles;
    const int bank = palette_bank_ << 6;
    const bool hide_coins = coins_hidden();
    const bool prompt = start_prompt();
    for (int y = 0; y < kNativeHeight; ++y) {
        const int row = y >> 3, line = y & 7;
        for (int x = 0; x < kNativeWidth; ++x) {
            // Foreground first: pen 0 lets the background through.
            uint16_t fcode = shown_tile(size_t(row * 32 + (x >> 3)));
            if (hide_coins && (x >> 3) == 2 && row <= kCoinRow && row > kCoinRow - 6) fcode = 0;
            if (prompt && ((x >> 3) == 5 || (x >> 3) == 7 || (x >> 3) == 9))
                fcode = prompt_tile(25 - row, x >> 3);
            const int fp = tile_pixel(fcode, line, x & 7);
            int pen;
            if (fp) {
                pen = bank | 0x20 | (fcode < kExtra ? fcode >> 5 : 0) << 2 | fp;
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

bool Phoenix::start_prompt() const {
    // Letters are printed one at a time. Recognise the initial I before
    // the rest of INSERT, and the price rows if the heading is cleared.
    if (!hide_credit_text || game_running()) return false;
    return (fg_tile(7, 5) == 9 && (fg_tile(8, 5) == 0 || fg_tile(8, 5) == 14)) ||
           (fg_tile(3, 7) == 0x1f && fg_tile(5, 7) == 0x21 && fg_tile(6, 7) == 0x10) ||
           (fg_tile(3, 9) == 0x1f && fg_tile(5, 9) == 0x22 && fg_tile(6, 9) == 0x10);
}

void Phoenix::set_start_keys(std::string p1, std::string p2) {
    start_keys_ = {std::move(p1), std::move(p2)};
}

// Replace only the displayed tile codes. Follow the ROM's typewriter cursor
// and retain its brackets, character graphics, palette and transparent pens.
uint16_t Phoenix::prompt_tile(int col, int line) const {
    const auto phrases = phoenix_prompt_phrases();
    std::u32string text;
    int left;
    if (line == 5) {
        text = phrase_text(phrases[0], text_language_);
        left = (26 - int(text.size())) / 2;
    } else {
        if (col <= 3 || col >= 22) return fg_tile(col, line);
        if (col < 14) {
            text = phrase_text(phrases[line == 7 ? 1 : 2], text_language_);
            left = text.size() > 9 ? 4 : 5;
        } else {
            text = utf8_to_u32(start_keys_[line == 7 ? 0 : 1]);
            left = text.size() > 7 ? 14 : 15;
        }
    }
    const int i = col - left;
    if (i < 0 || i >= int(text.size())) return 0;
    // The original heading runs from column 7 through 18. Spaces in
    // INSERT  COIN and the price rows have no tile of their own.
    const int cursor = line == 5 ? 7 + i * 11 / (int(text.size()) - 1) : col;
    if (!fg_tile(cursor, line)) {
        int next = cursor + 1;
        while (next <= 22 && !fg_tile(next, line)) ++next;
        if (next > 22) return 0;
    }
    return letter_tile(text[size_t(i)]);
}

bool Phoenix::coins_hidden() const {
    // "COIN 00" (second line, centre): the launcher inserts the coins.
    const auto& ram = vram_[size_t(page_)];
    return hide_credit_text && ram[size_t(kCoinRow * 32 + 2)] == 0x03 && ram[size_t((kCoinRow - 1) * 32 + 2)] == 0x0F &&
           ram[size_t((kCoinRow - 2) * 32 + 2)] == 0x09 && ram[size_t((kCoinRow - 3) * 32 + 2)] == 0x0E;
}

Phoenix::FgPixel Phoenix::fg_pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= kScreenWidth || y >= kScreenHeight || rom_.size() < kImageSize) return {0, 0};
    const int ny = kNativeHeight - 1 - x, nx = y; // the board's raster
    const int line_tile = nx >> 3;
    // The hidden "COIN 00": not there (the background shows).
    if ((nx >> 3) == 2 && (ny >> 3) <= kCoinRow && (ny >> 3) > kCoinRow - 6 && coins_hidden()) return {0, 0};
    const uint16_t code = (line_tile == 5 || line_tile == 7 || line_tile == 9) && start_prompt()
                              ? prompt_tile(x >> 3, line_tile)
                              : shown_tile(size_t((ny >> 3) * 32 + line_tile));
    return {code < kExtra ? uint8_t(code) : uint8_t(1), uint8_t(tile_pixel(code, ny & 7, nx & 7))};
}

uint32_t Phoenix::bg_rgb(int x, int y) const {
    if (x < 0 || y < 0 || x >= kScreenWidth || y >= kScreenHeight || rom_.size() < kImageSize) return 0xFF000000u;
    const int ny = kNativeHeight - 1 - x, nx = y;
    const int line = ny & 7;
    const int bx = (nx + scroll_) & 0xFF;
    const uint8_t code = vram_[size_t(page_)][size_t(0x800 + (ny >> 3) * 32 + (bx >> 3))];
    const uint8_t* bg_gfx = rom_.data() + kBgTiles;
    const int bit = bx & 7;
    const int bp = ((bg_gfx[0x800 + code * 8 + line] >> bit) & 1) << 1 | ((bg_gfx[code * 8 + line] >> bit) & 1);
    return palette_[size_t((palette_bank_ << 6) | (code >> 5) << 2 | bp)];
}

uint8_t Phoenix::bg_code(int x, int y) const {
    if (x < 0 || y < 0 || x >= kScreenWidth || y >= kScreenHeight) return 0;
    const int ny = kNativeHeight - 1 - x, bx = (y + scroll_) & 0xFF;
    return vram_[size_t(page_)][size_t(0x800 + (ny >> 3) * 32 + (bx >> 3))];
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
    // Each part at the place of what makes it, gliding there (no click);
    // the melody in the middle.
    const bool stereo = stereo_ > 0.0f;
    const float glide = std::min(1.0f, 1.0f / (kPanGlideSeconds * float(rate)));
    for (int j = 0; j < frames; ++j) {
        for (int k = 0; k < 3; ++k) {
            Part& p = parts[k];
            *p.step += p.rate / rate;
            const int n = int(*p.step);
            *p.step -= n;
            if (n == 0) {
                // Upsampled (the melody): hold the last sample.
                continue;
            }
            double sum = 0.0, sum2 = 0.0;
            for (int i = 0; i < n; ++i, ++p.done) {
                const int cyc = int(int64_t(p.done) * kCyclesPerFrame / p.total);
                while (p.next < sound_writes_.size() && sound_writes_[p.next].cycle <= cyc) apply(k, sound_writes_[p.next++]);
                if (k == 0) {
                    snd_.effects_step();
                    sum += snd_.effect_out(0);
                    sum2 += snd_.effect_out(1);
                } else {
                    sum += k == 1 ? snd_.noise_step() : snd_.melody_step();
                }
            }
            if (k == 0) {
                last_[0] = sum / n * PhoenixSound::kEffectMix;
                last_[1] = sum2 / n * PhoenixSound::kEffectMix;
            } else {
                last_[k + 1] = sum / n * (k == 1 ? PhoenixSound::kNoiseMix : PhoenixSound::kMelodyMix);
            }
        }
        double l = last_[3], r = last_[3];
        for (int k = 0; k < 3; ++k) {
            float g[2] = {1.0f, 1.0f};
            if (stereo) {
                pan_[k] += (place_[k] - pan_[k]) * glide;
                pan_gains(pan_[k] * stereo_, g);
            }
            l += last_[k] * g[0];
            r += last_[k] * g[1];
        }
        // The amplifier's coupling capacitor (MAME has none: the noise and
        // the melody, one sided, would else shift the speaker's centre).
        dc_[0] += (l - dc_[0]) * dc_k;
        dc_[1] += (r - dc_[1]) * dc_k;
        out[2 * j] += float((l - dc_[0]) * kSoundGain);
        out[2 * j + 1] += float((r - dc_[1]) * kSoundGain);
    }
    // Keep the latches for a later call within the same frame.
    for (int k = 0; k < 3; ++k)
        while (parts[k].next < sound_writes_.size()) apply(k, sound_writes_[parts[k].next++]);
}

// ---------------------------------------------------------------- events

float Phoenix::stereo_position(float x) {
    // Things are about 16 pixels wide; they reach both edges.
    return std::clamp((x - kScreenWidth / 2.0f) / (kScreenWidth / 2.0f - 8.0f), -1.0f, 1.0f);
}

void Phoenix::watch() {
    events_ = {};
    blasts_.clear();
    if (!game_running()) {
        watch_valid_ = false;
        sites_.clear();
        shield_ = false;
        for (float& v : place_) v = 0.0f;
        return;
    }
    const auto& ram = vram_[size_t(page_)];
    const int phase = ram[kPhase];
    const int lives = this->lives();
    auto tile = [&](int cx, int cy) { return ram[size_t((25 - cx) * 32 + cy)]; };

    // The ship: two tiles wide in lines 27-28 (its force field reaches
    // lines 26-29); its centre from its pixels.
    int lo = 9999, hi = -1;
    bool shield = false;
    for (int cy = 26; cy <= 29; ++cy)
        for (int cx = 0; cx < 26; ++cx) {
            const uint8_t c = tile(cx, cy);
            if (!ship_tile(c)) continue;
            if (c >= 0xE4) shield = true; // the shielded ship (E4-E7), the field (E8-FF)
            if (c >= 0xE8) continue; // the field's rings
            for (int x = cx * 8; x < cx * 8 + 8; ++x)
                for (int y = cy * 8; y < cy * 8 + 8; ++y)
                    if (fg_pixel(x, y).pixel) {
                        lo = std::min(lo, x);
                        hi = std::max(hi, x);
                        break;
                    }
        }
    if (hi >= 0) ship_x_ = (lo + hi) / 2.0f + 0.5f;
    shield_ = shield;

    // The player's shot leaves from just above the cannon (lines 24-26),
    // one at a time.
    bool shot_low = false;
    for (int cy = 24; cy <= 26 && !shot_low; ++cy)
        for (int cx = 0; cx < 26; ++cx)
            if (shot_tile(tile(cx, cy))) {
                shot_low = true;
                break;
            }

    // Birds blowing up: a 3 x 2 tile burst whose top left cell is C8 or CB
    // (they alternate), then a line of sparks (C0-C3) at the same place.
    for (Site& st : sites_) ++st.idle;
    float birds = 0.0f;
    int bird_count = 0;
    float bx = 0.0f, by = 0.0f;
    int boom_n = 0;
    for (int cy = 3; cy < 30; ++cy)
        for (int cx = 0; cx < 26; ++cx) {
            const uint8_t c = tile(cx, cy);
            if (bird_tile(c) && cy <= 26) {
                birds += float(cx * 8 + 4);
                ++bird_count;
            }
            if (c >= 0xC0 && c <= 0xE3 && cy <= 25) {
                // Explosions' tiles: the mothership's spreads over them.
                bx += float(cx * 8 + 4);
                by += float(cy * 8 + 4);
                ++boom_n;
            }
            if (c < 0xC0 || c > 0xDD) continue;
            // The explosion it belongs to: a big bird's halves drift apart (3
            // cells); a small bird's burst stays put, and the next bird of
            // the formation is 2 cells away (its own burst).
            Site* near = nullptr;
            int near_d = 1 << 20;
            const int reach = c >= 0xC4 && c <= 0xC7 ? 3 : 1;
            for (Site& st : sites_) {
                if (std::abs(st.cx - cx) > reach || std::abs(st.cy - cy) > 1) continue;
                // A burst after the sparks (C0-C3, its end) is another bird's,
                // and a big bird's halves are not a small bird's burst.
                if (blast_tile(c) && (!st.burst || st.sparks)) continue;
                if (c == 0xC4 && st.burst) continue;
                // The nearest (a small bird's sparks lie under and right of its burst's top left).
                const int d = std::abs(st.cx + 1 - cx) + std::abs(st.cy - cy) * 2 + (st.cy > cy ? 4 : 0);
                if (d < near_d) {
                    near_d = d;
                    near = &st;
                }
            }
            if (near) {
                near->idle = 0;
                if (near->burst && c >= 0xC0 && c <= 0xC3) near->sparks = true;
                if (c == 0xC4 || blast_tile(c)) { // follow it (a big bird's halves drift apart)
                    near->cx = cx;
                    near->cy = cy;
                }
            } else if ((blast_tile(c) || c == 0xC4) && phase != kPhaseDeath && last_phase_ != kPhaseDeath &&
                       phase != kPhaseMothershipDown && last_phase_ != kPhaseMothershipDown) {
                // (the ship's and the mothership's own explosions use the same tiles)
                // A small bird's burst, or a big bird's two halves (C4-C5 and
                // C6-C7 over D4-D7, the points between them) parting.
                sites_.push_back({cx, cy, 0, blast_tile(c), false});
                if (watch_valid_) {
                    events_.bird_hit = true;
                    if (c == 0xC4) blasts_.push_back({float(cx * 8 + 28), float(cy * 8 + 8), 3});
                    else blasts_.push_back({float(cx * 8 + 12), float(cy * 8 + 8), 0});
                }
            }
        }
    std::erase_if(sites_, [](const Site& st) { return st.idle > 8; });

    if (watch_valid_) {
        events_.shot = shot_low && !shot_low_ && phase == kPhasePlay;
        if (phase == kPhaseDeath && last_phase_ != kPhaseDeath) {
            events_.death = true;
            events_.last_life = lives <= 1;
            blasts_.push_back({ship_x_, 224.0f, 2});
        }
        // A bonus ship (lives only drop as the next ship comes in, and rise
        // from 0 as a game starts).
        events_.extra_life = lives > last_lives_ && last_lives_ > 0;
        if (phase == kPhaseMothershipDown && last_phase_ != kPhaseMothershipDown) {
            events_.mothership = true;
            mothership_wait_ = 6; // its tiles come a frame or two later
        }
        if (mothership_wait_ > 0 && (boom_n > 0 || mothership_wait_ == 1)) {
            blasts_.push_back(boom_n > 0 ? Blast{bx / float(boom_n), by / float(boom_n), 1}
                                         : Blast{kScreenWidth / 2.0f, 96.0f, 1});
            mothership_wait_ = 0;
        } else if (mothership_wait_ > 0) {
            --mothership_wait_;
        }
    }
    shot_low_ = shot_low;
    last_phase_ = phase;
    last_lives_ = lives;
    watch_valid_ = true;

    // Where each part is heard. Effect 2 and the noise: the shot (from the
    // cannon), a bird blowing up, the ship's death; between them, the
    // birds' warble, at their centre. Effect 1: the force field, else the
    // last explosion (the bird's, the mothership's sirens).
    const float ship = stereo_position(ship_x_);
    if (events_.shot) place_[1] = ship;
    for (const Blast& b : blasts_) place_[0] = place_[1] = place_[2] = stereo_position(b.x);
    if (phase == kPhaseDeath) place_[1] = place_[2] = ship;
    else if ((latch_a_ & 0x30) == 0 && sites_.empty() && bird_count > 0) place_[1] = stereo_position(birds / float(bird_count));
    if (phase != kPhaseDeath && (latch_a_ & 0x30) != 0) place_[2] = place_[1];
    if (shield_) place_[0] = ship;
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
int Phoenix::lives() const { return vram_[0][size_t(kLives + current_player())]; }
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
    translate_foreground();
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
    w.u32(uint32_t(sky_rows_));
    w.u8(sky_scroll_);
    snd_.save(out);
    return out;
}

bool Phoenix::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Phoenix*>(&other);
    if (o) *this = *o;
    return o != nullptr;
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
    uint32_t sky_rows = 0;
    uint8_t sky_scroll = 0;
    ok = ok && r.u8(page) && r.u8(bank) && r.u8(scroll) && r.u8(la) && r.u8(lb) && r.u32(t) && r.u64(frames) &&
         r.u8(booted) && r.u32(sky_rows) && r.u8(sky_scroll);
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
    translate_foreground();
    palette_bank_ = bank;
    scroll_ = scroll;
    latch_a_ = la;
    latch_b_ = lb;
    t_ = int32_t(t);
    frames_ = frames;
    booted_ = booted != 0;
    sky_rows_ = std::max(0, int32_t(sky_rows));
    sky_scroll_ = sky_scroll;
    snd_ = snd;
    sound_writes_.clear();
    snd_a_ = latch_a_;
    snd_b_ = latch_b_;
    return true;
}

} // namespace ae
