#include "core/shollow.h"

#include "core/gorf_text.h"

#include <cmath>
#include <type_traits>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    static const std::vector<RomSet> sets = {
        {"shollow",
         {
             {"sh-pro.00", 0x0000, 0x2000, "8781295e21e5202288293fb9eb558cb1835b11ea"},
             {"sh-pro.01", 0x2000, 0x2000, "575cdba5bf9965c7765ce913a3376c7ba36b8291"},
             {"sh-pro.02", 0x4000, 0x2000, "ebae4711f124a34f19305da16657ece805e1da26"},
             {"sh-pro.03", 0x6000, 0x2000, "3ac6660d2b0166c58ec4fecfe37ce36e545064df"},
             {"sh-pro.04", 0x8000, 0x2000, "fd8ea76b3a7ffaf48fc11dd3b7c58e548e3e57c5"},
             {"sh-pro.05", 0xA000, 0x2000, "771e4c20d63e4e1d99723e6355db67064a278ae5"},
             {"sh-snd.01", 0xC000, 0x1000, "b34f37fca61cdba26b5671feee991d133b8697a4"},
             {"sh-snd.02", 0xD000, 0x1000, "9b1a56962b2d210b1013bc35de780c6d5b3eb4bc"},
             {"sh-snd.03", 0xE000, 0x1000, "ba724f9cc0cc35dd31d4ad8b36a51da9d6cbfbcf"},
             {"sh-bg.00", 0xF000, 0x2000, "b4347d0b3d6149e94da4a38684c0fab931e76cc5"},
             {"sh-bg.01", 0x11000, 0x2000, "550e2e8c0bcbf7913b218fe48cd3324622c8d0f4"},
             {"sh-fg.00", 0x13000, 0x2000, "88dd803158d3c65429b79d2aaf8334130315aa93"},
             {"sh-fg.01", 0x15000, 0x2000, "cee5f0a66e40c779f1bfbb4bfafe5301385e7dae"},
             {"sh-fg.02", 0x17000, 0x2000, "71165df59dd5ca037116dc0f46fd4f6aac6dbfd1"},
             {"sh-fg.03", 0x19000, 0x2000, "82e006b01ee12390308be530d4b68fc2404b6b91"},
             {"82s123.12d", 0x1B000, 0x0020, "9ac9b01d24affc0ee9227a4364c4fd8f8290343a"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x314C4853; // "SHL1"
constexpr int kWatchdogFrames = 32;          // 16 whole pictures

// The game's memory. Found in the program and checked against whole games; the README lists them.
constexpr uint16_t kAttract = 0xC06F;    // 1: the program plays alone
constexpr uint16_t kShip = 0xC393;       // 80 on the ground, 1 as it blows up
constexpr uint16_t kReserve = 0xC39D;    // the ships of the player up, without the one in play...
constexpr uint16_t kBarrels = 0xC3A8;    // ...the guns won
constexpr uint16_t kScene = 0xC3BD;      // 1 and 2 demons, 3 Satan over the valley, 5 his land
constexpr uint16_t kBeaten = 0xC3BF;     // times Satan was beaten in his land
constexpr uint16_t kFlags = 0xC3D4;      // battles won, 16 bits
constexpr uint16_t kScores = 0xC43D;     // six digits each, a byte a digit
constexpr uint16_t kHeld = 0xC44F;       // credits are in, or a game goes on
constexpr uint16_t kReprint = 0xC457;    // 80: the scores are to be printed again
constexpr uint16_t kPlaying = 0xC46F;    // players not out yet
constexpr uint16_t kPlayerUp = 0xC470;
constexpr uint16_t kPlayers = 0xC471;
constexpr uint16_t kCreditPrice = 0xC604, kShipsEach = 0xC606; // two of the operator's settings
constexpr uint16_t kHighScore = 0xC609;  // six digits
constexpr uint16_t kCredits = 0xC615;
constexpr uint16_t kInitials = 0xC618;   // two letters each, for the ten best
constexpr uint16_t kRanking = 0xC636;    // the hundred best, three bytes each, two digits a byte
// The sound board's: what each of the six voices is playing.
constexpr uint16_t kVoiceSound = 0x2BF, kVoiceStep = 9;
constexpr int kDigits = 6, kRanked = 100, kNamed = 10;

// Where the program is stopped a moment.
constexpr uint16_t kAddScore = 0x6F61;   // points are won: called from...
constexpr uint16_t kDemonHit = 0x2426, kSatanHit = 0x392A, kLandHit = 0x6293; // ...before these
constexpr uint16_t kAskInitials = 0x4492; // "cp 0Bh; ret nc": the first ten write their initials

// The ten names and scores the machine left the factory with.
constexpr char kFactoryNames[] = "JPBAJJGGJLJNRLARAGSB";
constexpr int kFactoryScore = 10000;

} // namespace

const GameInfo SatansHollow::kInfo = [] {
    GameInfo g{"shollow", "Satan's Hollow", "Bally Midway", 1982, 10, kScreenWidth, kScreenHeight, kRefreshHz, false, 3, 999999};
    g.skip_thrust = true; // fire and shield
    return g;
}();

SatansHollow::SatansHollow()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [this](uint16_t p) { return in(p); },
          [this](uint16_t p, uint8_t v) { out(p, v); },
      }),
      sound_cpu_(Z80::Bus{
          [this](uint16_t a) { return sound_read(a); },
          [this](uint16_t a, uint8_t v) { sound_write(a, v); },
          [](uint16_t) { return uint8_t(0xFF); },
          [](uint16_t, uint8_t) {},
      }),
      rom_(kImageSize, 0), picture_(size_t(kBeamWidth) * kBeamHeight, 0), banks_(picture_.size(), 0) {
    load_image({});
}

