#include "core/gorf.h"

#include "core/gorf_text.h"
#include "core/path_utf8.h"
#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <type_traits>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    static const std::vector<RomSet> sets = {
        {"gorf",
         {
             {"gorf-a.bin", 0x0000, 0x1000, "76e2e3ad1a66755f1a369167fdb157690fd44a52"},
             {"gorf-b.bin", 0x1000, 0x1000, "2601faf12d0ab4972c5535ffd722b03ecd8c097c"},
             {"gorf-c.bin", 0x2000, 0x1000, "0b363a71d7585a4828e08668ebb2999c55e02721"},
             {"gorf-d.bin", 0x3000, 0x1000, "392214cc6ed4155bfe022d36f0f86c2594a5ab57"},
             {"gorf-e.bin", 0x8000, 0x1000, "720fb8b48e20c1fc281d8804259016c3c5364a07"},
             {"gorf-f.bin", 0x9000, 0x1000, "9c9d6d3bfee6556dc7a01de81d6148dd02f04fc9"},
             {"gorf-g.bin", 0xA000, 0x1000, "9edccceea5af015275582553ed238c40c73d8f4f"},
             {"gorf-h.bin", 0xB000, 0x1000, "5aa8d824814ee1c30eaf0044da78d3aa8220dcaa"},
         }},
    };
    return sets;
}

// The voice chip's ROM: inside the game's set, or beside it (votrsc01.zip).
const std::vector<RomSet>& voice_sets() {
    static const std::vector<RomSet> sets = {
        {"votrsc01", {{"sc01.bin", 0, uint32_t(Sc01::kRomSize), "268b5884dce04e49e2376df3e2dc82e852b708c1"}}},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x31524F47; // "GOR1"
constexpr int kStarPeriod = (1 << 17) - 1;

// The beam's line, counted from the first of the bitmap.
constexpr int bitmap_line(int v) { return (v - Gorf::kBitmapLine + Gorf::kLines) % Gorf::kLines; }

// Saves or loads a state field by field, little endian.
struct Saver {
    std::vector<uint8_t>& out;
    static constexpr bool loading = false;
    template <class T> void number(T& v) {
        const uint64_t x = uint64_t(v);
        for (size_t k = 0; k < sizeof(T); ++k) out.push_back(uint8_t(x >> (8 * k)));
    }
    void cpu(Z80& z) { z.save(out); }
};
struct Loader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    static constexpr bool loading = true;
    template <class T> void number(T& v) {
        if (size_t(end - p) < sizeof(T)) ok = false;
        if (!ok) return;
        uint64_t x = 0;
        for (size_t k = 0; k < sizeof(T); ++k) x |= uint64_t(*p++) << (8 * k);
        v = T(x);
    }
    void cpu(Z80& z) {
        if (size_t(end - p) < Z80::kStateSize || !z.load(p, Z80::kStateSize)) ok = false;
        else p += Z80::kStateSize;
    }
};
template <class Ar, class T> void field(Ar& ar, T& v) {
    if constexpr (std::is_same_v<T, double>) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, 8);
        ar.number(bits);
        std::memcpy(&v, &bits, 8);
    } else if constexpr (std::is_same_v<T, float>) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, 4);
        ar.number(bits);
        std::memcpy(&v, &bits, 4);
    } else if constexpr (std::is_same_v<T, bool>) {
        uint8_t b = v ? 1 : 0;
        ar.number(b);
        v = b != 0;
    } else {
        ar.number(v);
    }
}
template <class Ar, class T, size_t N> void field(Ar& ar, std::array<T, N>& a) {
    for (T& v : a) field(ar, v);
}
template <class Ar, class... T> void fields(Ar& ar, T&... v) { (field(ar, v), ...); }

template <class Ar> void chip(Ar& ar, AstrocadeSound::State& s) {
    fields(ar, s.reg, s.master, s.noise_clock, s.a, s.b, s.c, s.a_on, s.b_on, s.c_on, s.vibrato, s.noise);
}

// The first mission's sky, a bright blue behind everything: only it uses this
// colour, at the brightness 6 (0 to 4 as it fades in).
constexpr int kSkyColour = 0x1B;
constexpr uint8_t kSkyByte = kSkyColour << 3 | 3; // in the colour registers
constexpr float kMatteSaturation = 0.55f, kMatteBrightness = 0.5f;

// The same hue, half as bright and with half of its saturation.
uint32_t matte(int r, int g, int b) {
    const float grey = 0.299f * float(r) + 0.587f * float(g) + 0.114f * float(b);
    auto dim = [grey](int v) { return uint32_t((grey + (float(v) - grey) * kMatteSaturation) * kMatteBrightness); };
    return dim(r) << 16 | dim(g) << 8 | dim(b);
}

} // namespace

const GameInfo Gorf::kInfo = {
    "gorf", "Gorf", "Midway", 1981, 2, kScreenWidth, kScreenHeight, kRefreshHz, true, 1, 999990,
};

Gorf::Gorf()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [this](uint16_t port) { return in(port); },
          [this](uint16_t port, uint8_t v) { out(port, v); },
      }),
      rom_(kProgramSize, 0), picture_(size_t(kBeamWidth) * kBeamHeight, 0), voice_(kPixelHz) {
    build_palette();
    // The 17 bit shift registers behind the stars and the sparkle: bits 0-3
    // a brightness, bit 4 a star.
    stars_.resize(size_t(kStarPeriod));
    uint32_t s = 0;
    for (uint8_t& v : stars_) {
        s = s >> 1 | (((s >> 12 ^ ~s) & 1) << 16);
        v = uint8_t((s >> 4 & 1) << 3 | (s >> 12 & 1) << 2 | (s >> 16 & 1) << 1 | (s >> 8 & 1) | ((s & 0xFF) == 0xFE ? 0x10 : 0));
    }
    reset();
}

void Gorf::build_palette() {
    // 32 colours round the circle (the first one grey), 16 brightnesses.
    for (int c = 0; c < 32; ++c) {
        const double angle = c / 32.0 * 2.0 * 3.14159265358979323846;
        const float ry = c ? float(0.75 * std::sin(angle)) : 0.0f, by = c ? float(1.15 * std::cos(angle)) : 0.0f;
        for (int l = 0; l < 16; ++l) {
            const float y = float(l / 15.0);
            const int r = std::clamp(int((ry + y) * 255), 0, 255);
            const int g = std::clamp(int(((y - 0.299f * (ry + y) - 0.114f * (by + y)) / 0.587f) * 255), 0, 255);
            const int b = std::clamp(int((by + y) * 255), 0, 255);
            palette_[size_t(c * 16 + l)] = uint32_t(r << 16 | g << 8 | b);
            if (matte_sky_ && c == kSkyColour) palette_[size_t(c * 16 + l)] = matte(r, g, b);
        }
    }
}

