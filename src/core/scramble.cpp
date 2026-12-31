#include "core/scramble.h"

#include <algorithm>
#include <functional>
#include <cmath>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME: the French bootleg by
// Karateco, Konami's, and Stern's for North America. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using S = Scramble;
    static const std::vector<RomSet> sets = {
        {"scramblebf",
         {
             {"scf1.2d", S::kProgram + 0x0000, 0x800, "1e4db9ee891711e880273241e74e932b0f4e3a0b"},
             {"scf2.2e", S::kProgram + 0x0800, 0x800, "faaa2e5735075090548217b80b736b2eebf21dff"},
             {"scns3.2f", S::kProgram + 0x1000, 0x800, "29b6cf6b93220414eb58cddeba591dc8813c4935"},
             {"scns4.2h", S::kProgram + 0x1800, 0x800, "125e713a58cc5f2c1e38f67dad29f8c985ce5a8b"},
             {"scns5.2j", S::kProgram + 0x2000, 0x800, "7e0605b461ace534f8f91028bb82968ecd907ca1"},
             {"scns6.2l", S::kProgram + 0x2800, 0x800, "c8456dd8a012353a023a2d3fa5d508e49c36ace8"},
             {"scns7.2m", S::kProgram + 0x3000, 0x800, "c57061db5984b472039356bf84a050b5b66e3813"},
             {"scns8.2p", S::kProgram + 0x3800, 0x800, "b0da201bf05c63031cdbe9f7059e3c710557f33d"},
             {"ot1ns.5c", S::kSoundRom + 0x0000, 0x800, "f28e5ead496e70beaada24775aa58bd5d75f2d25"},
             {"ot2.5d", S::kSoundRom + 0x0800, 0x800, "8558b4eff5d7e63029b325edef9914feda5834c3"},
             {"ot3.5e", S::kSoundRom + 0x1000, 0x800, "1f976d8595706730e29f93027e7ab4620075c078"},
             {"c2.5f", S::kGfx + 0x0000, 0x800, "a8b1ad19a95a9d35050a2ab7194cc96fc5afcdc9"},
             {"c1.5h", S::kGfx + 0x0800, 0x800, "69844e48bb4d372cac7ae83c953df573c7ecbb7f"},
             {"c01s.6e", S::kColours + 0x0000, 0x20, "a25083c3e36d28afdefe4af6e6d4f3155e303625"},
         }},
        {"scramble",
         {
             {"s1.2d", S::kProgram + 0x0000, 0x800, "1dcb375987fe21e0483c27d485c405de53848d61"},
             {"s2.2e", S::kProgram + 0x0800, 0x800, "240877576045fddcc9ff01d97dc78139454ac4f1"},
             {"s3.2f", S::kProgram + 0x1000, 0x800, "a84d191c7be8700f630a83ddad798be9e83b5d55"},
             {"s4.2h", S::kProgram + 0x1800, 0x800, "5d155808c19dcf2e14aa8e29c0ee41a6d3d3c43a"},
             {"s5.2j", S::kProgram + 0x2000, 0x800, "9cb5861c61e4783e5fbaa3869d51195f127b1129"},
             {"s6.2l", S::kProgram + 0x2800, 0x800, "67c0fa81729370631647b5d78bb5a61433facd7f"},
             {"s7.2m", S::kProgram + 0x3000, 0x800, "05a6fe3010c2136284ca76352dac147797c79778"},
             {"s8.2p", S::kProgram + 0x3800, 0x800, "e3b09141cee26857d626412e9d1a0e759469b97a"},
             {"ot1.5c", S::kSoundRom + 0x0000, 0x800, "8ed78487d76fd0a917ab7b258937a46e2cd9800c"},
             {"ot2.5d", S::kSoundRom + 0x0800, 0x800, "8558b4eff5d7e63029b325edef9914feda5834c3"},
             {"ot3.5e", S::kSoundRom + 0x1000, 0x800, "1f976d8595706730e29f93027e7ab4620075c078"},
             {"c2.5f", S::kGfx + 0x0000, 0x800, "a8b1ad19a95a9d35050a2ab7194cc96fc5afcdc9"},
             {"c1.5h", S::kGfx + 0x0800, 0x800, "69844e48bb4d372cac7ae83c953df573c7ecbb7f"},
             {"c01s.6e", S::kColours + 0x0000, 0x20, "a25083c3e36d28afdefe4af6e6d4f3155e303625"},
         }},
        {"scrambles",
         {
             {"2d", S::kProgram + 0x0000, 0x800, "5422df979e82bcc73df49f50515fe76c126c037b"},
             {"2e", S::kProgram + 0x0800, 0x800, "a8ee9ddfadf5e9accedfaf81da757a88a2e55a0a"},
             {"2f", S::kProgram + 0x1000, 0x800, "3eae2b3e4596505a8afb5c5cfb108e823c2c4319"},
             {"2h", S::kProgram + 0x1800, 0x800, "170f9e92f0a3bee04407be27210b4fa825367688"},
             {"2j", S::kProgram + 0x2000, 0x800, "e426ef6a7444a39a34d59799973b07d11b89f372"},
             {"2l", S::kProgram + 0x2800, 0x800, "174df3f281068c767344f751daace646360e26d6"},
             {"2m", S::kProgram + 0x3000, 0x800, "a2f3380982d93a022f46756f974fd16c4cd617de"},
             {"2p", S::kProgram + 0x3800, 0x800, "f3a9c4d1d91836476fcad87ea0d243dde7171e0a"},
             {"ot1.5c", S::kSoundRom + 0x0000, 0x800, "8ed78487d76fd0a917ab7b258937a46e2cd9800c"},
             {"ot2.5d", S::kSoundRom + 0x0800, 0x800, "8558b4eff5d7e63029b325edef9914feda5834c3"},
             {"ot3.5e", S::kSoundRom + 0x1000, 0x800, "1f976d8595706730e29f93027e7ab4620075c078"},
             {"5f", S::kGfx + 0x0000, 0x800, "d64134089bebd995b3a1a089411e180c8c29f32d"},
             {"5h", S::kGfx + 0x0800, 0x800, "81b44eb1ce43cebde87f0a41ade2e7eb291af78d"},
             {"c01s.6e", S::kColours + 0x0000, 0x20, "a25083c3e36d28afdefe4af6e6d4f3155e303625"},
         }},
        {"scrambles2",
         {
             {"2d", S::kProgram + 0x0000, 0x800, "b32f709069d2484275c88482f865f2758865729e"},
             {"2e", S::kProgram + 0x0800, 0x800, "ecb4c245bdceedd1151707b05c2036941302776b"},
             {"2f", S::kProgram + 0x1000, 0x800, "21b8cdbeebedd9436e88037fb3a01ae9ef7cd4d1"},
             {"2h", S::kProgram + 0x1800, 0x800, "5d155808c19dcf2e14aa8e29c0ee41a6d3d3c43a"},
             {"2j", S::kProgram + 0x2000, 0x800, "9001d969334c5791a9157e2b3558ab5cbb27714d"},
             {"2l", S::kProgram + 0x2800, 0x800, "5581ba9894ea9f0067466ef5c7ff99bff92581da"},
             {"2m", S::kProgram + 0x3000, 0x800, "b0983f39929183bafddaf5703fc613dcc9a31b63"},
             {"2p", S::kProgram + 0x3800, 0x800, "cc9ed40257a0f6001bb7e8722ce6ff909e1f0b4b"},
             {"ot1.5c", S::kSoundRom + 0x0000, 0x800, "8ed78487d76fd0a917ab7b258937a46e2cd9800c"},
             {"ot2.5d", S::kSoundRom + 0x0800, 0x800, "8558b4eff5d7e63029b325edef9914feda5834c3"},
             {"ot3.5e", S::kSoundRom + 0x1000, 0x800, "1f976d8595706730e29f93027e7ab4620075c078"},
             {"5f", S::kGfx + 0x0000, 0x800, "d64134089bebd995b3a1a089411e180c8c29f32d"},
             {"5h", S::kGfx + 0x0800, 0x800, "81b44eb1ce43cebde87f0a41ade2e7eb291af78d"},
             {"c01s.6e", S::kColours + 0x0000, 0x20, "a25083c3e36d28afdefe4af6e6d4f3155e303625"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x314D4353; // "SCM1"
constexpr int kWatchdogFrames = 8;

// The game's memory, laid out as Galaxian's.
constexpr uint16_t kCredits = 0x4002;
constexpr uint16_t kState = 0x4005;      // 0 it starts, 1 attract, 2 credits in, 3 player 1 plays, 4 player 2
constexpr uint16_t kPlayerUp = 0x400D;
constexpr uint16_t kTwoPlayers = 0x400E;
constexpr uint16_t kScore1 = 0x40A2, kScore2 = 0x40A5, kHighScore = 0x40A8; // two digits a byte, the last ones first
constexpr uint16_t kShips = 0x4108; // left, without the one that flies
constexpr uint16_t kStep = 0x400A;   // where the player's turn is: 5 the ship flies, 8 the base is destroyed
constexpr uint16_t kBases = 0x4100, kBonusGiven = 0x4107, kSector = 0x411E, kBlownUp = 0x4381;
constexpr uint16_t kRanking = 0x4200; // ten scores
// The things of the game, 32 bytes each: byte 0 it is there, 1 it blows up, 3 and 4 its
// middle down the picture and from its right, 12h its drawing, 16h its colours, 17h (on
// the ground) what it is, 18h and 19h (there too) where its tiles are.
constexpr uint16_t kTargets = 0x4280, kShip = 0x4380, kBombs = 0x43C0, kFlyers = 0x4400, kThing = 0x20;
constexpr int kTargetCount = 8, kBombCount = 2, kFlyerCount = 4;
// Letters among the tiles; the figures are 0 to 9.
constexpr uint8_t kBlank = 0x10, kLetterC = 0x13, kLetterP = 0x20;
constexpr uint8_t kShotSound = 0x06, kBombSound = 0x20; // asked of the sound board
constexpr uint8_t kFlying = 5, kTurnEnds = 7, kVictory = 8, kGameOver = 9;
constexpr uint16_t kSavedShips = 0x4148, kSavedNext = 0x40; // each player's, while the other one plays
// The program leaves its small jobs in a ring of pairs: job 3 adds the points
// of a list (1: a rocket on the ground, 3: a fuel tank, 12: the time flown, 13: a base).
constexpr uint16_t kJobs = 0x40C0, kJobsEnd = 0x4100;
constexpr uint8_t kAddPoints = 3, kFuelPoints = 3, kTimePoints = 12, kBasePoints = 13;

constexpr uint32_t kSky = 0x000056;    // a resistor of 390 ohms on the blue

// The stars' blinking is clocked by a 555 (100 k, 10 k, 10 uF).
constexpr double kBlinkSeconds = 0.693 * 120000.0 * 10e-6;

// Colour of a palette PROM byte: three resistor weighted bits for red and
// green (1 k, 470, 220 ohms), two for blue (470, 220), scaled so that all
// bits give full brightness.
uint32_t prom_colour(uint8_t v) {
    constexpr std::array<double, 3> kWeights = {1.0 / 1000, 1.0 / 470, 1.0 / 220};
    auto level = [&](int bits, size_t first) {
        double sum = 0, total = 0;
        for (size_t k = first; k < kWeights.size(); ++k, bits >>= 1) {
            total += kWeights[k];
            if (bits & 1) sum += kWeights[k];
        }
        return uint32_t(std::lround(255.0 * sum / total));
    };
    return level(v, 0) << 16 | level(v >> 3, 0) << 8 | level(v >> 6, 1);
}

// The star generator: a 17-bit shift register clocked twice per pixel. A star
// shows (0x80) where its top 8 bits are set and its lowest bit clear; the 6
// bits under the top 8 give its colour. Here it starts again with each line's
// number, so the stars stay in place.
constexpr uint32_t kStarPeriod = (1u << 17) - 1;

const std::vector<uint8_t>& star_table() {
    static const std::vector<uint8_t> table = [] {
        std::vector<uint8_t> v(kStarPeriod);
        uint32_t s = 0;
        for (uint8_t& star : v) {
            star = uint8_t(((~s & 0x1F8) >> 3) | ((s & 0x1FE01) == 0x1FE00 ? 0x80 : 0));
            s = s >> 1 | ((s >> 12 ^ ~s) & 1) << 16;
        }
        return v;
    }();
    return table;
}

uint32_t star_colour(int c) {
    static constexpr std::array<uint32_t, 4> kLevel = {0, 194, 214, 255}; // 150 ohms, 100 ohms, both
    auto level = [&](int two) { return kLevel[size_t((two >> 1 & 1) | (two << 1 & 2))]; };
    return level(c >> 4) << 16 | level(c >> 2) << 8 | level(c);
}

} // namespace

const GameInfo Scramble::kInfo = [] {
    GameInfo g{"scramble", "Scramble", "Konami", 1981, 1, kScreenWidth, kScreenHeight, kRefreshHz, true, 2, 999990};
    g.eight_way = true;
    return g;
}();

Scramble::Scramble()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [](uint16_t) { return uint8_t(0xFF); },
          [](uint16_t, uint8_t) {},
      }),
      picture_(size_t(kBeamWidth) * kBeamHeight, 0) {
    sound_.set_cycle_units(kSoundUnit);
    load_image({});
}

RomLoadResult Scramble::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Scramble::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    sound_.load_rom(&rom_[kSoundRom]);
    // Two bit planes, the high one first. A tile is 8 bytes, a byte a line; a
    // sprite is four of them: left then right, the top before the bottom.
    auto dot = [&](size_t byte, size_t x) {
        const int bit = 7 - int(x);
        return uint8_t((rom_[kGfx + byte] >> bit & 1) << 1 | (rom_[kGfx + 0x800 + byte] >> bit & 1));
    };
    tiles_.resize(256 * 64);
    for (size_t k = 0; k < tiles_.size(); ++k) tiles_[k] = dot(k / 8, k % 8);
    ScrambleTexts::append_tiles(tiles_);
    texts_.read_program(std::span(rom_).first(kSoundRom));
    sprites_.resize(64 * 256);
    for (size_t code = 0; code < 64; ++code)
        for (size_t y = 0; y < 16; ++y)
            for (size_t x = 0; x < 16; ++x)
                sprites_[code * 256 + y * 16 + x] = dot(code * 32 + (y / 8) * 16 + (x / 8) * 8 + y % 8, x % 8);
    for (size_t k = 0; k < palette_.size(); ++k) palette_[k] = prom_colour(rom_[kColours + k]);
    reset();
}