RomLoadResult SatansHollow::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void SatansHollow::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    // "cp 0Bh; ret nc", "ld a,(C06F); or a": the program the addresses are for.
    known_program_ = rom_[kAskInitials] == 0xFE && rom_[kAskInitials + 1] == 0x0B && rom_[kAskInitials + 2] == 0xD0 &&
                     rom_[kAddScore] == 0x3A && rom_[kAddScore + 1] == 0x6F && rom_[kAddScore + 2] == 0xC0;
    unpack_pictures();
    build_gates();
    reset();
}

void SatansHollow::reset() {
    ram_.fill(0xFF); // a battery never fitted yet: the program puts everything in order
    sprite_ram_.fill(0);
    video_.fill(0);
    colours_.fill(0);
    control_ = idle_frames_ = 0;
    sound_ram_.fill(0);
    orders_.fill(0);
    answer_ = 0;
    for (Ay8910& c : chips_) c.reset();
    set_gains();
    interrupt_count_ = 0;
    now_ = t_ = sound_t_ = 0;
    next_tick_ = kTickUnits;
    next_interrupt_ = kInterruptUnits;
    ticks_ = 0;
    sum_ = {};
    samples_.clear();
    bass_ = {};
    places_ = places_before_ = kChipSides;
    heard_ = {};
    ship_at_ = hit_at_ = bomb_at_ = satan_at_ = kScreenWidth / 2.0f;
    looked_ = {};
    std::fill(picture_.begin(), picture_.end(), uint8_t(0));
    frames_ = 0;
    booted_ = false;
    seen_ = {};
    events_ = {};
    ctc_.reset();
    cpu_.reset();
    sound_cpu_.reset();
}

// ---------------------------------------------------------------- the main processor

uint8_t SatansHollow::peek(uint16_t addr) const {
    if (addr < 0xC000) return rom_[addr];
    if (addr < 0xE000) return ram_[addr & 0x7FF];
    if (addr & 0x0800) return video_[addr & 0x7FF];
    return sprite_ram_[addr & 0x1FF];
}

void SatansHollow::poke(uint16_t addr, uint8_t v) {
    if (addr < 0xC000) return;
    if (addr < 0xE000) {
        ram_[addr & 0x7FF] = v;
    } else if (addr & 0x0800) {
        const uint16_t at = addr & 0x7FF;
        video_[at] = v;
        // The colours' ninth bit is the address's last one.
        if (at >= 0x780) colours_[size_t(at >> 1 & 0x3F)] = uint16_t(v | (at & 1) << 8);
    } else {
        sprite_ram_[addr & 0x1FF] = v;
    }
}