RomLoadResult Gorf::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (!r.ok) return r;
    // The voice's ROM is optional.
    namespace fs = std::filesystem;
    const fs::path folder = path_from_utf8(path).parent_path();
    bool found = false;
    for (const fs::path& p : {path_from_utf8(path), folder / "votrsc01.zip", folder / "votrsc01"}) {
        std::error_code ec;
        if (!fs::exists(p, ec)) continue;
        const RomLoadResult v = load_rom_set(path_to_utf8(p), voice_sets(), Sc01::kRomSize);
        if (!v.ok || !v.verified) continue;
        std::copy(v.program.begin(), v.program.end(), r.program.begin() + kVoice);
        found = true;
        break;
    }
    r.messages.push_back(found ? "voice ROM verified (votrsc01)" : "no voice ROM (votrsc01.zip): approximate voice");
    load_image(r.program, found);
    return r;
}

void Gorf::load_image(const std::vector<uint8_t>& image, bool voice_rom) {
    std::vector<uint8_t> all = image;
    all.resize(kImageSize, 0);
    rom_.assign(all.begin(), all.begin() + kProgramSize);
    if (voice_rom) voice_.set_rom(all.data() + kVoice);
    else voice_.set_builtin_rom();
    reset();
}

void Gorf::place_texts(int8_t lang) {
    const auto socket = rom_.begin() + GorfTexts::kRom;
    const std::vector<uint8_t> rom =
        lang >= 0 ? GorfTexts::rom(rom_, lang, GorfTexts::start_text(lang, start_key_)) : std::vector<uint8_t>{};
    foreign_ = !rom.empty();
    if (foreign_) std::copy(rom.begin(), rom.end(), socket);
    else std::fill(socket, rom_.end(), uint8_t(0));
    texts_ = lang;
    start_in_place_ = start_key_;
}

void Gorf::change_texts() {
    const int8_t lang = translated_ ? int8_t(text_language_) : int8_t(-1);
    if (texts_ == lang && (lang < 0 || start_in_place_ == start_key_)) return;
    const auto end = video_.begin() + kBitmapRows * (kBitmapPixels / 4);
    if (std::all_of(video_.begin(), end, [](uint8_t v) { return v == 0; })) place_texts(lang);
}

void Gorf::set_translated(bool on) {
    translated_ = on;
    change_texts();
}

void Gorf::set_text_language(int lang) {
    Board::set_text_language(lang);
    change_texts();
}

void Gorf::set_start_key(const std::string& name) {
    if (name.empty() || name == start_key_) return;
    start_key_ = name;
    change_texts();
}

void Gorf::reset() {
    cpu_.reset();
    video_.fill(0);
    ram_.fill(0);
    ram_unlocked_ = false;
    irq_ = irq_once_ = false;
    irq_vector_now_ = 0;
    irq_off_line_ = -1;
    irq_vector_ = irq_enable_ = 0;
    irq_line_ = 0xFF;
    feedback_v_ = feedback_h_ = 0;
    fg_control_ = fg_expand_ = fg_half_ = fg_count_ = fg_last_ = fg_hits_ = 0;
    fg_turn_.fill(0);
    pm_source_ = pm_dest_ = 0;
    pm_mode_ = pm_skip_ = pm_width_ = 0;
    regs_ = {};
    line_regs_.fill({});
    latch_.fill(0);
    lamps_.fill(0);
    std::fill(picture_.begin(), picture_.end(), uint16_t(0));
    t_ = 0;
    frames_ = 0;
    next_pass_ = 0;
    last_pass_ = 0;
    owed_ = 0.0;
    job_ = -1;
    beam_job_ = 0;
    booted_ = false;
    events_ = {};
    seen_ = {};
    upper_.state() = {};
    lower_.state() = {};
    voice_.reset();
    speech_.reset();
    blits_.clear();
    blit_bytes_.clear();
    rays_.clear();
    dots_.clear();
    slots_ = {};
    ship_ = shot_ = blast_ = enemy_ = {};
    blasts_.clear();
    place_ = heard_ = {};
    sound_t_ = 0;
    part_ = upper_sum_ = lower_sum_ = 0;
    samples_.clear();
    place_texts(translated_ ? int8_t(text_language_) : int8_t(-1));
}

// ---------------------------------------------------------------- memory

uint8_t Gorf::peek(uint16_t addr) const {
    if (addr >= 0x4000 && addr < 0x8000) return video_[addr - 0x4000];
    if (addr < kProgramSize) return rom_[addr];
    if (addr < 0xE000) return ram_[addr - 0xD000];
    return 0;
}

void Gorf::poke(uint16_t addr, uint8_t v) {
    if (addr >= 0x4000 && addr < 0x8000) video_[addr - 0x4000] = v;
    else if (addr >= 0xD000 && addr < 0xE000) ram_[addr - 0xD000] = v;
}

uint8_t Gorf::read(uint16_t addr) {
    if (addr >= 0xD000 && addr < 0xD040) ram_unlocked_ = false;
    return peek(addr);
}

void Gorf::write(uint16_t addr, uint8_t v) {
    if (addr < 0x4000) {
        generate(addr, v);
    } else if (addr >= 0xD000 && addr < 0xD040) {
        if (ram_unlocked_) poke(addr, v);
        ram_unlocked_ = false;
    } else {
        poke(addr, v);
        if (addr >= kRays && addr < kRays + kRayCount * kRayBytes) note_ray(addr);
    }
}