void Scramble::reset() {
    cpu_.reset();
    sound_.reset();
    controls_.reset();
    link_.reset();
    ram_.fill(0);
    video_.fill(0);
    stale_rows_ = ~0u;
    show_texts();
    obj_.fill(0);
    nmi_on_ = sky_on_ = stars_on_ = false;
    asked_ = 0;
    answer_ = 0;
    idle_frames_ = 0;
    cycles_ = 0;
    next_line_ = kFirstLine;
    std::fill(picture_.begin(), picture_.end(), 0u);
    frames_ = 0;
    booted_ = false;
    blasts_.clear();
    alive_ = blown_ = 0;
    places_ = places_before_ = {};
    heard_ = {};
    listed_.clear();
}

// ---------------------------------------------------------------- the processor's memory

uint8_t Scramble::peek(uint16_t addr) const {
    if (addr < 0x4000) return rom_[addr];
    if (addr < 0x4800) return ram_[addr & 0x7FF];
    if (addr < 0x5000) return video_[addr & 0x3FF];
    if (addr < 0x5800) return obj_[addr & 0xFF];
    return 0xFF;
}

void Scramble::poke(uint16_t addr, uint8_t v) {
    if (addr < 0x4000 || addr >= 0x5800) return;
    if (addr < 0x4800) ram_[addr & 0x7FF] = v;
    else if (addr < 0x5000) {
        video_[addr & 0x3FF] = v;
        stale_rows_ |= 1u << (addr & 31);
    }
    else obj_[addr & 0xFF] = v;
}