uint8_t SatansHollow::in(uint16_t port) {
    const uint8_t p = uint8_t(port);
    if (p >= 0xF0 && p < 0xF4) return ctc_.read(p & 3, now_);
    if (p >= 0x20) return 0xFF;
    switch (p & 7) {
    case 0: return uint8_t(~((inputs.coin ? 0x01 : 0) | (inputs.start1 ? 0x04 : 0) | (inputs.start2 ? 0x08 : 0) | (inputs.tilt ? 0x20 : 0)));
    // An upright cabinet: both players have the same controls.
    case 1:
        return uint8_t(~((inputs.p1_left || inputs.p2_left ? 0x01 : 0) | (inputs.p1_right || inputs.p2_right ? 0x02 : 0) |
                         (inputs.p1_button3 || inputs.p2_button3 ? 0x04 : 0) | (inputs.p1_fire || inputs.p2_fire ? 0x08 : 0)));
    case 3: return 0xFD; // the switches: one coin meter, upright
    case 7: run_sound_to(t_); return answer_;
    default: return 0xFF;
    }
}

void SatansHollow::out(uint16_t port, uint8_t v) {
    const uint8_t p = uint8_t(port);
    if (p < 4) {
        control_ = v;
    } else if (p >= 0x1C && p < 0x20) {
        run_sound_to(t_);
        orders_[p & 3] = v;
    } else if (p == 0xE0) {
        idle_frames_ = 0;
    } else if (p >= 0xF0 && p < 0xF4) {
        ctc_.write(p & 3, v, now_);
    }
}

// ---------------------------------------------------------------- the sound board

// Each voice goes through a switch that a counter closes part of the time, 50
// 000 times a second: the PROM gives the pace of the counter, so what each of
// its 16 lengths leaves of the voice.
void SatansHollow::build_gates() {
    for (int length = 0; length < 16; ++length) {
        int left = length, clocks = 0;
        for (bool before = true; clocks < 160 && left; ++clocks) {
            const bool high = rom_[kTiming + size_t(clocks / 8)] & 0x80 >> (clocks % 8);
            if (!high && before) --left;
            before = high;
        }
        gates_[size_t(15 - length)] = float(clocks) / 160.0f;
    }
}

void SatansHollow::set_gains() {
    const bool mute = chips_[1].port_b() & 0x80;
    for (size_t k = 0; k < 2; ++k) {
        const uint8_t a = chips_[k].port_a(), b = chips_[k].port_b();
        const std::array<int, 3> gate = {a & 15, a >> 4, b & 15};
        for (size_t v = 0; v < 3; ++v) gains_[3 * k + v] = mute ? 0.0f : gates_[size_t(gate[v])];
    }
}

uint8_t SatansHollow::sound_read(uint16_t addr) {
    switch (addr >> 12) {
    case 0: case 1: case 2: return rom_[kSoundRom + addr];
    case 8: return sound_ram_[addr & 0x3FF];
    case 9: return orders_[addr & 3];
    case 0xA: return (addr & 3) == 1 ? chips_[0].read() : uint8_t(0xFF);
    case 0xB: return (addr & 3) == 1 ? chips_[1].read() : uint8_t(0xFF);
    case 0xE: interrupt_count_ = 0; return 0xFF; // the interrupt was heard
    default: return 0xFF;
    }
}

void SatansHollow::sound_write(uint16_t addr, uint8_t v) {
    switch (addr >> 12) {
    case 8: sound_ram_[addr & 0x3FF] = v; break;
    case 0xA: case 0xB: {
        Ay8910& chip = chips_[size_t((addr >> 12) - 0xA)];
        if ((addr & 3) == 0) chip.select(v);
        if ((addr & 3) == 2) {
            chip.write(v);
            set_gains();
        }
        break;
    }
    case 0xC: answer_ = v; break;
    default: break;
    }
}

void SatansHollow::run_sound_to(int64_t t) {
    while (sound_t_ < t) {
        for (; next_interrupt_ <= sound_t_; next_interrupt_ += kInterruptUnits) interrupt_count_ = (interrupt_count_ + 1) & 0x7F;
        int cycles = interrupt_count_ & 0x40 ? sound_cpu_.interrupt(0xFF) : 0;
        if (!cycles) cycles = sound_cpu_.step();
        sound_t_ += cycles * kSoundUnit;
        for (; next_tick_ <= sound_t_; next_tick_ += kTickUnits) {
            for (size_t k = 0; k < 2; ++k) {
                const Ay8910::Levels l = chips_[k].sample();
                for (size_t v = 0; v < 3; ++v) sum_[3 * k + v] += l[v] * gains_[3 * k + v];
            }
            if (++ticks_ < kTicksPerSample) continue;
            for (float& v : sum_) v /= float(kTicksPerSample);
            samples_.push_back(sum_);
            sum_ = {};
            ticks_ = 0;
        }
    }
}