// The ROM's routine at 2BF8 begins a ray from a random quarter and angle, by
// its table of cosines, between two distances from the middle; it then cuts it
// at the limits given and writes its record, whose twelfth byte comes last
// (2D87). The records are also played a second time, which rubs the rays out
// (2B91). Elsewhere the same bytes serve other ends.
void Gorf::note_ray(uint16_t addr) {
    const int at = (addr - kRays) % kRayBytes;
    const uint16_t record = uint16_t(addr - at);
    Ray& r = slots_[size_t(addr - kRays) / kRayBytes];
    if (at == 8 && cpu_.pc == 0x2BB0) {
        if (r.steps) rays_.push_back(r);
        return;
    }
    if (at != 11 || cpu_.pc != 0x2D8A) return;
    const int quarter = peek(0xDCA9) & 3, angle = peek(0xDCAB) & 63;
    auto far = [&](uint16_t distance, int a) { return ((peek(distance) | peek(uint16_t(distance + 1)) << 8) * rom_[size_t(0x0AE8 + a)] >> 8) & 0xFF; };
    const int along = far(0xDCB9, angle), across = far(0xDCBD, 63 - angle);
    const int dx = far(0xDCBF, 63 - angle) - across, dy = far(0xDCBB, angle) - along;
    const float right = quarter == 0 || quarter == 3 ? 1.0f : -1.0f, down = quarter & 2 ? 1.0f : -1.0f;
    r = {};
    r.steps = std::max(dx, dy);
    if (r.steps <= 0) return;
    r.vx = right * float(dx) / float(r.steps);
    r.vy = down * float(dy) / float(r.steps);
    // In the bitmap: 64ths of a pixel along the line, 256ths of a row.
    const int bx = (peek(0xDCAD) | peek(0xDCAE) << 8) >> 6;
    r.x = float(peek(0xDCB0) + kUprightX) + right * float(across) + 0.5f;
    r.y = float(kUprightY - bx) + down * float(along) + 0.5f;
    r.shown = peek(record);
    rays_.push_back(r);
}

// A byte written over the ROM goes to the bitmap, worked on along the way:
// four pixels of two bits.
void Gorf::generate(uint16_t offset, uint8_t v) {
    const uint8_t control = fg_control_;
    if (control & 0x08) { // expand: four bits to four pixels, the high half first
        fg_half_ ^= 1;
        const int bits = v >> (4 * fg_half_);
        v = 0;
        for (int k = 3; k >= 0; --k) v = uint8_t(v << 2 | ((fg_expand_ >> ((bits >> k & 1) * 2)) & 3));
    }
    const uint8_t last = fg_last_;
    fg_last_ = v;
    if (control & 0x04) { // a quarter turn: four bytes in, then four out
        const int n = fg_count_++;
        if (!(n & 4)) {
            fg_turn_[size_t(n & 3)] = v;
            return;
        }
        const int shift = 2 * (~n & 3);
        v = 0;
        for (int k = 3; k >= 0; --k) v = uint8_t(v << 2 | (fg_turn_[size_t(k)] >> shift & 3));
    } else {
        const int shift = 2 * (control & 3);
        v = uint8_t(v >> shift | last << (8 - shift));
    }
    if (control & 0x40) v = uint8_t(v >> 6 | (v >> 2 & 0x0C) | (v << 2 & 0x30) | v << 6); // mirrored
    if (copying_ && (control & 0x30) == 0x20) blit_bytes_.push_back({offset, v, video_[offset]});
    const uint8_t old = video_[offset];
    if (control & 0x30) {
        // Pixels lit on lit ones: now, and since the last read.
        fg_hits_ &= 0x0F;
        for (int k = 0; k < 4; ++k)
            if ((old >> (6 - 2 * k) & 3) && (v >> (6 - 2 * k) & 3)) fg_hits_ = uint8_t(fg_hits_ | 0x11 << k);
        v = (control & 0x10) ? v | old : v ^ old;
    }
    video_[offset] = v;
    if (!copying_ && v != old) note_dots(offset, old, v);
}

// What draws, by the address after its instruction.
void Gorf::note_dots(uint16_t offset, uint8_t old, uint8_t now) {
    Dot d;
    switch (cpu_.pc) {
    case 0x8FF1: d.vy = 1.0f; break;
    case 0x8FF9: d.vy = -1.0f; break;
    case 0x2B8F: { // its record: steps of 64ths of a pixel along the line, 256ths of a row
        auto step = [&](int at) { return float(int16_t(peek(uint16_t(cpu_.ix + at)) | peek(uint16_t(cpu_.ix + at + 1)) << 8)); };
        d.kind = Dot::Ray;
        d.vx = step(5) / 256.0f;
        d.vy = -step(1) / 64.0f;
        break;
    }
    case 0x37A6:
    case 0x37A9: d.kind = Dot::Field; break;
    case 0x9689:
    case 0x9691:
    case 0x96BE:
    case 0x9758: {
        Blit b;
        b.source = kSparkPicture;
        b.first = uint32_t(blit_bytes_.size());
        blit_bytes_.push_back({offset, uint8_t(old ^ now), old});
        note_blit(b);
        return;
    }
    default: return;
    }
    for (int i = 0; i < 4; ++i) {
        const int k = d.vy > 0.0f ? 3 - i : i; // the first one on its way first
        d.delta = uint8_t((old ^ now) >> (6 - 2 * k) & 3);
        d.x = offset / 80 + kUprightX;
        d.y = kUprightY - (offset % 80 * 4 + k);
        if (d.delta && offset / 80 < kBitmapRows) dots_.push_back(d);
    }
}

bool Gorf::force_field(std::array<int, kFieldWidth>& tops, int& left) const {
    tops.fill(-1);
    if (!peek(kFieldOn) || peek(kFlipped)) return false;
    const int place = peek(kFieldPlace) | peek(kFieldPlace + 1) << 8;
    left = place / 80 + kUprightX;
    if (left < 0 || left + kFieldWidth > kScreenWidth || place / 80 + kFieldWidth > kBitmapRows) return false;
    int whole = 0, lit = 0;
    for (int i = 0; i < kFieldWidth; ++i) {
        const int up = peek(uint16_t(kFieldColumns + i));
        if (!up) continue;
        const int bx = place % 80 * 4 + up, top = kUprightY - bx - (kFieldHeight - 1);
        if (bx + kFieldHeight > kBitmapPixels || top < 0) return false;
        ++whole;
        int on = 0; // what passes through turns some of its pixels off
        for (int k = bx; k < bx + kFieldHeight; ++k) on += (video_[size_t((place / 80 + i) * 80 + k / 4)] >> (6 - 2 * (k % 4)) & 3) != 0;
        if (on * 2 < kFieldHeight) continue;
        ++lit;
        tops[size_t(i)] = top;
    }
    // The records outlive the mission: they must be what the bitmap shows.
    if (lit * 2 > whole) return true;
    tops.fill(-1);
    return false;
}

