#include "core/berzerk.h"

#include "core/game_text.h"
#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using B = Berzerk;
    static const std::vector<RomSet> sets = {
        {"berzerkf",
         {
             {"berzerk_rc31f_1c.rom0.1c", B::kProgram + 0x0000, 0x800, "f2b02dcdc3fe1de28cace39055a88f6aa0798fd1"},
             {"berzerk_rc31f_1d.rom1.1d", B::kProgram + 0x1000, 0x800, "86ac3717ec26aeb2632583a65de6a0c2e7ea7419"},
             {"berzerk_rc31f_3d.rom2.3d", B::kProgram + 0x1800, 0x800, "906d0acdee208a0bf714bd06be99321722b531c6"},
             {"berzerk_rc31f_5d.rom3.5d", B::kProgram + 0x2000, 0x800, "50f4ba2b59423a48c1d51fc6e4d9ea098d6f3743"},
             {"berzerk_rc31f_6d.rom4.6d", B::kProgram + 0x2800, 0x800, "f0b65bdd1f225c151a93ea62812b4bb64969acac"},
             {"berzerk_rc31f_5c.rom5.5c", B::kProgram + 0x3000, 0x800, "f8d137cd26535efe92780560d2f69f12d3f0fa42"},
             {"berzerk_rvof_1c.1c", B::kSpeech + 0x000, 0x800, "b8c22db0f6e86d90f3c2ac9ff9e9d0ccff314919"},
             {"berzerk_rvof_2c.2c", B::kSpeech + 0x800, 0x800, "f346f0ac9813812f2e3fe68ebbf79151975babcb"},
         }},
        {"berzerk",
         {
             {"berzerk_rc31_1c.rom0.1c", B::kProgram + 0x0000, 0x800, "fae2647f12f1cd82826db61b53b116a5e0c9f995"},
             {"berzerk_rc31_1d.rom1.1d", B::kProgram + 0x1000, 0x800, "69af170c4a39a3494dcd180737e5c87b455f9203"},
             {"berzerk_rc31_3d.rom2.3d", B::kProgram + 0x1800, 0x800, "a0b7842f6a5f86c16d80d78e7012c78b3ea11d1d"},
             {"berzerk_rc31_5d.rom3.5d", B::kProgram + 0x2000, 0x800, "07f849aa39f1e3db938187ffde4a46a588156ddc"},
             {"berzerk_rc31_6d.rom4.6d", B::kProgram + 0x2800, 0x800, "5a5e549ec0e4803ab2d1eac6b3e7171aedf28244"},
             {"berzerk_rc31a_5c.rom5.5c", B::kProgram + 0x3000, 0x800, "31acef9583546671debe768e3d5c695ba1b9f7e0"},
             {"berzerk_r_vo_1c.1c", B::kSpeech + 0x000, 0x800, "f12fed8712f20fa8213f606c4049a8144bfea42e"},
             {"berzerk_r_vo_2c.2c", B::kSpeech + 0x800, 0x800, "20a6611ad6ec19409ac138bdae7bdfaeab6c47cf"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x315A4542; // "BEZ1"

// IRQs (held until taken) and NMIs (pulses), by the line they fall on.
constexpr int kIrqLines[] = {128, 256};
constexpr int kNmiLines[] = {16, 48, 80, 112, 144, 176, 208, 240};

// 74LS181 in logic mode, one bit: F for select s, inputs a and b.
constexpr int alu_bit(int s, int a, int b) {
    const int s0 = s & 1, s1 = s >> 1 & 1, s2 = s >> 2 & 1, s3 = s >> 3 & 1;
    const int nb = b ^ 1;
    const int ap = (a | (b & s0) | (s1 & nb)) ^ 1;
    const int bp = ((nb & s2 & a) | (a & b & s3)) ^ 1;
    return ((ap ^ 1) & bp) ^ 1;
}

uint8_t alu(int s, uint8_t a, uint8_t b) {
    uint8_t f = 0;
    for (int k = 0; k < 8; ++k) f = uint8_t(f | alu_bit(s, a >> k & 1, b >> k & 1) << k);
    return f;
}

uint8_t reverse8(uint8_t v) {
    uint8_t r = 0;
    for (int k = 0; k < 8; ++k) r = uint8_t(r | ((v >> k) & 1) << (7 - k));
    return r;
}

// The 16 colours: red, green, blue and intensity bits through 750 ohm
// resistors (Wells-Gardner monitor), as MAME weighs them: a colour bit alone
// gives 108, with intensity 255.
uint32_t pen(int c) {
    auto level = [&](int bit) -> uint32_t {
        if (!(c >> bit & 1)) return 0;
        return (c & 8) ? 255u : 108u;
    };
    return level(0) << 16 | level(1) << 8 | level(2);
}

constexpr int kBaseVolume = 32767 / 6;

// The sound board and the speech chip are saved field by field, little
// endian, in the order and size of their members: the same bytes as the
// structures in memory on the platforms supported (little endian, no
// padding), but without depending on the compiler's layout.
static_assert(std::has_unique_object_representations_v<Berzerk::Sfx>);
static_assert(sizeof(Berzerk::Sfx) == 72, "Sfx layout");
static_assert(sizeof(S14001A::State) == 42, "S14001A::State layout");

class Writer {
public:
    explicit Writer(std::vector<uint8_t>& out) : out_(out) {}
    void u8(uint8_t v) { out_.push_back(v); }
    void b(bool v) { u8(v ? 1 : 0); }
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
    void i32(int32_t v) { u32(uint32_t(v)); }
    void i64(int64_t v) { u64(uint64_t(v)); }
    void f32(float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, 4);
        u32(bits);
    }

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
    bool b(bool& v) {
        uint8_t x = 0;
        if (!u8(x)) return false;
        v = x != 0;
        return true;
    }
    bool u16(uint16_t& v) {
        uint8_t a = 0, c = 0;
        if (!u8(a) || !u8(c)) return false;
        v = uint16_t(a | c << 8);
        return true;
    }
    bool u32(uint32_t& v) {
        uint16_t a = 0, c = 0;
        if (!u16(a) || !u16(c)) return false;
        v = uint32_t(a) | uint32_t(c) << 16;
        return true;
    }
    bool u64(uint64_t& v) {
        uint32_t a = 0, c = 0;
        if (!u32(a) || !u32(c)) return false;
        v = uint64_t(a) | uint64_t(c) << 32;
        return true;
    }
    bool i32(int32_t& v) {
        uint32_t x = 0;
        if (!u32(x)) return false;
        v = int32_t(x);
        return true;
    }
    bool i64(int64_t& v) {
        uint64_t x = 0;
        if (!u64(x)) return false;
        v = int64_t(x);
        return true;
    }
    bool f32(float& v) {
        uint32_t bits = 0;
        if (!u32(bits)) return false;
        std::memcpy(&v, &bits, 4);
        return true;
    }
    bool bytes(uint8_t* dst, size_t n) {
        if (size_t(end_ - p_) < n) return false;
        std::memcpy(dst, p_, n);
        p_ += n;
        return true;
    }
    const uint8_t* pos() const { return p_; }
    bool at_end() const { return p_ == end_; }

private:
    const uint8_t* p_;
    const uint8_t* end_;
};

void put_sfx(Writer& w, const Berzerk::Sfx& s) {
    for (const Berzerk::Sfx::Timer& t : s.t) {
        w.u8(t.cr);
        w.u8(t.state);
        w.u8(t.leftovers);
        w.u8(t.pad);
        w.u16(t.timer);
        w.u16(t.counter);
        w.i32(t.clocks);
    }
    for (int32_t v : s.volume) w.i32(v);
    w.u8(s.msb_latch);
    w.u8(s.lsb_latch);
    w.u8(s.sfxctrl);
    w.u8(s.phase);
    w.u32(s.lfsr_oldxor);
    for (uint32_t v : s.lfsr) w.u32(v);
}

bool get_sfx(Reader& r, Berzerk::Sfx& s) {
    bool ok = true;
    for (Berzerk::Sfx::Timer& t : s.t)
        ok = ok && r.u8(t.cr) && r.u8(t.state) && r.u8(t.leftovers) && r.u8(t.pad) && r.u16(t.timer) &&
             r.u16(t.counter) && r.i32(t.clocks);
    for (int32_t& v : s.volume) ok = ok && r.i32(v);
    ok = ok && r.u8(s.msb_latch) && r.u8(s.lsb_latch) && r.u8(s.sfxctrl) && r.u8(s.phase) && r.u32(s.lfsr_oldxor);
    for (uint32_t& v : s.lfsr) ok = ok && r.u32(v);
    return ok;
}

void put_speech(Writer& w, const S14001A::State& s) {
    w.b(s.phase1);
    w.u8(s.state_p1);
    w.u8(s.state_p2);
    w.u8(s.pad0);
    w.u16(s.dar_hi_p1);
    w.u16(s.dar_hi_p2);
    w.u16(s.dar_lo_p1);
    w.u16(s.dar_lo_p2);
    w.u16(s.cwar_p1);
    w.u16(s.cwar_p2);
    w.b(s.stop_p1);
    w.b(s.stop_p2);
    w.b(s.voiced_p1);
    w.b(s.voiced_p2);
    w.b(s.silence_p1);
    w.b(s.silence_p2);
    w.u8(s.length_p1);
    w.u8(s.length_p2);
    w.u8(s.xrepeat_p1);
    w.u8(s.xrepeat_p2);
    w.u8(s.delta_old_p1);
    w.u8(s.delta_old_p2);
    w.u8(s.output_p1);
    w.u8(s.output_p2);
    w.b(s.dar_carry_p2);
    w.b(s.ppq_carry_p2);
    w.b(s.repeat_carry_p2);
    w.b(s.length_carry_p2);
    w.u16(s.rom_addr_p1);
    w.u16(s.rom_addr_p2);
    w.b(s.busy_p1);
    w.b(s.start);
    w.u8(s.word);
    w.u8(s.pad1);
}

bool get_speech(Reader& r, S14001A::State& s) {
    return r.b(s.phase1) && r.u8(s.state_p1) && r.u8(s.state_p2) && r.u8(s.pad0) && r.u16(s.dar_hi_p1) &&
           r.u16(s.dar_hi_p2) && r.u16(s.dar_lo_p1) && r.u16(s.dar_lo_p2) && r.u16(s.cwar_p1) && r.u16(s.cwar_p2) &&
           r.b(s.stop_p1) && r.b(s.stop_p2) && r.b(s.voiced_p1) && r.b(s.voiced_p2) && r.b(s.silence_p1) &&
           r.b(s.silence_p2) && r.u8(s.length_p1) && r.u8(s.length_p2) && r.u8(s.xrepeat_p1) && r.u8(s.xrepeat_p2) &&
           r.u8(s.delta_old_p1) && r.u8(s.delta_old_p2) && r.u8(s.output_p1) && r.u8(s.output_p2) &&
           r.b(s.dar_carry_p2) && r.b(s.ppq_carry_p2) && r.b(s.repeat_carry_p2) && r.b(s.length_carry_p2) &&
           r.u16(s.rom_addr_p1) && r.u16(s.rom_addr_p2) && r.b(s.busy_p1) && r.b(s.start) && r.u8(s.word) && r.u8(s.pad1);
}

} // namespace

const GameInfo Berzerk::kInfo = {
    "berzerkf", "Berzerk", "Stern", 1980, 11, kScreenWidth, kScreenHeight, kRefreshHz, true, 1, 999990,
};

Berzerk::Berzerk()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [this](uint16_t port) { return in(uint8_t(port)); },
          [this](uint16_t port, uint8_t v) { out(uint8_t(port), v); },
      }),
      rom_(kImageSize, 0xFF) {}