void SatansHollow::mix_sound(float* out, int frames, int rate) {
    const size_t n = samples_.size();
    if (!n || frames <= 0 || rate <= 0) return;
    constexpr float kGain = 0.165f;
    const double step = double(n) / frames;
    const double slow = 1.0 - std::exp(-2.0 * 3.14159265358979 * 10.0 / rate);
    for (int j = 0; j < frames; ++j) {
        const double at = j * step;
        const size_t k = std::min(size_t(at), n - 1), next = std::min(k + 1, n - 1);
        const float part = float(at - double(k)), gone = float(j) / float(frames);
        std::array<float, 2> side{};
        for (size_t v = 0; v < 6; ++v) {
            const float level = samples_[k][v] + (samples_[next][v] - samples_[k][v]) * part;
            const float place = stereo_ * (places_before_[v] + (places_[v] - places_before_[v]) * gone);
            side[0] += level * (1.0f - place) / 2.0f;
            side[1] += level * (1.0f + place) / 2.0f;
        }
        for (size_t c = 0; c < 2; ++c) {
            bass_[c] += (side[c] - bass_[c]) * slow;
            out[2 * j + int(c)] += float(side[c] - bass_[c]) * kGain;
        }
    }
}

// Each voice's place: where the thing it is the sound of is.
void SatansHollow::place_sounds() {
    places_before_ = places_;
    for (size_t v = 0; v < 6; ++v) {
        const uint8_t sound = known_program_ ? sound_ram_[kVoiceSound + kVoiceStep * v] : uint8_t(0);
        float at = -1.0f;
        switch (sound) {
        case 0x14: case 0x15: // the ship's shot
        case 0x2D:            // its shield
        case 0x4C: at = ship_at_; break; // it blows up
        case 0x1B: case 0x22: at = hit_at_; break; // a demon, Satan
        case 0x3C: case 0x01: at = bomb_at_; break;
        case 0x04: case 0x4E: at = satan_at_; break; // his flames, his spear
        case 0x00: heard_[v] = 0; continue; // silent: it stays there
        default: break;
        }
        const float place = at < 0.0f ? kChipSides[v] : std::clamp(2.0f * at / float(kScreenWidth) - 1.0f, -1.0f, 1.0f);
        if (heard_[v] != sound) places_before_[v] = places_[v] = place; // it begins
        else places_[v] += (place - places_[v]) * 0.25f;
        heard_[v] = sound;
    }
}

// ---------------------------------------------------------------- the picture

void SatansHollow::unpack_pictures() {
    tiles_.resize(512 * 64);
    for (size_t code = 0; code < 512; ++code)
        for (size_t y = 0; y < 8; ++y) {
            const size_t at = kTiles + code * 16 + y * 2;
            const int low = rom_[at] << 8 | rom_[at + 1], high = rom_[at + 0x2000] << 8 | rom_[at + 0x2001];
            for (size_t x = 0; x < 8; ++x) {
                const int shift = int(14 - 2 * x);
                tiles_[code * 64 + y * 8 + x] = uint8_t((high >> shift & 3) << 2 | (low >> shift & 3));
            }
        }
    ShollowTexts::append_tiles(tiles_);
    sprites_.resize(64 * 1024);
    for (size_t code = 0; code < 64; ++code)
        for (size_t y = 0; y < 32; ++y)
            for (size_t x = 0; x < 32; ++x) {
                // Two pixels from each of the four chips in turn.
                const uint8_t two = rom_[kSprites + (x / 2 % 4) * 0x2000 + code * 128 + y * 4 + x / 8];
                sprites_[code * 1024 + y * 32 + x] = x & 1 ? two & 15 : two >> 4;
            }
}

ShollowTexts::Page SatansHollow::page() const {
    ShollowTexts::Page page;
    for (int row = 0; row < ShollowTexts::kRows; ++row)
        for (int column = 0; column < ShollowTexts::kColumns; ++column) {
            const size_t at = size_t((ShollowTexts::kColumns - 1 - column) * 32 + row) * 2;
            page[size_t(row * ShollowTexts::kColumns + column)] = uint32_t(video_[at] | video_[at + 1] << 8);
        }
    if (known_program_ && (text_language_ != kGameEnglish || !start_key_.empty())) ShollowTexts::translate(page, text_language_, start_text_);
    return page;
}

void SatansHollow::set_text_language(int lang) {
    if (lang == text_language_ && !start_text_.empty()) return;
    Board::set_text_language(lang);
    start_text_ = GorfTexts::start_text(lang, start_key_.empty() ? "START" : start_key_);
    draw();
}