uint8_t Scramble::read(uint16_t addr) {
    if (addr >= 0x8000) { // both 8255 can answer at once
        uint8_t v = 0xFF;
        if (addr & 0x100) v &= controls_.read(addr & 3, pins(addr & 3));
        if (addr & 0x200) v &= link_.read(addr & 3, (addr & 3) == 2 ? answer_ : uint8_t(0xFF));
        return v;
    }
    if ((addr & 0xF800) == 0x7000) idle_frames_ = 0;
    return peek(addr);
}

void Scramble::write(uint16_t addr, uint8_t v) {
    if (addr >= 0x8000) {
        if (addr & 0x100) controls_.write(addr & 3, v);
        if (addr & 0x200) {
            sound_.run_to(cycles_ * kMainUnit);
            link_.write(addr & 3, v);
            if ((addr & 3) == 0 && v == kShotSound && game_running()) events_.shot = true;
            sound_orders();
            if ((addr & 3) >= 2) protect(link_.c());
        }
        return;
    }
    if (addr >= 0x4800 && addr < 0x7000) draw_to(cycles_ / kCyclesPerLine - (kLines - 240)); // the beam has gone this far
    if ((addr & 0xF800) != 0x6800) {
        if (addr < 0x4800) watch(addr, v);
        poke(addr, v);
        return;
    }
    switch (addr & 7) {
    case 1: nmi_on_ = v & 1; break;
    case 3: sky_on_ = v & 1; break;
    case 4: stars_on_ = v & 1; break;
    default: break; // the coin counter; 6 and 7 turn the picture over for a table
    }
}