RomLoadResult Berzerk::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Berzerk::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    std::fill(rom_.begin() + 0x3800, rom_.begin() + kProgramSize, uint8_t(0xFF)); // socket ROM6 is empty
    std::fill(rom_.begin() + 0x0800, rom_.begin() + 0x1000, uint8_t(0xFF));       // RAM there
    speech_.set_rom(rom_.data() + kSpeech, kSpeechSize);
    // Find the ROM's 9-row ASCII font table from its lookup routine
    // (ADD HL,BC; ADD HL,HL x3; ADD HL,BC; LD BC,font_base).
    font_base_ = 0;
    static constexpr uint8_t kFontSig[] = {0x09, 0x29, 0x29, 0x29, 0x09, 0x01};
    for (size_t i = 0; i + sizeof(kFontSig) + 2 <= kProgramSize; ++i) {
        if (std::memcmp(rom_.data() + i, kFontSig, sizeof(kFontSig)) == 0) {
            font_base_ = uint16_t(rom_[i + 6] | (rom_[i + 7] << 8));
            break;
        }
    }
    reset();
}

void Berzerk::reset() {
    cpu_.reset();
    video_.fill(0);
    colour_.fill(0);
    magic_control_ = 0;
    last_shift_ = 0;
    intercept_ = false;
    irq_enabled_ = nmi_enabled_ = irq_line_ = false;
    led_ = false;
    booted_ = false;
    t_ = 0;
    cycle_debt_ = 0;
    frames_ = 0;
    sfx_ = Sfx{};
    speech_.reset();
    speech_gain_ = 0.0f;
    speech_divisor_ = 16;
    sfx_next_ = speech_next_ = 0;
    speech_out_ = 0;
    sound_.clear();
    sfx_out_.clear();
    speech_buf_.clear();
    events_ = {};
    watch_valid_ = false;
    effect_place_ = effect_pan_ = 0.0f;
    // The battery backed RAM (credits, bookkeeping) keeps its contents.
}