// The pattern mover copies a rectangle, holding the CPU.
void Gorf::move_pattern() {
    const bool back = pm_mode_ & 0x01; // from the bitmap to the memory
    bool step = !(pm_mode_ & 0x02);    // the source moves on (every other time to expand)
    do {
        int width = pm_width_;
        do {
            uint8_t v = read(back ? pm_dest_ : pm_source_);
            if (foreign_ && !back)
                if (const int letter = GorfTexts::letter_byte(pm_source_); letter >= 0) v = uint8_t(letter);
            if (width == 0 && (pm_mode_ & 0x08)) v = 0; // a row's last byte flushes the shifter
            auto source_on = [&] {
                if (step && (pm_mode_ & 0x04) && (width != 0 || !(pm_mode_ & 0x08))) ++pm_source_;
                if (pm_mode_ & 0x02) step = !step;
            };
            auto dest_on = [&] {
                if (width != 0) pm_dest_ = uint16_t(pm_dest_ + ((pm_mode_ & 0x20) ? 1 : -1));
            };
            if (back) {
                dest_on();
                write(pm_source_, v);
                source_on();
            } else {
                source_on();
                write(pm_dest_, v);
                dest_on();
            }
            t_ += 4 * 4 / hurry_;
        } while (width-- != 0);
        // To the next row: the low byte, and the high one by its carry.
        const int low = (pm_dest_ & 0xFF) + pm_skip_;
        const bool carry = low & 0x100;
        pm_dest_ = uint16_t((pm_dest_ & 0xFF00) | (low & 0xFF));
        if (!(pm_mode_ & 0x10)) pm_dest_ = uint16_t(pm_dest_ + (carry ? 0x100 : 0));
        else pm_dest_ = uint16_t(pm_dest_ - (carry ? 0 : 0x100));
    } while (pm_height_-- != 0);
}

void Gorf::copy_picture() {
    Blit b;
    b.source = pm_source_;
    b.first = uint32_t(blit_bytes_.size());
    copying_ = true;
    move_pattern();
    copying_ = false;
    note_blit(b);
}

// What a copy lit, from its first byte to the last one noted.
void Gorf::note_blit(Blit& b) {
    b.count = uint32_t(blit_bytes_.size()) - b.first;
    int bx0 = kBitmapPixels, bx1 = -1, by0 = kBitmapRows, by1 = -1;
    for (uint32_t k = 0; k < b.count; ++k) {
        const BlitByte& byte = blit_bytes_[b.first + k];
        const int by = byte.offset / 80;
        for (int i = 0; i < 4; ++i) {
            if (!(byte.value >> (6 - 2 * i) & 3)) continue;
            const int bx = byte.offset % 80 * 4 + i;
            bx0 = std::min(bx0, bx);
            bx1 = std::max(bx1, bx);
            by0 = std::min(by0, by);
            by1 = std::max(by1, by);
            ++b.pixels;
        }
    }
    if (!b.pixels) { // nothing seen
        blit_bytes_.resize(b.first);
        return;
    }
    b.left = by0 + kUprightX;
    b.right = by1 + kUprightX;
    b.top = kUprightY - bx1;
    b.bottom = kUprightY - bx0;
    blits_.push_back(b);
}

Gorf::Picture Gorf::picture_of(uint16_t source) {
    struct Range {
        uint16_t from, to; // the first address, the last one's
        Picture what;
    };
    static constexpr Range ranges[] = {
        {0x222A, 0x222A, Picture::Ship},       {0x2283, 0x2365, Picture::Robot},      {0x2397, 0x2397, Picture::ShipBlast},
        {0x23BD, 0x23BD, Picture::ShipBlast},  {0x2403, 0x2403, Picture::Shot},       {0x240B, 0x257C, Picture::ShipBlast},
        {0x25F1, 0x2653, Picture::EnemyBlast}, {0x808F, 0x80B5, Picture::Saucer},     {0x80D7, 0x810F, Picture::Bomb},
        {0x8431, 0x8431, Picture::Splash},     {0x8AD9, 0x8B74, Picture::Laser},      {0x9201, 0x94B8, Picture::Diver},
        {0x9E3A, 0x9EDC, Picture::Warp},       {0x9EE8, 0x9F0D, Picture::WarpShot},   {0xA843, 0xA843, Picture::Splash},
        {kSparkPicture, kSparkPicture, Picture::Spark},
        {0xA84F, 0xA89F, Picture::FlagshipShot}, {0xD040, 0xDFFF, Picture::Built},
    };
    for (const Range& r : ranges)
        if (source >= r.from && source <= r.to) return r.what;
    return Picture::Other;
}

// ---------------------------------------------------------------- ports

uint8_t Gorf::in(uint16_t port) {
    const int low = port & 0xFF, high = port >> 8;
    switch (low) {
    case 0x08: {
        const uint8_t v = fg_hits_;
        fg_hits_ = 0;
        return v;
    }
    case 0x0E: return feedback_v_;
    case 0x0F: return feedback_h_;
    default: break;
    }
    if (low < 0x10) return 0xFF;
    if (low >= 0x20) return 0;
    if (low >= 0x1C) return 0;    // no analog controls
    if (low >= 0x18) return 0xFF;
    // Reading an input also puts the port's high half on the outputs.
    switch (low & 7) {
    case 5: latch_[size_t(high >> 1 & 7)] = high & 1; break;
    case 6: lamps_[size_t(high >> 1 & 7)] = high & 1; break;
    case 7:
        sound_to(t_);
        voice_.set_clock(high & 0x40 ? 782000.0 : 756000.0);
        voice_.set_inflection(high & 0x80 ? 0 : 2);
        voice_.write(uint8_t(high & 0x3F));
        break;
    default: break; // 0: the watchdog
    }
    const Inputs& i = inputs;
    auto stick = [](bool up, bool down, bool left, bool right, bool fire) {
        return (up ? 0x01 : 0) | (down ? 0x02 : 0) | (left ? 0x04 : 0) | (right ? 0x08 : 0) | (fire ? 0x10 : 0);
    };
    switch (low & 3) {
    // Bit 3, the slam switch, ends the game at once: left open.
    case 0: return uint8_t(~((i.coin ? 0x01 : 0) | (i.start1 ? 0x10 : 0) | (i.start2 ? 0x20 : 0)));
    case 1: return 0xFF; // the second player's, on a table cabinet
    case 2: {
        sound_to(t_);
        const int held = stick(i.p1_up || i.p2_up, i.p1_down || i.p2_down, i.p1_left || i.p2_left,
                               i.p1_right || i.p2_right, i.p1_fire || i.p2_fire);
        return uint8_t((~held & 0x7F) | (voice_.request() ? 0x80 : 0));
    }
    default: return foreign_ ? uint8_t(dips & ~0x08) : dips; // "Language" on "Foreign"
    }
}