void Scramble::sound_orders() {
    sound_.order(link_.a());
    sound_.control(link_.b());
}

// The chip at 6J: it gives four bits back, from the last three it was given.
void Scramble::protect(uint8_t v) {
    asked_ = uint16_t(asked_ << 4 | (v & 15));
    const int first = asked_ >> 8 & 15, second = asked_ >> 4 & 15;
    switch (asked_ & 15) {
    case 0x6: answer_ ^= 0x80; break;
    case 0x9: answer_ = uint8_t(std::min(first + 1, 15) << 4); break;
    case 0xA: answer_ = 0; break;
    case 0xB: answer_ = uint8_t(std::max(second - first, 0) << 4); break;
    case 0xF: answer_ = uint8_t(std::max(first - second, 0) << 4); break;
    default: break;
    }
}

// What the players hold, and the operator's switches: 3 ships, one coin one
// credit, an upright cabinet, where both players have the same controls.
uint8_t Scramble::pins(int port) const {
    const Inputs& in = inputs;
    int held = 0; // 0 on the board
    switch (port) {
    case 0:
        held = (in.p1_button2 || in.p2_button2 ? 0x02 : 0) | (in.p1_fire || in.p2_fire ? 0x08 : 0) |
               (in.p1_right || in.p2_right ? 0x10 : 0) | (in.p1_left || in.p2_left ? 0x20 : 0) | (in.coin ? 0x80 : 0);
        break;
    case 1: held = 0x03 | (in.start2 ? 0x40 : 0) | (in.start1 ? 0x80 : 0); break;
    case 2:
        held = 0x0E | (in.p1_up || in.p2_up ? 0x10 : 0) | (in.p1_down || in.p2_down ? 0x40 : 0);
        if (answer_ & 0x80) held |= 0xA0; // the protection again
        break;
    default: break;
    }
    return uint8_t(~held);
}