// ---------------------------------------------------------------- memory

uint8_t Berzerk::peek(uint16_t addr) const {
    if (addr < 0x0800) return rom_[addr];
    if (addr < 0x1000) return ram_[addr & 0x3FF];
    if (addr < 0x4000) return rom_[addr];
    if (addr < 0x8000) return video_[addr & 0x1FFF];
    if (addr < 0xC000) return colour_[addr & 0x7FF];
    return 0;
}

void Berzerk::poke(uint16_t addr, uint8_t v) {
    if (addr >= 0x0800 && addr < 0x1000) ram_[addr & 0x3FF] = v;
    else if (addr >= 0x4000 && addr < 0x8000) video_[addr & 0x1FFF] = v;
    else if (addr >= 0x8000 && addr < 0xC000) colour_[addr & 0x7FF] = v;
}

uint8_t Berzerk::read(uint16_t addr) { return peek(addr); }

void Berzerk::write(uint16_t addr, uint8_t v) {
    if (addr >= 0x6000 && addr < 0x8000) magic_write(uint16_t(addr & 0x1FFF), v);
    else poke(addr, v);
}

// The "magic RAM": the byte written is shifted (with the 7 low bits of the
// one written before), maybe mirrored, then combined with the video byte by
// the ALU. A bit set in both sets the collision flag.
void Berzerk::magic_write(uint16_t offset, uint8_t data) {
    const uint8_t current = video_[offset];
    uint8_t shifted = uint8_t((uint16_t(last_shift_) << 8 | data) >> (magic_control_ & 7));
    if (magic_control_ & 0x08) shifted = reverse8(shifted);
    if (shifted & current) intercept_ = false;
    video_[offset] = uint8_t(alu(magic_control_ >> 4, shifted, current) ^ 0xFF);
    last_shift_ = data & 0x7F;
}

int Berzerk::vpos() const {
    const int line = int(std::clamp<int64_t>(t_, 0, kCyclesPerFrame - 1) / kCyclesPerLine);
    return (256 + line) % kLines; // the frame starts as the vertical blank does
}

uint8_t Berzerk::in(uint8_t port) {
    if (port >= 0x40 && port <= 0x47) return audio_read(port - 0x40);
    switch (port) {
    case 0x48: { // player 1
        uint8_t v = 0xFF;
        if (inputs.p1_left) v &= uint8_t(~0x01);
        if (inputs.p1_right) v &= uint8_t(~0x02);
        if (inputs.p1_up) v &= uint8_t(~0x04);
        if (inputs.p1_down) v &= uint8_t(~0x08);
        if (inputs.p1_fire) v &= uint8_t(~0x10);
        return v;
    }
    case 0x49: { // system
        uint8_t v = 0xFF;
        if (inputs.start1) v &= uint8_t(~0x01);
        if (inputs.start2) v &= uint8_t(~0x02);
        if (inputs.coin) v &= uint8_t(~0x80);
        return v;
    }
    case 0x4A: { // player 2 (cocktail), upright cabinet switch
        uint8_t v = 0xFF;
        if (inputs.p2_left) v &= uint8_t(~0x01);
        if (inputs.p2_right) v &= uint8_t(~0x02);
        if (inputs.p2_up) v &= uint8_t(~0x04);
        if (inputs.p2_down) v &= uint8_t(~0x08);
        if (inputs.p2_fire) v &= uint8_t(~0x10);
        return v;
    }
    case 0x4C: nmi_enabled_ = true; return 0;
    case 0x4D: nmi_enabled_ = false; return 0;
    case 0x4E: {
        const int v = vpos();
        const bool v256 = v < 32 || v >= 256;
        return uint8_t((intercept_ ? 0 : 0x80) | (v256 ? 1 : 0));
    }
    default: break;
    }
    if (port >= 0x60 && port < 0x80) {
        switch (port & 7) {
        case 0: return dip_f3;
        case 1: return dip_f2;
        case 2: return f6_;
        case 3: return f5_;
        case 4: return f4_;
        case 5: return 0x7E; // free game and bookkeeping buttons up
        case 6: led_ = false; return 0;
        default: led_ = true; return 0;
        }
    }
    return 0;
}

void Berzerk::out(uint8_t port, uint8_t v) {
    if (port >= 0x40 && port <= 0x47) {
        audio_write(port - 0x40, v);
        return;
    }
    switch (port) {
    case 0x4B:
        magic_control_ = v;
        last_shift_ = 0;
        intercept_ = true;
        break;
    case 0x4C: nmi_enabled_ = true; break;
    case 0x4D: nmi_enabled_ = false; break;
    case 0x4F: irq_enabled_ = v & 1; break;
    default:
        if (port >= 0x60 && port < 0x80) {
            if ((port & 7) == 6) led_ = false;
            else if ((port & 7) == 7) led_ = true;
        }
        break;
    }
}

// ---------------------------------------------------------------- frame

void Berzerk::run_frame() {
    sound_.clear();
    sfx_out_.clear();
    speech_buf_.clear();
    t_ = cycle_debt_;
    int line = int(t_ / kCyclesPerLine);
    for (; line < kLines; ++line) {
        const int v = (256 + line) % kLines;
        for (int l : kIrqLines)
            if (v == l && irq_enabled_) irq_line_ = true;
        for (int l : kNmiLines)
            if (v == l && nmi_enabled_) t_ += cpu_.nmi();
        const int64_t end = int64_t(line + 1) * kCyclesPerLine;
        while (t_ < end) {
            int used = 0;
            if (irq_line_) {
                used = cpu_.interrupt(0xFC);
                if (used) irq_line_ = false;
            }
            if (!used) used = cpu_.step();
            t_ += used;
        }
    }
    sound_to(kCyclesPerFrame);
    cycle_debt_ = t_ - kCyclesPerFrame;
    sfx_next_ -= int64_t(kCyclesPerFrame) * kSfxNum;
    speech_next_ -= int64_t(kCyclesPerFrame) * kSfxNum;
    t_ = cycle_debt_;
    ++frames_;
    hold_table();
    watch();
}