void Gorf::out(uint16_t port, uint8_t v) {
    const int low = port & 0xFF, high = port >> 8;
    if (port == 0xA55B) {
        ram_unlocked_ = true;
        return;
    }
    if (low < 0x08) {
        regs_.colours[size_t(low)] = v;
        return;
    }
    if ((low >= 0x10 && low <= 0x18) || (low >= 0x50 && low <= 0x58)) {
        sound_to(t_);
        (low < 0x20 ? upper_ : lower_).write(low & 8 ? high & 7 : low & 7, v);
        return;
    }
    switch (low) {
    case 0x08: regs_.mode = v & 1; break;
    case 0x09: regs_.split = v; break;
    case 0x0A: regs_.blank = v; break;
    case 0x0B: regs_.colours[size_t(high & 7)] = v; break;
    case 0x0C:
        fg_control_ = v;
        fg_half_ = fg_count_ = fg_last_ = 0;
        break;
    case 0x0D:
        irq_vector_ = v;
        irq_ = false;
        break;
    case 0x0E:
        irq_enable_ = v;
        irq_ = false;
        break;
    case 0x0F:
        irq_line_ = v;
        irq_ = false;
        break;
    case 0x19: fg_expand_ = v & 0x0F; break;
    case 0x78: pm_source_ = uint16_t((pm_source_ & 0xFF00) | v); break;
    case 0x79: pm_source_ = uint16_t((pm_source_ & 0x00FF) | v << 8); break;
    case 0x7A:
        pm_mode_ = v & 0x3F;
        pm_dest_ &= 0xFF00;
        break;
    case 0x7B: pm_skip_ = v; break;
    case 0x7C: pm_dest_ = uint16_t(((pm_dest_ + pm_skip_) & 0xFF) | v << 8); break;
    case 0x7D: pm_width_ = v; break;
    case 0x7E:
        pm_height_ = v;
        copy_picture();
        break;
    default: break;
    }
}

int Gorf::output(const std::string& name) const {
    if (name.size() != 5 || name.compare(0, 4, "lamp") != 0) return -1;
    const int n = name[4] - '0';
    if (n == 6) return latch_[7]; // the space base's light
    return n >= 0 && n <= 7 ? lamps_[size_t(n)] : -1;
}

// ---------------------------------------------------------------- frame

// The beam starts line v: the line before is drawn, the interrupts come.
void Gorf::start_line(int v) {
    if (v == irq_off_line_) {
        irq_ = false;
        irq_off_line_ = -1;
    }
    if (v > 0 && v <= kBeamHeight) latch_line(v - 1);
    const int line = bitmap_line(v);
    auto raise = [&](uint8_t vector, bool once, int off) {
        irq_ = true;
        irq_once_ = once;
        irq_vector_now_ = vector;
        irq_off_line_ = once ? -1 : off;
    };
    if (line == irq_line_ && (irq_enable_ & 0x08)) {
        if (skip_ticks_ && irq_vector_ == kClockVector && owed_ >= 1.0) { // the cabinet would have missed it
            owed_ -= 1.0;
            ticked_ = true; // not missed once more
            return;
        }
        raise(irq_vector_, irq_enable_ & 0x04, 0);
    } else if (irq_enable_ & 0x12) { // the light pen's input is wired to the line's start
        raise(irq_vector_ & 0xF0, irq_enable_ & 0x01, line);
        feedback_v_ = uint8_t(line);
        feedback_h_ = 8;
    }
}

// The game's main loop, one word after another: may it go on? A pass that
// comes before its time waits, the interrupts go on moving things.
bool Gorf::pass_due(int kind) {
    if (cpu_.pc != kNextWord || (cpu_.b << 8 | cpu_.c) != kPassWord) return true;
    const int64_t period = kPassFrames[size_t(kind)] * kPixelsPerFrame / 20;
    const int64_t now = int64_t(frames_) * kPixelsPerFrame + t_;
    last_pass_ = now;
    if (next_pass_ > now && next_pass_ <= now + period) return false;
    // Late, the next one comes sooner, but never within a frame.
    next_pass_ = std::clamp(next_pass_, now - period + kPixelsPerFrame, now) + period;
    return true;
}

// The game lets the interrupts in again: what the job cost the cabinet.
void Gorf::job_done() {
    const double length = double(job_) / kPixelsPerFrame;
    if (beam_job_) owed_ += kBeamJobCost;
    else if (length > kShortJob) owed_ += length + kJobExtra;
    owed_ = std::min(owed_, kMostOwed);
    job_ = -1;
}

void Gorf::run_frame() {
    const int kind = peek(kMissionKind);
    const bool paced = quick && game_running() && kind >= 1 && kind <= 5;
    const bool scene = cabinet_clock && int64_t(frames_) * kPixelsPerFrame - last_pass_ > kLoopGone * kPixelsPerFrame;
    hurry_ = paced && !scene ? kHurry : 1;
    skip_ticks_ = hurry_ > 1 && cabinet_clock;
    ticked_ = false;
    clock_moved_ = !skip_ticks_;
    if (!skip_ticks_) {
        owed_ = 0.0;
        job_ = -1;
    }
    samples_.clear();
    blits_.clear();
    blit_bytes_.clear();
    rays_.clear();
    dots_.clear();
    for (int i = 0; i < kLines; ++i) {
        const int64_t end = int64_t(i + 1) * kPixelsPerLine;
        start_line((kBeamHeight + i) % kLines);
        while (t_ < end) {
            int used = 0;
            if (irq_) {
                used = cpu_.interrupt(irq_vector_now_);
                if (used && irq_vector_now_ == kClockVector) ticked_ = clock_moved_ = true;
                if (used || irq_once_) irq_ = irq_once_ = false;
            }
            if (!used && paced && !pass_due(kind)) {
                t_ += 4;
                continue;
            }
            const bool open = cpu_.iff1;
            const uint16_t at = cpu_.pc;
            const int64_t before = t_;
            if (!used) used = cpu_.step();
            t_ += used * 4 / hurry_;
            if (!skip_ticks_) continue;
            if (open && !cpu_.iff1) {
                job_ = 0;
                beam_job_ = at == kBeamJob;
            }
            if (job_ < 0) continue;
            job_ += (t_ - before) * hurry_;
            if (cpu_.iff1) job_done();
        }
    }
    if (skip_ticks_ && !ticked_) owed_ = std::max(0.0, owed_ - 1.0); // missed here as well
    latch_line(kBeamHeight - 1);
    sound_to(kPixelsPerFrame);
    t_ -= kPixelsPerFrame;
    sound_t_ -= kPixelsPerFrame;
    voice_.rebase(int64_t(kPixelsPerFrame) << Sc01::kTimeShift);
    ++frames_;
    change_texts();
    watch();
    place_sounds();
}