// ---------------------------------------------------------------- the picture

// (Its first tick comes as the board is switched on.)
int Scramble::blink() const { return (int(double(frames_) / kRefreshHz / kBlinkSeconds) + 1) & 3; }

void Scramble::draw_sky(int line, uint32_t* to) const {
    std::fill(to, to + kBeamWidth, sky_on_ ? kSky : 0u);
    const int look = blink();
    if (!stars_on_ || (look == 2 && !(line & 2))) return;
    const int mask = look == 0 ? 0x20 : look == 1 ? 0x08 : 0xFF; // only those with that colour
    const std::vector<uint8_t>& stars = star_table();
    uint32_t at = uint32_t(line) * 512;
    for (int x = 0; x < kBeamWidth; ++x, at += 2) {
        if (!((line ^ (x >> 3)) & 1)) continue;
        for (uint32_t k = 0; k < 2; ++k) {
            const uint8_t s = stars[(at + k) % kStarPeriod];
            if ((s & 0x80) && (s & mask)) to[x] = star_colour(s & 0x3F);
        }
    }
}

// The last column (the bottom of the picture) only has "CREDIT" until a game begins.
int Scramble::rows_shown() const { return hide_credit_text && booted_ && peek(kState) < 3 ? 31 : 32; }

// What the rows written since the last time show.
void Scramble::show_texts() {
    for (int row = 0; stale_rows_; ++row, stale_rows_ >>= 1) {
        if (!(stale_rows_ & 1)) continue;
        ScrambleTexts::Row tiles;
        for (int c = 0; c < ScrambleTexts::kColumns; ++c) tiles[size_t(c)] = row_tile(row, c);
        if (!own_texts_) texts_.translate(row, tiles, text_language_);
        for (int c = 0; c < ScrambleTexts::kColumns; ++c) shown_[size_t(31 - c) * 32 + size_t(row)] = tiles[size_t(c)];
    }
}

// The picture follows at once, even in a paused game.
void Scramble::texts_changed() {
    ++texts_version_;
    stale_rows_ = ~0u;
    next_line_ = kFirstLine;
    draw_to(kLines);
}

void Scramble::set_text_language(int lang) {
    if (lang == text_language_) return;
    Board::set_text_language(lang);
    texts_changed();
}

void Scramble::set_own_texts(bool own) {
    if (own == own_texts_) return;
    own_texts_ = own;
    texts_changed();
}

void Scramble::draw_line(int line) {
    if (stale_rows_) show_texts();
    uint32_t* to = &picture_[size_t(line - kFirstLine) * kBeamWidth];
    draw_sky(line, to);
    const size_t columns = size_t(rows_shown());
    for (size_t column = 0; column < columns; ++column) {
        const int y = (line + obj_[column * 2]) & 0xFF;
        const uint8_t* dots = &tiles_[size_t(shown_[size_t(y / 8) * 32 + column]) * 64 + size_t(y % 8) * 8];
        const uint32_t* colours = &palette_[size_t(obj_[column * 2 + 1] & 7) * 4];
        for (size_t x = 0; x < 8; ++x)
            if (dots[x]) to[column * 8 + x] = colours[dots[x]];
    }
    // Sprites, the first on top. The first three show one line lower. The 16
    // first pixels of the line are lost, and they come one pixel later than the tiles.
    for (int k = 7; k >= 0; --k) {
        const uint8_t* s = &obj_[0x40 + size_t(k) * 4];
        const int y = line - uint8_t(240 - (s[0] - (k < 3 ? 1 : 0)));
        if (y < 0 || y >= 16) continue;
        const int left = uint8_t(s[3] + 1);
        const uint8_t* dots = &sprites_[size_t(s[1] & 0x3F) * 256 + size_t(s[1] & 0x80 ? 15 - y : y) * 16];
        const uint32_t* colours = &palette_[size_t(s[2] & 7) * 4];
        for (int x = std::max(0, 17 - left); x < 16 && left + x < kBeamWidth; ++x) {
            const uint8_t dot = dots[s[1] & 0x40 ? 15 - x : x];
            if (dot) to[left + x] = colours[dot];
        }
    }
    // Shots: one on a line at most, but the eighth is apart; 2 pixels long.
    int shell = -1, missile = -1;
    for (int k = 0; k < 8; ++k)
        if (uint8_t(obj_[0x61 + size_t(k) * 4] + (k < 3 ? line - 1 : line)) == 0xFF) (k == 7 ? missile : shell) = k;
    for (int k : {shell, missile}) {
        if (k < 0) continue;
        const int right = 255 - obj_[0x63 + size_t(k) * 4] - 4;
        for (int x : {right - 1, right - 2})
            if (x >= 0) to[x] = kShotColour;
    }
}