namespace {

// Berzerk's ROM font is 7-bit ASCII (0x20-0x7E): fold common UTF-8 accents
// and dashes so localized key labels (e.g. "Entrée", "Échap", "−") stay legible.
std::string to_berzerk_ascii(const std::string& in) {
    std::string out;
    for (size_t i = 0; i < in.size();) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c >= 0x20 && c <= 0x7E) {
            out.push_back(char(c));
            ++i;
            continue;
        }
        if (c == 0xC3 && i + 1 < in.size()) {
            const unsigned char d = static_cast<unsigned char>(in[i + 1]);
            char repl = 0;
            if (d >= 0x80 && d <= 0x85) repl = 'A';
            else if (d == 0x87) repl = 'C';
            else if (d >= 0x88 && d <= 0x8B) repl = 'E';
            else if (d >= 0x8C && d <= 0x8F) repl = 'I';
            else if (d == 0x91) repl = 'N';
            else if (d >= 0x92 && d <= 0x96) repl = 'O';
            else if (d >= 0x99 && d <= 0x9C) repl = 'U';
            else if (d >= 0xA0 && d <= 0xA5) repl = 'a';
            else if (d == 0xA7) repl = 'c';
            else if (d >= 0xA8 && d <= 0xAB) repl = 'e';
            else if (d >= 0xAC && d <= 0xAF) repl = 'i';
            else if (d == 0xB1) repl = 'n';
            else if (d >= 0xB2 && d <= 0xB6) repl = 'o';
            else if (d >= 0xB9 && d <= 0xBC) repl = 'u';
            else if (d == 0xBD || d == 0xBF) repl = 'y';
            if (repl) out.push_back(repl);
            i += 2;
            continue;
        }
        if (c == 0xE2 && i + 2 < in.size() && static_cast<unsigned char>(in[i + 1]) == 0x88 &&
            static_cast<unsigned char>(in[i + 2]) == 0x92) {
            out.push_back('-');
            i += 3;
            continue;
        }
        ++i;
    }
    return out;
}

} // namespace

void Berzerk::set_start_keys(std::string p1, std::string p2) {
    start_key1_ = to_berzerk_ascii(p1);
    start_key2_ = to_berzerk_ascii(p2);
    if (start_key1_.empty()) start_key1_ = "1";
}

namespace {

// The Cyrillic capitals the translations use, in the style of the ROM's.
struct TallGlyph {
    char32_t c;
    std::array<uint8_t, 9> rows;
};
constexpr TallGlyph kTall[] = {
    {U'Б', {0x7F, 0x40, 0x40, 0x40, 0x7E, 0x41, 0x41, 0x41, 0x7E}},
    {U'Д', {0x1E, 0x12, 0x12, 0x12, 0x12, 0x12, 0x22, 0x7F, 0x41}},
    {U'Ж', {0x49, 0x49, 0x49, 0x2A, 0x1C, 0x2A, 0x49, 0x49, 0x49}},
    {U'И', {0x41, 0x41, 0x43, 0x45, 0x49, 0x51, 0x61, 0x41, 0x41}},
    {U'Л', {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x21, 0x41}},
    {U'П', {0x7F, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41}},
    {U'У', {0x41, 0x41, 0x41, 0x41, 0x3F, 0x01, 0x01, 0x41, 0x3E}},
    {U'Ы', {0x41, 0x41, 0x41, 0x41, 0x79, 0x45, 0x45, 0x45, 0x79}},
};

// Where the program prints its texts (the arguments of its print routine),
// in the order of berzerk_phrases().
struct TextPlace {
    int x, y;
};
constexpr TextPlace kTextPlaces[] = {{0x48, 0x00}, {0x24, 0xBE}, {0x10, 0xBE}, {0x60, 0xD5}};

} // namespace

const uint8_t* Berzerk::font_rows(char32_t c, int& drop) const {
    drop = 0;
    c = latin_twin(c);
    for (const TallGlyph& g : kTall)
        if (g.c == c) return g.rows.data();
    const size_t at = size_t(font_base_) + size_t(c) * 9;
    if (c < 0x20 || c > 0x7E || font_base_ == 0 || at + 9 > kProgramSize) return nullptr;
    if (rom_[at] & 0x80) drop = 3;
    return &rom_[at];
}

bool Berzerk::text_there(int x, int y, std::string_view text) const {
    for (const char ch : text) {
        int drop = 0;
        const uint8_t* rows = font_rows(char32_t(uint8_t(ch)), drop);
        if (!rows) return false;
        for (int r = 0; r < 9; ++r) {
            const size_t at = size_t((y + drop + r + kFirstLine) * 32 + (x >> 3));
            if (at + 1 >= video_.size()) return false;
            const int bits = (video_[at] << 8 | video_[at + 1]) << (x & 7) >> 8 & 0xFF;
            if (bits != (rows[r] & 0x7F)) return false;
        }
        x += 8;
    }
    return true;
}

std::string Berzerk::start_prompt_text() const {
    const std::string& k1 = start_key1_;
    const std::string& k2 = start_key2_;
    auto build = [&](const char* verb, const char* conj, const char* suffix) -> std::string {
        const std::string two = std::string(verb) + k1 + conj + k2 + suffix;
        if (!k2.empty() && k2 != k1 && utf8_to_u32(two).size() <= 30) return two;
        std::string one = std::string(verb) + k1 + suffix;
        if (one.size() > 30) one.resize(30);
        return one;
    };
    switch (text_language_) {
    case GlFr: return build("Appuyez sur ", " ou ", "");
    case GlEs: return build("Pulse ", " o ", "");
    case GlPt: return build("Prima ", " ou ", "");
    case GlDe: return build("Druecke ", " oder ", "");
    case GlIt: return build("Premi ", " o ", "");
    case GlDa: return build("Tryk ", " eller ", "");
    case GlNl: return build("Druk ", " of ", "");
    case GlNo: return build("Trykk ", " eller ", "");
    case GlPl: return build("Wcisnij ", " lub ", "");
    case GlSv: return build("Tryck ", " eller ", "");
    case GlRu: return build("НАЖМИТЕ ", " ИЛИ ", "");
    case GlTr: return build("", " veya ", " basin");
    default: return build("Press ", " or ", "");
    }
}