void Gorf::latch_line(int y) {
    regs_.sparkle = 0;
    for (int k = 0; k < 4; ++k)
        if (!latch_[size_t(2 + k)]) regs_.sparkle = uint8_t(regs_.sparkle | 1 << k);
    line_regs_[size_t(y)] = regs_;
    draw_line(y, frames_);
}

void Gorf::draw_line(int y, uint64_t frame) {
    const LineRegs& r = line_regs_[size_t(y)];
    uint16_t* dst = &picture_[size_t(y) * kBeamWidth];
    const int line = bitmap_line(y), wide = r.mode ? 1 : 2; // the home console's pixels are twice as big
    const int split = 2 * (r.split & 0x3F);
    const uint8_t background = uint8_t((r.split >> 6) * 0x55);
    size_t offset = size_t(line / wide * (80 / wide)) & 0x3FFF;
    // The stars start again with each picture, the sparkle never does.
    size_t star = size_t(line) * kPixelsPerLine;
    size_t sparkle = size_t((frame * kPixelsPerFrame + uint64_t(y) * kPixelsPerLine) % kStarPeriod);
    int x = 0;
    for (int col = 0; x < kBeamWidth; col += wide) {
        const int c = col - kBitmapX / 4;
        const uint8_t* colours = &r.colours[c < split ? 4 : 0];
        uint8_t data = background;
        if (c >= 0 && c < 80 && line < r.blank) data = video_[offset++ & 0x3FFF];
        for (int k = 0; k < 4; ++k, data = uint8_t(data << 2)) {
            const int p = data >> 6;
            int colour = colours[p] << 1, light = colour & 0x0F;
            if (r.sparkle >> p & 1) {
                if (p || (stars_[star] & 0x10)) light = stars_[sparkle] & 0x0F;
                else colour = light = 0;
            }
            ++star;
            if (++sparkle == size_t(kStarPeriod)) sparkle = 0;
            for (int w = 0; w < wide && x < kBeamWidth; ++w) dst[x++] = uint16_t((colour & 0x1F0) | light);
        }
    }
}

void Gorf::set_matte_sky(bool on) {
    if (on == matte_sky_) return;
    matte_sky_ = on;
    build_palette();
}

std::optional<int> Gorf::falling_sky() const {
    const LineRegs& r = line_regs_[size_t(kBeamHeight / 2)];
    if (r.colours[0] != 0 || r.colours[4] != kSkyByte) return std::nullopt;
    return kBeamWidth - kBitmapX - 8 * (r.split & 0x3F);
}

uint32_t Gorf::sky_colour() const { return palette_[size_t(kSkyByte << 1)]; }

uint32_t Gorf::shade(int x, int y, int value) const {
    const int px = kBeamWidth - 1 - y; // along the beam's line x
    const LineRegs& r = line_regs_[size_t(std::clamp(x, 0, kBeamHeight - 1))];
    int colour = r.colours[size_t((px / 4 - kBitmapX / 4 < 2 * (r.split & 0x3F) ? 4 : 0) + value)] << 1, light = colour & 0x0F;
    if (r.sparkle >> value & 1) {
        const uint64_t frame = frames_ ? frames_ - 1 : 0;
        const int64_t sparkle = int64_t(frame * kPixelsPerFrame % kStarPeriod) + int64_t(x) * kPixelsPerLine + px + kStarPeriod;
        if (value || (stars_[size_t(bitmap_line(x)) * kPixelsPerLine + size_t(px)] & 0x10)) light = stars_[size_t(sparkle % kStarPeriod)] & 0x0F;
        else colour = light = 0;
    }
    return palette_[size_t((colour & 0x1F0) | light)];
}

void Gorf::render_rgb(uint32_t* out) const {
    for (int y = 0; y < kScreenHeight; ++y)
        for (int x = 0; x < kScreenWidth; ++x)
            *out++ = palette_[picture_[size_t(x) * kBeamWidth + size_t(kBeamWidth - 1 - y)]];
}

// ---------------------------------------------------------------- sound

void Gorf::sound_to(int64_t t) {
    // Samples of 64 pixels: 16 clocks of the sound chips.
    t = std::min<int64_t>(t, kPixelsPerFrame);
    while (sound_t_ + 4 <= t) {
        const int clocks = int(std::min<int64_t>((t - sound_t_) / 4, 16 - part_));
        upper_sum_ += upper_.run(clocks);
        lower_sum_ += lower_.run(clocks);
        sound_t_ += clocks * 4;
        part_ += clocks;
        if (part_ < 16) break;
        voice_.run(sound_t_ << Sc01::kTimeShift);
        // One switch sends either the voice or the first chip to the upper
        // speaker.
        Sample s;
        if (latch_[6]) s.voice = voice_.output();
        else s.upper = float(upper_sum_) / (16.0f * 60.0f);
        s.lower = float(lower_sum_) / (16.0f * 60.0f);
        samples_.push_back(s);
        part_ = upper_sum_ = lower_sum_ = 0;
    }
    if (t > 0) voice_.run(t << Sc01::kTimeShift);
    for (const Sc01::Said& said : voice_.take_said())
        if (clear_voice && latch_[6]) speech_.say(said.phoneme, said.ms);
}