void Scramble::draw_to(int line) {
    for (; next_line_ <= std::min(line, kFirstLine + kBeamHeight - 1); ++next_line_) draw_line(next_line_);
}

void Scramble::render_rgb(uint32_t* out) const {
    for (int y = 0; y < kScreenHeight; ++y)
        for (int x = 0; x < kScreenWidth; ++x)
            out[size_t(y) * kScreenWidth + size_t(x)] = picture_[size_t(kBeamHeight - 1 - x) * kBeamWidth + size_t(y)];
}

// ---------------------------------------------------------------- the frame

// It begins as the beam leaves the picture: an interrupt runs the game then.
void Scramble::run_frame() {
    events_ = {};
    sound_.begin_frame();
    if (++idle_frames_ > kWatchdogFrames) { // the program is lost: the board starts it again
        idle_frames_ = 0;
        cpu_.reset();
        controls_.reset();
        link_.reset();
        sound_orders();
        nmi_on_ = false;
    }
    next_line_ = kFirstLine;
    if (nmi_on_) cycles_ += cpu_.nmi();
    while (cycles_ < kCyclesPerFrame) cycles_ += cpu_.step();
    cycles_ -= kCyclesPerFrame;
    draw_to(kLines);
    show_texts(); // what was written after the last line, for the smooth motion
    sound_.end_frame(kFrameUnits);
    ++frames_;
    find_blasts();
    place_sounds();
    if (!booted_) booted_ = nmi_on_ && peek(kState) != 0;
}

// ---------------------------------------------------------------- for the effects

Scramble::Sprite Scramble::sprite(int k) const {
    const uint8_t* s = &obj_[0x40 + size_t(k) * 4];
    const int top = uint8_t(240 - (s[0] - (k < 3 ? 1 : 0))); // its first line
    Sprite p;
    p.x = 224 - top;
    p.y = uint8_t(s[3] + 1);
    p.code = s[1] & 0x3F;
    p.flips = uint8_t((s[1] & 0x80 ? 1 : 0) | (s[1] & 0x40 ? 2 : 0));
    p.colour = s[2] & 7;
    p.shown = p.x > -kSpriteSize && p.x < kScreenWidth && p.y > kSpritesTop - kSpriteSize;
    return p;
}

Scramble::Shot Scramble::shot(int k) const {
    const auto line = [&](int i) { return uint8_t(0xFF - obj_[0x61 + size_t(i) * 4] + (i < 3 ? 1 : 0)); };
    Shot p;
    const int own = line(k), right = 255 - obj_[0x63 + size_t(k) * 4] - 4;
    p.x = 239 - own;
    p.y = right - 2;
    p.shown = p.x >= 0 && p.x < kScreenWidth && p.y >= 0;
    for (int i = k + 1; i < 7 && k < 7; ++i) // one on a line at most
        if (line(i) == own) p.shown = false;
    return p;
}

void Scramble::sky_picture(std::vector<uint32_t>& out) const {
    out.resize(size_t(kScreenWidth) * kScreenHeight);
    std::array<uint32_t, size_t(kBeamWidth)> beam;
    for (int x = 0; x < kScreenWidth; ++x) {
        draw_sky(kFirstLine + kBeamHeight - 1 - x, beam.data());
        for (int y = 0; y < kScreenHeight; ++y) out[size_t(y) * kScreenWidth + size_t(x)] = beam[size_t(y)];
    }
}

// A bit for each thing that blows up: those on the ground, the bombs, those
// that fly, the ship.
uint32_t Scramble::blowing() const {
    uint32_t all = 0;
    for (int k = 0; k < kTargetCount; ++k) all |= uint32_t(peek(uint16_t(kTargets + kThing * k + 1)) & 1) << k;
    for (int k = 0; k < kBombCount; ++k) all |= uint32_t(peek(uint16_t(kBombs + kThing * k + 1)) & 1) << (8 + k);
    for (int k = 0; k < kFlyerCount; ++k) all |= uint32_t(peek(uint16_t(kFlyers + kThing * k + 1)) & 1) << (10 + k);
    return all | uint32_t(peek(kBlownUp) & 1) << 14;
}