void Berzerk::render_rgb(uint32_t* out) const {
    uint32_t pens[16];
    for (int c = 0; c < 16; ++c) pens[c] = pen(c);
    // The credits (one or two digits, bytes 15-16 of lines 213-221) stand
    // alone at the bottom centre: hidden when nothing touches them (the
    // attract mode's "BONUS" line runs through the same place).
    bool hide_credits = hide_credit_text;
    for (int y = kCreditTop; hide_credits && y <= kCreditBottom; ++y)
        for (int col : {13, 14, 17, 18})
            if (video_[size_t((y + kFirstLine) * 32 + col)]) hide_credits = false;

    // The attract mode's "Insert Coin" banner sits between two full-width grey
    // bars (y 184 and 205) in pen 3 (colour byte 0x33), only when credits == 0.
    bool replace_coin = hide_credit_text && !game_running() && credits() == 0;
    if (replace_coin) {
        for (int col = 0; col < 32 && replace_coin; ++col) {
            if (video_[size_t((kPromptTopBar + kFirstLine) * 32 + col)] != 0xFF ||
                video_[size_t((kPromptBottomBar + kFirstLine) * 32 + col)] != 0xFF)
                replace_coin = false;
        }
        bool any_ink = false;
        for (int col = 4; col < 28 && replace_coin; ++col) {
            const int offs = (kPromptY + kFirstLine) * 32 + col;
            if (colour_[size_t(((offs >> 2) & 0x07E0) | (offs & 0x001F))] != kPromptColour) replace_coin = false;
        }
        for (int y = kPromptTop; y <= kPromptBottom && replace_coin && !any_ink; ++y)
            for (int col = 0; col < 32 && !any_ink; ++col)
                if (video_[size_t((y + kFirstLine) * 32 + col)]) any_ink = true;
        if (!any_ink) replace_coin = false;
    }

    // The program's texts in another language: found here, drawn at the end
    // over the original, in its colour.
    struct Text {
        int x, y, w; // the original's place, pixels
        std::u32string text;
    };
    std::vector<Text> texts;
    const auto phrases = berzerk_phrases();
    const int lang = own_texts_ || text_language_ == GlDe || text_language_ == GlEs ? int(kGameEnglish)
                                                                                    : language_from_french(text_language_);
    for (size_t i = 0; lang != kGameEnglish && i < phrases.size() && i < std::size(kTextPlaces); ++i) {
        const std::u32string t = phrase_text(phrases[i], lang);
        const std::string_view was = phrases[i].pattern;
        const auto [x, y] = kTextPlaces[i];
        // "...start 1" is not the beginning of "...start 1 ou 2": each has its own place.
        if (t != utf8_to_u32(was) && text_there(x, y, was)) texts.push_back({x, y, int(was.size()) * 8, t});
    }

    for (int y = 0; y < kScreenHeight; ++y) {
        const int row = y + kFirstLine;
        uint32_t* dst = out + size_t(y) * kScreenWidth;
        const bool credit_line = hide_credits && y >= kCreditTop && y <= kCreditBottom;
        const bool coin_line = replace_coin && y >= kPromptTop && y <= kPromptBottom;
        for (int col = 0; col < 32; ++col) {
            const int offs = row * 32 + col;
            uint8_t data = coin_line ? 0 : video_[size_t(offs)];
            if (credit_line && (col == 15 || col == 16)) data = 0;
            const uint8_t colour = colour_[size_t(((offs >> 2) & 0x07E0) | (offs & 0x001F))];
            for (int i = 0; i < 8; ++i) {
                const uint32_t p = pens[i < 4 ? colour >> 4 : colour & 0x0F];
                dst[col * 8 + i] = (data & 0x80) ? p : 0;
                data = uint8_t(data << 1);
            }
        }
    }

    // A line of text, centred on x = `middle`.
    auto draw = [&](const std::u32string& text, int middle, int y, uint32_t ink, int top, int bottom) {
        const int w = int(text.size()) * 8;
        int x = std::clamp(middle - w / 2, 0, std::max(0, kScreenWidth - w));
        for (const char32_t c : text) {
            int drop = 0;
            const uint8_t* rows = font_rows(c, drop);
            for (int r = 0; rows && r < 9; ++r) {
                const int py = y + drop + r;
                if (py < top || py > bottom) continue;
                for (int i = 0; i < 8 && x + i < kScreenWidth; ++i)
                    if (rows[r] & 0x7F & (0x80 >> i)) out[size_t(py) * kScreenWidth + size_t(x + i)] = ink;
            }
            x += 8;
        }
    };
    for (const Text& t : texts) {
        const int offs = (t.y + kFirstLine) * 32 + (t.x >> 3);
        const uint8_t colour = colour_[size_t(((offs >> 2) & 0x07E0) | (offs & 0x001F))];
        for (int y = t.y; y < std::min(t.y + 12, int(kScreenHeight)); ++y)
            std::fill_n(out + size_t(y) * kScreenWidth + size_t(t.x), size_t(t.w), 0u);
        draw(t.text, t.x + t.w / 2, t.y, pens[t.x & 4 ? colour & 0x0F : colour >> 4], 0, kScreenHeight - 1);
    }
    if (replace_coin && font_base_ != 0)
        draw(utf8_to_u32(start_prompt_text()), kScreenWidth / 2, kPromptY, pens[kPromptColour & 0x0F], kPromptTop, kPromptBottom);
}

// ---------------------------------------------------------------- sound

void Berzerk::audio_write(int reg, uint8_t v) {
    sound_to(t_);
    if (reg == 4) {
        switch (v >> 6) {
        case 0: // a word to say: data, then a pulse on START
            // In attract mode, the only spoken phrase is "Coins detected in pocket".
            if (hide_credit_text && !game_running()) break;
            speech_.set_word(uint8_t(v & 0x3F));
            speech_.set_start(true);
            speech_.set_start(false);
            break;
        case 1: // volume, and the clock: 2.5 MHz / (16 - n) / 8
            speech_gain_ = float(v >> 3 & 7) / 7.0f;
            speech_divisor_ = 16 - (v & 7);
            break;
        default: break; // not connected
        }
        return;
    }
    if (reg == 6) { // sound effects control latch: the top two bits pick the register
        const int which = v >> 6;
        if (which == 0) sfx_.sfxctrl = v;
        else sfx_.volume[which - 1] = ((v & 7) * kBaseVolume) / 7;
        return;
    }
    // The 6840.
    Sfx::Timer* t = sfx_.t;
    switch (reg) {
    case 0:
        if (t[1].cr & 0x01) t[0].cr = v;
        else t[2].cr = v;
        break;
    case 1: t[1].cr = v; break;
    case 2: sfx_.msb_latch = v; break;
    default: { // 3, 5, 7: a channel's latch, loaded at once unless CR4
        const int ch = (reg - 3) / 2;
        t[ch].timer = uint16_t(sfx_.msb_latch << 8 | v);
        if (!(t[ch].cr & 0x10)) t[ch].counter = t[ch].timer;
        break;
    }
    }
}

uint8_t Berzerk::audio_read(int reg) {
    sound_to(t_);
    switch (reg) {
    case 4: return speech_.busy() ? 0x00 : 0x40;
    case 0: // unused
    case 1: // status: not emulated (as MAME)
    case 6: return 0;
    case 2: { // channel 0's MSB, latching its LSB
        sfx_.lsb_latch = uint8_t(sfx_.t[0].counter);
        return uint8_t(sfx_.t[0].counter >> 8);
    }
    default: return sfx_.lsb_latch; // 3, 5, 7
    }
}

namespace {

void apply_clock(Berzerk::Sfx::Timer& t, int clocks) {
    if (t.cr & 0x04) { // dual 8-bit
        uint8_t lo = uint8_t(t.counter), hi = uint8_t(t.counter >> 8);
        while (clocks > lo) {
            clocks -= lo + 1;
            lo = uint8_t(t.timer);
            if (hi-- == 0) {
                t.state = 0;
                lo = uint8_t(t.timer);
                hi = uint8_t(t.timer >> 8);
            } else if (hi == 0) {
                t.state = 1;
                ++t.clocks;
            }
        }
        lo = uint8_t(lo - clocks);
        t.counter = uint16_t(hi << 8 | lo);
    } else {
        while (clocks > t.counter) {
            clocks -= t.counter + 1;
            t.state ^= 1;
            t.clocks += t.state;
            t.counter = t.timer;
        }
        t.counter = uint16_t(t.counter - clocks);
    }
}

} // namespace