// Where each chip's sound comes from. The upper one plays the effects, the
// lower one the enemies and the background; which one is told by the three
// notes of the script being played (its registers 1 to 3).
void Gorf::place_sounds() {
    for (const Blit& b : blits_) {
        const Last here{frames_, b.x(), b.y(), true};
        switch (picture_of(b.source)) {
        case Picture::Ship: ship_ = here; break;
        case Picture::ShipBlast: ship_ = here; break;
        case Picture::Shot:
            // Up the screen each time, then back at the ship: a new one.
            if (game_running() && (!shot_.seen || frames_ > shot_.frame + 4 || b.y() > shot_.y + 12.0f)) events_.shot = true;
            shot_ = here;
            break;
        case Picture::EnemyBlast: {
            if (b.source != kFirstBlast) break;
            // Rubbed out and drawn again at the same place for a few frames: one explosion.
            std::erase_if(blasts_, [&](const Last& l) { return frames_ > l.frame + 12; });
            const auto same = std::find_if(blasts_.begin(), blasts_.end(), [&](const Last& l) { return l.x == here.x && l.y == here.y; });
            if (same != blasts_.end()) {
                same->frame = frames_;
                break;
            }
            blasts_.push_back(here);
            if (game_running()) events_.hit = true;
            blast_ = here;
            break;
        }
        case Picture::Laser:
        case Picture::Diver:
        case Picture::Warp:
        case Picture::WarpShot: enemy_ = here; break;
        default: break;
        }
    }
    auto across = [](const Last& l) {
        return std::clamp((l.x - kScreenWidth / 2.0f) / (kBitmapRows / 2.0f), -1.0f, 1.0f);
    };
    auto notes = [](const AstrocadeSound& s) {
        const auto& r = s.state().reg;
        return r[1] << 16 | r[2] << 8 | r[3];
    };
    constexpr int kShotNotes = 0xA08715, kHitNotes = 0x1F222C, kDeathNotes = 0x536675;
    constexpr int kDiveNotes = 0x20253E, kLaserNotes = 0x3E290D, kWarpNotes = 0x96463E, kNearNotes = 0x2E2520;
    place_ = {};
    if (!game_running()) return; // the attract mode's tunes
    const int up = notes(upper_), low = notes(lower_);
    if (up == kShotNotes || up == kDeathNotes) place_[0] = across(ship_);
    else if (up == kHitNotes) place_[0] = across(blast_);
    if (low == kDeathNotes) place_[1] = across(ship_);
    else if (low == kDiveNotes || low == kLaserNotes || low == kWarpNotes || low == kNearNotes) place_[1] = across(enemy_);
}

void Gorf::mix_sound(float* out, int frames, int rate) {
    const size_t n = samples_.size();
    if (!n || frames <= 0) return;
    const double step = double(n) / frames;
    const bool stereo = stereo_ > 0.0f;
    // The clear voice: its level followed fast up and slowly down, the other
    // sounds lowered in 30 ms and back in 250.
    const bool clear = clear_voice && rate > 0;
    auto pace = [&](float ms) { return 1.0f - std::exp(-1000.0f / (ms * float(std::max(rate, 1)))); };
    const float rise = pace(0.7f), fall = pace(120.0f), lower = pace(30.0f), back = pace(250.0f);
    if (!clear) {
        under_ = 1.0f;
        speech_.reset();
    }
    const int slide = std::max(1, frames / 4); // the places move without a click
    for (int j = 0; j < frames; ++j) {
        const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
        std::array<float, 2> chip{};
        float voice = 0.0f;
        for (size_t k = a; k < b && k < n; ++k) {
            chip[0] += samples_[k].upper;
            chip[1] += samples_[k].lower;
            voice += samples_[k].voice;
        }
        const float part = 1.0f / float(b - a);
        float middle = voice * part * kVoiceGain, tone = kToneGain;
        if (clear) {
            middle = speech_.sample(rate) * kClearGain;
            const float size = std::abs(middle);
            voice_level_ += (size - voice_level_) * (size > voice_level_ ? rise : fall);
            if (voice_level_ > kClearKnee) middle *= std::sqrt(kClearKnee / voice_level_);
            const float to = voice_level_ > 0.01f ? kUnderVoice : 1.0f;
            under_ += (to - under_) * (to < under_ ? lower : back);
            tone *= under_;
        }
        if (!stereo) {
            const float v = (chip[0] + chip[1]) * part * tone + middle;
            out[2 * j] += v;
            out[2 * j + 1] += v;
            continue;
        }
        const float way = std::min(1.0f, float(j + 1) / float(slide));
        out[2 * j] += middle;
        out[2 * j + 1] += middle;
        for (size_t c = 0; c < 2; ++c) {
            float g[2];
            pan_gains((heard_[c] + (place_[c] - heard_[c]) * way) * stereo_, g);
            out[2 * j] += chip[c] * part * tone * g[0];
            out[2 * j + 1] += chip[c] * part * tone * g[1];
        }
    }
    heard_ = place_;
}

// ---------------------------------------------------------------- the game's memory

namespace {
int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
uint8_t to_bcd(int v) { return uint8_t((v / 10 % 10) << 4 | (v % 10)); }
} // namespace

bool Gorf::game_running() const { return booted_ && peek(kAttract) == 0; }
int Gorf::credits() const { return booted_ ? peek(kCredits) : 0; }
int Gorf::players() const { return game_running() && peek(kTwoPlayers) ? 2 : 1; }
int Gorf::current_player() const { return players() == 2 && peek(kPlayerUp) ? 1 : 0; }
int Gorf::lives() const { return game_running() ? peek(uint16_t(kLives + current_player())) : 0; }
int Gorf::mission_number() const { return game_running() ? bcd(peek(kMission)) : 0; }

int Gorf::score_at(uint16_t addr) const {
    return bcd(peek(addr)) + bcd(peek(uint16_t(addr + 1))) * 100 + bcd(peek(uint16_t(addr + 2))) * 10000;
}
void Gorf::put_score(uint16_t addr, int score) {
    score = std::clamp(score, 0, 999990);
    poke(addr, to_bcd(score % 100));
    poke(uint16_t(addr + 1), to_bcd(score / 100 % 100));
    poke(uint16_t(addr + 2), to_bcd(score / 10000));
}

int Gorf::score(int player) const { return booted_ ? score_at(player ? kScore2 : kScore1) : 0; }
int Gorf::high_score() const { return booted_ ? score_at(kTable) : 0; }