void Scramble::find_blasts() {
    using Kind = Blast::Kind;
    blasts_.clear();
    const uint32_t before = blown_, there = alive_;
    blown_ = blowing();
    alive_ = 0;
    const auto look = [&](int bit, uint16_t at, Kind kind) {
        alive_ |= uint32_t(peek(at) & 1) << bit;
        if (!(blown_ & ~before & there) || !((blown_ & ~before & there) >> bit & 1)) return;
        Blast b{kind, 239.0f - float(peek(uint16_t(at + 4))), float(peek(uint16_t(at + 3))) + 1.0f, peek(uint16_t(at + 0x12)), 0};
        if (bit < kTargetCount) {
            constexpr std::array<Kind, 4> kKinds = {Kind::Rocket, Kind::Tank, Kind::Mystery, Kind::Base};
            b.kind = kKinds[peek(uint16_t(at + 0x17)) & 3];
            b.colour = uint8_t(row_colour(peek(uint16_t(at + 0x18)) & 31));
        } else {
            b.colour = peek(uint16_t(at + 0x16)) & 7;
        }
        b.code &= 0x3F;
        if (is_blast(b.code)) return; // not the game's things: another page uses this memory
        blasts_.push_back(b);
        blast_x_ = b.x;
    };
    for (int k = 0; k < kTargetCount; ++k) look(k, uint16_t(kTargets + kThing * k), Kind::Rocket);
    for (int k = 0; k < kBombCount; ++k) look(8 + k, uint16_t(kBombs + kThing * k), Kind::Bomb);
    for (int k = 0; k < kFlyerCount; ++k) look(10 + k, uint16_t(kFlyers + kThing * k), Kind::Flyer);
    look(14, kShip, Kind::Ship); // the front half of its two drawings
    if (!blasts_.empty() && blasts_.back().kind == Kind::Ship) {
        blasts_.back().x -= 8.0f;
        blast_x_ = blasts_.back().x;
    }
}

static bool is_sudden(uint8_t sound) { return sound == kShotSound || sound == kBombSound || (sound >= 0x13 && sound <= 0x15); }

// Each voice's place: where the thing it is the sound of is. The sound board
// keeps the number of what each voice plays in its first bytes.
void Scramble::place_sounds() {
    places_before_ = places_;
    KonamiSound::Voices echoes{};
    if (peek(kShip) & 1) ship_x_ = 231.0f - float(peek(kShip + 4));
    int bombs = 0;
    float across = 0.0f;
    for (int k = 0; k < kBombCount; ++k) {
        const uint16_t at = uint16_t(kBombs + kThing * k);
        if (!(peek(at) & 1)) continue;
        across += 239.0f - float(peek(uint16_t(at + 4)));
        ++bombs;
    }
    if (bombs) bomb_x_ = across / float(bombs);
    for (size_t v = 0; v < places_.size(); ++v) {
        const uint8_t sound = sound_.peek(uint16_t(2 * v));
        float place = 0.0f; // the hum of the place, the low fuel's alarm: in the middle
        const auto at = [](float x) { return std::clamp(2.0f * x / float(kScreenWidth) - 1.0f, -1.0f, 1.0f); };
        switch (sound) {
        case 0x00: heard_[v] = 0; continue; // silent: it stays there
        case kShotSound: place = at(ship_x_); break;
        case kBombSound: place = at(bomb_x_); break;
        case 0x13: case 0x14: case 0x15: place = at(blast_x_); break; // an explosion
        // The tunes, two or three voices each.
        case 0x09: case 0x0B: case 0x0E: place = -0.5f; break;
        case 0x0A: case 0x0C: case 0x0F: place = 0.5f; break;
        default: break;
        }
        if (heard_[v] != sound) places_before_[v] = places_[v] = place; // it begins
        else places_[v] += (place - places_[v]) * 0.25f;
        heard_[v] = sound;
        // What is sudden comes back from the walls; what goes on for ever would only blur.
        echoes[v] = is_sudden(sound) ? 1.0f : 0.15f;
    }
    sound_.set_cave(cave_echo && in_cave() ? 1.0f : 0.0f, echoes);
}

// ---------------------------------------------------------------- the game's memory

bool Scramble::last_game_over() const {
    const uint8_t step = peek(kStep);
    if (peek(kState) < 3 || (step != kGameOver && step != kTurnEnds) || peek(kShips) != 0) return false;
    return players() == 1 || peek(uint16_t(kSavedShips + (current_player() ? 0 : kSavedNext))) == 0;
}

bool Scramble::game_running() const { return booted_ && peek(kState) >= 3 && !last_game_over(); }
int Scramble::credits() const { return booted_ ? peek(kCredits) : 0; }
int Scramble::players() const { return peek(kTwoPlayers) == 1 ? 2 : 1; }
int Scramble::current_player() const { return peek(kPlayerUp) & 1; }

int Scramble::lives() const {
    if (!game_running()) return 0;
    const uint8_t step = peek(kStep);
    return peek(kShips) + (step == kFlying || step == kVictory ? 1 : 0);
}

int Scramble::score_at(uint16_t addr) const {
    int v = 0;
    for (int k = 2; k >= 0; --k) {
        const uint8_t two = peek(uint16_t(addr + k));
        v = v * 100 + std::min(two >> 4, 9) * 10 + std::min(two & 15, 9);
    }
    return booted_ ? v : 0;
}

int Scramble::score(int player) const { return score_at(player ? kScore2 : kScore1); }
int Scramble::high_score() const { return score_at(kHighScore); }