int Berzerk::noise(int clocks) {
    int n = 0;
    uint32_t* l = sfx_.lfsr;
    for (int i = 0; i < clocks; ++i) {
        const uint32_t x = (l[3] ^ l[2]) >> 31;
        l[3] = l[3] << 1 | l[2] >> 31;
        l[2] = l[2] << 1 | l[1] >> 31;
        l[1] = l[1] << 1 | l[0] >> 31;
        l[0] = l[0] << 1 | (x ^ sfx_.lfsr_oldxor);
        sfx_.lfsr_oldxor = x;
        if ((l[2] & 0x03) == 0x01) ++n;
    }
    return n;
}

// One sample of the 6840 board at its rate: half a 6840 clock on average.
int Berzerk::sfx_sample() {
    Sfx::Timer* t = sfx_.t;
    // 6840 clock = 3.579545 MHz / 4, samples at / 2: one clock every other sample.
    sfx_.phase ^= 1;
    const int clocks = sfx_.phase;
    if (t[0].cr & 0x01) return 0;                      // everything held in reset
    const bool noisy = (t[0].cr & t[1].cr & t[2].cr & 0x02) == 0;
    int s = 0, noise_clocks = 0;
    if (noisy && !(sfx_.sfxctrl & 0x01)) noise_clocks = noise(clocks);
    const int32_t c0 = t[0].clocks;
    apply_clock(t[0], (t[0].cr & 0x02) ? clocks : noise_clocks);
    if (t[0].state && !(sfx_.sfxctrl & 0x02) && (t[0].cr & 0x80)) s += sfx_.volume[0];
    if (noisy && (sfx_.sfxctrl & 0x01)) noise_clocks = noise(t[0].clocks - c0);
    apply_clock(t[1], (t[1].cr & 0x02) ? clocks : noise_clocks);
    if (t[1].state && (t[1].cr & 0x80)) s += sfx_.volume[1];
    int c2 = (t[2].cr & 0x02) ? clocks : noise_clocks;
    if (t[2].cr & 0x01) { // divide by 8
        c2 += t[2].leftovers;
        t[2].leftovers = uint8_t(c2 % 8);
        c2 /= 8;
    }
    apply_clock(t[2], c2);
    if (t[2].state && (t[2].cr & 0x80)) s += sfx_.volume[2];
    return s;
}

void Berzerk::sound_to(int64_t t) {
    const int64_t target = std::min<int64_t>(t, kCyclesPerFrame) * kSfxNum;
    // The game sets 9 to 16 (16 - 3 bits); a loaded state is checked, and
    // this keeps a bad value from never advancing the speech clock.
    const int64_t speech_period = int64_t(std::clamp(speech_divisor_, 9, 16)) * 8 * kSfxNum;
    while (sfx_next_ <= target) {
        while (speech_next_ <= sfx_next_) {
            speech_out_ = speech_.clock();
            speech_next_ += speech_period;
        }
        const int s = sfx_sample();
        // MAME's mix: the speech chip (-7..8 over 8) at 0.5 times its volume,
        // the effects board (16-bit, max 3 x 32767/6) at 0.33.
        const float voice = float(speech_out_) / 8.0f * 0.5f * speech_gain_, fx = float(s) / 32768.0f * 0.33f;
        sound_.push_back(voice + fx);
        sfx_out_.push_back(fx);
        speech_buf_.push_back(voice);
        sfx_next_ += kSfxDen;
    }
    while (speech_next_ <= target) {
        speech_out_ = speech_.clock();
        speech_next_ += speech_period;
    }
}

// A biquad (RBJ cookbook), direct form 1.
void Berzerk::Biquad::set(int type, double f, double q, double gain_db, double rate) {
    const double w = 2.0 * 3.14159265358979323846 * f / rate, c = std::cos(w), sn = std::sin(w);
    const double alpha = sn / (2.0 * q), A = std::pow(10.0, gain_db / 40.0);
    double b0, b1, b2, a0, a1, a2;
    if (type == 0) { // low pass
        b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2;
        a0 = 1 + alpha; a1 = -2 * c; a2 = 1 - alpha;
    } else if (type == 1) { // high pass
        b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2;
        a0 = 1 + alpha; a1 = -2 * c; a2 = 1 - alpha;
    } else { // peak
        b0 = 1 + alpha * A; b1 = -2 * c; b2 = 1 - alpha * A;
        a0 = 1 + alpha / A; a1 = -2 * c; a2 = 1 - alpha / A;
    }
    k[0] = float(b0 / a0); k[1] = float(b1 / a0); k[2] = float(b2 / a0);
    k[3] = float(a1 / a0); k[4] = float(a2 / a0);
}

float Berzerk::Biquad::run(float x) {
    const float y = k[0] * x + k[1] * x1 + k[2] * x2 - k[3] * y1 - k[4] * y2;
    x2 = x1; x1 = x;
    y2 = y1; y1 = y;
    return y;
}

float Berzerk::clear_voice_sample(float v, int rate) {
    // The speech chip's steps are harsh: keep the band of a voice (cut the
    // rumble under 150 Hz and the hiss over 3.6 kHz, two poles each), lift
    // its presence around 1.8 kHz.
    if (rate != voice_rate_) {
        voice_rate_ = rate;
        voice_filter_[0].set(1, 150.0, 0.707, 0.0, rate);
        voice_filter_[1].set(0, 3600.0, 0.707, 0.0, rate);
        voice_filter_[2].set(2, 1800.0, 1.0, 4.0, rate);
    }
    for (auto& f : voice_filter_) v = f.run(v);
    return v * kClearVoiceGain;
}

void Berzerk::mix_sound(float* out, int frames, int rate) {
    const size_t n = sound_.size();
    if (!n || frames <= 0) return;
    const double step = double(n) / frames;
    const bool split = sfx_out_.size() == n && speech_buf_.size() == n;
    const bool stereo = stereo_ > 0.0f && split;
    const bool clear = clear_voice && split && rate > 0;
    // The effect at the place of what makes it (the board plays one at a
    // time), gliding there; the voice in the middle.
    const float glide = rate > 0 ? std::min(1.0f, 1.0f / (kPanGlideSeconds * float(rate))) : 1.0f;
    for (int j = 0; j < frames; ++j) {
        const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
        float fx = 0.0f, voice = 0.0f;
        if (split) {
            for (size_t k = a; k < b && k < n; ++k) {
                fx += sfx_out_[k];
                voice += speech_buf_[k];
            }
        } else {
            for (size_t k = a; k < b && k < n; ++k) fx += sound_[k];
        }
        fx /= float(b - a);
        voice /= float(b - a);
        if (clear) voice = clear_voice_sample(voice, rate);
        float g[2] = {1.0f, 1.0f};
        if (stereo) {
            effect_pan_ += (effect_place_ - effect_pan_) * glide;
            pan_gains(effect_pan_ * stereo_, g);
        }
        out[2 * j] += voice + fx * g[0];
        out[2 * j + 1] += voice + fx * g[1];
    }
}