void SatansHollow::set_start_key(const std::string& name) {
    if (name.empty() || name == start_key_) return;
    start_key_ = name;
    start_text_ = GorfTexts::start_text(text_language_, start_key_);
    draw();
}

void SatansHollow::draw_background(std::vector<uint8_t>& colours, std::vector<uint8_t>& banks) const {
    const ShollowTexts::Page shown = page();
    for (int row = 0; row < 30; ++row)
        for (int column = 0; column < 32; ++column) {
            const uint32_t data = shown[size_t(column * ShollowTexts::kColumns + ShollowTexts::kColumns - 1 - row)];
            const uint8_t* tile = &tiles_[size_t(ShollowTexts::code(data)) * 64];
            const int flip_x = data & 0x200 ? 7 : 0, flip_y = data & 0x400 ? 7 : 0;
            const uint8_t colour = uint8_t((data >> 11 & 3) << 4), bank = uint8_t((data >> 14 & 3) << 4);
            for (int y = 0; y < 16; ++y) {
                const size_t line = size_t(row * 16 + y) * kBeamWidth + size_t(column) * 16;
                for (int x = 0; x < 16; ++x) {
                    colours[line + size_t(x)] = colour | tile[(y / 2 ^ flip_y) * 8 + (x / 2 ^ flip_x)];
                    banks[line + size_t(x)] = bank;
                }
            }
        }
    if (turned_over()) {
        std::reverse(colours.begin(), colours.end());
        std::reverse(banks.begin(), banks.end());
    }
}

void SatansHollow::background(std::vector<uint8_t>& colours, std::vector<uint8_t>& banks) const {
    std::vector<uint8_t> beam(picture_.size()), beam_banks(picture_.size());
    draw_background(beam, beam_banks);
    colours.resize(beam.size());
    banks.resize(beam.size());
    for (int y = 0; y < kScreenHeight; ++y)
        for (int x = 0; x < kScreenWidth; ++x) {
            const size_t to = size_t(y) * kScreenWidth + size_t(x), from = size_t(kBeamHeight - 1 - x) * kBeamWidth + size_t(y);
            colours[to] = beam[from];
            banks[to] = beam_banks[from];
        }
}

uint8_t SatansHollow::dot_colour(uint8_t dot, int x, int y) const {
    int line = kBeamHeight - 1 - std::clamp(x, 0, kScreenWidth - 1), column = std::clamp(y, 0, kScreenHeight - 1);
    if (turned_over()) {
        line = kBeamHeight - 1 - line;
        column = kBeamWidth - 1 - column;
    }
    return uint8_t((video_[size_t(line / 16 * 32 + column / 16) * 2 + 1] >> 6) << 4 | (dot & 15));
}

SatansHollow::Sprite SatansHollow::sprite(int slot) const {
    const uint8_t* s = &sprite_ram_[size_t(slot) * 4];
    return {s[1], s[0] * 2 - kSpriteSize, (s[2] - 4) * 2};
}

SatansHollow::Thing SatansHollow::thing(uint8_t code) {
    const int c = code & 0x3F;
    if (c == 0) return Thing::None;
    if (c == 0x18 || (c >= 0x20 && c <= 0x27)) return Thing::Demon;
    if (c == 0x0F || c == 0x37 || (c >= 0x39 && c <= 0x3E)) return Thing::RedDemon;
    if (c >= 0x19 && c <= 0x1C) return Thing::Blast;
    if (c == 0x0D || c == 0x0E) return Thing::Shot;
    if (c == 0x0C) return Thing::Bomb;
    if (c == 0x0A) return Thing::Egg;
    if (c == 0x28) return Thing::Spear;
    if (c == 0x09 || c == 0x2E || c == 0x10) return Thing::Satan;
    if (c == 0x1D || c == 0x1E || c == 0x1F || c == 0x29) return Thing::Flame;
    if (c >= 0x2A && c <= 0x2C) return Thing::Shield;
    if (c >= 0x01 && c <= 0x06) return Thing::Ship;
    if (c == 0x2F || c == 0x30 || c == 0x31) return Thing::Debris;
    if (c == 0x32 || c == 0x33 || c == 0x34 || c == 0x36 || c == 0x3F) return Thing::Points;
    return Thing::Other;
}