void Gorf::set_high_score(int score) {
    if (booted_ && score > high_score()) put_score(kTable, score);
}

void Gorf::set_score_list(const std::vector<ScoreEntry>& list) {
    // Shown in the attract mode; a game under way keeps the table it began with.
    if (!booted_ || game_running()) return;
    for (int k = 0; k < kTableEntries; ++k) {
        const int v = size_t(k) < list.size() ? std::clamp(list[size_t(k)].score, 0, 999990) : 0;
        const uint16_t at = uint16_t(kTable + 3 * k);
        if (score_at(at) != v) put_score(at, v);
    }
}

void Gorf::watch() {
    if (!booted_ && peek(kAttract) == 1) booted_ = true;
    events_ = {};
    if (!game_running()) {
        seen_ = {};
        return;
    }
    const Seen now{true, current_player(), lives(), mission_number(), peek(kRank), score(current_player() == 2 ? 1 : 0)};
    if (seen_.valid && now.player == seen_.player) {
        events_.death = now.lives < seen_.lives;
        events_.last_life = events_.death && now.lives == 0 &&
                            (players() == 1 || peek(uint16_t(kLives + 1 - now.player)) == 0);
        events_.extra_life = now.lives > seen_.lives;
        events_.mission_won = now.mission > seen_.mission;
        events_.flagship = events_.mission_won && now.rank > seen_.rank;
        // The reactor is worth 1000 points, nothing else as much in that mission.
        events_.blown = peek(kMissionKind) == 5 && now.score >= seen_.score + 1000;
    }
    seen_ = now;
}

// ---------------------------------------------------------------- state

template <class Ar> void Gorf::visit(Ar& ar) {
    ar.cpu(cpu_);
    fields(ar, video_, ram_, ram_unlocked_, irq_, irq_once_, irq_vector_now_, irq_off_line_, irq_vector_, irq_enable_,
           irq_line_, feedback_v_, feedback_h_, fg_control_, fg_expand_, fg_half_, fg_count_, fg_last_, fg_hits_, fg_turn_,
           pm_source_, pm_dest_, pm_mode_, pm_skip_, pm_width_, pm_height_);
    auto line = [&](LineRegs& r) { fields(ar, r.colours, r.mode, r.split, r.blank, r.sparkle); };
    line(regs_);
    for (LineRegs& r : line_regs_) line(r);
    fields(ar, latch_, lamps_, t_, frames_, booted_, sound_t_, part_, upper_sum_, lower_sum_);
    chip(ar, upper_.state());
    chip(ar, lower_.state());
    Sc01::State& v = voice_.state();
    fields(ar, v.clock, v.next_sample, v.timer, v.timer_kind, v.request, v.phone, v.inflection, v.half, v.line, v.cur,
           v.filt, v.phone_tick, v.ticks, v.pitch, v.closure, v.update, v.cur_closure, v.cur_noise, v.noise, v.h, v.out);
}

std::vector<uint8_t> Gorf::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0x6000);
    Saver s{out};
    uint32_t magic = kStateMagic;
    s.number(magic);
    const_cast<Gorf*>(this)->visit(s); // reads only
    int64_t next_pass = next_pass_;
    s.number(next_pass);
    double owed = owed_;
    int64_t job = job_;
    uint8_t beam_job = beam_job_;
    int64_t last_pass = last_pass_;
    s.number(owed);
    s.number(job);
    s.number(beam_job);
    s.number(last_pass);
    int8_t texts = texts_;
    s.number(texts);
    return out;
}

bool Gorf::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Gorf*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Gorf::load_state(const std::vector<uint8_t>& data) {
    // A state holds every field: the board now is kept, and put back when the
    // one given turns out to be damaged.
    const std::vector<uint8_t> before = save_state();
    // The states made before the texts, the clock's ticks, and the pace, were there.
    const size_t untranslated_size = before.size() - sizeof texts_;
    const size_t old_size = untranslated_size - sizeof owed_ - sizeof job_ - sizeof beam_job_ - sizeof last_pass_;
    const size_t oldest_size = old_size - sizeof next_pass_;
    int8_t texts = -1;
    auto take = [&](const std::vector<uint8_t>& from) {
        Loader l{from.data(), from.data() + from.size()};
        uint32_t magic = 0;
        l.number(magic);
        if (!l.ok || magic != kStateMagic) return false;
        visit(l);
        next_pass_ = 0;
        owed_ = 0.0;
        job_ = -1;
        beam_job_ = 0;
        last_pass_ = int64_t(frames_) * kPixelsPerFrame;
        if (from.size() != oldest_size) l.number(next_pass_);
        if (from.size() >= untranslated_size) {
            l.number(owed_);
            l.number(job_);
            l.number(beam_job_);
            l.number(last_pass_);
        }
        texts = -1;
        if (from.size() == before.size()) l.number(texts);
        if (texts < -1 || texts >= kGameLanguageCount) return false;
        return l.ok && l.p == l.end && possible() && voice_.restored();
    };
    if (data.size() != before.size() && data.size() != untranslated_size && data.size() != old_size && data.size() != oldest_size) return false;
    if (!take(data)) {
        take(before);
        return false;
    }
    if (texts != texts_) place_texts(texts); // the program may be in the middle of one
    samples_.clear();
    blits_.clear();
    blit_bytes_.clear();
    rays_.clear();
    dots_.clear();
    slots_ = {};
    ship_ = shot_ = blast_ = enemy_ = {};
    blasts_.clear();
    place_ = {};
    events_ = {};
    seen_ = {};
    speech_.reset();
    // The picture again, from each line's registers and the bitmap now.
    for (int y = 0; y < kBeamHeight; ++y) draw_line(y, frames_ ? frames_ - 1 : 0);
    return true;
}

bool Gorf::possible() const {
    return t_ >= 0 && t_ <= kPixelsPerFrame * 4 && sound_t_ > -64 && sound_t_ <= 64 && part_ >= 0 && part_ < 16 &&
           upper_sum_ >= 0 && upper_sum_ <= 960 && lower_sum_ >= 0 && lower_sum_ <= 960 && irq_off_line_ >= -1 &&
           irq_off_line_ < kLines && owed_ >= 0.0 && owed_ <= kMostOwed && job_ >= -1 && upper_.state().noise_clock < 64 && lower_.state().noise_clock < 64;
}

} // namespace ae