void Berzerk::set_text_language(int lang) {
    Board::set_text_language(lang);
    // The program speaks English, German, French or Spanish (switches F3
    // 7-8); the voice is the speech ROM's. The original of this set is French.
    const uint8_t v = lang == GlDe ? 0x40 : lang == GlEs ? 0xC0 : 0x80;
    dip_f3 = uint8_t((dip_f3 & ~0xC0) | v);
}

// ---------------------------------------------------------------- events

float Berzerk::stereo_position(int x) {
    // Things are 8 pixels wide; the room spans the whole picture.
    return std::clamp(float(x + 4 - kScreenWidth / 2) / float(kScreenWidth / 2 - 4), -1.0f, 1.0f);
}

void Berzerk::watch() {
    events_ = {};
    if (!game_running()) {
        watch_valid_ = false;
        return;
    }
    // Event kinds, the stronger last: when a new effect starts with several
    // things happening, it is the strongest one's (the game's own order: a
    // robot's shot cuts the player's, the player's death cuts everything).
    enum { None, Shot, RobotShot, RobotHit, Extra, Death };
    static_assert(Death < kKinds);
    auto happened = [&](int kind, float place) {
        kind_frame_[size_t(kind)] = frames_;
        kind_place_[size_t(kind)] = place;
    };
    const int px = peek(kPlayerX), py = peek(kPlayerY);
    const uint8_t lives = peek(kLives), up = peek(kPlayerUp);
    const uint16_t script = uint16_t(peek(kSoundScript) | peek(kSoundScript + 1) << 8);
    std::array<uint8_t, kObjectCount> flags{};
    std::array<uint8_t, kShotCount> dirs{};
    for (int i = 0; i < kObjectCount; ++i) flags[size_t(i)] = peek(uint16_t(kObjects + i * kObjectSize + kObjectFlags));
    for (int i = 0; i < kShotCount; ++i) dirs[size_t(i)] = peek(uint16_t(kShots + i * kShotSize));
    if (!watch_valid_) {
        kind_frame_.fill(0);
        pending_ = false;
        effect_kind_ = None;
    } else {
        auto fresh = [&](int kind) { return kind_frame_[size_t(kind)] == frames_; };
        auto x_of = [&](int i) { return peek(uint16_t(kObjects + i * kObjectSize + kObjectX)); };
        auto y_of = [&](int i) { return peek(uint16_t(kObjects + i * kObjectSize + kObjectY)); };
        // A record just hit: the player's own (at its place, give or take the
        // explosion picture's offset) or a robot's. Evil Otto is never hit,
        // but is flagged too when it catches the player.
        auto just_hit = [&](int i) {
            const uint8_t was = object_flags_[size_t(i)];
            return (flags[size_t(i)] & 0x80) && !(was & 0x80) && (was & 0x7F);
        };
        int dying = -1, best = 3; // the player record is where its block says (a robot may die right beside)
        for (int i = 0; i < kObjectCount; ++i) {
            if (!just_hit(i)) continue;
            const int d = std::abs(x_of(i) - px) + std::abs(y_of(i) - py);
            if (d < best) {
                best = d;
                dying = i;
            }
        }
        for (int i = 0; i < kObjectCount; ++i) {
            if (!just_hit(i)) continue;
            if (i == dying) {
                events_.death = true;
                const bool two = peek(kPlayers) == 2;
                events_.last_life = lives <= 1 && (!two || peek(kOtherLives) == 0);
                happened(Death, stereo_position(px));
            } else if (!fresh(RobotHit)) {
                events_.robot_hit = true;
                happened(RobotHit, stereo_position(x_of(i)));
            }
        }
        // A shot leaves (its head gets a direction).
        for (int i = 0; i < kShotCount; ++i) {
            if (!dirs[size_t(i)] || shot_dirs_[size_t(i)]) continue;
            if (i < kPlayerShots) {
                events_.shot = true;
                happened(Shot, stereo_position(px));
            } else {
                events_.robot_shot = true;
                happened(RobotShot, stereo_position(peek(uint16_t(kShots + i * kShotSize + 2))));
            }
        }
        if (up == player_up_ && lives == lives_ + 1) {
            events_.extra_life = true;
            happened(Extra, 0.0f);
        }
        // A new effect comes from the strongest thing that happened in the
        // four frames before or the two after its start (a shot shows a
        // frame after its sound starts, an explosion's sound a few frames
        // after the hit).
        if (script != script_) {
            pending_ = true;
            pending_from_ = frames_ >= 4 ? frames_ - 4 : 0;
            pending_until_ = frames_ + 2;
            effect_kind_ = None;
        }
        if (pending_) {
            for (int k = Death; k > None; --k) {
                const uint64_t f = kind_frame_[size_t(k)];
                if (f && f >= pending_from_) {
                    effect_kind_ = k;
                    effect_place_ = kind_place_[size_t(k)];
                    pending_ = false;
                    break;
                }
            }
            if (frames_ >= pending_until_) pending_ = false;
        } else if (effect_kind_ != None && fresh(effect_kind_)) {
            // The same effect again (robots firing one after another): at the new place.
            effect_place_ = kind_place_[size_t(effect_kind_)];
        }
    }
    object_flags_ = flags;
    shot_dirs_ = dirs;
    script_ = script;
    lives_ = lives;
    player_up_ = up;
    watch_valid_ = true;
}

// ---------------------------------------------------------------- RAM facts

namespace {
int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
uint8_t to_bcd(int v) { return uint8_t((v / 10 % 10) << 4 | (v % 10)); }
} // namespace

bool Berzerk::game_running() const { return booted_ && peek(kMode) == kModeGame; }

int Berzerk::credits() const {
    if (!booted_) return 0;
    return (peek(kCreditTens) >> 4) * 10 + (peek(kCreditUnits) >> 4);
}

int Berzerk::players() const { return game_running() && peek(kPlayers) == 2 ? 2 : 1; }
int Berzerk::current_player() const { return peek(kPlayerUp) == 2 ? 1 : 0; }

int Berzerk::score(int player) const {
    if (!booted_) return 0;
    const uint16_t a = uint16_t(kScores + (player ? 3 : 0));
    return bcd(peek(a)) * 10000 + bcd(peek(uint16_t(a + 1))) * 100 + bcd(peek(uint16_t(a + 2)));
}

int Berzerk::lives() const { return game_running() ? peek(kLives) : 0; }

int Berzerk::high_score() const {
    return bcd(table_[0]) * 10000 + bcd(table_[1]) * 100 + bcd(table_[2]);
}