void SatansHollow::draw() {
    const bool turned = turned_over();
    // A sprite's pixel is put together with those under it, and takes its
    // sixteen colours from the tile it is over.
    std::vector<uint8_t>& banks = banks_;
    draw_background(picture_, banks);
    for (size_t s = 0; s < sprite_ram_.size(); s += 4) {
        const uint8_t code = sprite_ram_[s + 1];
        const uint8_t* sprite = &sprites_[size_t(code & 0x3F) * 1024];
        int flip_x = code & 0x40 ? 31 : 0, flip_y = code & 0x80 ? 31 : 0;
        int left = (sprite_ram_[s + 2] - 4) * 2, top = (240 - sprite_ram_[s]) * 2;
        if (turned) {
            flip_x ^= 31;
            flip_y ^= 31;
            left = 466 - left;
            top = 450 - top;
        }
        for (int y = 0; y < 32; ++y) {
            const int line = (top + y) & 0x1FF;
            if (line >= kBeamHeight) continue;
            for (int x = 0; x < 32; ++x) {
                const size_t at = size_t(line) * kBeamWidth + size_t((left + x) & 0x1FF);
                const uint8_t v = banks[at] |= sprite[(y ^ flip_y) * 32 + (x ^ flip_x)];
                if (v & 7) picture_[at] = v;
            }
        }
    }
}

std::array<uint32_t, 64> SatansHollow::palette() const {
    std::array<uint32_t, 64> rgb{};
    auto full = [](int v) { return uint32_t((v & 7) << 5 | (v & 7) << 2 | (v & 7) >> 1); };
    for (size_t k = 0; k < rgb.size(); ++k) rgb[k] = full(colours_[k] >> 6) << 16 | full(colours_[k]) << 8 | full(colours_[k] >> 3);
    return rgb;
}

void SatansHollow::render_rgb(uint32_t* out) const {
    const std::array<uint32_t, 64> rgb = palette();
    for (int y = 0; y < kScreenHeight; ++y)
        for (int x = 0; x < kScreenWidth; ++x)
            out[size_t(y) * kScreenWidth + size_t(x)] = rgb[picture_[size_t(kBeamHeight - 1 - x) * kBeamWidth + size_t(y)]];
}

// ---------------------------------------------------------------- the frame

void SatansHollow::run_frame() {
    samples_.clear();
    events_ = {};
    if (++idle_frames_ > kWatchdogFrames) { // the program is lost: the board starts it again
        idle_frames_ = 0;
        ctc_.reset();
        cpu_.reset();
        control_ = 0;
    }
    // The CTC counts the halves of the picture, and the whole ones.
    for (int k = 2; k < (frames_ & 1 ? 3 : 4); ++k) {
        ctc_.trigger(k, true, now_);
        ctc_.trigger(k, false, now_);
    }
    while (t_ < kFrameUnits) {
        ctc_.run_to(now_);
        int cycles = ctc_.irq() && cpu_.iff1 && !cpu_.ei_delay ? cpu_.interrupt(ctc_.acknowledge()) : 0;
        if (!cycles) {
            const bool reti = peek(cpu_.pc) == 0xED && peek(uint16_t(cpu_.pc + 1)) == 0x4D;
            if (known_program_) listen();
            cycles = cpu_.step();
            if (reti) ctc_.reti();
        }
        now_ += cycles;
        t_ += cycles * kMainUnit;
    }
    run_sound_to(kFrameUnits);
    t_ -= kFrameUnits;
    sound_t_ -= kFrameUnits;
    next_tick_ -= kFrameUnits;
    next_interrupt_ -= kFrameUnits;
    draw();
    ++frames_;
    look();
    watch();
    place_sounds();
}

// ---------------------------------------------------------------- the game's memory

bool SatansHollow::game_running() const { return booted_ && peek(kPlaying) != 0 && peek(kAttract) == 0; }
int SatansHollow::credits() const { return booted_ ? peek(kCredits) : 0; }
int SatansHollow::players() const { return peek(kPlayers) == 2 ? 2 : 1; }
int SatansHollow::current_player() const { return peek(kPlayerUp) & 1; }
int SatansHollow::lives() const { return game_running() ? peek(kReserve) + (peek(kShip) != 0) : 0; }
int SatansHollow::flags() const { return peek(kFlags) | peek(kFlags + 1) << 8; }
int SatansHollow::barrels() const { return std::min(peek(kBarrels) + 1, 3); }