void Scramble::set_high_score(int score) {
    score = std::clamp(score, 0, kInfo.max_score);
    if (!booted_) return;
    if (score != high_score()) put_score(kHighScore, score);
    // The program only writes it at the top when it is beaten.
    if (video(12, 0) == kLetterC && video(18, 1) <= 9) show_score(13, 1, score);
}

// The game's ranking is the application's, and so is its record: the ten
// scores of 10,000 points from the factory make way. It has no names.
void Scramble::set_score_list(const std::vector<ScoreEntry>& list) {
    if (!booted_ || game_running()) return;
    std::vector<int> all;
    for (const ScoreEntry& e : list) all.push_back(std::clamp(e.score, 0, kInfo.max_score));
    std::stable_sort(all.begin(), all.end(), std::greater<>());
    all.resize(size_t(kRanked), 0);
    // The page of the ranking is written once: put right while it is there.
    const bool page = video(8, 7) == 1 && video(21, 7) == kLetterP && video(21, 7 + 2 * (kRanked - 1)) == kLetterP;
    for (int k = 0; k < kRanked; ++k) {
        put_score(uint16_t(kRanking + 3 * k), all[size_t(k)]);
        if (page && video(19, 7 + 2 * k) <= 9) show_score(14, 7 + 2 * k, all[size_t(k)]);
    }
    // Between games the record follows the list, but a score that has just
    // been made stays until the list has it, or not.
    if (all != listed_) {
        listed_ = all;
        set_high_score(all.front());
    }
}

void Scramble::put_score(uint16_t at, int score) {
    for (int k = 0; k < 3; ++k, score /= 100) poke(uint16_t(at + k), uint8_t(score / 10 % 10 << 4 | score % 10));
}

// Six figures on a line of the picture, as the program writes its scores: "00" for none.
void Scramble::show_score(int column, int row, int score) {
    for (int k = 5; k >= 0; --k, score /= 10) poke(tile_at(column + k, row), score || k >= 4 ? uint8_t(score % 10) : kBlank);
}

// What the program writes in its memory, before it is there.
void Scramble::watch(uint16_t addr, uint8_t v) {
    if (!game_running()) return;
    const uint8_t was = peek(addr), step = peek(kStep);
    if (step == kVictory) {
        if (addr == kBases && v == uint8_t(was + 1)) events_.base = true;
        return;
    }
    if (step != kFlying) return; // the two players' memories are exchanged between their turns
    if (addr >= kJobs && addr < kJobsEnd) {
        if (!(addr & 1) || peek(uint16_t(addr - 1)) != kAddPoints || v == 0 || v > kBasePoints || v == kTimePoints) return;
        if (v == kFuelPoints) ++events_.tanks;
        if (v != kBasePoints) ++events_.hits;
    } else if (addr == kBonusGiven) {
        if (v && !was) events_.extra_life = true;
    } else if (addr == kSector) {
        if (v > was) events_.sector = true;
    } else if (addr == kBlownUp) {
        if ((v & 1) && !(was & 1)) {
            events_.death = true;
            events_.last_life = peek(kShips) == 0;
        }
    }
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

template <class Ar> void Scramble::visit(Ar& ar) {
    ar.part(cpu_);
    sound_.visit(ar);
    controls_.visit(ar);
    link_.visit(ar);
    for (uint8_t& v : ram_) ar.number(v, 1);
    for (uint8_t& v : video_) ar.number(v, 1);
    for (uint8_t& v : obj_) ar.number(v, 1);
    ar.number(nmi_on_, 1);
    ar.number(sky_on_, 1);
    ar.number(stars_on_, 1);
    ar.number(asked_, 2);
    ar.number(answer_, 1);
    ar.number(idle_frames_, 1);
    ar.number(cycles_, 2);
    ar.number(frames_, 8);
    ar.number(booted_, 1);
}

std::vector<uint8_t> Scramble::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0x1200);
    Saver s{out};
    s.number(kStateMagic, 4);
    const_cast<Scramble*>(this)->visit(s); // reads only
    return out;
}

bool Scramble::load_state(const std::vector<uint8_t>& data) {
    // The board now is kept, and put back when the state given is damaged.
    const std::vector<uint8_t> before = save_state();
    if (data.size() != before.size()) return false;
    auto take = [&](const std::vector<uint8_t>& from) {
        Loader l{from.data()};
        uint32_t magic = 0;
        l.number(magic, 4);
        if (magic != kStateMagic) return false;
        visit(l);
        return l.ok && cycles_ >= 0 && cycles_ < 64 && sound_.possible();
    };
    if (!take(data)) {
        take(before);
        return false;
    }
    events_ = {};
    blasts_.clear();
    blown_ = blowing();
    alive_ = 0;
    places_ = places_before_ = {};
    heard_ = {};
    listed_.clear();
    sound_.loaded();
    stale_rows_ = ~0u;
    next_line_ = kFirstLine;
    draw_to(kLines);
    return true;
}

} // namespace ae