void Berzerk::set_high_score(int score) {
    // The table follows set_score_list(); a best score alone (no list yet)
    // goes first.
    if (high_score() >= score) return;
    score = std::clamp(score, 0, 999990);
    table_[0] = to_bcd(score / 10000);
    table_[1] = to_bcd(score / 100 % 100);
    table_[2] = to_bcd(score % 100);
    for (int k = 3; k < kTableEntry; ++k)
        if (!table_[size_t(k)]) table_[size_t(k)] = ' ';
}

void Berzerk::set_score_list(const std::vector<ScoreEntry>& list) {
    table_.fill(0);
    for (size_t i = 0; i < list.size() && i < size_t(kTableEntries); ++i) {
        const int v = std::clamp(list[i].score, 0, 999990);
        if (v <= 0) break;
        uint8_t* e = &table_[i * kTableEntry];
        e[0] = to_bcd(v / 10000);
        e[1] = to_bcd(v / 100 % 100);
        e[2] = to_bcd(v % 100);
        for (size_t k = 0; k < 3; ++k) {
            const char c = k < list[i].initials.size() ? list[i].initials[k] : ' ';
            e[3 + k] = uint8_t((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : ' ');
        }
    }
}

void Berzerk::hold_table() {
    const uint8_t mode = peek(kMode);
    if (!booted_) {
        if (mode != kModeAttract) return;
        booted_ = true;
    }
    if (mode == kModeAttract) {
        for (size_t i = 0; i < table_.size(); ++i) video_[(kTable & 0x1FFF) + i] = table_[i];
        return;
    }
    // In a game: no place in the table for anyone.
    for (int i = 0; i < kTableEntries; ++i) {
        uint8_t* e = &video_[(kTable & 0x1FFF) + size_t(i * kTableEntry)];
        e[0] = 0x99;
        e[1] = 0x99;
        e[2] = 0x90;
    }
}

// ---------------------------------------------------------------- state

std::vector<uint8_t> Berzerk::save_state() const {
    std::vector<uint8_t> out;
    Writer w(out);
    w.u32(kStateMagic);
    cpu_.save(out);
    out.insert(out.end(), ram_.begin(), ram_.end());
    out.insert(out.end(), video_.begin(), video_.end());
    out.insert(out.end(), colour_.begin(), colour_.end());
    const uint8_t flags = uint8_t((intercept_ ? 1 : 0) | (irq_enabled_ ? 2 : 0) | (nmi_enabled_ ? 4 : 0) |
                                  (irq_line_ ? 8 : 0) | (led_ ? 16 : 0) | (booted_ ? 32 : 0));
    out.push_back(magic_control_);
    out.push_back(last_shift_);
    out.push_back(flags);
    w.i64(cycle_debt_);
    w.u64(frames_);
    put_sfx(w, sfx_);
    put_speech(w, speech_.state());
    w.f32(speech_gain_);
    w.i32(speech_divisor_);
    w.i64(sfx_next_);
    w.i64(speech_next_);
    w.i32(speech_out_);
    return out;
}

// Everything is read and checked before the board is touched: a truncated
// or impossible state returns false and leaves the board as it was.
bool Berzerk::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Berzerk*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Berzerk::load_state(const std::vector<uint8_t>& data) {
    Reader r(data.data(), data.data() + data.size());
    uint32_t magic = 0;
    if (!r.u32(magic) || magic != kStateMagic) return false;
    const uint8_t* cpu_bytes = r.pos();
    Z80 cpu = cpu_;
    if (data.size() - size_t(cpu_bytes - data.data()) < Z80::kStateSize || !cpu.load(cpu_bytes, Z80::kStateSize))
        return false;
    std::array<uint8_t, 0x400> ram{};
    std::array<uint8_t, 0x2000> video{};
    std::array<uint8_t, 0x800> colour{};
    uint8_t magic_control = 0, last_shift = 0, flags = 0;
    int64_t cycle_debt = 0, sfx_next = 0, speech_next = 0;
    uint64_t frames = 0;
    Sfx sfx;
    S14001A::State sp;
    float speech_gain = 0.0f;
    int32_t speech_divisor = 0, speech_out = 0;
    r = Reader(cpu_bytes + Z80::kStateSize, data.data() + data.size()); // past the CPU bytes
    if (!r.bytes(ram.data(), ram.size()) || !r.bytes(video.data(), video.size()) ||
        !r.bytes(colour.data(), colour.size()) || !r.u8(magic_control) || !r.u8(last_shift) || !r.u8(flags) ||
        !r.i64(cycle_debt) || !r.u64(frames) || !get_sfx(r, sfx) || !get_speech(r, sp) || !r.f32(speech_gain) ||
        !r.i32(speech_divisor) || !r.i64(sfx_next) || !r.i64(speech_next) || !r.i32(speech_out) || !r.at_end())
        return false;

    // Values the board can never reach by itself (see run_frame, sound_to
    // and audio_write): the last instruction may run past the end of the
    // frame by a few cycles; the next 6840 sample and speech clock edge are
    // at most one period ahead of the frame's end.
    constexpr int64_t kFrame = int64_t(kCyclesPerFrame) * kSfxNum;
    constexpr int64_t kMaxSpeechPeriod = 16 * 8 * kSfxNum;
    if (cycle_debt < -int64_t(kCyclesPerFrame) || cycle_debt > 64) return false;
    if (speech_divisor < 9 || speech_divisor > 16) return false;
    if (!std::isfinite(speech_gain) || speech_gain < 0.0f || speech_gain > 1.0f) return false;
    if (sfx_next < -kFrame || sfx_next > kSfxDen) return false;
    if (speech_next < -kFrame || speech_next > kMaxSpeechPeriod) return false;
    for (const Sfx::Timer& t : sfx.t)
        if (t.leftovers > 7) return false;
    if (sfx.phase > 1) return false;
    if (sp.state_p1 > 7 || sp.state_p2 > 7) return false;
    if (speech_out < -7 || speech_out > 8) return false;

    cpu_ = cpu;
    ram_ = ram;
    video_ = video;
    colour_ = colour;
    magic_control_ = magic_control;
    last_shift_ = last_shift;
    intercept_ = flags & 1;
    irq_enabled_ = flags & 2;
    nmi_enabled_ = flags & 4;
    irq_line_ = flags & 8;
    led_ = flags & 16;
    booted_ = flags & 32;
    cycle_debt_ = cycle_debt;
    frames_ = frames;
    sfx_ = sfx;
    speech_.state() = sp;
    speech_gain_ = speech_gain;
    speech_divisor_ = speech_divisor;
    sfx_next_ = sfx_next;
    speech_next_ = speech_next;
    speech_out_ = speech_out;
    t_ = cycle_debt_;
    sound_.clear();
    sfx_out_.clear();
    speech_buf_.clear();
    events_ = {};
    watch_valid_ = false;
    return true;
}

} // namespace ae