SatansHollow::Scene SatansHollow::scene() const {
    if (!game_running()) return Scene::None;
    const uint8_t s = peek(kScene);
    return s == 5 ? Scene::Land : s == 3 ? Scene::Satan : s == 1 || s == 2 ? Scene::Demons : Scene::None;
}

int SatansHollow::score(int player) const {
    int v = 0;
    for (int k = 0; k < kDigits; ++k) v = v * 10 + std::min<int>(peek(uint16_t(kScores + (player ? kDigits : 0) + k)), 9);
    return booted_ ? v : 0;
}

int SatansHollow::high_score() const {
    int v = 0;
    for (int k = 0; k < kDigits; ++k) v = v * 10 + std::min<int>(peek(uint16_t(kHighScore + k)), 9);
    return booted_ ? v : 0;
}

void SatansHollow::set_high_score(int score) {
    score = std::clamp(score, 0, kInfo.max_score);
    if (!booted_ || score == high_score()) return;
    for (int k = kDigits - 1; k >= 0; --k, score /= 10) poke(uint16_t(kHighScore + k), uint8_t(score % 10));
    poke(kReprint, 0x80);
}

void SatansHollow::set_score_list(const std::vector<ScoreEntry>& list) {
    // Shown in the attract mode; a game under way keeps the ranking it began with.
    if (!booted_ || peek(kPlaying) || peek(kHeld)) return;
    std::vector<ScoreEntry> all = list;
    for (int k = 0; k < kNamed; ++k) all.push_back({std::string(kFactoryNames + 2 * k, 2), kFactoryScore});
    std::stable_sort(all.begin(), all.end(), [](const ScoreEntry& a, const ScoreEntry& b) { return a.score > b.score; });
    for (int k = 0; k < kRanked; ++k) {
        int v = size_t(k) < all.size() ? std::clamp(all[size_t(k)].score, 0, kInfo.max_score) : 0;
        for (int d = 2; d >= 0; --d, v /= 100) poke(uint16_t(kRanking + 3 * k + d), uint8_t(v / 10 % 10 << 4 | v % 10));
    }
    for (int k = 0; k < 2 * kNamed; ++k) {
        const std::string& name = all[size_t(k / 2)].initials;
        const char c = size_t(k % 2) < name.size() ? name[size_t(k % 2)] : ' ';
        poke(uint16_t(kInitials + k), uint8_t(c >= 'A' && c <= 'Z' ? c : ' '));
    }
}

// Before each instruction of the main program.
void SatansHollow::listen() {
    if (cpu_.pc == kAddScore) {
        const uint16_t from = uint16_t(peek(cpu_.sp) | peek(uint16_t(cpu_.sp + 1)) << 8);
        if (!game_running()) return;
        if (from == kDemonHit) ++events_.demons;
        else if (from == kSatanHit || from == kLandHit) ++events_.satans;
    } else if (cpu_.pc == kAskInitials) {
        cpu_.a = 0xFF; // the application asks for the initials, and keeps them
    }
}

// Both ports set to put out, then the first order carried out: silence, until a coin.
bool SatansHollow::sound_ready() const { return (chips_[1].registers()[7] & 0x80) && (chips_[1].registers()[15] & 0x80); }

SatansHollow::Seen SatansHollow::now_seen() const {
    return {true, current_player(), peek(kReserve), flags(), peek(kBeaten), peek(kShip), peek(kScene)};
}

// Where the things that are heard are, in the picture.
void SatansHollow::look() {
    for (int k = 0; k < kSlots; ++k) {
        const Sprite now = sprite(k), before = looked_[size_t(k)];
        looked_[size_t(k)] = now;
        const Thing what = now.shown() ? thing(now.code) : Thing::None;
        const float at = float(now.x) + kSpriteSize / 2.0f;
        const bool begins = !before.shown() || thing(before.code) != what;
        if (k == kShipSlot) {
            if (what != Thing::None) ship_at_ = at;
        } else if (what == Thing::Blast) {
            if (begins) hit_at_ = at;
        } else if (what == Thing::Bomb || what == Thing::Egg) {
            if (begins) bomb_at_ = at;
        } else if (what == Thing::Satan) {
            satan_at_ = at;
        } else if (what == Thing::Shot) {
            events_.shot |= begins || now.y > before.y + kSpriteSize; // they only go up
        }
    }
}

void SatansHollow::watch() {
    // The program first tests its memory, then writes the operator's settings.
    // The sound board takes longer, and is first told to be silent: a coin
    // before that would leave the whole game so.
    if (!booted_)
        booted_ = peek(kPlaying) == 0 && peek(kCreditPrice) - 1u < 9 && peek(kShipsEach) - 1u < 9 && peek(kHighScore) < 10 &&
                  peek(kRanking) != 0xFF && sound_ready();
    if (!game_running()) {
        seen_ = {};
        events_ = {};
        return;
    }
    const Seen now = now_seen();
    if (seen_.valid && now.player == seen_.player) {
        events_.death = now.ship == 1 && seen_.ship != 1;
        events_.last_life = events_.death && now.reserve == 0;
        events_.extra_life = now.reserve > seen_.reserve;
        events_.flag = now.flags == seen_.flags + 1;
        events_.crossed = now.scene == 5 && seen_.scene != 5;
        events_.castle = now.beaten > seen_.beaten;
    }
    seen_ = now;
}

// ---------------------------------------------------------------- state

namespace {

struct Saver {
    std::vector<uint8_t>& out;
    template <class T> void number(T& v, int bytes) {
        for (int k = 0; k < bytes; ++k) out.push_back(uint8_t(uint64_t(v) >> (8 * k)));
    }
    template <class T> void part(T& v) { v.save(out); }
};

struct Loader { // the size was checked before
    const uint8_t* p;
    bool ok = true;
    template <class T> void number(T& v, int bytes) {
        uint64_t x = 0;
        for (int k = 0; k < bytes; ++k) x |= uint64_t(*p++) << (8 * k);
        v = T(x);
    }
    template <class T> void part(T& v) {
        ok = v.load(p, T::kStateSize) && ok;
        p += T::kStateSize;
    }
};

} // namespace

template <class Ar> void SatansHollow::visit(Ar& ar) {
    ar.part(cpu_);
    ar.part(sound_cpu_);
    ctc_.visit(ar);
    for (Ay8910& c : chips_) ar.part(c);
    for (uint8_t& v : ram_) ar.number(v, 1);
    for (uint8_t& v : sprite_ram_) ar.number(v, 1);
    for (uint8_t& v : video_) ar.number(v, 1);
    for (uint16_t& v : colours_) ar.number(v, 2);
    for (uint8_t& v : sound_ram_) ar.number(v, 1);
    for (uint8_t& v : orders_) ar.number(v, 1);
    ar.number(answer_, 1);
    ar.number(control_, 1);
    ar.number(idle_frames_, 1);
    ar.number(interrupt_count_, 1);
    ar.number(ticks_, 1);
    ar.number(now_, 8);
    ar.number(t_, 8);
    ar.number(sound_t_, 8);
    ar.number(next_tick_, 8);
    ar.number(next_interrupt_, 8);
    ar.number(frames_, 8);
    ar.number(booted_, 1);
}

bool SatansHollow::possible() const {
    constexpr int64_t kLong = 64 * kSoundUnit; // more than any instruction
    auto within = [](int64_t v, int64_t most) { return v >= 0 && v <= most; };
    return now_ >= 0 && within(t_, kLong) && within(sound_t_, kLong) && within(next_tick_, kLong + kTickUnits) &&
           within(next_interrupt_, kLong + kInterruptUnits) && interrupt_count_ < 0x80 && ticks_ < kTicksPerSample && ctc_.possible(now_);
}

std::vector<uint8_t> SatansHollow::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0x1A00);
    Saver s{out};
    s.number(kStateMagic, 4);
    const_cast<SatansHollow*>(this)->visit(s); // reads only
    return out;
}

bool SatansHollow::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const SatansHollow*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool SatansHollow::load_state(const std::vector<uint8_t>& data) {
    // The board now is kept, and put back when the state given is damaged.
    const std::vector<uint8_t> before = save_state();
    if (data.size() != before.size()) return false;
    auto take = [&](const std::vector<uint8_t>& from) {
        Loader l{from.data()};
        uint32_t magic = 0;
        l.number(magic, 4);
        if (magic != kStateMagic) return false;
        visit(l);
        return l.ok && possible();
    };
    if (!take(data)) {
        take(before);
        return false;
    }
    set_gains();
    sum_ = {};
    samples_.clear();
    draw();
    // What was there before is not news.
    for (int k = 0; k < kSlots; ++k) looked_[size_t(k)] = sprite(k);
    heard_ = {};
    seen_ = game_running() ? now_seen() : Seen{};
    events_ = {};
    return true;
}

} // namespace ae
